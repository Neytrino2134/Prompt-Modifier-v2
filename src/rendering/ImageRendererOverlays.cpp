#include "ImageRenderer.h"
#include "app/ThemePalette.h"
#include "NodeAppearance.h"
#include "app/GlassAppearance.h"
#include "canvas/NodeVisualGeometry.h"
#include <algorithm>

namespace Rendering {

void ImageRenderer::renderGlassOverlays(const std::vector<GlassOverlay> &overlays, float viewportWidth,
                                        float viewportHeight) {
    if (overlays.empty() || viewportWidth <= 0.0f || viewportHeight <= 0.0f)
        return;

    ID3D11DeviceContext *ctx = m_device->getContext();

    // Copy the completed scene, never sample the render target while writing into it.
    bool backdropReady = false;
    if (std::any_of(overlays.begin(), overlays.end(), [](const auto &o) { return o.blurRadius > 0.0f; })) {
        ComPtr<ID3D11Texture2D> backBuffer;
        if (SUCCEEDED(m_device->getSwapChain()->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf())))) {
            D3D11_TEXTURE2D_DESC desc{};
            backBuffer->GetDesc(&desc);
            D3D11_TEXTURE2D_DESC cached{};
            if (m_glassBackdrop)
                m_glassBackdrop->GetDesc(&cached);
            if (!m_glassBackdrop || cached.Width != desc.Width || cached.Height != desc.Height ||
                cached.Format != desc.Format) {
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
                    m_device->getDevice()->CreateShaderResourceView(m_glassBackdrop.Get(), nullptr,
                                                                    &m_glassBackdropView);
            }
            if (m_glassBackdropView && !m_glassBlurTargets[1]) {
                m_glassBackdrop->GetDesc(&desc);
                desc.Width = (desc.Width + 1) / 2;
                desc.Height = (desc.Height + 1) / 2;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
                for (int i = 0; i < 2; ++i) {
                    if (FAILED(m_device->getDevice()->CreateTexture2D(&desc, nullptr,
                                                                      &m_glassBlurTextures[i])) ||
                        FAILED(m_device->getDevice()->CreateShaderResourceView(
                            m_glassBlurTextures[i].Get(), nullptr, &m_glassBlurViews[i])) ||
                        FAILED(m_device->getDevice()->CreateRenderTargetView(
                            m_glassBlurTextures[i].Get(), nullptr, &m_glassBlurTargets[i])))
                        break;
                }
            }
            if (m_glassBackdropView && m_glassBlurTargets[0] && m_glassBlurTargets[1]) {
                ID3D11ShaderResourceView *none = nullptr;
                ctx->PSSetShaderResources(0, 1, &none);
                ctx->OMSetRenderTargets(0, nullptr, nullptr);
                ctx->CopyResource(m_glassBackdrop.Get(), backBuffer.Get());
                auto *target = m_device->getRenderTargetView();
                ctx->OMSetRenderTargets(1, &target, nullptr);
                backdropReady = true;
            }
        }
    }
    auto *backdrop = backdropReady ? m_glassBackdropView.Get() : nullptr;
    ctx->PSSetShaderResources(0, 1, &backdrop);
    if (!m_glassSampler) {
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        m_device->getDevice()->CreateSamplerState(&desc, &m_glassSampler);
    }
    auto *sampler = m_glassSampler.Get();
    ctx->PSSetSamplers(0, 1, &sampler);

    // Set dynamic vertex buffer & input layout
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer *vb = m_dynamicVertexBuffer.Get();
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

    ID3D11Buffer *screenCb = m_shaderManager->getScreenConstantBuffer();
    ID3D11Buffer *glassCb = m_shaderManager->getGlassConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &screenCb);
    ctx->PSSetConstantBuffers(0, 1, &screenCb);
    ctx->PSSetConstantBuffers(1, 1, &glassCb);

    for (const auto &overlay : overlays) {
        if (overlay.rect.width <= 0.0f || overlay.rect.height <= 0.0f)
            continue;

        Vertex2D vertices[6] = {
            {DirectX::XMFLOAT2(overlay.rect.left(), overlay.rect.top()), DirectX::XMFLOAT2(0.0f, 0.0f)},
            {DirectX::XMFLOAT2(overlay.rect.right(), overlay.rect.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
            {DirectX::XMFLOAT2(overlay.rect.left(), overlay.rect.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)},

            {DirectX::XMFLOAT2(overlay.rect.right(), overlay.rect.top()), DirectX::XMFLOAT2(1.0f, 0.0f)},
            {DirectX::XMFLOAT2(overlay.rect.right(), overlay.rect.bottom()), DirectX::XMFLOAT2(1.0f, 1.0f)},
            {DirectX::XMFLOAT2(overlay.rect.left(), overlay.rect.bottom()), DirectX::XMFLOAT2(0.0f, 1.0f)}};

        if (overlay.clipRect.width > 0 && overlay.clipRect.height > 0) {
            const auto &bounds = overlay.rect;
            const auto &clip = overlay.clipRect;
            for (auto &vertex : vertices) {
                vertex.position.x = std::clamp(vertex.position.x, clip.left(), clip.right());
                vertex.position.y = std::clamp(vertex.position.y, clip.top(), clip.bottom());
                vertex.uv.x = (vertex.position.x - bounds.left()) / bounds.width;
                vertex.uv.y = (vertex.position.y - bounds.top()) / bounds.height;
            }
        }

        D3D11_MAPPED_SUBRESOURCE mapped;
        if (SUCCEEDED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }

        GlassBuffer gb = {};
        gb.blurPadding.x = 1.f - overlay.opacity;
        gb.topColor = UI::Theme::gpu(overlay.topColor);
        gb.bottomColor = UI::Theme::gpu(overlay.bottomColor);
        gb.borderColor = UI::Theme::gpu(overlay.borderColor);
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
            Vertex2D blurVertices[6] = {{{l, t}, {0, 0}}, {{r, t}, {1, 0}}, {{l, b}, {0, 1}},
                                        {{r, t}, {1, 0}}, {{r, b}, {1, 1}}, {{l, b}, {0, 1}}};
            if (FAILED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                continue;
            memcpy(mapped.pData, blurVertices, sizeof(blurVertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
            D3D11_VIEWPORT blurViewport{
                0, 0, float((UINT(viewportWidth) + 1) / 2), float((UINT(viewportHeight) + 1) / 2), 0, 1};
            ctx->RSSetViewports(1, &blurViewport);
            ctx->PSSetShader(m_shaderManager->getBlurPS(), nullptr, 0);
            ctx->OMSetBlendState(nullptr, nullptr, 0xffffffff);
            for (int pass = 0; pass < 2; ++pass) {
                ID3D11ShaderResourceView *none = nullptr;
                ctx->PSSetShaderResources(0, 1, &none);
                auto *target = m_glassBlurTargets[pass].Get();
                ctx->OMSetRenderTargets(1, &target, nullptr);
                auto *source = pass == 0 ? m_glassBackdropView.Get() : m_glassBlurViews[0].Get();
                ctx->PSSetShaderResources(0, 1, &source);
                gb.blurDirection = pass == 0 ? DirectX::XMFLOAT2(1, 0) : DirectX::XMFLOAT2(0, 1);
                m_shaderManager->updateGlassBuffer(ctx, gb);
                ctx->Draw(6, 0);
                m_stats.drawCalls++;
            }
            ID3D11ShaderResourceView *none = nullptr;
            ctx->PSSetShaderResources(0, 1, &none);
            auto *target = m_device->getRenderTargetView();
            ctx->OMSetRenderTargets(1, &target, nullptr);
            D3D11_VIEWPORT fullViewport{0, 0, viewportWidth, viewportHeight, 0, 1};
            ctx->RSSetViewports(1, &fullViewport);
            auto *blurred = m_glassBlurViews[1].Get();
            ctx->PSSetShaderResources(0, 1, &blurred);
            ctx->OMSetBlendState(m_device->getAlphaBlendState(), nullptr, 0xffffffff);
            ctx->PSSetShader(m_shaderManager->getGlassPS(), nullptr, 0);
            if (FAILED(ctx->Map(m_dynamicVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                continue;
            memcpy(mapped.pData, vertices, sizeof(vertices));
            ctx->Unmap(m_dynamicVertexBuffer.Get(), 0);
        }
        m_shaderManager->updateGlassBuffer(ctx, gb);

        ctx->Draw(6, 0);
        m_stats.drawCalls++;
    }
    ID3D11ShaderResourceView *none = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
}

void ImageRenderer::renderNotifications(const std::vector<NotificationOverlay> &overlays, float width,
                                        float height, bool glass, float timeSeconds) {
    if (!m_initialized)
        return;
    std::vector<GlassOverlay> backgrounds;
    std::vector<std::string> active;
    for (const auto &overlay : overlays) {
        auto material = testPanelGlass(overlay.rect, 9.f * overlay.scale, timeSeconds);
        material.opacity = overlay.opacity;
        material.topSpecular = 0;
        material.shimmerStrength = glass && UI::GlassAppearance::shimmerEnabled ? .12f : 0;
        const auto border = UI::GlassAppearance::borderColor;
        material.borderColor = {float(border.redF()), float(border.greenF()), float(border.blueF()),
                                UI::GlassAppearance::borderEnabled ? .4f : 0.f};
        if (!glass) {
            material.blurRadius = 0;
            material.topColor = {28.f / 255, 40.f / 255, 58.f / 255, 1};
            material.bottomColor = {15.f / 255, 23.f / 255, 37.f / 255, 1};
        }
        backgrounds.push_back(material);
        active.push_back("notification-" + std::to_string(overlay.id));
    }
    for (auto it = m_notificationTextureVersions.begin(); it != m_notificationTextureVersions.end();) {
        if (std::find(active.begin(), active.end(), it->first) == active.end()) {
            m_textureManager->removeTexture(it->first);
            it = m_notificationTextureVersions.erase(it);
        } else
            ++it;
    }
    renderGlassOverlays(backgrounds, width, height);
    auto *ctx = m_device->getContext();
    ctx->VSSetShader(m_shaderManager->getScreenVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getOriginalImagePS(), nullptr, 0);
    auto *quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->PSSetConstantBuffers(1, 1, &quadCb);
    ctx->OMSetBlendState(m_device->getAlphaBlendState(), nullptr, 0xffffffff);
    for (size_t i = 0; i < overlays.size(); ++i) {
        const auto &overlay = overlays[i];
        const auto &key = active[i];
        if (m_notificationTextureVersions[key] != overlay.content.cacheKey() ||
            !m_textureManager->getTextureSRV(key)) {
            auto image = overlay.content.convertToFormat(QImage::Format_RGBA8888);
            m_textureManager->removeTexture(key);
            if (m_textureManager->createTextureRGBA(key, image.constBits(), image.width(), image.height()))
                m_notificationTextureVersions[key] = overlay.content.cacheKey();
        }
        auto *srv = m_textureManager->getTextureSRV(key);
        const auto &accent = overlay.accent;
        Canvas::Rect stripe{overlay.rect.x + 2 * overlay.scale, overlay.rect.y + 9 * overlay.scale,
                            2 * overlay.scale, overlay.rect.height - 18 * overlay.scale};
        drawQuad(stripe, m_textureManager->getWhiteSRV(), false, 0, {},
                 {float(accent.redF()), float(accent.greenF()), float(accent.blueF()), overlay.opacity}, 1);
        if (srv)
            drawQuad(overlay.rect, srv, false, 0, {}, {1, 1, 1, overlay.opacity}, 1);
    }
    ID3D11ShaderResourceView *none = nullptr;
    ctx->PSSetShaderResources(0, 1, &none);
}

} // namespace Rendering
