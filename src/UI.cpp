#include "UI.h"

#include "AudioEngine.h"
#include "Library.h"
#include "TextureCache.h"

#include <ShObjIdl.h>
#include <shellapi.h>

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

// Dopamine dark navy/graphite palette
constexpr ImVec4 ColBgMain      = ImVec4(0.059f, 0.078f, 0.102f, 1.00f); // #0F141A
constexpr ImVec4 ColBgPanel     = ImVec4(0.082f, 0.110f, 0.141f, 1.00f); // #151C24
constexpr ImVec4 ColBgCard      = ImVec4(0.110f, 0.145f, 0.188f, 1.00f); // #1C2530
constexpr ImVec4 ColBgCardHover = ImVec4(0.145f, 0.192f, 0.247f, 1.00f); // #25313F
constexpr ImVec4 ColBorder      = ImVec4(0.153f, 0.196f, 0.251f, 1.00f); // #273240
constexpr ImVec4 ColAccent      = ImVec4(0.231f, 0.510f, 0.965f, 1.00f); // #3B82F6
constexpr ImVec4 ColAccentHover = ImVec4(0.376f, 0.647f, 0.980f, 1.00f); // #60A5FA
constexpr ImVec4 ColAccentDim   = ImVec4(0.106f, 0.176f, 0.282f, 1.00f); // #1B2D48
constexpr ImVec4 ColTextPrimary = ImVec4(0.957f, 0.957f, 0.961f, 1.00f); // #F4F4F5
constexpr ImVec4 ColTextSecond  = ImVec4(0.557f, 0.608f, 0.682f, 1.00f); // #8E9BAE
constexpr ImVec4 ColTextMuted   = ImVec4(0.361f, 0.420f, 0.498f, 1.00f); // #5C6B7F
constexpr ImVec4 ColDanger      = ImVec4(0.937f, 0.325f, 0.314f, 1.00f); // #EF5350
constexpr ImVec4 ColSkipOffBg   = ImVec4(0.118f, 0.149f, 0.192f, 1.00f); // #1E2631
constexpr ImVec4 ColSkipOffHov  = ImVec4(0.165f, 0.208f, 0.267f, 1.00f); // #2A3544
constexpr ImVec4 ColSkipOffTxt  = ImVec4(0.710f, 0.749f, 0.808f, 1.00f); // #B5BFCE
constexpr ImVec4 ColSkipOnBg    = ImVec4(0.863f, 0.149f, 0.149f, 1.00f); // #DC2626
constexpr ImVec4 ColSkipOnHov   = ImVec4(0.937f, 0.267f, 0.267f, 1.00f); // #EF4444
constexpr ImVec4 ColBgBanner    = ImVec4(0.075f, 0.102f, 0.141f, 1.00f); // #131A24
constexpr ImVec4 ColBorderSoft  = ImVec4(0.180f, 0.235f, 0.306f, 1.00f); // #2E3C4E

constexpr float kTopBarHeight = 56.0f;
constexpr float kBottomBarHeight = 82.0f;
constexpr float kQueueSidebarWidth = 268.0f;

inline ImU32 ToCol32(const ImVec4& c) {
    return ImGui::ColorConvertFloat4ToU32(c);
}

inline ImTextureID SrvToImTex(ID3D11ShaderResourceView* srv) {
    return static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(srv));
}

struct AlbumDragPayload {
    char titleLower[256];
    char artistLower[256];
};

// Crisp procedural vector icons via ImDrawList (no missing Unicode glyphs)
void DrawIconNote(ImDrawList* dl, ImVec2 center, float size, ImU32 color) {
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

void DrawIconPlay(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const ImVec2 p1(center.x - r * 0.55f, center.y - r * 0.82f);
    const ImVec2 p2(center.x + r * 0.88f, center.y);
    const ImVec2 p3(center.x - r * 0.55f, center.y + r * 0.82f);
    dl->AddTriangleFilled(p1, p2, p3, color);
}

void DrawIconPause(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const float w = std::max(2.6f, r * 0.36f);
    const float gap = r * 0.28f;
    const float h = r * 0.78f;
    dl->AddRectFilled(ImVec2(center.x - gap - w, center.y - h), ImVec2(center.x - gap, center.y + h), color, 1.5f);
    dl->AddRectFilled(ImVec2(center.x + gap, center.y - h), ImVec2(center.x + gap + w, center.y + h), color, 1.5f);
}

void DrawIconPrev(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const float barW = std::max(2.0f, r * 0.22f);
    dl->AddRectFilled(ImVec2(center.x - r * 0.78f, center.y - r * 0.68f), ImVec2(center.x - r * 0.78f + barW, center.y + r * 0.68f), color, 1.0f);
    dl->AddTriangleFilled(
        ImVec2(center.x + r * 0.78f, center.y - r * 0.68f),
        ImVec2(center.x - r * 0.42f, center.y),
        ImVec2(center.x + r * 0.78f, center.y + r * 0.68f),
        color);
}

void DrawIconNext(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const float barW = std::max(2.0f, r * 0.22f);
    dl->AddTriangleFilled(
        ImVec2(center.x - r * 0.78f, center.y - r * 0.68f),
        ImVec2(center.x + r * 0.42f, center.y),
        ImVec2(center.x - r * 0.78f, center.y + r * 0.68f),
        color);
    dl->AddRectFilled(ImVec2(center.x + r * 0.78f - barW, center.y - r * 0.68f), ImVec2(center.x + r * 0.78f, center.y + r * 0.68f), color, 1.0f);
}

void DrawIconSearch(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const ImVec2 c(center.x - r * 0.14f, center.y - r * 0.14f);
    dl->AddCircle(c, r * 0.58f, color, 16, 1.6f);
    dl->AddLine(
        ImVec2(c.x + r * 0.42f, c.y + r * 0.42f),
        ImVec2(center.x + r * 0.78f, center.y + r * 0.78f),
        color, 1.8f);
}

void DrawIconSpeaker(ImDrawList* dl, ImVec2 center, float r, ImU32 color, bool muted) {
    const ImVec2 pts[6] = {
        { center.x - r * 0.85f, center.y - r * 0.34f },
        { center.x - r * 0.42f, center.y - r * 0.34f },
        { center.x + r * 0.08f, center.y - r * 0.76f },
        { center.x + r * 0.08f, center.y + r * 0.76f },
        { center.x - r * 0.42f, center.y + r * 0.34f },
        { center.x - r * 0.85f, center.y + r * 0.34f }
    };
    dl->AddConvexPolyFilled(pts, 6, color);
    if (muted) {
        dl->AddLine(ImVec2(center.x + r * 0.28f, center.y - r * 0.34f), ImVec2(center.x + r * 0.86f, center.y + r * 0.34f), color, 1.8f);
        dl->AddLine(ImVec2(center.x + r * 0.86f, center.y - r * 0.34f), ImVec2(center.x + r * 0.28f, center.y + r * 0.34f), color, 1.8f);
    } else {
        dl->PathArcTo(ImVec2(center.x + r * 0.12f, center.y), r * 0.42f, -0.75f, 0.75f, 8);
        dl->PathStroke(color, 0, 1.5f);
        dl->PathArcTo(ImVec2(center.x + r * 0.12f, center.y), r * 0.72f, -0.75f, 0.75f, 10);
        dl->PathStroke(color, 0, 1.5f);
    }
}

void DrawIconClose(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    dl->AddLine(ImVec2(center.x - r, center.y - r), ImVec2(center.x + r, center.y + r), color, 1.6f);
    dl->AddLine(ImVec2(center.x + r, center.y - r), ImVec2(center.x - r, center.y + r), color, 1.6f);
}

void DrawIconBack(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    dl->AddLine(ImVec2(center.x - r * 0.7f, center.y), ImVec2(center.x + r * 0.8f, center.y), color, 1.8f);
    dl->AddLine(ImVec2(center.x - r * 0.7f, center.y), ImVec2(center.x - r * 0.12f, center.y - r * 0.58f), color, 1.8f);
    dl->AddLine(ImVec2(center.x - r * 0.7f, center.y), ImVec2(center.x - r * 0.12f, center.y + r * 0.58f), color, 1.8f);
}

void DrawIconRepeat(ImDrawList* dl, ImVec2 center, float r, ImU32 color, bool crossedOut) {
    const float w = r * 0.92f;
    const float h = r * 0.56f;
    const float thick = 1.6f;

    // Top horizontal bar with right-pointing arrowhead
    const float topY = center.y - h;
    const float botY = center.y + h;
    const float leftX = center.x - w;
    const float rightX = center.x + w;

    // Top path: curve up on left -> right across top
    dl->AddLine(ImVec2(leftX, center.y - h * 0.15f), ImVec2(leftX, topY + r * 0.18f), color, thick);
    dl->AddLine(ImVec2(leftX, topY + r * 0.18f), ImVec2(leftX + r * 0.22f, topY), color, thick);
    dl->AddLine(ImVec2(leftX + r * 0.22f, topY), ImVec2(rightX - r * 0.12f, topY), color, thick);
    dl->AddTriangleFilled(
        ImVec2(rightX + r * 0.16f, topY),
        ImVec2(rightX - r * 0.26f, topY - r * 0.30f),
        ImVec2(rightX - r * 0.26f, topY + r * 0.30f),
        color);

    // Bottom path: curve down on right -> left across bottom
    dl->AddLine(ImVec2(rightX, center.y + h * 0.15f), ImVec2(rightX, botY - r * 0.18f), color, thick);
    dl->AddLine(ImVec2(rightX, botY - r * 0.18f), ImVec2(rightX - r * 0.22f, botY), color, thick);
    dl->AddLine(ImVec2(rightX - r * 0.22f, botY), ImVec2(leftX + r * 0.12f, botY), color, thick);
    dl->AddTriangleFilled(
        ImVec2(leftX - r * 0.16f, botY),
        ImVec2(leftX + r * 0.26f, botY - r * 0.30f),
        ImVec2(leftX + r * 0.26f, botY + r * 0.30f),
        color);

    if (crossedOut) {
        // Subtle dark backing line for crisp readability across loop strokes
        dl->AddLine(
            ImVec2(center.x - r * 0.96f, center.y + r * 0.86f),
            ImVec2(center.x + r * 0.96f, center.y - r * 0.86f),
            ToCol32(ColBgPanel), 3.4f);
        dl->AddLine(
            ImVec2(center.x - r * 0.96f, center.y + r * 0.86f),
            ImVec2(center.x + r * 0.96f, center.y - r * 0.86f),
            color, 1.85f);
    }
}

void DrawIconArrowDown(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const float topY = center.y - r * 0.82f;
    const float tipY = center.y + r * 0.82f;
    dl->AddLine(ImVec2(center.x, topY), ImVec2(center.x, tipY - r * 0.20f), color, 1.9f);
    dl->AddLine(ImVec2(center.x - r * 0.56f, tipY - r * 0.58f), ImVec2(center.x, tipY), color, 1.9f);
    dl->AddLine(ImVec2(center.x + r * 0.56f, tipY - r * 0.58f), ImVec2(center.x, tipY), color, 1.9f);
}

void DrawIconShuffle(ImDrawList* dl, ImVec2 center, float r, ImU32 color) {
    const float lx = center.x - r * 0.88f;
    const float rx = center.x + r * 0.72f;
    const float ty = center.y - r * 0.52f;
    const float by = center.y + r * 0.52f;
    const float mx1 = center.x - r * 0.28f;
    const float mx2 = center.x + r * 0.28f;
    const float thick = 1.65f;

    // Lower-left -> upper-right crossing path
    dl->AddLine(ImVec2(lx, by), ImVec2(mx1, by), color, thick);
    dl->AddLine(ImVec2(mx1, by), ImVec2(mx2, ty), color, thick);
    dl->AddLine(ImVec2(mx2, ty), ImVec2(rx, ty), color, thick);
    dl->AddTriangleFilled(
        ImVec2(rx + r * 0.28f, ty),
        ImVec2(rx - r * 0.14f, ty - r * 0.29f),
        ImVec2(rx - r * 0.14f, ty + r * 0.29f),
        color);

    // Upper-left -> lower-right crossing path (subtle gap at center)
    dl->AddLine(ImVec2(lx, ty), ImVec2(mx1, ty), color, thick);
    dl->AddLine(ImVec2(mx1, ty), ImVec2(center.x - r * 0.08f, center.y - r * 0.15f), color, thick);
    dl->AddLine(ImVec2(center.x + r * 0.08f, center.y + r * 0.15f), ImVec2(mx2, by), color, thick);
    dl->AddLine(ImVec2(mx2, by), ImVec2(rx, by), color, thick);
    dl->AddTriangleFilled(
        ImVec2(rx + r * 0.28f, by),
        ImVec2(rx - r * 0.14f, by - r * 0.29f),
        ImVec2(rx - r * 0.14f, by + r * 0.29f),
        color);
}

void DrawTruncatedText(const char* text, float maxWidth, ImU32 color, ImFont* font = nullptr, float fontSize = 0.0f) {
    if (!text) return;
    ImFont* f = font ? font : ImGui::GetFont();
    const float fs = fontSize > 0.0f ? fontSize : ImGui::GetFontSize();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec4 clip(pos.x, pos.y, pos.x + std::max(4.0f, maxWidth), pos.y + fs + 4.0f);
    dl->AddText(f, fs, pos, color, text, nullptr, 0.0f, &clip);
    ImGui::Dummy(ImVec2(std::max(1.0f, maxWidth), fs + 2.0f));
}

bool CustomSlider(const char* id, float* value, float minVal, float maxVal, float width, float trackHeight, float thumbRadius) {
    const float interactH = std::max(20.0f, thumbRadius * 2.0f + 6.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(width, interactH));

    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    bool changed = false;

    const float range = std::max(0.0001f, maxVal - minVal);
    if (active) {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - pos.x) / std::max(1.0f, width), 0.0f, 1.0f);
        const float nextVal = minVal + t * range;
        if (nextVal != *value) {
            *value = nextVal;
            changed = true;
        }
    }

    const float norm = std::clamp((*value - minVal) / range, 0.0f, 1.0f);
    const float cy = pos.y + interactH * 0.5f;
    const float fillX = pos.x + norm * width;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(
        ImVec2(pos.x, cy - trackHeight * 0.5f),
        ImVec2(pos.x + width, cy + trackHeight * 0.5f),
        ToCol32(ColBorder), trackHeight * 0.5f);
    if (fillX > pos.x + 0.5f) {
        dl->AddRectFilled(
            ImVec2(pos.x, cy - trackHeight * 0.5f),
            ImVec2(fillX, cy + trackHeight * 0.5f),
            ToCol32(hovered || active ? ColAccentHover : ColAccent), trackHeight * 0.5f);
    }
    if (hovered || active) {
        dl->AddCircleFilled(ImVec2(fillX, cy), thumbRadius, ToCol32(ColTextPrimary), 16);
    } else if (thumbRadius >= 5.0f) {
        dl->AddCircleFilled(ImVec2(fillX, cy), thumbRadius * 0.78f, ToCol32(ColAccentHover), 14);
    }
    return changed;
}

