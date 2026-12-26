#include "ArtistPhotoService.h"

#include "Models.h"

#include <Windows.h>
#include <ShlObj.h>
#include <winhttp.h>
#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr size_t kMaxJsonBytes = 2 * 1024 * 1024;
constexpr size_t kMaxImageBytes = 4 * 1024 * 1024;

uint64_t Fnv1a64Str(const std::string& s) {
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : s) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    return hash;
}

bool IsPlaceholderArtist(const std::string& lowerUtf8) {
    return lowerUtf8.empty() ||
           lowerUtf8 == "unknown artist" ||
           lowerUtf8 == "unknown" ||
           lowerUtf8 == "various artists" ||
           lowerUtf8 == u8"неизвестный исполнитель" ||
           lowerUtf8 == u8"неизвестен";
}

bool WriteBytesAtomicWide(const std::wstring& targetWide, const std::string& bytes) {
    if (bytes.size() < 256) return false;
    const std::wstring tmpWide = targetWide + L".tmp";
    FILE* f = _wfopen(tmpWide.c_str(), L"wb");
    if (!f) return false;
    const size_t written = std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    if (written != bytes.size()) {
        DeleteFileW(tmpWide.c_str());
        return false;
    }
    if (!MoveFileExW(tmpWide.c_str(), targetWide.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmpWide.c_str());
        return false;
    }
    return true;
}

} // namespace

ArtistPhotoService::ArtistPhotoService() = default;

ArtistPhotoService::~ArtistPhotoService() {
    Shutdown();
}

void ArtistPhotoService::Init() {
    if (initialized_.load()) return;
    EnsureCacheDir();
    stopRequested_.store(false);
    workerThread_ = std::thread(&ArtistPhotoService::WorkerLoop, this);
    initialized_.store(true);
}

void ArtistPhotoService::Shutdown() {
    if (!initialized_.exchange(false)) return;
    stopRequested_.store(true);
    cv_.notify_all();
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
}

void ArtistPhotoService::EnsureCacheDir() {
    wchar_t localAppData[MAX_PATH]{};
    std::wstring baseDir;
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData)) && localAppData[0] != L'\0') {
        baseDir = std::wstring(localAppData) + L"\\MusicPlayer";
    } else {
        DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            baseDir = std::wstring(localAppData) + L"\\MusicPlayer";
        } else {
            baseDir = L".\\MusicPlayerData";
        }
    }
    artistsDirWide_ = baseDir + L"\\Artists";

    std::error_code ec;
    fs::create_directories(fs::path(artistsDirWide_), ec);
}

std::wstring ArtistPhotoService::SanitizeArtistFileName(const std::string& artistName) {
    const std::string lower = TextUtil::ToLowerUtf8(TextUtil::Trim(artistName));
    std::wstring wide = TextUtil::Utf8ToWide(lower);
    std::wstring out;
    out.reserve(wide.size() + 8);

    for (wchar_t ch : wide) {
        if (ch == L' ' || ch == L'\t') {
            if (!out.empty() && out.back() != L'_') out.push_back(L'_');
            continue;
        }
        // Strip Windows forbidden filename characters & control characters
        if (ch < 32 || ch == L'<' || ch == L'>' || ch == L':' || ch == L'"' ||
            ch == L'/' || ch == L'\\' || ch == L'|' || ch == L'?' || ch == L'*') {
            continue;
        }
        out.push_back(ch);
        if (out.size() >= 64) break;
    }

    while (!out.empty() && (out.back() == L'.' || out.back() == L' ' || out.back() == L'_')) {
        out.pop_back();
    }

    if (out.empty()) {
        char hexBuf[32];
        std::snprintf(hexBuf, sizeof(hexBuf), "artist_%016llx",
            static_cast<unsigned long long>(Fnv1a64Str(lower)));
        out = TextUtil::Utf8ToWide(hexBuf);
    }

    return out + L".jpg";
}

std::wstring ArtistPhotoService::BuildCachePathWide(const std::string& artistName) const {
    return artistsDirWide_ + L"\\" + SanitizeArtistFileName(artistName);
}

std::string ArtistPhotoService::UrlEncodeUtf8(const std::string& value) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(value.size() * 3);
    for (unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            encoded.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            encoded.push_back('+');
        } else {
            encoded.push_back('%');
            encoded.push_back(kHex[(c >> 4) & 0xF]);
            encoded.push_back(kHex[c & 0xF]);
        }
    }
    return encoded;
}

