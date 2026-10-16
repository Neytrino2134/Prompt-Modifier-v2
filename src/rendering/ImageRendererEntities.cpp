#include "debug/IdleCpuProfiler.h"
#include "ImageRenderer.h"
#include "app/ThemePalette.h"
#include "NodeAppearance.h"
#include "app/GlassAppearance.h"
#include "canvas/NodeVisualGeometry.h"
#include <algorithm>

namespace Rendering {

void ImageRenderer::renderEntities(const Canvas::CanvasScene &scene, const Canvas::CanvasCamera &camera,
                                   float viewportWidth, float viewportHeight, Canvas::EntityId hoveredNodeId,
                                   const std::string &hoveredPortId,
                                   const Canvas::CanvasTextController *textController) {
    PM_CPU_SCOPE("ImageRenderer::renderEntities");
    ID3D11DeviceContext *ctx = m_device->getContext();

    Canvas::Rect visibleBounds = camera.getVisibleWorldBounds(viewportWidth, viewportHeight);
    auto visibleEntities = scene.queryVisible(visibleBounds);
    Debug::IdleCpu::add("visible_entities",visibleEntities.size());
    Debug::IdleCpu::add("culled_entities",scene.getTotalEntityCount()-visibleEntities.size());
    m_stats.visibleEntities = static_cast<uint32_t>(visibleEntities.size());

    if (visibleEntities.empty())
        return;

    // Set input layout, shaders, constant buffers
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

    for (const auto &entity : visibleEntities) {
        if (entity->getType() == Canvas::EntityType::Image) {
            auto imgEntity = std::static_pointer_cast<Canvas::ImageEntity>(entity);
            ID3D11ShaderResourceView *srv = m_textureManager->getTextureSRV(imgEntity->getTextureKey());
            if (!srv) {
                srv = m_textureManager->getPlaceholderSRV();
            }

            drawQuad(entity->getBounds(), srv, entity->isSelected(), 3.0f, {0.25f, 0.65f, 1.0f, 1.0f},
                     {1.0f, 1.0f, 1.0f, 1.0f});
        } else {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (node) {
                renderNode(node, entity->isSelected(), camera.getZoom(), textController);
                renderNodePorts(node, hoveredNodeId, hoveredPortId);
            }
        }
    }
}

void ImageRenderer::renderNode(const std::shared_ptr<Canvas::NodeEntity> &node, bool isSelected, float zoom,
                               const Canvas::CanvasTextController *textController) {
    if (!node)
        return;

    ID3D11ShaderResourceView *nodeSrv = m_nodeUiRenderer.getNodeTexture(node, m_textureManager, isSelected,
                                                                        node->isHovered(), textController);

    if (!nodeSrv) {
        nodeSrv = m_textureManager->getPlaceholderSRV();
    }

    auto *ctx = m_device->getContext();
    for (const auto &image : m_nodeUiRenderer.originalImageLayers(node->getId())) {
        auto *source = m_textureManager->getTextureSRV(image.textureKey);
        if (!source)
            source=m_textureManager->getPlaceholderSRV();
        const auto &b = node->getBounds();
        const Canvas::Rect target{b.x + float(image.rect.x()), b.y + float(image.rect.y()),
                                  float(image.rect.width()), float(image.rect.height())};
        const auto &color = image.background;
        drawQuad(target, m_textureManager->getWhiteSRV(), false, 0, {},
                 {float(color.redF()), float(color.greenF()), float(color.blueF()), 1});
        ctx->PSSetShader(m_shaderManager->getOriginalImagePS(), nullptr, 0);
        drawQuad(target, source, false, 0, {}, {1, 1, 1, 1}, zoom);
        ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);
    }

    drawQuad(node->getBounds(), nodeSrv, false, 0.0f, {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f});
    if (isSelected || (NodeAppearance::glowEnabled && node->isHovered())) {
        const DirectX::XMFLOAT4 color = isSelected
                                            ? DirectX::XMFLOAT4(0, 210.f / 255, 1, 1)
                                            : DirectX::XMFLOAT4(70.f / 255, 85.f / 255, 110.f / 255, 1);
        const float baseWidth=isSelected?1.8f:1.3f;
        const float borderWidth=baseWidth/std::clamp(zoom,.05f,1.f);
        const float expansion=(borderWidth-baseWidth)*.5f;
        auto outline=node->getBounds();
        outline.x-=expansion;outline.y-=expansion;
        outline.width+=2*expansion;outline.height+=2*expansion;
        drawQuad(outline, m_textureManager->getWhiteSRV(), isSelected, borderWidth,
                 color, {0, 0, 0, 0}, node->getKind() == Canvas::NodeKind::RerouteDot ? -2.f : -1.f);
    }
}

