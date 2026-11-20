#include "app/Localization.h"
#include "app/ThemePalette.h"
#pragma once
#include "VectorIcons.h"
#include "CollapsibleSection.h"
#include <QCheckBox>
#include <QPushButton>
#include <QComboBox>
#include <QButtonGroup>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QPainter>
#include <QPainterPath>
#include <QKeyEvent>
#include <QShowEvent>
#include <QVariantAnimation>
#include <QEasingCurve>

namespace UI {
class SwitchSetting final : public QCheckBox {
public:
    explicit SwitchSetting(const QString& text,QWidget* parent=nullptr):QCheckBox(text,parent) {
        setProperty("i18nKeepText",true);
        setMinimumHeight(66);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);setCursor(Qt::PointingHandCursor);
        setProperty("settingSwitch",true);
        setAccessibleDescription(description());setToolTip(text+"\n"+description());
        // The knob slides between the two positions; changes made while the page is hidden (loading) snap instantly.
        m_anim=new QVariantAnimation(this);m_anim->setDuration(160);m_anim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_anim,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){m_t=value.toDouble();update();});
        connect(this,&QCheckBox::toggled,this,[this](bool on){
            m_anim->stop();
            if(!isVisible()){m_t=on?1.0:0.0;update();return;}
            m_anim->setStartValue(m_t);m_anim->setEndValue(on?1.0:0.0);m_anim->start();
        });
    }
    QString description() const {
        const auto name=text().toLower();
        if(name.contains("realtime"))return "Instead of the interval, the whole project is saved after every change: nodes added or deleted, finished image generations, tabs opened or closed.";
        if(name.contains("изменять фон"))return "Включено: фон темы. Выключено: фон Classic и только акценты темы.";
        if(name.contains("batch api"))return "Deferred processing up to 24 hours with reduced API cost.";
        if(name.contains("popup"))return "Show messages about actions, results and errors on the canvas.";
        if(name.contains("glow"))return "Highlight hovered nodes and bring them to the front.";
        if(name.contains("outline"))return "Display an outline around the tool panels.";
        if(name.contains("shimmer"))return "One shared light effect across panels and the app header.";
        if(name.contains("complete"))return "Play a notification when generation finishes.";
        if(name.contains("error"))return "Play a notification when generation fails.";
        if(name.contains("backup"))return "Keep a daily local copy of your project.";
        if(name.contains("закрытии"))return "Keep the app running in the system tray after closing.";
        if(name.contains("старте windows"))return "Adds or removes the entry in Windows startup (HKCU Run).";
        return "Keep the app available in the system tray.";
    }
protected:
    bool hitButton(const QPoint& point) const override {return rect().contains(point);}
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(hasFocus()?UI::Theme::color("#38bdf8"):UI::Theme::color("#263b52"),1));p.setBrush(UI::Theme::color("#101e30"));p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),9,9);
        const QRectF track(14,height()/2.-11,40,22);
        // Batch API switches are emerald, every other settings switch is violet (theme palette accents).
        const QColor off=UI::Theme::color("#33465c"),on=text().toLower().contains("batch api")?UI::Theme::emerald():UI::Theme::violet();
        const auto mix=[&](int a,int b){return int(a+(b-a)*m_t);};
        p.setPen(Qt::NoPen);p.setBrush(QColor(mix(off.red(),on.red()),mix(off.green(),on.green()),mix(off.blue(),on.blue())));p.drawRoundedRect(track,11,11);
        p.setBrush(isEnabled()?UI::Theme::color("#e2f1ff"):UI::Theme::color("#63778d"));p.drawEllipse(QPointF(25+18*m_t,height()/2.),8,8);
        auto font=p.font();font.setPixelSize(12);font.setBold(true);p.setFont(font);p.setPen(UI::Theme::color("#e2ecfa"));
        p.drawText(QRect(66,8,width()-80,24),Qt::AlignVCenter|Qt::AlignLeft, UI::I18n::text(p.fontMetrics().elidedText(UI::I18n::text(text()),Qt::ElideRight,width()-80)));
        font.setPixelSize(11);font.setBold(false);p.setFont(font);p.setPen(UI::Theme::color("#90abc7"));p.drawText(QRect(66,32,width()-80,29),Qt::AlignTop|Qt::TextWordWrap, UI::I18n::text(description()));
    }
