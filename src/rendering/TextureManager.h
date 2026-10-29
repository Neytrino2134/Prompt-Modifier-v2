#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
#include <mutex>

namespace Rendering {

using Microsoft::WRL::ComPtr;

struct TextureResource {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> srv;
    uint32_t width = 0;
    uint32_t height = 0;
    size_t memoryBytes = 0;
    uint64_t lastUsedFrame = 0;
    bool isThumbnail = false;
};

class TextureManager {
public:
    TextureManager();
    ~TextureManager();

    bool initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void cleanup();

    // Create / upload texture from RGBA32 raw pixels
    ID3D11ShaderResourceView* createTextureRGBA(
        const std::string& key,
        const uint8_t* rgbaData,
        uint32_t width,
        uint32_t height,
        bool isThumbnail = false,
        bool generateMipmaps = true
    );

    // Replace a sub-rectangle of mip 0 of an existing texture (mips are regenerated).
    bool updateTextureRegion(const std::string& key, uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                             const uint8_t* rgbaData, uint32_t rowPitch);

    // Retrieve SRV by key
    ID3D11ShaderResourceView* getTextureSRV(const std::string& key);
    TextureResource* getTextureResource(const std::string& key);

    // Fallback placeholder texture (neutral dark grey / placeholder quad)
    ID3D11ShaderResourceView* getPlaceholderSRV() const { return m_placeholderSRV.Get(); }

    // Pure white 1x1 texture for solid color rendering & wires
    ID3D11ShaderResourceView* getWhiteSRV() const { return m_whiteSRV.Get(); }

    // High-res circular port textures
    ID3D11ShaderResourceView* getPortNormalSRV() const { return m_portNormalSRV.Get(); }
    ID3D11ShaderResourceView* getPortHoveredSRV() const { return m_portHoveredSRV.Get(); }

    // Memory stats
    size_t getLoadedTextureCount() const { return m_textures.size(); }
    size_t getTotalVRAMBytes() const { return m_totalVramBytes; }
    float getTotalVRAMMegabytes() const { return static_cast<float>(m_totalVramBytes) / (1024.0f * 1024.0f); }

    // Eviction / removal
    void removeTexture(const std::string& key);
    void clear();

    void setCurrentFrame(uint64_t frameIndex) { m_currentFrame = frameIndex; }
    // Soft budget for shared original layers. Current/previous-frame resources are pinned
    // to avoid degrading visible images or thrashing a working set larger than the budget.
    void trimOriginalImageCache(size_t budgetBytes = 512ULL * 1024 * 1024);
    void trimNodeCardCache(size_t budgetBytes = 128ULL * 1024 * 1024);

private:
    void trimCache(const std::string& prefix,size_t budgetBytes);
    bool createPlaceholderTexture();
    bool createPortTextures();

    ID3D11Device* m_device{nullptr};
    ID3D11DeviceContext* m_context{nullptr};

    ComPtr<ID3D11ShaderResourceView> m_placeholderSRV;
    ComPtr<ID3D11Texture2D> m_placeholderTexture;

    ComPtr<ID3D11ShaderResourceView> m_whiteSRV;
    ComPtr<ID3D11Texture2D> m_whiteTexture;

    ComPtr<ID3D11ShaderResourceView> m_portNormalSRV;
    ComPtr<ID3D11Texture2D> m_portNormalTexture;

    ComPtr<ID3D11ShaderResourceView> m_portHoveredSRV;
    ComPtr<ID3D11Texture2D> m_portHoveredTexture;

    std::unordered_map<std::string, TextureResource> m_textures;
    size_t m_totalVramBytes{0};
    uint64_t m_currentFrame{0};
    std::mutex m_mutex;
};

} // namespace Rendering
