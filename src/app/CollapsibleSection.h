#pragma once
#include "app/Localization.h"
#include <algorithm>
#include <functional>
#include <QEasingCurve>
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
        if(underMouse()){p.setPen(Qt::NoPen);p.setBrush(QColor(23,42,62));p.drawRoundedRect(rect().adjusted(2,2,-2,-2),8,8);}
        int x=14;
        if(!m_icon.isNull()){p.drawPixmap(x,(height()-28)/2,m_icon);x+=40;}
        auto font=p.font();font.setPixelSize(14);font.setBold(true);p.setFont(font);p.setPen(QColor("#e2ecfa"));
        const QRect titleRect(x,m_detail.isEmpty()?0:8,width()-x-44,m_detail.isEmpty()?height():22);
        p.drawText(titleRect,Qt::AlignVCenter|Qt::AlignLeft,p.fontMetrics().elidedText(I18n::text(m_title),Qt::ElideRight,titleRect.width()));
        if(!m_detail.isEmpty()){
            font.setPixelSize(11);font.setBold(false);p.setFont(font);p.setPen(QColor("#90abc7"));
            p.drawText(QRect(x,30,width()-x-44,18),Qt::AlignVCenter|Qt::AlignLeft,p.fontMetrics().elidedText(I18n::text(m_detail),Qt::ElideRight,width()-x-44));
        }
        p.save();p.translate(width()-24,height()/2.);p.rotate(-90*(1-m_progress)-0);
        p.setPen(QPen(QColor("#52c5ec"),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawLine(QPointF(-5,-2.5),QPointF(0,2.5));p.drawLine(QPointF(0,2.5),QPointF(5,-2.5));p.restore();
    }
private:
    QString m_title,m_detail;QPixmap m_icon;qreal m_progress{1};
};

// Header toggles a body that slides open and closed.
class CollapsibleSection final : public QFrame {
public:
    explicit CollapsibleSection(const QString& title,QWidget* parent=nullptr,const QString& detail={},const QPixmap& icon={})
        : QFrame(parent) {
        setObjectName("settingSection");setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("QFrame#settingSection {background:#101b2a;border:1px solid #2a4057;border-radius:12px;}");
        auto* outer=new QVBoxLayout(this);outer->setContentsMargins(2,2,2,2);outer->setSpacing(0);
        m_header=new CollapsibleHeader(title,detail,icon,this);outer->addWidget(m_header);
        m_body=new QWidget(this);m_body->setStyleSheet("background:transparent;border:none;");
        m_content=new QVBoxLayout(m_body);m_content->setContentsMargins(14,4,14,14);m_content->setSpacing(12);
        outer->addWidget(m_body);
        m_animation.setDuration(220);m_animation.setEasingCurve(QEasingCurve::InOutCubic);
        connect(&m_animation,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){
            const qreal t=value.toReal();m_header->setProgress(t);m_body->setMaximumHeight(int(m_target*t));
        });
        connect(&m_animation,&QVariantAnimation::finished,this,[this]{if(m_expanded)m_body->setMaximumHeight(QWIDGETSIZE_MAX);else m_body->hide();});
        connect(m_header,&QPushButton::clicked,this,[this]{setExpanded(!m_expanded,true);if(onToggled)onToggled(m_expanded);});
    }
    std::function<void(bool)> onToggled;
    QVBoxLayout* contentLayout() const{return m_content;}
    bool expanded() const{return m_expanded;}
    void setExpanded(bool expanded,bool animate) {
        if(m_expanded==expanded&&m_animation.state()!=QAbstractAnimation::Running)return;
        m_expanded=expanded;m_animation.stop();
        if(expanded)m_body->show();
        m_target=std::max(1,m_content->sizeHint().height()+m_content->contentsMargins().top()+m_content->contentsMargins().bottom());
        if(!animate){m_header->setProgress(expanded?1:0);m_body->setMaximumHeight(expanded?QWIDGETSIZE_MAX:0);m_body->setVisible(expanded);return;}
        m_animation.setStartValue(m_header->progress());m_animation.setEndValue(expanded?1.0:0.0);m_animation.start();
    }
private:
    CollapsibleHeader* m_header;QWidget* m_body;QVBoxLayout* m_content;QVariantAnimation m_animation;bool m_expanded{true};int m_target{1};
};

// Wraps an existing group box so that its title becomes the collapsible header.
inline QWidget* collapsibleGroup(QGroupBox* group,QWidget* parent) {
    const auto title=group->title();group->setTitle({});group->setFlat(true);
    group->setStyleSheet("QGroupBox {border:none;margin:0;padding:0;background:transparent;}");
    auto* section=new CollapsibleSection(title,parent);
    section->contentLayout()->addWidget(group);
    return section;
}
}
