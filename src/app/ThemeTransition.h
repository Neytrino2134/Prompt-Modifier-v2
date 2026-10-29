#pragma once
#include "ThemePalette.h"
#include <QApplication>
#include <QDialog>
#include <QMainWindow>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QVariantAnimation>
#include <cmath>
#include <functional>
#include <utility>

namespace UI {
// Covers the app windows while a theme is applied: a short "applying" intro plays,
// the blocking restyle runs behind a frozen snapshot, then the snapshot crossfades
// into the new theme. It is its own layered window so it also covers the D3D canvas.
class ThemeTransitionOverlay final : public QWidget {
public:
    static ThemeTransitionOverlay* start(const Theme::Palette& next,std::function<void()> apply) {
        QWidget* focus=QApplication::activeModalWidget();
        QRegion area;QRect bounds;QScreen* screen=nullptr;
        for(auto* window:QApplication::topLevelWidgets()) {
            if(!window->isVisible() || window->isMinimized() || window->property("themeTransition").toBool())continue;
            if(!qobject_cast<QMainWindow*>(window) && !qobject_cast<QDialog*>(window))continue;
            if(!screen)screen=window->screen();
            if(window->screen()!=screen)continue;
            area+=window->frameGeometry();bounds|=window->frameGeometry();
            if(!focus && window->isActiveWindow())focus=window;
        }
        if(!screen || bounds.isEmpty())return nullptr;
        bounds&=screen->geometry();
        const auto origin=screen->geometry().topLeft();
        auto* overlay=new ThemeTransitionOverlay(next,std::move(apply));
        overlay->m_snapshot=screen->grabWindow(0,bounds.x()-origin.x(),bounds.y()-origin.y(),bounds.width(),bounds.height());
        overlay->m_area=area.translated(-bounds.topLeft());
        const QRect card=focus?focus->frameGeometry():bounds;
        overlay->m_center=card.center()-bounds.topLeft();
        overlay->setGeometry(bounds);overlay->show();overlay->repaint(); // first frame before any further work
        return overlay;
    }
    bool pending() const{return m_apply!=nullptr;}

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setClipRegion(m_area);
        const qreal reveal=m_outro?m_t:1.;   // snapshot opacity
        const qreal show=m_t;                // card / wash opacity
        p.setOpacity(reveal);p.drawPixmap(rect(),m_snapshot);
        p.setOpacity(1);
        QColor wash=m_accent;wash.setAlphaF(.10*show);p.fillRect(rect(),wash);
        if(show<=.01)return;
        // Centered card: spinner ring, title and theme name.
        p.setOpacity(show);
        const qreal scale=.94+.06*show;
        p.translate(m_center);p.scale(scale,scale);
        const QRectF box(-150,-38,300,76);
        QPainterPath shape;shape.addRoundedRect(box,16,16);
        p.fillPath(shape,QColor(13,23,37,236));
        QColor edge=m_accent;edge.setAlphaF(.55);p.setPen(QPen(edge,1.2));p.drawPath(shape);
        const QPointF spin(box.left()+38,0);
        p.setPen(QPen(QColor(255,255,255,28),3.2));p.setBrush(Qt::NoBrush);p.drawEllipse(spin,15,15);
        QConicalGradient sweep(spin,-m_angle);sweep.setColorAt(0,m_accent);sweep.setColorAt(.7,QColor(m_accent.red(),m_accent.green(),m_accent.blue(),0));sweep.setColorAt(1,m_accent);
        p.setPen(QPen(QBrush(sweep),3.2,Qt::SolidLine,Qt::RoundCap));
        p.drawArc(QRectF(spin.x()-15,-15,30,30),int(m_angle*16),int(-260*16));
        p.setBrush(m_secondary);p.setPen(Qt::NoPen);p.drawEllipse(spin,3.5,3.5);
        auto font=p.font();font.setPixelSize(15);font.setBold(true);p.setFont(font);p.setPen(QColor("#e2ecfa"));
        p.drawText(QRectF(box.left()+66,-26,box.width()-80,26),Qt::AlignLeft|Qt::AlignBottom,QStringLiteral("Применение темы…"));
        font.setPixelSize(12);font.setBold(false);p.setFont(font);p.setPen(m_accent);
        p.drawText(QRectF(box.left()+66,2,box.width()-80,22),Qt::AlignLeft|Qt::AlignTop,m_name);
    }

private:
    ThemeTransitionOverlay(const Theme::Palette& next,std::function<void()> apply)
        :QWidget(nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::WindowDoesNotAcceptFocus|Qt::NoDropShadowWindowHint),
          m_apply(std::move(apply)),m_accent(next.primary),m_secondary(next.secondary),m_name(next.name) {
        setProperty("themeTransition",true);setProperty("themeFixedColors",true);
        setAttribute(Qt::WA_TranslucentBackground);setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_ShowWithoutActivating);setAttribute(Qt::WA_DeleteOnClose);
        m_spin.setInterval(16);
        connect(&m_spin,&QTimer::timeout,this,[this]{m_angle=std::fmod(m_angle+9,360.);update();});
        m_spin.start();
        m_animation.setDuration(260);m_animation.setStartValue(0.);m_animation.setEndValue(1.);
        m_animation.setEasingCurve(QEasingCurve::OutCubic);
        connect(&m_animation,&QVariantAnimation::valueChanged,this,[this](const QVariant& v){m_t=v.toReal();update();});
        connect(&m_animation,&QVariantAnimation::finished,this,[this]{
            if(m_outro){close();return;}
            // Let the finished intro frame reach the screen, then block on the restyle.
            repaint();
            QTimer::singleShot(0,this,[this]{
                if(auto apply=std::exchange(m_apply,nullptr))apply();
                m_outro=true;m_animation.setDuration(420);m_animation.setStartValue(1.);m_animation.setEndValue(0.);
                m_animation.setEasingCurve(QEasingCurve::InOutCubic);m_animation.start();
            });
        });
        m_animation.start();
    }
    std::function<void()> m_apply;
    QColor m_accent,m_secondary;QString m_name;
    QPixmap m_snapshot;QRegion m_area;QPoint m_center;
    QTimer m_spin;QVariantAnimation m_animation;
    qreal m_t=0,m_angle=90;bool m_outro=false;
};
}
