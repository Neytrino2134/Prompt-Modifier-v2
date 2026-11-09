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
                           const Canvas::CanvasTextController *textController,
                           const HostedNodeFrame *hosted) {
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

    // 2b. Node group frames sit on the grid, under the wires and nodes.
    if (hosted && !hosted->groupFrames.empty())
        renderGroupFrames(*hosted, camera.getZoom());

    // 3. Render connections (behind nodes)
    if (m_connectionRenderer) {
        if (scene.hasCollapsedMembers()) { // wires of hidden nodes are not drawn
            std::unordered_map<Canvas::ConnectionId, std::shared_ptr<Canvas::ConnectionEntity>> shown;
            for (const auto &[cid, conn] : scene.getAllConnections())
                if (!scene.isCollapsedMember(conn->getFromNodeId()) && !scene.isCollapsedMember(conn->getToNodeId()))
                    shown.emplace(cid, conn);
            m_connectionRenderer->renderConnections(shown, scene.getAllEntities(), camera, viewportWidth, viewportHeight);
        } else {
            m_connectionRenderer->renderConnections(scene.getAllConnections(), scene.getAllEntities(), camera,
                                                    viewportWidth, viewportHeight);
        }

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
    if (hosted && !hosted->ghosts.empty()) {
        beginQuadPass();
        drawSprites(hosted->ghosts);
        for (const auto &node : hosted->ghostNodes)
            renderNodePorts(node, hoveredNodeId, hoveredPortId);
    }
    // Arrows (and their drawing preview, scissors and frame draft) always lie above nodes, text frames and images.
    if (m_connectionRenderer) {
        m_connectionRenderer->renderArrows(scene, camera, m_arrowPreview, m_arrowScissors, m_textFrameDraft);
        beginQuadPass();
    }
    // Grab handles of selected arrows keep their white outline above the arrow bodies.
    if (m_connectionRenderer && m_connectionRenderer->renderArrowHandles(scene, camera))
        beginQuadPass();

    // 5. Render marquee selection if active
    if (marqueeBox) {
        renderMarquee(*marqueeBox, camera, viewportWidth, viewportHeight);
    }

    // 6. Render smart alignment guides
    if (smartGuides && !smartGuides->empty()) {
        renderSmartGuides(*smartGuides, camera, viewportWidth, viewportHeight);
    }

    // 6b. Docked nodes and the docking targets sit above the canvas, below the app panels.
    if (hosted)
        renderHostedFrame(*hosted, camera, viewportWidth, viewportHeight, hoveredNodeId, hoveredPortId,
                          textController);

    // 7. Render Frosted Glass Overlays (Header, Floating Palette, Docks, HUD)
    if (glassOverlays && !glassOverlays->empty()) {
        renderGlassOverlays(*glassOverlays, viewportWidth, viewportHeight);
    }

    // 8. Dock target buttons and labels, on their glass panels.
    if (hosted && !hosted->overlays.empty()) {
        renderScreenSprites(hosted->overlays, viewportWidth, viewportHeight);
        m_shaderManager->updateCameraBuffer(ctx, viewProj);
    }
}

void ImageRenderer::renderScreenSprites(const std::vector<HostedSprite>& sprites, float width, float height) {
    Canvas::CanvasCamera screen;
    screen.setPosition(width * .5f, height * .5f);
    m_shaderManager->updateCameraBuffer(m_device->getContext(), screen.getViewProjectionMatrix(width, height));
    beginQuadPass();
    drawSprites(sprites);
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

void ImageRenderer::renderHostedFrame(const HostedNodeFrame &hosted, const Canvas::CanvasCamera &camera,
                                      float viewportWidth, float viewportHeight, Canvas::EntityId,
                                      const std::string &, const Canvas::CanvasTextController *textController) {
    if (hosted.backdrops.empty() && hosted.docked.empty())
        return;
    auto *ctx = m_device->getContext();
    // Canvas-pixel camera: world coordinates equal widget coordinates.
    Canvas::CanvasCamera screen;
    screen.setPosition(viewportWidth * .5f, viewportHeight * .5f);
    m_shaderManager->updateCameraBuffer(ctx, screen.getViewProjectionMatrix(viewportWidth, viewportHeight));
    beginQuadPass();
    drawSprites(hosted.backdrops);
    for (const auto &view : hosted.docked)
        renderHostedNode(view, viewportWidth, viewportHeight, textController);
    m_shaderManager->updateCameraBuffer(ctx, camera.getViewProjectionMatrix(viewportWidth, viewportHeight));
}

void ImageRenderer::renderHostedNode(const HostedNodeView &view, float viewportWidth, float viewportHeight,
                                     const Canvas::CanvasTextController *textController) {
    if (!m_initialized || !view.node)
        return;
    m_shaderManager->updateCameraBuffer(m_device->getContext(),
                                        view.camera.getViewProjectionMatrix(viewportWidth, viewportHeight));
    beginQuadPass();
    m_nodeUiRenderer.setHostedPass(true);
    renderNode(view.node, view.node->isSelected(), 1.f, textController, view.frameWidth);
    m_nodeUiRenderer.setHostedPass(false);
}

void ImageRenderer::beginQuadPass() {
    ID3D11DeviceContext *ctx = m_device->getContext();
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer *vb = m_dynamicVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);
    ID3D11Buffer *camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer *quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);
}

void ImageRenderer::drawSprites(const std::vector<HostedSprite> &sprites) {
    for (const auto &sprite : sprites) {
        auto *srv = m_textureManager->getTextureSRV(sprite.textureKey);
        if (srv)
            drawQuad(sprite.rect, srv, false, 0.f, {0, 0, 0, 0}, {1, 1, 1, sprite.opacity});
    }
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
