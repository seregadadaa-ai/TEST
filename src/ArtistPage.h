#pragma once

#include "Models.h"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

class TextureCache;
struct ImFont;

struct ArtistPageFonts {
    ImFont* body = nullptr;
    ImFont* bold = nullptr;
    ImFont* header = nullptr;
    ImFont* smallFont = nullptr;
};

struct ArtistPageCallbacks {
    std::function<void()> onBack;
    std::function<void(const std::string& filePath, const std::vector<std::string>& contextPaths)> onPlayTrack;
    std::function<void(const std::vector<std::string>& allArtistPaths)> onPlayAll;
    std::function<void(const std::vector<std::string>& allArtistPaths)> onEnqueueAll;
    std::function<void()> onSkipCurrent;
};

class ArtistPage {
public:
    // Builds all artist albums, tracks, genres, top tracks, and summary once in memory (0 ms per-frame cost).
    void Open(const std::string& artistName, const std::vector<TrackItem>& allTracks);
    void Clear();

    void Render(
        TextureCache& textures,
        const std::string& currentPlayingPath,
        const ArtistPageFonts& fonts,
        const ArtistPageCallbacks& callbacks);

    bool IsOpen() const { return isOpen_; }
    const std::string& GetArtistName() const { return artistName_; }
    const std::string& GetArtistLower() const { return artistLower_; }
    bool IsTrackSkipped(const std::string& filePath) const;

private:
    struct ArtistAlbumGroup {
        std::string title;
        std::string titleLower;
        std::string coverPath;
        int year = 0;
        std::vector<TrackItem> tracks;
        std::vector<std::string> trackPaths;
        std::string countLabel;
    };

    void DrawCover(
        TextureCache& textures,
        const std::string& coverPath,
        float x, float y, float size,
        float rounding,
        uint32_t tint,
        uint32_t borderCol,
        float borderThickness);

    bool isOpen_ = false;
    std::string artistName_;
    std::string artistLower_;
    std::string avatarCoverPath_;
    std::string albumsHeaderLabel_;
    std::string albumCountText_;
    std::string trackCountText_;
    std::string totalDurationText_;
    std::string genresText_;

    std::vector<ArtistAlbumGroup> albums_;
    std::vector<TrackItem> topTracks_;
    std::vector<std::string> allTrackPaths_;
    std::unordered_set<std::string> skippedPaths_;

    int selectedAlbumIdx_ = 0;
};
