#include "debug/IdleCpuProfiler.h"
#include "ImageRenderer.h"
#include "app/ThemePalette.h"
#include "NodeAppearance.h"
#include "app/GlassAppearance.h"
#include "canvas/NodeVisualGeometry.h"
#include <algorithm>
#include "canvas/ImageEditorLayout.h"
#include "canvas/ImageOutputLayout.h"
#include "canvas/EditorCanvasPaging.h"
#include <QDateTime>
#include <QPainter>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>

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
            if (imgEntity->isTextFrame()) {
                // A text frame is a bordered rectangle whose pixels are painted from its string at the on-screen size.
                const auto &b = entity->getBounds();
                const float scale = std::clamp(std::round(m_nodeUiRenderer.viewScale() * 4.f) / 4.f, .5f, 3.f);
                const int pw = std::clamp(int(b.width * scale), 8, 4096), ph = std::clamp(int(b.height * scale), 8, 4096);
                const auto accent = UI::Theme::primary().rgba();
                // The frame keeps a steady on-screen thickness when zoomed out, like node outlines.
                const float zoomStep = std::clamp(std::round(m_nodeUiRenderer.viewScale() * 8.f) / 8.f, .05f, 1.f);
                const double border = 1.5 / zoomStep;
                const auto key = "textframe_" + std::to_string(imgEntity->getId()) + "_" +
                                 std::to_string(imgEntity->getTextRevision()) + "_" + std::to_string(pw) + "x" +
                                 std::to_string(ph) + "_" + std::to_string(accent) + "_" +
                                 std::to_string(Canvas::NodePresentation::simple()) + "_" + std::to_string(int(border * 10)) +
                                 "_r" + std::to_string(int(Canvas::NodeVisualGeometry::frameRadius));
                if (key != imgEntity->getTextureKey()) {
                    if (imgEntity->getTextureKey().rfind("textframe_", 0) == 0)
                        m_textureManager->removeTexture(imgEntity->getTextureKey());
                    QImage image(pw, ph, QImage::Format_ARGB32_Premultiplied);
                    image.fill(Qt::transparent);
                    QPainter p(&image);
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setRenderHint(QPainter::TextAntialiasing);
                    const double line = border * scale;
                    // Rounded like node cards (same corner radius setting).
                    const double radius = std::min<double>(Canvas::NodeVisualGeometry::frameRadius * scale,
                                                           std::min(pw, ph) * 0.5 - line);
                    p.setPen(QPen(UI::Theme::color(71, 85, 105, 255), line));
                    p.setBrush(UI::Theme::color(15, 23, 42, 255));
                    p.drawRoundedRect(QRectF(line / 2, line / 2, pw - line, ph - line), radius, radius);
                    const auto &style = imgEntity->textStyle();
                    QFont font("Segoe UI");
                    font.setPixelSize(std::max(1, int(std::lround(style.fontSize * scale))));
                    font.setBold(style.bold);
                    font.setItalic(style.italic);
                    const double pad = 12 * scale;
                    const auto text = QString::fromStdString(imgEntity->getText());
                    const bool editing = imgEntity->isTextEditing();
                    const bool placeholder = text.isEmpty() && !editing;
                    // The same text layout serves viewing and in-place editing: while editing, the caret and the
                    // selection are drawn right into the frame (no editor widget on top of it).
                    QTextDocument doc;
                    doc.setDocumentMargin(0);
                    doc.setDefaultFont(font);
                    QTextOption option;
                    option.setAlignment(style.align == 1 ? Qt::AlignHCenter : style.align == 2 ? Qt::AlignRight : Qt::AlignLeft);
                    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
                    doc.setDefaultTextOption(option);
                    doc.setTextWidth(std::max(1.0, pw - 2 * pad));
                    doc.setPlainText(placeholder ? QStringLiteral("Двойной клик — ввести текст") : text);
                    QAbstractTextDocumentLayout::PaintContext context;
                    context.palette.setColor(QPalette::Text, placeholder ? UI::Theme::color(100, 116, 139)
                                                                         : QColor(QString::fromStdString(style.color)));
                    if (editing) {
                        const int length = int(text.size());
                        const int caret = std::clamp(imgEntity->editCaret(), 0, length);
                        const int anchor = std::clamp(imgEntity->editAnchor(), 0, length);
                        if (anchor != caret) {
                            QAbstractTextDocumentLayout::Selection selection;
                            selection.cursor = QTextCursor(&doc);
                            selection.cursor.setPosition(anchor);
                            selection.cursor.setPosition(caret, QTextCursor::KeepAnchor);
                            selection.format.setBackground(QColor(14, 165, 233, 150));
                            selection.format.setForeground(QColor(255, 255, 255));
                            context.selections.append(selection);
                        }
                    }
                    p.save();
                    p.setClipRect(QRectF(line, line, pw - 2 * line, ph - 2 * line));
                    p.translate(pad, pad);
                    doc.documentLayout()->draw(&p, context);
                    if (editing && imgEntity->editCaret() >= 0) {
                        // A wider caret than the 1 px default, so it stays visible at any zoom.
                        const auto block = doc.findBlock(std::clamp(imgEntity->editCaret(), 0, int(text.size())));
                        if (const auto *layout = block.layout()) {
                            const int inBlock = std::clamp(imgEntity->editCaret(), 0, int(text.size())) - block.position();
                            const auto textLine = layout->lineForTextPosition(inBlock);
                            if (textLine.isValid()) {
                                const double x = textLine.cursorToX(inBlock) + layout->position().x();
                                const double y = textLine.y() + layout->position().y();
                                p.fillRect(QRectF(x - .5 * scale, y, std::max(1.5, 1.5 * scale), textLine.height()),
                                           QColor(QString::fromStdString(style.color)));
                            }
                        }
                    }
                    p.restore();
                    p.end();
                    const auto rgba = image.convertToFormat(QImage::Format_RGBA8888);
                    m_textureManager->createTextureRGBA(key, rgba.constBits(), uint32_t(pw), uint32_t(ph), false, false);
                    imgEntity->setTextureKey(key);
                }
                auto *textSrv = m_textureManager->getTextureSRV(key);
                if (!textSrv)
                    textSrv = m_textureManager->getPlaceholderSRV();
                drawQuad(entity->getBounds(), textSrv, false, 0.f, {0, 0, 0, 0}, {1.0f, 1.0f, 1.0f, 1.0f});
                if (entity->isSelected()) {
                    // Rounded selection outline, drawn like a node's.
                    const float borderWidth = 1.8f / zoomStep, expansion = (borderWidth - 1.8f) * .5f;
                    auto outline = b;
                    outline.x -= expansion;
                    outline.y -= expansion;
                    outline.width += 2 * expansion;
                    outline.height += 2 * expansion;
                    drawQuad(outline, m_textureManager->getWhiteSRV(), true, borderWidth,
                             DirectX::XMFLOAT4(0, 210.f / 255, 1, 1), {0, 0, 0, 0}, -1.f);
                }
                continue;
            }
            ID3D11ShaderResourceView *srv = m_textureManager->getTextureSRV(imgEntity->getTextureKey());
            // File images pick a preview LOD from their on-screen size: sharp when large, cheap when zoomed out.
            const auto &filePath = imgEntity->getFilePath();
            if (!filePath.empty() && !imgEntity->hasInlinePixelData() && filePath.rfind("benchmark_tex_", 0) != 0) {
                const auto &b = entity->getBounds();
                const float pixels = std::max(b.width, b.height) * m_nodeUiRenderer.viewScale();
                int lod = 128;
                while (lod < std::min(2048.f, pixels))
                    lod *= 2;
                const auto wanted = filePath + "_lod_" + std::to_string(lod);
                if (auto *sharp = m_textureManager->getTextureSRV(wanted))
                    srv = sharp;
                else
                    m_nodeUiRenderer.requestPreview(filePath, wanted, lod);
            }
            if (!srv) {
                srv = m_textureManager->getPlaceholderSRV();
            }

            drawQuad(entity->getBounds(), srv, entity->isSelected(),
                     3.0f / std::clamp(m_nodeUiRenderer.viewScale(), .05f, 1.f), {0.25f, 0.65f, 1.0f, 1.0f},
                     {1.0f, 1.0f, 1.0f, 1.0f});
        } else {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (node && !node->isHosted()) {
                renderNode(node, entity->isSelected(), camera.getZoom(), textController);
                renderNodePorts(node, hoveredNodeId, hoveredPortId);
            }
        }
    }
}

