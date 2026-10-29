#include "debug/IdleCpuProfiler.h"
#include "ImageRenderer.h"
#include "NodeAppearance.h"
#include "app/GlassAppearance.h"
#include "app/ThemePalette.h"
#include "canvas/NodeVisualGeometry.h"
#include <algorithm>

namespace Rendering {

ImageRenderer::ImageRenderer() = default;

ImageRenderer::~ImageRenderer() { cleanup(); }

bool ImageRenderer::initialize(D3D11Device *device, ShaderManager *shaderManager,
                               TextureManager *textureManager) {
    m_device = device;
    m_shaderManager = shaderManager;
    m_textureManager = textureManager;

    if (!m_device || !m_shaderManager || !m_textureManager) {
        return false;
    }

    m_connectionRenderer = std::make_unique<ConnectionRenderer>();
    if (!m_connectionRenderer->initialize(device, shaderManager, textureManager)) {
        return false;
    }

    // Create dynamic vertex buffer for 6 vertices (quad = 2 triangles)
    D3D11_BUFFER_DESC bd = {};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(Vertex2D) * 6;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    HRESULT hr = m_device->getDevice()->CreateBuffer(&bd, nullptr, m_dynamicVertexBuffer.GetAddressOf());
    if (FAILED(hr))
        return false;

    m_initialized = true;
    return true;
}

void ImageRenderer::render(const Canvas::CanvasScene &scene, const Canvas::CanvasCamera &camera,
                           float viewportWidth, float viewportHeight, const Canvas::Rect *marqueeBox,
                           const Canvas::Point2D *activeWireStart, const Canvas::Point2D *activeWireEnd,
                           const DirectX::XMFLOAT4 *activeWireColor, Canvas::EntityId hoveredNodeId,
                           const std::string &hoveredPortId, const std::vector<SmartGuide> *smartGuides,
                           const std::vector<GlassOverlay> *glassOverlays,
                           const Canvas::CanvasTextController *textController) {
    PM_CPU_SCOPE("ImageRenderer::render");
    if (!m_initialized || viewportWidth <= 0 || viewportHeight <= 0)
        return;

    m_textureManager->setCurrentFrame(++m_frameIndex);
    m_textureManager->trimOriginalImageCache();
    m_textureManager->trimNodeCardCache();

    m_stats.drawCalls = 0;
    m_stats.totalEntities = static_cast<uint32_t>(scene.getTotalEntityCount());
    m_stats.totalConnections = static_cast<uint32_t>(scene.getAllConnections().size());
    m_stats.loadedTextures = m_textureManager->getLoadedTextureCount();
    m_stats.vramUsageMB = m_textureManager->getTotalVRAMMegabytes();

    ID3D11DeviceContext *ctx = m_device->getContext();

    // 1. Update Camera Matrix
    DirectX::XMMATRIX viewProj = camera.getViewProjectionMatrix(viewportWidth, viewportHeight);
    m_shaderManager->updateCameraBuffer(ctx, viewProj);

    // 2. Render background grid
    renderGrid(camera, viewportWidth, viewportHeight);

    // 3. Render connections (behind nodes)
    if (m_connectionRenderer) {
        m_connectionRenderer->renderConnections(scene.getAllConnections(), scene.getAllEntities(), camera,
                                                viewportWidth, viewportHeight);

        if (activeWireStart && activeWireEnd) {
            DirectX::XMFLOAT4 wColor =
                activeWireColor ? *activeWireColor : DirectX::XMFLOAT4(0.0f, 0.82f, 1.0f, 1.0f);
            m_connectionRenderer->renderActiveWire(*activeWireStart, *activeWireEnd, wColor, camera,
                                                   viewportWidth, viewportHeight);
        }
    }

    // 4. Render visible entities (images, nodes) and their grouped ports in Z-order
    renderEntities(scene, camera, viewportWidth, viewportHeight, hoveredNodeId, hoveredPortId,
                   textController);

    // 5. Render marquee selection if active
    if (marqueeBox) {
        renderMarquee(*marqueeBox, camera, viewportWidth, viewportHeight);
    }

    // 6. Render smart alignment guides
    if (smartGuides && !smartGuides->empty()) {
        renderSmartGuides(*smartGuides, camera, viewportWidth, viewportHeight);
    }

    // 7. Render Frosted Glass Overlays (Header, Floating Palette, Docks, HUD)
    if (glassOverlays && !glassOverlays->empty()) {
        renderGlassOverlays(*glassOverlays, viewportWidth, viewportHeight);
    }
}

void ImageRenderer::renderGrid(const Canvas::CanvasCamera &camera, float viewportWidth,
                               float viewportHeight) {
    ID3D11DeviceContext *ctx = m_device->getContext();

    GridBuffer gb = {};
    Canvas::Point2D camPos = camera.getPosition();
    gb.cameraPos = DirectX::XMFLOAT2(camPos.x, camPos.y);
    gb.viewportSize = DirectX::XMFLOAT2(viewportWidth, viewportHeight);
    gb.zoom = camera.getZoom();
    // Canvas background follows the theme only when theme backgrounds are enabled.
    const auto bg = UI::Theme::color(QColor::fromRgbF(0.045f, 0.060f, 0.098f));
    gb.padding[0] = float(bg.redF()); gb.padding[1] = float(bg.greenF()); gb.padding[2] = float(bg.blueF());

    m_shaderManager->updateGridBuffer(ctx, gb);

    ID3D11Buffer *gridCb = m_shaderManager->getGridConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &gridCb);
    ctx->PSSetConstantBuffers(0, 1, &gridCb);

    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    ctx->VSSetShader(m_shaderManager->getGridVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getGridPS(), nullptr, 0);

    ctx->Draw(3, 0); // Fullscreen triangle
    m_stats.drawCalls++;
}

void ImageRenderer::updateFps(float fps, float frameTimeMs) {
    m_stats.fps = fps;
    m_stats.frameTimeMs = frameTimeMs;
}

void ImageRenderer::cleanup() {
    m_glassSampler.Reset();
    for (int i = 0; i < 2; ++i) {
        m_glassBlurTargets[i].Reset();
        m_glassBlurViews[i].Reset();
        m_glassBlurTextures[i].Reset();
    }
    m_glassBackdropView.Reset();
    m_glassBackdrop.Reset();
    m_dynamicVertexBuffer.Reset();
    m_device = nullptr;
    m_shaderManager = nullptr;
    m_textureManager = nullptr;
    m_initialized = false;
}

} // namespace Rendering
