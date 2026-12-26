#include "ArtistPage.h"

#include "TextureCache.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <unordered_map>

namespace {

constexpr ImVec4 ColBgMain      = ImVec4(0.059f, 0.078f, 0.102f, 1.00f); // #0F141A
constexpr ImVec4 ColBgBanner    = ImVec4(0.075f, 0.102f, 0.141f, 1.00f); // #131A24
constexpr ImVec4 ColBgCard      = ImVec4(0.094f, 0.125f, 0.165f, 1.00f); // #18202A
constexpr ImVec4 ColBgCardHover = ImVec4(0.133f, 0.176f, 0.231f, 1.00f); // #222D3B
constexpr ImVec4 ColBgCardSel   = ImVec4(0.106f, 0.165f, 0.243f, 1.00f); // #1B2A3E
constexpr ImVec4 ColBorder      = ImVec4(0.145f, 0.192f, 0.255f, 1.00f); // #253141
constexpr ImVec4 ColBorderSoft  = ImVec4(0.180f, 0.235f, 0.306f, 1.00f); // #2E3C4E
constexpr ImVec4 ColAccent      = ImVec4(0.231f, 0.510f, 0.965f, 1.00f); // #3B82F6
constexpr ImVec4 ColAccentHover = ImVec4(0.376f, 0.647f, 0.980f, 1.00f); // #60A5FA
constexpr ImVec4 ColTextPrimary = ImVec4(0.957f, 0.957f, 0.961f, 1.00f); // #F4F4F5
constexpr ImVec4 ColTextSecond  = ImVec4(0.557f, 0.608f, 0.682f, 1.00f); // #8E9BAE
constexpr ImVec4 ColTextMuted   = ImVec4(0.420f, 0.494f, 0.592f, 1.00f); // #6B7E97

inline ImU32 ToU32(const ImVec4& c) {
    return ImGui::ColorConvertFloat4ToU32(c);
}

inline ImTextureID ToImTex(ID3D11ShaderResourceView* srv) {
    return static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(srv));
}

std::string FormatCompactHoursMinsRu(double totalSeconds) {
    const long long totalMinutes = static_cast<long long>(std::round(std::max(0.0, totalSeconds) / 60.0));
    const long long hrs = totalMinutes / 60;
    const long long mins = totalMinutes % 60;
    if (hrs > 0) {
        return std::to_string(hrs) + u8"ч " + std::to_string(mins) + u8"м";
    }
    return std::to_string(mins) + u8"м";
}

void DrawVectorNote(ImDrawList* dl, ImVec2 center, float size, ImU32 color) {
    const float r = size * 0.14f;
    const float dx = size * 0.18f;
    const float topY = center.y - size * 0.24f;
    const float botY = center.y + size * 0.18f;
    dl->AddCircleFilled(ImVec2(center.x - dx, botY), r, color, 12);
    dl->AddCircleFilled(ImVec2(center.x + dx, botY - size * 0.05f), r, color, 12);
    const float thick = std::max(1.5f, size * 0.075f);
    dl->AddLine(ImVec2(center.x - dx + r * 0.8f, botY), ImVec2(center.x - dx + r * 0.8f, topY + size * 0.05f), color, thick);
    dl->AddLine(ImVec2(center.x + dx + r * 0.8f, botY - size * 0.05f), ImVec2(center.x + dx + r * 0.8f, topY), color, thick);
    dl->AddQuadFilled(
        ImVec2(center.x - dx + r * 0.7f, topY + size * 0.04f),
        ImVec2(center.x + dx + r * 0.9f, topY - size * 0.01f),
        ImVec2(center.x + dx + r * 0.9f, topY + size * 0.09f),
        ImVec2(center.x - dx + r * 0.7f, topY + size * 0.14f),
        color);
}

void DrawVectorPlay(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    dl->AddTriangleFilled(
        ImVec2(center.x - r * 0.55f, center.y - r * 0.78f),
        ImVec2(center.x + r * 0.86f, center.y),
        ImVec2(center.x - r * 0.55f, center.y + r * 0.78f),
        color);
}

void DrawVectorPlus(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    dl->AddLine(ImVec2(center.x - r, center.y), ImVec2(center.x + r, center.y), color, 1.8f);
    dl->AddLine(ImVec2(center.x, center.y - r), ImVec2(center.x, center.y + r), color, 1.8f);
}

void DrawVectorBackArrow(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    dl->AddLine(ImVec2(center.x - r * 0.72f, center.y), ImVec2(center.x + r * 0.78f, center.y), color, 1.7f);
    dl->AddLine(ImVec2(center.x - r * 0.72f, center.y), ImVec2(center.x - r * 0.14f, center.y - r * 0.56f), color, 1.7f);
    dl->AddLine(ImVec2(center.x - r * 0.72f, center.y), ImVec2(center.x - r * 0.14f, center.y + r * 0.56f), color, 1.7f);
}