void ImageRenderer::renderNodePorts(const std::shared_ptr<Canvas::NodeEntity> &node,
                                    Canvas::EntityId hoveredNodeId, const std::string &hoveredPortId) {
    if (!node || node->isCollapsed())
        return;

    auto *ctx = m_device->getContext();
    ctx->PSSetShader(m_shaderManager->getPortPS(), nullptr, 0);

    // Render Input Ports
    for (const auto &port : node->getInputPorts()) {
        bool isHovered = (node->getId() == hoveredNodeId && port.id == hoveredPortId);
        float r = isHovered ? 13.0f : 8.5f;
        Canvas::Point2D pt = node->getPortWorldPosition(port.id);
        Canvas::Rect portRect{pt.x - r, pt.y - r, r * 2.0f, r * 2.0f};

        auto *srv = m_textureManager->getWhiteSRV();

        DirectX::XMFLOAT4 col = port.getColor();
        if (isHovered) {
            col.x = std::min(1.0f, col.x * 1.3f + 0.1f);
            col.y = std::min(1.0f, col.y * 1.3f + 0.1f);
            col.z = std::min(1.0f, col.z * 1.3f + 0.1f);
        }

        drawQuad(portRect, srv, false, isHovered ? 1.0f : 0.0f, {0, 0, 0, 0}, col);
    }

    // Render Output Ports
    for (const auto &port : node->getOutputPorts()) {
        bool isHovered = (node->getId() == hoveredNodeId && port.id == hoveredPortId);
        float r = isHovered ? 13.0f : 8.5f;
        Canvas::Point2D pt = node->getPortWorldPosition(port.id);
        Canvas::Rect portRect{pt.x - r, pt.y - r, r * 2.0f, r * 2.0f};

        auto *srv = m_textureManager->getWhiteSRV();

        DirectX::XMFLOAT4 col = port.getColor();
        if (isHovered) {
            col.x = std::min(1.0f, col.x * 1.3f + 0.1f);
            col.y = std::min(1.0f, col.y * 1.3f + 0.1f);
            col.z = std::min(1.0f, col.z * 1.3f + 0.1f);
        }

        drawQuad(portRect, srv, false, isHovered ? 1.0f : 0.0f, {0, 0, 0, 0}, col);
    }
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);
}

void ImageRenderer::drawQuad(const Canvas::Rect &bounds, ID3D11ShaderResourceView *srv, bool isSelected,
                             float borderWidth, const DirectX::XMFLOAT4 &borderColor,
                             const DirectX::XMFLOAT4 &fillColor, float imageZoom) {
    ID3D11DeviceContext *ctx = m_device->getContext();

    // Fill vertices
    Vertex2D vertices[6] = {
        {DirectX::XMFLOAT2(bounds.left(), bounds.top()), DirectX::XMFLOAT2(0.0f, 0.0f)},
        {DirectX::XMFLOAT2(bounds.right(), bounds.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
        {DirectX::XMFLOAT2(bounds.left(), bounds.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)},

        {DirectX::XMFLOAT2(bounds.right(), bounds.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
        {DirectX::XMFLOAT2(bounds.right(), bounds.bottom()), DirectX::XMFLOAT2(1.0f, 1.0f)},
        {DirectX::XMFLOAT2(bounds.left(), bounds.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)}};

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, vertices, sizeof(vertices));
        ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
    }

    // Update Quad constant buffer
    QuadBuffer qb = {};
    qb.borderColor = UI::Theme::gpu(borderColor);
    qb.fillColor = fillColor; // Image backplates already carry their resolved UI colour.
    qb.quadSize = DirectX::XMFLOAT2(bounds.width, bounds.height);
    qb.borderWidth = borderWidth;
    qb.padding[0] = Canvas::NodeVisualGeometry::frameRadius;
    qb.padding[1] = Canvas::NodeVisualGeometry::frameInset;
    if(imageZoom<-.5f)qb.padding[1]+=std::max(0.f,borderWidth-(isSelected?1.8f:1.3f))*.5f;
    qb.padding[2] = NodeAppearance::glowEnabled ? 1.f : 0.f;
    qb.imageZoom = imageZoom;
    qb.isSelected = isSelected ? 1.0f : 0.0f;

    m_shaderManager->updateQuadBuffer(ctx, qb);

    // Set texture SRV
    ctx->PSSetShaderResources(0, 1, &srv);

    ctx->Draw(6, 0);
    m_stats.drawCalls++;
}

} // namespace Rendering