const char* SortModeLabel(SortMode mode) {
    switch (mode) {
    case SortMode::TitleAsc:     return u8"По названию (А–Я)";
    case SortMode::ArtistAsc:    return u8"По исполнителю";
    case SortMode::AlbumAsc:     return u8"По альбому";
    case SortMode::DurationDesc: return u8"По длительности";
    case SortMode::SizeDesc:     return u8"По размеру";
    }
    return u8"По названию (А–Я)";
}

} // namespace

MusicPlayerUI::MusicPlayerUI(AudioEngine& audio, Library& library, TextureCache& textures)
    : audio_(audio), library_(library), textures_(textures), rng_(std::random_device{}()) {
    volume_ = audio_.GetVolume();
    lastNonZeroVolume_ = volume_ > 0.01f ? volume_ : 0.75f;
}

void MusicPlayerUI::Init(HWND hwnd) {
    hwnd_ = hwnd;
    LoadFonts();
    ApplyTheme();
    SyncLibraryIfNeeded();
}

void MusicPlayerUI::LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    // Include Cyrillic PLUS typographic punctuation (bullet •, en-dash –, em-dash —, quotes «», ellipsis …)
    // so Russian UI labels never render '?' boxes.
    static ImVector<ImWchar> glyphRanges;
    glyphRanges.clear();
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    builder.AddText(u8"•–—«»·…№„“”’‘×←→▶");
    builder.BuildRanges(&glyphRanges);

    ImFontConfig cfg{};
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;

    const char* regularPath = "C:\\Windows\\Fonts\\segoeui.ttf";
    const char* boldPath = "C:\\Windows\\Fonts\\segoeuib.ttf";

    if (GetFileAttributesA(regularPath) != INVALID_FILE_ATTRIBUTES) {
        fontBody_ = io.Fonts->AddFontFromFileTTF(regularPath, 16.0f, &cfg, glyphRanges.Data);
        fontSmall_ = io.Fonts->AddFontFromFileTTF(regularPath, 13.5f, &cfg, glyphRanges.Data);
    }
    if (GetFileAttributesA(boldPath) != INVALID_FILE_ATTRIBUTES) {
        fontBold_ = io.Fonts->AddFontFromFileTTF(boldPath, 16.0f, &cfg, glyphRanges.Data);
        fontHeader_ = io.Fonts->AddFontFromFileTTF(boldPath, 24.0f, &cfg, glyphRanges.Data);
    } else if (fontBody_) {
        fontBold_ = fontBody_;
        fontHeader_ = io.Fonts->AddFontFromFileTTF(regularPath, 22.0f, &cfg, glyphRanges.Data);
    }

    if (!fontBody_) {
        fontBody_ = io.Fonts->AddFontDefault();
    }
    if (!fontSmall_) fontSmall_ = fontBody_;
    if (!fontBold_) fontBold_ = fontBody_;
    if (!fontHeader_) fontHeader_ = fontBody_;

    io.FontDefault = fontBody_;
}

void MusicPlayerUI::ApplyTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 8.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.ScrollbarSize = 9.0f;
    style.ItemSpacing = ImVec2(8.0f, 6.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg] = ColBgMain;
    c[ImGuiCol_ChildBg] = ColBgPanel;
    c[ImGuiCol_PopupBg] = ImVec4(0.094f, 0.125f, 0.165f, 0.99f);
    c[ImGuiCol_Border] = ColBorder;
    c[ImGuiCol_FrameBg] = ColBgCard;
    c[ImGuiCol_FrameBgHovered] = ColBgCardHover;
    c[ImGuiCol_FrameBgActive] = ColAccentDim;
    c[ImGuiCol_Button] = ColBgCard;
    c[ImGuiCol_ButtonHovered] = ColBgCardHover;
    c[ImGuiCol_ButtonActive] = ColAccent;
    c[ImGuiCol_Header] = ColAccentDim;
    c[ImGuiCol_HeaderHovered] = ColBgCardHover;
    c[ImGuiCol_HeaderActive] = ColAccentDim;
    c[ImGuiCol_Text] = ColTextPrimary;
    c[ImGuiCol_TextDisabled] = ColTextMuted;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = ColBorder;
    c[ImGuiCol_ScrollbarGrabHovered] = ColTextMuted;
    c[ImGuiCol_ScrollbarGrabActive] = ColAccent;
    c[ImGuiCol_Separator] = ColBorder;
    c[ImGuiCol_TableHeaderBg] = ColBgMain;
    c[ImGuiCol_TableBorderStrong] = ColBorder;
    c[ImGuiCol_TableBorderLight] = ImVec4(0.153f, 0.196f, 0.251f, 0.45f);
    c[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.015f);
}

void MusicPlayerUI::SyncLibraryIfNeeded() {
    const uint64_t ver = library_.GetVersion();
    if (ver == libraryVersion_) return;
    libraryVersion_ = ver;

    library_.GetTracksSnapshot(allTracks_);
    allAlbums_ = Library::BuildAlbums(allTracks_);
    RebuildLookupMap();
    RebuildFilteredTracks();
    if (artistPage_.IsOpen()) {
        artistPage_.Open(artistPage_.GetArtistName(), allTracks_);
    }
}

void MusicPlayerUI::RebuildLookupMap() {
    pathToIndex_.clear();
    pathToIndex_.reserve(allTracks_.size());
    for (size_t i = 0; i < allTracks_.size(); ++i) {
        pathToIndex_[allTracks_[i].filePath] = i;
    }
}

void MusicPlayerUI::RebuildFilteredTracks() {
    filteredTrackIndices_.clear();
    filteredTotalBytes_ = 0;
    filteredTotalDuration_ = 0.0;

    filteredTrackIndices_.reserve(allTracks_.size());
    for (size_t i = 0; i < allTracks_.size(); ++i) {
        const auto& t = allTracks_[i];
        if (!searchLower_.empty()) {
            if (t.titleLower.find(searchLower_) == std::string::npos &&
                t.artistLower.find(searchLower_) == std::string::npos &&
                t.albumLower.find(searchLower_) == std::string::npos) {
                continue;
            }
        }
        filteredTrackIndices_.push_back(i);
        filteredTotalBytes_ += t.fileSizeBytes;
        filteredTotalDuration_ += t.durationSeconds;
    }
    SortFilteredTracks();

    filteredAlbumIndices_.clear();
    filteredAlbumIndices_.reserve(allAlbums_.size());
    for (size_t i = 0; i < allAlbums_.size(); ++i) {
        const auto& a = allAlbums_[i];
        if (!searchLower_.empty()) {
            if (a.titleLower.find(searchLower_) == std::string::npos &&
                a.artistLower.find(searchLower_) == std::string::npos) {
                continue;
            }
        }
        filteredAlbumIndices_.push_back(i);
    }

    // Refresh active detail view if open
    if (activeTab_ == ActiveTab::AlbumDetail) {
        detailTrackIndices_.clear();
        for (size_t i = 0; i < allTracks_.size(); ++i) {
            if (allTracks_[i].albumLower == activeAlbumTitleLower_ &&
                allTracks_[i].artistLower == activeAlbumArtistLower_) {
                detailTrackIndices_.push_back(i);
            }
        }
    } else if (activeTab_ == ActiveTab::ArtistDetail) {
        detailTrackIndices_.clear();
        detailArtistAlbums_.clear();
        for (size_t i = 0; i < allTracks_.size(); ++i) {
            if (allTracks_[i].artistLower == activeArtistLower_) {
                detailTrackIndices_.push_back(i);
            }
        }
        for (const auto& a : allAlbums_) {
            if (a.artistLower == activeArtistLower_) {
                detailArtistAlbums_.push_back(a);
            }
        }
    }
}

void MusicPlayerUI::SortFilteredTracks() {
    std::sort(filteredTrackIndices_.begin(), filteredTrackIndices_.end(), [&](size_t ia, size_t ib) {
        const auto& a = allTracks_[ia];
        const auto& b = allTracks_[ib];
        switch (sortMode_) {
        case SortMode::TitleAsc:
            return a.titleLower < b.titleLower;
        case SortMode::ArtistAsc:
            if (a.artistLower != b.artistLower) return a.artistLower < b.artistLower;
            if (a.albumLower != b.albumLower) return a.albumLower < b.albumLower;
            return a.titleLower < b.titleLower;
        case SortMode::AlbumAsc:
            if (a.albumLower != b.albumLower) return a.albumLower < b.albumLower;
            return a.titleLower < b.titleLower;
        case SortMode::DurationDesc:
            return a.durationSeconds > b.durationSeconds;
        case SortMode::SizeDesc:
            return a.fileSizeBytes > b.fileSizeBytes;
        }
        return a.titleLower < b.titleLower;
    });
}

