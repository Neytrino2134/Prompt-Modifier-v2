#include "ImageInputPaintSupport.h"
namespace Rendering::Nodes {
void paintImageInputModes(const ImageInputPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    const int curMode = state.curMode;
    // ==========================================
    // 1. TOP MODE TABS (4 Large Prominent Cards)
    // ==========================================
    // 0: Single Image, 1: Multiple Frames, 2: Multiple Grid, 3: Batch
    int activeTabIndex = Canvas::ImageInputLayout::modeToTabIndex(curMode);
    struct TabDef {
        QString title;
        int iconType; // 0: single, 1: frames, 2: grid, 3: batch
    };
    std::vector<TabDef> tabDefs = {
        {"Single Image", 0}, {"Multiple Frames", 1}, {"Multiple Grid", 2}, {"Batch", 3}};

    for (int i = 0; i < 4; ++i) {
        QRectF tRect = layout.modeTab(i);
        bool isActive = (i == activeTabIndex);
        bool isHover = (node.getHoveredEditorControl() == i);

        p.setPen(isActive ? QPen(QColor(14, 165, 233), 1.5) : QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(isActive ? QColor(14, 116, 144, 80) : isHover ? QColor(24, 36, 52) : QColor(15, 23, 42));
        p.drawRoundedRect(tRect, 7.0, 7.0);

        // Tab Vector Icon
        QPointF c = tRect.center();
        float iconY = tRect.top() + 16.0f * layout.scale;
        p.save();
        p.setPen(QPen(isActive  ? QColor(0, 210, 255)
                      : isHover ? QColor(226, 232, 240)
                                : QColor(148, 163, 184),
                      1.4));
        p.setBrush(Qt::NoBrush);

        if (tabDefs[i].iconType == 0) {
            // Single image
            p.drawRoundedRect(QRectF(c.x() - 9, iconY - 7, 18, 14), 2.0, 2.0);
            p.drawEllipse(QPointF(c.x() - 4, iconY - 2), 2, 2);
            QPainterPath mtn;
            mtn.moveTo(c.x() - 7, iconY + 5);
            mtn.lineTo(c.x() - 1, iconY);
            mtn.lineTo(c.x() + 4, iconY + 5);
            p.drawPath(mtn);
        } else if (tabDefs[i].iconType == 1) {
            // Multiple frames (overlapping squares)
            p.drawRoundedRect(QRectF(c.x() - 9, iconY - 7, 12, 10), 1.5, 1.5);
            p.drawRoundedRect(QRectF(c.x() - 3, iconY - 3, 12, 10), 1.5, 1.5);
        } else if (tabDefs[i].iconType == 2) {
            // Multiple grid (2x2 grid)
            QRectF gr(c.x() - 8, iconY - 7, 16, 14);
            p.drawRoundedRect(gr, 2.0, 2.0);
            p.drawLine(QPointF(gr.center().x(), gr.top()), QPointF(gr.center().x(), gr.bottom()));
            p.drawLine(QPointF(gr.left(), gr.center().y()), QPointF(gr.right(), gr.center().y()));
        } else {
            // Batch (folder icon)
            QPainterPath fld;
            fld.moveTo(c.x() - 8, iconY - 5);
            fld.lineTo(c.x() - 3, iconY - 5);
            fld.lineTo(c.x() - 1, iconY - 3);
            fld.lineTo(c.x() + 8, iconY - 3);
            fld.lineTo(c.x() + 8, iconY + 6);
            fld.lineTo(c.x() - 8, iconY + 6);
            fld.closeSubpath();
            p.drawPath(fld);
        }
        p.restore();

        // Label
        p.setFont(makeNodeFont(7.0f * layout.scale, isActive ? QFont::Bold : QFont::DemiBold));
        p.setPen(isActive ? QColor(255, 255, 255) : QColor(148, 163, 184));
        QRectF txtRect(tRect.left() + 2, tRect.bottom() - 20.0f * layout.scale, tRect.width() - 4,
                       16.0f * layout.scale);
        p.drawText(txtRect, Qt::AlignCenter, tabDefs[i].title);
    }
}
} // namespace Rendering::Nodes
