#include "TextureManager.h"
#include "debug/IdleCpuProfiler.h"
#include <iostream>
#include <algorithm>
#include <cmath>

namespace Rendering {

TextureManager::TextureManager() = default;

TextureManager::~TextureManager() {
    cleanup();
}

bool TextureManager::initialize(ID3D11Device* device, ID3D11DeviceContext* context) {
    m_device = device;
    m_context = context;

    if (!createPlaceholderTexture()) return false;
    if (!createPortTextures()) return false;

    // Create 1x1 Pure White Texture
    uint32_t whitePixel = 0xFFFFFFFF;
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = 1;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = &whitePixel;
    initData.SysMemPitch = 4;

    HRESULT hr = m_device->CreateTexture2D(&desc, &initData, m_whiteTexture.GetAddressOf());
    if (FAILED(hr)) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    hr = m_device->CreateShaderResourceView(m_whiteTexture.Get(), &srvDesc, m_whiteSRV.GetAddressOf());
    return SUCCEEDED(hr);
}

bool TextureManager::createPortTextures() {
    if (!m_device) return false;

    const uint32_t pSize = 64;
    std::vector<uint32_t> normalPixels(pSize * pSize);
    std::vector<uint32_t> hoverPixels(pSize * pSize);
    float center = 31.5f;

    for (uint32_t y = 0; y < pSize; ++y) {
        for (uint32_t x = 0; x < pSize; ++x) {
            float dx = static_cast<float>(x) - center;
            float dy = static_cast<float>(y) - center;
            float dist = std::sqrt(dx * dx + dy * dy);

            // Normal Port:
            // Outer radius 24.0. Dark border 20.0 to 24.0. Inner fill 0.0 to 19.5
            if (dist > 25.0f) {
                normalPixels[y * pSize + x] = 0;
            } else if (dist > 23.5f) {
                float alpha = 1.0f - (dist - 23.5f) / 1.5f;
                uint8_t a = static_cast<uint8_t>(std::clamp(alpha * 255.0f, 0.0f, 255.0f));
                normalPixels[y * pSize + x] = (a << 24) | (42 << 16) | (23 << 8) | 15;
            } else if (dist > 18.5f) {
                normalPixels[y * pSize + x] = (255 << 24) | (42 << 16) | (23 << 8) | 15;
            } else if (dist > 17.0f) {
                float t = (dist - 17.0f) / 1.5f;
                uint8_t c = static_cast<uint8_t>(255 - t * (255 - 42));
                normalPixels[y * pSize + x] = (255 << 24) | (c << 16) | (c << 8) | c;
            } else {
                normalPixels[y * pSize + x] = 0xFFFFFFFF; // Pure white inner circle
            }

            // Hovered Port:
            // Glowing white outer ring 29.0 to 24.5, dark separator 24.5 to 19.0, inner fill 0.0 to 18.0
            if (dist > 30.0f) {
                hoverPixels[y * pSize + x] = 0;
            } else if (dist > 28.5f) {
                float alpha = 1.0f - (dist - 28.5f) / 1.5f;
                uint8_t a = static_cast<uint8_t>(std::clamp(alpha * 255.0f, 0.0f, 255.0f));
                hoverPixels[y * pSize + x] = (a << 24) | (255 << 16) | (255 << 8) | 255;
            } else if (dist > 24.0f) {
                hoverPixels[y * pSize + x] = 0xFFFFFFFF; // White glowing ring
            } else if (dist > 18.5f) {
                hoverPixels[y * pSize + x] = (255 << 24) | (42 << 16) | (23 << 8) | 15; // Dark stroke
            } else {
                hoverPixels[y * pSize + x] = 0xFFFFFFFF; // Inner white circle
            }
        }
    }

    // 1. Normal Port Texture
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = pSize;
    desc.Height = pSize;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = normalPixels.data();
    initData.SysMemPitch = pSize * 4;

    HRESULT hr = m_device->CreateTexture2D(&desc, &initData, m_portNormalTexture.GetAddressOf());
    if (FAILED(hr)) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    hr = m_device->CreateShaderResourceView(m_portNormalTexture.Get(), &srvDesc, m_portNormalSRV.GetAddressOf());
    if (FAILED(hr)) return false;

    // 2. Hovered Port Texture
    initData.pSysMem = hoverPixels.data();
    hr = m_device->CreateTexture2D(&desc, &initData, m_portHoveredTexture.GetAddressOf());
    if (FAILED(hr)) return false;

    hr = m_device->CreateShaderResourceView(m_portHoveredTexture.Get(), &srvDesc, m_portHoveredSRV.GetAddressOf());
    return SUCCEEDED(hr);
}

bool TextureManager::createPlaceholderTexture() {
    if (!m_device) return false;

    // Create a 16x16 subtle dark checkerboard placeholder
    const uint32_t size = 16;
    std::vector<uint32_t> pixels(size * size);
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            bool checker = ((x / 4) + (y / 4)) % 2 == 0;
            uint8_t c = checker ? 45 : 35;
            pixels[y * size + x] = (255 << 24) | (c << 16) | (c << 8) | c;
        }
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = size;
    desc.Height = size;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = pixels.data();
    initData.SysMemPitch = size * 4;

