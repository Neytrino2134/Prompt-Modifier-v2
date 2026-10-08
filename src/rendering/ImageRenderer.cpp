#include "ImageRenderer.h"
#include "NodeAppearance.h"
#include "app/GlassAppearance.h"
#include "canvas/NodeVisualGeometry.h"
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
    const DirectX::XMFLOAT4* activeWireColor,
    Canvas::EntityId hoveredNodeId,
    const std::string& hoveredPortId,
    const std::vector<SmartGuide>* smartGuides,
    const std::vector<GlassOverlay>* glassOverlays,
    const Canvas::CanvasTextController* textController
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

    // 4. Render visible entities (images, nodes) and their grouped ports in Z-order
    renderEntities(scene, camera, viewportWidth, viewportHeight, hoveredNodeId, hoveredPortId, textController);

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

void ImageRenderer::renderEntities(
    const Canvas::CanvasScene& scene,
    const Canvas::CanvasCamera& camera,
    float viewportWidth,
    float viewportHeight,
    Canvas::EntityId hoveredNodeId,
    const std::string& hoveredPortId,
    const Canvas::CanvasTextController* textController
) {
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
                renderNode(node, entity->isSelected(), camera.getZoom(), textController);
                renderNodePorts(node, hoveredNodeId, hoveredPortId);
            }
        }
    }
}

void ImageRenderer::renderNode(
    const std::shared_ptr<Canvas::NodeEntity>& node,
    bool isSelected,
    float zoom,
    const Canvas::CanvasTextController* textController
) {
    if (!node) return;

    ID3D11ShaderResourceView* nodeSrv = m_nodeUiRenderer.getNodeTexture(
        node,
        m_textureManager,
        isSelected,
        node->isHovered(),
        textController
    );

    if (!nodeSrv) {
        nodeSrv = m_textureManager->getPlaceholderSRV();
    }

    auto* ctx=m_device->getContext();
    for (const auto& image : m_nodeUiRenderer.originalImageLayers(node->getId())) {
        auto* source=m_textureManager->getTextureSRV(image.textureKey);
        if (!source) continue;
        const auto& b=node->getBounds();
        const Canvas::Rect target{b.x+float(image.rect.x()),b.y+float(image.rect.y()),float(image.rect.width()),float(image.rect.height())};
        const auto& color=image.background;
        drawQuad(target,m_textureManager->getWhiteSRV(),false,0,{},
                 {float(color.redF()),float(color.greenF()),float(color.blueF()),1});
        ctx->PSSetShader(m_shaderManager->getOriginalImagePS(),nullptr,0);
        drawQuad(target,source,false,0,{}, {1,1,1,1},zoom);
        ctx->PSSetShader(m_shaderManager->getQuadPS(),nullptr,0);
    }

    drawQuad(
        node->getBounds(),
        nodeSrv,
        false,
        0.0f,
        {0.0f, 0.0f, 0.0f, 0.0f},
        {1.0f, 1.0f, 1.0f, 1.0f}
    );
    if(isSelected || (NodeAppearance::glowEnabled && node->isHovered())) {
        const DirectX::XMFLOAT4 color=isSelected ? DirectX::XMFLOAT4(0,210.f/255,1,1) : DirectX::XMFLOAT4(70.f/255,85.f/255,110.f/255,1);
        drawQuad(node->getBounds(),m_textureManager->getWhiteSRV(),isSelected,isSelected?1.8f:1.3f,color,{0,0,0,0},
                 node->getKind()==Canvas::NodeKind::RerouteDot?-2.f:-1.f);
    }

}

