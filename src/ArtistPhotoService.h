#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

// Background WinHTTP artist photo fetcher using Deezer's open API (no API keys required).
// Caches downloaded photos under %LocalAppData%\MusicPlayer\Artists\{safe_artist_name}.jpg.
class ArtistPhotoService {
public:
    ArtistPhotoService();
    ~ArtistPhotoService();

    ArtistPhotoService(const ArtistPhotoService&) = delete;
    ArtistPhotoService& operator=(const ArtistPhotoService&) = delete;

    void Init();
    void Shutdown();

    // Non-blocking: returns local cached JPEG path if ready, otherwise enqueues a background fetch and returns "".
    std::string GetOrRequestPhotoPath(const std::string& artistName);

private:
    void EnsureCacheDir();
    void WorkerLoop();
    bool DownloadArtistPhoto(const std::string& artistName, const std::wstring& outPathWide);
    std::wstring BuildCachePathWide(const std::string& artistName) const;

    static std::string UrlEncodeUtf8(const std::string& value);
    static std::wstring SanitizeArtistFileName(const std::string& artistName);
    static bool HttpGetBytes(const std::wstring& urlWide, std::string& outBytes, size_t maxBytes);

    std::wstring artistsDirWide_;

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<std::string> pendingQueue_;
    std::unordered_set<std::string> requestedKeys_;
    std::unordered_map<std::string, std::string> resolvedPaths_;

    std::atomic<bool> initialized_{ false };
    std::atomic<bool> stopRequested_{ false };
    std::thread workerThread_;
};
