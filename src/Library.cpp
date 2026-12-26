#include "Library.h"

#include "AudioEngine.h"
#include "TextureCache.h"

#include <ShlObj.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <unordered_map>

namespace fs = std::filesystem;

namespace {

constexpr uint64_t kMaxTagReadBytes = 16 * 1024 * 1024;

uint64_t Fnv1a64(const unsigned char* data, size_t len) {
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        hash ^= static_cast<uint64_t>(data[i]);
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string Hex64(uint64_t value) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(value));
    return buf;
}

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string ToUpperAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    return s;
}

bool IsSupportedAudioExt(const std::string& lowerExt) {
    return lowerExt == ".mp3" || lowerExt == ".flac" || lowerExt == ".wav" ||
           lowerExt == ".ogg" || lowerExt == ".m4a" || lowerExt == ".aac" ||
           lowerExt == ".wma" || lowerExt == ".opus" || lowerExt == ".mp2";
}

uint32_t ReadBE32(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

uint32_t ReadBE24(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0]) << 16) |
           (static_cast<uint32_t>(p[1]) << 8) |
           static_cast<uint32_t>(p[2]);
}

uint32_t ReadSyncsafe32(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0] & 0x7F) << 21) |
           (static_cast<uint32_t>(p[1] & 0x7F) << 14) |
           (static_cast<uint32_t>(p[2] & 0x7F) << 7) |
           static_cast<uint32_t>(p[3] & 0x7F);
}

