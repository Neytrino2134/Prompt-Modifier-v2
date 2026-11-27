#include "FlowBar.h"
#include "MeshFlowTheme.h"
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QtMath>

namespace MeshFlow::Ui {
namespace {
constexpr double kBreathSeconds=2.6;  // one breath of the track
constexpr double kFlowPixels=90;      // light speed along the fill, px/s
constexpr double kFlowPeriod=220;     // distance between two lights, px
constexpr double kSweepSeconds=2.2;   // unknown progress: there and back
QColor withAlpha(QColor color,double alpha) {color.setAlphaF(float(qBound(0.0,alpha,1.0)));return color;}
}

FlowBar::FlowBar(QWidget* parent):QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    m_timer=new QTimer(this);
    m_timer->setInterval(33);
    connect(m_timer,&QTimer::timeout,this,qOverload<>(&QWidget::update));
    m_clock.start();
}
QSize FlowBar::sizeHint() const {return {160,10};}
QSize FlowBar::minimumSizeHint() const {return {40,10};}

void FlowBar::setState(State state) {
    if(m_state==state)return;
    m_state=state;
    if(state==State::Running)m_clock.restart();
    animate(isVisible());
    update();
}
void FlowBar::setDimmed(bool dimmed) {
    if(m_dimmed==dimmed)return;
    m_dimmed=dimmed;
    update();
}
void FlowBar::setProgress(double progress) {
    m_progress=progress<0?-1:qMin(1.0,progress);
    update();
}
void FlowBar::animate(bool visible) {
    if(visible && m_state==State::Running)m_timer->start();
    else m_timer->stop();
}
void FlowBar::showEvent(QShowEvent* event) {QWidget::showEvent(event);animate(true);}
void FlowBar::hideEvent(QHideEvent* event) {QWidget::hideEvent(event);animate(false);}

void FlowBar::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if(m_dimmed)p.setOpacity(0.35);
    const QRectF track=QRectF(rect()).adjusted(0,0.5,0,-0.5);
    const double radius=track.height()/2;
    QPainterPath shape;
    shape.addRoundedRect(track,radius,radius);
    p.fillPath(shape,QColor("#0c1622"));
    if(m_state==State::Idle)return;

    if(m_state!=State::Running) {
        const double filled=m_state==State::Done?1.0:qMax(0.0,m_progress);
        const QColor color=m_state==State::Done?Theme::ok:Theme::error;
        // A failed task keeps a tint over the whole track so it reads even at 0 %.
        if(m_state==State::Failed)p.fillPath(shape,withAlpha(color,0.28));
        if(filled>0) {
            p.setClipPath(shape);
            p.setBrush(withAlpha(color,0.85));
            p.drawRoundedRect(QRectF(track.left(),track.top(),qMax(track.height(),track.width()*filled),track.height()),radius,radius);
        }
        return;
    }

    const double seconds=m_clock.elapsed()/1000.0;
    const double breath=0.5-0.5*qCos(seconds*2*M_PI/kBreathSeconds); // 0..1, eased
    p.fillPath(shape,withAlpha(Theme::accent,0.07+0.17*breath));

    QRectF fill;
    if(m_progress<0) {
        const double length=qMax(48.0,track.width()*0.28);
        const double position=0.5-0.5*qCos(seconds*2*M_PI/kSweepSeconds);
        fill=QRectF(track.left()+(track.width()-length)*position,track.top(),length,track.height());
    } else {
        if(m_progress<=0)return;
        fill=QRectF(track.left(),track.top(),qMax(track.height(),track.width()*m_progress),track.height());
    }
    QPainterPath filled;
    filled.addRoundedRect(fill,radius,radius);
    filled=filled.intersected(shape);

    QLinearGradient base(fill.left(),0,fill.right(),0);
    if(m_progress<0) {
        base.setColorAt(0,withAlpha(Theme::accentStrong,0.0));
        base.setColorAt(0.5,Theme::accent);
        base.setColorAt(1,withAlpha(Theme::accentStrong,0.0));
    } else {
        base.setColorAt(0,Theme::accentStrong);
        base.setColorAt(1,QColor("#00a9e0"));
    }
    p.fillPath(filled,base);

    // The flowing light: a repeating gradient that moves to the right.
    const double offset=std::fmod(seconds*kFlowPixels,kFlowPeriod);
    QLinearGradient light(offset,0,offset+kFlowPeriod,0);
    light.setSpread(QGradient::RepeatSpread);
    const QColor shine("#9ff3ff");
    light.setColorAt(0.0,withAlpha(shine,0.0));
    light.setColorAt(0.35,withAlpha(shine,0.0));
    light.setColorAt(0.5,withAlpha(shine,0.45+0.25*breath));
    light.setColorAt(0.65,withAlpha(shine,0.0));
    light.setColorAt(1.0,withAlpha(shine,0.0));
    p.fillPath(filled,light);
}
}