    HRESULT hr = m_device->CreateTexture2D(&desc, &initData, m_placeholderTexture.GetAddressOf());
    if (FAILED(hr)) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    hr = m_device->CreateShaderResourceView(m_placeholderTexture.Get(), &srvDesc, m_placeholderSRV.GetAddressOf());
    return SUCCEEDED(hr);
}

ID3D11ShaderResourceView* TextureManager::createTextureRGBA(
    const std::string& key,
    const uint8_t* rgbaData,
    uint32_t width,
    uint32_t height,
    bool isThumbnail,
    bool generateMipmaps
) {
    PM_CPU_SCOPE("TextureManager::createTextureRGBA");
    Debug::IdleCpu::count("texture_uploads");
    Debug::IdleCpu::add("uploaded_rgba_bytes",quint64(width)*height*4);
    if(key.starts_with("node_tex_"))Debug::IdleCpu::count("card_uploads");
    else if(key.starts_with("asset_original_"))Debug::IdleCpu::count("original_uploads");
    else Debug::IdleCpu::count("loader_uploads");
    if (!m_device || !m_context || !rgbaData || width == 0 || height == 0) {
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    // If key already exists, remove old resource and subtract VRAM
    auto it = m_textures.find(key);
    if (it != m_textures.end()) {
        m_totalVramBytes -= it->second.memoryBytes;
        m_textures.erase(it);
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = generateMipmaps ? 0 : 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (generateMipmaps ? D3D11_BIND_RENDER_TARGET : 0);
    desc.MiscFlags = generateMipmaps ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;

    TextureResource res;
    res.width = width;
    res.height = height;
    res.isThumbnail = isThumbnail;
    res.memoryBytes = static_cast<size_t>(width) * height * 4;
    res.lastUsedFrame = m_currentFrame;

    HRESULT hr = m_device->CreateTexture2D(&desc, nullptr, res.texture.GetAddressOf());
    bool hasMipmaps = generateMipmaps && SUCCEEDED(hr);

    if (FAILED(hr)) {
        // Fallback to single mip level if Mip generation is not supported on driver
        desc.MipLevels = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = 0;
        D3D11_SUBRESOURCE_DATA initData = {};
        initData.pSysMem = rgbaData;
        initData.SysMemPitch = width * 4;
        hr = m_device->CreateTexture2D(&desc, &initData, res.texture.GetAddressOf());
        if (FAILED(hr)) return nullptr;
    } else {
        // Upload level 0 mip data
        m_context->UpdateSubresource(res.texture.Get(), 0, nullptr, rgbaData, width * 4, 0);
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = hasMipmaps ? -1 : 1;
    srvDesc.Texture2D.MostDetailedMip = 0;

    hr = m_device->CreateShaderResourceView(res.texture.Get(), &srvDesc, res.srv.GetAddressOf());
    if (FAILED(hr)) {
        return nullptr;
    }

    if (hasMipmaps) {
        m_context->GenerateMips(res.srv.Get());
        res.memoryBytes = res.memoryBytes * 4 / 3;
    }

    ID3D11ShaderResourceView* srvPtr = res.srv.Get();
    m_totalVramBytes += res.memoryBytes;
    m_textures[key] = std::move(res);

    return srvPtr;
}

bool TextureManager::updateTextureRegion(const std::string& key, uint32_t x, uint32_t y, uint32_t width,
                                         uint32_t height, const uint8_t* rgbaData, uint32_t rowPitch) {
    PM_CPU_SCOPE("TextureManager::updateTextureRegion");
    if (!m_context || !rgbaData || width == 0 || height == 0) return false;
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_textures.find(key);
    if (it == m_textures.end() || x + width > it->second.width || y + height > it->second.height) return false;
    const D3D11_BOX box{x, y, 0, x + width, y + height, 1};
    m_context->UpdateSubresource(it->second.texture.Get(), 0, &box, rgbaData, rowPitch, 0);
    D3D11_TEXTURE2D_DESC desc{};
    it->second.texture->GetDesc(&desc);
    if (desc.MipLevels > 1) m_context->GenerateMips(it->second.srv.Get());
    it->second.lastUsedFrame = m_currentFrame;
    return true;
}

ID3D11ShaderResourceView* TextureManager::getTextureSRV(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_textures.find(key);
    if (it != m_textures.end()) {
        it->second.lastUsedFrame = m_currentFrame;
        return it->second.srv.Get();
    }
    return nullptr;
}

TextureResource* TextureManager::getTextureResource(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_textures.find(key);
    if (it != m_textures.end()) {
        it->second.lastUsedFrame = m_currentFrame;
        return &it->second;
    }
    return nullptr;
}

void TextureManager::removeTexture(const std::string& key) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_textures.find(key);
    if (it != m_textures.end()) {
        m_totalVramBytes -= it->second.memoryBytes;
        m_textures.erase(it);
    }
}

void TextureManager::trimOriginalImageCache(size_t budgetBytes) {
    trimCache("asset_original_",budgetBytes);
}
void TextureManager::trimNodeCardCache(size_t budgetBytes) {
    trimCache("node_tex_",budgetBytes);
}
void TextureManager::trimCache(const std::string& prefix,size_t budgetBytes) {
    std::lock_guard<std::mutex> lock(m_mutex);
    size_t total = 0;
    std::vector<std::pair<uint64_t, std::string>> candidates;
    for (const auto &[key, resource] : m_textures) {
        if (!key.starts_with(prefix))
            continue;
        total += resource.memoryBytes;
        if (m_currentFrame > resource.lastUsedFrame && m_currentFrame - resource.lastUsedFrame > 1)
            candidates.emplace_back(resource.lastUsedFrame, key);
    }
    if (total <= budgetBytes)
        return;
    std::sort(candidates.begin(), candidates.end());
    for (const auto &[frame, key] : candidates) {
        if (total <= budgetBytes)
            break;
        const auto found = m_textures.find(key);
        total -= found->second.memoryBytes;
        m_totalVramBytes -= found->second.memoryBytes;
        m_textures.erase(found);
        Debug::IdleCpu::count(prefix=="asset_original_"?"original_evictions":"card_evictions");
    }
}

void TextureManager::clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_textures.clear();
    m_totalVramBytes = 0;
}

void TextureManager::cleanup() {
    clear();
    m_placeholderSRV.Reset();
    m_placeholderTexture.Reset();
    m_whiteSRV.Reset();
    m_whiteTexture.Reset();
    m_device = nullptr;
    m_context = nullptr;
}

} // namespace Rendering
