#include "NodeUiRenderer.h"
#include "canvas/EditorCanvasPaging.h"
#include "services/PreviewImageCache.h"
#include "app/Application.h"
#include "canvas/NodeLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "core/batch/BatchPrepareNodeState.h"
#include "services/GlbModelLoader.h"
#include <QPainter>
#include <QPainterPath>
#include <QFont>
#include <QColor>
#include <QFile>
#include <QFileInfo>
#include <sstream>

namespace Rendering {

NodeUiRenderer::NodeUiRenderer() = default;

void NodeUiRenderer::invalidateNode(Canvas::EntityId id) {
    m_nodeVersions[id]++;
}

void NodeUiRenderer::clearCache() {
    m_nodeVersions.clear();m_renderHashes.clear();
}

static size_t computeContentHash(const Canvas::NodeEntity& node, const Canvas::CanvasTextController* textController) {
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
    if (textController && textController->getActiveNodeId() == node.getId()) {
        const auto* session = textController->getSession();
        if (session) {
            s += ":TXT:" + session->fieldKey + ":" +
                 std::to_string(session->cursorPosition) + ":" +
                 std::to_string(session->anchorPosition) + ":" +
                 (session->caretVisible ? "V1" : "V0") + ":" +
                 std::to_string(session->scrollY);
        }
    }
    for (const auto& [k, v] : node.getProperties()) {
        if(k.rfind("react_",0)!=0)s += ";" + k + "=" + v;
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
    bool isHovered,
    const Canvas::CanvasTextController* textController
) {
    if (!node || !textureManager) return nullptr;

    size_t contentHash = computeContentHash(*node, textController);
    int w = static_cast<int>(std::max(32.0f, node->getBounds().width));
    int h = static_cast<int>(std::max(32.0f, node->getBounds().height));

    const std::string texKey="node_tex_"+std::to_string(node->getId());
    contentHash ^= std::hash<std::string>{}(std::to_string(w)+":"+std::to_string(h)+":"+std::to_string(isSelected)+":"+std::to_string(isHovered)+":"+std::to_string(m_nodeVersions[node->getId()]));
    auto* srv=textureManager->getTextureSRV(texKey);
    const auto cached=m_renderHashes.find(node->getId());
    if(srv && cached!=m_renderHashes.end() && cached->second==contentHash)return srv;

    // Render node card to QImage
    QImage img = renderNodeImage(*node, isSelected, isHovered, textController);
    if (img.isNull()) return textureManager->getPlaceholderSRV();

    auto* rendered=textureManager->createTextureRGBA(
        texKey,
        img.constBits(),
        img.width(),
        img.height(),
        false
    );
    if(rendered)m_renderHashes[node->getId()]=contentHash;
    return rendered;
}

static void renderNodeTextField(
    QPainter& p,
    const Canvas::NodeEntity& node,
    const std::string& fieldKey,
    const Canvas::CanvasTextController* textController
) {
    auto fieldOpt = Canvas::NodeLayout::findTextField(node, fieldKey);
    if (!fieldOpt) return;
    const auto& spec = *fieldOpt;

    bool isActive = textController && textController->isFieldActive(node.getId(), fieldKey);
    const auto* session = isActive ? textController->getSession() : nullptr;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Background & Border
    p.setPen(QPen(isActive ? spec.focusedBorderColor : spec.borderColor, isActive ? 1.2 : 1.0));
    p.setBrush(spec.backgroundColor);
    p.drawRoundedRect(spec.bounds, spec.borderRadius, spec.borderRadius);

    // Text & Caret
    if (session) {
        const_cast<Canvas::CanvasTextDocument&>(session->doc).draw(
            &p,
            spec.innerRect(),
            session->cursorPosition,
            session->anchorPosition,
            session->caretVisible,
            session->scrollY
        );
    } else {
        Canvas::CanvasTextDocument doc;
        QString text;
        if (fieldKey == "instructions") {
            text = QString::fromStdString(node.getProperty("instructions", ""));
        } else if (fieldKey == "threed_prompt") {
            text = QString::fromStdString(node.getProperty("threed_prompt", ""));
            if (text.isEmpty()) text = QString::fromStdString(node.getContentText());
        } else {
            text = QString::fromStdString(node.getContentText());
        }
        doc.setup(spec, text);
        doc.draw(&p, spec.innerRect(), -1, -1, false, 0.0f);
    }

    p.restore();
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

QImage NodeUiRenderer::renderNodeImage(
    const Canvas::NodeEntity& node,
    bool isSelected,
    bool isHovered,
    const Canvas::CanvasTextController* textController
) {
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
    float titleW = (node.getKind() == Canvas::NodeKind::ImageEditor) ? 140.0f : std::max(40.0f, (nw - rightMargin - 9 * 20.0f - 14.0f) - titleX);
    p.setFont(makeNodeFont(9.5f, QFont::Bold));
    p.setPen(QColor(248, 250, 252));
    p.drawText(QRectF(titleX, 0, titleW, hdrH), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getTitle()));

    // Header Status Pills for ImageEditor
    if (node.getKind() == Canvas::NodeKind::ImageEditor && nw > 600.0f) {
        float pillY = (hdrH - 22.0f) * 0.5f;
        float pillH = 22.0f;

        // 1. Auto-insert into node pill
        float pill1X = titleX + 145.0f;
        float pill1W = 155.0f;
        QRectF p1(pill1X, pillY, pill1W, pillH);
        p.setPen(QPen(node.isAutoInsertIntoNode() ? QColor(34, 197, 94) : QColor(71, 85, 105), 1.0));
        p.setBrush(node.isAutoInsertIntoNode() ? QColor(20, 83, 45, 160) : QColor(30, 41, 59));
        p.drawRoundedRect(p1, 4.0, 4.0);

        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(node.isAutoInsertIntoNode() ? QColor(74, 222, 128) : QColor(148, 163, 184));
        p.drawText(p1, Qt::AlignCenter, node.isAutoInsertIntoNode() ? "✓ Auto-insert into node" : "○ Auto-insert off");

        // 2. Job done / Status pill
        float pill2X = pill1X + pill1W + 8.0f;
        float pill2W = 90.0f;
        QRectF p2(pill2X, pillY, pill2W, pillH);
        p.setPen(QPen(QColor(13, 148, 136), 1.0));
        p.setBrush(QColor(19, 78, 74, 160));
        p.drawRoundedRect(p2, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(QColor(45, 212, 191));
        p.drawText(p2, Qt::AlignCenter, node.isGenerating() ? "⏳ Running..." : "✓ Job done");

        // 3. Download pill
        float pill3X = pill2X + pill2W + 8.0f;
        float pill3W = 96.0f;
        QRectF p3(pill3X, pillY, pill3W, pillH);
        p.setPen(QPen(QColor(22, 163, 74), 1.0));
        p.setBrush(QColor(20, 83, 45, 160));
        p.drawRoundedRect(p3, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(QColor(74, 222, 128));
        p.drawText(p3, Qt::AlignCenter, node.getProperty("editor_create_zip", "0")=="1" ? "⬇ ZIP" : "⬇ Download");
    }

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
            renderNodeTextField(p, node, "content", textController);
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
                // Multiple Frames Controls (3 Rows)
                ctrlH = 76.0f;
                QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
                p.setPen(QPen(QColor(30, 41, 59), 1.0));
                p.setBrush(QColor(15, 23, 42, 180));
                p.drawRoundedRect(ctrlBox, 4.0, 4.0);

                auto frameItems = node.getFrameItems();
                int fCount = static_cast<int>(frameItems.size());
                int selIdx = node.getSelectedFrameIndex();
                const auto* curF = (selIdx >= 0 && selIdx < fCount) ? &frameItems[selIdx] : (!frameItems.empty() ? &frameItems[0] : nullptr);

                // Row 1: Actions & Layout Presets
                float row1Y = ctrlY + 4.0f;
                QRectF btnAddF(14, row1Y, 85, 20);
                p.setPen(QPen(QColor(14, 165, 233), 1.0));
                p.setBrush(QColor(14, 116, 144));
                p.drawRoundedRect(btnAddF, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(255, 255, 255));
                p.drawText(btnAddF, Qt::AlignCenter, "+ Рамка");

                QRectF btnDupF(103, row1Y, 75, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnDupF, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnDupF, Qt::AlignCenter, "Копия");

                QRectF btnDelF(182, row1Y, 60, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnDelF, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnDelF, Qt::AlignCenter, "Удалить");

                QRectF btnClrF(246, row1Y, 50, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnClrF, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnClrF, Qt::AlignCenter, "Сброс");

                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                p.drawText(QRectF(300, row1Y, 48, 20), Qt::AlignVCenter | Qt::AlignLeft, "Сетки:");

                struct LayoutPreset { int r; int c; QString label; float x; };
                std::vector<LayoutPreset> lPresets = {
                    {1, 2, "1×2", 350.0f}, {1, 3, "1×3", 374.0f}, {2, 1, "2×1", 398.0f}, {2, 2, "2×2", 422.0f}
                };
                for (const auto& lp : lPresets) {
                    QRectF lpRect(lp.x, row1Y, 22, 20);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(23, 33, 49));
                    p.drawRoundedRect(lpRect, 3.0, 3.0);
                    p.setFont(makeNodeFont(6.5f, QFont::Normal));
                    p.setPen(QColor(148, 163, 184));
                    p.drawText(lpRect, Qt::AlignCenter, lp.label);
                }

                // Row 2: Selected Frame Dimensions & Aspect Ratios
                float row2Y = ctrlY + 28.0f;
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(0, 210, 255));
                p.drawText(QRectF(14, row2Y, 70, 20), Qt::AlignVCenter | Qt::AlignLeft, QString("Рамка #%1:").arg(selIdx + 1));

                // Stepper W: [-] W [+]
                QRectF wMinus(86, row2Y + 1, 16, 18);
                QRectF wVal(104, row2Y + 1, 22, 18);
                QRectF wPlus(128, row2Y + 1, 16, 18);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(wMinus, 2.5, 2.5);
                p.drawRoundedRect(wVal, 2.5, 2.5);
                p.drawRoundedRect(wPlus, 2.5, 2.5);
                p.setFont(makeNodeFont(6.8f, QFont::Bold));
                p.setPen(QColor(241, 245, 249));
                p.drawText(wMinus, Qt::AlignCenter, "-");
                int curWVal = curF ? static_cast<int>(std::round(curF->rect.width() * 100)) : 80;
                p.drawText(wVal, Qt::AlignCenter, QString("%1%").arg(curWVal));
                p.drawText(wPlus, Qt::AlignCenter, "+");

                // Stepper H: [-] H [+]
                QRectF hMinus(148, row2Y + 1, 16, 18);
                QRectF hVal(166, row2Y + 1, 22, 18);
                QRectF hPlus(190, row2Y + 1, 16, 18);
                p.drawRoundedRect(hMinus, 2.5, 2.5);
                p.drawRoundedRect(hVal, 2.5, 2.5);
                p.drawRoundedRect(hPlus, 2.5, 2.5);
                p.drawText(hMinus, Qt::AlignCenter, "-");
                int curHVal = curF ? static_cast<int>(std::round(curF->rect.height() * 100)) : 80;
                p.drawText(hVal, Qt::AlignCenter, QString("%1%").arg(curHVal));
                p.drawText(hPlus, Qt::AlignCenter, "+");

                // Aspect Presets: 1:1, 16:9, 9:16, 4:3, 3:4, Все
                struct AspPreset { QString label; float w; float x; };
                std::vector<AspPreset> aPresets = {
                    {"1:1", 26.0f, 212.0f}, {"16:9", 30.0f, 241.0f}, {"9:16", 30.0f, 274.0f},
                    {"4:3", 26.0f, 307.0f}, {"3:4", 26.0f, 336.0f}, {"Весь", 36.0f, 365.0f}
                };
                for (const auto& ap : aPresets) {
                    QRectF apRect(ap.x, row2Y + 1, ap.w, 18);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(23, 33, 49));
                    p.drawRoundedRect(apRect, 3.0, 3.0);
                    p.setFont(makeNodeFont(6.5f, QFont::Normal));
                    p.setPen(QColor(148, 163, 184));
                    p.drawText(apRect, Qt::AlignCenter, ap.label);
                }

                p.setFont(makeNodeFont(6.8f, QFont::DemiBold));
                p.setPen(QColor(0, 210, 255));
                p.drawText(QRectF(404, row2Y, 40, 20), Qt::AlignRight | Qt::AlignVCenter, QString("%1ф").arg(fCount));

                // Row 3: Sub-Grid Division for Selected Frame
                float row3Y = ctrlY + 52.0f;
                int fCols = curF ? curF->cols : 1;
                int fRows = curF ? curF->rows : 1;
                bool hasSub = (fCols > 1 || fRows > 1);

                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(hasSub ? QColor(0, 210, 255) : QColor(148, 163, 184));
                QString subTitle = hasSub ? QString("Сетка %1×%2:").arg(fCols).arg(fRows) : "Сетка:";
                p.drawText(QRectF(14, row3Y, 70, 20), Qt::AlignVCenter | Qt::AlignLeft, subTitle);

                // Col Stepper: [-] cols [+]
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(QRectF(86, row3Y, 42, 20), Qt::AlignVCenter | Qt::AlignLeft, "X(кол):");

                QRectF fcMinus(130, row3Y + 1, 16, 18);
                QRectF fcVal(148, row3Y + 1, 18, 18);
                QRectF fcPlus(168, row3Y + 1, 16, 18);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(fcMinus, 2.5, 2.5);
                p.drawRoundedRect(fcVal, 2.5, 2.5);
                p.drawRoundedRect(fcPlus, 2.5, 2.5);
                p.setFont(makeNodeFont(6.8f, QFont::Bold));
                p.setPen(QColor(241, 245, 249));
                p.drawText(fcMinus, Qt::AlignCenter, "-");
                p.drawText(fcVal, Qt::AlignCenter, QString::number(fCols));
                p.drawText(fcPlus, Qt::AlignCenter, "+");

                // Row Stepper: [-] rows [+]
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(QRectF(190, row3Y, 44, 20), Qt::AlignVCenter | Qt::AlignLeft, "Y(стр):");

                QRectF frMinus(236, row3Y + 1, 16, 18);
                QRectF frVal(254, row3Y + 1, 18, 18);
                QRectF frPlus(274, row3Y + 1, 16, 18);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(frMinus, 2.5, 2.5);
                p.drawRoundedRect(frVal, 2.5, 2.5);
                p.drawRoundedRect(frPlus, 2.5, 2.5);
                p.setFont(makeNodeFont(6.8f, QFont::Bold));
                p.setPen(QColor(241, 245, 249));
                p.drawText(frMinus, Qt::AlignCenter, "-");
                p.drawText(frVal, Qt::AlignCenter, QString::number(fRows));
                p.drawText(frPlus, Qt::AlignCenter, "+");

                // Subcell count badge
                if (hasSub) {
                    QRectF subBadge(296, row3Y + 2, 72, 16);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(14, 116, 144));
                    p.drawRoundedRect(subBadge, 3.0, 3.0);
                    p.setFont(makeNodeFont(6.5f, QFont::Bold));
                    p.setPen(QColor(255, 255, 255));
                    p.drawText(subBadge, Qt::AlignCenter, QString("%1 ассет.").arg(fCols * fRows));
                }