void ImageRenderer::renderNodePorts(
    const std::shared_ptr<Canvas::NodeEntity>& node,
    Canvas::EntityId hoveredNodeId,
    const std::string& hoveredPortId
) {
    if (!node || node->isCollapsed()) return;

    auto* ctx = m_device->getContext();
    ctx->PSSetShader(m_shaderManager->getPortPS(), nullptr, 0);

    // Render Input Ports
    for (const auto& port : node->getInputPorts()) {
        bool isHovered = (node->getId() == hoveredNodeId && port.id == hoveredPortId);
        float r = isHovered ? 13.0f : 8.5f;
        Canvas::Point2D pt = node->getPortWorldPosition(port.id);
        Canvas::Rect portRect{ pt.x - r, pt.y - r, r * 2.0f, r * 2.0f };

        auto* srv = m_textureManager->getWhiteSRV();

        DirectX::XMFLOAT4 col = port.getColor();
        if (isHovered) {
            col.x = std::min(1.0f, col.x * 1.3f + 0.1f);
            col.y = std::min(1.0f, col.y * 1.3f + 0.1f);
            col.z = std::min(1.0f, col.z * 1.3f + 0.1f);
        }

        drawQuad(portRect, srv, false, isHovered ? 1.0f : 0.0f, {0,0,0,0}, col);
    }

    // Render Output Ports
    for (const auto& port : node->getOutputPorts()) {
        bool isHovered = (node->getId() == hoveredNodeId && port.id == hoveredPortId);
        float r = isHovered ? 13.0f : 8.5f;
        Canvas::Point2D pt = node->getPortWorldPosition(port.id);
        Canvas::Rect portRect{ pt.x - r, pt.y - r, r * 2.0f, r * 2.0f };

        auto* srv = m_textureManager->getWhiteSRV();

        DirectX::XMFLOAT4 col = port.getColor();
        if (isHovered) {
            col.x = std::min(1.0f, col.x * 1.3f + 0.1f);
            col.y = std::min(1.0f, col.y * 1.3f + 0.1f);
            col.z = std::min(1.0f, col.z * 1.3f + 0.1f);
        }

        drawQuad(portRect, srv, false, isHovered ? 1.0f : 0.0f, {0,0,0,0}, col);
    }
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);
}