uint32_t ReadLE32(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool IsValidUtf8(const unsigned char* data, size_t len) {
    size_t i = 0;
    while (i < len) {
        const unsigned char c = data[i];
        if (c < 0x80) {
            ++i;
        } else if ((c & 0xE0) == 0xC0) {
            if (i + 1 >= len || (data[i + 1] & 0xC0) != 0x80) return false;
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (i + 2 >= len || (data[i + 1] & 0xC0) != 0x80 || (data[i + 2] & 0xC0) != 0x80) return false;
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            if (i + 3 >= len || (data[i + 1] & 0xC0) != 0x80 || (data[i + 2] & 0xC0) != 0x80 || (data[i + 3] & 0xC0) != 0x80) return false;
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

std::string DecodeSingleByteTag(const unsigned char* data, size_t len) {
    while (len > 0 && (data[len - 1] == 0 || data[len - 1] == ' ')) --len;
    if (len == 0) return {};

    bool hasHigh = false;
    for (size_t i = 0; i < len; ++i) {
        if (data[i] >= 0x80) {
            hasHigh = true;
            break;
        }
    }
    if (!hasHigh) {
        return TextUtil::Trim(std::string(reinterpret_cast<const char*>(data), len));
    }

    if (IsValidUtf8(data, len)) {
        return TextUtil::Trim(std::string(reinterpret_cast<const char*>(data), len));
    }

    // Legacy Russian MP3 tags frequently store Windows-1251 bytes inside Latin-1 frames.
    const int wlen = MultiByteToWideChar(1251, 0, reinterpret_cast<const char*>(data), static_cast<int>(len), nullptr, 0);
    if (wlen <= 0) return {};
    std::wstring wide(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(1251, 0, reinterpret_cast<const char*>(data), static_cast<int>(len), wide.data(), wlen);
    return TextUtil::Trim(TextUtil::WideToUtf8(wide));
}

std::string DecodeId3Text(const unsigned char* data, size_t len) {
    if (!data || len == 0) return {};
    const unsigned char encoding = data[0];
    const unsigned char* payload = data + 1;
    size_t plen = len - 1;

    if (encoding == 3) { // UTF-8
        while (plen > 0 && payload[plen - 1] == 0) --plen;
        return TextUtil::Trim(std::string(reinterpret_cast<const char*>(payload), plen));
    }

    if (encoding == 1 || encoding == 2) { // UTF-16 with BOM or UTF-16BE
        bool bigEndian = (encoding == 2);
        if (plen >= 2) {
            if (payload[0] == 0xFF && payload[1] == 0xFE) {
                bigEndian = false;
                payload += 2;
                plen -= 2;
            } else if (payload[0] == 0xFE && payload[1] == 0xFF) {
                bigEndian = true;
                payload += 2;
                plen -= 2;
            }
        }

        const size_t chars = plen / 2;
        std::wstring wide;
        wide.reserve(chars);
        for (size_t i = 0; i < chars; ++i) {
            wchar_t ch = bigEndian
                ? static_cast<wchar_t>((static_cast<uint16_t>(payload[i * 2]) << 8) | payload[i * 2 + 1])
                : static_cast<wchar_t>(static_cast<uint16_t>(payload[i * 2]) | (static_cast<uint16_t>(payload[i * 2 + 1]) << 8));
            if (ch == 0) break;
            wide.push_back(ch);
        }
        return TextUtil::Trim(TextUtil::WideToUtf8(wide));
    }

    // encoding == 0 (ISO-8859-1 / legacy CP1251)
    return DecodeSingleByteTag(payload, plen);
}

int ParseYearString(const std::string& s) {
    if (s.size() < 4) return 0;
    for (size_t i = 0; i + 4 <= s.size(); ++i) {
        if (std::isdigit(static_cast<unsigned char>(s[i])) &&
            std::isdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isdigit(static_cast<unsigned char>(s[i + 2])) &&
            std::isdigit(static_cast<unsigned char>(s[i + 3]))) {
            const int y = (s[i] - '0') * 1000 + (s[i + 1] - '0') * 100 +
                          (s[i + 2] - '0') * 10 + (s[i + 3] - '0');
            if (y >= 1900 && y <= 2100) return y;
        }
    }
    return 0;
}

std::string StripLeadingTrackNumber(std::string s) {
    size_t i = 0;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
    if (i > 0 && i <= 3 && i < s.size()) {
        size_t j = i;
        while (j < s.size() && (s[j] == '.' || s[j] == '-' || s[j] == '_' || s[j] == ' ')) ++j;
        if (j > i && j < s.size()) {
            return TextUtil::Trim(s.substr(j));
        }
    }
    return s;
}

struct ParsedTags {
    std::string title;
    std::string artist;
    std::string albumArtist;
    std::string album;
    std::string genre;
    int year = 0;
    int sampleRate = 0;
    int bitsPerSample = 0;
    double flacDurationSeconds = 0.0;
    std::vector<unsigned char> coverBytes;
};

const char* LookupId3v1Genre(unsigned char code) {
    static const char* kGenres[] = {
        "Blues","Classic Rock","Country","Dance","Disco","Funk","Grunge","Hip-Hop","Jazz","Metal",
        "New Age","Oldies","Other","Pop","R&B","Rap","Reggae","Rock","Techno","Industrial",
        "Alternative","Ska","Death Metal","Pranks","Soundtrack","Euro-Techno","Ambient","Trip-Hop","Vocal","Jazz+Funk",
        "Fusion","Trance","Classical","Instrumental","Acid","House","Game","Sound Clip","Gospel","Noise",
        "Alt. Rock","Bass","Soul","Punk","Space","Meditative","Instrumental Pop","Instrumental Rock","Ethnic","Gothic",
        "Darkwave","Techno-Industrial","Electronic","Pop-Folk","Eurodance","Dream","Southern Rock","Comedy","Cult","Gangsta",
        "Top 40","Christian Rap","Pop/Funk","Jungle","Native American","Cabaret","New Wave","Psychedelic","Rave","Showtunes",
        "Trailer","Lo-Fi","Tribal","Acid Punk","Acid Jazz","Polka","Retro","Musical","Rock & Roll","Hard Rock"
    };
    if (code < (sizeof(kGenres) / sizeof(kGenres[0]))) {
        return kGenres[code];
    }
    return "";
}

std::string CleanId3Genre(const std::string& raw) {
    std::string s = TextUtil::Trim(raw);
    if (s.empty()) return {};
    if (s.front() == '(') {
        const size_t closePos = s.find(')');
        if (closePos != std::string::npos && closePos > 1) {
            const std::string inside = s.substr(1, closePos - 1);
            bool allDigits = true;
            for (char ch : inside) {
                if (!std::isdigit(static_cast<unsigned char>(ch))) { allDigits = false; break; }
            }
            if (allDigits) {
                const std::string rest = TextUtil::Trim(s.substr(closePos + 1));
                if (!rest.empty()) return rest;
                const int code = std::atoi(inside.c_str());
                if (code >= 0 && code < 255) {
                    return LookupId3v1Genre(static_cast<unsigned char>(code));
                }
            }
        }
    }
    return s;
}

void ParseApicFrame(const unsigned char* data, size_t len, bool isId3v22, std::vector<unsigned char>& outCover) {
    if (!data || len < 6 || !outCover.empty()) return;

    const unsigned char encoding = data[0];
    size_t pos = 1;

    if (isId3v22) {
        if (pos + 4 >= len) return;
        pos += 3; // 3-byte image format ("JPG"/"PNG")
    } else {
        // Null-terminated MIME type
        while (pos < len && data[pos] != 0) ++pos;
        if (pos + 2 >= len) return;
        ++pos;
    }

    // Picture type byte (prefer front cover, accept first valid image)
    ++pos;
    if (pos >= len) return;

    // Null-terminated description
    if (encoding == 1 || encoding == 2) {
        while (pos + 1 < len && !(data[pos] == 0 && data[pos + 1] == 0)) pos += 2;
        pos += 2;
    } else {
        while (pos < len && data[pos] != 0) ++pos;
        ++pos;
    }

    if (pos >= len) return;
    const size_t imgSize = len - pos;
    if (imgSize > 64 && imgSize <= kMaxTagReadBytes) {
        outCover.assign(data + pos, data + len);
    }
}

void ParseId3Tags(FILE* f, uint64_t fileSize, ParsedTags& tags) {
    unsigned char header[10];
    if (std::fseek(f, 0, SEEK_SET) != 0) return;
    if (std::fread(header, 1, 10, f) == 10 &&
        header[0] == 'I' && header[1] == 'D' && header[2] == '3') {
        const unsigned char major = header[3];
        const unsigned char flags = header[5];
        const uint32_t tagSize = ReadSyncsafe32(header + 6);

        if ((major == 2 || major == 3 || major == 4) &&
            tagSize > 0 && tagSize <= kMaxTagReadBytes && tagSize < fileSize) {
            std::vector<unsigned char> buf(tagSize);
            if (std::fread(buf.data(), 1, tagSize, f) == tagSize) {
                size_t pos = 0;
                // Skip ID3v2.3 / v2.4 extended header if present
                if ((major == 3 || major == 4) && (flags & 0x40) && pos + 4 <= buf.size()) {
                    const uint32_t extSize = (major == 4)
                        ? ReadSyncsafe32(buf.data() + pos)
                        : ReadBE32(buf.data() + pos);
                    if (major == 4 && extSize <= buf.size() - pos) {
                        pos += extSize;
                    } else if (major == 3 && 4 + extSize <= buf.size() - pos) {
                        pos += 4 + extSize;
                    }
                }

                const size_t frameHdrSize = (major == 2) ? 6 : 10;
                while (pos + frameHdrSize <= buf.size()) {
                    if (buf[pos] == 0) break;

                    std::string id;
                    uint32_t frameSize = 0;
                    if (major == 2) {
                        id.assign(reinterpret_cast<const char*>(buf.data() + pos), 3);
                        frameSize = ReadBE24(buf.data() + pos + 3);
                    } else {
                        id.assign(reinterpret_cast<const char*>(buf.data() + pos), 4);
                        frameSize = (major == 4)
                            ? ReadSyncsafe32(buf.data() + pos + 4)
                            : ReadBE32(buf.data() + pos + 4);
                    }

                    pos += frameHdrSize;
                    if (frameSize == 0 || frameSize > buf.size() - pos) break;

                    const unsigned char* fdata = buf.data() + pos;
                    if (id == "TIT2" || id == "TT2") {
                        if (tags.title.empty()) tags.title = DecodeId3Text(fdata, frameSize);
                    } else if (id == "TPE1" || id == "TP1") {
                        if (tags.artist.empty()) tags.artist = DecodeId3Text(fdata, frameSize);
                    } else if (id == "TPE2" || id == "TP2") {
                        if (tags.albumArtist.empty()) tags.albumArtist = DecodeId3Text(fdata, frameSize);
                    } else if (id == "TALB" || id == "TAL") {
                        if (tags.album.empty()) tags.album = DecodeId3Text(fdata, frameSize);
                    } else if (id == "TCON" || id == "TCO") {
                        if (tags.genre.empty()) tags.genre = CleanId3Genre(DecodeId3Text(fdata, frameSize));
                    } else if (id == "TYER" || id == "TDRC" || id == "TYE") {
                        if (tags.year == 0) tags.year = ParseYearString(DecodeId3Text(fdata, frameSize));
                    } else if (id == "APIC" || id == "PIC") {
                        ParseApicFrame(fdata, frameSize, major == 2, tags.coverBytes);
                    }

                    pos += frameSize;
                }
            }
        }
    }

    // ID3v1 fallback at EOF (128 bytes)
    if (fileSize >= 128 && (tags.title.empty() || tags.artist.empty() || tags.album.empty() || tags.genre.empty())) {
        if (std::fseek(f, -128, SEEK_END) == 0) {
            unsigned char v1[128];
            if (std::fread(v1, 1, 128, f) == 128 &&
                v1[0] == 'T' && v1[1] == 'A' && v1[2] == 'G') {
                if (tags.title.empty()) tags.title = DecodeSingleByteTag(v1 + 3, 30);
                if (tags.artist.empty()) tags.artist = DecodeSingleByteTag(v1 + 33, 30);
                if (tags.album.empty()) tags.album = DecodeSingleByteTag(v1 + 63, 30);
                if (tags.year == 0) tags.year = ParseYearString(DecodeSingleByteTag(v1 + 93, 4));
                if (tags.genre.empty() && v1[127] != 0xFF) tags.genre = LookupId3v1Genre(v1[127]);
            }
        }
    }
}

void ParseFlacMetadata(FILE* f, ParsedTags& tags) {
    if (std::fseek(f, 0, SEEK_SET) != 0) return;
    unsigned char magic[4];
    if (std::fread(magic, 1, 4, f) != 4 || std::memcmp(magic, "fLaC", 4) != 0) return;

    while (true) {
        unsigned char bh[4];
        if (std::fread(bh, 1, 4, f) != 4) break;
        const bool isLast = (bh[0] & 0x80) != 0;
        const unsigned char blockType = bh[0] & 0x7F;
        const uint32_t blockLen = ReadBE24(bh + 1);

        if (blockLen > kMaxTagReadBytes) break;

        if (blockType == 0 && blockLen >= 18) { // STREAMINFO
            std::vector<unsigned char> buf(blockLen);
            if (std::fread(buf.data(), 1, blockLen, f) != blockLen) break;
            const uint32_t sampleRate =
                (static_cast<uint32_t>(buf[10]) << 12) |
                (static_cast<uint32_t>(buf[11]) << 4) |
                (static_cast<uint32_t>(buf[12] >> 4));
            const int bitsPerSample =
                static_cast<int>(((buf[12] & 0x01) << 4) | ((buf[13] & 0xF0) >> 4)) + 1;
            const uint64_t totalSamples =
                (static_cast<uint64_t>(buf[13] & 0x0F) << 32) |
                (static_cast<uint64_t>(buf[14]) << 24) |
                (static_cast<uint64_t>(buf[15]) << 16) |
                (static_cast<uint64_t>(buf[16]) << 8) |
                static_cast<uint64_t>(buf[17]);
            tags.sampleRate = static_cast<int>(sampleRate);
            tags.bitsPerSample = bitsPerSample;
            if (sampleRate > 0 && totalSamples > 0) {
                tags.flacDurationSeconds = static_cast<double>(totalSamples) / static_cast<double>(sampleRate);
            }
        } else if (blockType == 4) { // VORBIS_COMMENT
            std::vector<unsigned char> buf(blockLen);
            if (std::fread(buf.data(), 1, blockLen, f) != blockLen) break;
            size_t pos = 0;
            if (pos + 4 <= buf.size()) {
                const uint32_t vendorLen = ReadLE32(buf.data() + pos);
                pos += 4;
                if (vendorLen <= buf.size() - pos) {
                    pos += vendorLen;
                    if (pos + 4 <= buf.size()) {
                        const uint32_t count = ReadLE32(buf.data() + pos);
                        pos += 4;
                        for (uint32_t i = 0; i < count && pos + 4 <= buf.size(); ++i) {
                            const uint32_t clen = ReadLE32(buf.data() + pos);
                            pos += 4;
                            if (clen > buf.size() - pos) break;
                            std::string kv(reinterpret_cast<const char*>(buf.data() + pos), clen);
                            pos += clen;
                            const size_t eq = kv.find('=');
                            if (eq == std::string::npos) continue;
                            const std::string key = ToUpperAscii(kv.substr(0, eq));
                            const std::string val = TextUtil::Trim(kv.substr(eq + 1));
                            if (key == "TITLE" && tags.title.empty()) tags.title = val;
                            else if (key == "ARTIST" && tags.artist.empty()) tags.artist = val;
                            else if (key == "ALBUMARTIST" && tags.albumArtist.empty()) tags.albumArtist = val;
                            else if (key == "ALBUM" && tags.album.empty()) tags.album = val;
                            else if (key == "GENRE" && tags.genre.empty()) tags.genre = val;
                            else if ((key == "DATE" || key == "YEAR") && tags.year == 0) tags.year = ParseYearString(val);
                        }
                    }
                }
            }
        } else if (blockType == 6 && tags.coverBytes.empty()) { // PICTURE
            std::vector<unsigned char> buf(blockLen);
            if (std::fread(buf.data(), 1, blockLen, f) != blockLen) break;
            size_t pos = 0;
            if (pos + 8 <= buf.size()) {
                pos += 4; // picture type
                const uint32_t mimeLen = ReadBE32(buf.data() + pos);
                pos += 4;
                if (mimeLen <= buf.size() - pos) {
                    pos += mimeLen;
                    if (pos + 4 <= buf.size()) {
                        const uint32_t descLen = ReadBE32(buf.data() + pos);
                        pos += 4;
                        if (descLen <= buf.size() - pos) {
                            pos += descLen;
                            if (pos + 20 <= buf.size()) {
                                pos += 16; // width, height, depth, indexed colors
                                const uint32_t dataLen = ReadBE32(buf.data() + pos);
                                pos += 4;
                                if (dataLen > 64 && dataLen <= buf.size() - pos) {
                                    tags.coverBytes.assign(buf.data() + pos, buf.data() + pos + dataLen);
                                }
                            }
                        }
                    }
                }
            }
        } else {
            if (std::fseek(f, static_cast<long>(blockLen), SEEK_CUR) != 0) break;
        }

        if (isLast) break;
    }
}

std::string FormatQuality(const std::string& lowerExt, uint64_t fileSizeBytes, double durationSec, int sampleRate, int bitsPerSample) {
    if (lowerExt == ".flac") {
        if (bitsPerSample > 0 && sampleRate > 0) {
            char buf[48];
            const double khz = static_cast<double>(sampleRate) / 1000.0;
            if (sampleRate % 1000 == 0) {
                std::snprintf(buf, sizeof(buf), "FLAC %db/%dk", bitsPerSample, sampleRate / 1000);
            } else {
                std::snprintf(buf, sizeof(buf), "FLAC %db/%.1fk", bitsPerSample, khz);
            }
            return buf;
        }
        return "FLAC";
    }

    std::string label = lowerExt.empty() ? "AUDIO" : ToUpperAscii(lowerExt.substr(1));
    if (lowerExt == ".wav") {
        if (sampleRate > 0) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "WAV %.1fk", static_cast<double>(sampleRate) / 1000.0);
            return buf;
        }
        return "WAV";
    }

    if (durationSec > 1.0 && fileSizeBytes > 0) {
        const double rawKbps = (static_cast<double>(fileSizeBytes) * 8.0) / (durationSec * 1000.0);
        int kbps = static_cast<int>(std::lround(rawKbps));
        if (lowerExt == ".mp3" && kbps >= 305 && kbps <= 340) kbps = 320;
        if (kbps > 0 && kbps <= 4000) {
            return label + " " + std::to_string(kbps) + "k";
        }
    }
    return label;
}

bool ReadFileToStringWide(const std::wstring& path, std::string& out) {
    out.clear();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long long sz = _ftelli64(f);
    if (sz < 0) {
        std::fclose(f);
        return false;
    }
    if (std::fseek(f, 0, SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }
    out.resize(static_cast<size_t>(sz));
    const size_t readBytes = (sz > 0) ? std::fread(out.data(), 1, out.size(), f) : 0;
    std::fclose(f);
    return readBytes == out.size();
}

void PopulateDerivedFields(TrackItem& t) {
    t.artist = TextUtil::NormalizeArtist(t.artist);
    t.album = TextUtil::NormalizeAlbum(t.album);
    if (t.title.empty()) t.title = "Unknown";
    if (t.sizeText.empty()) t.sizeText = TextUtil::FormatFileSize(t.fileSizeBytes);
    if (t.durationText.empty()) t.durationText = TextUtil::FormatDuration(t.durationSeconds);
    t.titleLower = TextUtil::ToLowerUtf8(t.title);
    t.artistLower = TextUtil::ToLowerUtf8(t.artist);
    t.albumLower = TextUtil::ToLowerUtf8(t.album);
}

} // namespace

Library::Library() {
    EnsureDirectories();
}

Library::~Library() {
    CancelScan();
}

void Library::EnsureDirectories() {
    wchar_t localAppData[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData)) && localAppData[0] != L'\0') {
        appDirWide_ = std::wstring(localAppData) + L"\\MusicPlayer";
    } else {
        DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            appDirWide_ = std::wstring(localAppData) + L"\\MusicPlayer";
        } else {
            appDirWide_ = L".\\MusicPlayerData";
        }
    }

    coversDirWide_ = appDirWide_ + L"\\Covers";
    indexPathWide_ = appDirWide_ + L"\\library.json";

    std::error_code ec;
    fs::create_directories(fs::path(appDirWide_), ec);
    fs::create_directories(fs::path(coversDirWide_), ec);
}