std::string ArtistPhotoService::GetOrRequestPhotoPath(const std::string& artistName) {
    if (!initialized_.load()) return {};

    const std::string trimmed = TextUtil::Trim(artistName);
    const std::string key = TextUtil::ToLowerUtf8(trimmed);
    if (IsPlaceholderArtist(key)) return {};

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = resolvedPaths_.find(key);
        if (it != resolvedPaths_.end()) {
            return it->second;
        }
        if (requestedKeys_.count(key) != 0) {
            return {};
        }
        requestedKeys_.insert(key);
        pendingQueue_.push_back(trimmed);
    }

    cv_.notify_one();
    return {};
}

bool ArtistPhotoService::HttpGetBytes(const std::wstring& urlWide, std::string& outBytes, size_t maxBytes) {
    outBytes.clear();
    if (urlWide.empty()) return false;

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = static_cast<DWORD>(-1);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(urlWide.c_str(), static_cast<DWORD>(urlWide.size()), 0, &uc)) {
        return false;
    }

    const std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength > 0 && uc.lpszExtraInfo) {
        path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }
    if (path.empty()) path = L"/";

    const bool useTls = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    const INTERNET_PORT port = uc.nPort != 0
        ? uc.nPort
        : (useTls ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT);

    HINTERNET hSession = WinHttpOpen(
        L"MusicPlayer/1.0 (WinHTTP)",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession) return false;

    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 8000);

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    const DWORD reqFlags = useTls ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect,
        L"GET",
        path.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        reqFlags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    bool ok = false;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr)) {
        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        if (WinHttpQueryHeaders(
                hRequest,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &statusCode,
                &statusSize,
                WINHTTP_NO_HEADER_INDEX) &&
            statusCode >= 200 && statusCode < 300) {
            std::vector<char> chunk(8192);
            ok = true;
            while (true) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
                    ok = false;
                    break;
                }
                if (avail == 0) break;
                if (outBytes.size() + avail > maxBytes) {
                    ok = false;
                    break;
                }
                if (chunk.size() < avail) chunk.resize(avail);
                DWORD readNow = 0;
                if (!WinHttpReadData(hRequest, chunk.data(), avail, &readNow)) {
                    ok = false;
                    break;
                }
                if (readNow == 0) break;
                outBytes.append(chunk.data(), readNow);
            }
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok && !outBytes.empty();
}

bool ArtistPhotoService::DownloadArtistPhoto(const std::string& artistName, const std::wstring& outPathWide) {
    const std::string queryUrl =
        "https://api.deezer.com/search/artist?q=" + UrlEncodeUtf8(artistName);

    std::string jsonBytes;
    if (!HttpGetBytes(TextUtil::Utf8ToWide(queryUrl), jsonBytes, kMaxJsonBytes)) {
        return false;
    }

    const nlohmann::json doc = nlohmann::json::parse(jsonBytes, nullptr, false);
    if (!doc.is_object() || !doc.contains("data") || !doc["data"].is_array() || doc["data"].empty()) {
        return false;
    }

    const auto& first = doc["data"][0];
    if (!first.is_object()) return false;

    std::string picUrl = first.value("picture_medium", "");
    if (picUrl.empty()) picUrl = first.value("picture_big", "");
    if (picUrl.empty()) picUrl = first.value("picture", "");
    if (picUrl.empty()) return false;

    std::string imageBytes;
    if (!HttpGetBytes(TextUtil::Utf8ToWide(picUrl), imageBytes, kMaxImageBytes)) {
        return false;
    }

    return WriteBytesAtomicWide(outPathWide, imageBytes);
}

void ArtistPhotoService::WorkerLoop() {
    while (true) {
        std::string artistName;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [&]() { return stopRequested_.load() || !pendingQueue_.empty(); });
            if (stopRequested_.load()) break;
            artistName = std::move(pendingQueue_.front());
            pendingQueue_.pop_front();
        }

        const std::string key = TextUtil::ToLowerUtf8(artistName);
        const std::wstring cacheWide = BuildCachePathWide(artistName);
        const std::string cacheUtf8 = TextUtil::WideToUtf8(cacheWide);

        std::error_code ec;
        bool ready = (fs::exists(fs::path(cacheWide), ec) &&
                      fs::is_regular_file(fs::path(cacheWide), ec) &&
                      fs::file_size(fs::path(cacheWide), ec) >= 256);

        if (!ready && !stopRequested_.load()) {
            ready = DownloadArtistPhoto(artistName, cacheWide);
        }

        std::lock_guard<std::mutex> lock(mutex_);
        resolvedPaths_[key] = ready ? cacheUtf8 : std::string{};
    }
}
