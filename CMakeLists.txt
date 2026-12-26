cmake_minimum_required(VERSION 3.20)
project(MusicPlayer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static MSVC runtime (/MT) so MusicPlayer.exe runs standalone without external VC++ DLLs
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)

# 1. Dear ImGui (pinned stable release with Win32 + DirectX 11 backends)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.5
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imgui)

# 2. miniaudio (single-header audio playback, seeking & decoder probing)
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(miniaudio)

# 3. nlohmann/json (fast JSON library index storage)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# 4. stb (stb_image & stb_image_write for cover decoding & JPEG thumbnails)
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(stb)

set(IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
)

add_executable(MusicPlayer WIN32
    src/main.cpp
    src/AudioEngine.h
    src/AudioEngine.cpp
    src/TextureCache.h
    src/TextureCache.cpp
    src/Library.h
    src/Library.cpp
    src/UI.h
    src/UI.cpp
    src/ArtistPage.h
    src/ArtistPage.cpp
    src/ArtistPhotoService.h
    src/ArtistPhotoService.cpp
    src/Models.h
    ${IMGUI_SOURCES}
)

target_include_directories(MusicPlayer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${imgui_SOURCE_DIR}/misc/cpp
    ${miniaudio_SOURCE_DIR}
    ${stb_SOURCE_DIR}
)

target_compile_definitions(MusicPlayer PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(MusicPlayer PRIVATE
        /utf-8
        /W3
        /permissive-
        /MP
    )
endif()

target_link_libraries(MusicPlayer PRIVATE
    nlohmann_json::nlohmann_json
    d3d11
    dxgi
    d3dcompiler
    ole32
    shell32
    comdlg32
    uuid
    winhttp
)