void Library::LoadIndex() {
    EnsureDirectories();

    std::string raw;
    if (!ReadFileToStringWide(indexPathWide_, raw) || raw.empty()) {
        return;
    }

    const nlohmann::json doc = nlohmann::json::parse(raw, nullptr, false);
    if (!doc.is_object() || !doc.contains("tracks") || !doc["tracks"].is_array()) {
        return;
    }

    std::vector<TrackItem> loaded;
    loaded.reserve(doc["tracks"].size());

    for (const auto& j : doc["tracks"]) {
        if (!j.is_object()) continue;
        TrackItem t;
        t.filePath = j.value("filePath", "");
        if (t.filePath.empty()) continue;

        t.title = j.value("title", "");
        t.artist = j.value("artist", "");
        t.album = j.value("album", "");
        t.genre = j.value("genre", "");
        t.coverPath = j.value("coverPath", "");
        t.qualityText = j.value("qualityText", "");
        t.fileSizeBytes = j.value("fileSizeBytes", uint64_t{ 0 });
        t.durationSeconds = j.value("durationSeconds", 0.0);
        t.year = j.value("year", 0);
        t.isSkipped = j.value("isSkipped", false);
        t.rating = std::clamp(j.value("rating", 0), 0, 10);
        PopulateDerivedFields(t);
        loaded.push_back(std::move(t));
    }

    std::sort(loaded.begin(), loaded.end(), [](const TrackItem& a, const TrackItem& b) {
        return a.titleLower < b.titleLower;
    });

    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        tracks_ = std::move(loaded);
    }
    version_.fetch_add(1);
}

