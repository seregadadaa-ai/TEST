#pragma once

#include "ArtistPage.h"
#include "Models.h"

#include <Windows.h>

#include <cstdint>
#include <functional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

class ArtistPhotoService;
class AudioEngine;
class Library;
class TextureCache;

struct ImFont;

class MusicPlayerUI {
public:
    MusicPlayerUI(AudioEngine& audio, Library& library, TextureCache& textures, ArtistPhotoService& artistPhotos);

    void Init(HWND hwnd);
    void SetWindowCallbacks(
        std::function<void(bool enableMini)> onToggleMiniMode,
        std::function<void()> onResetMiniSize,
        std::function<void()> onMinimizeWindow,
        std::function<void()> onCloseWindow);
    void Render();
    void OnTrackEnded();

private:
    struct NavEntry {
        ActiveTab tab = ActiveTab::Tracks;
        std::string albumTitleLower;
        std::string albumArtistLower;
        std::string artistLower;
    };

    void ApplyTheme();
    void LoadFonts();

    void SyncLibraryIfNeeded();
    void RebuildFilteredTracks();
    void SortFilteredTracks();
    void RebuildLookupMap();

    void RenderTopBar(float width);
    void RenderQueueSidebar(float width, float height);
    void RenderBottomBar(float width, float height);
    void RenderMiniPlayer(float width, float height);
    void RenderRepeatCountModal();
    void RenderRatingPopup();

    void RenderTracksTab();
    void RenderAlbumsTab();
    void RenderAlbumDetailTab();
    void RenderArtistDetailTab();

    void RenderTrackTable(const char* tableId, const std::vector<size_t>& indices, bool showArtist, bool showAlbum);
    void RenderTrackContextMenu(const TrackItem& track, const std::vector<size_t>& contextList, size_t trackIndex);
    void RenderCoverBox(const std::string& coverPath, float size, float rounding, const char* fallbackId);
    void RenderAlbumCardGrid(const char* id, const std::vector<AlbumItem>& albums, float cardWidth);

    void NavigateTo(const NavEntry& entry);
    void NavigateToAlbum(const std::string& albumTitle, const std::string& artistName);
    void NavigateToArtist(const std::string& artistName);
    void NavigateBack();

    void PlayTrackByIndex(size_t allTracksIdx, const std::vector<size_t>* newContext = nullptr);
    void PlayPrev();
    void PlayNext();
    void EnqueueTrack(const std::string& filePath);
    void EnqueueAlbum(const std::string& albumTitleLower, const std::string& artistLower);
    void EnqueueArtist(const std::string& artistLower);
    void PlayAlbumImmediately(const std::string& albumTitleLower, const std::string& artistLower);
    void PlayArtistImmediately(const std::string& artistLower);
    void ToggleTrackSkipped(const std::string& utf8FilePath, bool newSkipped);
    bool IsTrackSkipped(const std::string& utf8FilePath) const;
    void SetTrackRating(const std::string& utf8FilePath, int rating);
    int GetTrackRating(const std::string& utf8FilePath) const;
    void OpenRatingPopup(const std::string& utf8FilePath);

    std::string PickFolderDialog();
    void RevealInExplorer(const std::string& utf8FilePath);
    const TrackItem* FindTrackByPath(const std::string& utf8Path) const;

    HWND hwnd_ = nullptr;
    AudioEngine& audio_;
    Library& library_;
    TextureCache& textures_;
    ArtistPhotoService& artistPhotos_;

    std::function<void(bool enableMini)> onToggleMiniMode_;
    std::function<void()> onResetMiniSize_;
    std::function<void()> onMinimizeWindow_;
    std::function<void()> onCloseWindow_;
    bool isMiniMode_ = false;

    ImFont* fontBody_ = nullptr;
    ImFont* fontBold_ = nullptr;
    ImFont* fontHeader_ = nullptr;
    ImFont* fontSmall_ = nullptr;

    // Library snapshot (updated only when Library::GetVersion() changes)
    uint64_t libraryVersion_ = 0;
    std::vector<TrackItem> allTracks_;
    std::vector<AlbumItem> allAlbums_;
    std::unordered_map<std::string, size_t> pathToIndex_;

    // Filtered & sorted view indices into allTracks_
    std::vector<size_t> filteredTrackIndices_;
    std::vector<size_t> filteredAlbumIndices_;
    std::vector<size_t> detailTrackIndices_;
    std::vector<AlbumItem> detailArtistAlbums_;

    uint64_t filteredTotalBytes_ = 0;
    double filteredTotalDuration_ = 0.0;

    // UI state
    ActiveTab activeTab_ = ActiveTab::Tracks;
    std::vector<NavEntry> backStack_;
    std::string activeAlbumTitleLower_;
    std::string activeAlbumArtistLower_;
    std::string activeAlbumDisplayTitle_;
    std::string activeAlbumDisplayArtist_;
    std::string activeArtistLower_;
    std::string activeArtistDisplayName_;
    ArtistPage artistPage_;
    std::unordered_map<std::string, int> lastSelectedAlbumTrackByKey_;
    bool pendingAlbumDetailScroll_ = false;

    std::string searchText_;
    std::string searchLower_;
    bool focusSearchRequested_ = false;

    SortMode sortMode_ = SortMode::TitleAsc;
    RowScale rowScale_ = RowScale::Medium;

    // Playback queue & context
    std::vector<std::string> queuePaths_;
    std::vector<std::string> playbackContextPaths_;
    std::string currentPlayingPath_;

    // Playback repeat & order modes
    bool repeatOffActive_ = true;
    int repeatRemaining_ = 0;
    int repeatEditValue_ = 0;
    bool openRepeatModalRequested_ = false;
    bool focusRepeatInput_ = false;
    bool shuffleEnabled_ = false;
    std::mt19937 rng_;

    // Track rating popup
    std::string ratingPopupTrackPath_;
    bool openRatingPopupRequested_ = false;

    // Seek & volume guards
    bool isSeeking_ = false;
    float seekPreviewSec_ = 0.0f;
    float volume_ = 0.75f;
    float lastNonZeroVolume_ = 0.75f;
    bool muted_ = false;
};
