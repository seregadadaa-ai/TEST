#pragma once

#include <d3d11.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class TextureCache {
public:
    TextureCache();
    ~TextureCache();

    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;

    void Init(ID3D11Device* device);
    void Shutdown();

    // Call ONLY from the DX11 render thread.
    // Returns cached SRV immediately, or schedules an async background decode and returns nullptr.
    ID3D11ShaderResourceView* GetOrRequest(const std::string& utf8Path);

    // Uploads up to maxPerFrame decoded RGBA textures to DX11. Call once per frame on render thread.
    void PumpUploads(int maxPerFrame = 6);

    void Clear();

    // Decodes an image from memory, downsamples proportionally to <= maxDim, and saves as JPEG (Unicode path).
    static bool SaveThumbnailJpeg(
        const unsigned char* data,
        size_t size,
        const std::wstring& outPath,
        int maxDim = 200);

private:
    struct DecodedImage {
        std::string path;
        int width = 0;
        int height = 0;
        std::vector<unsigned char> rgba;
        bool ok = false;
    };

    void WorkerLoop();
    ID3D11ShaderResourceView* CreateSrvFromRgba(const unsigned char* rgba, int width, int height);

    ID3D11Device* device_ = nullptr;

    // Render-thread owned GPU resources
    std::unordered_map<std::string, ID3D11ShaderResourceView*> srvs_;
    std::unordered_set<std::string> failedPaths_;
    std::unordered_set<std::string> pendingPaths_;

    // Background worker sync
    std::mutex reqMutex_;
    std::condition_variable reqCv_;
    std::queue<std::string> requests_;
    std::atomic<bool> stop_{ false };
    std::vector<std::thread> workers_;

    // Decoded results waiting for DX11 upload
    std::mutex doneMutex_;
    std::queue<DecodedImage> decoded_;
};