void Library::SaveIndex() {
    EnsureDirectories();

    std::vector<TrackItem> copy;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        copy = tracks_;
    }

    nlohmann::json arr = nlohmann::json::array();
    for (const auto& t : copy) {
        arr.push_back({
            { "filePath", t.filePath },
            { "title", t.title },
            { "artist", t.artist },
            { "album", t.album },
            { "genre", t.genre },
            { "coverPath", t.coverPath },
            { "qualityText", t.qualityText },
            { "fileSizeBytes", t.fileSizeBytes },
            { "durationSeconds", t.durationSeconds },
            { "year", t.year },
            { "isSkipped", t.isSkipped },
            { "rating", t.rating }
        });
    }

    nlohmann::json root = {
        { "version", 1 },
        { "tracks", std::move(arr) }
    };

    const std::string dumped = root.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    const std::wstring tmpPath = indexPathWide_ + L".tmp";

    FILE* f = _wfopen(tmpPath.c_str(), L"wb");
    if (!f) return;
    if (!dumped.empty()) {
        std::fwrite(dumped.data(), 1, dumped.size(), f);
    }
    std::fclose(f);

    MoveFileExW(tmpPath.c_str(), indexPathWide_.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void Library::StartScanFolder(const std::string& utf8Folder) {
    if (utf8Folder.empty()) return;
    CancelScan();

    cancelRequested_.store(false);
    scanning_.store(true);
    SetStatusText(u8"Поиск аудиофайлов...");
    scanThread_ = std::thread(&Library::ScanWorker, this, TextUtil::Utf8ToWide(utf8Folder));
}

void Library::CancelScan() {
    cancelRequested_.store(true);
    if (scanThread_.joinable()) {
        scanThread_.join();
    }
    scanning_.store(false);
}

std::string Library::GetStatusText() const {
    std::lock_guard<std::mutex> lock(statusMutex_);
    return statusText_;
}

void Library::SetStatusText(const std::string& text) {
    std::lock_guard<std::mutex> lock(statusMutex_);
    statusText_ = text;
}

void Library::GetTracksSnapshot(std::vector<TrackItem>& out) const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    out = tracks_;
}

