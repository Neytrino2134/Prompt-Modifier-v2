#include "app/ThemePalette.h"
#include "app/Localization.h"
#include "ImageInputPaintSupport.h"
#include <QPainterPath>
namespace Rendering::Nodes {
void paintImageInputModes(const ImageInputPaintContext &s) {
    auto &p = s.p;
    if (s.layout.fullscreen) { // compact tab strip in the middle of the top edge
        p.setPen(QPen(UI::Theme::color(51, 65, 85, 220), 1.0));
        p.setBrush(UI::Theme::color(11, 19, 30, 240));
        p.drawRoundedRect(s.layout.fsTabs, 10, 10);
        const char *names[] = {"Original", "Crop", "Multiple Frames", "Grid", "Batch Processing"};
        for (int i = 0; i < 5; ++i)
            s.button(s.layout.modeTab(i), names[i], i, s.curMode == i);
        return;
    }
    for (int i = 0; i < 5; ++i) {
        auto r = s.layout.modeTab(i);
        bool active = s.curMode == i;
        s.button(r, "", i, active);
        p.save();
        p.setClipRect(r.adjusted(4,4,-4,-35));p.setOpacity(s.layout.modesProgress);
        p.setRenderHint(QPainter::Antialiasing);p.translate(r.center()+QPointF(0,-12));
        const qreal scale=std::min(r.width()-30.,58.)/64.;p.scale(scale,scale);
        const auto ink=UI::Theme::color(active?QColor(235,249,255):QColor(195,228,246));
        const auto accent=UI::Theme::primary();
        auto stroke=[&](QColor color,qreal width=3.){p.setPen(QPen(color,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);};
        auto frame=[&](QRectF box,QColor color,std::initializer_list<QRectF> foreground){
            QPainterPath visible;visible.addRect(QRectF(-64,-64,128,128));
            for(const auto& front:foreground){QPainterPath cover;cover.addRoundedRect(front.adjusted(-1.5,-1.5,1.5,1.5),4.5,4.5);visible=visible.subtracted(cover);}
            p.save();p.setClipPath(visible,Qt::IntersectClip);stroke(color);p.drawRoundedRect(box,3,3);p.restore();
        };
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
            frame({-13,-23,39,36},accent.darker(135),{{-25,-9,38,34}});
            photo({-25,-9,38,34});
        } else if (i == 3) {
            for(int row=0;row<2;++row)for(int col=0;col<2;++col){
                QColor fill=ink;if(row!=col){fill=accent;fill.setAlpha(100);}
                p.setPen(QPen(ink,1.5));p.setBrush(fill);p.drawRoundedRect(QRectF(-23+col*25,-23+row*25,21,21),2.5,2.5);
            }
        } else if (i == 4) {
            frame({-24,-24,35,37},accent.darker(120),{{-17,-16,35,37},{-10,-8,35,34}});
            frame({-17,-16,35,37},accent.lighter(130),{{-10,-8,35,34}});
            photo({-10,-8,35,34});
        } else {
            photo(box);
        }
        p.restore();
        const char* labels[]={"Original","Crop","Multiple Frames","Grid","Batch Processing"};
        p.setFont(makeNodeFont(7.f,QFont::DemiBold));
        p.setPen(UI::Theme::color(active?QColor(235,249,255):QColor(170,199,220)));
        p.drawText(QRectF(r.left()+5,r.bottom()-35,r.width()-10,30),Qt::AlignCenter|Qt::TextWordWrap,UI::I18n::text(labels[i]));
    }
    const auto toggle=s.layout.modesToggle();
    s.button(toggle,"",Canvas::ImageInputLayout::ToggleModes);
    drawHeaderIcon(p,float(toggle.center().x()),float(toggle.center().y()),s.layout.modesCollapsed?13:10,UI::Theme::color(185,214,235));
}
} // namespace Rendering::Nodes
