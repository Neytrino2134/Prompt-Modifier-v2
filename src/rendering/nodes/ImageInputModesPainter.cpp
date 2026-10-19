#include "app/ThemePalette.h"
#include "ImageInputPaintSupport.h"
#include <QPainterPath>
namespace Rendering::Nodes {
void paintImageInputModes(const ImageInputPaintContext &s) {
    auto &p = s.p;
    for (int i = 0; i < 5; ++i) {
        auto r = s.layout.modeTab(i);
        bool active = s.curMode == i;
        s.button(r, "", i, active);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);p.translate(r.center());
        const qreal scale=std::min(r.width()-24.,74.)/64.;p.scale(scale,scale);
        const auto ink=UI::Theme::color(active?QColor(235,249,255):QColor(195,228,246));
        const auto accent=UI::Theme::primary();
        auto stroke=[&](QColor color,qreal width=3.){p.setPen(QPen(color,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);};
        auto photo=[&](QRectF box){
            QPainterPath clip;clip.addRoundedRect(box,3,3);p.save();p.setClipPath(clip);
            p.setPen(Qt::NoPen);p.setBrush(accent);
            p.drawEllipse(QPointF(box.x()+box.width()*.73,box.y()+box.height()*.3),box.width()*.1,box.width()*.1);
            QPainterPath mountain;mountain.moveTo(box.bottomLeft());mountain.lineTo(box.left(),box.y()+box.height()*.84);
            mountain.lineTo(box.x()+box.width()*.3,box.y()+box.height()*.47);
            mountain.lineTo(box.x()+box.width()*.56,box.y()+box.height()*.76);
            mountain.lineTo(box.x()+box.width()*.68,box.y()+box.height()*.63);
            mountain.lineTo(box.right(),box.y()+box.height()*.94);mountain.lineTo(box.bottomRight());mountain.closeSubpath();p.drawPath(mountain);
            p.restore();stroke(ink);p.drawRoundedRect(box,3,3);
        };
        const QPointF c(0,0);const QRectF box(-25,-20,50,42);
        if (i == 1) {
            QColor tint=accent;tint.setAlpha(45);p.fillRect(QRectF(-16,-16,32,32),tint);
            stroke(accent.darker(150),.8);p.drawLine(QPointF(0,-16),QPointF(0,16));p.drawLine(QPointF(-16,0),QPointF(16,0));
            stroke(ink,3.4);QPainterPath crop;crop.moveTo(-16,-25);crop.lineTo(-16,16);crop.lineTo(25,16);
            crop.moveTo(-25,-16);crop.lineTo(16,-16);crop.lineTo(16,25);p.drawPath(crop);
        } else if (i == 2) {
            stroke(accent.darker(135));p.drawRoundedRect(QRectF(-13,-23,39,36),2,2);
            photo({-25,-9,38,34});
        } else if (i == 3) {
            for(int row=0;row<2;++row)for(int col=0;col<2;++col){
                QColor fill=ink;if(row!=col){fill=accent;fill.setAlpha(100);}
                p.setPen(QPen(ink,1.5));p.setBrush(fill);p.drawRoundedRect(QRectF(-23+col*25,-23+row*25,21,21),2.5,2.5);
            }
        } else if (i == 4) {
            stroke(accent.darker(120));p.drawRoundedRect(QRectF(-24,-24,35,37),3,3);
            stroke(accent.lighter(130));p.drawRoundedRect(QRectF(-17,-16,35,37),3,3);
            photo({-10,-8,35,34});
        } else {
            photo(box);
        }
        p.restore();
    }
}
} // namespace Rendering::Nodes
