#include "TextureCache.h"

#include "Models.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_FAILURE_STRINGS
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

namespace {

constexpr int kMaxCoverUploadDim = 200;
constexpr int kMaxSourceDim = 8192;
constexpr size_t kMaxCoverFileBytes = 25 * 1024 * 1024;

bool ReadWholeFileWide(const std::wstring& path, std::vector<unsigned char>& out) {
    out.clear();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;

    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long long sz = _ftelli64(f);
    if (sz <= 0 || static_cast<size_t>(sz) > kMaxCoverFileBytes) {
        std::fclose(f);
        return false;
    }
    if (std::fseek(f, 0, SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }

    out.resize(static_cast<size_t>(sz));
    const size_t readBytes = std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    return readBytes == out.size();
}

void ResizeRgbaBilinear(
    const unsigned char* src, int srcW, int srcH,
    std::vector<unsigned char>& dst, int& dstW, int& dstH,
    int maxDim) {
    if (srcW <= maxDim && srcH <= maxDim) {
        dstW = srcW;
        dstH = srcH;
        dst.assign(src, src + static_cast<size_t>(srcW) * static_cast<size_t>(srcH) * 4);
        return;
    }

    const float scale = static_cast<float>(maxDim) / static_cast<float>(std::max(srcW, srcH));
    dstW = std::max(1, static_cast<int>(std::lround(srcW * scale)));
    dstH = std::max(1, static_cast<int>(std::lround(srcH * scale)));
    dst.resize(static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4);

    const float xRatio = static_cast<float>(srcW - 1) / static_cast<float>(std::max(1, dstW - 1));
    const float yRatio = static_cast<float>(srcH - 1) / static_cast<float>(std::max(1, dstH - 1));

    for (int y = 0; y < dstH; ++y) {
        const float gy = y * yRatio;
        const int y0 = std::min(srcH - 1, static_cast<int>(gy));
        const int y1 = std::min(srcH - 1, y0 + 1);
        const float dy = gy - static_cast<float>(y0);
        const float wy0 = 1.0f - dy;

        for (int x = 0; x < dstW; ++x) {
            const float gx = x * xRatio;
            const int x0 = std::min(srcW - 1, static_cast<int>(gx));
            const int x1 = std::min(srcW - 1, x0 + 1);
            const float dx = gx - static_cast<float>(x0);
            const float wx0 = 1.0f - dx;

            const size_t i00 = (static_cast<size_t>(y0) * srcW + x0) * 4;
            const size_t i10 = (static_cast<size_t>(y0) * srcW + x1) * 4;
            const size_t i01 = (static_cast<size_t>(y1) * srcW + x0) * 4;
            const size_t i11 = (static_cast<size_t>(y1) * srcW + x1) * 4;
            const size_t di = (static_cast<size_t>(y) * dstW + x) * 4;

            for (int c = 0; c < 4; ++c) {
                const float top = src[i00 + c] * wx0 + src[i10 + c] * dx;
                const float bot = src[i01 + c] * wx0 + src[i11 + c] * dx;
                const float val = top * wy0 + bot * dy;
                dst[di + c] = static_cast<unsigned char>(std::clamp(val + 0.5f, 0.0f, 255.0f));
            }
        }
    }
}

void StbiWriteToFileCallback(void* context, void* data, int size) {
    FILE* f = static_cast<FILE*>(context);
    if (f && data && size > 0) {
        std::fwrite(data, 1, static_cast<size_t>(size), f);
    }
}

} // namespace

TextureCache::TextureCache() = default;

TextureCache::~TextureCache() {
    Shutdown();
}

void TextureCache::Init(ID3D11Device* device) {
    Shutdown();
    device_ = device;
    if (!device_) return;

    stop_.store(false);
    workers_.reserve(2);
    for (int i = 0; i < 2; ++i) {
        workers_.emplace_back(&TextureCache::WorkerLoop, this);
    }
}

void TextureCache::Shutdown() {
    stop_.store(true);
    reqCv_.notify_all();
    for (auto& t : workers_) {
        if (t.joinable()) t.join();
    }
    workers_.clear();

    {
        std::lock_guard<std::mutex> lock(reqMutex_);
        while (!requests_.empty()) requests_.pop();
    }
    {
        std::lock_guard<std::mutex> lock(doneMutex_);
        while (!decoded_.empty()) decoded_.pop();
    }

    Clear();
    device_ = nullptr;
}

void TextureCache::Clear() {
    for (auto& kv : srvs_) {
        if (kv.second) {
            kv.second->Release();
        }
    }
    srvs_.clear();
    failedPaths_.clear();
    pendingPaths_.clear();
}

ID3D11ShaderResourceView* TextureCache::GetOrRequest(const std::string& utf8Path) {
    if (!device_ || utf8Path.empty()) return nullptr;

    auto it = srvs_.find(utf8Path);
    if (it != srvs_.end()) {
        return it->second;
    }

    if (failedPaths_.find(utf8Path) != failedPaths_.end()) {
        return nullptr;
    }

    if (pendingPaths_.find(utf8Path) == pendingPaths_.end()) {
        pendingPaths_.insert(utf8Path);
        {
            std::lock_guard<std::mutex> lock(reqMutex_);
            requests_.push(utf8Path);
        }
        reqCv_.notify_one();
    }

    return nullptr;
}

void TextureCache::PumpUploads(int maxPerFrame) {
    if (!device_ || maxPerFrame <= 0) return;

    int uploaded = 0;
    while (uploaded < maxPerFrame) {
        DecodedImage item;
        {
            std::lock_guard<std::mutex> lock(doneMutex_);
            if (decoded_.empty()) break;
            item = std::move(decoded_.front());
            decoded_.pop();
        }

        pendingPaths_.erase(item.path);

        if (!item.ok || item.width <= 0 || item.height <= 0 || item.rgba.empty()) {
            failedPaths_.insert(item.path);
            continue;
        }

        ID3D11ShaderResourceView* srv = CreateSrvFromRgba(item.rgba.data(), item.width, item.height);
        if (srv) {
            auto existing = srvs_.find(item.path);
            if (existing != srvs_.end() && existing->second) {
                existing->second->Release();
            }
            srvs_[item.path] = srv;
            ++uploaded;
        } else {
            failedPaths_.insert(item.path);
        }
    }
}

void TextureCache::WorkerLoop() {
    while (true) {
        std::string path;
        {
            std::unique_lock<std::mutex> lock(reqMutex_);
            reqCv_.wait(lock, [this]() { return stop_.load() || !requests_.empty(); });
            if (stop_.load() && requests_.empty()) {
                return;
            }
            path = std::move(requests_.front());
            requests_.pop();
        }

        if (stop_.load()) return;

        DecodedImage result;
        result.path = path;

        std::vector<unsigned char> fileBytes;
        const std::wstring wpath = TextUtil::Utf8ToWide(path);
        if (ReadWholeFileWide(wpath, fileBytes)) {
            int w = 0;
            int h = 0;
            int comp = 0;
            unsigned char* pixels = stbi_load_from_memory(
                fileBytes.data(),
                static_cast<int>(fileBytes.size()),
                &w, &h, &comp, 4);

            if (pixels && w > 0 && h > 0 && w <= kMaxSourceDim && h <= kMaxSourceDim) {
                ResizeRgbaBilinear(pixels, w, h, result.rgba, result.width, result.height, kMaxCoverUploadDim);
                result.ok = true;
            }
            if (pixels) {
                stbi_image_free(pixels);
            }
        }

        std::lock_guard<std::mutex> lock(doneMutex_);
        decoded_.push(std::move(result));
    }
}

ID3D11ShaderResourceView* TextureCache::CreateSrvFromRgba(const unsigned char* rgba, int width, int height) {
    if (!device_ || !rgba || width <= 0 || height <= 0) return nullptr;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem = rgba;
    initData.SysMemPitch = static_cast<UINT>(width * 4);

    ID3D11Texture2D* tex = nullptr;
    if (FAILED(device_->CreateTexture2D(&desc, &initData, &tex)) || !tex) {
        return nullptr;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    srvDesc.Texture2D.MostDetailedMip = 0;

    ID3D11ShaderResourceView* srv = nullptr;
    const HRESULT hr = device_->CreateShaderResourceView(tex, &srvDesc, &srv);
    tex->Release();
    if (FAILED(hr)) {
        return nullptr;
    }
    return srv;
}

bool TextureCache::SaveThumbnailJpeg(
    const unsigned char* data,
    size_t size,
    const std::wstring& outPath,
    int maxDim) {
    if (!data || size == 0 || outPath.empty() || size > kMaxCoverFileBytes) {
        return false;
    }

    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned char* pixels = stbi_load_from_memory(data, static_cast<int>(size), &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0 || w > kMaxSourceDim || h > kMaxSourceDim) {
        if (pixels) stbi_image_free(pixels);
        return false;
    }

    std::vector<unsigned char> resized;
    int dstW = 0;
    int dstH = 0;
    ResizeRgbaBilinear(pixels, w, h, resized, dstW, dstH, std::max(32, maxDim));
    stbi_image_free(pixels);

    // Composite alpha over dark card background (#1C2530) so transparent PNGs look clean in JPEG.
    std::vector<unsigned char> rgb(static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 3);
    for (size_t i = 0; i < static_cast<size_t>(dstW) * static_cast<size_t>(dstH); ++i) {
        const unsigned char r = resized[i * 4 + 0];
        const unsigned char g = resized[i * 4 + 1];
        const unsigned char b = resized[i * 4 + 2];
        const float a = static_cast<float>(resized[i * 4 + 3]) / 255.0f;
        rgb[i * 3 + 0] = static_cast<unsigned char>(r * a + 28.0f * (1.0f - a));
        rgb[i * 3 + 1] = static_cast<unsigned char>(g * a + 37.0f * (1.0f - a));
        rgb[i * 3 + 2] = static_cast<unsigned char>(b * a + 48.0f * (1.0f - a));
    }

    FILE* f = _wfopen(outPath.c_str(), L"wb");
    if (!f) return false;

    const int ok = stbi_write_jpg_to_func(StbiWriteToFileCallback, f, dstW, dstH, 3, rgb.data(), 84);
    std::fclose(f);
    return ok != 0;
}
