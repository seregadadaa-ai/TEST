#include "ArtistPhotoService.h"
#include "AudioEngine.h"
#include "Library.h"
#include "TextureCache.h"
#include "UI.h"

#include <Windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <objbase.h>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <tchar.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

ID3D11Device* g_pd3dDevice = nullptr;
ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
IDXGISwapChain* g_pSwapChain = nullptr;
ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
UINT g_ResizeWidth = 0;
UINT g_ResizeHeight = 0;
HWND g_MainHwnd = nullptr;
bool g_IsMiniMode = false;
RECT g_SavedNormalRect{ 100, 100, 1380, 880 };
bool g_SavedMaximized = false;
constexpr int kMiniDefaultW = 340;
constexpr int kMiniDefaultH = 460;
constexpr int kMiniResizeBorder = 6;

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    if (SUCCEEDED(g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer))) && pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) {
        g_mainRenderTargetView->Release();
        g_mainRenderTargetView = nullptr;
    }
}

bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 0;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel{};
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };

    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION,
        &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED) {
        res = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION,
            &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    }
    if (FAILED(res)) return false;

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void EnableDarkTitleBar(HWND hwnd) {
    // Dynamically resolve DwmSetWindowAttribute so builds succeed on older and newer Windows SDKs.
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (fn) {
        BOOL dark = TRUE;
        constexpr DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_NEW = 20;
        constexpr DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_OLD = 19;
        if (FAILED(fn(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_NEW, &dark, sizeof(dark)))) {
            fn(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_OLD, &dark, sizeof(dark));
        }
    }
    FreeLibrary(dwm);
}

void SetWindowCornerRounding(HWND hwnd, bool rounded) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (fn) {
        constexpr DWORD DWMWA_WINDOW_CORNER_PREFERENCE = 33;
        const int preference = rounded ? 2 /* DWMWCP_ROUND */ : 0 /* DWMWCP_DEFAULT */;
        fn(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference));
    }
    FreeLibrary(dwm);
}

