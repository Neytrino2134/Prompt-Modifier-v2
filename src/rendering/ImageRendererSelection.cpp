#include "ImageRenderer.h"
#include "app/ThemePalette.h"
#include "NodeAppearance.h"
#include "app/GlassAppearance.h"
#include "canvas/NodeVisualGeometry.h"
#include <algorithm>

namespace Rendering {

void ImageRenderer::renderMarquee(const Canvas::Rect &marquee, const Canvas::CanvasCamera &camera,
                                  float viewportWidth, float viewportHeight) {
    ID3D11DeviceContext *ctx = m_device->getContext();

    Canvas::Rect norm = marquee.normalized();
    if (norm.width <= 1.0f && norm.height <= 1.0f)
        return;

    // Set state
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer *vb = m_dynamicVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());

    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);

    ID3D11Buffer *camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer *quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    // Fill vertices
    Vertex2D vertices[6] = {{DirectX::XMFLOAT2(norm.left(), norm.top()), DirectX::XMFLOAT2(0.0f, 0.0f)},
                            {DirectX::XMFLOAT2(norm.right(), norm.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
                            {DirectX::XMFLOAT2(norm.left(), norm.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)},

                            {DirectX::XMFLOAT2(norm.right(), norm.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
                            {DirectX::XMFLOAT2(norm.right(), norm.bottom()), DirectX::XMFLOAT2(1.0f, 1.0f)},
                            {DirectX::XMFLOAT2(norm.left(), norm.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)}};

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, vertices, sizeof(vertices));
        ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
    }

    QuadBuffer qb = {};
    qb.borderColor = UI::Theme::gpu(DirectX::XMFLOAT4(0.3f, 0.7f, 1.0f, 0.9f));
    qb.fillColor = UI::Theme::gpu(DirectX::XMFLOAT4(0.2f, 0.5f, 0.9f, 0.2f)); // Semi-transparent blue fill
    qb.quadSize = DirectX::XMFLOAT2(norm.width, norm.height);
    // Constant ~1.5 screen pixels: the world-space width grows as the camera zooms out.
    qb.borderWidth = 1.5f / std::clamp(camera.getZoom(), 0.01f, 1.0f);
    qb.isSelected = 1.0f;

    m_shaderManager->updateQuadBuffer(ctx, qb);

    ID3D11ShaderResourceView *placeholder = m_textureManager->getPlaceholderSRV();
    ctx->PSSetShaderResources(0, 1, &placeholder);

    ctx->Draw(6, 0);
    m_stats.drawCalls++;
}

void ImageRenderer::renderGroupFrames(const HostedNodeFrame &hosted, float zoom) {
    ID3D11DeviceContext *ctx = m_device->getContext();
    beginQuadPass();
    ID3D11ShaderResourceView *whiteSrv = m_textureManager->getWhiteSRV();
    ctx->PSSetShaderResources(0, 1, &whiteSrv);
    auto draw = [&](const Canvas::Rect &r, const DirectX::XMFLOAT4 &fill, const DirectX::XMFLOAT4 &border,
                    float borderWidth, float radius) {
        Vertex2D vertices[6] = {{DirectX::XMFLOAT2(r.left(), r.top()), DirectX::XMFLOAT2(0.0f, 0.0f)},
                                {DirectX::XMFLOAT2(r.right(), r.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
                                {DirectX::XMFLOAT2(r.left(), r.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)},
                                {DirectX::XMFLOAT2(r.right(), r.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
                                {DirectX::XMFLOAT2(r.right(), r.bottom()), DirectX::XMFLOAT2(1.0f, 1.0f)},
                                {DirectX::XMFLOAT2(r.left(), r.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)}};
        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }
        QuadBuffer qb = {};
        qb.borderColor = UI::Theme::gpu(border);
        qb.fillColor = UI::Theme::gpu(fill);
        qb.quadSize = DirectX::XMFLOAT2(r.width, r.height);
        qb.borderWidth = borderWidth;
        qb.padding[0] = radius;
        qb.imageZoom = -3.0f; // filled rounded frame (PS_Main)
        m_shaderManager->updateQuadBuffer(ctx, qb);
        ctx->Draw(6, 0);
        m_stats.drawCalls++;
    };
    // Outlines stay at least ~1.2 screen pixels wide when zoomed out.
    const float border = std::max(2.0f, 1.2f / std::max(0.01f, zoom));
    const auto accent = UI::Theme::primary();
    for (const auto &frame : hosted.groupFrames) {
        const DirectX::XMFLOAT4 edge =
            frame.active ? DirectX::XMFLOAT4(float(accent.redF()), float(accent.greenF()), float(accent.blueF()), 1.0f)
                         : DirectX::XMFLOAT4(0.30f + 0.2f * float(accent.redF()), 0.42f + 0.2f * float(accent.greenF()),
                                             0.56f + 0.2f * float(accent.blueF()), 0.8f);
        // Dark blue frame tinted by the theme accent, matching the app panels.
        const auto tint = [&](float navy, float a) { return navy * 0.8f + a * 0.2f; };
        if (frame.tinted) {
            // The group's own colour: outline in full tone, header darkened, background a faint wash of it.
            const auto mix = [&](float dark, float c, float amount) { return dark * (1.f - amount) + c * amount; };
            const DirectX::XMFLOAT4 own(frame.r, frame.g, frame.b, frame.active ? 1.f : 0.9f);
            draw(frame.rect, {mix(0.08f, frame.r, 0.30f), mix(0.10f, frame.g, 0.30f), mix(0.14f, frame.b, 0.30f), 0.22f},
                 own, border, Canvas::NodeGroupLayout::radius);
            draw(Canvas::NodeGroupLayout::header(frame.rect),
                 {mix(0.06f, frame.r, 0.55f), mix(0.08f, frame.g, 0.55f), mix(0.11f, frame.b, 0.55f), 0.92f}, {0, 0, 0, 0},
                 0.0f, Canvas::NodeGroupLayout::radius - Canvas::NodeGroupLayout::headerInset);
            continue;
        }
        draw(frame.rect, {tint(0.10f, float(accent.redF())), tint(0.20f, float(accent.greenF())), tint(0.34f, float(accent.blueF())), 0.16f},
             edge, border, Canvas::NodeGroupLayout::radius);
        draw(Canvas::NodeGroupLayout::header(frame.rect),
             {tint(0.09f, float(accent.redF())), tint(0.17f, float(accent.greenF())), tint(0.28f, float(accent.blueF())), 0.85f}, {0, 0, 0, 0},
             0.0f, Canvas::NodeGroupLayout::radius - Canvas::NodeGroupLayout::headerInset);
    }
    drawSprites(hosted.groupLabels);
}

void ImageRenderer::renderSmartGuides(const std::vector<SmartGuide> &guides,
                                      const Canvas::CanvasCamera &camera, float viewportWidth,
                                      float viewportHeight) {
    if (guides.empty())
        return;

    ID3D11DeviceContext *ctx = m_device->getContext();
    float zoom = camera.getZoom();
    float halfThick = (1.5f / std::max(0.01f, zoom)) * 0.5f;

    // Set state
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer *vb = m_dynamicVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());

    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);

    ID3D11Buffer *camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer *quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    ID3D11ShaderResourceView *whiteSrv = m_textureManager->getWhiteSRV();
    ctx->PSSetShaderResources(0, 1, &whiteSrv);

    for (const auto &g : guides) {
        Canvas::Rect r;
        if (g.isVertical) {
            float yMin = std::min(g.start, g.end);
            float yMax = std::max(g.start, g.end);
            r = Canvas::Rect{g.position - halfThick, yMin, halfThick * 2.0f, std::max(1.0f, yMax - yMin)};
        } else {
            float xMin = std::min(g.start, g.end);
            float xMax = std::max(g.start, g.end);
            r = Canvas::Rect{xMin, g.position - halfThick, std::max(1.0f, xMax - xMin), halfThick * 2.0f};
        }

        Vertex2D vertices[6] = {{DirectX::XMFLOAT2(r.left(), r.top()), DirectX::XMFLOAT2(0.0f, 0.0f)},
                                {DirectX::XMFLOAT2(r.right(), r.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
                                {DirectX::XMFLOAT2(r.left(), r.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)},

                                {DirectX::XMFLOAT2(r.right(), r.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
                                {DirectX::XMFLOAT2(r.right(), r.bottom()), DirectX::XMFLOAT2(1.0f, 1.0f)},
                                {DirectX::XMFLOAT2(r.left(), r.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)}};

        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }

        QuadBuffer qb = {};
        qb.borderColor = UI::Theme::gpu(DirectX::XMFLOAT4(0.0f, 0.82f, 1.0f, 0.95f));
        qb.fillColor = UI::Theme::gpu(DirectX::XMFLOAT4(0.0f, 0.82f, 1.0f, 0.95f)); // Cyan guide line
        qb.quadSize = DirectX::XMFLOAT2(r.width, r.height);
        qb.borderWidth = 0.0f;
        qb.isSelected = 0.0f;

        m_shaderManager->updateQuadBuffer(ctx, qb);
        ctx->Draw(6, 0);
        m_stats.drawCalls++;
    }
}

} // namespace Rendering
