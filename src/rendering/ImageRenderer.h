#pragma once

#include "D3D11Device.h"
#include "NotificationOverlay.h"
#include "ShaderManager.h"
#include "TextureManager.h"
#include "ConnectionRenderer.h"
#include "NodeUiRenderer.h"
#include "HostedNodeFrame.h"
#include "../canvas/CanvasScene.h"
#include "../canvas/CanvasCamera.h"

namespace Rendering {

struct RenderStats {
    uint32_t totalEntities = 0;
    uint32_t visibleEntities = 0;
    uint32_t totalConnections = 0;
    uint32_t drawCalls = 0;
    size_t loadedTextures = 0;
    float vramUsageMB = 0.0f;
    float fps = 0.0f;
    float frameTimeMs = 0.0f;
};

struct SmartGuide {
    bool isVertical{false};
    float position{0.0f};
    float start{0.0f};
    float end{0.0f};
};

struct GlassOverlay {
    Canvas::Rect clipRect{}; // Optional parent clip in canvas pixels; UVs retain the full rounded shape.
    Canvas::Rect rect; // Screen space pixels: left, top, width, height
    float cornerRadius{8.0f};
    float opacity{1.0f};
    DirectX::XMFLOAT4 topColor{0.06f, 0.09f, 0.16f, 0.75f};
    DirectX::XMFLOAT4 bottomColor{0.03f, 0.06f, 0.12f, 0.85f};
    DirectX::XMFLOAT4 borderColor{1.0f, 1.0f, 1.0f, 0.18f};
    float topSpecular{0.30f};
    float blurRadius{0.0f};
    float timeSeconds{0.0f};
    float shimmerStrength{0.0f};
};

// Shared material for the reference glass panel and production tool panels.
inline GlassOverlay testPanelGlass(const Canvas::Rect& rect,float radius,float timeSeconds) {
    GlassOverlay glass;glass.rect=rect;glass.cornerRadius=radius;
    glass.topColor={0.30f,0.39f,0.52f,0.20f};
    glass.bottomColor={0.12f,0.16f,0.25f,0.26f};
    glass.borderColor={0.78f,0.87f,1.0f,0.40f};
    glass.topSpecular=0.24f;glass.blurRadius=18.0f;
    glass.timeSeconds=timeSeconds;glass.shimmerStrength=0.12f;
    return glass;
}

class ImageRenderer {
public:
    ImageRenderer();
    ~ImageRenderer();

    bool initialize(D3D11Device* device, ShaderManager* shaderManager, TextureManager* textureManager);
    void cleanup();

    void render(
        const Canvas::CanvasScene& scene,
        const Canvas::CanvasCamera& camera,
        float viewportWidth,
        float viewportHeight,
        const Canvas::Rect* marqueeBox = nullptr,
        const Canvas::Point2D* activeWireStart = nullptr,
        const Canvas::Point2D* activeWireEnd = nullptr,
        const DirectX::XMFLOAT4* activeWireColor = nullptr,
        Canvas::EntityId hoveredNodeId = 0,
        const std::string& hoveredPortId = "",
        const std::vector<SmartGuide>* smartGuides = nullptr,
        const std::vector<GlassOverlay>* glassOverlays = nullptr,
        const Canvas::CanvasTextController* textController = nullptr,
        const HostedNodeFrame* hosted = nullptr
    );
    // Draws one hosted node into the bound render target through its own camera.
    void renderHostedNode(const HostedNodeView& view, float viewportWidth, float viewportHeight,
                          const Canvas::CanvasTextController* textController = nullptr);

    void renderNotifications(const std::vector<NotificationOverlay>& overlays,float width,float height,bool glass,float timeSeconds);
    void renderScreenSprites(const std::vector<HostedSprite>& sprites, float width, float height);

    const RenderStats& getStats() const { return m_stats; }
    void updateFps(float fps, float frameTimeMs);
    NodeUiRenderer& getNodeUiRenderer() { return m_nodeUiRenderer; }