bool Library::RemoveTrack(const std::string& utf8FilePath) {
    bool removed = false;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        const size_t before = tracks_.size();
        tracks_.erase(
            std::remove_if(tracks_.begin(), tracks_.end(), [&](const TrackItem& t) {
                return t.filePath == utf8FilePath;
            }),
            tracks_.end());
        removed = (tracks_.size() != before);
    }
    if (removed) {
        version_.fetch_add(1);
        SaveIndex();
    }
    return removed;
}

bool Library::SetTrackSkipped(const std::string& utf8FilePath, bool skipped) {
    bool updated = false;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        for (auto& t : tracks_) {
            if (t.filePath == utf8FilePath) {
                t.isSkipped = skipped;
                updated = true;
                break;
            }
        }
    }
    if (updated) {
        SaveIndex();
    }
    return updated;
}

bool Library::SetTrackRating(const std::string& utf8FilePath, int rating) {
    const int clamped = std::clamp(rating, 0, 10);
    bool updated = false;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        for (auto& t : tracks_) {
            if (t.filePath == utf8FilePath) {
                t.rating = clamped;
                updated = true;
                break;
            }
        }
    }
    if (updated) {
        SaveIndex();
    }
    return updated;
}

std::string Library::SaveCoverBytes(const unsigned char* data, size_t size) {
    if (!data || size < 64) return {};

    const uint64_t hash = Fnv1a64(data, size);
    const std::wstring outWide = coversDirWide_ + L"\\" + TextUtil::Utf8ToWide(Hex64(hash)) + L".jpg";
    const std::string outUtf8 = TextUtil::WideToUtf8(outWide);

    std::error_code ec;
    if (fs::exists(fs::path(outWide), ec)) {
        return outUtf8;
    }

    if (TextureCache::SaveThumbnailJpeg(data, size, outWide, 200)) {
        return outUtf8;
    }
    return {};
}

