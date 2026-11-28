#include "Notifications.h"
#include "MeshFlowTheme.h"
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QVariantAnimation>

namespace MeshFlow::Ui {
namespace {
constexpr int kWidth=372, kHeight=96;
constexpr int kShadow=10;   // transparent border around the card for its shadow
constexpr int kMargin=6;    // between the shadow and the screen edge
constexpr int kSpacing=-6;  // shadows of neighbours overlap
constexpr int kSlide=48;
QColor withAlpha(QColor color,double alpha) {color.setAlphaF(float(alpha));return color;}
}

QString clockText(qint64 ms) {
    const qint64 s=qMax<qint64>(0,ms)/1000;
    return s>=3600?QStringLiteral("%1:%2:%3").arg(s/3600).arg((s/60)%60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'))
                  :QStringLiteral("%1:%2").arg(s/60,2,10,QChar('0')).arg(s%60,2,10,QChar('0'));
}

Toast::Toast(const ActivityEntry& entry)
    :QWidget(nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::WindowDoesNotAcceptFocus),m_entry(entry) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedSize(kWidth+2*kShadow,kHeight+2*kShadow);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setToolTip(m_entry.detail);
    m_lifeMs=m_remainingMs=m_entry.state==ActivityState::Failed || m_entry.warnings>0?10000:6000;

    m_fade=new QVariantAnimation(this);
    m_fade->setDuration(260);
    m_fade->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_fade,&QVariantAnimation::valueChanged,this,[this](const QVariant& v){m_shown=v.toDouble();place();});
    connect(m_fade,&QVariantAnimation::finished,this,[this]{if(m_leaving){hide();deleteLater();}});
    m_slide=new QVariantAnimation(this);
    m_slide->setDuration(220);
    m_slide->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_slide,&QVariantAnimation::valueChanged,this,[this](const QVariant& v){m_target=v.toPoint();place();});

    m_timer=new QTimer(this);
    m_timer->setInterval(33);
    connect(m_timer,&QTimer::timeout,this,&Toast::tick);
}

void Toast::place() {
    setWindowOpacity(m_shown);
    move(m_target+QPoint(int((1.0-m_shown)*kSlide),0));
}
void Toast::appearAt(const QPoint& position) {
    m_target=position;
    place();
    show();
    m_fade->setStartValue(0.0);
    m_fade->setEndValue(1.0);
    m_fade->start();
    m_frame.start();
    m_timer->start();
}
void Toast::moveTo(const QPoint& position) {
    if(position==m_target && m_slide->state()!=QAbstractAnimation::Running)return;
    m_slide->stop();
    m_slide->setStartValue(m_target);
    m_slide->setEndValue(position);
    m_slide->start();
}
void Toast::dismiss() {
    if(m_leaving)return;
    m_leaving=true;
    m_timer->stop();
    emit closed(this);
    m_fade->stop();
    m_fade->setDuration(200);
    m_fade->setStartValue(m_shown);
    m_fade->setEndValue(0.0);
    m_fade->start();
}
void Toast::tick() {
    const qint64 passed=m_frame.restart();
    if(!m_hovered)m_remainingMs-=passed;
    if(m_remainingMs<=0)dismiss();
    else update();
}

QRect Toast::closeRect() const {return {kShadow+kWidth-32,kShadow+8,24,24};}
void Toast::enterEvent(QEnterEvent*) {m_hovered=true;update();}
void Toast::leaveEvent(QEvent*) {m_hovered=false;m_closeHovered=false;update();}
void Toast::mouseMoveEvent(QMouseEvent* event) {
    const bool over=closeRect().contains(event->position().toPoint());
    if(over!=m_closeHovered) {m_closeHovered=over;update();}
}
void Toast::mouseReleaseEvent(QMouseEvent* event) {
    const auto point=event->position().toPoint();
    if(!rect().adjusted(kShadow,kShadow,-kShadow,-kShadow).contains(point))return;
    if(event->button()==Qt::LeftButton && !closeRect().contains(point))emit activated(m_entry);
    dismiss();
}