    void setWireStyleOrthogonal(bool orthogonal) { if (m_connectionRenderer) m_connectionRenderer->setOrthogonal(orthogonal); }
    void setWireStyle(int style) { if(m_connectionRenderer)m_connectionRenderer->setStyle(style); }
    // Arrow tool feedback drawn with the arrows: the arrow being drawn and the scissors stroke (world space).
    // Also the outline of a text frame being dragged out with the Text tool.
    void setArrowOverlay(std::vector<Canvas::Point2D> preview, std::vector<Canvas::Point2D> scissors,
                         std::vector<Canvas::Point2D> frame = {}) {
        m_arrowPreview = std::move(preview); m_arrowScissors = std::move(scissors); m_textFrameDraft = std::move(frame);
    }
    bool isWireStyleOrthogonal() const { return m_connectionRenderer ? m_connectionRenderer->isOrthogonal() : false; }

private:
    void renderGrid(const Canvas::CanvasCamera& camera, float viewportWidth, float viewportHeight);
    void renderEntities(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera, float viewportWidth, float viewportHeight, Canvas::EntityId hoveredNodeId, const std::string& hoveredPortId, const Canvas::CanvasTextController* textController = nullptr);
    void renderNode(const std::shared_ptr<Canvas::NodeEntity>& node, bool isSelected, float zoom, const Canvas::CanvasTextController* textController = nullptr, float frameWidth = 0.f);
    void renderNodePorts(const std::shared_ptr<Canvas::NodeEntity>& node, Canvas::EntityId hoveredNodeId, const std::string& hoveredPortId);
    void renderMarquee(const Canvas::Rect& marquee, const Canvas::CanvasCamera& camera, float viewportWidth, float viewportHeight);
    void renderSmartGuides(const std::vector<SmartGuide>& guides, const Canvas::CanvasCamera& camera, float viewportWidth, float viewportHeight);
    void renderGroupFrames(const HostedNodeFrame& hosted, float zoom);
    void renderGlassOverlays(const std::vector<GlassOverlay>& overlays, float viewportWidth, float viewportHeight);
    void drawQuad(const Canvas::Rect& bounds, ID3D11ShaderResourceView* srv, bool isSelected, float borderWidth = 3.0f, const DirectX::XMFLOAT4& borderColor = {0.2f, 0.6f, 1.0f, 1.0f}, const DirectX::XMFLOAT4& fillColor = {1.0f, 1.0f, 1.0f, 1.0f}, float imageZoom = 0.0f);
    void beginQuadPass();
    void drawSprites(const std::vector<HostedSprite>& sprites);
    void renderHostedFrame(const HostedNodeFrame& hosted, const Canvas::CanvasCamera& camera, float viewportWidth,
                           float viewportHeight, Canvas::EntityId hoveredNodeId, const std::string& hoveredPortId,
                           const Canvas::CanvasTextController* textController);

    std::unordered_map<std::string,qint64> m_notificationTextureVersions;
    D3D11Device* m_device{nullptr};
    ShaderManager* m_shaderManager{nullptr};
    TextureManager* m_textureManager{nullptr};
    std::unique_ptr<ConnectionRenderer> m_connectionRenderer;
    std::vector<Canvas::Point2D> m_arrowPreview, m_arrowScissors, m_textFrameDraft;
    NodeUiRenderer m_nodeUiRenderer;

    ComPtr<ID3D11Buffer> m_dynamicVertexBuffer;
    ComPtr<ID3D11Texture2D> m_glassBackdrop;
    ComPtr<ID3D11ShaderResourceView> m_glassBackdropView;
    ComPtr<ID3D11Texture2D> m_glassBlurTextures[2];
    ComPtr<ID3D11ShaderResourceView> m_glassBlurViews[2];
    ComPtr<ID3D11RenderTargetView> m_glassBlurTargets[2];
    ComPtr<ID3D11SamplerState> m_glassSampler;
    RenderStats m_stats;
    uint64_t m_frameIndex{0};
    bool m_initialized{false};
};

} // namespace Rendering