std::string Library::FindFolderCover(const std::wstring& dirPath) {
    static const wchar_t* kNames[] = {
        L"cover.jpg", L"cover.jpeg", L"cover.png",
        L"folder.jpg", L"folder.jpeg", L"folder.png",
        L"front.jpg", L"front.png"
    };

    std::error_code ec;
    const fs::path dir(dirPath);
    for (const wchar_t* name : kNames) {
        const fs::path candidate = dir / name;
        if (fs::exists(candidate, ec) && fs::is_regular_file(candidate, ec)) {
            const uint64_t fsz = fs::file_size(candidate, ec);
            if (!ec && fsz > 64 && fsz <= kMaxTagReadBytes) {
                FILE* f = _wfopen(candidate.c_str(), L"rb");
                if (f) {
                    std::vector<unsigned char> bytes(static_cast<size_t>(fsz));
                    const size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
                    std::fclose(f);
                    if (got == bytes.size()) {
                        return SaveCoverBytes(bytes.data(), bytes.size());
                    }
                }
            }
        }
    }
    return {};
}

TrackItem Library::ParseTrackFile(const std::wstring& filePathWide, uint64_t fileSizeBytes) {
    TrackItem t;
    const fs::path p(filePathWide);
    t.filePath = TextUtil::WideToUtf8(filePathWide);
    t.fileSizeBytes = fileSizeBytes;

    const std::string lowerExt = ToLowerAscii(TextUtil::WideToUtf8(p.extension().wstring()));
    ParsedTags tags;

    FILE* f = _wfopen(filePathWide.c_str(), L"rb");
    if (f) {
        if (lowerExt == ".flac") {
            ParseFlacMetadata(f, tags);
        } else {
            ParseId3Tags(f, fileSizeBytes, tags);
        }
        std::fclose(f);
    }

    t.title = TextUtil::Trim(tags.title);
    t.artist = TextUtil::Trim(tags.artist.empty() ? tags.albumArtist : tags.artist);
    t.album = TextUtil::Trim(tags.album);
    t.genre = TextUtil::Trim(tags.genre);
    t.year = tags.year;

    // Filename & parent folder fallbacks when tags are incomplete
    std::string stem = StripLeadingTrackNumber(TextUtil::Trim(TextUtil::WideToUtf8(p.stem().wstring())));
    if (t.title.empty()) {
        const size_t dash = stem.find(" - ");
        if (dash != std::string::npos && t.artist.empty()) {
            t.artist = TextUtil::Trim(stem.substr(0, dash));
            t.title = TextUtil::Trim(stem.substr(dash + 3));
        } else {
            t.title = stem;
        }
    }
    if (t.album.empty() && p.has_parent_path()) {
        const std::string parentName = TextUtil::Trim(TextUtil::WideToUtf8(p.parent_path().filename().wstring()));
        if (!parentName.empty()) {
            t.album = parentName;
        }
    }

    // Duration & audio stream quality
    int sampleRate = tags.sampleRate;
    int bitsPerSample = tags.bitsPerSample;
    if (lowerExt == ".flac" && tags.flacDurationSeconds > 0.0) {
        t.durationSeconds = tags.flacDurationSeconds;
    } else {
        AudioProbeInfo probe;
        if (AudioEngine::ProbeAudioInfo(t.filePath, probe)) {
            if (probe.durationSeconds > 0.0) t.durationSeconds = probe.durationSeconds;
            if (sampleRate == 0) sampleRate = probe.sampleRate;
            if (bitsPerSample == 0) bitsPerSample = probe.bitsPerSample;
        }
    }

    t.qualityText = FormatQuality(lowerExt, t.fileSizeBytes, t.durationSeconds, sampleRate, bitsPerSample);

    if (!tags.coverBytes.empty()) {
        t.coverPath = SaveCoverBytes(tags.coverBytes.data(), tags.coverBytes.size());
    }

    PopulateDerivedFields(t);
    return t;
}