void ImageRenderer::renderNode(const std::shared_ptr<Canvas::NodeEntity> &node, bool isSelected, float zoom,
                               const Canvas::CanvasTextController *textController, float frameWidth) {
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
    // Animate a tiny cached sprite without re-rasterizing/uploading the editor card.
    if((node->getKind()==Canvas::NodeKind::ImageEditor||node->getKind()==Canvas::NodeKind::ImageOutput) && node->isGenerating() &&
       !node->isCollapsed() && !Canvas::NodePresentation::simple()) {
        constexpr int kPhases=144; // 1.2 s per turn, one sprite every ~8 ms
        const int phase=int((QDateTime::currentMSecsSinceEpoch()%1200)*kPhases/1200);
        const auto color=UI::Theme::primary();
        const std::string key="editor_spinner_"+std::to_string(color.rgba())+"_"+std::to_string(phase);
        auto* spinner=m_textureManager->getTextureSRV(key);
        if(!spinner) {
            QImage image(80,80,QImage::Format_RGBA8888);image.fill(Qt::transparent);
            QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(color,6,Qt::SolidLine,Qt::RoundCap));
            painter.drawArc(QRectF(4,4,72,72),-phase*360*16/kPhases,250*16);painter.end();
            spinner=m_textureManager->createTextureRGBA(key,image.constBits(),80,80,false);
        }
        const auto& b=node->getBounds();
        if(node->getKind()==Canvas::NodeKind::ImageOutput) {
            const auto area=Canvas::ImageOutputLayout(*node).imageRect();
            const float radius=float(std::min(18.,std::min(area.width(),area.height())*.15));
            const float size=radius*2*80/72;
            if(spinner)drawQuad({b.x+float(area.center().x())-size/2,b.y+float(area.center().y())-size/2,size,size},spinner,false,0,{}, {1,1,1,1});
        } else {
        const Canvas::ImageEditorLayout layout(*node);
        for(int slot=0;slot<layout.galleryColumns(true)*layout.galleryRows(true);++slot) {
            const int frame = Canvas::EditorCanvasPaging::index(*node, true, slot);
            if (frame >= Canvas::EditorCanvasPaging::outputCount(*node)) break;
            const auto state = node->getProperty("frame_status_" + std::to_string(frame), "");
            if (state == "done" || state == "failed" || state == "cancelled") continue;
            const auto card=layout.outputCard(slot);
            const float radius=float(std::min(18.,std::min(card.width(),card.height())*.15));
            const float size=radius*2*80/72;
            if(spinner)drawQuad({b.x+float(card.center().x())-size/2,b.y+float(card.center().y())-size/2,size,size},
                               spinner,false,0,{}, {1,1,1,1});
        }
        }
    }
    if (isSelected || node->isCutTarget() || (NodeAppearance::glowEnabled && node->isHovered()) || frameWidth > 0.f) {
        const DirectX::XMFLOAT4 color = node->isCutTarget()
                                            ? DirectX::XMFLOAT4(145.f / 255, 30.f / 255, 48.f / 255, 1)
                                        : isSelected
                                            ? DirectX::XMFLOAT4(0, 210.f / 255, 1, 1)
                                            : DirectX::XMFLOAT4(70.f / 255, 85.f / 255, 110.f / 255, 1);
        const float baseWidth=frameWidth>0.f?frameWidth:(isSelected||node->isCutTarget())?1.8f:1.3f;
        const float borderWidth=baseWidth/std::clamp(zoom,.01f,1.f);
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
        if (node->isPortHidden(port)) continue;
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
        if (node->isPortHidden(port)) continue;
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