void AddClippedText(ImDrawList* dl, ImFont* font, float fontSize, ImVec2 pos, float maxW, ImU32 color, const char* text) {
    if (!text || maxW <= 2.0f) return;
    const ImVec4 clip(pos.x, pos.y - 1.0f, pos.x + maxW, pos.y + fontSize + 5.0f);
    dl->AddText(font, fontSize, pos, color, text, nullptr, 0.0f, &clip);
}

void SplitAndAddGenres(const std::string& raw, std::unordered_set<std::string>& seenLower, std::vector<std::string>& ordered) {
    if (raw.empty()) return;
    size_t start = 0;
    while (start < raw.size()) {
        size_t sep = raw.find_first_of(";,/", start);
        std::string token = (sep == std::string::npos)
            ? raw.substr(start)
            : raw.substr(start, sep - start);
        token = TextUtil::Trim(token);
        if (!token.empty()) {
            const std::string lower = TextUtil::ToLowerUtf8(token);
            if (seenLower.insert(lower).second) {
                ordered.push_back(std::move(token));
            }
        }
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
}

} // namespace

void ArtistPage::Clear() {
    isOpen_ = false;
    artistName_.clear();
    artistLower_.clear();
    avatarCoverPath_.clear();
    albumsHeaderLabel_.clear();
    albumCountText_.clear();
    trackCountText_.clear();
    totalDurationText_.clear();
    genresText_.clear();
    albums_.clear();
    topTracks_.clear();
    allTrackPaths_.clear();
    selectedAlbumIdx_ = 0;
}

bool ArtistPage::IsTrackSkipped(const std::string& filePath) const {
    return skippedPaths_.find(filePath) != skippedPaths_.end();
}

void ArtistPage::Open(const std::string& artistName, const std::vector<TrackItem>& allTracks) {
    artistName_ = artistName.empty() ? u8"Неизвестный исполнитель" : artistName;
    artistLower_ = TextUtil::ToLowerUtf8(artistName_);
    avatarCoverPath_.clear();
    albums_.clear();
    topTracks_.clear();
    allTrackPaths_.clear();
    selectedAlbumIdx_ = 0;

    std::unordered_map<std::string, size_t> albumMap;
    std::unordered_set<std::string> seenGenresLower;
    std::vector<std::string> uniqueGenres;
    double totalSeconds = 0.0;
    size_t totalTrackCount = 0;

    for (const auto& t : allTracks) {
        if (t.artistLower != artistLower_) continue;

        ++totalTrackCount;
        totalSeconds += t.durationSeconds;
        allTrackPaths_.push_back(t.filePath);
        SplitAndAddGenres(t.genre, seenGenresLower, uniqueGenres);

        if (avatarCoverPath_.empty() && !t.coverPath.empty()) {
            avatarCoverPath_ = t.coverPath;
        }

        auto it = albumMap.find(t.albumLower);
        if (it == albumMap.end()) {
            ArtistAlbumGroup grp;
            grp.title = t.album;
            grp.titleLower = t.albumLower;
            grp.coverPath = t.coverPath;
            grp.year = t.year;
            grp.tracks.push_back(t);
            albumMap.emplace(t.albumLower, albums_.size());
            albums_.push_back(std::move(grp));
        } else {
            auto& grp = albums_[it->second];
            grp.tracks.push_back(t);
            if (grp.coverPath.empty() && !t.coverPath.empty()) {
                grp.coverPath = t.coverPath;
            }
            if (grp.year == 0 && t.year > 0) {
                grp.year = t.year;
            }
        }
    }

    // Sort albums alphabetically and sort tracks inside each album naturally
    std::sort(albums_.begin(), albums_.end(), [](const ArtistAlbumGroup& a, const ArtistAlbumGroup& b) {
        return a.titleLower < b.titleLower;
    });

    for (auto& grp : albums_) {
        std::sort(grp.tracks.begin(), grp.tracks.end(), [](const TrackItem& a, const TrackItem& b) {
            return a.titleLower < b.titleLower;
        });
        grp.trackPaths.clear();
        grp.trackPaths.reserve(grp.tracks.size());
        for (const auto& t : grp.tracks) {
            grp.trackPaths.push_back(t.filePath);
        }
        grp.countLabel = TextUtil::FormatTrackCountRu(grp.tracks.size());
    }

    // Prefer first album cover as avatar so it visually aligns with the carousel
    if (!albums_.empty() && !albums_.front().coverPath.empty()) {
        avatarCoverPath_ = albums_.front().coverPath;
    }

    // Build top tracks (first 10 unique tracks alphabetically, matching screenshot)
    topTracks_.reserve(std::min<size_t>(10, totalTrackCount));
    for (const auto& t : allTracks) {
        if (t.artistLower != artistLower_) continue;
        topTracks_.push_back(t);
    }
    std::sort(topTracks_.begin(), topTracks_.end(), [](const TrackItem& a, const TrackItem& b) {
        return a.titleLower < b.titleLower;
    });
    if (topTracks_.size() > 8) {
        topTracks_.resize(8);
    }

    // Build preformatted labels (0 allocations during Render)
    albumsHeaderLabel_ = u8"АЛЬБОМЫ — " + std::to_string(albums_.size());
    albumCountText_ = std::to_string(albums_.size());
    trackCountText_ = std::to_string(totalTrackCount);
    totalDurationText_ = FormatCompactHoursMinsRu(totalSeconds);

    if (uniqueGenres.empty()) {
        genresText_ = u8"Не указан";
    } else {
        std::sort(uniqueGenres.begin(), uniqueGenres.end(), [](const std::string& a, const std::string& b) {
            return TextUtil::ToLowerUtf8(a) < TextUtil::ToLowerUtf8(b);
        });
        genresText_.clear();
        for (size_t i = 0; i < uniqueGenres.size(); ++i) {
            if (i > 0) genresText_ += u8" • ";
            genresText_ += uniqueGenres[i];
        }
    }

    isOpen_ = true;
}

