#include "ImageRenderer.h"
#include <algorithm>

namespace Rendering {

ImageRenderer::ImageRenderer() = default;

ImageRenderer::~ImageRenderer() {
    cleanup();
}

bool ImageRenderer::initialize(D3D11Device* device, ShaderManager* shaderManager, TextureManager* textureManager) {
    m_device = device;
    m_shaderManager = shaderManager;
    m_textureManager = textureManager;

    if (!m_device || !m_shaderManager || !m_textureManager) {
        return false;
    }

    m_connectionRenderer = std::make_unique<ConnectionRenderer>();
    if (!m_connectionRenderer->initialize(device, shaderManager)) {
        return false;
    }

    // Create dynamic vertex buffer for 6 vertices (quad = 2 triangles)
    D3D11_BUFFER_DESC bd = {};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(Vertex2D) * 6;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    HRESULT hr = m_device->getDevice()->CreateBuffer(&bd, nullptr, m_dynamicVertexBuffer.GetAddressOf());
    if (FAILED(hr)) return false;

    m_initialized = true;
    return true;
}

void ImageRenderer::render(
    const Canvas::CanvasScene& scene,
    const Canvas::CanvasCamera& camera,
    float viewportWidth,
    float viewportHeight,
    const Canvas::Rect* marqueeBox,
    const Canvas::Point2D* activeWireStart,
    const Canvas::Point2D* activeWireEnd,
    const DirectX::XMFLOAT4* activeWireColor
) {
    if (!m_initialized || viewportWidth <= 0 || viewportHeight <= 0) return;

    m_stats.drawCalls = 0;
    m_stats.totalEntities = static_cast<uint32_t>(scene.getTotalEntityCount());
    m_stats.totalConnections = static_cast<uint32_t>(scene.getAllConnections().size());
    m_stats.loadedTextures = m_textureManager->getLoadedTextureCount();
    m_stats.vramUsageMB = m_textureManager->getTotalVRAMMegabytes();

    ID3D11DeviceContext* ctx = m_device->getContext();

    // 1. Update Camera Matrix
    DirectX::XMMATRIX viewProj = camera.getViewProjectionMatrix(viewportWidth, viewportHeight);
    m_shaderManager->updateCameraBuffer(ctx, viewProj);

    // 2. Render background grid
    renderGrid(camera, viewportWidth, viewportHeight);

    // 3. Render connections (behind nodes)
    if (m_connectionRenderer) {
        m_connectionRenderer->renderConnections(
            scene.getAllConnections(),
            scene.getAllEntities(),
            camera,
            viewportWidth,
            viewportHeight
        );

        if (activeWireStart && activeWireEnd) {
            DirectX::XMFLOAT4 wColor = activeWireColor ? *activeWireColor : DirectX::XMFLOAT4(0.0f, 0.82f, 1.0f, 1.0f);
            m_connectionRenderer->renderActiveWire(
                *activeWireStart,
                *activeWireEnd,
                wColor,
                camera,
                viewportWidth,
                viewportHeight
            );
        }
    }

    // 4. Render visible entities (images, nodes, sockets)
    renderEntities(scene, camera, viewportWidth, viewportHeight);

    // 5. Render marquee selection if active
    if (marqueeBox) {
        renderMarquee(*marqueeBox, camera, viewportWidth, viewportHeight);
    }
}

void ImageRenderer::renderGrid(const Canvas::CanvasCamera& camera, float viewportWidth, float viewportHeight) {
    ID3D11DeviceContext* ctx = m_device->getContext();

    GridBuffer gb = {};
    Canvas::Point2D camPos = camera.getPosition();
    gb.cameraPos = DirectX::XMFLOAT2(camPos.x, camPos.y);
    gb.viewportSize = DirectX::XMFLOAT2(viewportWidth, viewportHeight);
    gb.zoom = camera.getZoom();

    m_shaderManager->updateGridBuffer(ctx, gb);

    ID3D11Buffer* gridCb = m_shaderManager->getGridConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &gridCb);
    ctx->PSSetConstantBuffers(0, 1, &gridCb);

    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    ctx->VSSetShader(m_shaderManager->getGridVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getGridPS(), nullptr, 0);

    ctx->Draw(3, 0); // Fullscreen triangle
    m_stats.drawCalls++;
}

void ImageRenderer::renderEntities(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera, float viewportWidth, float viewportHeight) {
    ID3D11DeviceContext* ctx = m_device->getContext();

    Canvas::Rect visibleBounds = camera.getVisibleWorldBounds(viewportWidth, viewportHeight);
    auto visibleEntities = scene.queryVisible(visibleBounds);
    m_stats.visibleEntities = static_cast<uint32_t>(visibleEntities.size());

    if (visibleEntities.empty()) return;

    // Set input layout, shaders, constant buffers
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_dynamicVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);

    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    for (const auto& entity : visibleEntities) {
        if (entity->getType() == Canvas::EntityType::Image) {
            auto imgEntity = std::static_pointer_cast<Canvas::ImageEntity>(entity);
            ID3D11ShaderResourceView* srv = m_textureManager->getTextureSRV(imgEntity->getTextureKey());
            if (!srv) {
                srv = m_textureManager->getPlaceholderSRV();
            }

            drawQuad(
                entity->getBounds(),
                srv,
                entity->isSelected(),
                3.0f,
                {0.25f, 0.65f, 1.0f, 1.0f},
                {1.0f, 1.0f, 1.0f, 1.0f}
            );
        } else {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (node) {
                renderNode(node, entity->isSelected());
            }
        }
    }
}

