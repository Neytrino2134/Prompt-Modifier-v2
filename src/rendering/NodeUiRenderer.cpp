#include "NodeUiRenderer.h"
#include <QPainter>
#include <QPainterPath>
#include <QFont>
#include <QColor>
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
    std::string s = node.getTitle() + node.getSubtitle() + node.getContentText();
    for (const auto& [k, v] : node.getProperties()) {
        s += k + "=" + v + ";";
    }
    for (const auto& p : node.getInputPorts()) {
        s += p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0") + ";";
    }
    for (const auto& p : node.getOutputPorts()) {
        s += p.id + ":" + p.name + ":" + (p.isConnected ? "1" : "0") + ";";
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

QImage NodeUiRenderer::renderNodeImage(const Canvas::NodeEntity& node, bool isSelected, bool isHovered) {
    // 2x supersampling for ultra-crisp text and retina rendering
    const float scale = 2.0f;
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

    // 1. Draw outer glowing outline if selected
    if (isSelected) {
        QPainterPath selPath;
        selPath.addRoundedRect(QRectF(1, 1, nw - 2, nh - 2), cornerRadius, cornerRadius);
        p.setPen(QPen(QColor(0, 180, 255, 230), 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(selPath);
    }

    // 2. Node Body Background
    QPainterPath bodyPath;
    bodyPath.addRoundedRect(QRectF(2, 2, nw - 4, nh - 4), cornerRadius, cornerRadius);
    p.setPen(QPen(isSelected ? QColor(0, 150, 255, 200) : (isHovered ? QColor(70, 80, 100) : QColor(45, 52, 65)), 1.5));
    p.setBrush(QColor(22, 25, 32, 245));
    p.drawPath(bodyPath);

    if (node.getKind() == Canvas::NodeKind::RerouteDot) {
        // Simple circular reroute pin
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(80, 180, 255));
        p.drawEllipse(QPointF(nw * 0.5f, nh * 0.5f), 5.0, 5.0);
        return img;
    }

    // 3. Header Banner
    float hdrH = node.getHeaderHeight();
    QPainterPath hdrPath;
    hdrPath.moveTo(2, 2 + cornerRadius);
    hdrPath.arcTo(QRectF(2, 2, cornerRadius * 2, cornerRadius * 2), 180, -90);
    hdrPath.lineTo(nw - 2 - cornerRadius, 2);
    hdrPath.arcTo(QRectF(nw - 2 - cornerRadius * 2, 2, cornerRadius * 2, cornerRadius * 2), 90, -90);
    hdrPath.lineTo(nw - 2, 2 + hdrH);
    hdrPath.lineTo(2, 2 + hdrH);
    hdrPath.closeSubpath();

    DirectX::XMFLOAT4 hc = node.getHeaderColor();
    QColor headerBg = QColor::fromRgbF(hc.x, hc.y, hc.z, hc.w);
    p.setPen(Qt::NoPen);
    p.setBrush(headerBg);
    p.drawPath(hdrPath);

    // Subtle bottom border on header
    p.setPen(QPen(QColor(0, 0, 0, 80), 1.0));
    p.drawLine(QPointF(2, 2 + hdrH), QPointF(nw - 2, 2 + hdrH));

    // Header Title Icon & Text
    QFont titleFont("Segoe UI", 9, QFont::Bold);
    p.setFont(titleFont);
    p.setPen(QColor(255, 255, 255));
    p.drawText(QRectF(12, 2, nw - 24, hdrH), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getTitle()));

    // Kind Badge in Header
    QString kindBadge = QString::fromStdString(node.getSubtitle());
    QFont badgeFont("Segoe UI", 7, QFont::DemiBold);
    p.setFont(badgeFont);
    QFontMetrics fm(badgeFont);
    int badgeW = fm.horizontalAdvance(kindBadge) + 12;
    int badgeH = 16;
    QRectF badgeRect(nw - 10 - badgeW, 2 + (hdrH - badgeH) * 0.5f, badgeW, badgeH);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 100));
    p.drawRoundedRect(badgeRect, 8.0, 8.0);
    p.setPen(QColor(220, 230, 245));
    p.drawText(badgeRect, Qt::AlignCenter, kindBadge);

    // 4. Content Area Layout
    float contentY = 2 + hdrH + 10.0f;
    float contentW = nw - 24.0f;
    float contentH = nh - hdrH - 24.0f;

    switch (node.getKind()) {
        case Canvas::NodeKind::TextInput: {
            // Text Area Container
            QRectF textContainer(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(textContainer, 5.0, 5.0);

            // Text Content
            QFont textFont("Segoe UI", 8);
            p.setFont(textFont);
            p.setPen(QColor(185, 195, 210));
            QString txt = QString::fromStdString(node.getContentText());
            if (txt.isEmpty()) txt = "Enter prompt text here...";
            p.drawText(textContainer.adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, txt);
            break;
        }

        case Canvas::NodeKind::ImageInput: {
            // Drop Zone Area
            QRectF dropZone(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(50, 58, 75), 1.0, Qt::DashLine));
            p.setBrush(QColor(16, 18, 24));
            p.drawRoundedRect(dropZone, 5.0, 5.0);

            QFont tipFont("Segoe UI", 8);
            p.setFont(tipFont);
            p.setPen(QColor(130, 140, 160));
            p.drawText(dropZone, Qt::AlignCenter, "🖼️ Drop image or click to browse");
            break;
        }

        case Canvas::NodeKind::PromptProcessor: {
            // Modifier / Processor Blocks
            QRectF blockRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(blockRect, 5.0, 5.0);

            QFont pFont("Segoe UI", 8);
            p.setFont(pFont);
            p.setPen(QColor(230, 180, 60));
            p.drawText(QRectF(20, contentY + 10, contentW - 16, 20), "⚡ Combines Base + Modifiers");

            p.setPen(QColor(140, 150, 170));
            p.drawText(QRectF(20, contentY + 34, contentW - 16, contentH - 44), Qt::TextWordWrap, "Outputs structured prompt for Image Output generator.");
            break;
        }

        case Canvas::NodeKind::ImageOutput: {
            // Generation Output Area
            QRectF outRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(12, 14, 18));
            p.drawRoundedRect(outRect, 5.0, 5.0);

            // Big Generate Button Area
            QRectF btnRect(24, contentY + 20, contentW - 24, 38);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(24, 140, 75));
            p.drawRoundedRect(btnRect, 6.0, 6.0);

            QFont btnFont("Segoe UI", 9, QFont::Bold);
            p.setFont(btnFont);
            p.setPen(Qt::white);
            p.drawText(btnRect, Qt::AlignCenter, "✨ GENERATE IMAGE");

            QFont resFont("Segoe UI", 7);
            p.setFont(resFont);
            p.setPen(QColor(130, 145, 165));
            p.drawText(QRectF(24, contentY + 70, contentW - 24, 20), Qt::AlignCenter, "Resolution: 1024x1024 | Imagen 3");
            break;
        }

        case Canvas::NodeKind::Note: {
            // Note Paper Area
            QRectF noteRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(80, 75, 40), 1.0));
            p.setBrush(QColor(35, 33, 20));
            p.drawRoundedRect(noteRect, 5.0, 5.0);

            QFont noteFont("Segoe UI", 8);
            p.setFont(noteFont);
            p.setPen(QColor(230, 220, 160));
            p.drawText(noteRect.adjusted(8, 6, -8, -6), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, QString::fromStdString(node.getContentText()));
            break;
        }

        default: {
            QRectF defRect(12, contentY, contentW, contentH);
            p.setPen(QPen(QColor(36, 42, 54), 1.0));
            p.setBrush(QColor(14, 16, 22));
            p.drawRoundedRect(defRect, 5.0, 5.0);
            break;
        }
    }

    // 5. Port Sockets & Port Labels
    QFont portFont("Segoe UI", 7, QFont::DemiBold);
    p.setFont(portFont);

    // Input Ports
    for (const auto& port : node.getInputPorts()) {
        float px = port.localPos.x;
        float py = port.localPos.y;
        float r = port.radius;

        DirectX::XMFLOAT4 pc = port.getColor();
        QColor portColor = QColor::fromRgbF(pc.x, pc.y, pc.z, pc.w);

        // Socket circle pin
        p.setPen(QPen(port.isConnected ? Qt::white : QColor(25, 28, 36), 1.5));
        p.setBrush(portColor);
        p.drawEllipse(QPointF(px, py), r, r);

        // Inner glowing core
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(px, py), r * 0.4f, r * 0.4f);

        // Socket Label Text
        p.setPen(QColor(200, 210, 225));
        p.drawText(QPointF(px + r + 6.0f, py + 3.5f), QString::fromStdString(port.name));
    }

    // Output Ports
    for (const auto& port : node.getOutputPorts()) {
        float px = port.localPos.x;
        float py = port.localPos.y;
        float r = port.radius;

        DirectX::XMFLOAT4 pc = port.getColor();
        QColor portColor = QColor::fromRgbF(pc.x, pc.y, pc.z, pc.w);

        // Socket circle pin
        p.setPen(QPen(port.isConnected ? Qt::white : QColor(25, 28, 36), 1.5));
        p.setBrush(portColor);
        p.drawEllipse(QPointF(px, py), r, r);

        // Inner core
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(px, py), r * 0.4f, r * 0.4f);

        // Socket Label Text (right-aligned before socket)
        QString pName = QString::fromStdString(port.name);
        QFontMetrics pfm(portFont);
        int tw = pfm.horizontalAdvance(pName);
        p.setPen(QColor(200, 210, 225));
        p.drawText(QPointF(px - r - 6.0f - tw, py + 3.5f), pName);
    }

    return img;
}

} // namespace Rendering
