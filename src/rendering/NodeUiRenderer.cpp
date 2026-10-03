#include "NodeUiRenderer.h"
#include "app/Application.h"
#include <QPainter>
#include <QPainterPath>
#include <QFont>
#include <QColor>
#include <QFile>
#include <sstream>

namespace Rendering {

NodeUiRenderer::NodeUiRenderer() = default;

void NodeUiRenderer::invalidateNode(Canvas::EntityId id) {
    m_nodeVersions[id]++;
}

void NodeUiRenderer::clearCache() {
    m_nodeVersions.clear();
}

static size_t computeContentHash(const Canvas::NodeEntity& node) {
    std::string s = std::to_string(node.getVersion()) + ":" +
                    (node.isCollapsed() ? "C1" : "C0") + ":" +
                    (node.isPinned() ? "P1" : "P0") + ":" +
                    (node.isResizeGripHovered() ? "GH1" : "GH0") + ":" +
                    (node.isTextEditing() ? "E1" : "E0") + ":" +
                    (node.isAutoDownload() ? "AD1" : "AD0") + ":" +
                    (node.isBatchApiMode() ? "BM1" : "BM0") + ":" +
                    (node.isGenerating() ? "G1" : "G0") + ":" +
                    "HB" + std::to_string(node.getHoveredHeaderButton()) + ":" +
                    node.getTitle() + ":" + node.getSubtitle() + ":" + node.getContentText() + ":" +
                    node.getImagePathA() + ":" + node.getImagePathB() + ":" + node.getOutputImagePath() + ":" +
                    node.getAspectRatio() + ":" + node.getResolution() + ":" + node.getModel();
    for (const auto& [k, v] : node.getProperties()) {
        s += ";" + k + "=" + v;
    }
    for (const auto& p : node.getInputPorts()) {
        s += ";" + p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0");
    }
    for (const auto& p : node.getOutputPorts()) {
        s += ";" + p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0");
    }
    return std::hash<std::string>{}(s);
}

ID3D11ShaderResourceView* NodeUiRenderer::getNodeTexture(
    const std::shared_ptr<Canvas::NodeEntity>& node,
    TextureManager* textureManager,
    bool isSelected,
    bool isHovered
) {
    if (!node || !textureManager) return nullptr;

    size_t contentHash = computeContentHash(*node);
    int w = static_cast<int>(std::max(32.0f, node->getBounds().width));
    int h = static_cast<int>(std::max(32.0f, node->getBounds().height));

    std::string texKey = "node_tex_" + std::to_string(node->getId()) + "_" +
                         std::to_string(w) + "x" + std::to_string(h) + "_" +
                         (isSelected ? "1" : "0") + "_" + (isHovered ? "1" : "0") + "_" +
                         std::to_string(contentHash);

    ID3D11ShaderResourceView* srv = textureManager->getTextureSRV(texKey);
    if (srv) {
        return srv;
    }

    // Render node card to QImage
    QImage img = renderNodeImage(*node, isSelected, isHovered);
    if (img.isNull()) return textureManager->getPlaceholderSRV();

    return textureManager->createTextureRGBA(
        texKey,
        img.constBits(),
        img.width(),
        img.height(),
        false
    );
}

static QFont makeNodeFont(float pointSize, QFont::Weight weight = QFont::Normal) {
    return App::Application::getMainFont(pointSize, weight);
}

static QString getModelDisplayName(const std::string& modelId) {
    if (modelId == "imagen-4.0-generate-001") return "Imagen 4.0 (Quality)";
    if (modelId == "imagen-4.0-ultra-generate-preview-06-06") return "Imagen 4.0 Ultra (Preview)";
    if (modelId == "imagen-3.0-generate-002" || modelId == "imagen-3") return "Imagen 3.0";
    if (modelId == "gemini-3-pro-image-preview") return "Gemini 3.0 Pro Image (Nano Banana Pro)";
    if (modelId == "gemini-3.1-flash-image") return "Gemini 3.1 Flash Image (Nano Banana 2)";
    if (modelId == "gemini-3.1-flash-image-preview") return "Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)";
    if (modelId == "gemini-2.5-flash-image") return "Gemini 2.5 Flash Image (Nano Banana)";
    if (modelId == "gpt-image-2.5-flare") return "GPT-Image-2.5 Flare (Fast / Primary)";
    if (modelId == "gpt-image-2.5-sunburst") return "GPT-Image-2.5 Sunburst (High Precision / Edits)";
    if (modelId == "gpt-image-2") return "GPT-Image-2 (OpenAI)";
    if (modelId == "dall-e-3") return "DALL·E 3 (OpenAI - Natural/HD)";
    if (modelId == "dall-e-2") return "DALL·E 2 (OpenAI - Fast)";
    if (modelId.empty()) return "Gemini 2.5 Flash Image (Nano Banana)";
    return QString::fromStdString(modelId);
}

static void drawHeaderIcon(QPainter& p, float cx, float cy, int iconIdx, const QColor& color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    switch (iconIdx) {
        case 0: { // Close ✕
            p.drawLine(QPointF(cx - 2.8, cy - 2.8), QPointF(cx + 2.8, cy + 2.8));
            p.drawLine(QPointF(cx + 2.8, cy - 2.8), QPointF(cx - 2.8, cy + 2.8));
            break;
        }
        case 1: { // Detach / Popout ↗
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 2.0, 5.8, 5.8), 0.8, 0.8);
            p.drawLine(QPointF(cx + 0.2, cy - 3.8), QPointF(cx + 3.8, cy - 3.8));
            p.drawLine(QPointF(cx + 3.8, cy - 3.8), QPointF(cx + 3.8, cy - 0.2));
            p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx + 3.8, cy - 3.8));
            break;
        }
        case 2: { // Cut Connections ✂ (Crossing lines)
            p.drawLine(QPointF(cx - 3.2, cy - 3.2), QPointF(cx + 3.2, cy + 3.2));
            p.drawLine(QPointF(cx + 3.2, cy - 3.2), QPointF(cx - 3.2, cy + 3.2));
            p.drawEllipse(QPointF(cx - 2.8, cy + 2.8), 1.0, 1.0);
            p.drawEllipse(QPointF(cx + 2.8, cy + 2.8), 1.0, 1.0);
            break;
        }
        case 3: { // Duplicate Node 🔲
            p.drawRoundedRect(QRectF(cx - 3.2, cy - 3.2, 6.4, 6.4), 1.2, 1.2);
            break;
        }
        case 4: { // Duplicate with Content ➕ [+]
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 3.8, 7.6, 7.6), 1.2, 1.2);
            p.drawLine(QPointF(cx - 2.0, cy), QPointF(cx + 2.0, cy));
            p.drawLine(QPointF(cx, cy - 2.0), QPointF(cx, cy + 2.0));
            break;
        }
        case 5: { // Copy 📄
            p.drawRoundedRect(QRectF(cx - 3.6, cy - 2.0, 4.8, 5.6), 0.8, 0.8);
            p.drawRoundedRect(QRectF(cx - 1.2, cy - 3.6, 4.8, 5.6), 0.8, 0.8);
            break;
        }
        case 6: { // Paste 📋
            p.drawRoundedRect(QRectF(cx - 3.4, cy - 2.2, 6.8, 6.2), 0.8, 0.8);
            p.drawRoundedRect(QRectF(cx - 1.6, cy - 3.8, 3.2, 1.6), 0.4, 0.4);
            p.drawLine(QPointF(cx - 1.2, cy + 0.8), QPointF(cx + 0.0, cy + 2.0));
            p.drawLine(QPointF(cx + 0.0, cy + 2.0), QPointF(cx + 2.0, cy - 0.4));
            break;
        }
        case 7: { // Clear / Trash 🗑
            p.drawLine(QPointF(cx - 3.4, cy - 2.5), QPointF(cx + 3.4, cy - 2.5));
            p.drawLine(QPointF(cx - 1.2, cy - 3.8), QPointF(cx + 1.2, cy - 3.8));
            p.drawRoundedRect(QRectF(cx - 2.5, cy - 2.5, 5.0, 6.2), 0.8, 0.8);
            p.drawLine(QPointF(cx - 0.8, cy - 0.8), QPointF(cx - 0.8, cy + 2.5));
            p.drawLine(QPointF(cx + 0.8, cy - 0.8), QPointF(cx + 0.8, cy + 2.5));
            break;
        }
        case 8: { // Rename ✏
            p.drawLine(QPointF(cx - 2.8, cy + 2.8), QPointF(cx - 0.8, cy + 2.8));
            p.drawLine(QPointF(cx - 2.8, cy + 2.8), QPointF(cx - 2.8, cy + 0.8));
            p.drawLine(QPointF(cx - 2.8, cy + 2.8), QPointF(cx + 2.0, cy - 2.0));
            p.drawLine(QPointF(cx + 2.0, cy - 2.0), QPointF(cx + 3.2, cy - 0.8));
            p.drawLine(QPointF(cx + 3.2, cy - 0.8), QPointF(cx - 0.8, cy + 3.2));
            break;
        }
        case 9: { // Help ?
            p.drawEllipse(QPointF(cx, cy), 3.8, 3.8);
            p.setFont(makeNodeFont(5.5f, QFont::Bold));
            p.setPen(color);
            p.drawText(QRectF(cx - 3.5, cy - 4.5, 7.0, 9.0), Qt::AlignCenter, "?");
            break;
        }
    }
    p.restore();
}