const TrackItem* MusicPlayerUI::FindTrackByPath(const std::string& utf8Path) const {
    auto it = pathToIndex_.find(utf8Path);
    if (it == pathToIndex_.end()) return nullptr;
    return &allTracks_[it->second];
}

void MusicPlayerUI::NavigateTo(const NavEntry& entry) {
    NavEntry prev;
    prev.tab = activeTab_;
    prev.albumTitleLower = activeAlbumTitleLower_;
    prev.albumArtistLower = activeAlbumArtistLower_;
    prev.artistLower = activeArtistLower_;
    backStack_.push_back(std::move(prev));
    if (backStack_.size() > 32) {
        backStack_.erase(backStack_.begin());
    }

    activeTab_ = entry.tab;
    activeAlbumTitleLower_ = entry.albumTitleLower;
    activeAlbumArtistLower_ = entry.albumArtistLower;
    activeArtistLower_ = entry.artistLower;
    RebuildFilteredTracks();
}

void MusicPlayerUI::NavigateToAlbum(const std::string& albumTitle, const std::string& artistName) {
    activeAlbumDisplayTitle_ = albumTitle;
    activeAlbumDisplayArtist_ = artistName;
    pendingAlbumDetailScroll_ = true;
    NavEntry e;
    e.tab = ActiveTab::AlbumDetail;
    e.albumTitleLower = TextUtil::ToLowerUtf8(albumTitle);
    e.albumArtistLower = TextUtil::ToLowerUtf8(artistName);
    NavigateTo(e);
}

void MusicPlayerUI::NavigateToArtist(const std::string& artistName) {
    activeArtistDisplayName_ = artistName;
    activeArtistLower_ = TextUtil::ToLowerUtf8(artistName);
    artistPage_.Open(artistName, allTracks_);
    activeTab_ = ActiveTab::ArtistDetail;
}

void MusicPlayerUI::NavigateBack() {
    if (backStack_.empty()) {
        activeTab_ = ActiveTab::Tracks;
        return;
    }
    const NavEntry prev = backStack_.back();
    backStack_.pop_back();
    activeTab_ = prev.tab;
    activeAlbumTitleLower_ = prev.albumTitleLower;
    activeAlbumArtistLower_ = prev.albumArtistLower;
    activeArtistLower_ = prev.artistLower;
    RebuildFilteredTracks();
}

void MusicPlayerUI::PlayTrackByIndex(size_t allTracksIdx, const std::vector<size_t>* newContext) {
    if (allTracksIdx >= allTracks_.size()) return;
    const auto& track = allTracks_[allTracksIdx];
    if (newContext) {
        playbackContextPaths_.clear();
        playbackContextPaths_.reserve(newContext->size());
        for (size_t idx : *newContext) {
            if (idx < allTracks_.size()) {
                playbackContextPaths_.push_back(allTracks_[idx].filePath);
            }
        }
    }
    if (audio_.PlayFile(track.filePath)) {
        currentPlayingPath_ = track.filePath;
        isSeeking_ = false;
    }
}

bool MusicPlayerUI::IsTrackSkipped(const std::string& utf8FilePath) const {
    auto it = pathToIndex_.find(utf8FilePath);
    if (it != pathToIndex_.end() && it->second < allTracks_.size()) {
        return allTracks_[it->second].isSkipped;
    }
    return false;
}

void MusicPlayerUI::ToggleTrackSkipped(const std::string& utf8FilePath, bool newSkipped) {
    auto it = pathToIndex_.find(utf8FilePath);
    if (it != pathToIndex_.end() && it->second < allTracks_.size()) {
        allTracks_[it->second].isSkipped = newSkipped;
    }
    library_.SetTrackSkipped(utf8FilePath, newSkipped);
}

void MusicPlayerUI::PlayPrev() {
    if (currentPlayingPath_.empty()) return;
    if (audio_.GetCurrentSeconds() > 3.0) {
        audio_.SeekSeconds(0.0);
        return;
    }
    const auto& ctx = playbackContextPaths_.empty() ? queuePaths_ : playbackContextPaths_;
    if (ctx.empty()) return;

    auto it = std::find(ctx.begin(), ctx.end(), currentPlayingPath_);
    const size_t total = ctx.size();
    size_t startIdx = (it == ctx.end() || it == ctx.begin())
        ? total - 1
        : static_cast<size_t>(it - ctx.begin() - 1);

    for (size_t step = 0; step < total; ++step) {
        const size_t candidateIdx = (startIdx + total - (step % total)) % total;
        const std::string& candidate = ctx[candidateIdx];
        if (IsTrackSkipped(candidate) && step + 1 < total) {
            continue;
        }
        if (audio_.PlayFile(candidate)) {
            currentPlayingPath_ = candidate;
            return;
        }
    }
}

void MusicPlayerUI::PlayNext() {
    while (!queuePaths_.empty()) {
        const std::string nextPath = queuePaths_.front();
        queuePaths_.erase(queuePaths_.begin());
        if (IsTrackSkipped(nextPath)) {
            continue;
        }
        if (audio_.PlayFile(nextPath)) {
            currentPlayingPath_ = nextPath;
            return;
        }
    }
    if (playbackContextPaths_.empty()) return;

    const size_t total = playbackContextPaths_.size();

    if (shuffleEnabled_) {
        std::vector<size_t> candidates;
        candidates.reserve(total);
        for (size_t i = 0; i < total; ++i) {
            if (!IsTrackSkipped(playbackContextPaths_[i])) {
                candidates.push_back(i);
            }
        }
        if (candidates.empty()) {
            // All tracks marked Skip — allow picking any valid track so we never loop forever
            for (size_t i = 0; i < total; ++i) {
                candidates.push_back(i);
            }
        }
        // Avoid repeating the exact same track if there is more than 1 candidate
        if (candidates.size() > 1 && !currentPlayingPath_.empty()) {
            candidates.erase(
                std::remove_if(candidates.begin(), candidates.end(), [&](size_t idx) {
                    return playbackContextPaths_[idx] == currentPlayingPath_;
                }),
                candidates.end());
        }
        std::shuffle(candidates.begin(), candidates.end(), rng_);
        for (size_t idx : candidates) {
            const std::string& candidate = playbackContextPaths_[idx];
            if (audio_.PlayFile(candidate)) {
                currentPlayingPath_ = candidate;
                return;
            }
        }
        return;
    }

    auto it = std::find(playbackContextPaths_.begin(), playbackContextPaths_.end(), currentPlayingPath_);
    size_t startIdx = (it == playbackContextPaths_.end())
        ? 0
        : static_cast<size_t>((it - playbackContextPaths_.begin() + 1) % total);

    for (size_t step = 0; step < total; ++step) {
        const size_t candidateIdx = (startIdx + step) % total;
        const std::string& candidate = playbackContextPaths_[candidateIdx];
        if (IsTrackSkipped(candidate) && step + 1 < total) {
            continue;
        }
        if (audio_.PlayFile(candidate)) {
            currentPlayingPath_ = candidate;
            return;
        }
    }
}

void MusicPlayerUI::OnTrackEnded() {
    if (!repeatOffActive_ && repeatRemaining_ > 0 && !currentPlayingPath_.empty()) {
        --repeatRemaining_;
        if (repeatRemaining_ == 0) {
            repeatOffActive_ = true;
        }
        isSeeking_ = false;
        if (!audio_.RestartCurrent()) {
            audio_.PlayFile(currentPlayingPath_);
        }
        return;
    }
    PlayNext();
}

void MusicPlayerUI::EnqueueTrack(const std::string& filePath) {
    if (!filePath.empty()) {
        queuePaths_.push_back(filePath);
    }
}

void MusicPlayerUI::EnqueueAlbum(const std::string& albumTitleLower, const std::string& artistLower) {
    for (const auto& t : allTracks_) {
        if (t.albumLower == albumTitleLower && t.artistLower == artistLower) {
            queuePaths_.push_back(t.filePath);
        }
    }
}

void MusicPlayerUI::EnqueueArtist(const std::string& artistLower) {
    for (const auto& t : allTracks_) {
        if (t.artistLower == artistLower) {
            queuePaths_.push_back(t.filePath);
        }
    }
}

void MusicPlayerUI::PlayAlbumImmediately(const std::string& albumTitleLower, const std::string& artistLower) {
    std::vector<size_t> idxs;
    for (size_t i = 0; i < allTracks_.size(); ++i) {
        if (allTracks_[i].albumLower == albumTitleLower && allTracks_[i].artistLower == artistLower) {
            idxs.push_back(i);
        }
    }
    if (!idxs.empty()) {
        PlayTrackByIndex(idxs.front(), &idxs);
    }
}

void MusicPlayerUI::PlayArtistImmediately(const std::string& artistLower) {
    std::vector<size_t> idxs;
    for (size_t i = 0; i < allTracks_.size(); ++i) {
        if (allTracks_[i].artistLower == artistLower) {
            idxs.push_back(i);
        }
    }
    if (!idxs.empty()) {
        PlayTrackByIndex(idxs.front(), &idxs);
    }
}

std::string MusicPlayerUI::PickFolderDialog() {
    std::string chosen;
    IFileOpenDialog* dlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) && dlg) {
        DWORD opts = 0;
        if (SUCCEEDED(dlg->GetOptions(&opts))) {
            dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        }
        dlg->SetTitle(L"Выберите папку с музыкой");
        if (SUCCEEDED(dlg->Show(hwnd_))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && item) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    chosen = TextUtil::WideToUtf8(path);
                    CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dlg->Release();
    }
    return chosen;
}

void MusicPlayerUI::RevealInExplorer(const std::string& utf8FilePath) {
    const std::wstring wpath = TextUtil::Utf8ToWide(utf8FilePath);
    if (wpath.empty()) return;
    const std::wstring args = L"/select,\"" + wpath + L"\"";
    ShellExecuteW(hwnd_, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

void MusicPlayerUI::RenderCoverBox(const std::string& coverPath, float size, float rounding, const char* fallbackId) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ID3D11ShaderResourceView* srv = textures_.GetOrRequest(coverPath);

    if (srv) {
        dl->AddImageRounded(
            SrvToImTex(srv),
            pos,
            ImVec2(pos.x + size, pos.y + size),
            ImVec2(0.0f, 0.0f),
            ImVec2(1.0f, 1.0f),
            IM_COL32_WHITE,
            rounding);
    } else {
        dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size), ToCol32(ColBgCard), rounding);
        dl->AddRect(pos, ImVec2(pos.x + size, pos.y + size), ToCol32(ColBorder), rounding, 0, 1.0f);
        DrawIconNote(dl, ImVec2(pos.x + size * 0.5f, pos.y + size * 0.5f), size * 0.56f, ToCol32(ColTextMuted));
    }
    ImGui::Dummy(ImVec2(size, size));
    (void)fallbackId;
}

