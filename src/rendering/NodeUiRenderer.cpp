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
                    "HB" + std::to_string(node.getHoveredHeaderButton()) + ":" +
                    node.getTitle() + ":" + node.getSubtitle() + ":" + node.getContentText() + ":" +
                    node.getImagePathA() + ":" + node.getImagePathB() + ":" +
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
    float hdrH = 28.0f;
    QRectF hdrRect(0, 0, nw, 2.0f + hdrH);
    p.fillRect(hdrRect, QColor(36, 46, 62));

    // Subtle bottom border on header
    p.setPen(QPen(QColor(25, 33, 46), 1.0));
    p.drawLine(QPointF(0, 2.0f + hdrH), QPointF(nw, 2.0f + hdrH));

    int hoveredBtn = node.getHoveredHeaderButton();

    // Left Header Controls:
    // Collapse Chevron (at cx = 14, cy = 16)
    bool isChevronHovered = (hoveredBtn == 10);
    if (isChevronHovered) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 24));
        p.drawRoundedRect(QRectF(14.0f - 7.5f, 16.0f - 7.5f, 15.0f, 15.0f), 3.0, 3.0);
    }
    QColor chevCol = isChevronHovered ? QColor(241, 245, 249) : QColor(148, 163, 184);
    p.setPen(QPen(chevCol, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (node.isCollapsed()) {
        p.drawLine(QPointF(11.5, 13.5), QPointF(14.0, 16.5));
        p.drawLine(QPointF(14.0, 16.5), QPointF(16.5, 13.5));
    } else {
        p.drawLine(QPointF(11.5, 16.5), QPointF(14.0, 13.5));
        p.drawLine(QPointF(14.0, 13.5), QPointF(16.5, 16.5));
    }

    // Pin Icon (at cx = 32, cy = 16)
    bool isPinHovered = (hoveredBtn == 11);
    if (isPinHovered) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 24));
        p.drawRoundedRect(QRectF(32.0f - 7.5f, 16.0f - 7.5f, 15.0f, 15.0f), 3.0, 3.0);
    }
    QColor pinCol = node.isPinned() ? QColor(56, 189, 248) : (isPinHovered ? QColor(241, 245, 249) : QColor(148, 163, 184));
    p.setPen(QPen(pinCol, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(29.0, 12.5), QPointF(35.0, 12.5));
    p.drawLine(QPointF(30.0, 12.5), QPointF(30.0, 16.0));
    p.drawLine(QPointF(34.0, 12.5), QPointF(34.0, 16.0));
    p.drawLine(QPointF(28.0, 16.0), QPointF(36.0, 16.0));
    p.drawLine(QPointF(32.0, 16.0), QPointF(32.0, 20.0));

    // Title Text
    p.setFont(makeNodeFont(9.5f, QFont::Bold));
    p.setPen(QColor(248, 250, 252));
    p.drawText(QRectF(46, 2, nw - 260, hdrH), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getTitle()));

    // Right Header Action Buttons (10 Buttons spaced with 20px pitch)
    for (int i = 0; i < 10; ++i) {
        float btnCx = nw - 16.0f - (i * 20.0f);
        float btnCy = 2.0f + hdrH * 0.5f;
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
    float contentY = 2 + hdrH + 6.0f;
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
            p.setPen(QPen(node.isTextEditing() ? QColor(56, 189, 248) : QColor(30, 41, 59), 1.0));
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
            QRectF dropZone(10, contentY, contentW, contentH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0, Qt::DashLine));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(dropZone, 5.0, 5.0);

            if (!node.getImagePathA().empty() && QFile::exists(QString::fromStdString(node.getImagePathA()))) {
                QImage imgFile(QString::fromStdString(node.getImagePathA()));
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
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.5f));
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
            QRectF outRect(10, contentY, contentW, contentH);
            p.setPen(QPen(QColor(47, 59, 82), 1.0));
            p.setBrush(QColor(15, 21, 32));
            p.drawRoundedRect(outRect, 5.0, 5.0);

            std::string dispImg = !node.getOutputImagePath().empty() ? node.getOutputImagePath() : node.getImagePathA();
            if (!dispImg.empty() && QFile::exists(QString::fromStdString(dispImg))) {
                QImage preview(QString::fromStdString(dispImg));
                if (!preview.isNull()) {
                    QRectF imgBox(16, contentY + 8, contentW - 12, contentH - 46);
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(imgBox, 4.0, 4.0);
                    p.setClipPath(clip);
                    QImage scaled = preview.scaled(imgBox.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        imgBox.x() + (imgBox.width() - scaled.width()) * 0.5f,
                        imgBox.y() + (imgBox.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.5f));
                p.setPen(QColor(148, 163, 184));
                p.drawText(QRectF(10, contentY + 8, contentW, contentH - 46), Qt::AlignCenter, "✨ Generated Image will appear here");
            }

            // Generate Button at the bottom
            float genBtnY = contentY + contentH - 34.0f;
            QRectF genBtn(16, genBtnY, contentW - 12, 28);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(16, 185, 129));
            p.drawRoundedRect(genBtn, 5.0, 5.0);
            p.setFont(makeNodeFont(8.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(genBtn, Qt::AlignCenter, "⚡ GENERATE IMAGE");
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
