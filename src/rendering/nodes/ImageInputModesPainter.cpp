#include "ImageInputPaintSupport.h"
namespace Rendering::Nodes {
void paintImageInputModes(const ImageInputPaintContext &s) {
    static const QStringList titles{"Original", "Single Crop", "Multiple Frames", "Multiple Grid", "Batch"};
    auto &p = s.p;
    for (int i = 0; i < 5; ++i) {
        auto r = s.layout.modeTab(i);
        bool active = s.curMode == i;
        s.button(r, "", i, active);
        p.save();
        p.setPen(QPen(active ? QColor(255, 255, 255) : QColor(133, 177, 198), 1.6));
        p.setBrush(Qt::NoBrush);
        auto c = QPointF(r.center().x(), r.top() + 14 * s.layout.scale);
        QRectF box(c.x() - 8, c.y() - 6, 16, 12);
        if (i == 1) {
            p.drawLine(box.topLeft(), box.bottomLeft());
            p.drawLine(box.bottomLeft(), box.bottomRight());
            p.drawLine(box.topRight(), box.bottomRight());
            p.drawLine(box.topLeft(), box.topRight());
            p.drawLine(QPointF(box.left() - 3, box.top() + 3), QPointF(box.right() + 3, box.top() + 3));
        } else if (i == 2) {
            p.drawRect(box.translated(-3, -2));
            p.drawRect(box.translated(3, 2));
        } else if (i == 3) {
            p.drawRect(box);
            p.drawLine(QPointF(c.x(), box.top()), QPointF(c.x(), box.bottom()));
            p.drawLine(QPointF(box.left(), c.y()), QPointF(box.right(), c.y()));
        } else if (i == 4) {
            p.drawRect(box);
            p.drawLine(QPointF(box.left(), box.top() - 3), QPointF(c.x(), box.top() - 3));
        } else {
            p.drawRect(box);
            p.drawEllipse(QPointF(c.x() - 3, c.y() - 2), 1.5, 1.5);
            p.drawLine(QPointF(box.left() + 2, box.bottom() - 2), QPointF(c.x() + 2, c.y()));
        }
        p.restore();
        p.setPen(active ? Qt::white : QColor(172, 194, 212));
        p.setFont(makeNodeFont(7.5f * s.layout.scale, QFont::DemiBold));
        p.drawText(r.adjusted(1, 26 * s.layout.scale, -1, -3), Qt::AlignCenter, titles[i]);
    }
}
} // namespace Rendering::Nodes
