#include "app/ThemePalette.h"
#include "ImageInputPaintSupport.h"
namespace Rendering::Nodes {
void paintImageInputModes(const ImageInputPaintContext &s) {
    auto &p = s.p;
    for (int i = 0; i < 5; ++i) {
        auto r = s.layout.modeTab(i);
        bool active = s.curMode == i;
        s.button(r, "", i, active);
        p.save();
        p.setPen(QPen(active ? UI::Theme::color(255, 255, 255) : UI::Theme::color(133, 177, 198), 1.6));
        p.setBrush(Qt::NoBrush);
        auto c = r.center();
        QRectF box(c.x() - 12 * s.layout.scale, c.y() - 9 * s.layout.scale, 24 * s.layout.scale,
                   18 * s.layout.scale);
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
    }
}
} // namespace Rendering::Nodes