void Library::ScanWorker(std::wstring folderWide) {
    struct FileEntry {
        std::wstring path;
        uint64_t size = 0;
    };

    std::vector<FileEntry> discovered;
    std::error_code ec;
    const fs::path root(folderWide);
    if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
        SetStatusText(u8"Папка недоступна");
        scanning_.store(false);
        return;
    }

    // Build lookup map of existing tracks so rescans skip unchanged files instantaneously.
    std::unordered_map<std::string, TrackItem> existingMap;
    std::unordered_map<std::wstring, std::string> folderCoverCache;
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        existingMap.reserve(tracks_.size());
        for (const auto& t : tracks_) {
            existingMap[t.filePath] = t;
        }
    }

    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         it != end;
         it.increment(ec)) {
        if (cancelRequested_.load()) {
            SetStatusText(u8"");
            scanning_.store(false);
            return;
        }
        if (ec) {
            ec.clear();
            continue;
        }
        if (!it->is_regular_file(ec)) {
            ec.clear();
            continue;
        }

        const std::string ext = ToLowerAscii(TextUtil::WideToUtf8(it->path().extension().wstring()));
        if (!IsSupportedAudioExt(ext)) continue;

        const uint64_t fsz = it->file_size(ec);
        if (ec) {
            ec.clear();
            continue;
        }
        discovered.push_back({ it->path().wstring(), fsz });
    }

    const size_t total = discovered.size();
    size_t processed = 0;
    size_t newlyAddedOrUpdated = 0;

    for (const auto& entry : discovered) {
        if (cancelRequested_.load()) break;

        ++processed;
        if (processed == 1 || processed % 10 == 0 || processed == total) {
            SetStatusText(u8"Сканирование: " + std::to_string(processed) + " / " + std::to_string(total));
        }

        const std::string utf8Path = TextUtil::WideToUtf8(entry.path);
        auto it = existingMap.find(utf8Path);
        if (it != existingMap.end() && it->second.fileSizeBytes == entry.size && !it->second.qualityText.empty()) {
            continue;
        }

        TrackItem parsed = ParseTrackFile(entry.path, entry.size);

        // Fallback to cover.jpg / folder.jpg in the same directory when embedded artwork is absent.
        if (parsed.coverPath.empty()) {
            const std::wstring dir = fs::path(entry.path).parent_path().wstring();
            auto cit = folderCoverCache.find(dir);
            if (cit == folderCoverCache.end()) {
                std::string found = FindFolderCover(dir);
                folderCoverCache[dir] = found;
                parsed.coverPath = std::move(found);
            } else {
                parsed.coverPath = cit->second;
            }
        }

        // Preserve existing user metadata (isSkipped & rating) when a track is re-parsed on rescan.
        if (it != existingMap.end()) {
            parsed.isSkipped = it->second.isSkipped;
            parsed.rating = it->second.rating;
        }

        existingMap[utf8Path] = std::move(parsed);
        ++newlyAddedOrUpdated;

        // Publish progressive snapshots every 150 new tracks so the table populates live.
        if (newlyAddedOrUpdated % 150 == 0) {
            std::vector<TrackItem> snapshot;
            snapshot.reserve(existingMap.size());
            for (const auto& kv : existingMap) {
                snapshot.push_back(kv.second);
            }
            std::sort(snapshot.begin(), snapshot.end(), [](const TrackItem& a, const TrackItem& b) {
                return a.titleLower < b.titleLower;
            });
            {
                std::lock_guard<std::mutex> lock(dataMutex_);
                tracks_ = std::move(snapshot);
            }
            version_.fetch_add(1);
        }
    }

    if (!cancelRequested_.load() && newlyAddedOrUpdated > 0) {
        std::vector<TrackItem> finalTracks;
        finalTracks.reserve(existingMap.size());
        for (auto& kv : existingMap) {
            finalTracks.push_back(std::move(kv.second));
        }
        std::sort(finalTracks.begin(), finalTracks.end(), [](const TrackItem& a, const TrackItem& b) {
            return a.titleLower < b.titleLower;
        });
        {
            std::lock_guard<std::mutex> lock(dataMutex_);
            tracks_ = std::move(finalTracks);
        }
        version_.fetch_add(1);
        SaveIndex();
    }

    SetStatusText("");
    scanning_.store(false);
}

