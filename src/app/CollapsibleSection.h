#pragma once
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include <algorithm>
#include <functional>
#include <QEasingCurve>
#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QFrame>
#include <QGroupBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>
#include <QVariantAnimation>

namespace UI {
class CollapsibleHeader final : public QPushButton {
public:
    CollapsibleHeader(const QString& title,const QString& detail,const QPixmap& icon,QWidget* parent)
        : QPushButton(parent),m_title(title),m_detail(detail),m_icon(icon) {
        setProperty("i18nKeepText",true);setCursor(Qt::PointingHandCursor);setAutoDefault(false);setFlat(true);
        setFixedHeight(detail.isEmpty()?42:56);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    void setProgress(qreal value){m_progress=value;update();}
    qreal progress() const{return m_progress;}
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        if(underMouse()){p.setPen(Qt::NoPen);p.setBrush(Theme::color(QColor(23,42,62)));p.drawRoundedRect(rect().adjusted(2,2,-2,-2),8,8);}
        int x=14;
        if(m_revision!=Theme::revision){m_revision=Theme::revision;m_icon=VectorIcons::retheme(m_icon);}
        if(!m_icon.isNull()){p.drawPixmap(x,(height()-28)/2,m_icon);x+=40;}
        auto font=p.font();font.setPixelSize(14);font.setBold(true);p.setFont(font);p.setPen(QColor("#e2ecfa"));
        const QRect titleRect(x,m_detail.isEmpty()?0:8,width()-x-44,m_detail.isEmpty()?height():22);
        p.drawText(titleRect,Qt::AlignVCenter|Qt::AlignLeft,p.fontMetrics().elidedText(I18n::text(m_title),Qt::ElideRight,titleRect.width()));
        if(!m_detail.isEmpty()){
            font.setPixelSize(11);font.setBold(false);p.setFont(font);p.setPen(QColor("#90abc7"));
            p.drawText(QRect(x,30,width()-x-44,18),Qt::AlignVCenter|Qt::AlignLeft,p.fontMetrics().elidedText(I18n::text(m_detail),Qt::ElideRight,width()-x-44));
        }
        p.save();p.translate(width()-24,height()/2.);p.rotate(-90*(1-m_progress)-0);
        p.setPen(QPen(Theme::icon(QColor("#52c5ec")),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawLine(QPointF(-5,-2.5),QPointF(0,2.5));p.drawLine(QPointF(0,2.5),QPointF(5,-2.5));p.restore();
    }
private:
    QString m_title,m_detail;QPixmap m_icon;qreal m_progress{1};quint64 m_revision{Theme::revision};
};

// Clips a body that keeps its full size; only the visible window height follows the animation.
class SlideClip final : public QWidget {
public:
    explicit SlideClip(QWidget* parent):QWidget(parent){setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);}
    void setBody(QWidget* body){m_body=body;body->setParent(this);body->move(0,0);body->installEventFilter(this);}
    void setProgress(qreal value){m_progress=value;updateGeometry();layoutBody();}
    qreal progress() const{return m_progress;}
    bool hasHeightForWidth() const override{return true;}
    int heightForWidth(int width) const override{return int(natural(width)*m_progress+.5);}
    QSize sizeHint() const override{return {m_body?m_body->sizeHint().width():0,heightForWidth(std::max(1,width()))};}
    QSize minimumSizeHint() const override{return {0,heightForWidth(std::max(1,width()))};}
protected:
    void resizeEvent(QResizeEvent*) override{layoutBody();}
    bool eventFilter(QObject* object,QEvent* event) override{
        if(object==m_body&&event->type()==QEvent::LayoutRequest){updateGeometry();layoutBody();}
        return QWidget::eventFilter(object,event);
    }
private:
    int natural(int width) const{
        if(!m_body||!m_body->layout())return 0;
        auto* l=m_body->layout();return l->hasHeightForWidth()?l->totalHeightForWidth(width):l->sizeHint().height();
    }
    void layoutBody(){if(m_body)m_body->setGeometry(0,0,width(),natural(std::max(1,width())));}
    QWidget* m_body{nullptr};qreal m_progress{1};
};
// Header toggles a body that slides open and closed.
class CollapsibleSection final : public QFrame {
public:
    explicit CollapsibleSection(const QString& title,QWidget* parent=nullptr,const QString& detail={},const QPixmap& icon={})
        : QFrame(parent) {
        setObjectName("settingSection");setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("QFrame#settingSection {background:#101b2a;border:1px solid #2a4057;border-radius:12px;}");
        auto* outer=new QVBoxLayout(this);outer->setContentsMargins(2,2,2,2);outer->setSpacing(0);
        m_header=new CollapsibleHeader(title,detail,icon,this);outer->addWidget(m_header);outer->setAlignment(m_header,Qt::AlignTop);
        m_clip=new SlideClip(this);m_body=new QWidget(m_clip);m_clip->setBody(m_body);m_body->setObjectName("collapsibleBody");m_body->setStyleSheet("QWidget#collapsibleBody {background:transparent;border:none;}");
        m_content=new QVBoxLayout(m_body);m_content->setContentsMargins(14,4,14,14);m_content->setSpacing(12);
        outer->addWidget(m_clip);
        m_fx=new QGraphicsOpacityEffect(m_body);m_fx->setEnabled(false);m_body->setGraphicsEffect(m_fx);
        m_animation.setDuration(220);m_animation.setEasingCurve(QEasingCurve::InOutCubic);
        m_fade.setDuration(150);m_fade.setEasingCurve(QEasingCurve::InOutQuad);
        connect(&m_animation,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){
            const qreal t=value.toReal();m_header->setProgress(t);m_clip->setProgress(t);
        });
        connect(&m_animation,&QVariantAnimation::finished,this,[this]{
            if(!m_expanded){m_clip->hide();return;}
            runFade(0,1);
        });
        connect(&m_fade,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){m_fx->setOpacity(value.toReal());});
        connect(&m_fade,&QVariantAnimation::finished,this,[this]{
            if(m_expanded){m_fx->setEnabled(false);return;}
            m_animation.setStartValue(m_clip->progress());m_animation.setEndValue(0.0);m_animation.start();
        });
        connect(m_header,&QPushButton::clicked,this,[this]{setExpanded(!m_expanded,true);if(onToggled)onToggled(m_expanded);});
    }
    std::function<void(bool)> onToggled;
    QVBoxLayout* contentLayout() const{return m_content;}
    bool expanded() const{return m_expanded;}
    // Collapse: contents fade out, then the section slides shut. Expand: slide open, then contents fade in.
    void setExpanded(bool expanded,bool animate) {
        const bool running=m_animation.state()==QAbstractAnimation::Running||m_fade.state()==QAbstractAnimation::Running;
        if(m_expanded==expanded&&!running)return;
        m_expanded=expanded;m_animation.stop();m_fade.stop();
        if(!animate){
            m_fx->setEnabled(false);m_header->setProgress(expanded?1:0);m_clip->setProgress(expanded?1:0);m_clip->setVisible(expanded);return;
        }
        if(expanded){
            m_clip->show();m_fx->setEnabled(true);m_fx->setOpacity(m_clip->progress()>=1?m_fx->opacity():0);
            m_animation.setStartValue(m_clip->progress());m_animation.setEndValue(1.0);m_animation.start();
        } else {
            m_fx->setEnabled(true);runFade(m_fx->isEnabled()?m_fx->opacity():1,0);
        }
    }private:
    void runFade(qreal from,qreal to){m_fx->setEnabled(true);m_fade.stop();m_fade.setStartValue(from);m_fade.setEndValue(to);m_fade.start();}
    CollapsibleHeader* m_header;SlideClip* m_clip;QWidget* m_body;QVBoxLayout* m_content;QGraphicsOpacityEffect* m_fx;QVariantAnimation m_animation,m_fade;bool m_expanded{true};
};

// Wraps an existing group box so that its title becomes the collapsible header.
inline QWidget* collapsibleGroup(QGroupBox* group,QWidget* parent,const QString& detail={},const QPixmap& icon={}) {
    const auto title=group->title();group->setTitle({});group->setFlat(true);
    group->setStyleSheet("QGroupBox {border:none;margin:0;padding:0;background:transparent;}");
    auto* section=new CollapsibleSection(title,parent,detail,icon);
    section->contentLayout()->addWidget(group);
    return section;
}
}