void MusicPlayerUI::Render() {
    SyncLibraryIfNeeded();

    ImGuiIO& io = ImGui::GetIO();
    // Keyboard shortcuts
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
        audio_.TogglePlayPause();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        focusSearchRequested_ = true;
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);

    constexpr ImGuiWindowFlags rootFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::Begin("##MusicPlayerRoot", nullptr, rootFlags);
    ImGui::PopStyleVar(2);

    const float totalW = vp->Size.x;
    const float totalH = vp->Size.y;
    const float middleH = std::max(120.0f, totalH - kTopBarHeight - kBottomBarHeight);
    const bool showQueue = totalW >= 820.0f;
    const float queueW = showQueue ? kQueueSidebarWidth : 0.0f;
    const float contentW = std::max(300.0f, totalW - queueW);

    RenderTopBar(totalW);

    // Main middle split (Content | Queue Sidebar)
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##MainArea", ImVec2(contentW, middleH), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    switch (activeTab_) {
    case ActiveTab::Tracks:       RenderTracksTab(); break;
    case ActiveTab::Albums:       RenderAlbumsTab(); break;
    case ActiveTab::AlbumDetail:  RenderAlbumDetailTab(); break;
    case ActiveTab::ArtistDetail: RenderArtistDetailTab(); break;
    }
    ImGui::EndChild();

    if (showQueue) {
        ImGui::SameLine(0.0f, 0.0f);
        RenderQueueSidebar(queueW, middleH);
    }

    RenderBottomBar(totalW, kBottomBarHeight);
    RenderRepeatCountModal();

    ImGui::End();
}

void MusicPlayerUI::RenderTopBar(float width) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgPanel);
    ImGui::BeginChild("##TopBar", ImVec2(width, kTopBarHeight), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 winPos = ImGui::GetWindowPos();

    // Subtle bottom border
    dl->AddLine(
        ImVec2(winPos.x, winPos.y + kTopBarHeight - 1.0f),
        ImVec2(winPos.x + width, winPos.y + kTopBarHeight - 1.0f),
        ToCol32(ColBorder), 1.0f);

    // Brand badge ("d")
    const ImVec2 badgeMin(winPos.x + 16.0f, winPos.y + 13.0f);
    dl->AddRectFilled(badgeMin, ImVec2(badgeMin.x + 30.0f, badgeMin.y + 30.0f), ToCol32(ColAccent), 7.0f);
    ImGui::PushFont(fontBold_);
    const ImVec2 dSize = ImGui::CalcTextSize("d");
    dl->AddText(ImVec2(badgeMin.x + (30.0f - dSize.x) * 0.5f, badgeMin.y + (30.0f - dSize.y) * 0.5f - 1.0f), ToCol32(ColTextPrimary), "d");
    ImGui::PopFont();

    // Tabs
    auto drawTab = [&](const char* label, ActiveTab targetTab, float xPos) -> float {
        const bool selected =
            (activeTab_ == targetTab) ||
            (targetTab == ActiveTab::Albums && activeTab_ == ActiveTab::AlbumDetail) ||
            (targetTab == ActiveTab::Tracks && activeTab_ == ActiveTab::ArtistDetail);
        ImGui::SetCursorPos(ImVec2(xPos, 0.0f));
        ImGui::PushFont(fontBold_);
        const float textW = ImGui::CalcTextSize(label).x;
        const float btnW = textW + 24.0f;
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.04f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? ColTextPrimary : ColTextSecond);
        if (ImGui::Button(label, ImVec2(btnW, kTopBarHeight - 2.0f))) {
            backStack_.clear();
            activeTab_ = targetTab;
        }
        ImGui::PopStyleColor(4);
        ImGui::PopFont();

        if (selected) {
            dl->AddRectFilled(
                ImVec2(winPos.x + xPos + 10.0f, winPos.y + kTopBarHeight - 3.0f),
                ImVec2(winPos.x + xPos + btnW - 10.0f, winPos.y + kTopBarHeight),
                ToCol32(ColAccent), 2.0f);
        }
        return xPos + btnW + 4.0f;
    };

    float nextX = 60.0f;
    nextX = drawTab(u8"Треки", ActiveTab::Tracks, nextX);
    nextX = drawTab(u8"Альбомы", ActiveTab::Albums, nextX);

    // Right side controls: Scan status + "+ Папка" button
    const float folderBtnW = 110.0f;
    const float folderBtnX = width - folderBtnW - 16.0f;

    const std::string scanStatus = library_.GetStatusText();
    float statusW = 0.0f;
    if (!scanStatus.empty()) {
        ImGui::PushFont(fontSmall_);
        statusW = ImGui::CalcTextSize(scanStatus.c_str()).x + 18.0f;
        ImGui::SetCursorPos(ImVec2(folderBtnX - statusW - 8.0f, (kTopBarHeight - 20.0f) * 0.5f));
        ImGui::TextColored(ColAccentHover, "%s", scanStatus.c_str());
        ImGui::PopFont();
    }

    // Instant Search Input
    const float searchX = nextX + 16.0f;
    const float maxSearchRight = folderBtnX - statusW - 18.0f;
    const float searchW = std::clamp(maxSearchRight - searchX, 160.0f, 380.0f);
    if (searchW >= 150.0f) {
        const float searchH = 34.0f;
        const float searchY = (kTopBarHeight - searchH) * 0.5f;
        ImGui::SetCursorPos(ImVec2(searchX, searchY));
        DrawIconSearch(dl, ImVec2(winPos.x + searchX + 16.0f, winPos.y + searchY + searchH * 0.5f), 6.5f, ToCol32(ColTextMuted));

        if (focusSearchRequested_) {
            ImGui::SetKeyboardFocusHere();
            focusSearchRequested_ = false;
        }

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(32.0f, 8.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ColBgCard);
        ImGui::PushStyleColor(ImGuiCol_Text, ColTextPrimary);
        ImGui::SetNextItemWidth(searchW);
        if (ImGui::InputTextWithHint("##GlobalSearch", u8"Поиск трека, исполнителя, альбома...", &searchText_)) {
            searchLower_ = TextUtil::ToLowerUtf8(TextUtil::Trim(searchText_));
            RebuildFilteredTracks();
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();

        if (!searchText_.empty()) {
            ImGui::SetCursorPos(ImVec2(searchX + searchW - 28.0f, searchY + 5.0f));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
            if (ImGui::Button("##ClearSearch", ImVec2(24.0f, 24.0f))) {
                searchText_.clear();
                searchLower_.clear();
                RebuildFilteredTracks();
            }
            const ImVec2 cbCenter(winPos.x + searchX + searchW - 16.0f, winPos.y + searchY + 17.0f);
            DrawIconClose(dl, cbCenter, 4.2f, ToCol32(ColTextSecond));
            ImGui::PopStyleColor(2);
        }
    }

    // "+ Папка" primary button
    ImGui::SetCursorPos(ImVec2(folderBtnX, (kTopBarHeight - 34.0f) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Button, ColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColAccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccent);
    ImGui::PushFont(fontBold_);
    if (ImGui::Button(u8"+ Папка", ImVec2(folderBtnW, 34.0f))) {
        const std::string picked = PickFolderDialog();
        if (!picked.empty()) {
            library_.StartScanFolder(picked);
        }
    }
    ImGui::PopFont();
    ImGui::PopStyleColor(3);

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void MusicPlayerUI::RenderTracksTab() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
    ImGui::BeginChild("##TracksTabInner", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    const float availW = ImGui::GetContentRegionAvail().x;
    const float availH = ImGui::GetContentRegionAvail().y;

    // Toolbar row: count | scale toggle | sort combo
    ImGui::SetCursorPos(ImVec2(16.0f, 14.0f));
    ImGui::PushFont(fontBold_);
    const std::string countText = TextUtil::FormatTrackCountRu(filteredTrackIndices_.size());
    ImGui::TextColored(ColTextPrimary, "%s", countText.c_str());
    ImGui::PopFont();

    // Right side controls
    const float sortComboW = 190.0f;
    const float scaleGroupW = 236.0f;
    const float rightStart = std::max(180.0f, availW - sortComboW - scaleGroupW - 22.0f);

    if (availW >= 540.0f) {
        ImGui::SetCursorPos(ImVec2(rightStart, 10.0f));
        auto drawScaleBtn = [&](const char* label, RowScale s, float w) {
            const bool active = (rowScale_ == s);
            ImGui::PushStyleColor(ImGuiCol_Button, active ? ColAccent : ColBgCard);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ColAccentHover : ColBgCardHover);
            ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(1, 1, 1, 1) : ColTextSecond);
            ImGui::PushFont(fontSmall_);
            if (ImGui::Button(label, ImVec2(w, 28.0f))) {
                rowScale_ = s;
            }
            ImGui::PopFont();
            ImGui::PopStyleColor(3);
        };
        drawScaleBtn(u8"Маленький", RowScale::Small, 82.0f);
        ImGui::SameLine(0.0f, 4.0f);
        drawScaleBtn(u8"Средний", RowScale::Medium, 74.0f);
        ImGui::SameLine(0.0f, 4.0f);
        drawScaleBtn(u8"Большой", RowScale::Large, 72.0f);
    }

    ImGui::SetCursorPos(ImVec2(availW - sortComboW, 10.0f));
    ImGui::SetNextItemWidth(sortComboW);
    ImGui::PushFont(fontSmall_);
    if (ImGui::BeginCombo("##SortCombo", SortModeLabel(sortMode_))) {
        const SortMode modes[] = {
            SortMode::TitleAsc,
            SortMode::ArtistAsc,
            SortMode::AlbumAsc,
            SortMode::DurationDesc,
            SortMode::SizeDesc
        };
        for (SortMode m : modes) {
            const bool sel = (m == sortMode_);
            if (ImGui::Selectable(SortModeLabel(m), sel)) {
                sortMode_ = m;
                SortFilteredTracks();
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopFont();

    // Table area
    const float tableTop = 48.0f;
    const float summaryH = 30.0f;
    const float tableH = std::max(80.0f, availH - tableTop - summaryH);
    ImGui::SetCursorPos(ImVec2(8.0f, tableTop));
    ImGui::BeginChild("##TracksTableScroll", ImVec2(availW - 8.0f, tableH), ImGuiChildFlags_None);

    if (allTracks_.empty()) {
        const char* msg = library_.IsScanning()
            ? u8"Идёт сканирование выбранной папки..."
            : u8"Библиотека пуста. Нажмите «+ Папка» вверху справа, чтобы добавить музыку.";
        const ImVec2 sz = ImGui::CalcTextSize(msg);
        ImGui::SetCursorPos(ImVec2(std::max(16.0f, (availW - sz.x) * 0.5f), std::max(40.0f, tableH * 0.38f)));
        ImGui::TextColored(ColTextSecond, "%s", msg);
    } else if (filteredTrackIndices_.empty()) {
        const char* msg = u8"По вашему запросу ничего не найдено.";
        const ImVec2 sz = ImGui::CalcTextSize(msg);
        ImGui::SetCursorPos(ImVec2(std::max(16.0f, (availW - sz.x) * 0.5f), std::max(40.0f, tableH * 0.38f)));
        ImGui::TextColored(ColTextSecond, "%s", msg);
    } else {
        RenderTrackTable("MainTracksTable", filteredTrackIndices_, true, true);
    }
    ImGui::EndChild();

    // Bottom summary strip
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    dl->AddLine(
        ImVec2(wp.x, wp.y + availH - summaryH),
        ImVec2(wp.x + availW, wp.y + availH - summaryH),
        ToCol32(ColBorder), 1.0f);

    const std::string summary = TextUtil::FormatSummaryRu(
        filteredTrackIndices_.size(), filteredTotalBytes_, filteredTotalDuration_);
    ImGui::SetCursorPos(ImVec2(16.0f, availH - summaryH + 7.0f));
    ImGui::PushFont(fontSmall_);
    ImGui::TextColored(ColTextMuted, "%s", summary.c_str());
    ImGui::PopFont();

    ImGui::EndChild();
}

void MusicPlayerUI::RenderTrackTable(const char* tableId, const std::vector<size_t>& indices, bool showArtist, bool showAlbum) {
    float rowH = 44.0f;
    float coverSz = 36.0f;
    if (rowScale_ == RowScale::Small) { rowH = 34.0f; coverSz = 26.0f; }
    else if (rowScale_ == RowScale::Large) { rowH = 58.0f; coverSz = 48.0f; }

    int numCols = 4; // Title, Quality, Size, Time (no Skip column on main Tracks tab)
    if (showArtist) ++numCols;
    if (showAlbum) ++numCols;

    constexpr ImGuiTableFlags flags =
        ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_SizingStretchProp |
        ImGuiTableFlags_ScrollY;

    if (!ImGui::BeginTable(tableId, numCols, flags)) return;

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(u8"Название", ImGuiTableColumnFlags_WidthStretch, 2.2f);
    if (showArtist) ImGui::TableSetupColumn(u8"Исполнитель", ImGuiTableColumnFlags_WidthStretch, 1.3f);
    if (showAlbum)  ImGui::TableSetupColumn(u8"Альбом", ImGuiTableColumnFlags_WidthStretch, 1.6f);
    ImGui::TableSetupColumn(u8"Качество", ImGuiTableColumnFlags_WidthFixed, 92.0f);
    ImGui::TableSetupColumn(u8"Размер", ImGuiTableColumnFlags_WidthFixed, 76.0f);
    ImGui::TableSetupColumn(u8"Время", ImGuiTableColumnFlags_WidthFixed, 56.0f);

    ImGui::PushFont(fontSmall_);
    ImGui::PushStyleColor(ImGuiCol_Text, ColTextMuted);
    ImGui::TableHeadersRow();
    ImGui::PopStyleColor();
    ImGui::PopFont();

    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(indices.size()), rowH);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const size_t trackIdx = indices[static_cast<size_t>(row)];
            const TrackItem& track = allTracks_[trackIdx];
            const bool isCurrent = (!currentPlayingPath_.empty() && track.filePath == currentPlayingPath_);

            ImGui::TableNextRow(ImGuiTableRowFlags_None, rowH);
            if (isCurrent) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ToCol32(ColAccentDim));
            }

            // Unique row ID scope keyed by trackIdx prevents any conflicting IDs across clipper rows
            ImGui::PushID(static_cast<int>(trackIdx));

            // Column 0: Selectable + Cover + Title
            ImGui::TableSetColumnIndex(0);
            const ImVec2 cellStart = ImGui::GetCursorScreenPos();
            const float cellW = ImGui::GetContentRegionAvail().x;

            bool openContext = false;
            ImGui::Selectable("##RowSel", isCurrent,
                ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick,
                ImVec2(0.0f, rowH - 2.0f));

            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                PlayTrackByIndex(trackIdx, &indices);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                openContext = true;
            }

            // Drag source to drop into queue
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                ImGui::SetDragDropPayload("TRACK_IDX", &trackIdx, sizeof(size_t));
                ImGui::Text("%s — %s", track.artist.c_str(), track.title.c_str());
                ImGui::EndDragDropSource();
            }

            // Draw cover + title on top of selectable
            const float coverY = cellStart.y + (rowH - coverSz) * 0.5f;
            ImGui::SetCursorScreenPos(ImVec2(cellStart.x + 4.0f, coverY));
            RenderCoverBox(track.coverPath, coverSz, 5.0f, "##cov");

            const float textX = cellStart.x + coverSz + 14.0f;
            const float textY = cellStart.y + (rowH - ImGui::GetFontSize()) * 0.5f;
            ImGui::SetCursorScreenPos(ImVec2(textX, textY));
            DrawTruncatedText(track.title.c_str(), cellW - coverSz - 20.0f,
                ToCol32(isCurrent ? ColAccentHover : (track.isSkipped ? ColTextMuted : ColTextPrimary)), fontBody_, 15.5f);

            int col = 1;
            const float colTextOffsetY = (rowH - ImGui::GetFontSize()) * 0.5f;

            if (showArtist) {
                ImGui::TableSetColumnIndex(col++);
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float cellMaxW = std::max(24.0f, ImGui::GetContentRegionAvail().x - 6.0f);
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + colTextOffsetY));
                if (ImGui::InvisibleButton("##ArtistCellClick", ImVec2(cellMaxW, ImGui::GetFontSize() + 4.0f))) {
                    NavigateToArtist(track.artist);
                }
                const bool artistHover = ImGui::IsItemHovered();
                if (artistHover) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                        openContext = true;
                    }
                }
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + colTextOffsetY));
                DrawTruncatedText(track.artist.c_str(), cellMaxW,
                    ToCol32(artistHover ? ColAccentHover : ColTextSecond), fontBody_, 14.5f);
            }

            if (showAlbum) {
                ImGui::TableSetColumnIndex(col++);
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + colTextOffsetY));
                DrawTruncatedText(track.album.c_str(), ImGui::GetContentRegionAvail().x - 6.0f, ToCol32(ColTextSecond), fontBody_, 14.5f);
            }

            ImGui::TableSetColumnIndex(col++);
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + colTextOffsetY));
                ImGui::PushFont(fontSmall_);
                ImGui::TextColored(ColTextSecond, "%s", track.qualityText.c_str());
                ImGui::PopFont();
            }

            ImGui::TableSetColumnIndex(col++);
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + colTextOffsetY));
                ImGui::PushFont(fontSmall_);
                ImGui::TextColored(ColTextSecond, "%s", track.sizeText.c_str());
                ImGui::PopFont();
            }

            ImGui::TableSetColumnIndex(col++);
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + colTextOffsetY));
                ImGui::PushFont(fontSmall_);
                ImGui::TextColored(ColTextSecond, "%s", track.durationText.c_str());
                ImGui::PopFont();
            }

            // Open and render strictly ONE context menu per row (zero ID conflict / zero duplication!)
            if (openContext) {
                ImGui::OpenPopup("TrackContextMenu");
            }
            RenderTrackContextMenu(track, indices, trackIdx);

            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