void ImageRenderer::renderNode(const std::shared_ptr<Canvas::NodeEntity>& node, bool isSelected) {
    if (!node) return;

    Canvas::Rect b = node->getBounds();
    ID3D11ShaderResourceView* placeholder = m_textureManager->getPlaceholderSRV();

    // 1. Draw node main body
    DirectX::XMFLOAT4 bodyColor = {0.11f, 0.13f, 0.16f, 0.95f};
    DirectX::XMFLOAT4 selColor = isSelected ? DirectX::XMFLOAT4(0.0f, 0.75f, 1.0f, 1.0f) : DirectX::XMFLOAT4(0.22f, 0.25f, 0.32f, 1.0f);
    drawQuad(b, placeholder, isSelected, isSelected ? 2.5f : 1.0f, selColor, bodyColor);

    // 2. Draw node header
    Canvas::Rect headerRect{b.x, b.y, b.width, node->getHeaderHeight()};
    DirectX::XMFLOAT4 hdrColor = node->getHeaderColor();
    drawQuad(headerRect, placeholder, false, 0.0f, {0,0,0,0}, hdrColor);

    // 3. Draw input sockets
    for (const auto& port : node->getInputPorts()) {
        float px = b.x + port.localPos.x;
        float py = b.y + port.localPos.y;
        float r = port.radius;
        Canvas::Rect portRect{px - r, py - r, r * 2.0f, r * 2.0f};
        drawQuad(portRect, placeholder, true, 1.5f, {1.0f, 1.0f, 1.0f, 1.0f}, port.getColor());
    }

    // 4. Draw output sockets
    for (const auto& port : node->getOutputPorts()) {
        float px = b.x + port.localPos.x;
        float py = b.y + port.localPos.y;
        float r = port.radius;
        Canvas::Rect portRect{px - r, py - r, r * 2.0f, r * 2.0f};
        drawQuad(portRect, placeholder, true, 1.5f, {1.0f, 1.0f, 1.0f, 1.0f}, port.getColor());
    }
}

void ImageRenderer::drawQuad(
    const Canvas::Rect& bounds,
    ID3D11ShaderResourceView* srv,
    bool isSelected,
    float borderWidth,
    const DirectX::XMFLOAT4& borderColor,
    const DirectX::XMFLOAT4& fillColor
) {
    ID3D11DeviceContext* ctx = m_device->getContext();

    // Fill vertices
    Vertex2D vertices[6] = {
        { DirectX::XMFLOAT2(bounds.left(), bounds.top()),       DirectX::XMFLOAT2(0.0f, 0.0f) },
        { DirectX::XMFLOAT2(bounds.right(), bounds.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
        { DirectX::XMFLOAT2(bounds.left(), bounds.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) },

        { DirectX::XMFLOAT2(bounds.right(), bounds.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
        { DirectX::XMFLOAT2(bounds.right(), bounds.bottom()),   DirectX::XMFLOAT2(1.0f, 1.0f) },
        { DirectX::XMFLOAT2(bounds.left(), bounds.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) }
    };

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, vertices, sizeof(vertices));
        ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
    }

    // Update Quad constant buffer
    QuadBuffer qb = {};
    qb.borderColor = borderColor;
    qb.fillColor = fillColor;
    qb.quadSize = DirectX::XMFLOAT2(bounds.width, bounds.height);
    qb.borderWidth = borderWidth;
    qb.isSelected = isSelected ? 1.0f : 0.0f;

    m_shaderManager->updateQuadBuffer(ctx, qb);

    // Set texture SRV
    ctx->PSSetShaderResources(0, 1, &srv);

    ctx->Draw(6, 0);
    m_stats.drawCalls++;
}

void ImageRenderer::renderMarquee(
    const Canvas::Rect& marquee,
    const Canvas::CanvasCamera& camera,
    float viewportWidth,
    float viewportHeight
) {
    ID3D11DeviceContext* ctx = m_device->getContext();

    Canvas::Rect norm = marquee.normalized();
    if (norm.width <= 1.0f && norm.height <= 1.0f) return;

    // Set state
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_dynamicVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());

    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);

    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    // Fill vertices
    Vertex2D vertices[6] = {
        { DirectX::XMFLOAT2(norm.left(), norm.top()),       DirectX::XMFLOAT2(0.0f, 0.0f) },
        { DirectX::XMFLOAT2(norm.right(), norm.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
        { DirectX::XMFLOAT2(norm.left(), norm.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) },

        { DirectX::XMFLOAT2(norm.right(), norm.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
        { DirectX::XMFLOAT2(norm.right(), norm.bottom()),   DirectX::XMFLOAT2(1.0f, 1.0f) },
        { DirectX::XMFLOAT2(norm.left(), norm.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) }
    };

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, vertices, sizeof(vertices));
        ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
    }

    QuadBuffer qb = {};
    qb.borderColor = DirectX::XMFLOAT4(0.3f, 0.7f, 1.0f, 0.9f);
    qb.fillColor = DirectX::XMFLOAT4(0.2f, 0.5f, 0.9f, 0.2f); // Semi-transparent blue fill
    qb.quadSize = DirectX::XMFLOAT2(norm.width, norm.height);
    qb.borderWidth = 1.5f;
    qb.isSelected = 1.0f;

    m_shaderManager->updateQuadBuffer(ctx, qb);

    ID3D11ShaderResourceView* placeholder = m_textureManager->getPlaceholderSRV();
    ctx->PSSetShaderResources(0, 1, &placeholder);

    ctx->Draw(6, 0);
    m_stats.drawCalls++;
}

void ImageRenderer::updateFps(float fps, float frameTimeMs) {
    m_stats.fps = fps;
    m_stats.frameTimeMs = frameTimeMs;
}

void ImageRenderer::cleanup() {
    m_dynamicVertexBuffer.Reset();
    m_device = nullptr;
    m_shaderManager = nullptr;
    m_textureManager = nullptr;
    m_initialized = false;
}

} // namespace Rendering
