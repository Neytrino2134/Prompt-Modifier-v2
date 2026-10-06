#include "NodePainters.h"
#include "NodePaintPrimitives.h"

namespace Rendering::Nodes {

void paintHeader(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const float nw = context.width;
    const float hdrH = context.headerHeight;

    // 2. Fill Header Banner (Unified Grey/Dark Slate)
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

}

} // namespace Rendering::Nodes
