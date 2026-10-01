#include "TextureManager.h"
#include <iostream>

namespace Rendering {

TextureManager::TextureManager() = default;

TextureManager::~TextureManager() {
    cleanup();
}

bool TextureManager::initialize(ID3D11Device* device, ID3D11DeviceContext* context) {
    m_device = device;
    m_context = context;

    if (!createPlaceholderTexture()) return false;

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
    bool isThumbnail
) {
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
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initData = {};
    initData.pSysMem = rgbaData;
    initData.SysMemPitch = width * 4;

    TextureResource res;
    res.width = width;
    res.height = height;
    res.isThumbnail = isThumbnail;
    res.memoryBytes = static_cast<size_t>(width) * height * 4;
    res.lastUsedFrame = m_currentFrame;

    HRESULT hr = m_device->CreateTexture2D(&desc, &initData, res.texture.GetAddressOf());
    if (FAILED(hr)) {
        return nullptr;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    hr = m_device->CreateShaderResourceView(res.texture.Get(), &srvDesc, res.srv.GetAddressOf());
    if (FAILED(hr)) {
        return nullptr;
    }

    ID3D11ShaderResourceView* srvPtr = res.srv.Get();
    m_totalVramBytes += res.memoryBytes;
    m_textures[key] = std::move(res);

    return srvPtr;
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