void ApplyMiniModeWindow(HWND hwnd, bool enableMini) {
    if (!hwnd || g_IsMiniMode == enableMini) return;

    if (enableMini) {
        g_SavedMaximized = (IsZoomed(hwnd) != FALSE);
        if (g_SavedMaximized) {
            ShowWindow(hwnd, SW_RESTORE);
        }
        GetWindowRect(hwnd, &g_SavedNormalRect);

        const int cx = (g_SavedNormalRect.left + g_SavedNormalRect.right) / 2;
        const int cy = (g_SavedNormalRect.top + g_SavedNormalRect.bottom) / 2;

        g_IsMiniMode = true;
        SetWindowLongW(hwnd, GWL_STYLE, WS_POPUP | WS_MINIMIZEBOX | WS_VISIBLE);
        SetWindowCornerRounding(hwnd, true);
        SetWindowPos(
            hwnd,
            HWND_TOP,
            cx - kMiniDefaultW / 2,
            cy - kMiniDefaultH / 2,
            kMiniDefaultW,
            kMiniDefaultH,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        g_IsMiniMode = false;
        SetWindowLongW(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowCornerRounding(hwnd, false);
        const int w = g_SavedNormalRect.right - g_SavedNormalRect.left;
        const int h = g_SavedNormalRect.bottom - g_SavedNormalRect.top;
        SetWindowPos(
            hwnd,
            HWND_TOP,
            g_SavedNormalRect.left,
            g_SavedNormalRect.top,
            w > 760 ? w : 1280,
            h > 480 ? h : 780,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        if (g_SavedMaximized) {
            ShowWindow(hwnd, SW_MAXIMIZE);
        }
    }
}

void ResetMiniWindowSize(HWND hwnd) {
    if (!hwnd || !g_IsMiniMode) return;
    RECT rc{};
    GetWindowRect(hwnd, &rc);
    const int cx = (rc.left + rc.right) / 2;
    const int cy = (rc.top + rc.bottom) / 2;
    SetWindowPos(
        hwnd,
        nullptr,
        cx - kMiniDefaultW / 2,
        cy - kMiniDefaultH / 2,
        kMiniDefaultW,
        kMiniDefaultH,
        SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // Handle 8-way resize borders FIRST in mini-player mode so edges & corners always resize smoothly.
    if (msg == WM_NCHITTEST && g_IsMiniMode) {
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        RECT rc{};
        GetWindowRect(hWnd, &rc);

        const bool left   = (pt.x >= rc.left && pt.x < rc.left + kMiniResizeBorder);
        const bool right  = (pt.x <= rc.right && pt.x > rc.right - kMiniResizeBorder);
        const bool top    = (pt.y >= rc.top && pt.y < rc.top + kMiniResizeBorder);
        const bool bottom = (pt.y <= rc.bottom && pt.y > rc.bottom - kMiniResizeBorder);

        if (top && left)     return HTTOPLEFT;
        if (top && right)    return HTTOPRIGHT;
        if (bottom && left)  return HTBOTTOMLEFT;
        if (bottom && right) return HTBOTTOMRIGHT;
        if (left)            return HTLEFT;
        if (right)           return HTRIGHT;
        if (top)             return HTTOP;
        if (bottom)          return HTBOTTOM;
        return HTCLIENT;
    }

    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }

    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_ResizeWidth = LOWORD(lParam);
        g_ResizeHeight = HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        if (g_IsMiniMode) {
            mmi->ptMinTrackSize.x = 240;
            mmi->ptMinTrackSize.y = 320;
        } else {
            mmi->ptMinTrackSize.x = 760;
            mmi->ptMinTrackSize.y = 480;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    // Pre-painted dark background brush (#0F141A) eliminates white startup flash
    HBRUSH darkBrush = CreateSolidBrush(RGB(15, 20, 26));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = darkBrush;
    wc.lpszClassName = L"MusicPlayerDX11Class";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowW(
        wc.lpszClassName,
        L"MusicPlayer",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1280, 780,
        nullptr, nullptr, wc.hInstance, nullptr);

    if (!hwnd) {
        if (darkBrush) DeleteObject(darkBrush);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        if (SUCCEEDED(comHr)) CoUninitialize();
        return 1;
    }

    g_MainHwnd = hwnd;
    EnableDarkTitleBar(hwnd);

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        DestroyWindow(hwnd);
        if (darkBrush) DeleteObject(darkBrush);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        if (SUCCEEDED(comHr)) CoUninitialize();
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    // Initialize Dear ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // Zero disk clutter; fast deterministic startup

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // Core subsystems (library.json loads instantaneously before first frame)
    AudioEngine audio;
    audio.Init();

    Library library;
    library.LoadIndex();

    TextureCache textures;
    textures.Init(g_pd3dDevice);

    ArtistPhotoService artistPhotos;
    artistPhotos.Init();

    MusicPlayerUI ui(audio, library, textures, artistPhotos);
    ui.Init(hwnd);
    ui.SetWindowCallbacks(
        [](bool enableMini) { ApplyMiniModeWindow(g_MainHwnd, enableMini); },
        []() { ResetMiniWindowSize(g_MainHwnd); },
        []() { if (g_MainHwnd) ShowWindow(g_MainHwnd, SW_MINIMIZE); },
        []() { if (g_MainHwnd) PostMessageW(g_MainHwnd, WM_CLOSE, 0, 0); });

    constexpr float clearColorFull[4] = { 0.059f, 0.078f, 0.102f, 1.00f }; // #0F141A
    constexpr float clearColorMini[4] = { 0.082f, 0.110f, 0.141f, 1.00f }; // #151C24

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) {
                done = true;
            }
        }
        if (done) break;

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = 0;
            g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        // Upload up to 6 decoded cover textures per frame (keeps frame times rock solid)
        textures.PumpUploads(6);

        // Advance queue / playlist cleanly on natural track EOF
        if (audio.ConsumeTrackEnded()) {
            ui.OnTrackEnded();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ui.Render();

        ImGui::Render();
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, g_IsMiniMode ? clearColorMini : clearColorFull);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0); // VSync
    }

    // Clean teardown in reverse dependency order
    artistPhotos.Shutdown();
    library.CancelScan();
    audio.Shutdown();
    textures.Shutdown();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    if (darkBrush) DeleteObject(darkBrush);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    if (SUCCEEDED(comHr)) CoUninitialize();
    return 0;
}
