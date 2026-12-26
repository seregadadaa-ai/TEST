#pragma once

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

struct TrackItem {
    std::string filePath;
    std::string title;
    std::string artist;
    std::string album;
    std::string genre;
    std::string coverPath;
    std::string qualityText;
    std::string sizeText;
    std::string durationText;
    std::string titleLower;
    std::string artistLower;
    std::string albumLower;
    uint64_t fileSizeBytes = 0;
    double durationSeconds = 0.0;
    int year = 0;
    bool isSkipped = false;
    int rating = 0;
};

struct AlbumItem {
    std::string title;
    std::string artist;
    std::string coverPath;
    std::string subtitleText;
    std::string titleLower;
    std::string artistLower;
    int trackCount = 0;
    int year = 0;
    double totalDurationSeconds = 0.0;
};

enum class ActiveTab {
    Tracks,
    Albums,
    AlbumDetail,
    ArtistDetail
};

enum class SortMode {
    TitleAsc,
    ArtistAsc,
    AlbumAsc,
    DurationDesc,
    SizeDesc
};

enum class RowScale {
    Small,
    Medium,
    Large
};

namespace TextUtil {

inline std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), result.data(), size);
    return result;
}

inline std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), result.data(), size, nullptr, nullptr);
    return result;
}

inline std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n' || s[start] == '\0')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n' || s[end - 1] == '\0')) {
        --end;
    }
    return s.substr(start, end - start);
}

// Unicode & Cyrillic-aware lowercase via Windows CharLowerBuffW
inline std::string ToLowerUtf8(const std::string& utf8) {
    if (utf8.empty()) return {};
    std::wstring wide = Utf8ToWide(utf8);
    if (wide.empty()) return {};
    CharLowerBuffW(wide.data(), static_cast<DWORD>(wide.size()));
    return WideToUtf8(wide);
}

inline std::string NormalizeArtist(const std::string& s) {
    const std::string trimmed = Trim(s);
    return trimmed.empty() ? u8"Неизвестный исполнитель" : trimmed;
}

inline std::string NormalizeAlbum(const std::string& s) {
    const std::string trimmed = Trim(s);
    return trimmed.empty() ? u8"Неизвестный альбом" : trimmed;
}

inline std::string FormatDuration(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0) return "0:00";
    const long long total = static_cast<long long>(seconds);
    const long long hrs = total / 3600;
    const long long mins = (total % 3600) / 60;
    const long long secs = total % 60;
    char buf[32];
    if (hrs > 0) {
        std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", hrs, mins, secs);
    } else {
        std::snprintf(buf, sizeof(buf), "%lld:%02lld", mins, secs);
    }
    return buf;
}

inline std::string FormatFileSize(uint64_t bytes) {
    if (bytes == 0) return "0.0 MB";
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    char buf[32];
    if (mb >= 1024.0) {
        std::snprintf(buf, sizeof(buf), "%.2f GB", mb / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%.1f MB", mb);
    }
    return buf;
}

inline std::string FormatTrackCountRu(size_t count) {
    const size_t mod100 = count % 100;
    const size_t mod10 = count % 10;
    if (mod100 >= 11 && mod100 <= 14) return std::to_string(count) + u8" треков";
    if (mod10 == 1) return std::to_string(count) + u8" трек";
    if (mod10 >= 2 && mod10 <= 4) return std::to_string(count) + u8" трека";
    return std::to_string(count) + u8" треков";
}

inline std::string FormatAlbumCountRu(size_t count) {
    const size_t mod100 = count % 100;
    const size_t mod10 = count % 10;
    if (mod100 >= 11 && mod100 <= 14) return std::to_string(count) + u8" альбомов";
    if (mod10 == 1) return std::to_string(count) + u8" альбом";
    if (mod10 >= 2 && mod10 <= 4) return std::to_string(count) + u8" альбома";
    return std::to_string(count) + u8" альбомов";
}

inline std::string FormatLongDurationRu(double totalSeconds) {
    const long long totalMinutes = static_cast<long long>(std::round(totalSeconds / 60.0));
    if (totalMinutes >= 60) {
        return std::to_string(totalMinutes / 60) + u8" ч " + std::to_string(totalMinutes % 60) + u8" мин";
    }
    return std::to_string(totalMinutes) + u8" мин";
}

inline std::string FormatSummaryRu(size_t count, uint64_t totalBytes, double totalSeconds) {
    const double mb = static_cast<double>(totalBytes) / (1024.0 * 1024.0);
    char sizeBuf[64];
    if (mb >= 1024.0) {
        std::snprintf(sizeBuf, sizeof(sizeBuf), "%.0f MB (%.2f GB)", mb, mb / 1024.0);
    } else {
        std::snprintf(sizeBuf, sizeof(sizeBuf), "%.1f MB", mb);
    }

    const double totalMins = totalSeconds / 60.0;
    char durBuf[64];
    if (totalMins >= 60.0) {
        std::snprintf(durBuf, sizeof(durBuf), "%.0f мин (%.1f ч)", totalMins, totalMins / 60.0);
    } else {
        std::snprintf(durBuf, sizeof(durBuf), "%.0f мин", totalMins);
    }

    return FormatTrackCountRu(count) + u8"  •  " + sizeBuf + u8"  •  " + durBuf;
}

} // namespace TextUtil