void MusicPlayerUI::RenderTrackContextMenu(const TrackItem& track, const std::vector<size_t>& contextList, size_t trackIndex) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
    if (ImGui::BeginPopup("TrackContextMenu")) {
        if (ImGui::MenuItem(u8"Слушать")) {
            PlayTrackByIndex(trackIndex, &contextList);
        }
        ImGui::Separator();
        if (ImGui::MenuItem(u8"Перейти на страницу исполнителя")) {
            NavigateToArtist(track.artist);
        }
        if (ImGui::MenuItem(u8"Перейти к альбому")) {
            NavigateToAlbum(track.album, track.artist);
        }
        ImGui::Separator();
        if (ImGui::MenuItem(u8"Трек в очередь")) {
            EnqueueTrack(track.filePath);
        }
        if (ImGui::MenuItem(u8"Альбом в очередь")) {
            EnqueueAlbum(track.albumLower, track.artistLower);
        }
        ImGui::Separator();
        if (ImGui::MenuItem(u8"Показать файл в папке")) {
            RevealInExplorer(track.filePath);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ColDanger);
        if (ImGui::MenuItem(u8"Удалить из списка")) {
            const std::string doomed = track.filePath;
            queuePaths_.erase(std::remove(queuePaths_.begin(), queuePaths_.end(), doomed), queuePaths_.end());
            library_.RemoveTrack(doomed);
        }
        ImGui::PopStyleColor();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void MusicPlayerUI::RenderAlbumCardGrid(const char* id, const std::vector<AlbumItem>& albums, float cardWidth) {
    const float availW = ImGui::GetContentRegionAvail().x;
    const float gap = 14.0f;
    const int cols = std::max(1, static_cast<int>((availW + gap) / (cardWidth + gap)));
    const float actualCardW = (availW - gap * (cols - 1)) / static_cast<float>(cols);
    const float coverSz = actualCardW - 16.0f;
    const float cardH = coverSz + 68.0f;
    const int numRows = (static_cast<int>(albums.size()) + cols - 1) / cols;

    ImGui::PushID(id);
    ImGuiListClipper clipper;
    clipper.Begin(numRows, cardH + gap);
    while (clipper.Step()) {
        for (int r = clipper.DisplayStart; r < clipper.DisplayEnd; ++r) {
            const float rowY = ImGui::GetCursorPosY();
            for (int c = 0; c < cols; ++c) {
                const size_t idx = static_cast<size_t>(r * cols + c);
                if (idx >= albums.size()) break;
                const AlbumItem& album = albums[idx];

                const float cardX = c * (actualCardW + gap);
                ImGui::SetCursorPos(ImVec2(cardX, rowY));
                ImGui::PushID(static_cast<int>(idx));

                const ImVec2 cardMin = ImGui::GetCursorScreenPos();
                const ImVec2 cardMax(cardMin.x + actualCardW, cardMin.y + cardH);
                ImGui::InvisibleButton("##AlbumCard", ImVec2(actualCardW, cardH));
                const bool hovered = ImGui::IsItemHovered();
                const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);

                if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                    AlbumDragPayload payload{};
                    std::snprintf(payload.titleLower, sizeof(payload.titleLower), "%s", album.titleLower.c_str());
                    std::snprintf(payload.artistLower, sizeof(payload.artistLower), "%s", album.artistLower.c_str());
                    ImGui::SetDragDropPayload("ALBUM_KEY", &payload, sizeof(payload));
                    ImGui::Text(u8"Альбом: %s", album.title.c_str());
                    ImGui::EndDragDropSource();
                }

                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(cardMin, cardMax, ToCol32(hovered ? ColBgCardHover : ColBgCard), 10.0f);
                dl->AddRect(cardMin, cardMax, ToCol32(hovered ? ColAccent : ColBorder), 10.0f, 0, hovered ? 1.5f : 1.0f);

                ImGui::SetCursorScreenPos(ImVec2(cardMin.x + 8.0f, cardMin.y + 8.0f));
                RenderCoverBox(album.coverPath, coverSz, 7.0f, "##acov");

                ImGui::SetCursorScreenPos(ImVec2(cardMin.x + 10.0f, cardMin.y + coverSz + 14.0f));
                DrawTruncatedText(album.title.c_str(), actualCardW - 20.0f, ToCol32(ColTextPrimary), fontBold_, 14.5f);

                ImGui::SetCursorScreenPos(ImVec2(cardMin.x + 10.0f, cardMin.y + coverSz + 33.0f));
                DrawTruncatedText(album.artist.c_str(), actualCardW - 20.0f, ToCol32(ColTextSecond), fontSmall_, 13.0f);

                ImGui::SetCursorScreenPos(ImVec2(cardMin.x + 10.0f, cardMin.y + coverSz + 50.0f));
                DrawTruncatedText(album.subtitleText.c_str(), actualCardW - 20.0f, ToCol32(ColTextMuted), fontSmall_, 12.5f);

                if (clicked) {
                    NavigateToAlbum(album.title, album.artist);
                }

                ImGui::PopID();
            }
            ImGui::SetCursorPosY(rowY + cardH + gap);
        }
    }
    ImGui::PopID();
}

void MusicPlayerUI::RenderAlbumsTab() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("##AlbumsTabInner", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
    ImGui::PopStyleVar();

    ImGui::SetCursorPos(ImVec2(16.0f, 14.0f));
    ImGui::PushFont(fontBold_);
    ImGui::TextColored(ColTextPrimary, "%s", TextUtil::FormatAlbumCountRu(filteredAlbumIndices_.size()).c_str());
    ImGui::PopFont();

    ImGui::SetCursorPos(ImVec2(16.0f, 48.0f));
    if (filteredAlbumIndices_.empty()) {
        ImGui::TextColored(ColTextSecond, u8"Альбомы пока не найдены.");
    } else {
        std::vector<AlbumItem> visibleAlbums;
        visibleAlbums.reserve(filteredAlbumIndices_.size());
        for (size_t idx : filteredAlbumIndices_) {
            visibleAlbums.push_back(allAlbums_[idx]);
        }
        ImGui::BeginChild("##AlbumGridScroll", ImVec2(ImGui::GetContentRegionAvail().x - 16.0f, ImGui::GetContentRegionAvail().y - 12.0f), ImGuiChildFlags_None);
        RenderAlbumCardGrid("AlbumsGrid", visibleAlbums, 168.0f);
        ImGui::EndChild();
    }
    ImGui::EndChild();
}

