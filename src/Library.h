#pragma once

#include "Models.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Library {
public:
    Library();
    ~Library();

    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;

    // Creates %LocalAppData%\MusicPlayer\ and Covers\ folders and reads library.json fast (< 5 ms).
    void LoadIndex();
    void SaveIndex();

    // Starts recursive background scan of utf8Folder (non-blocking).
    void StartScanFolder(const std::string& utf8Folder);
    void CancelScan();

    bool IsScanning() const { return scanning_.load(); }
    uint64_t GetVersion() const { return version_.load(); }
    std::string GetStatusText() const;

    void GetTracksSnapshot(std::vector<TrackItem>& out) const;
    bool RemoveTrack(const std::string& utf8FilePath);
    bool SetTrackSkipped(const std::string& utf8FilePath, bool skipped);
    bool SetTrackRating(const std::string& utf8FilePath, int rating);

    static std::vector<AlbumItem> BuildAlbums(const std::vector<TrackItem>& tracks);

private:
    void EnsureDirectories();
    void ScanWorker(std::wstring folderWide);
    std::string SaveCoverBytes(const unsigned char* data, size_t size);
    std::string FindFolderCover(const std::wstring& dirPath);
    TrackItem ParseTrackFile(const std::wstring& filePathWide, uint64_t fileSizeBytes);
    void SetStatusText(const std::string& text);

    std::wstring appDirWide_;
    std::wstring coversDirWide_;
    std::wstring indexPathWide_;

    mutable std::mutex dataMutex_;
    std::vector<TrackItem> tracks_;

    mutable std::mutex statusMutex_;
    std::string statusText_;

    std::atomic<uint64_t> version_{ 1 };
    std::atomic<bool> scanning_{ false };
    std::atomic<bool> cancelRequested_{ false };
    std::thread scanThread_;
};