static void drawImageActionBar(QPainter& p, const QRectF& imgContainer, int hoveredBtn) {
    float pillW = 76.0f;
    float pillH = 26.0f;
    float pillX = imgContainer.right() - pillW - 6.0f;
    float pillY = imgContainer.top() + 6.0f;
    QRectF pillRect(pillX, pillY, pillW, pillH);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Dark slate background with subtle border matching the UI screenshot
    p.setPen(QPen(QColor(51, 65, 85, 200), 1.0));
    p.setBrush(QColor(15, 23, 42, 235));
    p.drawRoundedRect(pillRect, 6.0, 6.0);

    // 3 Buttons inside the pill:
    // Btn 0: Download (x: pillX + 4)
    // Btn 1: Copy (x: pillX + 27)
    // Btn 2: Close/Clear (x: pillX + 50)
    float btnW = 22.0f;
    float btnH = 20.0f;
    float btnY = pillY + 3.0f;

    for (int i = 0; i < 3; ++i) {
        float btnX = pillX + 4.0f + (i * 23.0f);
        QRectF btnRect(btnX, btnY, btnW, btnH);
        bool isHovered = (hoveredBtn == i);

        if (isHovered) {
            p.setPen(Qt::NoPen);
            p.setBrush(i == 2 ? QColor(239, 68, 68, 80) : QColor(56, 189, 248, 70));
            p.drawRoundedRect(btnRect, 4.0, 4.0);
        }

        QColor iconCol = isHovered ? (i == 2 ? QColor(248, 113, 113) : QColor(255, 255, 255)) : QColor(148, 163, 184);
        p.setPen(QPen(iconCol, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        float cx = btnRect.center().x();
        float cy = btnRect.center().y();

        if (i == 0) {
            // Download: arrow pointing down into tray
            p.drawLine(QPointF(cx, cy - 4.2), QPointF(cx, cy + 1.8));
            p.drawLine(QPointF(cx - 2.5, cy - 0.7), QPointF(cx, cy + 1.8));
            p.drawLine(QPointF(cx + 2.5, cy - 0.7), QPointF(cx, cy + 1.8));
            // Tray
            p.drawLine(QPointF(cx - 4.0, cy + 2.0), QPointF(cx - 4.0, cy + 4.5));
            p.drawLine(QPointF(cx - 4.0, cy + 4.5), QPointF(cx + 4.0, cy + 4.5));
            p.drawLine(QPointF(cx + 4.0, cy + 4.5), QPointF(cx + 4.0, cy + 2.0));
        } else if (i == 1) {
            // Copy: two overlapping rounded rectangles
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 2.0, 5.2, 5.6), 1.0, 1.0);
            p.drawRoundedRect(QRectF(cx - 1.4, cy - 4.0, 5.2, 5.6), 1.0, 1.0);
        } else if (i == 2) {
            // Close / Clear: cross ✕
            p.drawLine(QPointF(cx - 2.8, cy - 2.8), QPointF(cx + 2.8, cy + 2.8));
            p.drawLine(QPointF(cx + 2.8, cy - 2.8), QPointF(cx - 2.8, cy + 2.8));
        }
    }

    p.restore();
}