                // Reset grid button
                QRectF btnRstG(374, row3Y + 1, 68, 18);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnRstG, 3.0, 3.0);
                p.setFont(makeNodeFont(6.5f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnRstG, Qt::AlignCenter, "Сброс 1×1");

            } else if (curMode == 4) {
                // Batch Controls
                ctrlH = 54.0f;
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

                QRectF btnAddB(200, ctrlY + 4, 115, 20);
                p.setPen(QPen(QColor(14, 165, 233), 1.0));
                p.setBrush(QColor(14, 116, 144));
                p.drawRoundedRect(btnAddB, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(255, 255, 255));
                p.drawText(btnAddB, Qt::AlignCenter, "+ Добавить файлы");

                QRectF btnClrB(321, ctrlY + 4, 85, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnClrB, 3.0, 3.0);
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnClrB, Qt::AlignCenter, "🗑 Очистить");

                // Row 2: File Navigation & Individual settings
                float row2Y = ctrlY + 28.0f;
                int bCount = static_cast<int>(node.getBatchFiles().size());
                int bIdx = node.getSelectedBatchIndex() + 1;

                QRectF navBox(16, row2Y, 110, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(19, 27, 41));
                p.drawRoundedRect(navBox, 3.0, 3.0);

                QRectF bLeft(16, row2Y, 24, 20);
                QRectF bTxt(40, row2Y, 62, 20);
                QRectF bRight(102, row2Y, 24, 20);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(56, 189, 248));
                p.drawText(bLeft, Qt::AlignCenter, "◀");
                p.drawText(bRight, Qt::AlignCenter, "▶");
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
                p.drawText(bTxt, Qt::AlignCenter, bCount > 0 ? QString("%1 / %2").arg(bIdx).arg(bCount) : "Пусто");

                // Individual Grid Settings checkbox
                bool indGrid = node.isIndividualGridSettings();
                QRectF cbInd(135, row2Y + 4, 12, 12);
                p.setPen(QPen(QColor(71, 85, 105), 1.0));
                p.setBrush(indGrid ? QColor(14, 165, 233) : QColor(30, 41, 59));
                p.drawRoundedRect(cbInd, 2.0, 2.0);
                if (indGrid) {
                    p.setPen(QPen(QColor(255, 255, 255), 1.5));
                    p.drawLine(QPointF(137, row2Y + 10), QPointF(140, row2Y + 13));
                    p.drawLine(QPointF(140, row2Y + 13), QPointF(145, row2Y + 7));
                }
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(226, 232, 240));
                p.drawText(QRectF(151, row2Y, 120, 20), Qt::AlignVCenter | Qt::AlignLeft, "Индивидуальная сетка");

                QRectF btnAppAll(276, row2Y, 110, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnAppAll, 3.0, 3.0);
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnAppAll, Qt::AlignCenter, "Применить ко всем");

                QRectF btnRstCur(392, row2Y, 80, 20);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(btnRstCur, 3.0, 3.0);
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(btnRstCur, Qt::AlignCenter, "Сброс");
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
                    if (curMode == 2) {
                        // MULTIPLE FRAMES OVERLAY
                        auto frameItems = node.getFrameItems();
                        int selIdx = node.getSelectedFrameIndex();
                        for (size_t i = 0; i < frameItems.size(); ++i) {
                            const auto& fi = frameItems[i];
                            QRectF fr = fi.rect;
                            float fx = tr.x() + fr.x() * tr.width();
                            float fy = tr.y() + fr.y() * tr.height();
                            float fw = fr.width() * tr.width();
                            float fh = fr.height() * tr.height();
                            QRectF fRect(fx, fy, fw, fh);
                            bool isSel = (static_cast<int>(i) == selIdx);

                            p.setPen(QPen(isSel ? QColor(0, 229, 255) : QColor(148, 163, 184, 200), isSel ? 2.0 : 1.2));
                            p.setBrush(Qt::NoBrush);
                            p.drawRect(fRect);

                            // Inner sub-grid lines if subdivided
                            int fiCols = std::clamp(fi.cols, 1, 20);
                            int fiRows = std::clamp(fi.rows, 1, 20);
                            if (fiCols > 1 || fiRows > 1) {
                                p.setPen(QPen(isSel ? QColor(0, 229, 255, 160) : QColor(148, 163, 184, 120), 1.0, Qt::DashLine));
                                for (int c = 1; c < fiCols; ++c) {
                                    float divX = fx + (float(c) / fiCols) * fw;
                                    p.drawLine(QPointF(divX, fy), QPointF(divX, fy + fh));
                                }
                                for (int r = 1; r < fiRows; ++r) {
                                    float divY = fy + (float(r) / fiRows) * fh;
                                    p.drawLine(QPointF(fx, divY), QPointF(fx + fw, divY));
                                }
                            }

                            // Corner brackets for selected frame
                            if (isSel) {
                                float cornerLen = 8.0f;
                                p.setPen(QPen(QColor(255, 255, 255), 2.2, Qt::SolidLine, Qt::SquareCap));
                                p.drawLine(QPointF(fx, fy), QPointF(fx + cornerLen, fy));
                                p.drawLine(QPointF(fx, fy), QPointF(fx, fy + cornerLen));
                                p.drawLine(QPointF(fx + fw, fy), QPointF(fx + fw - cornerLen, fy));
                                p.drawLine(QPointF(fx + fw, fy), QPointF(fx + fw, fy + cornerLen));
                                p.drawLine(QPointF(fx, fy + fh), QPointF(fx + cornerLen, fy + fh));
                                p.drawLine(QPointF(fx, fy + fh), QPointF(fx, fy + fh - cornerLen));
                                p.drawLine(QPointF(fx + fw, fy + fh), QPointF(fx + fw - cornerLen, fy + fh));
                                p.drawLine(QPointF(fx + fw, fy + fh), QPointF(fx + fw, fy + fh - cornerLen));
                            }

                            // Frame badge
                            QString badgeTxt = (fiCols > 1 || fiRows > 1) ? QString("#%1 (%2×%3)").arg(i + 1).arg(fiCols).arg(fiRows) : QString("#%1").arg(i + 1);
                            p.setFont(makeNodeFont(6.8f, QFont::Bold));
                            QFontMetrics fmB(p.font());
                            int bW = fmB.horizontalAdvance(badgeTxt) + 8;
                            QRectF badge(fx + 3, fy + 3, bW, 14);
                            p.setPen(Qt::NoPen);
                            p.setBrush(isSel ? QColor(0, 229, 255) : QColor(30, 41, 59, 220));
                            p.drawRoundedRect(badge, 2.5, 2.5);
                            p.setPen(isSel ? QColor(15, 23, 42) : QColor(241, 245, 249));
                            p.drawText(badge, Qt::AlignCenter, badgeTxt);
                        }
                    } else if (curMode == 3 || curMode == 1) {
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
                            const auto cells = node.computeGridSliceRects();
                            int cellIdx = 1;
                            const auto selCells = node.getSelectedGridCells();
                            bool hasCellFilter = !selCells.empty();

                            for (const auto& [cell, label] : cells) {
                                Q_UNUSED(label);
                                bool isCellSelected = !hasCellFilter || node.isGridCellSelected(cellIdx - 1);
                                const QRectF screenCell(tr.x() + cell.x() * tr.width(), tr.y() + cell.y() * tr.height(), cell.width() * tr.width(), cell.height() * tr.height());

                                if (isCellSelected) {
                                    p.setBrush(Qt::NoBrush);
                                    p.setPen(QPen(QColor(0, 210, 255, 220), 1.2));
                                    p.drawRect(screenCell);

                                    QRectF badge(screenCell.left() + 4, screenCell.top() + 4, 22, 14);
                                    p.setPen(Qt::NoPen);
                                    p.setBrush(QColor(0, 229, 255));
                                    p.drawRoundedRect(badge, 2.5, 2.5);
                                    p.setFont(makeNodeFont(6.8f, QFont::Bold));
                                    p.setPen(QColor(15, 23, 42));
                                    p.drawText(badge, Qt::AlignCenter, QString("#%1").arg(cellIdx));
                                } else {
                                    p.setBrush(QColor(15, 23, 42, 130));
                                    p.setPen(QPen(QColor(71, 85, 105, 140), 1.0, Qt::DotLine));
                                    p.drawRect(screenCell);

                                    QRectF badge(screenCell.left() + 4, screenCell.top() + 4, 22, 14);
                                    p.setPen(Qt::NoPen);
                                    p.setBrush(QColor(30, 41, 59, 180));
                                    p.drawRoundedRect(badge, 2.5, 2.5);
                                    p.setFont(makeNodeFont(6.8f, QFont::Normal));
                                    p.setPen(QColor(148, 163, 184));
                                    p.drawText(badge, Qt::AlignCenter, QString("#%1").arg(cellIdx));
                                }
                                cellIdx++;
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

                    // Gallery navigation pill at bottom-right
                    auto gallery = node.getGallerySources();
                    if (gallery.size() > 1) {
                        float pillW = 86.0f;
                        float pillH = 20.0f;
                        QRectF gPill(dropZone.right() - pillW - 8.0f, dropZone.bottom() - pillH - 8.0f, pillW, pillH);
                        p.setPen(QPen(QColor(51, 65, 85), 1.0));
                        p.setBrush(QColor(15, 23, 42, 220));
                        p.drawRoundedRect(gPill, 4.0, 4.0);

                        QRectF btnL(gPill.left(), gPill.top(), 22.0f, pillH);
                        QRectF txtM(gPill.left() + 22.0f, gPill.top(), 42.0f, pillH);
                        QRectF btnR(gPill.left() + 64.0f, gPill.top(), 22.0f, pillH);

                        p.setFont(makeNodeFont(7.0f, QFont::Bold));
                        p.setPen(QColor(56, 189, 248));
                        p.drawText(btnL, Qt::AlignCenter, "◀");
                        p.drawText(btnR, Qt::AlignCenter, "▶");
                        p.setFont(makeNodeFont(6.8f, QFont::Normal));
                        p.setPen(QColor(226, 232, 240));
                        p.drawText(txtM, Qt::AlignCenter, QString("%1 / %2").arg(node.getGalleryIndex() + 1).arg(gallery.size()));
                    }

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
            float leftW = 380.0f;
            float leftX = 10.0f;
            float rightX = leftX + leftW + 12.0f;
            float rightW = nw - rightX - 10.0f;

            // ==========================================
            // LEFT PANE (INPUTS, BATCH, SEQUENCE, PROMPT)
            // ==========================================
            // 1. Input Images Section Header
            float inHdrY = contentY;
            float inHdrH = 26.0f;
            QRectF inHdrRect(leftX, inHdrY, leftW, inHdrH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(inHdrRect, 4.0, 4.0);

            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(QRectF(leftX + 8, inHdrY, 120, inHdrH), Qt::AlignVCenter | Qt::AlignLeft, Canvas::EditorCanvasPaging::sourceB(node) ? "Input B ▾" : "Input A ▾");
            auto drawPage=[&](float x,float y,bool output) {
                p.setPen(QColor(148,163,184));p.drawText(Canvas::EditorCanvasPaging::previous(x,y),Qt::AlignCenter,"◀");
                p.drawText(Canvas::EditorCanvasPaging::next(x,y),Qt::AlignCenter,"▶");
                p.drawText(Canvas::EditorCanvasPaging::label(x,y),Qt::AlignCenter,QString("%1 / %2").arg(Canvas::EditorCanvasPaging::page(node,output)+1).arg(Canvas::EditorCanvasPaging::pageCount(node,output)));
            };
            drawPage(leftX+136,inHdrY,false);

            // Input header action icons [📄] [🔗] [🔄]
            float iconX = leftX + leftW - 20.0f;
            p.setFont(makeNodeFont(8.0f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(iconX - 44.0f, inHdrY, 18, inHdrH), Qt::AlignCenter, "📄");
            p.drawText(QRectF(iconX - 22.0f, inHdrY, 18, inHdrH), Qt::AlignCenter, "⚙");
            p.drawText(QRectF(iconX, inHdrY, 18, inHdrH), Qt::AlignCenter, "🔄");

            // 2. Input Thumbnails Grid (4 columns x 3 rows = 12 slots)
            float inGridY = inHdrY + inHdrH + 6.0f;
            int inCols = 4;
            int inRows = 3;
            float slotGap = 4.0f;
            float slotW = (leftW - (inCols - 1) * slotGap) / static_cast<float>(inCols);
            float slotH = 58.0f;
            float inGridH = inRows * slotH + (inRows - 1) * slotGap;

            const auto& inImgs = Canvas::EditorCanvasPaging::inputs(node);
            for (int r = 0; r < inRows; ++r) {
                for (int c = 0; c < inCols; ++c) {
                    int slotIdx = Canvas::EditorCanvasPaging::index(node,false,r * inCols + c);
                    if(slotIdx>=Canvas::EditorCanvasPaging::limit)continue;
                    float sx = leftX + c * (slotW + slotGap);
                    float sy = inGridY + r * (slotH + slotGap);
                    QRectF slotRect(sx, sy, slotW, slotH);

                    bool isChecked = Canvas::EditorCanvasPaging::sourceB(node) || node.isEditorInputChecked(slotIdx);
                    bool hasImg = (slotIdx < static_cast<int>(inImgs.size()) && !inImgs[slotIdx].empty() && QFile::exists(QString::fromStdString(inImgs[slotIdx])));
                    // Source B has its own reference list; it is never an A frame.
                    std::string sPath;
                    if (hasImg) {
                        sPath = inImgs[slotIdx];
                    } else if (slotIdx == 0 && !Canvas::EditorCanvasPaging::fallback(node).empty() && QFile::exists(QString::fromStdString(Canvas::EditorCanvasPaging::fallback(node)))) {
                        sPath = Canvas::EditorCanvasPaging::fallback(node);
                        hasImg = true;

                    }

                    p.setPen(QPen(hasImg ? QColor(56, 189, 248, 140) : QColor(51, 65, 85, 120), 1.0, hasImg ? Qt::SolidLine : Qt::DashLine));
                    p.setBrush(QColor(15, 23, 42));
                    p.drawRoundedRect(slotRect, 4.0, 4.0);

                    if (hasImg) {
                        QImage simg=Services::PreviewImageCache::instance().get(QString::fromStdString(sPath),int(std::max(slotRect.width(),slotRect.height())*p.worldTransform().m11()*p.device()->devicePixelRatioF()));
                        if (!simg.isNull()) {
                            p.save();
                            QPainterPath sc;
                            sc.addRoundedRect(slotRect.adjusted(1, 1, -1, -1), 3.0, 3.0);
                            p.setClipPath(sc);
                            QSizeF scaled = QSizeF(simg.size()).scaled(slotRect.size(), Qt::KeepAspectRatioByExpanding);
                            QRectF str(
                                slotRect.x() + (slotRect.width() - scaled.width()) * 0.5f,
                                slotRect.y() + (slotRect.height() - scaled.height()) * 0.5f,
                                scaled.width(), scaled.height()
                            );
                            p.drawImage(str, simg);
                            p.restore();
                        }
                    } else {
                        p.setFont(makeNodeFont(7.0f));
                        p.setPen(QColor(100, 116, 139));
                        p.drawText(slotRect, Qt::AlignCenter, "Drop/Click");
                    }

                    // Checkbox top-left
                    QRectF chkBox(sx + 3.0f, sy + 3.0f, 12.0f, 12.0f);
                    p.setPen(QPen(QColor(71, 85, 105), 1.0));
                    p.setBrush(isChecked ? QColor(2, 132, 199) : QColor(15, 23, 42, 200));
                    if(!Canvas::EditorCanvasPaging::sourceB(node)) p.drawRoundedRect(chkBox, 2.0, 2.0);
                    if (isChecked && !Canvas::EditorCanvasPaging::sourceB(node)) {
                        p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                        p.drawLine(QPointF(chkBox.left() + 2.5, chkBox.top() + 6.0), QPointF(chkBox.left() + 5.0, chkBox.top() + 9.0));
                        p.drawLine(QPointF(chkBox.left() + 5.0, chkBox.top() + 9.0), QPointF(chkBox.left() + 9.5, chkBox.top() + 3.0));
                    }

                    // Slot label bottom-left
                    p.setFont(makeNodeFont(6.5f, QFont::Bold));
                    p.setPen(QColor(241, 245, 249));
                    p.drawText(QRectF(sx + 4.0f, sy + slotH - 14.0f, 24.0f, 12.0f), Qt::AlignLeft | Qt::AlignVCenter, QString("#%1").arg(slotIdx + 1));
                }
            }

            // 3. Batch API Mode Container
            float batchBoxY = inGridY + inGridH + 8.0f;
            float batchBoxH = 40.0f;
            QRectF batchBox(leftX, batchBoxY, leftW, batchBoxH);
            p.setPen(QPen(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(51, 65, 85, 160), 1.0));
            p.setBrush(node.isBatchApiMode() ? QColor(15, 23, 42) : QColor(30, 41, 59, 100));
            p.drawRoundedRect(batchBox, 5.0, 5.0);

            // Dot
            p.setPen(Qt::NoPen);
            p.setBrush(node.isBatchApiMode() ? QColor(6, 182, 212) : QColor(100, 116, 139));
            p.drawEllipse(QPointF(batchBox.left() + 12.0f, batchBox.top() + 12.0f), 3.0, 3.0);

            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(batchBox.left() + 22.0f, batchBox.top() + 4.0f, 95.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Batch API Mode");

            // Badge -50% Cost
            QRectF costBadge(batchBox.left() + 120.0f, batchBox.top() + 4.0f, 54.0f, 15.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(costBadge, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f, QFont::Bold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(costBadge, Qt::AlignCenter, "-50% Cost");

            // Toggle switch on right
            float bswW = 26.0f;
            float bswH = 13.0f;
            QRectF bswRect(batchBox.right() - bswW - 8.0f, batchBox.top() + 5.0f, bswW, bswH);
            p.setPen(Qt::NoPen);
            p.setBrush(node.isBatchApiMode() ? QColor(2, 132, 199) : QColor(71, 85, 105));
            p.drawRoundedRect(bswRect, 6.5, 6.5);
            float bknobX = node.isBatchApiMode() ? (bswRect.right() - 10.0f) : (bswRect.left() + 2.5f);
            p.setBrush(Qt::white);
            p.drawEllipse(QRectF(bknobX, bswRect.top() + 1.5f, 9.5f, 9.5f));

            // Subtitle
            p.setFont(makeNodeFont(6.5f));
            p.setPen(node.isBatchApiMode() ? QColor(56, 189, 248) : QColor(100, 116, 139));
            p.drawText(QRectF(batchBox.left() + 10.0f, batchBox.top() + 21.0f, leftW - 20.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, node.isBatchApiMode() ? "⏳ Batch API Active (Delayed ~24h, -50% cost)" : "Standard generation — immediate requests");

            // 4. Sequence Mode Container (Purple/Indigo accent)
            float seqBoxY = batchBoxY + batchBoxH + 8.0f;
            float seqBoxH = node.isSequenceMode() ? 112.0f : 52.0f;
            QRectF seqBox(leftX, seqBoxY, leftW, seqBoxH);
            p.setPen(QPen(node.isSequenceMode() ? QColor(139, 92, 246) : QColor(51, 65, 85), 1.0));
            p.setBrush(node.isSequenceMode() ? QColor(30, 24, 52) : QColor(24, 30, 42));
            p.drawRoundedRect(seqBox, 6.0, 6.0);

            // Sequence Mode Header
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(node.isSequenceMode() ? QColor(196, 181, 253) : QColor(203, 213, 225));
            p.drawText(QRectF(seqBox.left() + 10.0f, seqBox.top() + 6.0f, 150.0f, 18.0f), Qt::AlignLeft | Qt::AlignVCenter, "🎞️ Sequence Mode");

            // Sequence Toggle Switch
            QRectF sswRect(seqBox.right() - bswW - 8.0f, seqBox.top() + 7.0f, bswW, bswH);
            p.setPen(Qt::NoPen);
            p.setBrush(node.isSequenceMode() ? QColor(147, 51, 234) : QColor(71, 85, 105));
            p.drawRoundedRect(sswRect, 6.5, 6.5);
            float sknobX = node.isSequenceMode() ? (sswRect.right() - 10.0f) : (sswRect.left() + 2.5f);
            p.setBrush(Qt::white);
            p.drawEllipse(QRectF(sknobX, sswRect.top() + 1.5f, 9.5f, 9.5f));

            // Sub-checkboxes
            struct SeqOption {
                bool checked;
                QString label;
            };
            std::vector<SeqOption> seqOpts = {
                { node.isSequentialCombinationMode(), "Sequential Image Combination" },
                { node.isSequentialPromptMode(), "Sequential Prompt Combination" },
                { node.isSequentialEditingWithPrompts(), "Sequential Editing with Prompts" }
            };

            float optY = seqBox.top() + 30.0f;
            for (size_t i = 0; node.isSequenceMode() && i < seqOpts.size(); ++i) {
                QRectF oChk(seqBox.left() + 10.0f, optY + (i * 24.0f) + 4.0f, 13.0f, 13.0f);
                p.setPen(QPen(QColor(99, 102, 241), 1.0));
                p.setBrush(seqOpts[i].checked ? QColor(124, 58, 237) : QColor(15, 23, 42));
                p.drawRoundedRect(oChk, 2.5, 2.5);
                if (seqOpts[i].checked) {
                    p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.drawLine(QPointF(oChk.left() + 2.5, oChk.top() + 6.5), QPointF(oChk.left() + 5.5, oChk.top() + 9.5));
                    p.drawLine(QPointF(oChk.left() + 5.5, oChk.top() + 9.5), QPointF(oChk.left() + 10.5, oChk.top() + 3.5));
                }

                p.setFont(makeNodeFont(7.5f, QFont::Normal));
                p.setPen(seqOpts[i].checked ? QColor(241, 245, 249) : QColor(148, 163, 184));
                p.drawText(QRectF(seqBox.left() + 30.0f, optY + (i * 24.0f), leftW - 40.0f, 20.0f), Qt::AlignLeft | Qt::AlignVCenter, seqOpts[i].label);
            }

            // 5. Prompt Text Box
            float promptHdrY = seqBoxY + seqBoxH + 8.0f;
            float promptHdrH = 24.0f;
            QRectF promptHdr(leftX, promptHdrY, leftW, promptHdrH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(promptHdr, 4.0, 4.0);

            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(QRectF(leftX + 8.0f, promptHdrY, 80.0f, promptHdrH), Qt::AlignLeft | Qt::AlignVCenter, "📖 Library ▾");

            // Trash icon on right
            p.setFont(makeNodeFont(7.5f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(leftX + leftW - 22.0f, promptHdrY, 18.0f, promptHdrH), Qt::AlignCenter, "🗑️");

            renderNodeTextField(p, node, "content", textController);

            // ==========================================
            // RIGHT PANE (OUTPUT PANEL & CONTROLS)
            // ==========================================
            // 1. Output Images Header Bar
            float outHdrY = contentY;
            float outHdrH = 26.0f;
            QRectF outHdr(rightX, outHdrY, rightW, outHdrH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(outHdr, 4.0, 4.0);

            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(QRectF(rightX + 8.0f, outHdrY, 110.0f, outHdrH), Qt::AlignLeft | Qt::AlignVCenter, "Output Images");

            // Count pills: Total: 12  Done: 0  Selected: 12
            const auto& outImgs = node.getEditorOutputImages();
            int totalFrames = Canvas::EditorCanvasPaging::outputCount(node);
            int doneCount = 0;
            for (const auto& oi : outImgs) {
                if (!oi.empty() && QFile::exists(QString::fromStdString(oi))) doneCount++;
            }
            int selCount = 0;
            for (int i = 0; i < totalFrames; ++i) {
                if (node.isEditorOutputChecked(i)) selCount++;
            }

            p.setFont(makeNodeFont(7.5f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(rightX + 120.0f, outHdrY, 220.0f, outHdrH), Qt::AlignLeft | Qt::AlignVCenter,
                QString("Total: %1   Done: %2   Selected: %3").arg(totalFrames).arg(doneCount).arg(selCount));

            drawPage(rightX+340,outHdrY,true);

            // Clear state pill on right
            QRectF clearStatePill(rightX + rightW - 86.0f, outHdrY + 3.0f, 80.0f, 20.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(clearStatePill, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(203, 213, 225));
            p.drawText(clearStatePill, Qt::AlignCenter, "🧹 Clear State");

            // 2. Toolbar (Range selector & action buttons)
            float toolY = outHdrY + outHdrH + 6.0f;
            float toolH = 28.0f;
            QRectF toolRect(rightX, toolY, rightW, toolH);
            p.setPen(QPen(QColor(51, 65, 85, 120), 1.0));
            p.setBrush(QColor(24, 32, 47));
            p.drawRoundedRect(toolRect, 4.0, 4.0);

            // Left side: Range [ 1 ⇅ ] - [ 12 ⇅ ] [ < > ] [✓]
            float rX = rightX + 6.0f;
            QRectF rBox1(rX, toolY + 3.0f, 44.0f, 22.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(rBox1, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(rBox1, Qt::AlignCenter, QString("%1 ⇅").arg(node.getEditorRangeStart()));

            rX += 48.0f;
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(rX, toolY, 12.0f, toolH), Qt::AlignCenter, "-");
            rX += 16.0f;

            QRectF rBox2(rX, toolY + 3.0f, 44.0f, 22.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(rBox2, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(241, 245, 249));
            p.drawText(rBox2, Qt::AlignCenter, QString("%1 ⇅").arg(node.getEditorRangeEnd()));

            rX += 48.0f;
            // Quick Range apply check
            QRectF rApply(rX, toolY + 3.0f, 22.0f, 22.0f);
            p.setPen(QPen(QColor(13, 148, 136), 1.0));
            p.setBrush(QColor(19, 78, 74, 180));
            p.drawRoundedRect(rApply, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(45, 212, 191));
            p.drawText(rApply, Qt::AlignCenter, "✓");

            // Right side Action Buttons: [✓] [⊘] [⇄] [▶] [⬇] [📁] [🗑️] [🔄]
            struct ToolAction {
                QString label;
                QColor bg;
                QColor fg;
            };
            std::vector<ToolAction> tActions = {
                { "✓", QColor(30, 41, 59), QColor(241, 245, 249) },   // Select all
                { "⊘", QColor(30, 41, 59), QColor(148, 163, 184) },   // Deselect all
                { "⇄", QColor(30, 41, 59), QColor(241, 245, 249) },   // Invert selection
                { "▶", QColor(16, 185, 129, 180), QColor(255, 255, 255) }, // Run
                { "⬇", QColor(30, 41, 59), QColor(241, 245, 249) },   // Download selected
                { "📦", QColor(30, 41, 59), QColor(241, 245, 249) },   // Export ZIP
                { "📝", QColor(30, 41, 59), QColor(241, 245, 249) },   // Send to Note
                { "🔄", QColor(30, 41, 59), QColor(241, 245, 249) }    // Sync Prompts / Refresh
            };

            float tBtnW = 24.0f;
            float tBtnGap = 4.0f;
            float tStartX = rightX + rightW - (tActions.size() * (tBtnW + tBtnGap)) - 4.0f;
            for (size_t i = 0; i < tActions.size(); ++i) {
                QRectF btnR(tStartX + i * (tBtnW + tBtnGap), toolY + 2.0f, tBtnW, 24.0f);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(tActions[i].bg);
                p.drawRoundedRect(btnR, 3.0, 3.0);
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(tActions[i].fg);
                p.drawText(btnR, Qt::AlignCenter, tActions[i].label);
            }

            // 3. Bottom Controls Row (Height 42px)
            float botCtrlH = 40.0f;
            float botCtrlY = contentY + contentH - botCtrlH;
            QRectF botCtrlRect(rightX, botCtrlY, rightW, botCtrlH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(20, 27, 39));
            p.drawRoundedRect(botCtrlRect, 6.0, 6.0);

            // Controls inside bottom bar:
            // Arrows < >
            float bx = rightX + 6.0f;
            QRectF arrLeft(bx, botCtrlY + 6.0f, 20.0f, 28.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(arrLeft, 3.0, 3.0);
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(arrLeft, Qt::AlignCenter, "<");

            bx += 24.0f;
            QRectF arrRight(bx, botCtrlY + 6.0f, 20.0f, 28.0f);
            p.drawRoundedRect(arrRight, 3.0, 3.0);
            p.drawText(arrRight, Qt::AlignCenter, ">");

            // Model Selector Pill (e.g. 🍌✨ Nano Banana Pro 3.0)
            bx += 26.0f;
            float modelPillW = 160.0f;
            QRectF modelPill(bx, botCtrlY + 6.0f, modelPillW, 28.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(modelPill, 4.0, 4.0);

            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(248, 250, 252));
            QString mName = getModelDisplayName(node.getModel());
            p.drawText(modelPill.adjusted(6, 0, -18, 0), Qt::AlignLeft | Qt::AlignVCenter, mName);
            p.setFont(makeNodeFont(6.5f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(modelPill.right() - 16.0f, botCtrlY + 6.0f, 14.0f, 28.0f), Qt::AlignCenter, "▾");

            // Aspect Ratio Pill [ 1:1 ▾ ]
            bx += modelPillW + 6.0f;
            float arPillW = 68.0f;
            QRectF arPill(bx, botCtrlY + 6.0f, arPillW, 28.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(arPill, 4.0, 4.0);

            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(248, 250, 252));
            QString arVal = QString::fromStdString(node.getAspectRatio().empty() ? "1:1" : node.getAspectRatio());
            p.drawText(arPill.adjusted(6, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, arVal);
            p.setFont(makeNodeFont(6.5f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(arPill.right() - 14.0f, botCtrlY + 6.0f, 12.0f, 28.0f), Qt::AlignCenter, "▾");

            // Resolution Pill [ 1K ▾ ]
            bx += arPillW + 6.0f;
            float resPillW = 58.0f;
            QRectF resPill(bx, botCtrlY + 6.0f, resPillW, 28.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(resPill, 4.0, 4.0);

            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(248, 250, 252));
            QString resVal = QString::fromStdString(node.getResolution().empty() ? "1K" : node.getResolution());
            p.drawText(resPill.adjusted(6, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, resVal);
            p.setFont(makeNodeFont(6.5f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(resPill.right() - 14.0f, botCtrlY + 6.0f, 12.0f, 28.0f), Qt::AlignCenter, "▾");

            // Provider Pill [ ✨ Gemini ▾ ] / [ ⚡ Comfy ▾ ]
            bx += resPillW + 6.0f;
            float provPillW = 84.0f;
            QRectF provPill(bx, botCtrlY + 6.0f, provPillW, 28.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            std::string curProv = node.getProperty("provider", "gemini");
            bool isComfy = (curProv == "comfy-local");
            p.setBrush(isComfy ? QColor(20, 45, 35) : QColor(15, 21, 32));
            p.drawRoundedRect(provPill, 4.0, 4.0);

            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(isComfy ? QColor(52, 211, 153) : QColor(248, 250, 252));
            p.drawText(provPill.adjusted(6, 0, -14, 0), Qt::AlignLeft | Qt::AlignVCenter, isComfy ? "⚡ Comfy" : "✨ Gemini");
            p.setFont(makeNodeFont(6.5f));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(provPill.right() - 14.0f, botCtrlY + 6.0f, 12.0f, 28.0f), Qt::AlignCenter, "▾");

            // Run Selected Button (Blue / Indigo Accent)
            float runBtnW = 120.0f;
            float runBtnX = rightX + rightW - runBtnW - 36.0f;
            QRectF runBtn(runBtnX, botCtrlY + 5.0f, runBtnW, 30.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(59, 130, 246));
            p.drawRoundedRect(runBtn, 5.0, 5.0);

            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(runBtn, Qt::AlignCenter, node.isGenerating() ? "■ Stop" : (node.isSequenceMode() ? "▶ Run Selected" : "▶ Generate Image"));

            // Trash clear button on far right
            QRectF botTrash(rightX + rightW - 30.0f, botCtrlY + 5.0f, 24.0f, 30.0f);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(botTrash, 4.0, 4.0);
            p.setFont(makeNodeFont(8.0f));
            p.setPen(QColor(248, 113, 113));
            p.drawText(botTrash, Qt::AlignCenter, "🗑️");

            // 4. Output Cards Grid (Between Toolbar and Bottom Controls)
            float outGridY = toolY + toolH + 6.0f;
            float outGridH = botCtrlY - outGridY - 6.0f;

            int outCols = 6;
            int outRows = 2;
            float outGap = 6.0f;
            float cardW = (rightW - (outCols - 1) * outGap) / static_cast<float>(outCols);
            float cardH = (outGridH - (outRows - 1) * outGap) / static_cast<float>(outRows);

            int selOutIdx = node.getEditorSelectedOutputIndex();

            for (int r = 0; r < outRows; ++r) {
                for (int c = 0; c < outCols; ++c) {
                    int cardIdx = Canvas::EditorCanvasPaging::index(node,true,r * outCols + c);
                    if (cardIdx >= totalFrames) continue;

                    float cx = rightX + c * (cardW + outGap);
                    float cy = outGridY + r * (cardH + outGap);
                    QRectF cardRect(cx, cy, cardW, cardH);

                    bool isCardChecked = node.isEditorOutputChecked(cardIdx);
                    bool isCardSelected = (cardIdx == selOutIdx);

                    bool hasOutImg = (cardIdx < static_cast<int>(outImgs.size()) && !outImgs[cardIdx].empty() && QFile::exists(QString::fromStdString(outImgs[cardIdx])));
                    // Fallback to outputImagePath for slot 0
                    std::string outPath;
                    if (hasOutImg) {
                        outPath = outImgs[cardIdx];
                    } else if (cardIdx == 0 && !node.getOutputImagePath().empty() && QFile::exists(QString::fromStdString(node.getOutputImagePath()))) {
                        outPath = node.getOutputImagePath();
                        hasOutImg = true;
                    }

                    p.setPen(QPen(isCardSelected ? QColor(56, 189, 248) : (hasOutImg ? QColor(51, 65, 85) : QColor(38, 48, 65)), isCardSelected ? 1.5 : 1.0));
                    p.setBrush(QColor(15, 21, 32));
                    p.drawRoundedRect(cardRect, 5.0, 5.0);

                    if (hasOutImg) {
                        QImage oimg=Services::PreviewImageCache::instance().get(QString::fromStdString(outPath),int(std::max(cardRect.width(),cardRect.height())*p.worldTransform().m11()*p.device()->devicePixelRatioF()));
                        if (!oimg.isNull()) {
                            p.save();
                            QPainterPath cc;
                            cc.addRoundedRect(cardRect.adjusted(1, 1, -1, -1), 4.0, 4.0);
                            p.setClipPath(cc);
                            QSizeF scaled = QSizeF(oimg.size()).scaled(cardRect.size(), Qt::KeepAspectRatio);
                            QRectF otr(
                                cardRect.x() + (cardRect.width() - scaled.width()) * 0.5f,
                                cardRect.y() + (cardRect.height() - scaled.height()) * 0.5f,
                                scaled.width(), scaled.height()
                            );
                            p.drawImage(otr, oimg);
                            p.restore();
                        }
                    } else {
                        // Empty placeholder
                        p.setFont(makeNodeFont(7.5f));
                        p.setPen(QColor(71, 85, 105));
                        p.drawText(cardRect, Qt::AlignCenter, "Frame empty");
                    }

                    // Card Checkbox at top-left
                    QRectF cChk(cx + 4.0f, cy + 4.0f, 13.0f, 13.0f);
                    p.setPen(QPen(QColor(71, 85, 105), 1.0));
                    p.setBrush(isCardChecked ? QColor(2, 132, 199) : QColor(15, 23, 42, 200));
                    p.drawRoundedRect(cChk, 2.5, 2.5);
                    if (isCardChecked) {
                        p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                        p.drawLine(QPointF(cChk.left() + 2.5, cChk.top() + 6.5), QPointF(cChk.left() + 5.5, cChk.top() + 9.5));
                        p.drawLine(QPointF(cChk.left() + 5.5, cChk.top() + 9.5), QPointF(cChk.left() + 10.5, cChk.top() + 3.5));
                    }

                    // Card Index Badge at bottom-right
                    QRectF bBadge(cardRect.right() - 22.0f, cardRect.bottom() - 16.0f, 18.0f, 12.0f);
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(15, 23, 42, 200));
                    p.drawRoundedRect(bBadge, 2.0, 2.0);
                    p.setFont(makeNodeFont(6.5f, QFont::Bold));
                    p.setPen(QColor(203, 213, 225));
                    p.drawText(bBadge, Qt::AlignCenter, QString::number(cardIdx + 1));
                    const auto frameState=QString::fromStdString(node.getProperty("frame_status_"+std::to_string(cardIdx),""));
                    if(!frameState.isEmpty()) {
                        QRectF status(cardRect.left()+2,cardRect.bottom()-16,cardRect.width()-26,14);
                        p.setPen(Qt::NoPen);p.setBrush(QColor(15,23,42,220));p.drawRoundedRect(status,2,2);
                        p.setPen(frameState=="failed" ? QColor(248,113,113) : frameState=="done" ? QColor(52,211,153) : QColor(250,204,21));
                        p.drawText(status,Qt::AlignCenter,frameState);
                    }
                }
            }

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

            float topBarH = 22.0f;
            float topBarY = contentY;
            float imageBoxY = topBarY + topBarH + 6.0f;
            float imageBoxH = std::max(60.0f, promptBoxY - imageBoxY - 8.0f);

            // Provider Pill on Left: [ ✨ Gemini ▾ ] or [ ⚡ Comfy ▾ ]
            std::string prov = node.getProperty("provider", "gemini");
            bool isComfy = (prov == "comfy-local");
            QRectF provPill(10, topBarY, 86, topBarH);
            p.setPen(QPen(isComfy ? QColor(245, 158, 11) : QColor(56, 189, 248), 1.0));
            p.setBrush(isComfy ? QColor(45, 30, 15) : QColor(15, 30, 48));
            p.drawRoundedRect(provPill, 4.0, 4.0);
            p.setFont(makeNodeFont(7.0f, QFont::Bold));
            p.setPen(isComfy ? QColor(251, 191, 36) : QColor(56, 189, 248));
            p.drawText(provPill, Qt::AlignCenter, isComfy ? "⚡ Comfy ▾" : "✨ Gemini ▾");

            // Quality & Format Pill on Right: [ High • PNG ▾ ]
            QString qText = QString::fromStdString(node.getQuality());
            if (qText.isEmpty()) qText = "High";
            qText[0] = qText[0].toUpper();
            QString fmtText = QString::fromStdString(node.getOutputFormat()).toUpper();
            if (fmtText.isEmpty()) fmtText = "PNG";
            QString qfLabel = QString("%1 • %2 ▾").arg(qText).arg(fmtText);
            float qfW = 96.0f;
            QRectF qfPill(10 + contentW - qfW, topBarY, qfW, topBarH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(qfPill, 4.0, 4.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(226, 232, 240));
            p.drawText(qfPill, Qt::AlignCenter, qfLabel);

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

                        // Centered large copy and download buttons (matching React)
                        float cx = imgContainer.center().x();
                        float cy = imgContainer.center().y();
                        QRectF bigCopy(cx - 36, cy - 16, 32, 32);
                        QRectF bigSave(cx + 4, cy - 16, 32, 32);
                        p.setPen(QPen(QColor(51, 65, 85), 1.0));
                        p.setBrush(QColor(15, 23, 42, 220));
                        p.drawRoundedRect(bigCopy, 16.0, 16.0);
                        p.drawRoundedRect(bigSave, 16.0, 16.0);
                        p.setFont(makeNodeFont(10.0f));
                        p.drawText(bigCopy, Qt::AlignCenter, "📋");
                        p.drawText(bigSave, Qt::AlignCenter, "💾");

                        // Ratio expand pills at bottom right
                        float exY = imgContainer.bottom() - 24.0f;
                        QRectF exp169(imgContainer.right() - 86.0f, exY, 38.0f, 18.0f);
                        QRectF exp916(imgContainer.right() - 44.0f, exY, 38.0f, 18.0f);
                        p.setPen(QPen(QColor(71, 85, 105), 1.0));
                        p.setBrush(QColor(15, 23, 42, 230));
                        p.drawRoundedRect(exp169, 3.0, 3.0);
                        p.drawRoundedRect(exp916, 3.0, 3.0);
                        p.setFont(makeNodeFont(6.8f, QFont::Bold));
                        p.setPen(QColor(226, 232, 240));
                        p.drawText(exp169, Qt::AlignCenter, "16:9");
                        p.drawText(exp916, Qt::AlignCenter, "9:16");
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
            renderNodeTextField(p, node, "content", textController);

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
            p.drawText(QRectF(batchBox.left() + 10.0f, batchBox.top() + 22.0f, contentW - 20.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, node.isBatchApiMode() ? "⏳ Batch API Active (Delayed ~24h, -50% cost)" : "Standard generation — immediate requests");

            // 7. Bottom Action Row
            QRectF genBtn(10, actionRowY, contentW - 40.0f, actionRowH);
            p.setPen(Qt::NoPen);
            if (node.isGenerating()) {
                p.setBrush(QColor(225, 29, 72));
                p.drawRoundedRect(genBtn, 6.0, 6.0);
                p.setFont(makeNodeFont(9.0f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(genBtn, Qt::AlignCenter, "🛑 Cancel Generation");
            } else {
                p.setBrush(node.isBatchApiMode() ? QColor(8, 145, 178) : QColor(2, 132, 199));
                p.drawRoundedRect(genBtn, 6.0, 6.0);
                p.setFont(makeNodeFont(9.0f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(genBtn, Qt::AlignCenter, node.isBatchApiMode() ? "Generate Image (Batch)" : "Generate Image");
            }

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

        case Canvas::NodeKind::ComfyWorkflow: {
            std::string wfName = node.getProperty("comfy_workflow_name", "");
            if (wfName.empty()) wfName = "No Workflow Loaded";

            float barH = 24.0f;
            QRectF barRect(10, contentY, contentW, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(barRect, 4.0, 4.0);

            p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(QRectF(16, contentY, contentW - 70.0f, barH), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(wfName));

            // Status Pill on top-right of bar
            std::string status = node.getProperty("comfy_status", "idle");
            QColor stBg = (status == "running" || node.isGenerating()) ? QColor(2, 132, 199) :
                          (status == "done" || status == "completed") ? QColor(16, 185, 129) :
                          (status == "failed" || status == "error") ? QColor(239, 68, 68) : QColor(51, 65, 85);
            QString stText = (status == "running" || node.isGenerating()) ? "RUNNING" :
                             (status == "done" || status == "completed") ? "READY" :
                             (status == "failed" || status == "error") ? "ERROR" : "IDLE";
            float stW = 54.0f;
            QRectF stRect(10 + contentW - stW - 4.0f, contentY + 3.0f, stW, barH - 6.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(stBg);
            p.drawRoundedRect(stRect, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(stRect, Qt::AlignCenter, stText);

            // Action Buttons at bottom
            float btnH = 28.0f;
            float btnY = nh - 12.0f - btnH;
            QRectF runBtn(10, btnY, (contentW - 8.0f) * 0.65f, btnH);
            p.setBrush(QColor(16, 185, 129));
            p.drawRoundedRect(runBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(runBtn, Qt::AlignCenter, "⚡ Run Comfy");

            QRectF cfgBtn(runBtn.right() + 8.0f, btnY, contentW - runBtn.width() - 8.0f, btnH);
            p.setBrush(QColor(30, 41, 59));
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.drawRoundedRect(cfgBtn, 5.0, 5.0);
            p.setPen(QColor(226, 232, 240));
            p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
            p.drawText(cfgBtn, Qt::AlignCenter, "⚙️ Inspect");

            // Central Preview / Information Area
            float previewY = contentY + barH + 6.0f;
            float previewH = std::max(50.0f, btnY - previewY - 6.0f);
            QRectF previewRect(10, previewY, contentW, previewH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(previewRect, 5.0, 5.0);

            std::string outImg = node.getOutputImagePath();
            if (!outImg.empty() && QFile::exists(QString::fromStdString(outImg))) {
                QImage preview(QString::fromStdString(outImg));
                if (!preview.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(previewRect.adjusted(1, 1, -1, -1), 4.0, 4.0);
                    p.setClipPath(clip);
                    QImage scaled = preview.scaled(previewRect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        previewRect.x() + (previewRect.width() - scaled.width()) * 0.5f,
                        previewRect.y() + (previewRect.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.5f));
                p.setPen(QColor(100, 116, 139));
                p.drawText(previewRect, Qt::AlignCenter, "Double-click to open Comfy Inspector");
            }
            break;
        }

        case Canvas::NodeKind::GeminiChat: {
            Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(node);

            // 1. Sub-header bar: Persona Tabs + Model Switch
            float subHeaderY = contentY;
            float subHeaderH = 30.0f;
            float modelW = 64.0f;
            float tabsW = contentW - modelW - 8.0f;
            QRectF tabsRect(10.0f, subHeaderY, tabsW, subHeaderH);

            p.setPen(QPen(QColor(51, 65, 85, 160), 1.0));
            p.setBrush(QColor(15, 23, 42, 220));
            p.drawRoundedRect(tabsRect, 5.0, 5.0);

            const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
            float tabItemW = tabsW / std::max(1.0f, static_cast<float>(personas.size()));
            for (size_t i = 0; i < personas.size(); ++i) {
                const auto& pers = personas[i];
                QRectF itemRect(tabsRect.left() + i * tabItemW, subHeaderY + 2.0f, tabItemW, subHeaderH - 4.0f);
                bool isActive = (state.style == pers.id);
                if (isActive) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(51, 65, 85));
                    p.drawRoundedRect(itemRect.adjusted(2.0, 1.0, -2.0, -1.0), 3.0, 3.0);
                    p.setFont(makeNodeFont(7.5f, QFont::Bold));
                    p.setPen(QColor(16, 185, 129));
                } else {
                    p.setFont(makeNodeFont(7.0f, QFont::Normal));
                    p.setPen(QColor(148, 163, 184));
                }
                QString labelStr = QString::fromStdString(pers.label);
                if (labelStr == "Developer") labelStr = "Dev";
                else if (labelStr == "YouTube") labelStr = "YT";
                p.drawText(itemRect, Qt::AlignCenter, labelStr);
            }

            // Draw model toggle switch
            QRectF modelRect(tabsRect.right() + 8.0f, subHeaderY, modelW, subHeaderH);
            p.setPen(QPen(QColor(51, 65, 85, 160), 1.0));
            p.setBrush(QColor(15, 23, 42, 220));
            p.drawRoundedRect(modelRect, 5.0, 5.0);

            bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
            QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelW - 4.0f) * 0.5f, subHeaderH - 4.0f);
            QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelW - 4.0f) * 0.5f, subHeaderH - 4.0f);

            p.setPen(Qt::NoPen);
            if (isFlash) {
                p.setBrush(QColor(16, 185, 129));
                p.drawRoundedRect(flashPill, 3.0, 3.0);
            } else {
                p.setBrush(QColor(139, 92, 246));
                p.drawRoundedRect(proPill, 3.0, 3.0);
            }

            p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
            p.setPen(isFlash ? Qt::white : QColor(148, 163, 184));
            p.drawText(flashPill, Qt::AlignCenter, "⚡Flash");

            p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
            p.setPen(!isFlash ? Qt::white : QColor(148, 163, 184));
            p.drawText(proPill, Qt::AlignCenter, "⭐Pro");

            // 2. Composer Geometry
            float composerH = 92.0f;
            float composerY = nh - composerH - 12.0f;
            QRectF composerRect(10.0f, composerY, contentW, composerH);

            p.setPen(QPen(node.isTextEditing() ? QColor(16, 185, 129) : QColor(47, 59, 82), 1.2));
            p.setBrush(QColor(24, 32, 47));
            p.drawRoundedRect(composerRect, 6.0, 6.0);

            // Action buttons on right of composer
            float btnW = 28.0f;
            float btnColX = composerRect.right() - btnW - 6.0f;
            float btnYStart = composerRect.top() + 4.0f;
            float btnH = 18.0f;
            float btnGap = 3.0f;

            QRectF pasteBtn(btnColX, btnYStart, btnW, btnH);
            QRectF attachBtn(btnColX, btnYStart + (btnH + btnGap), btnW, btnH);
            QRectF searchBtn(btnColX, btnYStart + (btnH + btnGap) * 2.0f, btnW, btnH);
            QRectF sendBtn(btnColX, btnYStart + (btnH + btnGap) * 3.0f, btnW, btnH);

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(pasteBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f));
            p.setPen(QColor(203, 213, 225));
            p.drawText(pasteBtn, Qt::AlignCenter, "📋");

            bool hasAtts = !state.attachments.empty();
            p.setBrush(hasAtts ? QColor(16, 185, 129, 140) : QColor(30, 41, 59));
            p.drawRoundedRect(attachBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f));
            p.setPen(hasAtts ? Qt::white : QColor(203, 213, 225));
            p.drawText(attachBtn, Qt::AlignCenter, hasAtts ? QString::number(state.attachments.size()) : "📎");

            p.setBrush(state.useSearch ? QColor(37, 99, 235) : QColor(30, 41, 59));
            p.drawRoundedRect(searchBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f));
            p.setPen(state.useSearch ? Qt::white : QColor(148, 163, 184));
            p.drawText(searchBtn, Qt::AlignCenter, "🌐");

            bool canSend = !node.isGenerating() && (!state.currentInput.empty() || !state.attachments.empty());
            p.setBrush(node.isGenerating() ? QColor(51, 65, 85) : (canSend ? QColor(16, 185, 129) : QColor(30, 41, 59)));
            p.drawRoundedRect(sendBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(canSend ? Qt::white : QColor(100, 116, 139));
            p.drawText(sendBtn, Qt::AlignCenter, "➤");

            // 3. Render in-node text field for chat input
            renderNodeTextField(p, node, "chat_input", textController);

            // 4. Message List Area
            float msgListY = subHeaderY + subHeaderH + 6.0f;
            float msgListH = composerY - msgListY - 6.0f;
            QRectF msgListRect(10.0f, msgListY, contentW, msgListH);

            p.setPen(QPen(QColor(30, 41, 59), 1.0));
            p.setBrush(QColor(15, 23, 42, 160));
            p.drawRoundedRect(msgListRect, 5.0, 5.0);

            if (state.messages.empty()) {
                p.setFont(makeNodeFont(9.0f, QFont::DemiBold));
                p.setPen(QColor(100, 116, 139));
                QRectF emptyIconRect(msgListRect.left(), msgListRect.top() + msgListH * 0.30f, contentW, 24.0f);
                p.drawText(emptyIconRect, Qt::AlignCenter, "💬 " + QString::fromStdString(state.style).toUpper() + " CHAT");
                p.setFont(makeNodeFont(7.5f));
                QRectF emptyTipRect(msgListRect.left(), emptyIconRect.bottom() + 4.0f, contentW, 20.0f);
                p.drawText(emptyTipRect, Qt::AlignCenter, "Type your query below or connect an upstream text node.");
            } else {
                p.save();
                p.setClipRect(msgListRect.adjusted(2, 2, -2, -2));

                QFont userFont = makeNodeFont(8.0f);
                QFont assistantFont = makeNodeFont(8.0f);
                QFontMetrics ufm(userFont);
                QFontMetrics afm(assistantFont);

                float totalH = 0.0f;
                struct MeasuredMsg {
                    bool isUser;
                    QString text;
                    QString promptBlock;
                    QString groundingText;
                    QRectF rect;
                };
                std::vector<MeasuredMsg> measured;

                for (const auto& msg : state.messages) {
                    MeasuredMsg mm;
                    mm.isUser = (msg.role == "user");
                    mm.text = QString::fromStdString(msg.content);
                    std::string pb = Core::Chat::ChatNodeState::extractPromptBlock(msg.content);
                    if (!pb.empty()) mm.promptBlock = QString::fromStdString(pb);
                    if (!msg.groundingSources.empty()) {
                        mm.groundingText = "Sources: " + QString::fromStdString(msg.groundingSources[0]);
                        if (msg.groundingSources.size() > 1) mm.groundingText += QString(" (+%1 more)").arg(msg.groundingSources.size() - 1);
                    }

                    float maxBubbleW = contentW * (mm.isUser ? 0.80f : 0.88f);
                    const auto& fm = mm.isUser ? ufm : afm;
                    QRect bound = fm.boundingRect(QRect(0, 0, static_cast<int>(maxBubbleW - 16.0f), 10000), Qt::TextWordWrap, mm.text);
                    float bH = std::max(22.0f, static_cast<float>(bound.height()) + 14.0f);
                    if (!mm.promptBlock.isEmpty()) bH += 48.0f;
                    if (!mm.groundingText.isEmpty()) bH += 18.0f;

                    float bW = std::clamp(static_cast<float>(bound.width()) + 18.0f, 60.0f, maxBubbleW);
                    float bX = mm.isUser ? (msgListRect.right() - 8.0f - bW) : (msgListRect.left() + 8.0f);
                    mm.rect = QRectF(bX, 0.0f, bW, bH);
                    totalH += bH + 6.0f;
                    measured.push_back(mm);
                }

                if (node.isGenerating()) {
                    totalH += 28.0f;
                }

                float maxScroll = std::max(0.0f, totalH - msgListH + 12.0f);
                float scrollY = std::clamp(state.scrollOffsetY, 0.0f, maxScroll);
                float curY = msgListRect.top() + 6.0f - scrollY;

                for (auto& mm : measured) {
                    mm.rect.moveTop(curY);
                    if (mm.rect.bottom() >= msgListRect.top() && mm.rect.top() <= msgListRect.bottom()) {
                        p.setPen(mm.isUser ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
                        p.setBrush(mm.isUser ? QColor(16, 185, 129) : QColor(30, 41, 59));
                        p.drawRoundedRect(mm.rect, 6.0, 6.0);

                        p.setFont(mm.isUser ? userFont : assistantFont);
                        p.setPen(mm.isUser ? Qt::white : QColor(241, 245, 249));
                        QRectF textRect = mm.rect.adjusted(8.0, 6.0, -8.0, -6.0);
                        if (!mm.promptBlock.isEmpty()) textRect.setHeight(textRect.height() - 48.0f);
                        if (!mm.groundingText.isEmpty()) textRect.setHeight(textRect.height() - 18.0f);
                        p.drawText(textRect, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, mm.text);

                        if (!mm.promptBlock.isEmpty()) {
                            QRectF pbRect(mm.rect.left() + 6.0f, mm.rect.bottom() - (mm.groundingText.isEmpty() ? 44.0f : 62.0f), mm.rect.width() - 12.0f, 40.0f);
                            p.setPen(QPen(QColor(16, 185, 129, 200), 1.0));
                            p.setBrush(QColor(15, 23, 42));
                            p.drawRoundedRect(pbRect, 4.0, 4.0);

                            p.setFont(makeNodeFont(6.5f, QFont::Bold));
                            p.setPen(QColor(16, 185, 129));
                            p.drawText(QRectF(pbRect.left() + 6.0f, pbRect.top() + 2.0f, pbRect.width() - 12.0f, 12.0f), Qt::AlignLeft, "PROMPT OUTPUT");

                            p.setFont(makeNodeFont(7.0f));
                            p.setPen(QColor(226, 232, 240));
                            p.drawText(QRectF(pbRect.left() + 6.0f, pbRect.top() + 14.0f, pbRect.width() - 12.0f, 24.0f), Qt::TextWordWrap | Qt::AlignLeft, mm.promptBlock);
                        }

                        if (!mm.groundingText.isEmpty()) {
                            QRectF gRect(mm.rect.left() + 6.0f, mm.rect.bottom() - 16.0f, mm.rect.width() - 12.0f, 14.0f);
                            p.setFont(makeNodeFont(6.5f));
                            p.setPen(QColor(56, 189, 248));
                            p.drawText(gRect, Qt::AlignLeft | Qt::AlignVCenter, mm.groundingText);
                        }
                    }
                    curY += mm.rect.height() + 6.0f;
                }

                if (node.isGenerating()) {
                    QRectF indRect(msgListRect.left() + 8.0f, curY, 60.0f, 22.0f);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(30, 41, 59));
                    p.drawRoundedRect(indRect, 6.0, 6.0);

                    p.setFont(makeNodeFont(8.0f, QFont::Bold));
                    p.setPen(QColor(16, 185, 129));
                    p.drawText(indRect, Qt::AlignCenter, "• • •");
                }

                p.restore();
            }
            break;
        }

        case Canvas::NodeKind::Note: {
            auto state = Core::Text::NoteNodeState::fromNode(node);

            // Top tab bar
            float tabY = contentY;
            float tabH = 22.0f;
            float tabW = (nw - 24.0f) * 0.5f;

            QRectF noteTabRect(12.0f, tabY, tabW, tabH);
            QRectF refTabRect(noteTabRect.right(), tabY, tabW, tabH);

            bool isNoteActive = (state.activeTab != "reference");
            p.setPen(Qt::NoPen);
            p.setBrush(isNoteActive ? QColor(217, 119, 6) : QColor(30, 41, 59));
            p.drawRoundedRect(noteTabRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, isNoteActive ? QFont::Bold : QFont::Normal));
            p.setPen(isNoteActive ? Qt::white : QColor(148, 163, 184));
            p.drawText(noteTabRect, Qt::AlignCenter, "📝 Note");

            p.setBrush(!isNoteActive ? QColor(217, 119, 6) : QColor(30, 41, 59));
            p.drawRoundedRect(refTabRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, !isNoteActive ? QFont::Bold : QFont::Normal));
            p.setPen(!isNoteActive ? Qt::white : QColor(148, 163, 184));
            p.drawText(refTabRect, Qt::AlignCenter, QString("🖼️ References (%1)").arg(state.references.size()));

            if (isNoteActive) {
                renderNodeTextField(p, node, "content", textController);
            } else {
                // Render references gallery
                float refAreaY = tabY + tabH + 6.0f;
                float refAreaH = nh - refAreaY - 12.0f;
                QRectF refArea(12.0f, refAreaY, nw - 24.0f, refAreaH);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42));
                p.drawRoundedRect(refArea, 6.0, 6.0);

                if (state.references.empty()) {
                    p.setFont(makeNodeFont(8.0f, QFont::Normal));
                    p.setPen(QColor(100, 116, 139));
                    p.drawText(refArea, Qt::AlignCenter, "No references added.\nDrop images or connect Sequence Prompts.");
                } else {
                    float curRefY = refArea.top() + 6.0f;
                    for (size_t i = 0; i < state.references.size() && curRefY + 38.0f <= refArea.bottom(); ++i) {
                        const auto& item = state.references[i];
                        QRectF rowR(refArea.left() + 6.0f, curRefY, refArea.width() - 12.0f, 36.0f);
                        p.setPen(QPen(QColor(47, 59, 82), 1.0));
                        p.setBrush(QColor(30, 41, 59));
                        p.drawRoundedRect(rowR, 4.0, 4.0);

                        QRectF imgR(rowR.left() + 4.0f, rowR.top() + 4.0f, 28.0f, 28.0f);
                        if (!item.image.empty() && QFile::exists(QString::fromStdString(item.image))) {
                            QPixmap rpix(QString::fromStdString(item.image));
                            if (!rpix.isNull()) {
                                p.drawPixmap(imgR.toRect(), rpix.scaled(28, 28, Qt::KeepAspectRatio));
                            }
                        } else {
                            p.setPen(QPen(QColor(71, 85, 105), 1.0));
                            p.setBrush(QColor(15, 23, 42));
                            p.drawRect(imgR);
                        }

                        p.setFont(makeNodeFont(7.5f, QFont::Normal));
                        p.setPen(QColor(226, 232, 240));
                        p.drawText(QRectF(imgR.right() + 8.0f, rowR.top(), rowR.width() - 44.0f, rowR.height()), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(item.caption.empty() ? "(untitled)" : item.caption));
                        curRefY += 40.0f;
                    }
                }
            }
            break;
        }

        case Canvas::NodeKind::PromptProcessor: {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(node);
            auto fields = Canvas::NodeLayout::getTextFields(node);
            QRectF inputRect, outputRect;
            for (const auto& f : fields) {
                if (f.fieldKey == "content") inputRect = f.bounds;
                else if (f.fieldKey == "instructions") outputRect = f.bounds;
            }

            // Input section label and action buttons
            QRectF inLabelRect(12.0f, inputRect.top() - 18.0f, nw - 70.0f, 16.0f);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(inLabelRect, Qt::AlignLeft | Qt::AlignVCenter, "INPUT PROMPTS");

            // Random word button: [🎲]
            QRectF randomBtnRect(nw - 54.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(randomBtnRect, 3.0, 3.0);
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(Qt::white);
            p.drawText(randomBtnRect, Qt::AlignCenter, "🎲");

            // Paste button: [📋]
            QRectF pasteBtnRect(nw - 32.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(pasteBtnRect, 3.0, 3.0);
            p.drawText(pasteBtnRect, Qt::AlignCenter, "📋");

            // Render input text field
            renderNodeTextField(p, node, "content", textController);

            // Output section label and action buttons
            QRectF outLabelRect(12.0f, outputRect.top() - 18.0f, nw - 70.0f, 16.0f);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(outLabelRect, Qt::AlignLeft | Qt::AlignVCenter, "ENHANCED RESULT");

            // Copy button: [📋]
            QRectF copyBtnRect(nw - 54.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(Qt::white);
            p.drawText(copyBtnRect, Qt::AlignCenter, "📋");

            // Save to Library button: [💾]
            QRectF saveBtnRect(nw - 32.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(saveBtnRect, 3.0, 3.0);
            p.drawText(saveBtnRect, Qt::AlignCenter, "💾");

            // Render output text field
            renderNodeTextField(p, node, "instructions", textController);

            // Checkboxes row: Safe Prompt and Technical Details
            float chkY = outputRect.bottom() + 6.0f;
            QRectF safeChkRect(12.0f, chkY, 14.0f, 14.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(state.safePrompt ? QColor(16, 185, 129) : QColor(30, 41, 59));
            p.drawRoundedRect(safeChkRect, 3.0, 3.0);
            if (state.safePrompt) {
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(safeChkRect, Qt::AlignCenter, "✓");
            }
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(30.0f, chkY - 1.0f, 85.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Safe Prompt");

            QRectF techChkRect(125.0f, chkY, 14.0f, 14.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(state.technicalPrompt ? QColor(99, 102, 241) : QColor(30, 41, 59));
            p.drawRoundedRect(techChkRect, 3.0, 3.0);
            if (state.technicalPrompt) {
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(techChkRect, Qt::AlignCenter, "✓");
            }
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(143.0f, chkY - 1.0f, 100.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Technical Details");

            // Bottom Action Bar:
            float barY = nh - 42.0f;
            float barH = 32.0f;

            // Flash / Pro model toggle
            QRectF modelRect(12.0f, barY, 80.0f, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(modelRect, 5.0, 5.0);

            bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
            QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);
            QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);

            p.setPen(Qt::NoPen);
            if (isFlash) {
                p.setBrush(QColor(99, 102, 241));
                p.drawRoundedRect(flashPill, 3.0, 3.0);
            } else {
                p.setBrush(QColor(139, 92, 246));
                p.drawRoundedRect(proPill, 3.0, 3.0);
            }
            p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
            p.setPen(isFlash ? Qt::white : QColor(148, 163, 184));
            p.drawText(flashPill, Qt::AlignCenter, "Flash");

            p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
            p.setPen(!isFlash ? Qt::white : QColor(148, 163, 184));
            p.drawText(proPill, Qt::AlignCenter, "Pro");

            // Enhance button
            float chainBtnW = 32.0f;
            float enhBtnX = modelRect.right() + 6.0f;
            float enhBtnW = nw - enhBtnX - chainBtnW - 18.0f;
            QRectF enhBtnRect(enhBtnX, barY, enhBtnW, barH);

            bool isBusy = (node.getProperty("is_enhancing", "false") == "true");
            p.setPen(Qt::NoPen);
            p.setBrush(isBusy ? QColor(71, 85, 105) : QColor(99, 102, 241));
            p.drawRoundedRect(enhBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(enhBtnRect, Qt::AlignCenter, isBusy ? "⏳ Enhancing..." : "✨ Enhance Prompt");

            // Chain forward button
            QRectF chainBtnRect(nw - chainBtnW - 12.0f, barY, chainBtnW, barH);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(2, 132, 199));
            p.drawRoundedRect(chainBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(10.0f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(chainBtnRect, Qt::AlignCenter, "➔");
            break;
        }

        case Canvas::NodeKind::Translator: {
            auto state = Core::Text::TranslatorNodeState::fromNode(node);
            auto fields = Canvas::NodeLayout::getTextFields(node);
            QRectF inputRect, outputRect;
            for (const auto& f : fields) {
                if (f.fieldKey == "content") inputRect = f.bounds;
                else if (f.fieldKey == "translated_text") outputRect = f.bounds;
            }

            // Top action bar (y = 40, h = 28)
            float barY = 40.0f;
            float barH = 28.0f;

            // Target language dropdown pill
            const auto* langInfo = Core::Text::TranslatorNodeState::findLanguage(state.targetLanguage);
            QString langLabel = langInfo ? QString("%1 %2 ▾").arg(QString::fromStdString(langInfo->flag), QString::fromStdString(langInfo->code.substr(0, 2)).toUpper()) : QString::fromStdString(state.targetLanguage).toUpper() + " ▾";
            QRectF langRect(12.0f, barY, 82.0f, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(langRect, 5.0, 5.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(226, 232, 240));
            p.drawText(langRect, Qt::AlignCenter, langLabel);

            // Model toggle: Flash / Pro
            QRectF modelRect(langRect.right() + 6.0f, barY, 80.0f, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(modelRect, 5.0, 5.0);

            bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
            QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);
            QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);

            p.setPen(Qt::NoPen);
            p.setBrush(isFlash ? QColor(37, 99, 235) : QColor(139, 92, 246));
            p.drawRoundedRect(isFlash ? flashPill : proPill, 3.0, 3.0);

            p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
            p.setPen(isFlash ? Qt::white : QColor(148, 163, 184));
            p.drawText(flashPill, Qt::AlignCenter, "Flash");

            p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
            p.setPen(!isFlash ? Qt::white : QColor(148, 163, 184));
            p.drawText(proPill, Qt::AlignCenter, "Pro");

            // Paste button [📋]
            QRectF pasteBtnRect(modelRect.right() + 6.0f, barY, 28.0f, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(pasteBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(Qt::white);
            p.drawText(pasteBtnRect, Qt::AlignCenter, "📋");

            // Translate button
            float transBtnX = pasteBtnRect.right() + 6.0f;
            float transBtnW = nw - transBtnX - 12.0f;
            QRectF transBtnRect(transBtnX, barY, transBtnW, barH);

            bool isBusy = (node.getProperty("is_translating", "false") == "true");
            p.setPen(Qt::NoPen);
            p.setBrush(isBusy ? QColor(71, 85, 105) : QColor(37, 99, 235));
            p.drawRoundedRect(transBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(transBtnRect, Qt::AlignCenter, isBusy ? "⏳ Translating..." : "🌐 Translate");

            // Source section label and clear button
            QRectF inLabelRect(12.0f, inputRect.top() - 18.0f, nw - 50.0f, 16.0f);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(inLabelRect, Qt::AlignLeft | Qt::AlignVCenter, "SOURCE TEXT");

            // Clear button [✖]
            QRectF clearBtnRect(nw - 30.0f, inputRect.top() - 18.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(clearBtnRect, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(203, 213, 225));
            p.drawText(clearBtnRect, Qt::AlignCenter, "✖");

            // Render source text field
            renderNodeTextField(p, node, "content", textController);

            // Output section label and copy button
            QRectF outLabelRect(12.0f, outputRect.top() - 18.0f, nw - 50.0f, 16.0f);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(outLabelRect, Qt::AlignLeft | Qt::AlignVCenter, "TRANSLATED TEXT");

            // Copy button [📋]
            QRectF copyBtnRect(nw - 30.0f, outputRect.top() - 18.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(Qt::white);
            p.drawText(copyBtnRect, Qt::AlignCenter, "📋");

            // Render output text field
            renderNodeTextField(p, node, "translated_text", textController);
            break;
        }

        case Canvas::NodeKind::PromptSanitizer: {
            auto fields = Canvas::NodeLayout::getTextFields(node);
            QRectF boxRect;
            for (const auto& f : fields) {
                if (f.fieldKey == "content") boxRect = f.bounds;
            }

            // Copy button at top-right of box
            QRectF copyBtnRect(nw - 32.0f, boxRect.top() + 4.0f, 18.0f, 18.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.setPen(Qt::white);
            p.drawText(copyBtnRect, Qt::AlignCenter, "📋");

            // Render content text field
            renderNodeTextField(p, node, "content", textController);

            // Bottom Sanitize Button
            float btnY = nh - 42.0f;
            float btnH = 32.0f;
            QRectF sanBtnRect(12.0f, btnY, nw - 24.0f, btnH);

            bool isBusy = (node.getProperty("is_sanitizing", "false") == "true");
            p.setPen(Qt::NoPen);
            p.setBrush(isBusy ? QColor(71, 85, 105) : QColor(8, 145, 178));
            p.drawRoundedRect(sanBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(sanBtnRect, Qt::AlignCenter, isBusy ? "⏳ Sanitizing..." : "🛡️ Sanitize Prompt");
            break;
        }

        case Canvas::NodeKind::PromptAnalyzer: {
            auto state = Core::Text::PromptAnalyzerNodeState::fromNode(node);
            auto fields = Canvas::NodeLayout::getTextFields(node);

            const char* titles[] = {"ENVIRONMENT", "CHARACTERS", "ACTION", "EMOTION", "STYLE"};
            const char* keys[] = {"environment", "characters", "action", "emotion", "style"};

            for (size_t i = 0; i < 5 && i < fields.size(); ++i) {
                const auto& f = fields[i];
                QRectF labelRect(12.0f, f.bounds.top() - 17.0f, nw - 64.0f, 15.0f);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(QColor(148, 163, 184));
                p.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter, titles[i]);

                // Copy button [📋]
                QRectF copyBtnRect(nw - 48.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
                p.setFont(makeNodeFont(7.5f, QFont::Normal));
                p.setPen(Qt::white);
                p.drawText(copyBtnRect, Qt::AlignCenter, "📋");

                // Save button [💾]
                QRectF saveBtnRect(nw - 28.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(saveBtnRect, 3.0, 3.0);
                p.drawText(saveBtnRect, Qt::AlignCenter, "💾");

                renderNodeTextField(p, node, keys[i], textController);
            }

            // Soft Prompt Checkbox
            float chkY = nh - 68.0f;
            QRectF softChkRect(12.0f, chkY, 14.0f, 14.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(state.softPrompt ? QColor(139, 92, 246) : QColor(30, 41, 59));
            p.drawRoundedRect(softChkRect, 3.0, 3.0);
            if (state.softPrompt) {
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(softChkRect, Qt::AlignCenter, "✓");
            }
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(30.0f, chkY - 1.0f, 180.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Soft Prompt (Мягкий промпт)");

            // Bottom Analyze Button
            float btnY = nh - 42.0f;
            float btnH = 32.0f;
            QRectF anzBtnRect(12.0f, btnY, nw - 24.0f, btnH);

            bool isBusy = (node.getProperty("is_analyzing", "false") == "true");
            p.setPen(Qt::NoPen);
            p.setBrush(isBusy ? QColor(71, 85, 105) : QColor(139, 92, 246));
            p.drawRoundedRect(anzBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(anzBtnRect, Qt::AlignCenter, isBusy ? "⏳ Analyzing..." : "🔍 Analyze Prompt");
            break;
        }

        case Canvas::NodeKind::ImageAnalyzer: {
            auto state = Core::Text::ImageAnalyzerNodeState::fromNode(node);
            auto fields = Canvas::NodeLayout::getTextFields(node);
            QRectF descRect;
            for (const auto& f : fields) {
                if (f.fieldKey == "content") descRect = f.bounds;
            }

            // Image Preview Slot (top)
            float imgY = contentY;
            float imgH = 130.0f;
            QRectF imgBox(12.0f, imgY, nw - 24.0f, imgH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(24, 32, 47));
            p.drawRoundedRect(imgBox, 6.0, 6.0);

            // Draw image if available
            bool hasImage = false;
            std::string imgPath = state.imagePath.empty() ? node.getImagePathA() : state.imagePath;
            if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                QPixmap pix(QString::fromStdString(imgPath));
                if (!pix.isNull()) {
                    hasImage = true;
                    QPixmap scaled = pix.scaled(imgBox.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF drawRect(
                        imgBox.left() + (imgBox.width() - scaled.width()) * 0.5f,
                        imgBox.top() + (imgBox.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawPixmap(drawRect.topLeft(), scaled);
                }
            }

            if (!hasImage) {
                p.setFont(makeNodeFont(8.0f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(imgBox, Qt::AlignCenter, "📷 Click or drop image here");
            } else {
                // Overlay hover buttons for copy and clear
                QRectF copyImgBtn(imgBox.right() - 44.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42, 200));
                p.drawRoundedRect(copyImgBtn, 3.0, 3.0);
                p.setFont(makeNodeFont(7.5f, QFont::Normal));
                p.setPen(Qt::white);
                p.drawText(copyImgBtn, Qt::AlignCenter, "📋");

                QRectF clearImgBtn(imgBox.right() - 22.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42, 200));
                p.drawRoundedRect(clearImgBtn, 3.0, 3.0);
                p.drawText(clearImgBtn, Qt::AlignCenter, "✖");
            }

            // Action Buttons under Image
            float btnRowY = imgBox.bottom() + 6.0f;
            float btnRowH = 26.0f;
            float btnW = (nw - 30.0f) * 0.5f;

            QRectF anzBtnRect(12.0f, btnRowY, btnW, btnRowH);
            bool isBusy = (node.getProperty("is_analyzing", "false") == "true");
            p.setPen(Qt::NoPen);
            p.setBrush(isBusy ? QColor(71, 85, 105) : QColor(217, 119, 6));
            p.drawRoundedRect(anzBtnRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(anzBtnRect, Qt::AlignCenter, isBusy ? "⏳ Analyzing..." : "🔍 Analyze Image");

            QRectF ocrBtnRect(anzBtnRect.right() + 6.0f, btnRowY, btnW, btnRowH);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(67, 56, 202));
            p.drawRoundedRect(ocrBtnRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(ocrBtnRect, Qt::AlignCenter, "📝 Image to Text");

            // Prompt Label & Actions
            QRectF descLabelRect(12.0f, descRect.top() - 17.0f, nw - 64.0f, 15.0f);
            p.setFont(makeNodeFont(7.0f, QFont::Bold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(descLabelRect, Qt::AlignLeft | Qt::AlignVCenter, "PROMPT DESCRIPTION");

            // Copy button [📋]
            QRectF copyBtnRect(nw - 48.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(Qt::white);
            p.drawText(copyBtnRect, Qt::AlignCenter, "📋");

            // Save button [💾]
            QRectF saveBtnRect(nw - 28.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(saveBtnRect, 3.0, 3.0);
            p.drawText(saveBtnRect, Qt::AlignCenter, "💾");

            renderNodeTextField(p, node, "content", textController);

            // Soft Prompt Checkbox
            float chkY = nh - 66.0f;
            QRectF softChkRect(12.0f, chkY, 14.0f, 14.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(state.softPrompt ? QColor(217, 119, 6) : QColor(30, 41, 59));
            p.drawRoundedRect(softChkRect, 3.0, 3.0);
            if (state.softPrompt) {
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(softChkRect, Qt::AlignCenter, "✓");
            }
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(203, 213, 225));
            p.drawText(QRectF(30.0f, chkY - 1.0f, 180.0f, 16.0f), Qt::AlignLeft | Qt::AlignVCenter, "Soft Prompt (Мягкий промпт)");

            // Bottom Chain Button: "➔ Analyze Prompt (Chain)"
            float chainY = nh - 40.0f;
            float chainH = 30.0f;
            QRectF chainBtnRect(12.0f, chainY, nw - 24.0f, chainH);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(139, 92, 246));
            p.drawRoundedRect(chainBtnRect, 4.0, 4.0);
            p.setFont(makeNodeFont(8.0f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(chainBtnRect, Qt::AlignCenter, "➔ Analyze Prompt (Chain)");
            break;
        }

        case Canvas::NodeKind::DataReader: {
            auto state = Core::Text::DataReaderNodeState::fromNode(node);
            auto fields = Canvas::NodeLayout::getTextFields(node);
            QRectF textRect;
            for (const auto& f : fields) {
                if (f.fieldKey == "content") textRect = f.bounds;
            }

            // Top preview frame: Multiple images / media stats (h=165)
            QRectF mediaBox(12.0f, contentY, nw - 24.0f, 165.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(mediaBox, 6.0, 6.0);

            // Header info inside media box
            QRectF infoBar(mediaBox.left() + 6.0f, mediaBox.top() + 4.0f, mediaBox.width() - 12.0f, 18.0f);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(QColor(45, 212, 191));
            p.drawText(infoBar, Qt::AlignLeft | Qt::AlignVCenter, QString("Изображений: %1").arg(state.images.size()));

            if (!state.images.empty()) {
                int curIdx = std::clamp(state.selectedImageIndex, 0, static_cast<int>(state.images.size()) - 1);
                QString curImg = QString::fromStdString(state.images[curIdx]);
                if (QFile::exists(curImg)) {
                    QPixmap pix(curImg);
                    if (!pix.isNull()) {
                        QRectF previewArea(mediaBox.left() + 6.0f, mediaBox.top() + 24.0f, mediaBox.width() - 12.0f, 90.0f);
                        QPixmap scaled = pix.scaled(previewArea.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        QRectF drawR(
                            previewArea.left() + (previewArea.width() - scaled.width()) * 0.5f,
                            previewArea.top() + (previewArea.height() - scaled.height()) * 0.5f,
                            scaled.width(), scaled.height()
                        );
                        p.drawPixmap(drawR.topLeft(), scaled);

                        // Dimensions overlay
                        p.setFont(makeNodeFont(6.5f, QFont::Normal));
                        p.setPen(QColor(148, 163, 184));
                        p.drawText(infoBar, Qt::AlignRight | Qt::AlignVCenter, QString("%1 × %2 px").arg(pix.width()).arg(pix.height()));
                    }
                }

                // Thumbnail carousel strip (h=38)
                float thumbY = mediaBox.bottom() - 44.0f;
                float thumbX = mediaBox.left() + 6.0f;
                for (size_t i = 0; i < state.images.size() && i < 6; ++i) {
                    QRectF tr(thumbX, thumbY, 36.0f, 36.0f);
                    bool isSel = (static_cast<int>(i) == curIdx);
                    p.setPen(isSel ? QPen(QColor(45, 212, 191), 1.5) : QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(30, 41, 59));
                    p.drawRoundedRect(tr, 3.0, 3.0);
                    QString thumbImg = QString::fromStdString(state.images[i]);
                    if (QFile::exists(thumbImg)) {
                        QPixmap tpix(thumbImg);
                        if (!tpix.isNull()) {
                            p.drawPixmap(tr.adjusted(2, 2, -2, -2).toRect(), tpix.scaled(32, 32, Qt::KeepAspectRatioByExpanding));
                        }
                    }
                    thumbX += 40.0f;
                }
            } else {
                p.setFont(makeNodeFont(8.0f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                p.drawText(mediaBox, Qt::AlignCenter, "No incoming data / images");
            }

            // Render text field
            renderNodeTextField(p, node, "content", textController);

            // Bottom Read Data Button
            float btnY = nh - 42.0f;
            float btnH = 32.0f;
            QRectF readBtnRect(12.0f, btnY, nw - 24.0f, btnH);

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(13, 148, 136));
            p.drawRoundedRect(readBtnRect, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(readBtnRect, Qt::AlignCenter, "📊 Read Data");
            break;
        }

        case Canvas::NodeKind::RerouteDot: {
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            QRectF dotRect(4.0f, 4.0f, nw - 8.0f, nh - 8.0f);
            QRadialGradient grad(dotRect.center(), dotRect.width() * 0.5f);
            grad.setColorAt(0.0, QColor(99, 102, 241, 240));
            grad.setColorAt(0.7, QColor(79, 70, 229, 220));
            grad.setColorAt(1.0, QColor(49, 46, 129, 200));
            p.setBrush(grad);
            p.setPen(QPen(QColor(165, 180, 252), 1.5));
            p.drawEllipse(dotRect);
            p.restore();
            break;
        }

        case Canvas::NodeKind::PromptSequenceEditor: {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(node);
            float padX = 12.0f;
            float totalW = nw;
            float totalH = nh;
            float boxW = totalW - 24.0f;

            // 1. Top bar: Model toggle + Add Scene pill
            float topBarY = contentY + 4.0f;
            float topBarH = 26.0f;

            // Model pill
            QRectF modelPill(padX, topBarY, 80.0f, topBarH);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setBrush(QColor(30, 41, 59));
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.drawRoundedRect(modelPill, 4.0, 4.0);
            p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
            p.setPen(QColor(168, 85, 247));
            p.drawText(modelPill, Qt::AlignCenter, state.model == "pro" ? "⭐ Pro" : "⚡ Flash");

            // Add Scene pill
            QRectF addScenePill(totalW - padX - 86.0f, topBarY, 86.0f, topBarH);
            p.setBrush(QColor(30, 41, 59));
            p.setPen(QPen(QColor(168, 85, 247, 180), 1.0));
            p.drawRoundedRect(addScenePill, 4.0, 4.0);
            p.setPen(QColor(226, 232, 240));
            p.drawText(addScenePill, Qt::AlignCenter, "+ Add Scene");
            p.restore();

            // 2. Instructions text field
            renderNodeTextField(p, node, "instructions", textController);

            // 3. Middle scenes list / cards
            float scenesY = contentY + 34.0f + 46.0f + 8.0f;
            float promptFieldY = totalH - 42.0f - 54.0f - 6.0f;
            float scenesH = std::max(60.0f, promptFieldY - scenesY - 8.0f);

            QRectF scenesRect(padX, scenesY, boxW, scenesH);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setBrush(QColor(15, 23, 42));
            p.setPen(QPen(QColor(30, 41, 59), 1.0));
            p.drawRoundedRect(scenesRect, 6.0, 6.0);

            // Draw up to 3 scene rows
            float rowH = 26.0f;
            int numScenes = static_cast<int>(state.sourcePrompts.size());
            for (int i = 0; i < std::min(numScenes, 3); ++i) {
                const auto& item = state.sourcePrompts[i];
                QRectF rowRect(padX + 4.0f, scenesY + 4.0f + i * (rowH + 3.0f), boxW - 8.0f, rowH);
                bool isSel = (i == state.selectedFrameIndex);

                p.setBrush(isSel ? QColor(49, 46, 129, 180) : QColor(24, 32, 47));
                p.setPen(QPen(isSel ? QColor(168, 85, 247) : QColor(51, 65, 85), isSel ? 1.5 : 1.0));
                p.drawRoundedRect(rowRect, 4.0, 4.0);

                // Badge [S1]
                QRectF badgeRect(rowRect.left() + 4.0f, rowRect.top() + 3.0f, 36.0f, rowH - 6.0f);
                p.setBrush(QColor(168, 85, 247, 80));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(badgeRect, 3.0, 3.0);
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(QColor(216, 180, 254));
                p.drawText(badgeRect, Qt::AlignCenter, QString("S%1").arg(item.sceneNumber));

                // Prompt preview text
                QRectF textR(badgeRect.right() + 6.0f, rowRect.top(), rowRect.width() - 48.0f, rowH);
                p.setFont(makeNodeFont(7.8f, QFont::Normal));
                p.setPen(isSel ? QColor(248, 250, 252) : QColor(148, 163, 184));
                QString promptSnippet = QString::fromStdString(item.prompt).replace("\n", " ");
                QFontMetrics fm(p.font());
                p.drawText(textR, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(promptSnippet, Qt::ElideRight, int(textR.width())));
            }
            p.restore();

            // 4. Selected scene prompt text field
            renderNodeTextField(p, node, "content", textController);

            // 5. Bottom action buttons
            float btnY = totalH - 40.0f;
            float btnH = 32.0f;
            QRectF modifyBtn(padX, btnY, boxW - 84.0f, btnH);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            QLinearGradient modGrad(modifyBtn.topLeft(), modifyBtn.bottomRight());
            modGrad.setColorAt(0.0, QColor(147, 51, 234));
            modGrad.setColorAt(1.0, QColor(126, 34, 206));
            p.setBrush(modGrad);
            p.setPen(QPen(QColor(192, 132, 252), 1.0));
            p.drawRoundedRect(modifyBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(modifyBtn, Qt::AlignCenter, state.isModifying ? "⏳ Modifying..." : "✨ Modify Sequence");

            QRectF copyBtn(totalW - padX - 78.0f, btnY, 78.0f, btnH);
            p.setBrush(QColor(30, 41, 59));
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.drawRoundedRect(copyBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
            p.setPen(QColor(226, 232, 240));
            p.drawText(copyBtn, Qt::AlignCenter, "📋 Copy");
            p.restore();
            break;
        }

        case Canvas::NodeKind::ImageSequenceGenerator: {
            auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(node);
            float padX = 12.0f;
            float totalW = nw;
            float totalH = nh;
            float boxW = totalW - 24.0f;

            // 1. Top Frame Preview Slot
            float imgAreaH = 150.0f;
            QRectF imgBox(padX, contentY + 4.0f, boxW, imgAreaH);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setBrush(QColor(15, 23, 42));
            p.setPen(QPen(QColor(30, 41, 59), 1.0));
            p.drawRoundedRect(imgBox, 6.0, 6.0);

            int curIdx = state.selectedFrameIndex;
            std::string currentPath;
            if (curIdx >= 0 && curIdx < static_cast<int>(state.frames.size())) {
                currentPath = state.frames[curIdx].imagePath;
            }

            if (!currentPath.empty() && QFile::exists(QString::fromStdString(currentPath))) {
                QImage previewImg(QString::fromStdString(currentPath));
                if (!previewImg.isNull()) {
                    QImage scaled = previewImg.scaled(imgBox.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF drawRect(
                        imgBox.center().x() - scaled.width() * 0.5f,
                        imgBox.center().y() - scaled.height() * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(drawRect, scaled);
                }
            } else {
                p.setFont(makeNodeFont(9.0f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                QString msg = state.frames.empty()
                    ? "No frames configured"
                    : QString("Frame %1: No image rendered yet").arg(curIdx + 1);
                p.drawText(imgBox, Qt::AlignCenter, msg);
            }

            // Frame badge at top-left of image box
            if (!state.frames.empty()) {
                QRectF badgeRect(imgBox.left() + 6.0f, imgBox.top() + 6.0f, 90.0f, 20.0f);
                p.setBrush(QColor(0, 0, 0, 160));
                p.setPen(QPen(QColor(225, 29, 72, 200), 1.0));
                p.drawRoundedRect(badgeRect, 3.0, 3.0);
                p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                p.setPen(QColor(254, 205, 211));
                p.drawText(badgeRect, Qt::AlignCenter, QString("🎬 Frame %1 / %2").arg(curIdx + 1).arg(state.frames.size()));
            }
            p.restore();

            // 2. Frame Scrubber / Carousel
            float scrubY = imgBox.bottom() + 6.0f;
            float scrubH = 34.0f;
            QRectF scrubRect(padX, scrubY, boxW, scrubH);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setBrush(QColor(24, 32, 47));
            p.setPen(QPen(QColor(39, 49, 66), 1.0));
            p.drawRoundedRect(scrubRect, 5.0, 5.0);

            float chipW = 28.0f;
            float chipH = 24.0f;
            int maxChips = std::min(static_cast<int>(state.frames.size()), 8);
            for (int i = 0; i < maxChips; ++i) {
                QRectF chip(scrubRect.left() + 6.0f + i * (chipW + 5.0f), scrubRect.top() + 5.0f, chipW, chipH);
                bool isSel = (i == curIdx);
                bool hasImg = !state.frames[i].imagePath.empty();

                p.setBrush(isSel ? QColor(225, 29, 72) : (hasImg ? QColor(51, 65, 85) : QColor(30, 41, 59)));
                p.setPen(QPen(isSel ? QColor(254, 205, 211) : QColor(71, 85, 105), isSel ? 1.5 : 1.0));
                p.drawRoundedRect(chip, 3.0, 3.0);
                p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                p.setPen(isSel ? Qt::white : QColor(203, 213, 225));
                p.drawText(chip, Qt::AlignCenter, QString::number(i + 1));
            }
            p.restore();

            // 3. Prompt text field for selected frame
            renderNodeTextField(p, node, "content", textController);

            // 4. Bottom action controls
            float bottomY = totalH - 40.0f;
            float btnH = 32.0f;
            QRectF genBtn(padX, bottomY, boxW - 84.0f, btnH);
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            QLinearGradient genGrad(genBtn.topLeft(), genBtn.bottomRight());
            genGrad.setColorAt(0.0, QColor(225, 29, 72));
            genGrad.setColorAt(1.0, QColor(190, 18, 60));
            p.setBrush(genGrad);
            p.setPen(QPen(QColor(251, 113, 133), 1.0));
            p.drawRoundedRect(genBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(genBtn, Qt::AlignCenter, state.isGenerating ? "⏳ Generating..." : "▶️ Generate Sequence");

            QRectF clearBtn(totalW - padX - 78.0f, bottomY, 78.0f, btnH);
            p.setBrush(QColor(30, 41, 59));
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.drawRoundedRect(clearBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
            p.setPen(QColor(226, 232, 240));
            p.drawText(clearBtn, Qt::AlignCenter, "🗑️ Clear");
            p.restore();
            break;
        }

        case Canvas::NodeKind::VideoPromptProcessor: {
            renderNodeTextField(p, node, "content", textController);
            renderNodeTextField(p, node, "instructions", textController);
            break;
        }

        case Canvas::NodeKind::ThreeDGenerator: {
            std::string mode = node.getProperty("threed_mode", "multiview_to_3d");
            std::string version = node.getProperty("threed_model_version", "v2.5-20250123");
            std::string activeTab = node.getProperty("threed_tab", "preview3d");
            std::string status = node.getProperty("threed_status", "idle");
            int progress = std::atoi(node.getProperty("threed_progress", "0").c_str());
            std::string modelUrl = node.getProperty("threed_model_url", "");

            // 1. Top Controls Bar: Mode Pills & Model Version Pill
            float topBarH = 26.0f;
            float modeW = 90.0f;

            // Multiview Pill
            QRectF multiRect(10, contentY, modeW, topBarH);
            bool isMulti = (mode == "multiview_to_3d");
            p.setPen(isMulti ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(isMulti ? QColor(2, 132, 199) : QColor(30, 41, 59));
            p.drawRoundedRect(multiRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, isMulti ? QFont::Bold : QFont::Normal));
            p.setPen(isMulti ? Qt::white : QColor(148, 163, 184));
            p.drawText(multiRect, Qt::AlignCenter, "⬚ Multiview");

            // Single Pill
            QRectF singleRect(multiRect.right() + 4.0f, contentY, 74.0f, topBarH);
            bool isSingle = !isMulti;
            p.setPen(isSingle ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(isSingle ? QColor(2, 132, 199) : QColor(30, 41, 59));
            p.drawRoundedRect(singleRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, isSingle ? QFont::Bold : QFont::Normal));
            p.setPen(isSingle ? Qt::white : QColor(148, 163, 184));
            p.drawText(singleRect, Qt::AlignCenter, "🖼️ Single");

            // Version Pill
            float verW = 60.0f;
            QRectF verRect(10 + contentW - verW, contentY, verW, topBarH);
            p.setPen(QPen(QColor(71, 85, 105), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(verRect, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(verRect, Qt::AlignCenter, version.find("2.5") != std::string::npos ? "v2.5" : "v2.0");

            // 2. Navigation Tabs (3D Preview / Rendered / Settings)
            float tabY = contentY + topBarH + 6.0f;
            float tabH = 24.0f;
            float tabW = (contentW - 8.0f) / 3.0f;

            struct TabItem { std::string id; QString label; };
            TabItem tabs[3] = {
                {"preview3d", "📦 3D Preview"},
                {"rendered", "🎬 Rendered"},
                {"settings", "⚙️ Settings"}
            };

            for (int t = 0; t < 3; ++t) {
                QRectF tr(10 + t * (tabW + 4.0f), tabY, tabW, tabH);
                bool isActive = (activeTab == tabs[t].id);
                p.setPen(isActive ? Qt::NoPen : QPen(QColor(43, 58, 80), 1.0));
                p.setBrush(isActive ? QColor(14, 165, 233) : QColor(19, 27, 41));
                p.drawRoundedRect(tr, 4.0, 4.0);
                p.setFont(makeNodeFont(7.5f, isActive ? QFont::Bold : QFont::Normal));
                p.setPen(isActive ? Qt::white : QColor(148, 163, 184));
                p.drawText(tr, Qt::AlignCenter, tabs[t].label);
            }

            // 3. Tab Body
            float bodyY = tabY + tabH + 6.0f;
            float bottomH = 76.0f; // Status & buttons area
            float tabBodyH = nh - bodyY - bottomH - 8.0f;

            if (activeTab == "preview3d") {
                // View Slots
                float slotsH = 150.0f;
                QRectF slotsArea(10, bodyY, contentW, slotsH);

                if (isMulti) {
                    float slotW = (contentW - 6.0f) * 0.5f;
                    float slotH = (slotsH - 6.0f) * 0.5f;

                    struct SlotInfo { std::string key; QString title; int row; int col; bool required; };
                    SlotInfo slotInfos[4] = {
                        {"front", "FRONT (Req)", 0, 0, true},
                        {"left", "LEFT", 0, 1, false},
                        {"back", "BACK", 1, 0, false},
                        {"right", "RIGHT", 1, 1, false}
                    };

                    for (const auto& s : slotInfos) {
                        float sx = 10 + s.col * (slotW + 6.0f);
                        float sy = bodyY + s.row * (slotH + 6.0f);
                        QRectF sr(sx, sy, slotW, slotH);

                        p.setPen(QPen(s.required ? QColor(2, 132, 199, 120) : QColor(51, 65, 85), 1.0, s.required ? Qt::SolidLine : Qt::DashLine));
                        p.setBrush(QColor(15, 23, 42));
                        p.drawRoundedRect(sr, 4.0, 4.0);

                        // Slot badge
                        QRectF badgeR(sx + 4.0f, sy + 3.0f, slotW - 8.0f, 14.0f);
                        p.setFont(makeNodeFont(6.5f, QFont::Bold));
                        p.setPen(s.required ? QColor(56, 189, 248) : QColor(148, 163, 184));
                        p.drawText(badgeR, Qt::AlignLeft | Qt::AlignVCenter, s.title);

                        std::string path = node.getProperty("threed_" + s.key + "_path", "");
                        if (path.empty() && s.key == "front") {
                            path = node.getImagePathA();
                        }

                        if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
                            QImage thumb(QString::fromStdString(path));
                            if (!thumb.isNull()) {
                                QRectF thumbR(sx + 4.0f, sy + 18.0f, slotW - 8.0f, slotH - 22.0f);
                                p.save();
                                QPainterPath clip;
                                clip.addRoundedRect(thumbR, 3.0, 3.0);
                                p.setClipPath(clip);
                                QImage scaled = thumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                                QRectF tr(
                                    thumbR.x() + (thumbR.width() - scaled.width()) * 0.5f,
                                    thumbR.y() + (thumbR.height() - scaled.height()) * 0.5f,
                                    scaled.width(), scaled.height()
                                );
                                p.drawImage(tr, scaled);
                                p.restore();

                                // Clear button [x]
                                QRectF clrR(sx + slotW - 16.0f, sy + 3.0f, 13.0f, 13.0f);
                                p.setPen(Qt::NoPen);
                                p.setBrush(QColor(239, 68, 68, 160));
                                p.drawRoundedRect(clrR, 2.0, 2.0);
                                p.setPen(Qt::white);
                                p.setFont(makeNodeFont(6.0f, QFont::Bold));
                                p.drawText(clrR, Qt::AlignCenter, "×");
                            }
                        } else {
                            p.setFont(makeNodeFont(7.0f));
                            p.setPen(QColor(100, 116, 139));
                            p.drawText(QRectF(sx, sy + 16.0f, slotW, slotH - 16.0f), Qt::AlignCenter, "+ Click / Drop");
                        }
                    }
                } else {
                    // Single Image Slot
                    p.setPen(QPen(QColor(2, 132, 199, 120), 1.0));
                    p.setBrush(QColor(15, 23, 42));
                    p.drawRoundedRect(slotsArea, 5.0, 5.0);

                    std::string path = node.getProperty("threed_front_path", node.getImagePathA());
                    if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
                        QImage thumb(QString::fromStdString(path));
                        if (!thumb.isNull()) {
                            QRectF thumbR = slotsArea.adjusted(6, 6, -6, -6);
                            p.save();
                            QPainterPath clip;
                            clip.addRoundedRect(thumbR, 4.0, 4.0);
                            p.setClipPath(clip);
                            QImage scaled = thumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                            QRectF tr(
                                thumbR.x() + (thumbR.width() - scaled.width()) * 0.5f,
                                thumbR.y() + (thumbR.height() - scaled.height()) * 0.5f,
                                scaled.width(), scaled.height()
                            );
                            p.drawImage(tr, scaled);
                            p.restore();
                        }
                    } else {
                        p.setFont(makeNodeFont(8.0f));
                        p.setPen(QColor(100, 116, 139));
                        p.drawText(slotsArea, Qt::AlignCenter, "📷 Primary Input Image\nDrop image file or connect upstream Image port");
                    }
                }

                // Prompt Box Area (renderNodeTextField)
                renderNodeTextField(p, node, "threed_prompt", textController);
            } else if (activeTab == "rendered") {
                // Turntable rendered image preview
                QRectF renderArea(10, bodyY, contentW, tabBodyH);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42));
                p.drawRoundedRect(renderArea, 5.0, 5.0);

                std::string outImg = node.getOutputImagePath();
                if (!outImg.empty() && QFile::exists(QString::fromStdString(outImg))) {
                    QImage img(QString::fromStdString(outImg));
                    if (!img.isNull()) {
                        p.save();
                        QPainterPath clip;
                        clip.addRoundedRect(renderArea.adjusted(2, 2, -2, -2), 4.0, 4.0);
                        p.setClipPath(clip);
                        QImage scaled = img.scaled(renderArea.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        QRectF tr(
                            renderArea.x() + (renderArea.width() - scaled.width()) * 0.5f,
                            renderArea.y() + (renderArea.height() - scaled.height()) * 0.5f,
                            scaled.width(), scaled.height()
                        );
                        p.drawImage(tr, scaled);
                        p.restore();
                    }
                } else {
                    p.setFont(makeNodeFont(8.0f));
                    p.setPen(QColor(100, 116, 139));
                    p.drawText(renderArea, Qt::AlignCenter, "🎬 Turntable Render\nGenerates along with 3D mesh");
                }
            } else if (activeTab == "settings") {
                // Settings parameters panel
                QRectF setArea(10, bodyY, contentW, tabBodyH);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(15, 23, 42));
                p.drawRoundedRect(setArea, 5.0, 5.0);

                float rowY = bodyY + 8.0f;
                float rowH = 22.0f;
                float marginX = 18.0f;

                // Row 1: Texture & PBR
                bool texture = node.getProperty("threed_texture", "true") == "true";
                bool pbr = node.getProperty("threed_pbr", "true") == "true";

                QRectF texPill(marginX, rowY, 110, rowH);
                p.setPen(texture ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(texture ? QColor(16, 185, 129, 180) : QColor(30, 41, 59));
                p.drawRoundedRect(texPill, 4.0, 4.0);
                p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                p.setPen(texture ? Qt::white : QColor(148, 163, 184));
                p.drawText(texPill, Qt::AlignCenter, texture ? "✓ Texture: ON" : "○ Texture: OFF");

                QRectF pbrPill(texPill.right() + 8.0f, rowY, 110, rowH);
                p.setPen(pbr ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(pbr ? QColor(16, 185, 129, 180) : QColor(30, 41, 59));
                p.drawRoundedRect(pbrPill, 4.0, 4.0);
                p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                p.setPen(pbr ? Qt::white : QColor(148, 163, 184));
                p.drawText(pbrPill, Qt::AlignCenter, pbr ? "✓ PBR: ON" : "○ PBR: OFF");

                // Row 2: Texture Quality
                rowY += rowH + 8.0f;
                std::string quality = node.getProperty("threed_texture_quality", "standard");
                p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                p.setPen(QColor(56, 189, 248));
                p.drawText(QRectF(marginX, rowY, 80, rowH), Qt::AlignVCenter | Qt::AlignLeft, "Quality:");

                float qx = marginX + 85.0f;
                for (const auto& q : {std::string("standard"), std::string("detailed")}) {
                    QRectF qr(qx, rowY, 70, rowH);
                    bool isQ = (quality == q);
                    p.setPen(isQ ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(isQ ? QColor(2, 132, 199) : QColor(30, 41, 59));
                    p.drawRoundedRect(qr, 3.0, 3.0);
                    p.setFont(makeNodeFont(7.0f, isQ ? QFont::Bold : QFont::Normal));
                    p.setPen(isQ ? Qt::white : QColor(148, 163, 184));
                    p.drawText(qr, Qt::AlignCenter, QString::fromStdString(q));
                    qx += 74.0f;
                }

                // Row 3: Quad Mesh & Face Limit
                rowY += rowH + 8.0f;
                bool quad = node.getProperty("threed_quad_mesh", "false") == "true";
                QRectF quadPill(marginX, rowY, 110, rowH);
                p.setPen(quad ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(quad ? QColor(2, 132, 199) : QColor(30, 41, 59));
                p.drawRoundedRect(quadPill, 4.0, 4.0);
                p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
                p.setPen(quad ? Qt::white : QColor(148, 163, 184));
                p.drawText(quadPill, Qt::AlignCenter, quad ? "✓ Quad Mesh" : "△ Triangles");
            }

            // 4. Status Bar & Action Buttons (Bottom)
            float btmY = nh - bottomH - 8.0f;

            // Status & Progress row
            float progH = 18.0f;
            QRectF progR(10, btmY, contentW, progH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(progR, 3.0, 3.0);

            bool isBusy = (status == "uploading" || status == "queued" || status == "running");
            if (isBusy && progress > 0) {
                QRectF fillR(11, btmY + 1.0f, (contentW - 2.0f) * std::clamp(progress / 100.0f, 0.05f, 1.0f), progH - 2.0f);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(2, 132, 199));
                p.drawRoundedRect(fillR, 2.0, 2.0);
            }
            p.setFont(makeNodeFont(7.0f, QFont::Bold));
            p.setPen(Qt::white);
            QString statusStr = isBusy ? QString("⏳ %1 (%2%)").arg(QString::fromStdString(status)).arg(progress) :
                                (status == "success" ? "✓ 3D Model Ready" :
                                (status == "failed" ? "⚠ Generation Failed" : "IDLE / Ready"));
            p.drawText(progR, Qt::AlignCenter, statusStr);

            // Buttons Row
            float btnY = btmY + progH + 6.0f;
            float btnH = 28.0f;

            float genW = modelUrl.empty() ? contentW : (contentW - 8.0f) * 0.5f;
            QRectF genBtn(10, btnY, genW, btnH);
            p.setPen(Qt::NoPen);
            p.setBrush(isBusy ? QColor(239, 68, 68) : QColor(16, 185, 129));
            p.drawRoundedRect(genBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(genBtn, Qt::AlignCenter, isBusy ? "⏹ Cancel" : "✨ Generate 3D");

            if (!modelUrl.empty()) {
                float inspectW = contentW - genW - 8.0f;
                QRectF inspectBtn(genBtn.right() + 8.0f, btnY, inspectW, btnH);
                p.setPen(QPen(QColor(56, 189, 248), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(inspectBtn, 5.0, 5.0);
                p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
                p.setPen(QColor(56, 189, 248));
                p.drawText(inspectBtn, Qt::AlignCenter, "🔍 3D Inspector");
            }
            break;
        }

        case Canvas::NodeKind::ThreeDViewer: {
            std::string modelUrl = node.getProperty("threed_model_url", "");
            std::string fileName = node.getProperty("threed_file_name", "");
            if (fileName.empty() && !modelUrl.empty()) {
                fileName = QFileInfo(QString::fromStdString(modelUrl)).fileName().toStdString();
            }
            std::string bgHex = node.getProperty("threed_bg", "#1e293b");
            bool wireframe = node.getProperty("threed_wireframe", "false") == "true";
            bool autoRotate = node.getProperty("threed_auto_rotate", "true") == "true";
            float yaw = static_cast<float>(std::atof(node.getProperty("threed_yaw", "30").c_str()));
            float pitch = static_cast<float>(std::atof(node.getProperty("threed_pitch", "20").c_str()));
            float distance = static_cast<float>(std::atof(node.getProperty("threed_distance", "2.5").c_str()));
            float exposure = static_cast<float>(std::atof(node.getProperty("threed_exposure", "1.0").c_str()));

            // 1. Top Toolbar: Open GLB / Samples / Auto-Rotate / Reset / Snap
            float barH = 26.0f;
            float curX = 10.0f;

            // Open GLB button
            QRectF openBtn(curX, contentY, 80, barH);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(2, 132, 199));
            p.drawRoundedRect(openBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(Qt::white);
            p.drawText(openBtn, Qt::AlignCenter, "📂 Open GLB");
            curX += 84.0f;

            // Samples button
            QRectF samplesBtn(curX, contentY, 74, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(samplesBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.setPen(QColor(226, 232, 240));
            p.drawText(samplesBtn, Qt::AlignCenter, "📦 Samples ▾");
            curX += 78.0f;

            // Auto-Rotate Toggle Pill
            QRectF autoBtn(curX, contentY, 32, barH);
            p.setPen(autoRotate ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(autoRotate ? QColor(14, 165, 233) : QColor(30, 41, 59));
            p.drawRoundedRect(autoBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(8.0f));
            p.setPen(Qt::white);
            p.drawText(autoBtn, Qt::AlignCenter, "🔄");
            curX += 36.0f;

            // Reset Camera Button
            QRectF resetBtn(curX, contentY, 32, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(resetBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(8.0f));
            p.setPen(QColor(226, 232, 240));
            p.drawText(resetBtn, Qt::AlignCenter, "👁");
            curX += 36.0f;

            // Snapshot Button
            QRectF snapBtn(curX, contentY, 32, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(snapBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(8.0f));
            p.setPen(QColor(56, 189, 248));
            p.drawText(snapBtn, Qt::AlignCenter, "📸");

            // Right-side filename badge
            if (!fileName.empty()) {
                float nameW = std::min(110.0f, (10 + contentW) - (curX + 38.0f));
                if (nameW > 30.0f) {
                    QRectF nameBox(10 + contentW - nameW, contentY, nameW, barH);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(15, 23, 42));
                    p.drawRoundedRect(nameBox, 3.0, 3.0);
                    p.setFont(makeNodeFont(6.5f));
                    p.setPen(QColor(56, 189, 248));
                    p.drawText(nameBox.adjusted(4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, QString::fromStdString(fileName));
                }
            }

            // 2. Main 3D Viewport Box
            float vpY = contentY + barH + 6.0f;
            float bottomRowH = 32.0f;
            float vpH = nh - vpY - bottomRowH - 12.0f;
            QRectF vpRect(10, vpY, contentW, vpH);

            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(QString::fromStdString(bgHex)));
            p.drawRoundedRect(vpRect, 6.0, 6.0);

            // Render 3D Model with GlbModelLoader!
            Services::GlbRenderOptions opt;
            opt.width = static_cast<int>(contentW);
            opt.height = static_cast<int>(vpH);
            opt.yaw = yaw;
            opt.pitch = pitch;
            opt.distance = distance;
            opt.backgroundColor = QColor(QString::fromStdString(bgHex));
            opt.wireframe = wireframe;
            opt.exposure = exposure;
            opt.meshColor = QColor(0, 210, 255);

            auto mesh = Services::GlbModelLoader::instance().loadModel(QString::fromStdString(modelUrl));
            if (mesh && !mesh->vertices.empty()) {
                QImage renderImg = Services::GlbModelLoader::renderMesh(*mesh, opt);
                if (!renderImg.isNull()) {
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(vpRect.adjusted(1, 1, -1, -1), 5.0, 5.0);
                    p.setClipPath(clip);
                    p.drawImage(vpRect, renderImg);

                    // Overlay camera interaction hint
                    p.setFont(makeNodeFont(6.5f));
                    p.setPen(QColor(148, 163, 184, 160));
                    p.drawText(vpRect.adjusted(0, 0, 0, -6), Qt::AlignBottom | Qt::AlignHCenter, "Drag to Orbit • Wheel to Zoom");
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.0f));
                p.setPen(QColor(100, 116, 139));
                p.drawText(vpRect, Qt::AlignCenter, "📦 3D GLB Viewport\nDrop .GLB file or connect from 3D Generator\nClick [📂 Open GLB] or [📦 Samples]");
            }

            // 3. Bottom Bar: Color Swatches & Wireframe Toggle & Inspector
            float btmY = vpRect.bottom() + 6.0f;
            float swatchX = 14.0f;
            const char* colors[] = {"#1e293b", "#0f172a", "#000000", "#374151", "#f8fafc"};
            for (const char* c : colors) {
                QRectF sw(swatchX, btmY + 4.0f, 18.0f, 18.0f);
                bool isCur = (bgHex == c);
                p.setPen(isCur ? QPen(QColor(0, 210, 255), 1.8) : QPen(QColor(71, 85, 105), 1.0));
                p.setBrush(QColor(c));
                p.drawEllipse(sw);
                swatchX += 24.0f;
            }

            // Wireframe toggle
            QRectF wireR(swatchX + 6.0f, btmY + 2.0f, 76.0f, 22.0f);
            p.setPen(wireframe ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(wireframe ? QColor(2, 132, 199) : QColor(30, 41, 59));
            p.drawRoundedRect(wireR, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, wireframe ? QFont::Bold : QFont::Normal));
            p.setPen(wireframe ? Qt::white : QColor(148, 163, 184));
            p.drawText(wireR, Qt::AlignCenter, wireframe ? "✓ Wireframe" : "🕸 Wireframe");

            // Modal Inspector button
            float modalW = 86.0f;
            QRectF modalBtn(10 + contentW - modalW, btmY + 2.0f, modalW, 22.0f);
            p.setPen(QPen(QColor(56, 189, 248), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(modalBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(modalBtn, Qt::AlignCenter, "🖥️ Inspector");
            break;
        }

        case Canvas::NodeKind::BatchPrepare: {
            Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(node);

            // 1. Top Bar: Asset Base Name / Bake / Auto-Assign
            float topBarH = 26.0f;
            float topY = contentY;

            // Asset name badge
            QRectF nameBadge(10.0f, topY, 210.0f, topBarH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(nameBadge, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(nameBadge.adjusted(8, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft,
                QString("Base: %1").arg(state.assetBaseName.isEmpty() ? "Asset_Name" : state.assetBaseName));

            // Auto-Assign toggle
            QRectF autoAssignBtn(228.0f, topY, 110.0f, topBarH);
            p.setPen(state.autoSendToViews ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(state.autoSendToViews ? QColor(16, 185, 129, 180) : QColor(30, 41, 59));
            p.drawRoundedRect(autoAssignBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(state.autoSendToViews ? Qt::white : QColor(148, 163, 184));
            p.drawText(autoAssignBtn, Qt::AlignCenter, state.autoSendToViews ? "✓ Auto-Assign" : "○ Manual Assign");

            // Bake button
            QRectF bakeBtn(nw - 130.0f, topY, 120.0f, topBarH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(bakeBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(56, 189, 248));
            p.drawText(bakeBtn, Qt::AlignCenter, "🔗 Bake & Disconnect");

            // 2. 4 Columns
            float colGap = 8.0f;
            float colY = topY + topBarH + 8.0f;
            float colH = nh - colY - 12.0f;
            float colW = (contentW - 3.0f * colGap) / 4.0f;

            auto drawColumnFrame = [&](float x, const QString& title, const QColor& titleColor) -> QRectF {
                QRectF frame(x, colY, colW, colH);
                p.setPen(QPen(QColor(43, 53, 72), 1.0));
                p.setBrush(QColor(18, 24, 38));
                p.drawRoundedRect(frame, 6.0, 6.0);

                // Column header
                QRectF hdr(x, colY, colW, 24.0f);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(24, 32, 47));
                p.drawRoundedRect(hdr, 6.0, 6.0);
                p.setFont(makeNodeFont(7.5f, QFont::Bold));
                p.setPen(titleColor);
                p.drawText(hdr.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, title);
                return frame;
            };

            // ---- Column 1: Inputs ----
            float col1X = 10.0f;
            drawColumnFrame(col1X, QString("📥 Inputs (%1)").arg(state.inputImages.size()), QColor(56, 189, 248));
            float c1BodyY = colY + 28.0f;

            // Upload / Paste buttons
            float btnH = 20.0f;
            QRectF uploadBtn(col1X + 6.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
            QRectF pasteBtn(uploadBtn.right() + 4.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(uploadBtn, 3.0, 3.0);
            p.drawRoundedRect(pasteBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f, QFont::DemiBold));
            p.setPen(QColor(226, 232, 240));
            p.drawText(uploadBtn, Qt::AlignCenter, "📂 Add");
            p.drawText(pasteBtn, Qt::AlignCenter, "📋 Paste");

            // Input Thumbnails List
            float listY = c1BodyY + btnH + 6.0f;
            float listH = colH - (listY - colY) - 6.0f;
            if (state.inputImages.isEmpty()) {
                p.setFont(makeNodeFont(7.0f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                p.drawText(QRectF(col1X + 6.0f, listY, colW - 12.0f, listH), Qt::AlignCenter, "No input images.\nDrop or connect.");
            } else {
                float thumbH = 64.0f;
                int first=std::clamp(QString::fromStdString(node.getProperty("batch_input_scroll","0")).toInt(),0,std::max(0,int(state.inputImages.size())-4));
                int maxVisible = std::min(first+4, static_cast<int>(state.inputImages.size()));
                for (int i = first; i < maxVisible; ++i) {
                    float ty = listY + (i-first) * (thumbH + 4.0f);
                    if (ty + thumbH > colY + colH - 4.0f) break;
                    QRectF tr(col1X + 6.0f, ty, colW - 12.0f, thumbH);
                    bool isSelected = (i == state.selectedInputIndex);

                    p.setPen(isSelected ? QPen(QColor(56, 189, 248), 1.5) : QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(15, 23, 42));
                    p.drawRoundedRect(tr, 4.0, 4.0);

                    const QString path = state.inputImages[i];
                    if (QFile::exists(path)) {
                        QImage img=Services::PreviewImageCache::instance().get(path,192);
                        if (!img.isNull()) {
                            QRectF imgRect = tr.adjusted(3, 3, -3, -3);
                            p.save();
                            QPainterPath clip;
                            clip.addRoundedRect(imgRect, 3.0, 3.0);
                            p.setClipPath(clip);
                            p.drawImage(imgRect, img.scaled(imgRect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                            p.restore();
                        }
                    }
                }
            }

            // ---- Column 2: Slice ----
            float col2X = col1X + colW + colGap;
            drawColumnFrame(col2X, QString("✂️ Slice (%1)").arg(state.gridConfig.preset), QColor(245, 158, 11));
            float c2BodyY = colY + 28.0f;

            // Preset Pills: 2x2, 1x4, 1x3, 1x2
            const QStringList presets = {"2x2", "1x4", "1x3", "1x2"};
            float pillW = (colW - 16.0f) * 0.5f;
            float pillH = 18.0f;
            for (int i = 0; i < presets.size(); ++i) {
                float px = col2X + 6.0f + (i % 2) * (pillW + 4.0f);
                float py = c2BodyY + (i / 2) * (pillH + 4.0f);
                QRectF pr(px, py, pillW, pillH);
                bool isActive = (state.gridConfig.preset == presets[i]);

                p.setPen(isActive ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(isActive ? QColor(245, 158, 11) : QColor(30, 41, 59));
                p.drawRoundedRect(pr, 3.0, 3.0);
                p.setFont(makeNodeFont(6.5f, isActive ? QFont::Bold : QFont::Normal));
                p.setPen(isActive ? Qt::white : QColor(203, 213, 225));
                p.drawText(pr, Qt::AlignCenter, presets[i]);
            }

            // Gutter info
            float infoY = c2BodyY + 2 * (pillH + 4.0f) + 4.0f;
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(col2X + 6.0f, infoY, colW - 12.0f, 16.0f), Qt::AlignVCenter | Qt::AlignLeft,
                QString("Grid: %1×%2  Gutter: %3px").arg(state.gridConfig.cols).arg(state.gridConfig.rows).arg(state.gridConfig.borderWidth));

            // Slicing Action Buttons
            float actionBtnY = infoY + 22.0f;
            QRectF sliceCurrentBtn(col2X + 6.0f, actionBtnY, colW - 12.0f, 24.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(217, 119, 6)); // Amber
            p.drawRoundedRect(sliceCurrentBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.0f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(sliceCurrentBtn, Qt::AlignCenter, "✂️ Slice Current");

            QRectF sliceAllBtn(col2X + 6.0f, actionBtnY + 28.0f, colW - 12.0f, 22.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(sliceAllBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(245, 158, 11));
            p.drawText(sliceAllBtn, Qt::AlignCenter, "⚡ Slice All Batch");

            // Slices preview strip
            float sliceListY = actionBtnY + 56.0f;
            float sliceListH = colH - (sliceListY - colY) - 6.0f;
            if (state.slicedImages.isEmpty()) {
                p.setFont(makeNodeFont(6.5f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                p.drawText(QRectF(col2X + 6.0f, sliceListY, colW - 12.0f, sliceListH), Qt::AlignCenter, "No slices.\nClick 'Slice Current'.");
            } else {
                int count = std::min(4, static_cast<int>(state.slicedImages.size()));
                float sW = (colW - 16.0f) * 0.5f;
                float sH = 46.0f;
                for (int i = 0; i < count; ++i) {
                    float sx = col2X + 6.0f + (i % 2) * (sW + 4.0f);
                    float sy = sliceListY + (i / 2) * (sH + 4.0f);
                    QRectF sr(sx, sy, sW, sH);
                    p.setPen(QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(QColor(15, 23, 42));
                    p.drawRoundedRect(sr, 3.0, 3.0);

                    const int firstSlice=std::clamp(QString::fromStdString(node.getProperty("batch_slice_scroll","0")).toInt(),0,std::max(0,int(state.slicedImages.size())-4));
                    const QString sp = state.slicedImages[firstSlice+i];
                    if (QFile::exists(sp)) {
                        QImage simg=Services::PreviewImageCache::instance().get(sp,128);
                        if (!simg.isNull()) {
                            QRectF imgR = sr.adjusted(2, 2, -2, -2);
                            p.save();
                            QPainterPath clip;
                            clip.addRoundedRect(imgR, 2.0, 2.0);
                            p.setClipPath(clip);
                            p.drawImage(imgR, simg.scaled(imgR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                            p.restore();
                        }
                    }
                }
            }

            // ---- Column 3: Views ----
            float col3X = col2X + colW + colGap;
            drawColumnFrame(col3X, "👁️ Active Views", QColor(16, 185, 129));
            float c3BodyY = colY + 28.0f;

            const struct { QString slot; QString label; QString path; bool muted; } viewSlots[4] = {
                {"front", "Front", state.activeViews.front, state.mutedViews.front},
                {"back", "Back", state.activeViews.back, state.mutedViews.back},
                {"left", "Left", state.activeViews.left, state.mutedViews.left},
                {"right", "Right", state.activeViews.right, state.mutedViews.right}
            };

            float vSlotH = 68.0f;
            for (int i = 0; i < 4; ++i) {
                float vy = c3BodyY + i * (vSlotH + 4.0f);
                QRectF vr(col3X + 6.0f, vy, colW - 12.0f, vSlotH);

                p.setPen(viewSlots[i].muted ? QPen(QColor(71, 85, 105), 1.0, Qt::DashLine) : QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(viewSlots[i].muted ? QColor(15, 23, 42, 160) : QColor(15, 23, 42));
                p.drawRoundedRect(vr, 4.0, 4.0);

                // Slot title & mute indicator
                QRectF vTitleR(col3X + 10.0f, vy + 2.0f, 60.0f, 16.0f);
                p.setFont(makeNodeFont(6.5f, QFont::DemiBold));
                p.setPen(viewSlots[i].muted ? QColor(148, 163, 184) : QColor(56, 189, 248));
                p.drawText(vTitleR, Qt::AlignVCenter | Qt::AlignLeft, viewSlots[i].label);

                // Mute toggle pill [ 👁 / 🚫 ]
                QRectF mutePill(vr.right() - 28.0f, vy + 3.0f, 24.0f, 14.0f);
                p.setPen(Qt::NoPen);
                p.setBrush(viewSlots[i].muted ? QColor(239, 68, 68, 160) : QColor(30, 41, 59));
                p.drawRoundedRect(mutePill, 3.0, 3.0);
                p.setFont(makeNodeFont(6.0f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(mutePill, Qt::AlignCenter, viewSlots[i].muted ? "🚫" : "👁");

                // Thumbnail if available
                if (!viewSlots[i].path.isEmpty() && QFile::exists(viewSlots[i].path)) {
                    QImage vthumb=Services::PreviewImageCache::instance().get(viewSlots[i].path,192);
                    if (!vthumb.isNull()) {
                        QRectF thumbR(vr.left() + 4.0f, vy + 18.0f, vr.width() - 8.0f, vSlotH - 22.0f);
                        p.save();
                        QPainterPath clip;
                        clip.addRoundedRect(thumbR, 3.0, 3.0);
                        p.setClipPath(clip);
                        if (viewSlots[i].muted) p.setOpacity(0.4);
                        p.drawImage(thumbR, vthumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                        p.restore();
                    }
                } else {
                    p.setFont(makeNodeFont(6.5f, QFont::Normal));
                    p.setPen(QColor(71, 85, 105));
                    p.drawText(QRectF(vr.left() + 4.0f, vy + 24.0f, vr.width() - 8.0f, 30.0f), Qt::AlignCenter, "(empty slot)");
                }
            }

            // Save as Pack button at bottom of Column 3
            float addPackBtnY = c3BodyY + 4 * (vSlotH + 4.0f) + 4.0f;
            if (addPackBtnY + 22.0f <= colY + colH) {
                QRectF addPackBtn(col3X + 6.0f, addPackBtnY, colW - 12.0f, 22.0f);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(16, 185, 129)); // Emerald
                p.drawRoundedRect(addPackBtn, 4.0, 4.0);
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(addPackBtn, Qt::AlignCenter, "➕ Save as Pack");
            }

            // ---- Column 4: Packs & 3D Batch ----
            float col4X = col3X + colW + colGap;
            drawColumnFrame(col4X, QString("📦 Packs (%1)").arg(state.packs.size()), QColor(168, 85, 247));
            float c4BodyY = colY + 28.0f;

            // Pack selection quick buttons: All / None / Invert
            float qbW = (colW - 20.0f) / 3.0f;
            float qbH = 16.0f;
            const QStringList qbLabels = {"All", "None", "Invert"};
            for (int i = 0; i < 3; ++i) {
                QRectF qbr(col4X + 6.0f + i * (qbW + 4.0f), c4BodyY, qbW, qbH);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(30, 41, 59));
                p.drawRoundedRect(qbr, 2.0, 2.0);
                p.setFont(makeNodeFont(6.0f, QFont::Normal));
                p.setPen(QColor(203, 213, 225));
                p.drawText(qbr, Qt::AlignCenter, qbLabels[i]);
            }

            // Packs List
            float pListY = c4BodyY + qbH + 6.0f;
            float pListH = colH - (pListY - colY) - 62.0f;
            QRectF pListFrame(col4X + 4.0f, pListY, colW - 8.0f, pListH);
            p.setPen(QPen(QColor(30, 41, 59), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(pListFrame, 4.0, 4.0);

            if (state.packs.empty()) {
                p.setFont(makeNodeFont(6.5f, QFont::Normal));
                p.setPen(QColor(100, 116, 139));
                p.drawText(pListFrame, Qt::AlignCenter, "No packs yet.\nClick 'Save as Pack'.");
            } else {
                float packItemH = 26.0f;
                int first=std::clamp(QString::fromStdString(node.getProperty("batch_pack_scroll","0")).toInt(),0,std::max(0,int(state.packs.size())-6));
                int maxPacks = std::min(first+6, static_cast<int>(state.packs.size()));
                for (int i = first; i < maxPacks; ++i) {
                    float py = pListY + 4.0f + (i-first) * (packItemH + 2.0f);
                    if (py + packItemH > pListY + pListH - 2.0f) break;
                    QRectF pr(col4X + 6.0f, py, colW - 12.0f, packItemH);
                    const auto& pk = state.packs[i];
                    bool isActive = (pk.id == state.activePackId);

                    p.setPen(isActive ? QPen(QColor(168, 85, 247), 1.5) : QPen(QColor(51, 65, 85), 1.0));
                    p.setBrush(isActive ? QColor(30, 27, 75) : QColor(24, 32, 47));
                    p.drawRoundedRect(pr, 3.0, 3.0);

                    // Checkbox
                    QRectF chkR(pr.left() + 4.0f, py + 5.0f, 14.0f, 14.0f);
                    p.setPen(QPen(QColor(148, 163, 184), 1.0));
                    p.setBrush(pk.enabled ? QColor(16, 185, 129) : QColor(15, 23, 42));
                    p.drawRoundedRect(chkR, 2.0, 2.0);
                    if (pk.enabled) {
                        p.setFont(makeNodeFont(7.0f, QFont::Bold));
                        p.setPen(Qt::white);
                        p.drawText(chkR, Qt::AlignCenter, "✓");
                    }

                    // Pack name
                    QRectF nameR(pr.left() + 22.0f, py, colW - 55.0f, packItemH);
                    p.setFont(makeNodeFont(6.5f, isActive ? QFont::Bold : QFont::Normal));
                    p.setPen(isActive ? QColor(243, 232, 255) : QColor(203, 213, 225));
                    p.drawText(nameR, Qt::AlignVCenter | Qt::AlignLeft, pk.name);

                    // Status badge
                    QColor badgeBg = (pk.status == "success") ? QColor(16, 185, 129)
                        : (pk.status == "running" || pk.status == "uploading") ? QColor(2, 132, 199)
                        : (pk.status == "failed") ? QColor(239, 68, 68) : QColor(71, 85, 105);
                    QRectF statusBadge(pr.right() - 26.0f, py + 6.0f, 22.0f, 14.0f);
                    p.setPen(Qt::NoPen);
                    p.setBrush(badgeBg);
                    p.drawRoundedRect(statusBadge, 3.0, 3.0);
                    p.setFont(makeNodeFont(5.5f, QFont::Bold));
                    p.setPen(Qt::white);
                    p.drawText(statusBadge, Qt::AlignCenter,
                        (pk.status == "success") ? "3D" : (pk.status == "failed") ? "ERR" : "RDY");
                }
            }

            // Bottom Actions: ZIP export & 3D Batch start/stop
            float btmActionY = colY + colH - 52.0f;
            QRectF zipBtn(col4X + 6.0f, btmActionY, colW - 12.0f, 22.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(30, 41, 59));
            p.drawRoundedRect(zipBtn, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.setPen(QColor(226, 232, 240));
            p.drawText(zipBtn, Qt::AlignCenter, "📦 Export ZIP");

            QRectF batchBtn(col4X + 6.0f, btmActionY + 26.0f, colW - 12.0f, 24.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(state.isBatchRunning ? QColor(239, 68, 68) : QColor(147, 51, 234));
            p.drawRoundedRect(batchBtn, 4.0, 4.0);
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(batchBtn, Qt::AlignCenter, state.isBatchRunning ? QString("Stop (%1/%2)").arg(state.batchProgressCompleted).arg(state.batchProgressTotal) : "Run / Resume 3D");

            break;
        }

        default: {
            renderNodeTextField(p, node, "content", textController);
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