void MusicPlayerUI::RenderAlbumDetailTab() {
    const AlbumItem* meta = nullptr;
    for (const auto& a : allAlbums_) {
        if (a.titleLower == activeAlbumTitleLower_ && a.artistLower == activeAlbumArtistLower_) {
            meta = &a;
            break;
        }
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##AlbumDetailInner", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    const float padX = 16.0f;
    const float padY = 12.0f;
    const float availW = ImGui::GetContentRegionAvail().x;
    const float availH = ImGui::GetContentRegionAvail().y;
    const float innerW = std::max(320.0f, availW - padX * 2.0f);

    const std::string title = meta ? meta->title : activeAlbumDisplayTitle_;
    const std::string artist = meta ? meta->artist : activeAlbumDisplayArtist_;
    const std::string cover = meta ? meta->coverPath : std::string{};
    const int year = meta ? meta->year : 0;
    const std::string albumKey = activeAlbumArtistLower_ + "\n" + activeAlbumTitleLower_;

    // Top Album Banner Card (matches Screenshot 2 1:1)
    const float bannerH = 168.0f;
    ImGui::SetCursorPos(ImVec2(padX, padY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgBanner);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::BeginChild("##AlbumDetailBanner", ImVec2(innerW, bannerH), ImGuiChildFlags_Border,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    ImDrawList* bdl = ImGui::GetWindowDrawList();
    const ImVec2 bPos = ImGui::GetWindowPos();

    // Cover 140x140
    const float coverSz = 140.0f;
    ImGui::SetCursorPos(ImVec2(14.0f, 14.0f));
    RenderCoverBox(cover, coverSz, 8.0f, "##DetailAlbumCover");

    const float infoX = 14.0f + coverSz + 22.0f;
    const float maxInfoW = std::max(120.0f, innerW - infoX - 180.0f);

    // Album Title
    ImGui::SetCursorPos(ImVec2(infoX, 20.0f));
    ImGui::PushFont(fontHeader_);
    DrawTruncatedText(title.c_str(), maxInfoW, ToCol32(ColTextPrimary), fontHeader_, 23.0f);
    ImGui::PopFont();

    // Clickable Artist Name
    ImGui::SetCursorPos(ImVec2(infoX, 54.0f));
    const ImVec2 artPos = ImGui::GetCursorScreenPos();
    ImGui::PushFont(fontBold_);
    const float artBtnW = std::min(maxInfoW, ImGui::CalcTextSize(artist.c_str()).x + 8.0f);
    if (ImGui::InvisibleButton("##DetailAlbumArtistBtn", ImVec2(std::max(40.0f, artBtnW), 20.0f))) {
        NavigateToArtist(artist);
    }
    const bool artHov = ImGui::IsItemHovered();
    if (artHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::SetCursorScreenPos(artPos);
    DrawTruncatedText(artist.c_str(), maxInfoW, ToCol32(artHov ? ColAccentHover : ColTextSecond), fontBold_, 15.0f);
    ImGui::PopFont();

    // Track count subtitle
    std::string countLine = TextUtil::FormatTrackCountRu(detailTrackIndices_.size()) + u8" в альбоме";
    if (year > 0) countLine = std::to_string(year) + u8" • " + countLine;
    ImGui::SetCursorPos(ImVec2(infoX, 80.0f));
    ImGui::PushFont(fontSmall_);
    ImGui::TextColored(ColTextMuted, "%s", countLine.c_str());
    ImGui::PopFont();

    // Action Buttons: "▶ Слушать альбом" + "В очередь"
    ImGui::SetCursorPos(ImVec2(infoX, 112.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ColAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColAccentHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccent);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushFont(fontBold_);
    if (ImGui::Button(u8"    Слушать альбом", ImVec2(174.0f, 34.0f))) {
        PlayAlbumImmediately(activeAlbumTitleLower_, activeAlbumArtistLower_);
    }
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    bdl->AddTriangleFilled(
        ImVec2(bPos.x + infoX + 16.0f, bPos.y + 123.0f),
        ImVec2(bPos.x + infoX + 25.0f, bPos.y + 129.0f),
        ImVec2(bPos.x + infoX + 16.0f, bPos.y + 135.0f),
        IM_COL32_WHITE);

    ImGui::SetCursorPos(ImVec2(infoX + 184.0f, 112.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushFont(fontSmall_);
    if (ImGui::Button(u8"В очередь", ImVec2(106.0f, 34.0f))) {
        EnqueueAlbum(activeAlbumTitleLower_, activeAlbumArtistLower_);
    }
    ImGui::PopFont();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);

    // Back button top-right: "← Назад к трекам"
    const float backW = 152.0f;
    const float backX = innerW - backW - 18.0f;
    ImGui::SetCursorPos(ImVec2(backX, 16.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushFont(fontSmall_);
    if (ImGui::Button(u8"    Назад к трекам", ImVec2(backW, 28.0f))) {
        activeTab_ = ActiveTab::Tracks;
        ImGui::PopFont();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
        ImGui::EndChild();
        ImGui::EndChild();
        return;
    }
    ImGui::PopFont();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(3);
    DrawIconBack(bdl, ImVec2(bPos.x + backX + 16.0f, bPos.y + 30.0f), 5.2f, ToCol32(ColTextSecond));

    ImGui::EndChild();

    // Lower Album Tracklist Card (matches Screenshot 2 1:1 with Skip buttons & remembered selection)
    const float listY = padY + bannerH + 14.0f;
    const float listH = std::max(100.0f, availH - listY - 12.0f);
    ImGui::SetCursorPos(ImVec2(padX, listY));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgBanner);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    ImGui::BeginChild("##AlbumDetailTracksCard", ImVec2(innerW, listH), ImGuiChildFlags_Border);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    ImDrawList* tdl = ImGui::GetWindowDrawList();
    int rememberedIdx = -1;
    auto rIt = lastSelectedAlbumTrackByKey_.find(albumKey);
    if (rIt != lastSelectedAlbumTrackByKey_.end() &&
        rIt->second >= 0 &&
        rIt->second < static_cast<int>(detailTrackIndices_.size())) {
        rememberedIdx = rIt->second;
    }

    constexpr float kRowH = 42.0f;
    if (pendingAlbumDetailScroll_) {
        const float targetY = (rememberedIdx >= 0)
            ? std::max(0.0f, rememberedIdx * kRowH - ImGui::GetWindowHeight() * 0.35f)
            : 0.0f;
        const float curY = ImGui::GetScrollY();
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
        const float nextY = curY + (targetY - curY) * std::min(1.0f, dt * 14.0f);
        ImGui::SetScrollY(nextY);
        if (std::fabs(targetY - nextY) < 1.5f) {
            ImGui::SetScrollY(targetY);
            pendingAlbumDetailScroll_ = false;
        }
    }

    for (int row = 0; row < static_cast<int>(detailTrackIndices_.size()); ++row) {
        const size_t trackIdx = detailTrackIndices_[static_cast<size_t>(row)];
        const TrackItem& tr = allTracks_[trackIdx];
        const bool isPlaying = (!currentPlayingPath_.empty() && tr.filePath == currentPlayingPath_);
        const bool isRemembered = (row == rememberedIdx);

        ImGui::PushID(static_cast<int>(trackIdx));
        const ImVec2 rMin = ImGui::GetCursorScreenPos();
        const float rW = std::max(160.0f, ImGui::GetContentRegionAvail().x - 4.0f);
        const float rH = 38.0f;

        const float durW = 50.0f;
        const float skipW = 50.0f;
        const float skipH = 24.0f;
        const float skipX = rMin.x + rW - durW - skipW - 14.0f;
        const float skipY = rMin.y + (rH - skipH) * 0.5f;

        const float playHitW = std::max(80.0f, skipX - rMin.x - 8.0f);
        if (ImGui::InvisibleButton("##AlbDetailRowPlay", ImVec2(playHitW, rH))) {
            lastSelectedAlbumTrackByKey_[albumKey] = row;
            PlayTrackByIndex(trackIdx, &detailTrackIndices_);
        }
        const bool rowHov = ImGui::IsItemHovered();
        if (rowHov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        const ImVec2 rMax(rMin.x + rW, rMin.y + rH);
        if (isPlaying) {
            tdl->AddRectFilled(rMin, rMax, ToCol32(ColAccentDim), 6.0f);
            tdl->AddRect(rMin, rMax, ToCol32(ImVec4(0.231f, 0.510f, 0.965f, 0.45f)), 6.0f, 0, 1.0f);
        } else if (isRemembered) {
            tdl->AddRectFilled(rMin, rMax, ToCol32(ImVec4(0.10f, 0.145f, 0.21f, 0.95f)), 6.0f);
            tdl->AddRect(rMin, rMax, ToCol32(ImVec4(0.231f, 0.510f, 0.965f, 0.30f)), 6.0f, 0, 1.0f);
        } else if (rowHov) {
            tdl->AddRectFilled(rMin, rMax, ToCol32(ColBgCardHover), 6.0f);
        }

        // Row number
        char numBuf[16];
        std::snprintf(numBuf, sizeof(numBuf), "%d", row + 1);
        tdl->AddText(fontSmall_, 13.0f, ImVec2(rMin.x + 12.0f, rMin.y + 12.0f),
            ToCol32(isPlaying ? ColAccentHover : ColTextMuted), numBuf);

        // Title + Artist inline (matches Screenshot 2)
        const float tx = rMin.x + 42.0f;
        ImGui::PushFont(fontBold_);
        const float titleW = ImGui::CalcTextSize(tr.title.c_str()).x;
        ImGui::PopFont();
        const float maxTitleW = std::max(40.0f, playHitW - 50.0f);
        const ImVec4 tClip(tx, rMin.y, tx + maxTitleW, rMin.y + rH);
        tdl->AddText(fontBold_, 14.5f, ImVec2(tx, rMin.y + 11.0f),
            ToCol32(isPlaying ? ColAccentHover : (tr.isSkipped ? ColTextMuted : ColTextPrimary)),
            tr.title.c_str(), nullptr, 0.0f, &tClip);

        const float ax = tx + titleW + 10.0f;
        if (ax < tx + maxTitleW - 24.0f) {
            const ImVec4 aClip(ax, rMin.y, tx + maxTitleW, rMin.y + rH);
            tdl->AddText(fontSmall_, 13.5f, ImVec2(ax, rMin.y + 12.0f),
                ToCol32(ColTextMuted), tr.artist.c_str(), nullptr, 0.0f, &aClip);
        }

        // Skip button (#1E2631 off / #DC2626 red on)
        ImGui::SetCursorScreenPos(ImVec2(skipX, skipY));
        ImGui::PushStyleColor(ImGuiCol_Button, tr.isSkipped ? ColSkipOnBg : ColSkipOffBg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tr.isSkipped ? ColSkipOnHov : ColSkipOffHov);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, tr.isSkipped ? ColSkipOnBg : ColSkipOffHov);
        ImGui::PushStyleColor(ImGuiCol_Border, tr.isSkipped ? ColSkipOnHov : ColBorderSoft);
        ImGui::PushStyleColor(ImGuiCol_Text, tr.isSkipped ? ImVec4(1, 1, 1, 1) : ColSkipOffTxt);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushFont(fontSmall_);
        if (ImGui::Button("Skip##track_skip", ImVec2(skipW, skipH))) {
            ToggleTrackSkipped(tr.filePath, !tr.isSkipped);
        }
        ImGui::PopFont();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(5);

        // Duration right-aligned
        ImGui::PushFont(fontSmall_);
        const float dW = ImGui::CalcTextSize(tr.durationText.c_str()).x;
        tdl->AddText(fontSmall_, 13.0f, ImVec2(rMin.x + rW - dW - 12.0f, rMin.y + 12.0f),
            ToCol32(ColTextSecond), tr.durationText.c_str());
        ImGui::PopFont();

        ImGui::SetCursorScreenPos(ImVec2(rMin.x, rMin.y + kRowH));
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::EndChild();
}

void MusicPlayerUI::RenderArtistDetailTab() {
    ArtistPageFonts fonts;
    fonts.body = fontBody_;
    fonts.bold = fontBold_;
    fonts.header = fontHeader_;
    fonts.caption = fontSmall_;

    ArtistPageCallbacks callbacks;
    callbacks.onBack = [this]() {
        activeTab_ = ActiveTab::Tracks;
    };
    callbacks.onPlayTrack = [this](const std::string& filePath, const std::vector<std::string>& contextPaths) {
        playbackContextPaths_ = contextPaths;
        if (audio_.PlayFile(filePath)) {
            currentPlayingPath_ = filePath;
            isSeeking_ = false;
        }
    };
    callbacks.onPlayAll = [this](const std::vector<std::string>& allArtistPaths) {
        if (allArtistPaths.empty()) return;
        playbackContextPaths_ = allArtistPaths;
        queuePaths_.clear();
        for (size_t i = 1; i < allArtistPaths.size(); ++i) {
            queuePaths_.push_back(allArtistPaths[i]);
        }
        if (audio_.PlayFile(allArtistPaths.front())) {
            currentPlayingPath_ = allArtistPaths.front();
            isSeeking_ = false;
        }
    };
    callbacks.onEnqueueAll = [this](const std::vector<std::string>& allArtistPaths) {
        for (const auto& p : allArtistPaths) {
            queuePaths_.push_back(p);
        }
    };
    callbacks.onToggleSkip = [this](const std::string& filePath, bool newSkipped) {
        ToggleTrackSkipped(filePath, newSkipped);
    };

    artistPage_.Render(textures_, currentPlayingPath_, allTracks_, pathToIndex_, fonts, callbacks);
}

void MusicPlayerUI::RenderQueueSidebar(float width, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgPanel);
    ImGui::BeginChild("##QueueSidebar", ImVec2(width, height), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    dl->AddLine(wp, ImVec2(wp.x, wp.y + height), ToCol32(ColBorder), 1.0f);

    // Header
    ImGui::SetCursorPos(ImVec2(14.0f, 14.0f));
    ImGui::PushFont(fontBold_);
    ImGui::TextColored(ColTextPrimary, u8"Очередь воспроизведения");
    ImGui::PopFont();

    ImGui::SetCursorPos(ImVec2(14.0f, 36.0f));
    ImGui::PushFont(fontSmall_);
    ImGui::TextColored(ColTextMuted, "%s", TextUtil::FormatTrackCountRu(queuePaths_.size()).c_str());
    ImGui::PopFont();

    // Inner bordered box with Drag & Drop target
    const float listTop = 62.0f;
    const float footerH = 54.0f;
    const float boxH = std::max(80.0f, height - listTop - footerH);

    ImGui::SetCursorPos(ImVec2(10.0f, listTop));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgMain);
    ImGui::BeginChild("##QueueDropZone", ImVec2(width - 20.0f, boxH), ImGuiChildFlags_Border);
    ImGui::PopStyleColor();

    if (queuePaths_.empty()) {
        ImGui::PushFont(fontSmall_);
        const char* hint1 = u8"Перетащите треки сюда.";
        const char* hint2 = u8"Двойной клик по треку\nзапускает воспроизведение.";
        const float w1 = ImGui::CalcTextSize(hint1).x;
        ImGui::SetCursorPos(ImVec2(std::max(10.0f, (width - 20.0f - w1) * 0.5f), boxH * 0.36f));
        ImGui::TextColored(ColTextMuted, "%s", hint1);
        const float w2 = ImGui::CalcTextSize(hint2).x;
        ImGui::SetCursorPos(ImVec2(std::max(10.0f, (width - 20.0f - w2) * 0.5f), boxH * 0.36f + 26.0f));
        ImGui::TextColored(ColTextMuted, "%s", hint2);
        ImGui::PopFont();
    } else {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(queuePaths_.size()), 48.0f);
        int removeIdx = -1;
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const std::string& qpath = queuePaths_[static_cast<size_t>(i)];
                const TrackItem* tr = FindTrackByPath(qpath);
                if (!tr) continue;

                ImGui::PushID(i);
                const ImVec2 rowStart = ImGui::GetCursorScreenPos();
                const float rowW = ImGui::GetContentRegionAvail().x;
                ImGui::Selectable("##QRow", false, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick, ImVec2(rowW, 46.0f));
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    if (audio_.PlayFile(qpath)) {
                        currentPlayingPath_ = qpath;
                        removeIdx = i;
                    }
                }

                ImGui::SetCursorScreenPos(ImVec2(rowStart.x + 6.0f, rowStart.y + 6.0f));
                RenderCoverBox(tr->coverPath, 34.0f, 5.0f, "##qcov");

                ImGui::SetCursorScreenPos(ImVec2(rowStart.x + 48.0f, rowStart.y + 6.0f));
                DrawTruncatedText(tr->title.c_str(), rowW - 76.0f, ToCol32(ColTextPrimary), fontBody_, 14.0f);
                ImGui::SetCursorScreenPos(ImVec2(rowStart.x + 48.0f, rowStart.y + 24.0f));
                DrawTruncatedText(tr->artist.c_str(), rowW - 76.0f, ToCol32(ColTextSecond), fontSmall_, 12.5f);

                ImGui::SetCursorScreenPos(ImVec2(rowStart.x + rowW - 24.0f, rowStart.y + 12.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
                if (ImGui::Button("##RmQ", ImVec2(20.0f, 20.0f))) {
                    removeIdx = i;
                }
                DrawIconClose(ImGui::GetWindowDrawList(), ImVec2(rowStart.x + rowW - 14.0f, rowStart.y + 22.0f), 3.8f, ToCol32(ColTextMuted));
                ImGui::PopStyleColor(2);

                ImGui::PopID();
            }
        }
        if (removeIdx >= 0 && static_cast<size_t>(removeIdx) < queuePaths_.size()) {
            queuePaths_.erase(queuePaths_.begin() + removeIdx);
        }
    }
    ImGui::EndChild();

    // Accept Drag & Drop payloads onto the entire queue drop zone
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("TRACK_IDX")) {
            const size_t idx = *static_cast<const size_t*>(p->Data);
            if (idx < allTracks_.size()) {
                EnqueueTrack(allTracks_[idx].filePath);
            }
        } else if (const ImGuiPayload* p2 = ImGui::AcceptDragDropPayload("ALBUM_KEY")) {
            const auto* ap = static_cast<const AlbumDragPayload*>(p2->Data);
            EnqueueAlbum(ap->titleLower, ap->artistLower);
        }
        ImGui::EndDragDropTarget();
    }

    // Bottom buttons
    ImGui::SetCursorPos(ImVec2(10.0f, height - footerH + 10.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ColBgCard);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    if (ImGui::Button(u8"Очистить", ImVec2(width - 20.0f, 32.0f))) {
        queuePaths_.clear();
    }
    ImGui::PopStyleColor(2);

    ImGui::EndChild();
}

void MusicPlayerUI::RenderBottomBar(float width, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ColBgPanel);
    ImGui::BeginChild("##BottomBar", ImVec2(width, height), ImGuiChildFlags_None,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    dl->AddLine(wp, ImVec2(wp.x + width, wp.y), ToCol32(ColBorder), 1.0f);

    const TrackItem* current = FindTrackByPath(currentPlayingPath_);
    const float sideW = std::clamp(width * 0.25f, 180.0f, 300.0f);

    // LEFT: Cover + Title + Artist
    ImGui::SetCursorPos(ImVec2(14.0f, (height - 54.0f) * 0.5f));
    RenderCoverBox(current ? current->coverPath : std::string{}, 54.0f, 6.0f, "##NowCov");

    const float infoX = 78.0f;
    const float infoMaxW = sideW - infoX - 8.0f;
    if (current) {
        const float linkW = std::max(40.0f, infoMaxW);
        ImGui::SetCursorPos(ImVec2(infoX, 20.0f));
        const ImVec2 tPos = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##NowTitleBtn", ImVec2(linkW, 20.0f))) {
            NavigateToAlbum(current->album, current->artist);
        }
        const bool tHover = ImGui::IsItemHovered();
        ImGui::SetCursorScreenPos(tPos);
        DrawTruncatedText(current->title.c_str(), linkW,
            ToCol32(tHover ? ColAccentHover : ColTextPrimary), fontBold_, 15.0f);

        ImGui::SetCursorPos(ImVec2(infoX, 42.0f));
        const ImVec2 aPos = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##NowArtistBtn", ImVec2(linkW, 18.0f))) {
            NavigateToArtist(current->artist);
        }
        const bool aHover = ImGui::IsItemHovered();
        ImGui::SetCursorScreenPos(aPos);
        DrawTruncatedText(current->artist.c_str(), linkW,
            ToCol32(aHover ? ColTextPrimary : ColTextSecond), fontSmall_, 13.5f);
    } else {
        ImGui::SetCursorPos(ImVec2(infoX, 30.0f));
        ImGui::PushFont(fontSmall_);
        ImGui::TextColored(ColTextMuted, u8"Ничего не играет");
        ImGui::PopFont();
    }

    // CENTER: Transport buttons (Repeat-Off, Repeat-Count, Prev, Play/Pause, Next, Down/Shuffle)
    const float centerW = std::max(280.0f, width - sideW * 2.0f);
    const float centerMidX = width * 0.5f;
    const bool playing = audio_.IsPlaying();
    const float rowCY = 28.0f;

    // 1. «Отключить повтор» (Repeat icon with diagonal slash overlay when active)
    {
        const bool offActive = repeatOffActive_ || (repeatRemaining_ <= 0);
        const float btnW = 32.0f;
        const float btnH = 30.0f;
        const float btnX = centerMidX - 164.0f;
        const float btnY = rowCY - btnH * 0.5f;
        ImGui::SetCursorPos(ImVec2(btnX, btnY));
        ImGui::PushStyleColor(ImGuiCol_Button, offActive ? ColAccentDim : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccentDim);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        if (ImGui::Button("##RepeatOffBtn", ImVec2(btnW, btnH))) {
            repeatOffActive_ = true;
            repeatRemaining_ = 0;
        }
        const bool hov = ImGui::IsItemHovered();
        if (hov) {
            ImGui::SetTooltip(u8"Отключить повтор");
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        const ImU32 iconCol = ToCol32(offActive ? ColAccentHover : (hov ? ColTextPrimary : ColTextSecond));
        DrawIconRepeat(dl, ImVec2(wp.x + btnX + btnW * 0.5f, wp.y + rowCY), 7.6f, iconCol, true);
    }

    // 2. «Счётчик повторов трека» (Left-click: +1, Right-click: modal input)
    {
        const bool countActive = (!repeatOffActive_ && repeatRemaining_ > 0);
        const float btnW = 52.0f;
        const float btnH = 30.0f;
        const float btnX = centerMidX - 124.0f;
        const float btnY = rowCY - btnH * 0.5f;
        ImGui::SetCursorPos(ImVec2(btnX, btnY));
        ImGui::PushStyleColor(ImGuiCol_Button, countActive ? ColAccentDim : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccentDim);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        if (ImGui::Button("##RepeatCountBtn", ImVec2(btnW, btnH))) {
            repeatOffActive_ = false;
            repeatRemaining_ = std::min(999, repeatRemaining_ + 1);
        }
        const bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            repeatEditValue_ = repeatRemaining_;
            openRepeatModalRequested_ = true;
            focusRepeatInput_ = true;
        }
        if (hov) {
            ImGui::SetTooltip(u8"Повтор трека: ЛКМ (+1), ПКМ (задать число)");
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);

        const ImU32 iconCol = ToCol32(countActive ? ColAccentHover : (hov ? ColTextPrimary : ColTextSecond));
        DrawIconRepeat(dl, ImVec2(wp.x + btnX + 14.0f, wp.y + rowCY), 6.8f, iconCol, false);

        char cntBuf[16];
        std::snprintf(cntBuf, sizeof(cntBuf), "%d", repeatRemaining_);
        const ImVec2 cntSz = fontSmall_->CalcTextSizeA(13.0f, 100.0f, 0.0f, cntBuf);
        dl->AddText(fontSmall_, 13.0f,
            ImVec2(wp.x + btnX + 25.0f + (btnW - 29.0f - cntSz.x) * 0.5f, wp.y + rowCY - cntSz.y * 0.5f),
            ToCol32(countActive ? ColAccentHover : (hov ? ColTextPrimary : ColTextSecond)), cntBuf);
    }

    // 3. Prev (|<)
    ImGui::SetCursorPos(ImVec2(centerMidX - 64.0f, rowCY - 16.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    if (ImGui::Button("##PrevBtn", ImVec2(32.0f, 32.0f))) {
        PlayPrev();
    }
    DrawIconPrev(dl, ImVec2(wp.x + centerMidX - 48.0f, wp.y + rowCY), 7.5f, ToCol32(ColTextPrimary));
    ImGui::PopStyleColor(2);

    // 4. Circular white Play/Pause button
    ImGui::SetCursorPos(ImVec2(centerMidX - 20.0f, rowCY - 20.0f));
    if (ImGui::InvisibleButton("##PlayPauseBtn", ImVec2(40.0f, 40.0f))) {
        if (!audio_.HasActiveSound() && !filteredTrackIndices_.empty()) {
            PlayTrackByIndex(filteredTrackIndices_.front(), &filteredTrackIndices_);
        } else {
            audio_.TogglePlayPause();
        }
    }
    const bool ppHover = ImGui::IsItemHovered();
    const ImVec2 ppCenter(wp.x + centerMidX, wp.y + rowCY);
    dl->AddCircleFilled(ppCenter, 19.0f, ToCol32(ppHover ? ColAccentHover : ColTextPrimary), 32);
    if (playing) {
        DrawIconPause(dl, ppCenter, 8.5f, ToCol32(ColBgMain));
    } else {
        DrawIconPlay(dl, ImVec2(ppCenter.x + 1.5f, ppCenter.y), 8.5f, ToCol32(ColBgMain));
    }

    // 5. Next (>|)
    ImGui::SetCursorPos(ImVec2(centerMidX + 32.0f, rowCY - 16.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    if (ImGui::Button("##NextBtn", ImVec2(32.0f, 32.0f))) {
        PlayNext();
    }
    DrawIconNext(dl, ImVec2(wp.x + centerMidX + 48.0f, wp.y + rowCY), 7.5f, ToCol32(ColTextPrimary));
    ImGui::PopStyleColor(2);

    // 6. «Порядок воспроизведения / Случайно» (Default: ↓ down arrow; Active: crossed arrows in #3B82F6)
    {
        const float btnW = 32.0f;
        const float btnH = 30.0f;
        const float btnX = centerMidX + 72.0f;
        const float btnY = rowCY - btnH * 0.5f;
        ImGui::SetCursorPos(ImVec2(btnX, btnY));
        ImGui::PushStyleColor(ImGuiCol_Button, shuffleEnabled_ ? ColAccentDim : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccentDim);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        if (ImGui::Button("##OrderShuffleBtn", ImVec2(btnW, btnH))) {
            shuffleEnabled_ = !shuffleEnabled_;
        }
        const bool hov = ImGui::IsItemHovered();
        if (hov) {
            ImGui::SetTooltip(shuffleEnabled_
                ? u8"Случайный порядок (нажмите для порядка по списку)"
                : u8"По порядку (нажмите для случайного воспроизведения)");
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        const ImVec2 ic(wp.x + btnX + btnW * 0.5f, wp.y + rowCY);
        if (shuffleEnabled_) {
            DrawIconShuffle(dl, ic, 7.6f, ToCol32(ColAccent));
        } else {
            DrawIconArrowDown(dl, ic, 7.4f, ToCol32(hov ? ColTextPrimary : ColTextSecond));
        }
    }

    // Seek bar with drag guard
    const double totalSec = audio_.GetTotalSeconds();
    const double curSec = audio_.GetCurrentSeconds();
    float sliderVal = isSeeking_ ? seekPreviewSec_ : static_cast<float>(curSec);
    const float maxSec = static_cast<float>(std::max(1.0, totalSec));
    const float sliderW = std::clamp(centerW - 110.0f, 140.0f, 520.0f);
    const float sliderX = centerMidX - sliderW * 0.5f;

    const std::string curLabel = TextUtil::FormatDuration(isSeeking_ ? static_cast<double>(seekPreviewSec_) : curSec);
    const std::string totLabel = TextUtil::FormatDuration(totalSec);

    ImGui::PushFont(fontSmall_);
    const float curLW = ImGui::CalcTextSize(curLabel.c_str()).x;
    ImGui::SetCursorPos(ImVec2(sliderX - curLW - 10.0f, 56.0f));
    ImGui::TextColored(ColTextSecond, "%s", curLabel.c_str());

    ImGui::SetCursorPos(ImVec2(sliderX, 53.0f));
    CustomSlider("##SeekSlider", &sliderVal, 0.0f, maxSec, sliderW, 4.0f, 6.0f);
    if (ImGui::IsItemActive()) {
        isSeeking_ = true;
        seekPreviewSec_ = sliderVal;
    }
    if (ImGui::IsItemDeactivatedAfterEdit() || (ImGui::IsItemDeactivated() && isSeeking_)) {
        if (audio_.HasActiveSound()) {
            audio_.SeekSeconds(static_cast<double>(sliderVal));
        }
        isSeeking_ = false;
    }

    ImGui::SetCursorPos(ImVec2(sliderX + sliderW + 10.0f, 56.0f));
    ImGui::TextColored(ColTextSecond, "%s", totLabel.c_str());
    ImGui::PopFont();

    // RIGHT: Mute + Volume slider
    const float volSliderW = 112.0f;
    const float volX = width - volSliderW - 22.0f;
    ImGui::SetCursorPos(ImVec2(volX - 34.0f, 27.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
    if (ImGui::Button("##MuteBtn", ImVec2(28.0f, 28.0f))) {
        muted_ = !muted_;
        if (muted_) {
            if (volume_ > 0.01f) lastNonZeroVolume_ = volume_;
            volume_ = 0.0f;
        } else {
            volume_ = lastNonZeroVolume_ > 0.01f ? lastNonZeroVolume_ : 0.75f;
        }
        audio_.SetVolume(volume_);
    }
    DrawIconSpeaker(dl, ImVec2(wp.x + volX - 20.0f, wp.y + 41.0f), 9.0f, ToCol32(muted_ ? ColDanger : ColTextPrimary), muted_ || volume_ <= 0.001f);
    ImGui::PopStyleColor(2);

    ImGui::SetCursorPos(ImVec2(volX, 31.0f));
    if (CustomSlider("##VolSlider", &volume_, 0.0f, 1.0f, volSliderW, 3.5f, 5.5f)) {
        muted_ = (volume_ <= 0.001f);
        if (!muted_) lastNonZeroVolume_ = volume_;
        audio_.SetVolume(volume_);
    }

    ImGui::EndChild();
}

void MusicPlayerUI::RenderRepeatCountModal() {
    constexpr const char* kModalId = "RepeatCountModal";
    if (openRepeatModalRequested_) {
        openRepeatModalRequested_ = false;
        ImGui::OpenPopup(kModalId);
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(340.0f, 0.0f), ImGuiCond_Always);

    ImGui::PushStyleColor(ImGuiCol_PopupBg, ColBgPanel);
    ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
    ImGui::PushStyleColor(ImGuiCol_TitleBg, ColBgPanel);
    ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ColBgPanel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 16.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);

    bool open = true;
    const ImGuiWindowFlags modalFlags =
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar;

    if (ImGui::BeginPopupModal(kModalId, &open, modalFlags)) {
        const ImVec2 winPos = ImGui::GetWindowPos();
        const float winW = ImGui::GetWindowWidth();

        ImGui::PushFont(fontBold_);
        ImGui::TextColored(ColTextPrimary, u8"Количество повторов");
        ImGui::PopFont();
        const float afterTitleY = ImGui::GetCursorPosY();

        // Top-right close X button
        ImGui::SetCursorScreenPos(ImVec2(winPos.x + winW - 38.0f, winPos.y + 12.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
        if (ImGui::Button("##CloseRepeatModal", ImVec2(24.0f, 24.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        DrawIconClose(ImGui::GetWindowDrawList(),
            ImVec2(winPos.x + winW - 26.0f, winPos.y + 24.0f), 4.5f, ToCol32(ColTextSecond));
        ImGui::PopStyleColor(2);

        ImGui::SetCursorPosY(std::max(afterTitleY, 40.0f));

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        ImGui::PushFont(fontSmall_);
        ImGui::TextColored(ColTextSecond, u8"Введите число повторов (0 — без повтора)");
        ImGui::PopFont();

        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        if (focusRepeatInput_) {
            ImGui::SetKeyboardFocusHere();
            focusRepeatInput_ = false;
        }

        ImGui::PushStyleColor(ImGuiCol_FrameBg, ColBgCard);
        ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 8.0f));
        ImGui::SetNextItemWidth(-1.0f);
        const bool enterPressed = ImGui::InputInt(
            "##RepeatCountInput", &repeatEditValue_, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue);
        if (repeatEditValue_ < 0) repeatEditValue_ = 0;
        if (repeatEditValue_ > 999) repeatEditValue_ = 999;
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);

        ImGui::Dummy(ImVec2(0.0f, 10.0f));

        auto applyAndClose = [&]() {
            repeatRemaining_ = std::clamp(repeatEditValue_, 0, 999);
            repeatOffActive_ = (repeatRemaining_ == 0);
            ImGui::CloseCurrentPopup();
        };

        const float btnGap = 8.0f;
        const float saveW = 112.0f;
        const float cancelW = 92.0f;
        const float rightStart = winW - 20.0f - saveW - cancelW - btnGap;
        ImGui::SetCursorPosX(std::max(20.0f, rightStart));

        ImGui::PushStyleColor(ImGuiCol_Button, ColBgCard);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColBgCardHover);
        ImGui::PushStyleColor(ImGuiCol_Border, ColBorderSoft);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        if (ImGui::Button(u8"Отмена", ImVec2(cancelW, 32.0f))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);

        ImGui::SameLine(0.0f, btnGap);

        ImGui::PushStyleColor(ImGuiCol_Button, ColAccent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColAccentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColAccent);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushFont(fontBold_);
        if (ImGui::Button(u8"Сохранить", ImVec2(saveW, 32.0f)) || enterPressed) {
            applyAndClose();
        }
        ImGui::PopFont();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);

        ImGui::EndPopup();
    }

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(4);
}