QImage NodeUiRenderer::renderNodeImage(const Canvas::NodeEntity& node, bool isSelected, bool isHovered) {
    // 4.0x supersampling for high-DPI retina rendering with Direct3D GPU mipmaps - razor sharp at 300% zoom
    const float scale = 4.0f;
    int w = static_cast<int>(std::max(32.0f, node.getBounds().width) * scale);
    int h = static_cast<int>(std::max(32.0f, node.getBounds().height) * scale);

    QImage img(w, h, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);

    float nw = node.getBounds().width;
    float nh = node.getBounds().height;
    float cornerRadius = (node.getKind() == Canvas::NodeKind::RerouteDot) ? 16.0f : 8.0f;

    QRectF nodeRect(2.0, 2.0, nw - 4.0, nh - 4.0);
    QPainterPath bodyPath;
    bodyPath.addRoundedRect(nodeRect, cornerRadius, cornerRadius);

    if (node.getKind() == Canvas::NodeKind::RerouteDot) {
        if (isSelected) {
            p.setPen(QPen(QColor(0, 210, 255, 240), 2.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(nodeRect);
        }
        p.setPen(QPen(isSelected ? QColor(0, 210, 255) : (isHovered ? QColor(70, 85, 110) : QColor(43, 53, 72)), 1.5));
        p.setBrush(QColor(21, 28, 40));
        p.drawEllipse(nodeRect);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 210, 255));
        p.drawEllipse(QPointF(nw * 0.5f, nh * 0.5f), 5.5, 5.5);
        return img;
    }

    // Clip all internal contents to bodyPath to guarantee zero corner burrs or pixel offsets
    p.save();
    p.setClipPath(bodyPath);

    // 1. Fill entire body background
    p.fillRect(QRectF(0, 0, nw, nh), QColor(21, 28, 40));

    // 2. Fill Header Banner (Unified Grey/Dark Slate)
    float hdrH = node.getHeaderHeight();
    QRectF hdrRect(0, 0, nw, hdrH);
    p.fillRect(hdrRect, QColor(36, 46, 62));

    // Subtle bottom border on header
    p.setPen(QPen(QColor(25, 33, 46), 1.0));
    p.drawLine(QPointF(0, hdrH), QPointF(nw, hdrH));

    int hoveredBtn = node.getHoveredHeaderButton();
    float cy = hdrH * 0.5f;

    // Left Header Controls (with 12px safe margin from the left corner):
    // Collapse Chevron (at cx = 21.0, cy = hdrH * 0.5)
    float chevCx = 21.0f;
    bool isChevronHovered = (hoveredBtn == 10);
    if (isChevronHovered) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 24));
        p.drawRoundedRect(QRectF(chevCx - 7.5f, cy - 7.5f, 15.0f, 15.0f), 3.0, 3.0);
    }
    QColor chevCol = isChevronHovered ? QColor(241, 245, 249) : QColor(148, 163, 184);
    p.setPen(QPen(chevCol, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (node.isCollapsed()) {
        p.drawLine(QPointF(chevCx - 2.5, cy - 2.5), QPointF(chevCx, cy + 1.5));
        p.drawLine(QPointF(chevCx, cy + 1.5), QPointF(chevCx + 2.5, cy - 2.5));
    } else {
        p.drawLine(QPointF(chevCx - 2.5, cy + 1.5), QPointF(chevCx, cy - 2.5));
        p.drawLine(QPointF(chevCx, cy - 2.5), QPointF(chevCx + 2.5, cy + 1.5));
    }

    // Pin Icon (at cx = 43.0, cy = hdrH * 0.5)
    float pinCx = 43.0f;
    bool isPinHovered = (hoveredBtn == 11);
    if (isPinHovered) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 24));
        p.drawRoundedRect(QRectF(pinCx - 7.5f, cy - 7.5f, 15.0f, 15.0f), 3.0, 3.0);
    }
    QColor pinCol = node.isPinned() ? QColor(56, 189, 248) : (isPinHovered ? QColor(241, 245, 249) : QColor(148, 163, 184));
    p.setPen(QPen(pinCol, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(pinCx - 3.0, cy - 3.5), QPointF(pinCx + 3.0, cy - 3.5));
    p.drawLine(QPointF(pinCx - 2.0, cy - 3.5), QPointF(pinCx - 2.0, cy));
    p.drawLine(QPointF(pinCx + 2.0, cy - 3.5), QPointF(pinCx + 2.0, cy));
    p.drawLine(QPointF(pinCx - 4.0, cy), QPointF(pinCx + 4.0, cy));
    p.drawLine(QPointF(pinCx, cy), QPointF(pinCx, cy + 4.0));

    // Right Header Action Buttons (10 Buttons spaced with 20px pitch, leaving 14px safe margin from the right corner)
    float rightMargin = 22.0f;
    for (int i = 0; i < 10; ++i) {
        float btnCx = nw - rightMargin - (i * 20.0f);
        float btnCy = cy;
        bool isBtnHovered = (hoveredBtn == i);
        if (isBtnHovered) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 24));
            p.drawRoundedRect(QRectF(btnCx - 7.5f, btnCy - 7.5f, 15.0f, 15.0f), 3.0, 3.0);
        }
        QColor btnCol = isBtnHovered ? QColor(241, 245, 249) : QColor(148, 163, 184);
        if (i == 0 && isBtnHovered) {
            btnCol = QColor(248, 113, 113); // Light red highlight on close hover
        }
        drawHeaderIcon(p, btnCx, btnCy, i, btnCol);
    }

    // Title Text
    float titleX = pinCx + 18.0f;
    float titleW = std::max(40.0f, (nw - rightMargin - 9 * 20.0f - 14.0f) - titleX);
    p.setFont(makeNodeFont(9.5f, QFont::Bold));
    p.setPen(QColor(248, 250, 252));
    p.drawText(QRectF(titleX, 0, titleW, hdrH), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getTitle()));

    if (node.isCollapsed()) {
        p.restore();
        // Outer border
        if (isSelected) {
            p.setPen(QPen(QColor(0, 210, 255, 70), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(bodyPath);
            p.setPen(QPen(QColor(0, 210, 255, 255), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(bodyPath);
        } else {
            p.setPen(QPen(isHovered ? QColor(70, 85, 110) : QColor(43, 53, 72), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(bodyPath);
        }
        return img;
    }

    // 4. Content Area Layout
    float contentY = hdrH + 6.0f;
    float contentW = nw - 20.0f;
    float contentH = nh - hdrH - 16.0f;

    switch (node.getKind()) {
        case Canvas::NodeKind::TextInput: {
            // Library dropdown pill bar
            float libH = 26.0f;
            QRectF libRect(10, contentY, contentW, libH);
            p.setPen(QPen(QColor(47, 59, 82), 1.0));
            p.setBrush(QColor(29, 39, 56));
            p.drawRoundedRect(libRect, 4.0, 4.0);

            // Library icon (Book)
            p.setPen(QPen(QColor(56, 189, 248), 1.3));
            p.drawRoundedRect(QRectF(16, contentY + 7, 5, 11), 0.5, 0.5);
            p.drawRoundedRect(QRectF(22, contentY + 7, 5, 11), 0.5, 0.5);

            p.setFont(makeNodeFont(8.5f, QFont::DemiBold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(QRectF(32, contentY, 60, libH), Qt::AlignVCenter | Qt::AlignLeft, "Library");

            // Chevron down
            p.setPen(QPen(QColor(148, 163, 184), 1.2));
            p.drawLine(QPointF(96, contentY + 11), QPointF(99, contentY + 14));
            p.drawLine(QPointF(99, contentY + 14), QPointF(102, contentY + 11));

            // Right icons inside Library bar (+, ↺, 🎙)
            float rx = 10 + contentW - 14.0f;
            // Mic 🎙
            p.setPen(QPen(QColor(148, 163, 184), 1.2));
            p.drawRoundedRect(QRectF(rx - 4, contentY + 7, 4, 7), 1.5, 1.5);
            p.drawLine(QPointF(rx - 2, contentY + 15), QPointF(rx - 2, contentY + 18));
            p.drawLine(QPointF(rx - 4, contentY + 18), QPointF(rx, contentY + 18));

            // Refresh ↺
            rx -= 16.0f;
            p.drawArc(QRectF(rx - 4, contentY + 8, 8, 8), 45 * 16, 270 * 16);
            p.drawLine(QPointF(rx + 2, contentY + 8), QPointF(rx + 4, contentY + 10));

            // Plus +
            rx -= 16.0f;
            p.drawLine(QPointF(rx - 3, contentY + 13), QPointF(rx + 3, contentY + 13));
            p.drawLine(QPointF(rx, contentY + 10), QPointF(rx, contentY + 16));

            // Multiline Text Area Box
            float textY = contentY + libH + 6.0f;
            float textH = contentH - libH - 8.0f;
            QRectF textContainer(10, textY, contentW, textH);
            p.setPen(node.isTextEditing() ? Qt::NoPen : QPen(QColor(30, 41, 59), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(textContainer, 5.0, 5.0);

            // Text Content (suppressed while interactive inline editor is active to avoid ghosting/echo)
            if (!node.isTextEditing()) {
                p.setFont(makeNodeFont(9.5f, QFont::Normal));
                QString txt = QString::fromStdString(node.getContentText());
                if (txt.isEmpty()) {
                    p.setPen(QColor(100, 116, 139));
                    txt = "Type your notes here...";
                } else {
                    p.setPen(QColor(248, 250, 252));
                }
                p.drawText(textContainer.adjusted(8, 8, -8, -8), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, txt);
            }
            break;
        }

        case Canvas::NodeKind::ImageInput: {
            int curMode = node.getImageInputMode();
            int rows = node.getGridRows();
            int cols = node.getGridCols();
            int totalAssets = (curMode == 3) ? (rows * cols + (node.isIncludeOriginal() ? 1 : 0)) : ((curMode == 4) ? (int)node.getBatchFiles().size() : 1);

            // 1. Top Mode Tabs
            float tabsY = contentY;
            float tabsH = 26.0f;
            struct ModeTab { int id; QString label; float width; };
            std::vector<ModeTab> modeTabs = {
                { 0, "Обычный", 62.0f },
                { 1, "✂️ Single Crop", 90.0f },
                { 2, "⬚ Multiple Frames", 108.0f },
                { 3, "■ Multiple Grid", 94.0f },
                { 4, "📦 Batch", 64.0f }
            };

            float tabCurX = 10.0f;
            for (const auto& tab : modeTabs) {
                QRectF tabRect(tabCurX, tabsY, tab.width, tabsH);
                bool isActive = (curMode == tab.id);
                if (isActive) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(14, 165, 233));
                    p.drawRoundedRect(tabRect, 4.0, 4.0);
                    p.setPen(QColor(255, 255, 255));
                    p.setFont(makeNodeFont(7.5f, QFont::Bold));
                } else {
                    p.setPen(QPen(QColor(43, 58, 80), 1.0));
                    p.setBrush(QColor(19, 27, 41));
                    p.drawRoundedRect(tabRect, 4.0, 4.0);
                    p.setPen(QColor(148, 163, 184));
                    p.setFont(makeNodeFont(7.5f, QFont::Normal));
                }
                p.drawText(tabRect, Qt::AlignCenter, tab.label);
                tabCurX += tab.width + 4.0f;
            }

            // Right assets pack badge
            QString packBadge = QString("%1 assets pack").arg(totalAssets);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(10, tabsY, contentW, tabsH), Qt::AlignRight | Qt::AlignVCenter, packBadge);

            // 2. Mode Control Toolstrip
            float ctrlY = tabsY + tabsH + 6.0f;
            float ctrlH = 0.0f;

            if (curMode == 3) {
                // Multiple Grid Controls
                ctrlH = 78.0f;
                QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
                p.setPen(QPen(QColor(30, 41, 59), 1.0));
                p.setBrush(QColor(15, 23, 42, 180));
                p.drawRoundedRect(ctrlBox, 5.0, 5.0);

                // Row 1: Steppers
                float row1Y = ctrlY + 5.0f;
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(QColor(0, 210, 255));
                p.drawText(QRectF(16, row1Y, 70, 20), Qt::AlignVCenter | Qt::AlignLeft, "Строки (Y):");

                // Rows [-] N [+]
                QRectF rMinus(88, row1Y + 1, 18, 18);
                QRectF rVal(108, row1Y + 1, 20, 18);
                QRectF rPlus(130, row1Y + 1, 18, 18);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(rMinus, 3.0, 3.0);
                p.drawRoundedRect(rVal, 3.0, 3.0);
                p.drawRoundedRect(rPlus, 3.0, 3.0);
                p.setPen(QColor(241, 245, 249));
                p.drawText(rMinus, Qt::AlignCenter, "-");
                p.drawText(rVal, Qt::AlignCenter, QString::number(rows));
                p.drawText(rPlus, Qt::AlignCenter, "+");

                p.setPen(QColor(0, 210, 255));
                p.drawText(QRectF(160, row1Y, 75, 20), Qt::AlignVCenter | Qt::AlignLeft, "Столбцы (X):");

                // Cols [-] N [+]
                QRectF cMinus(238, row1Y + 1, 18, 18);
                QRectF cVal(258, row1Y + 1, 20, 18);
                QRectF cPlus(280, row1Y + 1, 18, 18);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(cMinus, 3.0, 3.0);
                p.drawRoundedRect(cVal, 3.0, 3.0);
                p.drawRoundedRect(cPlus, 3.0, 3.0);
                p.setPen(QColor(241, 245, 249));
                p.drawText(cMinus, Qt::AlignCenter, "-");
                p.drawText(cVal, Qt::AlignCenter, QString::number(cols));
                p.drawText(cPlus, Qt::AlignCenter, "+");

                // Row 2: Grid Presets
                float row2Y = ctrlY + 28.0f;
                struct PresetItem { int r; int c; QString label; float w; };
                std::vector<PresetItem> presets = {
                    {1, 2, "1×2", 28.0f}, {1, 3, "1×3", 28.0f}, {2, 1, "2×1", 28.0f}, {2, 2, "2×2", 28.0f},
                    {3, 3, "3×3", 28.0f}, {3, 4, "3×4", 28.0f}, {4, 3, "4×3", 28.0f}, {4, 4, "4×4", 28.0f},
                    {4, 5, "4×5", 28.0f}, {5, 4, "5×4", 28.0f}, {5, 5, "5×5", 28.0f}, {0, 0, "Сброс границ", 76.0f}
                };
                float px = 16.0f;
                for (const auto& pr : presets) {
                    QRectF pRect(px, row2Y, pr.w, 18);
                    bool isCur = (pr.r == rows && pr.c == cols);
                    if (pr.r == 0) isCur = false; // Reset button
                    if (isCur) {
                        p.setPen(QPen(QColor(0, 210, 255), 1.2));
                        p.setBrush(QColor(14, 116, 144));
                        p.drawRoundedRect(pRect, 3.0, 3.0);
                        p.setPen(QColor(255, 255, 255));
                        p.setFont(makeNodeFont(6.8f, QFont::Bold));
                    } else {
                        p.setPen(QPen(QColor(51, 65, 85), 1.0));
                        p.setBrush(QColor(23, 33, 49));
                        p.drawRoundedRect(pRect, 3.0, 3.0);
                        p.setPen(QColor(148, 163, 184));
                        p.setFont(makeNodeFont(6.8f, QFont::Normal));
                    }
                    p.drawText(pRect, Qt::AlignCenter, pr.label);
                    px += pr.w + 3.0f;
                }

                // Row 3: Checkboxes
                float row3Y = ctrlY + 52.0f;
                // Checkbox 1: Border thickness
                bool bThick = node.isBorderThicknessEnabled();
                QRectF cb1(16, row3Y + 3, 12, 12);
                p.setPen(QPen(QColor(71, 85, 105), 1.0));
                p.setBrush(bThick ? QColor(14, 165, 233) : QColor(30, 41, 59));
                p.drawRoundedRect(cb1, 2.0, 2.0);
                if (bThick) {
                    p.setPen(QPen(QColor(255, 255, 255), 1.5));
                    p.drawLine(QPointF(18, row3Y + 9), QPointF(21, row3Y + 12));
                    p.drawLine(QPointF(21, row3Y + 12), QPointF(26, row3Y + 6));
                }
                p.setFont(makeNodeFont(7.2f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
                p.drawText(QRectF(32, row3Y, 110, 18), Qt::AlignVCenter | Qt::AlignLeft, "Толщина границы");

                // Checkbox 2: Editable dividers
                bool cDivs = node.isCustomDividersEnabled();
                QRectF cb2(150, row3Y + 3, 12, 12);
                p.setPen(QPen(QColor(71, 85, 105), 1.0));
                p.setBrush(cDivs ? QColor(14, 165, 233) : QColor(30, 41, 59));
                p.drawRoundedRect(cb2, 2.0, 2.0);
                if (cDivs) {
                    p.setPen(QPen(QColor(255, 255, 255), 1.5));
                    p.drawLine(QPointF(152, row3Y + 9), QPointF(155, row3Y + 12));
                    p.drawLine(QPointF(155, row3Y + 12), QPointF(160, row3Y + 6));
                }
                p.setFont(makeNodeFont(7.2f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
                p.drawText(QRectF(166, row3Y, 175, 18), Qt::AlignVCenter | Qt::AlignLeft, "Редактируемые границы (Таблица)");

                // Hint
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                p.drawText(QRectF(10, row3Y, contentW - 14, 18), Qt::AlignRight | Qt::AlignVCenter, "Линии можно двигать в любой момент");

            } else if (curMode == 1) {
                // Single Crop Controls
                ctrlH = 28.0f;
                QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
                p.setPen(QPen(QColor(30, 41, 59), 1.0));
                p.setBrush(QColor(15, 23, 42, 180));
                p.drawRoundedRect(ctrlBox, 4.0, 4.0);

                struct CropPreset { QString label; float w; };
                std::vector<CropPreset> cPresets = {
                    {"1:1", 34.0f}, {"16:9", 38.0f}, {"9:16", 38.0f}, {"4:3", 34.0f}, {"3:4", 34.0f}, {"Свободный", 68.0f}, {"Сброс", 52.0f}
                };
                float cpx = 16.0f;
                for (const auto& cp : cPresets) {
                    QRectF cpRect(cpx, ctrlY + 4, cp.w, 20);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(23, 33, 49));
                    p.drawRoundedRect(cpRect, 3.0, 3.0);
                    p.setFont(makeNodeFont(7.0f, QFont::Normal));
                    p.setPen(QColor(148, 163, 184));
                    p.drawText(cpRect, Qt::AlignCenter, cp.label);
                    cpx += cp.w + 4.0f;
                }
            } else if (curMode == 2) {
                // Multiple Frames Controls
                ctrlH = 28.0f;
                QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
                p.setPen(QPen(QColor(30, 41, 59), 1.0));
                p.setBrush(QColor(15, 23, 42, 180));
                p.drawRoundedRect(ctrlBox, 4.0, 4.0);

                QRectF btnAddF(16, ctrlY + 4, 115, 20);
                p.setPen(QPen(QColor(14, 165, 233), 1.0));
                p.setBrush(QColor(14, 116, 144));
                p.drawRoundedRect(btnAddF, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(255, 255, 255));
                p.drawText(btnAddF, Qt::AlignCenter, "+ Добавить фрейм");

                QRectF btnDelF(138, ctrlY + 4, 105, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnDelF, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnDelF, Qt::AlignCenter, "Удалить фрейм");

            } else if (curMode == 4) {
                // Batch Controls
                ctrlH = 28.0f;
                QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
                p.setPen(QPen(QColor(30, 41, 59), 1.0));
                p.setBrush(QColor(15, 23, 42, 180));
                p.drawRoundedRect(ctrlBox, 4.0, 4.0);

                int sm = node.getBatchSubMode();
                QRectF smCrop(16, ctrlY + 4, 85, 20);
                QRectF smGrid(105, ctrlY + 4, 85, 20);
                p.setPen(QPen(sm == 0 ? QColor(0, 210, 255) : QColor(51, 65, 85), 1.0));
                p.setBrush(sm == 0 ? QColor(14, 116, 144) : QColor(23, 33, 49));
                p.drawRoundedRect(smCrop, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, sm == 0 ? QFont::Bold : QFont::Normal));
                p.setPen(sm == 0 ? QColor(255, 255, 255) : QColor(148, 163, 184));
                p.drawText(smCrop, Qt::AlignCenter, "✂️ Срез (Crop)");

                p.setPen(QPen(sm == 1 ? QColor(0, 210, 255) : QColor(51, 65, 85), 1.0));
                p.setBrush(sm == 1 ? QColor(14, 116, 144) : QColor(23, 33, 49));
                p.drawRoundedRect(smGrid, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, sm == 1 ? QFont::Bold : QFont::Normal));
                p.setPen(sm == 1 ? QColor(255, 255, 255) : QColor(148, 163, 184));
                p.drawText(smGrid, Qt::AlignCenter, "■ Сетка (Grid)");

                QRectF btnAddB(200, ctrlY + 4, 120, 20);
                p.setPen(QPen(QColor(14, 165, 233), 1.0));
                p.setBrush(QColor(14, 116, 144));
                p.drawRoundedRect(btnAddB, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(255, 255, 255));
                p.drawText(btnAddB, Qt::AlignCenter, "+ Добавить файлы");
            }

            // 3. Bottom Slices Drawer Layout
            bool drawerExpanded = node.isSlicesDrawerExpanded();
            float drawerH = drawerExpanded ? 136.0f : 28.0f;
            float drawerY = nh - drawerH - 8.0f;

            // 4. Central Image Box Coordinates
            float imageBoxY = ctrlY + (ctrlH > 0 ? (ctrlH + 6.0f) : 0.0f);
            float imageBoxH = std::max(60.0f, drawerY - imageBoxY - 8.0f);
            QRectF dropZone(10, imageBoxY, contentW, imageBoxH);

            p.setPen(QPen(QColor(43, 58, 80), 1.0));
            p.setBrush(QColor(11, 16, 26));
            p.drawRoundedRect(dropZone, 5.0, 5.0);

            std::string imgPath = node.getImagePathA();
            if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                QImage imgFile(QString::fromStdString(imgPath));
                if (!imgFile.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 4.0, 4.0);
                    p.setClipPath(clip);

                    QImage scaled = imgFile.scaled(dropZone.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        dropZone.x() + (dropZone.width() - scaled.width()) * 0.5f,
                        dropZone.y() + (dropZone.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);

                    // LIVE OVERLAY ON IMAGE
                    if (curMode == 3 || curMode == 1 || curMode == 2) {
                        float cx = tr.x() + node.getCropX() * tr.width();
                        float cy = tr.y() + node.getCropY() * tr.height();
                        float cw = node.getCropW() * tr.width();
                        float ch = node.getCropH() * tr.height();
                        QRectF overRect(cx, cy, cw, ch);

                        // Outer cyan border
                        p.setPen(QPen(QColor(0, 210, 255), 1.8));
                        p.setBrush(Qt::NoBrush);
                        p.drawRect(overRect);

                        // 4 Corner brackets: ⌜ ⌝ ⌞ ⌟
                        float cornerLen = 10.0f;
                        p.setPen(QPen(QColor(255, 255, 255), 2.5, Qt::SolidLine, Qt::SquareCap));
                        // NW
                        p.drawLine(QPointF(cx, cy), QPointF(cx + cornerLen, cy));
                        p.drawLine(QPointF(cx, cy), QPointF(cx, cy + cornerLen));
                        // NE
                        p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw - cornerLen, cy));
                        p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw, cy + cornerLen));
                        // SW
                        p.drawLine(QPointF(cx, cy + ch), QPointF(cx + cornerLen, cy + ch));
                        p.drawLine(QPointF(cx, cy + ch), QPointF(cx, cy + ch - cornerLen));
                        // SE
                        p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw - cornerLen, cy + ch));
                        p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw, cy + ch - cornerLen));

                        // 4 Edge handles
                        p.setPen(Qt::NoPen);
                        p.setBrush(QColor(255, 255, 255));
                        p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy - 2.5f, 12.0f, 5.0f), 2.0, 2.0); // Top
                        p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy + ch - 2.5f, 12.0f, 5.0f), 2.0, 2.0); // Bottom
                        p.drawRoundedRect(QRectF(cx - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0); // Left
                        p.drawRoundedRect(QRectF(cx + cw - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0); // Right

                        // Grid dividers and numbered cell badges
                        if (curMode == 3) {
                            float cellW = cw / static_cast<float>(cols);
                            float cellH = ch / static_cast<float>(rows);

                            p.setPen(QPen(QColor(0, 210, 255, 200), 1.0, Qt::SolidLine));
                            // Vertical dividing lines
                            for (int c = 1; c < cols; ++c) {
                                float lx = cx + c * cellW;
                                p.drawLine(QPointF(lx, cy), QPointF(lx, cy + ch));
                            }
                            // Horizontal dividing lines
                            for (int r = 1; r < rows; ++r) {
                                float ly = cy + r * cellH;
                                p.drawLine(QPointF(cx, ly), QPointF(cx + cw, ly));
                            }

                            // Center intersection crosshair handle
                            if (cols >= 2 && rows >= 2) {
                                float midX = cx + cw * 0.5f;
                                float midY = cy + ch * 0.5f;
                                p.setPen(QPen(QColor(0, 210, 255), 1.0));
                                p.setBrush(QColor(15, 23, 42));
                                p.drawRoundedRect(QRectF(midX - 7, midY - 7, 14, 14), 3.0, 3.0);
                                p.setPen(QColor(0, 210, 255));
                                p.drawLine(QPointF(midX - 4, midY), QPointF(midX + 4, midY));
                                p.drawLine(QPointF(midX, midY - 4), QPointF(midX, midY + 4));
                            }

                            // Cell number badges #1, #2, #3, #4...
                            int cellIdx = 1;
                            for (int r = 0; r < rows; ++r) {
                                for (int c = 0; c < cols; ++c) {
                                    float bx = cx + c * cellW + 4.0f;
                                    float by = cy + r * cellH + 4.0f;
                                    QRectF badge(bx, by, 22.0f, 14.0f);
                                    p.setPen(Qt::NoPen);
                                    p.setBrush(QColor(0, 229, 255));
                                    p.drawRoundedRect(badge, 2.5, 2.5);
                                    p.setFont(makeNodeFont(6.8f, QFont::Bold));
                                    p.setPen(QColor(15, 23, 42));
                                    p.drawText(badge, Qt::AlignCenter, QString("#%1").arg(cellIdx++));
                                }
                            }
                        }
                    }

                    p.restore();

                    // Resolution badge at bottom-left
                    QString resText = QString("%1×%2 px").arg(imgFile.width()).arg(imgFile.height());
                    p.setFont(makeNodeFont(7.2f, QFont::Bold));
                    QFontMetrics fm(p.font());
                    int badgeW = fm.horizontalAdvance(resText) + 12;
                    int badgeH = 18;
                    QRectF resBadge(dropZone.x() + 8, dropZone.bottom() - badgeH - 8, badgeW, badgeH);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(15, 23, 42, 220));
                    p.drawRoundedRect(resBadge, 4.0, 4.0);
                    p.setPen(QColor(226, 232, 240));
                    p.drawText(resBadge, Qt::AlignCenter, resText);

                    // Floating Action Pills at bottom-right of image
                    float pillX = dropZone.right() - 94.0f;
                    float pillY = dropZone.bottom() - 26.0f;
                    QRectF pillGroup(pillX, pillY, 86.0f, 20.0f);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(15, 23, 42, 230));
                    p.drawRoundedRect(pillGroup, 4.0, 4.0);

                    // 4 icons: [Copy], [Edit/Pen], [AI Magic], [Collapse Arrow]
                    p.setFont(makeNodeFont(7.0f, QFont::Normal));
                    p.setPen(QColor(148, 163, 184));
                    p.drawText(QRectF(pillX, pillY, 21, 20), Qt::AlignCenter, "📋");
                    p.drawText(QRectF(pillX + 21, pillY, 21, 20), Qt::AlignCenter, "✏️");
                    p.drawText(QRectF(pillX + 42, pillY, 21, 20), Qt::AlignCenter, "✨");
                    p.drawText(QRectF(pillX + 63, pillY, 21, 20), Qt::AlignCenter, drawerExpanded ? "▲" : "▼");

                    if (node.isImageAreaHovered()) {
                        drawImageActionBar(p, dropZone, node.getHoveredImageActionBtn());
                    }
                }
            } else {
                p.setFont(makeNodeFont(9.0f));
                p.setPen(QColor(148, 163, 184));
                p.drawText(dropZone, Qt::AlignCenter, "🖼️ Drop image or click to browse");
            }

            // 5. Bottom Assets / Slices Drawer Rendering
            // Drawer Header
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(QColor(0, 210, 255));
            p.drawText(QRectF(10, drawerY, 160, 20), Qt::AlignVCenter | Qt::AlignLeft, QString("● Сетка ассетов (%1 шт.)").arg(totalAssets));

            // Asset Name Box
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(148, 163, 184));
            float assetNameX = 10 + contentW - 180.0f;
            p.drawText(QRectF(assetNameX, drawerY, 70, 20), Qt::AlignVCenter | Qt::AlignRight, "Имя ассета:");
            QRectF nameInputBox(assetNameX + 75.0f, drawerY + 1, 105.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(9, 14, 24));
            p.drawRoundedRect(nameInputBox, 3.0, 3.0);
            p.setFont(makeNodeFont(7.2f, QFont::DemiBold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(nameInputBox.adjusted(4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getAssetName()));

            if (drawerExpanded) {
                // Actions row
                float btnRowY = drawerY + 22.0f;
                // [✓] Include original checkbox
                bool incOrig = node.isIncludeOriginal();
                QRectF cbOrig(10, btnRowY + 3, 12, 12);
                p.setPen(QPen(QColor(71, 85, 105), 1.0));
                p.setBrush(incOrig ? QColor(14, 165, 233) : QColor(30, 41, 59));
                p.drawRoundedRect(cbOrig, 2.0, 2.0);
                if (incOrig) {
                    p.setPen(QPen(QColor(255, 255, 255), 1.5));
                    p.drawLine(QPointF(12, btnRowY + 9), QPointF(15, btnRowY + 12));
                    p.drawLine(QPointF(15, btnRowY + 12), QPointF(20, btnRowY + 6));
                }
                p.setFont(makeNodeFont(7.2f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
                p.drawText(QRectF(26, btnRowY, 130, 18), Qt::AlignVCenter | Qt::AlignLeft, "Включить оригинал");

                // [ ⬇ Скачать все (ZIP) ] button
                QRectF btnZip(165, btnRowY, 130, 20);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(2, 132, 199));
                p.drawRoundedRect(btnZip, 4.0, 4.0);
                p.setFont(makeNodeFont(7.2f, QFont::Bold));
                p.setPen(QColor(255, 255, 255));
                p.drawText(btnZip, Qt::AlignCenter, "⬇ Скачать все (ZIP)");

                // [ 📋 Отправить в заметку ] button
                QRectF btnNote(302, btnRowY, 140, 20);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(13, 148, 136));
                p.drawRoundedRect(btnNote, 4.0, 4.0);
                p.setFont(makeNodeFont(7.2f, QFont::Bold));
                p.setPen(QColor(255, 255, 255));
                p.drawText(btnNote, Qt::AlignCenter, "📋 Отправить в заметку");

                // Slices strip container
                float stripY = drawerY + 46.0f;
                float stripH = 80.0f;
                QRectF stripBox(10, stripY, contentW, stripH);
                p.setPen(QPen(QColor(30, 41, 59), 1.0));
                p.setBrush(QColor(9, 14, 24));
                p.drawRoundedRect(stripBox, 5.0, 5.0);

                // Thumbnail cards for each slice
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    QImage srcImg(QString::fromStdString(imgPath));
                    auto slices = node.computeGridSliceRects();
                    float cardX = 16.0f;
                    float cardW = 56.0f;
                    float cardH = 68.0f;

                    for (size_t i = 0; i < slices.size() && (cardX + cardW <= 10 + contentW - 6.0f); ++i) {
                        QRectF cRect(cardX, stripY + 6.0f, cardW, cardH);
                        p.setPen(QPen(QColor(51, 65, 85), 1.0));
                        p.setBrush(QColor(19, 27, 41));
                        p.drawRoundedRect(cRect, 4.0, 4.0);

                        // Draw cropped thumbnail inside card
                        if (!srcImg.isNull()) {
                            QRectF normR = slices[i].first;
                            int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                            int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                            int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                            int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);

                            QImage sub = srcImg.copy(sx, sy, sw, sh);
                            if (!sub.isNull()) {
                                p.save();
                                QPainterPath cClip;
                                cClip.addRoundedRect(cRect.adjusted(2, 2, -2, -18), 3.0, 3.0);
                                p.setClipPath(cClip);
                                QImage scaledSub = sub.scaled(QSize(cardW - 4, cardH - 22), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                                QRectF subR(cRect.x() + (cRect.width() - scaledSub.width()) * 0.5f, cRect.y() + 2.0f, scaledSub.width(), scaledSub.height());
                                p.drawImage(subR, scaledSub);
                                p.restore();
                            }
                        }

                        // Top-left badge #N
                        QRectF numB(cardX + 3.0f, stripY + 9.0f, 16.0f, 12.0f);
                        p.setPen(Qt::NoPen);
                        p.setBrush(QColor(15, 23, 42, 220));
                        p.drawRoundedRect(numB, 2.0, 2.0);
                        p.setFont(makeNodeFont(6.5f, QFont::Bold));
                        p.setPen(QColor(241, 245, 249));
                        p.drawText(numB, Qt::AlignCenter, QString("#%1").arg(i + 1));

                        // Bottom label (r1c1, r1c2...)
                        QRectF lblBox(cardX + 2.0f, stripY + cardH - 10.0f, cardW - 4.0f, 14.0f);
                        p.setFont(makeNodeFont(6.5f, QFont::Normal));
                        p.setPen(QColor(148, 163, 184));
                        p.drawText(lblBox, Qt::AlignVCenter | Qt::AlignLeft, slices[i].second);

                        cardX += cardW + 8.0f;
                    }
                }
            }
            break;
        }

        case Canvas::NodeKind::ImageViewer: {
            QRectF dropZone(10, contentY, contentW, contentH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(dropZone, 6.0, 6.0);

            std::string imgPath = node.getImagePathA();
            if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                QImage imgFile(QString::fromStdString(imgPath));
                if (!imgFile.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 5.0, 5.0);
                    p.setClipPath(clip);
                    QImage scaled = imgFile.scaled(dropZone.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        dropZone.x() + (dropZone.width() - scaled.width()) * 0.5f,
                        dropZone.y() + (dropZone.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();

                    // Resolution badge at bottom-left
                    QString resText = QString("%1 × %2").arg(imgFile.width()).arg(imgFile.height());
                    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                    QFontMetrics fm(p.font());
                    int badgeW = fm.horizontalAdvance(resText) + 12;
                    int badgeH = 18;
                    QRectF badgeRect(dropZone.x() + 8, dropZone.bottom() - badgeH - 8, badgeW, badgeH);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(15, 23, 42, 200));
                    p.drawRoundedRect(badgeRect, 4.0, 4.0);
                    p.setPen(QColor(148, 163, 184));
                    p.drawText(badgeRect, Qt::AlignCenter, resText);

                    // Floating action pill at top-right when hovered
                    if (node.isImageAreaHovered()) {
                        drawImageActionBar(p, dropZone, node.getHoveredImageActionBtn());
                    }
                }
            } else {
                p.setFont(makeNodeFont(9.0f));
                p.setPen(QColor(148, 163, 184));
                p.drawText(dropZone, Qt::AlignCenter, "🖼️ Drop image or click to browse");
            }
            break;
        }

        case Canvas::NodeKind::ImageEditor: {
            float slotW = (contentW - 12.0f) * 0.5f;
            float slotH = 88.0f;
            QRectF slotARect(10, contentY, slotW, slotH);
            QRectF slotBRect(10 + slotW + 12, contentY, slotW, slotH);

            // Slot A: Source Image
            p.setPen(QPen(QColor(51, 65, 85), 1.0, Qt::DashLine));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(slotARect, 4.0, 4.0);

            if (!node.getImagePathA().empty() && QFile::exists(QString::fromStdString(node.getImagePathA()))) {
                QImage imgA(QString::fromStdString(node.getImagePathA()));
                if (!imgA.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(slotARect.adjusted(2, 2, -2, -2), 3.0, 3.0);
                    p.setClipPath(clip);
                    QImage scaled = imgA.scaled(slotARect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        slotARect.x() + (slotARect.width() - scaled.width()) * 0.5f,
                        slotARect.y() + (slotARect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
                p.setPen(QColor(148, 163, 184));
                p.drawText(slotARect, Qt::AlignCenter, "🖼️ Slot A (Source)\nDrop or Click");
            }

            // Slot B: Style Image
            p.setPen(QPen(QColor(51, 65, 85), 1.0, Qt::DashLine));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(slotBRect, 4.0, 4.0);

            if (!node.getImagePathB().empty() && QFile::exists(QString::fromStdString(node.getImagePathB()))) {
                QImage imgB(QString::fromStdString(node.getImagePathB()));
                if (!imgB.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(slotBRect.adjusted(2, 2, -2, -2), 3.0, 3.0);
                    p.setClipPath(clip);
                    QImage scaled = imgB.scaled(slotBRect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        slotBRect.x() + (slotBRect.width() - scaled.width()) * 0.5f,
                        slotBRect.y() + (slotBRect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
                p.setPen(QColor(148, 163, 184));
                p.drawText(slotBRect, Qt::AlignCenter, "🎭 Slot B (Style)\nDrop or Click");
            }

            // Edit Instructions Box
            float promptY = contentY + slotH + 8.0f;
            QRectF promptRect(10, promptY, contentW, 42);
            p.setPen(QPen(QColor(47, 59, 82), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(promptRect, 4.0, 4.0);

            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(245, 158, 11));
            p.drawText(QRectF(16, promptY + 3, contentW - 12, 14), "Edit Instructions / Inpainting Prompt:");

            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(QColor(226, 232, 240));
            QString pTxt = QString::fromStdString(node.getContentText());
            if (pTxt.isEmpty()) pTxt = "e.g. Change hair color, add cinematic neon reflections...";
            p.drawText(QRectF(16, promptY + 18, contentW - 12, 20), Qt::TextSingleLine, pTxt);

            // Action Button
            float btnY = promptY + 48.0f;
            QRectF editBtn(10, btnY, contentW, 30);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(234, 88, 12));
            p.drawRoundedRect(editBtn, 5.0, 5.0);

            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(editBtn, Qt::AlignCenter, "⚡ AI EDIT / INPAINT IMAGE");
            break;
        }

        case Canvas::NodeKind::ImageOutput: {
            // Layout dimensions matching React design
            float actionRowH = 34.0f;
            float actionRowY = contentY + contentH - actionRowH;

            float batchBoxH = 42.0f;
            float batchBoxY = actionRowY - batchBoxH - 8.0f;

            float autoDownloadH = 18.0f;
            float autoDownloadY = batchBoxY - autoDownloadH - 6.0f;

            float aspectBoxH = 30.0f;
            float aspectLabelH = 14.0f;
            float aspectBoxY = autoDownloadY - aspectBoxH - 6.0f;
            float aspectLabelY = aspectBoxY - aspectLabelH - 2.0f;

            float modelBoxH = 30.0f;
            float modelLabelH = 14.0f;
            float modelBoxY = aspectLabelY - modelBoxH - 6.0f;
            float modelLabelY = modelBoxY - modelLabelH - 2.0f;

            float promptBoxH = 44.0f;
            float promptBoxY = modelLabelY - promptBoxH - 8.0f;

            float imageBoxY = contentY;
            float imageBoxH = std::max(60.0f, promptBoxY - imageBoxY - 8.0f);

            // 1. Image Preview Box
            QRectF imgContainer(10, imageBoxY, contentW, imageBoxH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(imgContainer, 6.0, 6.0);

            std::string dispImg = !node.getOutputImagePath().empty() ? node.getOutputImagePath() : node.getImagePathA();
            if (!dispImg.empty() && QFile::exists(QString::fromStdString(dispImg))) {
                QImage preview(QString::fromStdString(dispImg));
                if (!preview.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(imgContainer.adjusted(1, 1, -1, -1), 5.0, 5.0);
                    p.setClipPath(clip);
                    QImage scaled = preview.scaled(imgContainer.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        imgContainer.x() + (imgContainer.width() - scaled.width()) * 0.5f,
                        imgContainer.y() + (imgContainer.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();

                    // Floating action pill at top-right when hovered
                    if (node.isImageAreaHovered() && !node.isGenerating()) {
                        drawImageActionBar(p, imgContainer, node.getHoveredImageActionBtn());
                    }
                }
            } else {
                p.setFont(makeNodeFont(9.0f));
                p.setPen(QColor(100, 116, 139));
                p.drawText(imgContainer, Qt::AlignCenter, "Image will appear here");
            }

            // Generating overlay
            if (node.isGenerating()) {
                p.save();
                QPainterPath clip;
                clip.addRoundedRect(imgContainer.adjusted(1, 1, -1, -1), 5.0, 5.0);
                p.setClipPath(clip);
                p.fillRect(imgContainer, QColor(15, 23, 42, 210));

                p.setFont(makeNodeFont(9.0f, QFont::Bold));
                p.setPen(QColor(56, 189, 248));
                p.drawText(imgContainer, Qt::AlignCenter, "⏳ Generating Image...");
                p.restore();
            }

            // 2. Prompt Text Area Box
            QRectF promptContainer(10, promptBoxY, contentW, promptBoxH);
            p.setPen(node.isTextEditing() ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(promptContainer, 6.0, 6.0);

            if (!node.isTextEditing()) {
                p.setFont(makeNodeFont(8.5f));
                QString pTxt = QString::fromStdString(node.getContentText());
                if (pTxt.isEmpty()) {
                    p.setPen(QColor(100, 116, 139));
                    pTxt = "Enter prompt here...";
                } else {
                    p.setPen(QColor(248, 250, 252));
                }
                p.drawText(promptContainer.adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, pTxt);
            }

            // 3. Generation Model Field
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(10, modelLabelY, contentW, modelLabelH), Qt::AlignLeft | Qt::AlignVCenter, "Generation Model");

            QRectF modelSelectBox(10, modelBoxY, contentW, modelBoxH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(modelSelectBox, 6.0, 6.0);

            // Left Arrow (<)
            float leftChvX = modelSelectBox.left() + 14.0f;
            float leftChvY = modelSelectBox.center().y();
            p.setPen(QPen(QColor(56, 189, 248), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(leftChvX + 2.5, leftChvY - 4.5), QPointF(leftChvX - 2.5, leftChvY));
            p.drawLine(QPointF(leftChvX - 2.5, leftChvY), QPointF(leftChvX + 2.5, leftChvY + 4.5));

            // Right Arrow (>)
            float rightChvX = modelSelectBox.right() - 14.0f;
            float rightChvY = modelSelectBox.center().y();
            p.drawLine(QPointF(rightChvX - 2.5, rightChvY - 4.5), QPointF(rightChvX + 2.5, rightChvY));
            p.drawLine(QPointF(rightChvX + 2.5, rightChvY), QPointF(rightChvX - 2.5, rightChvY + 4.5));

            p.setFont(makeNodeFont(8.5f, QFont::Normal));
            p.setPen(QColor(248, 250, 252));
            QString modelDisplay = getModelDisplayName(node.getModel());
            p.drawText(modelSelectBox.adjusted(26, 0, -26, 0), Qt::AlignLeft | Qt::AlignVCenter, modelDisplay);

            // 4. Aspect Ratio Field
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(10, aspectLabelY, contentW, aspectLabelH), Qt::AlignLeft | Qt::AlignVCenter, "Aspect Ratio");

            QRectF aspectSelectBox(10, aspectBoxY, contentW, aspectBoxH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(aspectSelectBox, 6.0, 6.0);

            // Left Arrow (<)
            leftChvX = aspectSelectBox.left() + 14.0f;
            leftChvY = aspectSelectBox.center().y();
            p.setPen(QPen(QColor(56, 189, 248), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(leftChvX + 2.5, leftChvY - 4.5), QPointF(leftChvX - 2.5, leftChvY));
            p.drawLine(QPointF(leftChvX - 2.5, leftChvY), QPointF(leftChvX + 2.5, leftChvY + 4.5));

            // Right Arrow (>)
            rightChvX = aspectSelectBox.right() - 14.0f;
            rightChvY = aspectSelectBox.center().y();
            p.drawLine(QPointF(rightChvX - 2.5, rightChvY - 4.5), QPointF(rightChvX + 2.5, rightChvY));
            p.drawLine(QPointF(rightChvX + 2.5, rightChvY), QPointF(rightChvX - 2.5, rightChvY + 4.5));

            p.setFont(makeNodeFont(8.5f, QFont::Normal));
            p.setPen(QColor(248, 250, 252));
            QString arDisplay = QString::fromStdString(node.getAspectRatio().empty() ? "1:1" : node.getAspectRatio());
            p.drawText(aspectSelectBox.adjusted(26, 0, -26, 0), Qt::AlignLeft | Qt::AlignVCenter, arDisplay);

            // 5. Auto Download Checkbox
            QRectF chkBox(10, autoDownloadY + 2.0f, 14.0f, 14.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.2));
            p.setBrush(node.isAutoDownload() ? QColor(2, 132, 199) : QColor(30, 41, 59));
            p.drawRoundedRect(chkBox, 3.0, 3.0);
            if (node.isAutoDownload()) {
                p.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawLine(QPointF(chkBox.left() + 3.0, chkBox.top() + 7.0), QPointF(chkBox.left() + 6.0, chkBox.top() + 10.5));
                p.drawLine(QPointF(chkBox.left() + 6.0, chkBox.top() + 10.5), QPointF(chkBox.left() + 11.0, chkBox.top() + 3.5));
            }
            p.setFont(makeNodeFont(8.0f));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(30, autoDownloadY, contentW - 20, autoDownloadH), Qt::AlignLeft | Qt::AlignVCenter, "Auto Download");

            // 6. Batch API Mode Container
            QRectF batchBox(10, batchBoxY, contentW, batchBoxH);
            p.setPen(QPen(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(51, 65, 85, 160), 1.0));
            p.setBrush(node.isBatchApiMode() ? QColor(15, 23, 42) : QColor(30, 41, 59, 100));
            p.drawRoundedRect(batchBox, 6.0, 6.0);

            // Bullet dot
            p.setPen(Qt::NoPen);
            p.setBrush(node.isBatchApiMode() ? QColor(6, 182, 212) : QColor(100, 116, 139));
            p.drawEllipse(QPointF(batchBox.left() + 14.0f, batchBox.top() + 12.0f), 3.0, 3.0);

            // Label "Batch API Mode"
            p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(batchBox.left() + 24.0f, batchBox.top() + 4.0f, 95.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Batch API Mode");

            // Badge "-50% Cost"
            QRectF badgeRect(batchBox.left() + 124.0f, batchBox.top() + 4.0f, 54.0f, 16.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(badgeRect, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, QFont::Bold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(badgeRect, Qt::AlignCenter, "-50% Cost");

            // Toggle Switch
            float swW = 28.0f;
            float swH = 14.0f;
            QRectF swRect(batchBox.right() - swW - 8.0f, batchBox.top() + 5.0f, swW, swH);
            p.setPen(Qt::NoPen);
            p.setBrush(node.isBatchApiMode() ? QColor(2, 132, 199) : QColor(71, 85, 105));
            p.drawRoundedRect(swRect, 7.0, 7.0);

            float knobX = node.isBatchApiMode() ? (swRect.right() - 11.0f) : (swRect.left() + 3.0f);
            p.setBrush(Qt::white);
            p.drawEllipse(QRectF(knobX, swRect.top() + 2.0f, 10.0f, 10.0f));

            // Subtitle
            p.setFont(makeNodeFont(7.0f));
            p.setPen(node.isBatchApiMode() ? QColor(56, 189, 248) : QColor(100, 116, 139));
            p.drawText(QRectF(batchBox.left() + 10.0f, batchBox.top() + 22.0f, contentW - 20.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "⏳ Batch API Active (Delayed ~24h, -50% cost)");

            // 7. Bottom Action Row
            QRectF genBtn(10, actionRowY, contentW - 40.0f, actionRowH);
            p.setPen(Qt::NoPen);
            p.setBrush(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(2, 132, 199));
            p.drawRoundedRect(genBtn, 6.0, 6.0);
            p.setFont(makeNodeFont(9.0f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(genBtn, Qt::AlignCenter, node.isBatchApiMode() ? "Generate Image (Batch)" : "Generate Image");

            // Right Play/Execute Chain Button
            QRectF chainBtn(10 + contentW - 34.0f, actionRowY, 34.0f, actionRowH);
            p.setBrush(QColor(16, 185, 129));
            p.drawRoundedRect(chainBtn, 6.0, 6.0);

            // Circled play triangle
            float ccx = chainBtn.center().x();
            float ccy = chainBtn.center().y();
            p.setPen(QPen(Qt::white, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(ccx, ccy), 9.0, 9.0);

            QPolygonF tri;
            tri << QPointF(ccx - 2.5, ccy - 4.5)
                << QPointF(ccx + 4.5, ccy)
                << QPointF(ccx - 2.5, ccy + 4.5);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawPolygon(tri);
            break;
        }

        default: {
            QRectF defRect(10, contentY, contentW, contentH);
            p.setPen(QPen(node.isTextEditing() ? QColor(56, 189, 248) : QColor(47, 59, 82), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(defRect, 5.0, 5.0);

            if (!node.isTextEditing()) {
                p.setFont(makeNodeFont(8.5f));
                p.setPen(QColor(226, 232, 240));
                QString txt = QString::fromStdString(node.getContentText());
                if (txt.isEmpty()) txt = QString::fromStdString(node.getSubtitle());
                p.drawText(defRect.adjusted(8, 8, -8, -8), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, txt);
            }
            break;
        }
    }

    // 5. Bottom-Right Resize Grip Indicator (matching React /// grip)
    if (!node.isCollapsed() && node.getKind() != Canvas::NodeKind::RerouteDot) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        bool isGripHovered = node.isResizeGripHovered();
        QColor gripColor = isGripHovered ? QColor(0, 210, 255) : QColor(75, 95, 125);
        p.setPen(QPen(gripColor, isGripHovered ? 2.0 : 1.6, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(nw - 5.0f, nh - 13.0f), QPointF(nw - 13.0f, nh - 5.0f));
        p.drawLine(QPointF(nw - 5.0f, nh - 8.0f), QPointF(nw - 8.0f, nh - 5.0f));
        p.restore();
    }

    p.restore(); // Restore clip path

    // 6. Draw pristine outer border and selection glow around bodyPath
    if (isSelected) {
        p.setPen(QPen(QColor(0, 210, 255, 70), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bodyPath);
        p.setPen(QPen(QColor(0, 210, 255, 255), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(bodyPath);
    } else {
        p.setPen(QPen(isHovered ? QColor(70, 85, 110) : QColor(43, 53, 72), 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bodyPath);
    }

    return img;
}

} // namespace Rendering