std::vector<AlbumItem> Library::BuildAlbums(const std::vector<TrackItem>& tracks) {
    struct AlbumAgg {
        AlbumItem item;
    };

    std::unordered_map<std::string, AlbumAgg> map;
    map.reserve(tracks.size() / 6 + 16);

    for (const auto& t : tracks) {
        const std::string key = t.artistLower + "\n" + t.albumLower;
        auto it = map.find(key);
        if (it == map.end()) {
            AlbumAgg agg;
            agg.item.title = t.album;
            agg.item.artist = t.artist;
            agg.item.titleLower = t.albumLower;
            agg.item.artistLower = t.artistLower;
            agg.item.coverPath = t.coverPath;
            agg.item.year = t.year;
            agg.item.trackCount = 1;
            agg.item.totalDurationSeconds = t.durationSeconds;
            map.emplace(key, std::move(agg));
        } else {
            auto& item = it->second.item;
            item.trackCount += 1;
            item.totalDurationSeconds += t.durationSeconds;
            if (item.coverPath.empty() && !t.coverPath.empty()) {
                item.coverPath = t.coverPath;
            }
            if (item.year == 0 && t.year > 0) {
                item.year = t.year;
            }
        }
    }

    std::vector<AlbumItem> result;
    result.reserve(map.size());
    for (auto& kv : map) {
        auto& item = kv.second.item;
        if (item.year > 0) {
            item.subtitleText = std::to_string(item.year) + u8" • " + TextUtil::FormatTrackCountRu(static_cast<size_t>(item.trackCount));
        } else {
            item.subtitleText = TextUtil::FormatTrackCountRu(static_cast<size_t>(item.trackCount));
        }
        result.push_back(std::move(item));
    }

    std::sort(result.begin(), result.end(), [](const AlbumItem& a, const AlbumItem& b) {
        if (a.titleLower != b.titleLower) return a.titleLower < b.titleLower;
        return a.artistLower < b.artistLower;
    });

    return result;
}