void ArtistPage::DrawCover(
    TextureCache& textures,
    const std::string& coverPath,
    float x, float y, float size,
    float rounding,
    uint32_t tint,
    uint32_t borderCol,
    float borderThickness) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pMin(x, y);
    const ImVec2 pMax(x + size, y + size);
    ID3D11ShaderResourceView* srv = textures.GetOrRequest(coverPath);

    if (srv) {
        dl->AddImageRounded(ToImTex(srv), pMin, pMax, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), tint, rounding);
    } else {
        // Darken placeholder softly when drawn behind the active cover
        const ImU32 bgCol = (tint == IM_COL32_WHITE) ? ToU32(ColBgCard) : IM_COL32(20, 27, 36, 230);
        dl->AddRectFilled(pMin, pMax, bgCol, rounding);
        DrawVectorNote(dl, ImVec2(x + size * 0.5f, y + size * 0.5f), size * 0.52f, ToU32(ColTextMuted));
    }

    if (borderCol != 0 && borderThickness > 0.0f) {
        dl->AddRect(pMin, pMax, borderCol, rounding, 0, borderThickness);
    }
}

void ArtistPage::Render(
    TextureCache& textures,
    const std::string& currentPlayingPath,
    const ArtistPageFonts& fonts,
    const ArtistPageCallbacks& callbacks) {
    if (!isOpen_) return;

    ImFont* fBody   = fonts.body ? fonts.body : ImGui::GetFont();
    ImFont* fBold   = fonts.bold ? fonts.bold : fBody;
    ImFont* fHeader = fonts.header ? fonts.header : fBold;
    ImFont* fSmall  = fonts.smallFont ? fonts.smallFont : fBody;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##ArtistPageRoot", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    const float padX = 16.0f;
    const float padY = 12.0f;
    const float totalW = ImGui::GetContentRegionAvail().x;
    const float totalH = ImGui::GetContentRegionAvail().y;
    const float innerW = std::max(320.0f, totalW - padX * 2.0f);

    // =========================================================================
    // 1. TOP HEADER BANNER (Avatar 64x64 circle | Name + Buttons | Back Button)
    // =========================================================================
    const float bannerH = 98.0f;
    ImGui::SetCursorPos(ImVec2(padX, padY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgBanner);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::BeginChild("##ArtistHeaderBanner", ImVec2(innerW, bannerH), ImGuiChildFlags_Border,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    ImDrawList* bdl = ImGui::GetWindowDrawList();
    const ImVec2 bPos = ImGui::GetWindowPos();

    // Circular avatar 64x64
    const float avatarSize = 64.0f;
    const float avatarX = bPos.x + 20.0f;
    const float avatarY = bPos.y + (bannerH - avatarSize) * 0.5f;
    DrawCover(textures, avatarCoverPath_, avatarX, avatarY, avatarSize, avatarSize * 0.5f,
        IM_COL32_WHITE, ToU32(ColBorderSoft), 1.5f);

    // Artist Name
    const float nameX = avatarX + avatarSize + 18.0f;
    const float maxNameW = std::max(120.0f, innerW - (avatarSize + 210.0f));
    AddClippedText(bdl, fHeader, 24.0f, ImVec2(nameX, bPos.y + 18.0f), maxNameW, ToU32(ColTextPrimary), artistName_.c_str());

    // Action buttons: "▶ Слушать всё" + "+"
    const float btnY = 52.0f;
    ImGui::SetCursorPos(ImVec2(20.0f + avatarSize + 18.0f, btnY));
    ImGui::PushStyleColor(ImGuiCol_Button, ColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColAccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccent);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushFont(fBold);
    if (ImGui::Button(u8"    Слушать всё", ImVec2(138.0f, 30.0f))) {
        if (callbacks.onPlayAll && !allTrackPaths_.empty()) {
            callbacks.onPlayAll(allTrackPaths_);
        }
    }
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    DrawVectorPlay(bdl, ImVec2(nameX + 19.0f, bPos.y + btnY + 15.0f), 5.5f, IM_COL32_WHITE);

    ImGui::SetCursorPos(ImVec2(20.0f + avatarSize + 18.0f + 146.0f, btnY));
    ImGui::PushStyleColor(ImGuiCol_Button, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    if (ImGui::Button("##EnqueueArtistPlus", ImVec2(32.0f, 30.0f))) {
        if (callbacks.onEnqueueAll && !allTrackPaths_.empty()) {
            callbacks.onEnqueueAll(allTrackPaths_);
        }
    }
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    DrawVectorPlus(bdl, ImVec2(nameX + 146.0f + 16.0f, bPos.y + btnY + 15.0f), 5.2f, ToU32(ColTextPrimary));
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip(u8"Добавить все треки в очередь");
    }

    // Back button top-right: "← Назад к трекам"
    const float backBtnW = 148.0f;
    const float backBtnX = innerW - backBtnW - 18.0f;
    ImGui::SetCursorPos(ImVec2(backBtnX, 16.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushFont(fSmall);
    if (ImGui::Button(u8"    Назад к трекам", ImVec2(backBtnW, 28.0f))) {
        if (callbacks.onBack) callbacks.onBack();
    }
    ImGui::PopFont();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    DrawVectorBackArrow(bdl, ImVec2(bPos.x + backBtnX + 16.0f, bPos.y + 30.0f), 5.2f, ToU32(ColTextSecond));

    ImGui::EndChild();

    // =========================================================================
    // 2. THREE-COLUMN WORKSPACE (Albums Left | Carousel+Tracks Center | Info Right)
    // =========================================================================
    const float bodyY = padY + bannerH + 14.0f;
    const float bodyH = std::max(140.0f, totalH - bodyY - 12.0f);
    const float colGap = 14.0f;

    const float leftW = std::clamp(innerW * 0.24f, 200.0f, 248.0f);
    const float rightW = std::clamp(innerW * 0.27f, 230.0f, 290.0f);
    const float centerW = std::max(240.0f, innerW - leftW - rightW - colGap * 2.0f);

    if (selectedAlbumIdx_ < 0 || selectedAlbumIdx_ >= static_cast<int>(albums_.size())) {
        selectedAlbumIdx_ = 0;
    }

    // ---- LEFT COLUMN: АЛЬБОМЫ — N ----
    ImGui::SetCursorPos(ImVec2(padX, bodyY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##ArtistLeftCol", ImVec2(leftW, bodyH), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();

    ImGui::SetCursorPos(ImVec2(2.0f, 0.0f));
    ImGui::PushFont(fSmall);
    ImGui::TextColored(ColTextMuted, "%s", albumsHeaderLabel_.c_str());
    ImGui::PopFont();

    ImGui::SetCursorPos(ImVec2(0.0f, 24.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##ArtistAlbumsList", ImVec2(leftW, std::max(60.0f, bodyH - 24.0f)), ImGuiChildFlags_None);
    ImGui::PopStyleColor();

    ImDrawList* ldl = ImGui::GetWindowDrawList();
    const float cardH = 54.0f;
    const float cardGap = 6.0f;
    for (int i = 0; i < static_cast<int>(albums_.size()); ++i) {
        const auto& grp = albums_[static_cast<size_t>(i)];
        const bool isSelected = (i == selectedAlbumIdx_);

        ImGui::PushID(i);
        const ImVec2 cMin = ImGui::GetCursorScreenPos();
        const float cW = std::max(80.0f, ImGui::GetContentRegionAvail().x - 4.0f);
        if (ImGui::InvisibleButton("##AlbCard", ImVec2(cW, cardH))) {
            selectedAlbumIdx_ = i;
        }
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 cMax(cMin.x + cW, cMin.y + cardH);

        const ImVec4 fillCol = isSelected ? ColBgCardSel : (hovered ? ColBgCardHover : ColBgCard);
        const ImVec4 brdCol = isSelected ? ColAccent : (hovered ? ColBorderSoft : ColBorder);
        ldl->AddRectFilled(cMin, cMax, ToU32(fillCol), 8.0f);
        ldl->AddRect(cMin, cMax, ToU32(brdCol), 8.0f, 0, isSelected ? 1.5f : 1.0f);

        DrawCover(textures, grp.coverPath, cMin.x + 8.0f, cMin.y + 7.0f, 40.0f, 5.0f, IM_COL32_WHITE, 0, 0.0f);
        AddClippedText(ldl, fBold, 14.0f, ImVec2(cMin.x + 58.0f, cMin.y + 10.0f), cW - 66.0f,
            ToU32(isSelected ? ColTextPrimary : ColTextPrimary), grp.title.c_str());
        AddClippedText(ldl, fSmall, 12.5f, ImVec2(cMin.x + 58.0f, cMin.y + 29.0f), cW - 66.0f,
            ToU32(ColTextMuted), grp.countLabel.c_str());

        ImGui::Dummy(ImVec2(0.0f, cardGap - 2.0f));
        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::EndChild();

    // ---- CENTER COLUMN: 3D Carousel Showcase + Album Tracklist ----
    const float centerX = padX + leftW + colGap;
    ImGui::SetCursorPos(ImVec2(centerX, bodyY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgBanner);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::BeginChild("##ArtistCenterCard", ImVec2(centerW, bodyH), ImGuiChildFlags_Border,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    if (albums_.empty()) {
        ImGui::SetCursorPos(ImVec2(24.0f, bodyH * 0.42f));
        ImGui::PushFont(fBody);
        ImGui::TextColored(ColTextSecond, u8"У этого исполнителя пока нет треков в библиотеке.");
        ImGui::PopFont();
    } else {
        const int nAlb = static_cast<int>(albums_.size());
        const auto& activeAlb = albums_[static_cast<size_t>(selectedAlbumIdx_)];
        ImDrawList* cdl = ImGui::GetWindowDrawList();
        const ImVec2 winPos = ImGui::GetWindowPos();

        const float showcaseH = 224.0f;
        const float cx = winPos.x + centerW * 0.5f;
        const float centerCoverSz = 150.0f;
        const float centerCoverY = winPos.y + 24.0f;
        const float midY = centerCoverY + centerCoverSz * 0.5f;

        auto wrapIdx = [nAlb](int idx) -> int {
            return ((idx % nAlb) + nAlb) % nAlb;
        };

        // Far-left & far-right subtle depth covers when >= 5 albums (matches screenshot 5-cover fan)
        if (nAlb >= 5) {
            const float farSz = 86.0f;
            const float farOffset = 148.0f;
            const int farLeftIdx = wrapIdx(selectedAlbumIdx_ - 2);
            const int farRightIdx = wrapIdx(selectedAlbumIdx_ + 2);
            const ImU32 farTint = IM_COL32(115, 115, 115, 185);
            DrawCover(textures, albums_[static_cast<size_t>(farLeftIdx)].coverPath,
                cx - farOffset - farSz * 0.5f, midY - farSz * 0.5f, farSz, 6.0f, farTint, IM_COL32(36, 48, 63, 180), 1.0f);
            DrawCover(textures, albums_[static_cast<size_t>(farRightIdx)].coverPath,
                cx + farOffset - farSz * 0.5f, midY - farSz * 0.5f, farSz, 6.0f, farTint, IM_COL32(36, 48, 63, 180), 1.0f);
        }

        // Near-left & near-right clickable side covers (~112x112, dimmed tint)
        int prevIdx = -1;
        int nextIdx = -1;
        const float sideSz = 112.0f;
        const float sideOffset = 94.0f;
        const ImU32 sideTint = IM_COL32(160, 160, 160, 220);

        if (nAlb >= 2) {
            prevIdx = wrapIdx(selectedAlbumIdx_ - 1);
            const float lx = cx - sideOffset - sideSz * 0.5f;
            const float ly = midY - sideSz * 0.5f;
            DrawCover(textures, albums_[static_cast<size_t>(prevIdx)].coverPath,
                lx, ly, sideSz, 7.0f, sideTint, IM_COL32(45, 60, 78, 220), 1.0f);
        }
        if (nAlb >= 3) {
            nextIdx = wrapIdx(selectedAlbumIdx_ + 1);
            const float rx = cx + sideOffset - sideSz * 0.5f;
            const float ry = midY - sideSz * 0.5f;
            DrawCover(textures, albums_[static_cast<size_t>(nextIdx)].coverPath,
                rx, ry, sideSz, 7.0f, sideTint, IM_COL32(45, 60, 78, 220), 1.0f);
        }

        // Center active cover (150x150, rounding 8px, subtle outer shadow ring)
        const float mainX = cx - centerCoverSz * 0.5f;
        cdl->AddRectFilled(
            ImVec2(mainX - 3.0f, centerCoverY + 4.0f),
            ImVec2(mainX + centerCoverSz + 3.0f, centerCoverY + centerCoverSz + 8.0f),
            IM_COL32(0, 0, 0, 110), 10.0f);
        DrawCover(textures, activeAlb.coverPath,
            mainX, centerCoverY, centerCoverSz, 8.0f, IM_COL32_WHITE, ToU32(ColBorderSoft), 1.2f);

        // Hitboxes for clicking left/right side covers (placed outside center cover overlap)
        if (prevIdx >= 0) {
            const float hitW = std::max(36.0f, mainX - (cx - sideOffset - sideSz * 0.5f));
            ImGui::SetCursorScreenPos(ImVec2(cx - sideOffset - sideSz * 0.5f, midY - sideSz * 0.5f));
            if (ImGui::InvisibleButton("##CarouselPrev", ImVec2(hitW, sideSz))) {
                selectedAlbumIdx_ = prevIdx;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s", albums_[static_cast<size_t>(prevIdx)].title.c_str());
            }
        }
        if (nextIdx >= 0) {
            const float hitStart = mainX + centerCoverSz;
            const float hitEnd = cx + sideOffset + sideSz * 0.5f;
            const float hitW = std::max(36.0f, hitEnd - hitStart);
            ImGui::SetCursorScreenPos(ImVec2(hitStart, midY - sideSz * 0.5f));
            if (ImGui::InvisibleButton("##CarouselNext", ImVec2(hitW, sideSz))) {
                selectedAlbumIdx_ = nextIdx;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s", albums_[static_cast<size_t>(nextIdx)].title.c_str());
            }
        }

        // Centered selected album title below center cover
        ImGui::PushFont(fBold);
        const ImVec2 titleSz = ImGui::CalcTextSize(activeAlb.title.c_str());
        const float maxTitleW = centerW - 36.0f;
        const float titleDrawX = winPos.x + (centerW - std::min(titleSz.x, maxTitleW)) * 0.5f;
        AddClippedText(cdl, fBold, 16.5f, ImVec2(titleDrawX, centerCoverY + centerCoverSz + 14.0f),
            maxTitleW, ToU32(ColTextPrimary), activeAlb.title.c_str());
        ImGui::PopFont();

        // Divider line above tracklist
        cdl->AddLine(
            ImVec2(winPos.x + 14.0f, winPos.y + showcaseH - 6.0f),
            ImVec2(winPos.x + centerW - 14.0f, winPos.y + showcaseH - 6.0f),
            ToU32(ColBorder), 1.0f);

        // Selected album tracklist
        ImGui::SetCursorPos(ImVec2(10.0f, showcaseH));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::BeginChild("##ArtistAlbumTracks", ImVec2(centerW - 20.0f, std::max(60.0f, bodyH - showcaseH - 10.0f)), ImGuiChildFlags_None);
        ImGui::PopStyleColor();

        ImDrawList* tdl = ImGui::GetWindowDrawList();
        const auto& currentAlb = albums_[static_cast<size_t>(selectedAlbumIdx_)];
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(currentAlb.tracks.size()), 38.0f);
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const TrackItem& tr = currentAlb.tracks[static_cast<size_t>(row)];
                const bool isPlaying = (!currentPlayingPath.empty() && tr.filePath == currentPlayingPath);
                const bool isSkipped = IsTrackSkipped(tr.filePath);

                ImGui::PushID(row);
                const ImVec2 rMin = ImGui::GetCursorScreenPos();
                const float rW = std::max(120.0f, ImGui::GetContentRegionAvail().x - 4.0f);
                const float rH = 36.0f;

                const float durW = 48.0f;
                const float skipW = 46.0f;
                const float skipH = 22.0f;
                const float skipX = rMin.x + rW - durW - skipW - 10.0f;
                const float skipY = rMin.y + (rH - skipH) * 0.5f;

                // Row click plays immediately (stops before Skip button so clicking Skip won't re-trigger play)
                const float rowPlayW = std::max(60.0f, skipX - rMin.x - 6.0f);
                if (ImGui::InvisibleButton("##TrackRowPlay", ImVec2(rowPlayW, rH))) {
                    if (callbacks.onPlayTrack) {
                        callbacks.onPlayTrack(tr.filePath, currentAlb.trackPaths);
                    }
                }
                const bool rowHover = ImGui::IsItemHovered();

                // Draw row background spanning entire width
                const ImVec2 rMax(rMin.x + rW, rMin.y + rH);
                if (isPlaying) {
                    tdl->AddRectFilled(rMin, rMax, ToU32(ColBgCardSel), 6.0f);
                } else if (rowHover) {
                    tdl->AddRectFilled(rMin, rMax, ToU32(ColBgCardHover), 6.0f);
                }

                // Track number
                char numBuf[16];
                std::snprintf(numBuf, sizeof(numBuf), "%d", row + 1);
                AddClippedText(tdl, fSmall, 13.0f, ImVec2(rMin.x + 10.0f, rMin.y + 11.0f), 26.0f,
                    ToU32(isPlaying ? ColAccentHover : ColTextMuted), numBuf);

                // Track title
                const ImVec4 titleCol = isPlaying ? ColAccentHover : (isSkipped ? ColTextMuted : ColTextPrimary);
                AddClippedText(tdl, isPlaying ? fBold : fBody, 14.5f, ImVec2(rMin.x + 38.0f, rMin.y + 10.0f),
                    std::max(40.0f, rowPlayW - 44.0f), ToU32(titleCol), tr.title.c_str());

                // "Skip" button badge
                ImGui::SetCursorScreenPos(ImVec2(skipX, skipY));
                ImGui::PushStyleColor(ImGuiCol_Button, isSkipped ? ColAccent : ColBgCard);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, isSkipped ? ColAccentHover : ColBgCardHover);
                ImGui::PushStyleColor(ImGuiCol_Border, isSkipped ? ColAccent : ColBorderSoft);
                ImGui::PushStyleColor(ImGuiCol_Text, isSkipped ? ImVec4(1, 1, 1, 1) : ColTextSecond);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
                ImGui::PushFont(fSmall);
                if (ImGui::Button("Skip", ImVec2(skipW, skipH))) {
                    if (isPlaying && callbacks.onSkipCurrent) {
                        callbacks.onSkipCurrent();
                    } else if (isSkipped) {
                        skippedPaths_.erase(tr.filePath);
                    } else {
                        skippedPaths_.insert(tr.filePath);
                    }
                }
                ImGui::PopFont();
                ImGui::PopStyleVar(3);
                ImGui::PopStyleColor(4);

                // Right-aligned duration
                ImGui::PushFont(fSmall);
                const float dTextW = ImGui::CalcTextSize(tr.durationText.c_str()).x;
                AddClippedText(tdl, fSmall, 13.0f, ImVec2(rMin.x + rW - dTextW - 10.0f, rMin.y + 11.0f),
                    durW, ToU32(ColTextSecond), tr.durationText.c_str());
                ImGui::PopFont();

                ImGui::SetCursorScreenPos(ImVec2(rMin.x, rMin.y + rH + 2.0f));
                ImGui::Dummy(ImVec2(0.0f, 0.0f));
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    }

    ImGui::EndChild();

    // ---- RIGHT COLUMN: ИНФОРМАЦИЯ | 3 Metrics | ЖАНРЫ | ТОП ТРЕКИ ИСПОЛНИТЕЛЯ ----
    const float rightX = centerX + centerW + colGap;
    ImGui::SetCursorPos(ImVec2(rightX, bodyY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##ArtistRightInfo", ImVec2(rightW, bodyH), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();

    ImDrawList* rdl = ImGui::GetWindowDrawList();
    const ImVec2 rwPos = ImGui::GetWindowPos();

    ImGui::SetCursorPos(ImVec2(2.0f, 0.0f));
    ImGui::PushFont(fSmall);
    ImGui::TextColored(ColTextMuted, u8"ИНФОРМАЦИЯ");
    ImGui::PopFont();

    // 3 Metric Cards in a row
    const float mGap = 8.0f;
    const float mW = (rightW - mGap * 2.0f) / 3.0f;
    const float mH = 66.0f;
    const float mY = rwPos.y + 24.0f;

    auto drawMetricCard = [&](int colIdx, const char* value, const char* label) {
        const float mx = rwPos.x + colIdx * (mW + mGap);
        rdl->AddRectFilled(ImVec2(mx, mY), ImVec2(mx + mW, mY + mH), ToU32(ColBgCard), 8.0f);
        rdl->AddRect(ImVec2(mx, mY), ImVec2(mx + mW, mY + mH), ToU32(ColBorder), 8.0f, 0, 1.0f);

        ImGui::PushFont(fBold);
        const ImVec2 vSz = ImGui::CalcTextSize(value);
        rdl->AddText(fBold, 16.0f, ImVec2(mx + (mW - vSz.x) * 0.5f, mY + 14.0f), ToU32(ColTextPrimary), value);
        ImGui::PopFont();

        ImGui::PushFont(fSmall);
        const ImVec2 lSz = ImGui::CalcTextSize(label);
        rdl->AddText(fSmall, 11.5f, ImVec2(mx + (mW - lSz.x) * 0.5f, mY + 38.0f), ToU32(ColTextMuted), label);
        ImGui::PopFont();
    };

    drawMetricCard(0, albumCountText_.c_str(), u8"АЛЬБОМОВ");
    drawMetricCard(1, trackCountText_.c_str(), u8"ТРЕКОВ");
    drawMetricCard(2, totalDurationText_.c_str(), u8"ДЛИТ.");

    // Genres section
    float cursorY = 108.0f;
    ImGui::SetCursorPos(ImVec2(2.0f, cursorY));
    ImGui::PushFont(fSmall);
    ImGui::TextColored(ColTextMuted, u8"ЖАНРЫ");
    ImGui::PopFont();
    cursorY += 22.0f;

    ImGui::SetCursorPos(ImVec2(0.0f, cursorY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    const float genreBoxH = 66.0f;
    ImGui::BeginChild("##ArtistGenresBox", ImVec2(rightW, genreBoxH), ImGuiChildFlags_Border,
        ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::PushFont(fSmall);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(ColTextPrimary, "%s", genresText_.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopFont();
    ImGui::EndChild();

    // Top Tracks section
    cursorY += genreBoxH + 18.0f;
    ImGui::SetCursorPos(ImVec2(2.0f, cursorY));
    ImGui::PushFont(fSmall);
    ImGui::TextColored(ColTextMuted, u8"ТОП ТРЕКИ ИСПОЛНИТЕЛЯ");
    ImGui::PopFont();
    cursorY += 22.0f;

    ImGui::SetCursorPos(ImVec2(0.0f, cursorY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
    const float topBoxH = std::max(80.0f, bodyH - cursorY);
    ImGui::BeginChild("##ArtistTopTracksBox", ImVec2(rightW, topBoxH), ImGuiChildFlags_Border);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImDrawList* topDl = ImGui::GetWindowDrawList();
    for (int i = 0; i < static_cast<int>(topTracks_.size()); ++i) {
        const TrackItem& tr = topTracks_[static_cast<size_t>(i)];
        const bool isPlaying = (!currentPlayingPath.empty() && tr.filePath == currentPlayingPath);

        ImGui::PushID(1000 + i);
        const ImVec2 pMin = ImGui::GetCursorScreenPos();
        const float pW = std::max(100.0f, ImGui::GetContentRegionAvail().x);
        const float pH = 30.0f;

        if (ImGui::InvisibleButton("##TopTrackRow", ImVec2(pW, pH))) {
            // Double-click also supported seamlessly; single click plays right away on double-click or selection feel
        }
        const bool hovered = ImGui::IsItemHovered();
        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            if (callbacks.onPlayTrack) {
                callbacks.onPlayTrack(tr.filePath, allTrackPaths_);
            }
        }

        const ImVec2 pMax(pMin.x + pW, pMin.y + pH);
        if (isPlaying) {
            topDl->AddRectFilled(pMin, pMax, ToU32(ColBgCardSel), 5.0f);
        } else if (hovered) {
            topDl->AddRectFilled(pMin, pMax, ToU32(ColBgCardHover), 5.0f);
        }

        char idxBuf[12];
        std::snprintf(idxBuf, sizeof(idxBuf), "%d", i + 1);
        AddClippedText(topDl, fSmall, 12.5f, ImVec2(pMin.x + 8.0f, pMin.y + 8.0f), 18.0f,
            ToU32(isPlaying ? ColAccentHover : ColTextMuted), idxBuf);

        ImGui::PushFont(fSmall);
        const float dW = ImGui::CalcTextSize(tr.durationText.c_str()).x;
        ImGui::PopFont();

        AddClippedText(topDl, isPlaying ? fBold : fSmall, 13.5f, ImVec2(pMin.x + 28.0f, pMin.y + 8.0f),
            std::max(30.0f, pW - 42.0f - dW), ToU32(isPlaying ? ColAccentHover : ColTextPrimary), tr.title.c_str());

        AddClippedText(topDl, fSmall, 12.5f, ImVec2(pMin.x + pW - dW - 8.0f, pMin.y + 8.0f),
            dW + 4.0f, ToU32(ColTextSecond), tr.durationText.c_str());

        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::EndChild();
}