void Toast::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool failed=m_entry.state==ActivityState::Failed;
    const bool warned=!failed && m_entry.warnings>0;
    const QColor accent=failed?Theme::error:warned?Theme::warning:Theme::ok;
    const QRectF card(kShadow,kShadow,kWidth,kHeight);

    // Soft shadow.
    p.setPen(Qt::NoPen);
    for(int i=kShadow;i>0;--i) {
        p.setBrush(QColor(0,0,0,5+(kShadow-i)*2));
        p.drawRoundedRect(card.adjusted(-i,-i+2,i,i+2),14+i,14+i);
    }
    QPainterPath shape;
    shape.addRoundedRect(card,14,14);
    QLinearGradient body(card.topLeft(),card.bottomRight());
    body.setColorAt(0,QColor(m_hovered?"#18304a":"#14263b"));
    body.setColorAt(1,QColor("#0d1826"));
    p.fillPath(shape,body);
    // A glow of the state colour from the icon side.
    QRadialGradient glow(card.left()+40,card.center().y(),150);
    glow.setColorAt(0,withAlpha(accent,0.20));
    glow.setColorAt(1,withAlpha(accent,0.0));
    p.fillPath(shape,glow);
    p.setPen(QPen(withAlpha(accent,0.45),1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(card.adjusted(0.5,0.5,-0.5,-0.5),14,14);

    // State icon: check mark, exclamation mark or cross in a circle.
    const QPointF centre(card.left()+40,card.center().y()-1);
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(accent,0.18));
    p.drawEllipse(centre,20,20);
    p.setBrush(accent);
    p.drawEllipse(centre,13,13);
    p.setPen(QPen(QColor("#07121d"),2.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(failed) {
        p.drawLine(centre+QPointF(-4.5,-4.5),centre+QPointF(4.5,4.5));
        p.drawLine(centre+QPointF(4.5,-4.5),centre+QPointF(-4.5,4.5));
    } else if(warned) {
        p.drawLine(centre+QPointF(0,-6),centre+QPointF(0,1));
        p.drawPoint(centre+QPointF(0,5.5));
    } else {
        p.drawPolyline(QPolygonF{centre+QPointF(-6,0.5),centre+QPointF(-1.8,4.6),centre+QPointF(6.2,-4)});
    }

    const int textLeft=int(card.left())+74;
    const int textWidth=int(card.right())-textLeft-14;
    const auto line=[&](int top,int width,const QString& text,int pixels,QFont::Weight weight,const QColor& color) {
        QFont font=this->font();
        font.setPixelSize(pixels);
        font.setWeight(weight);
        p.setFont(font);
        p.setPen(color);
        p.drawText(QRect(textLeft,top,width,pixels+6),Qt::AlignLeft|Qt::AlignVCenter,QFontMetrics(font).elidedText(text,Qt::ElideRight,width));
    };
    const QString state=failed?QStringLiteral("TASK FAILED")
        :warned?QStringLiteral("DONE WITH %1 WARNING(S)").arg(m_entry.warnings):QStringLiteral("TASK COMPLETED");
    line(int(card.top())+12,textWidth-26,state+QStringLiteral("  ·  ")+(m_entry.agent?QStringLiteral("Agent"):QStringLiteral("MeshFlow")),11,QFont::Bold,accent);
    line(int(card.top())+33,textWidth,m_entry.title,15,QFont::DemiBold,QColor("#eef5ff"));
    QString detail=clockText(m_entry.durationMs);
    if(!m_entry.detail.isEmpty())detail+=QStringLiteral("  ·  ")+m_entry.detail;
    line(int(card.top())+58,textWidth,detail,12,QFont::Normal,Theme::muted);

    // Close button.
    const QRectF close=closeRect();
    if(m_closeHovered) {p.setPen(Qt::NoPen);p.setBrush(QColor("#24405c"));p.drawRoundedRect(close,6,6);}
    p.setPen(QPen(m_closeHovered?QColor("#ffffff"):QColor("#839bb5"),1.6,Qt::SolidLine,Qt::RoundCap));
    p.drawLine(close.center()+QPointF(-4,-4),close.center()+QPointF(4,4));
    p.drawLine(close.center()+QPointF(4,-4),close.center()+QPointF(-4,4));

    // Time left.
    p.setClipPath(shape);
    p.setPen(Qt::NoPen);
    p.setBrush(withAlpha(accent,0.75));
    const double left=qBound(0.0,double(m_remainingMs)/double(m_lifeMs),1.0);
    p.drawRect(QRectF(card.left(),card.bottom()-3,card.width()*left,3));
}

bool ToastManager::popupsEnabled() {return QSettings().value("notifications/popups",true).toBool();}
bool ToastManager::failurePopupsEnabled() {return QSettings().value("notifications/failures",true).toBool();}

ToastManager::ToastManager(QObject* parent):QObject(parent) {}
ToastManager::~ToastManager() {for(const auto& toast:std::as_const(m_toasts))delete toast.data();}

void ToastManager::show(const ActivityEntry& entry) {
    auto* toast=new Toast(entry);
    connect(toast,&Toast::activated,this,&ToastManager::activated);
    connect(toast,&Toast::closed,this,[this](Toast* gone){
        m_toasts.removeIf([gone](const QPointer<Toast>& item){return !item || item==gone;});
        restack();
    });
    m_toasts<<toast;
    // The oldest ones make room.
    while(m_toasts.size()>kMaxVisible)m_toasts.first()->dismiss();
    restack(toast);
}
void ToastManager::closeAll() {
    const auto toasts=m_toasts;
    for(const auto& toast:toasts)if(toast)toast->dismiss();
}
void ToastManager::restack(Toast* appearing) {
    const auto* screen=QGuiApplication::primaryScreen();
    if(!screen)return;
    const QRect area=screen->availableGeometry();
    const int x=area.right()+1-kWidth-2*kShadow-kMargin;
    int bottom=area.bottom()+1-kMargin;
    if(const QRect obstacle=m_obstacle?m_obstacle():QRect();!obstacle.isEmpty()) {
        const bool inColumn=obstacle.right()>x && obstacle.left()<x+kWidth+2*kShadow;
        const int above=obstacle.top()-2;
        // Only a window near the bottom corner, with room left above it for the stack.
        if(inColumn && obstacle.bottom()>area.bottom()-kHeight && above-area.top()>kHeight*2)bottom=above;
    }
    for(int i=int(m_toasts.size())-1;i>=0;--i) {
        Toast* toast=m_toasts.at(i);
        if(!toast)continue;
        const QPoint position(x,bottom-toast->height());
        if(toast==appearing)toast->appearAt(position);
        else toast->moveTo(position);
        bottom=position.y()-kSpacing;
    }
}
}