void ImageRenderer::drawQuad(
    const Canvas::Rect& bounds,
    ID3D11ShaderResourceView* srv,
    bool isSelected,
    float borderWidth,
    const DirectX::XMFLOAT4& borderColor,
    const DirectX::XMFLOAT4& fillColor,
    float imageZoom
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
    qb.padding[0] = Canvas::NodeVisualGeometry::frameRadius;
    qb.padding[1] = Canvas::NodeVisualGeometry::frameInset;
    qb.padding[2] = NodeAppearance::glowEnabled?1.f:0.f;
    qb.imageZoom = imageZoom;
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

void ImageRenderer::renderSmartGuides(
    const std::vector<SmartGuide>& guides,
    const Canvas::CanvasCamera& camera,
    float viewportWidth,
    float viewportHeight
) {
    if (guides.empty()) return;

    ID3D11DeviceContext* ctx = m_device->getContext();
    float zoom = camera.getZoom();
    float halfThick = (1.5f / std::max(0.01f, zoom)) * 0.5f;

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

    ID3D11ShaderResourceView* whiteSrv = m_textureManager->getWhiteSRV();
    ctx->PSSetShaderResources(0, 1, &whiteSrv);

    for (const auto& g : guides) {
        Canvas::Rect r;
        if (g.isVertical) {
            float yMin = std::min(g.start, g.end);
            float yMax = std::max(g.start, g.end);
            r = Canvas::Rect{ g.position - halfThick, yMin, halfThick * 2.0f, std::max(1.0f, yMax - yMin) };
        } else {
            float xMin = std::min(g.start, g.end);
            float xMax = std::max(g.start, g.end);
            r = Canvas::Rect{ xMin, g.position - halfThick, std::max(1.0f, xMax - xMin), halfThick * 2.0f };
        }

        Vertex2D vertices[6] = {
            { DirectX::XMFLOAT2(r.left(), r.top()),       DirectX::XMFLOAT2(0.0f, 0.0f) },
            { DirectX::XMFLOAT2(r.right(), r.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
            { DirectX::XMFLOAT2(r.left(), r.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) },

            { DirectX::XMFLOAT2(r.right(), r.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
            { DirectX::XMFLOAT2(r.right(), r.bottom()),   DirectX::XMFLOAT2(1.0f, 1.0f) },
            { DirectX::XMFLOAT2(r.left(), r.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) }
        };

        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }

        QuadBuffer qb = {};
        qb.borderColor = DirectX::XMFLOAT4(0.0f, 0.82f, 1.0f, 0.95f);
        qb.fillColor = DirectX::XMFLOAT4(0.0f, 0.82f, 1.0f, 0.95f); // Cyan guide line
        qb.quadSize = DirectX::XMFLOAT2(r.width, r.height);
        qb.borderWidth = 0.0f;
        qb.isSelected = 0.0f;

        m_shaderManager->updateQuadBuffer(ctx, qb);
        ctx->Draw(6, 0);
        m_stats.drawCalls++;
    }
}

void ImageRenderer::renderGlassOverlays(
    const std::vector<GlassOverlay>& overlays,
    float viewportWidth,
    float viewportHeight
) {
    if (overlays.empty() || viewportWidth <= 0.0f || viewportHeight <= 0.0f) return;

    ID3D11DeviceContext* ctx = m_device->getContext();

    // Copy the completed scene, never sample the render target while writing into it.
    bool backdropReady = false;
    if (std::any_of(overlays.begin(), overlays.end(), [](const auto& o) { return o.blurRadius > 0.0f; })) {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (SUCCEEDED(m_device->getSwapChain()->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf())))) {
            D3D11_TEXTURE2D_DESC desc{};
            backBuffer->GetDesc(&desc);
            D3D11_TEXTURE2D_DESC cached{};
            if (m_glassBackdrop) m_glassBackdrop->GetDesc(&cached);
            if (!m_glassBackdrop || cached.Width != desc.Width || cached.Height != desc.Height || cached.Format != desc.Format) {
                for (int i = 0; i < 2; ++i) {
                    m_glassBlurTargets[i].Reset();
                    m_glassBlurViews[i].Reset();
                    m_glassBlurTextures[i].Reset();
                }
                m_glassBackdropView.Reset();
                m_glassBackdrop.Reset();
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                desc.Usage = D3D11_USAGE_DEFAULT;
                desc.CPUAccessFlags = 0;
                desc.MiscFlags = 0;
                if (SUCCEEDED(m_device->getDevice()->CreateTexture2D(&desc, nullptr, &m_glassBackdrop)))
                    m_device->getDevice()->CreateShaderResourceView(m_glassBackdrop.Get(), nullptr, &m_glassBackdropView);
            }
            if (m_glassBackdropView && !m_glassBlurTargets[1]) {
                m_glassBackdrop->GetDesc(&desc);
                desc.Width = (desc.Width + 1) / 2;
                desc.Height = (desc.Height + 1) / 2;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
                for (int i = 0; i < 2; ++i) {
                    if (FAILED(m_device->getDevice()->CreateTexture2D(&desc, nullptr, &m_glassBlurTextures[i])) ||
                        FAILED(m_device->getDevice()->CreateShaderResourceView(m_glassBlurTextures[i].Get(), nullptr, &m_glassBlurViews[i])) ||
                        FAILED(m_device->getDevice()->CreateRenderTargetView(m_glassBlurTextures[i].Get(), nullptr, &m_glassBlurTargets[i]))) break;
                }
            }
            if (m_glassBackdropView && m_glassBlurTargets[0] && m_glassBlurTargets[1]) {
                ID3D11ShaderResourceView* none = nullptr;
                ctx->PSSetShaderResources(0, 1, &none);
                ctx->OMSetRenderTargets(0, nullptr, nullptr);
                ctx->CopyResource(m_glassBackdrop.Get(), backBuffer.Get());
                auto* target = m_device->getRenderTargetView();
                ctx->OMSetRenderTargets(1, &target, nullptr);
                backdropReady = true;
            }
        }
    }
    auto* backdrop = backdropReady ? m_glassBackdropView.Get() : nullptr;
    ctx->PSSetShaderResources(0, 1, &backdrop);
    if (!m_glassSampler) {
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        m_device->getDevice()->CreateSamplerState(&desc, &m_glassSampler);
    }
    auto* sampler = m_glassSampler.Get();
    ctx->PSSetSamplers(0, 1, &sampler);

    // Set dynamic vertex buffer & input layout
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_dynamicVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // Set screen glass shaders
    ctx->VSSetShader(m_shaderManager->getScreenVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getGlassPS(), nullptr, 0);

    // Update screen buffer
    ScreenBuffer sb = {};
    sb.viewportSize = DirectX::XMFLOAT2(viewportWidth, viewportHeight);
    m_shaderManager->updateScreenBuffer(ctx, sb);

    ID3D11Buffer* screenCb = m_shaderManager->getScreenConstantBuffer();
    ID3D11Buffer* glassCb = m_shaderManager->getGlassConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &screenCb);
    ctx->PSSetConstantBuffers(0, 1, &screenCb);
    ctx->PSSetConstantBuffers(1, 1, &glassCb);

    for (const auto& overlay : overlays) {
        if (overlay.rect.width <= 0.0f || overlay.rect.height <= 0.0f) continue;

        Vertex2D vertices[6] = {
            { DirectX::XMFLOAT2(overlay.rect.left(), overlay.rect.top()),       DirectX::XMFLOAT2(0.0f, 0.0f) },
            { DirectX::XMFLOAT2(overlay.rect.right(), overlay.rect.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
            { DirectX::XMFLOAT2(overlay.rect.left(), overlay.rect.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) },

            { DirectX::XMFLOAT2(overlay.rect.right(), overlay.rect.top()),      DirectX::XMFLOAT2(1.0f, 0.0f) },
            { DirectX::XMFLOAT2(overlay.rect.right(), overlay.rect.bottom()),   DirectX::XMFLOAT2(1.0f, 1.0f) },
            { DirectX::XMFLOAT2(overlay.rect.left(), overlay.rect.bottom()),    DirectX::XMFLOAT2(0.0f, 1.0f) }
        };

        if (overlay.clipRect.width>0 && overlay.clipRect.height>0) {
            const auto& bounds=overlay.rect; const auto& clip=overlay.clipRect;
            for (auto& vertex : vertices) {
                vertex.position.x=std::clamp(vertex.position.x,clip.left(),clip.right());
                vertex.position.y=std::clamp(vertex.position.y,clip.top(),clip.bottom());
                vertex.uv.x=(vertex.position.x-bounds.left())/bounds.width;
                vertex.uv.y=(vertex.position.y-bounds.top())/bounds.height;
            }
        }

        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }

        GlassBuffer gb = {};
        gb.blurPadding.x = 1.f-overlay.opacity;
        gb.topColor = overlay.topColor;
        gb.bottomColor = overlay.bottomColor;
        gb.borderColor = overlay.borderColor;
        gb.rectSize = DirectX::XMFLOAT2(overlay.rect.width, overlay.rect.height);
        gb.cornerRadius = overlay.cornerRadius;
        gb.topSpecular = overlay.topSpecular;
        gb.blurRadius = overlay.blurRadius;
        gb.timeSeconds = overlay.timeSeconds;
        gb.shimmerStrength = overlay.shimmerStrength;
        gb.backdropEnabled = backdropReady && overlay.blurRadius > 0.0f ? 1.0f : 0.0f;

        if (gb.backdropEnabled > 0.5f) {
            // Half-resolution separable Gaussian: four times fewer filtered pixels.
            // Linear reconstruction preserves a smooth blur without the old mosaic artifacts.
            const float l = std::max(0.0f, overlay.rect.left() - overlay.blurRadius);
            const float t = std::max(0.0f, overlay.rect.top() - overlay.blurRadius);
            const float r = std::min(viewportWidth, overlay.rect.right() + overlay.blurRadius);
            const float b = std::min(viewportHeight, overlay.rect.bottom() + overlay.blurRadius);
            Vertex2D blurVertices[6] = {{{l,t},{0,0}},{{r,t},{1,0}},{{l,b},{0,1}},
                                       {{r,t},{1,0}},{{r,b},{1,1}},{{l,b},{0,1}}};
            if (FAILED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) continue;
            memcpy(mapped.pData, blurVertices, sizeof(blurVertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
            D3D11_VIEWPORT blurViewport{0,0,float((UINT(viewportWidth)+1)/2),float((UINT(viewportHeight)+1)/2),0,1};
            ctx->RSSetViewports(1,&blurViewport);
            ctx->PSSetShader(m_shaderManager->getBlurPS(), nullptr, 0);
            ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
            for (int pass = 0; pass < 2; ++pass) {
                ID3D11ShaderResourceView* none = nullptr;
                ctx->PSSetShaderResources(0, 1, &none);
                auto* target = m_glassBlurTargets[pass].Get();
                ctx->OMSetRenderTargets(1, &target, nullptr);
                auto* source = pass == 0 ? m_glassBackdropView.Get() : m_glassBlurViews[0].Get();
                ctx->PSSetShaderResources(0, 1, &source);
                gb.blurDirection = pass == 0 ? DirectX::XMFLOAT2(1,0) : DirectX::XMFLOAT2(0,1);
                m_shaderManager->updateGlassBuffer(ctx, gb);
                ctx->Draw(6, 0);
                m_stats.drawCalls++;
            }
            ID3D11ShaderResourceView* none = nullptr;
            ctx->PSSetShaderResources(0, 1, &none);
            auto* target = m_device->getRenderTargetView();
            ctx->OMSetRenderTargets(1, &target, nullptr);
            D3D11_VIEWPORT fullViewport{0,0,viewportWidth,viewportHeight,0,1};
            ctx->RSSetViewports(1,&fullViewport);
            auto* blurred = m_glassBlurViews[1].Get();
            ctx->PSSetShaderResources(0, 1, &blurred);
            ctx->OMSetBlendState(m_device->getAlphaBlendState(), nullptr, 0xffffffff);
            ctx->PSSetShader(m_shaderManager->getGlassPS(), nullptr, 0);
            if (FAILED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) continue;
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }
        m_shaderManager->updateGlassBuffer(ctx, gb);

        ctx->Draw(6, 0);
        m_stats.drawCalls++;
    }
    ID3D11ShaderResourceView* none = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
}

void ImageRenderer::renderNotifications(const std::vector<NotificationOverlay>& overlays,float width,float height,bool glass,float timeSeconds) {
    if(!m_initialized)return;
    std::vector<GlassOverlay> backgrounds;
    std::vector<std::string> active;
    for(const auto& overlay:overlays) {
        auto material=testPanelGlass(overlay.rect,9.f*overlay.scale,timeSeconds);
        material.opacity=overlay.opacity;material.topSpecular=0;
        material.shimmerStrength=glass && UI::GlassAppearance::shimmerEnabled?.12f:0;
        const auto border=UI::GlassAppearance::borderColor;
        material.borderColor={float(border.redF()),float(border.greenF()),float(border.blueF()),UI::GlassAppearance::borderEnabled?.4f:0.f};
        if(!glass){material.blurRadius=0;material.topColor={28.f/255,40.f/255,58.f/255,1};material.bottomColor={15.f/255,23.f/255,37.f/255,1};}
        backgrounds.push_back(material);
        active.push_back("notification-"+std::to_string(overlay.id));
    }
    for(auto it=m_notificationTextureVersions.begin();it!=m_notificationTextureVersions.end();) {
        if(std::find(active.begin(),active.end(),it->first)==active.end()){m_textureManager->removeTexture(it->first);it=m_notificationTextureVersions.erase(it);}
        else ++it;
    }
    renderGlassOverlays(backgrounds,width,height);
    auto* ctx=m_device->getContext();
    ctx->VSSetShader(m_shaderManager->getScreenVS(),nullptr,0);
    ctx->PSSetShader(m_shaderManager->getOriginalImagePS(),nullptr,0);
    auto* quadCb=m_shaderManager->getQuadConstantBuffer();ctx->PSSetConstantBuffers(1,1,&quadCb);
    ctx->OMSetBlendState(m_device->getAlphaBlendState(),nullptr,0xffffffff);
    for(size_t i=0;i<overlays.size();++i) {
        const auto& overlay=overlays[i];const auto& key=active[i];
        if(m_notificationTextureVersions[key]!=overlay.content.cacheKey() || !m_textureManager->getTextureSRV(key)) {
            auto image=overlay.content.convertToFormat(QImage::Format_RGBA8888);
            m_textureManager->removeTexture(key);
            if(m_textureManager->createTextureRGBA(key,image.constBits(),image.width(),image.height()))m_notificationTextureVersions[key]=overlay.content.cacheKey();
        }
        auto* srv=m_textureManager->getTextureSRV(key);
        const auto& accent=overlay.accent;
        Canvas::Rect stripe{overlay.rect.x+2*overlay.scale,overlay.rect.y+9*overlay.scale,2*overlay.scale,overlay.rect.height-18*overlay.scale};
        drawQuad(stripe,m_textureManager->getWhiteSRV(),false,0,{},
            {float(accent.redF()),float(accent.greenF()),float(accent.blueF()),overlay.opacity},1);
        if(srv)drawQuad(overlay.rect,srv,false,0,{}, {1,1,1,overlay.opacity},1);
    }
    ID3D11ShaderResourceView* none=nullptr;ctx->PSSetShaderResources(0,1,&none);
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