private:
    QVariantAnimation* m_anim{nullptr};
    double m_t{0.0};
};
class SettingChoice final : public QPushButton {
public:
    SettingChoice(QString label,IconType icon,bool theme,QWidget* parent,QString hint={}):QPushButton(label,parent),m_icon(icon),m_theme(theme),m_hint(std::move(hint)) {
        setProperty("i18nKeepText",true);
        setCheckable(true);setAutoDefault(false);setCursor(Qt::PointingHandCursor);
        setProperty("designIconOnly",true);setProperty("settingChoice",true);
        setMinimumSize(116,m_hint.isEmpty()?94:66);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);setToolTip(label);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        if(!isEnabled())p.setOpacity(.4); // unavailable option group
        p.setPen(isChecked()?QPen(Qt::NoPen):QPen(Theme::color(QColor(hasFocus()?"#38bdf8":"#2c435b")),1));
        p.setBrush(Theme::color(QColor(isChecked()?"#075782":underMouse()?"#172f46":"#101e30")));p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),9,9);
        if(!m_hint.isEmpty()) {
            // Plate layout: icon on the left, title with a hint beneath it.
            p.drawPixmap(14,(height()-28)/2,VectorIcons::getPixmap(m_icon,28,UI::Theme::color("#38bdf8").name()));
            auto font=p.font();font.setPixelSize(12);font.setBold(true);p.setFont(font);p.setPen(UI::Theme::color("#e2ecfa"));
            p.drawText(QRect(54,10,width()-70,22),Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text(text()));
            font.setPixelSize(11);font.setBold(false);p.setFont(font);p.setPen(UI::Theme::color("#90abc7"));
            p.drawText(QRect(54,32,width()-70,28),Qt::AlignTop|Qt::TextWordWrap,UI::I18n::text(m_hint));
            if(isChecked()) {p.setPen(QPen(UI::Theme::color("#baf3ff"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.drawLine(QPointF(width()-22,14),QPointF(width()-18,18));p.drawLine(QPointF(width()-18,18),QPointF(width()-12,10));}
            return;
        }
        QColor accent=UI::Theme::color("#38bdf8");
        if(text().contains("Midnight Blue"))accent=UI::Theme::color("#6a95d1");
        if(text()=="Dark Blue")accent=UI::Theme::color("#48698c");
        if(text().contains("Black /"))accent=UI::Theme::color("#425168");
        if(text().contains("White /"))accent=UI::Theme::color("#c7deff");
        if(text().contains("Emerald"))accent=UI::Theme::color("#30c4a7");else if(text().contains("Violet"))accent=UI::Theme::color("#ac8ff0");else if(text().contains("Gold") || text().contains("Solarized"))accent=UI::Theme::color("#d8b75a");else if(text().contains("Obsidian") || text().contains("Slate"))accent=UI::Theme::color("#91a7be");
        if(m_theme) {
            const auto& palette=Theme::find(text());accent=palette.primary;
            const QRectF preview(12,10,width()-24,42);p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color("#0b1624"));p.drawRoundedRect(preview,5,5);
            p.setBrush(accent);p.drawRoundedRect(QRectF(19,17,width()-38,4),2,2);
            p.setBrush(UI::Theme::color("#243c53"));for(int i=0;i<3;++i)p.drawRoundedRect(QRectF(19,27+i*6,18,3),1,1);
            p.setBrush(accent.darker(180));p.drawRoundedRect(QRectF(44,28,width()-64,16),3,3);
            p.setBrush(palette.primary);p.drawEllipse(QPointF(width()-29,36),4,4);
            p.setBrush(palette.secondary);p.drawEllipse(QPointF(width()-17,36),4,4);
        } else if(text().contains("Spline") || text().contains("Orthogonal") || text()=="Straight Line") {
            p.setPen(QPen(accent,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
            const float start=width()/2.f-28,end=width()/2.f+28;
            QPainterPath wire;wire.moveTo(start,39);
            if(text().contains("Spline"))wire.cubicTo(start+28,39,end-28,15,end,15);
            else if(text().contains("Orthogonal")){wire.lineTo(width()/2.f,39);wire.lineTo(width()/2.f,15);wire.lineTo(end,15);}
            else wire.lineTo(end,15);
            p.drawPath(wire);p.setBrush(accent);p.drawEllipse(QPointF(start,39),2,2);p.drawEllipse(QPointF(end,15),2,2);
        } else p.drawPixmap((width()-28)/2,13,VectorIcons::getPixmap(m_icon,28,accent.name()));
        auto font=p.font();font.setPixelSize(12);font.setBold(isChecked());p.setFont(font);p.setPen(UI::Theme::color("#e2ecfa"));
        p.drawText(QRect(8,56,width()-16,32),Qt::AlignCenter|Qt::TextWordWrap, UI::I18n::text(text()));
        if(isChecked()) {p.setPen(QPen(UI::Theme::color("#baf3ff"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.drawLine(QPointF(width()-22,14),QPointF(width()-18,18));p.drawLine(QPointF(width()-18,18),QPointF(width()-12,10));}
    }
private:
    IconType m_icon;bool m_theme;QString m_hint;
};
class SettingChoices final : public QWidget {
public:
    SettingChoices(QComboBox* source,IconType icon,QWidget* parent,int columns,bool themes)
        : QWidget(parent),m_source(source),m_icon(icon),m_columns(columns),m_themes(themes) {
        setObjectName(source->objectName()+"Cards");
        m_grid=new QGridLayout(this);m_grid->setContentsMargins(0,0,0,0);m_grid->setSpacing(8);
        source->setParent(this);source->hide();
        // Reserve layout space without constructing buttons on hidden settings pages.
        const int rowHeight=source->property("choiceHints").isValid()?74:102;
        setMinimumHeight(((source->count()+columns-1)/columns)*rowHeight-8);
    }
protected:
    void showEvent(QShowEvent* event) override {
        if(!m_built) {
            m_built=true;
            auto* group=new QButtonGroup(this);group->setExclusive(true);
            for(int i=0;i<m_source->count();++i) {
                const auto label=m_source->itemText(i).split(QString::fromUtf8(" — ")).first();
                const auto id=m_source->itemData(i).toString().isEmpty()?m_source->itemText(i):m_source->itemData(i).toString();
                const auto icons=m_source->property("choiceIcons").toList();
                const auto hints=m_source->property("choiceHints").toStringList();
                const auto order=m_source->property("choiceOrder").toList();
                auto* card=new SettingChoice(label,i<icons.size()?IconType(icons[i].toInt()):modelIcon(id,m_icon),m_themes,this,i<hints.size()?hints[i]:QString());
                card->setAccessibleName(m_source->itemText(i));group->addButton(card,i);
                const int slot=i<order.size()?order[i].toInt():i;
                m_grid->addWidget(card,slot/m_columns,slot%m_columns);
                card->setChecked(i==m_source->currentIndex());
            }
            connect(group,&QButtonGroup::idClicked,m_source,&QComboBox::setCurrentIndex);
            connect(m_source,&QComboBox::currentIndexChanged,this,[group](int index){if(auto* button=group->button(index))button->setChecked(true);});
        }
        QWidget::showEvent(event);
    }
private:
    QComboBox* m_source;IconType m_icon;int m_columns;bool m_themes;
    QGridLayout* m_grid;bool m_built{false};
};
inline QWidget* settingChoices(QComboBox* source,IconType icon,QWidget* parent,int columns=3,bool themes=false) {
    return new SettingChoices(source,icon,parent,columns,themes);
}
inline QWidget* settingSection(const QString& title,const QString& description,IconType icon,QWidget* parent,QVBoxLayout** content) {
    auto* section=new CollapsibleSection(title,parent,description,VectorIcons::getPixmap(icon,28,"#52c5ec"));
    *content=section->contentLayout();return section;
}
}