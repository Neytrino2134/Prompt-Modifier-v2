#include "app/ThemePalette.h"
#pragma once
#include "UiDesign.h"
#include "PopupMotion.h"
#include <QDialog>
#include <QScrollArea>
#include <QScreen>
#include <QGuiApplication>
#include <QPainterPath>
#include <QRegion>
#include <QPainter>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QIcon>
#include <cmath>
#include "VectorIcons.h"
#include <vector>
namespace UI {
// iconKind: 0 none, 1 aspect ratio (frame drawn in the option's proportions), 2 resolution.
struct GenerationOption {QString id,title,subtitle,badge,group;int iconKind=0;};
inline QPixmap ratioFramePixmap(const QString& ratio,int size,const QString& color) {
    QPixmap pixmap(size*2,size*2);pixmap.fill(Qt::transparent);
    {
        QPainter painter(&pixmap);painter.setRenderHint(QPainter::Antialiasing);
        const auto parts=ratio.split(':');const double w=parts.value(0).toDouble(),h=parts.value(1).toDouble();
        const double aspect=w>0&&h>0?w/h:1.;const double box=size*2-6;
        const double rw=aspect>=1?box:box*aspect,rh=aspect>=1?box/aspect:box;
        QRectF frame((size*2-rw)/2,(size*2-rh)/2,rw,rh);
        QColor c(color);painter.setPen(QPen(c,2.4,ratio=="Auto"?Qt::DashLine:Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(frame,3,3);
    }
    pixmap.setDevicePixelRatio(2.0);return pixmap;
}
class GenerationOptionPanel final:public QDialog {
public:
    GenerationOptionPanel(QString title,const std::vector<GenerationOption>& options,QString current,bool grid,QWidget* parent=nullptr,QString favoriteGeminiId=QString(),QString favoriteOpenaiId=QString()):QDialog(parent,Qt::Popup|Qt::FramelessWindowHint),favoriteGemini(favoriteGeminiId),favoriteOpenai(favoriteOpenaiId) {
        setObjectName("GenerationOptionPanel");setAttribute(Qt::WA_TranslucentBackground);setStyleSheet(Design::content()+
            "QDialog#GenerationOptionPanel {background:#141f30;} QDialog#GenerationOptionPanel[canvasGlassEnabled=\"true\"] {background:transparent;} QPushButton#generationChoice {background:#172538;border:0;border-radius:9px;text-align:left;} QPushButton#generationChoice:hover {background:#20405b;} QPushButton#generationChoice:checked {background:#07698e;} QLabel {background:transparent;border:0;} QScrollArea {background:transparent;border:0;} QWidget#generationOptions {background:transparent;}");
        auto* root=new QVBoxLayout(this);root->setContentsMargins(12,12,12,12);root->setSpacing(10);
        auto* heading=new QLabel(title,this);heading->setStyleSheet("font-size:15px;font-weight:700;color:#d5eeff;");
        const int headingIcon=options.empty()?0:options.front().iconKind;
        if(headingIcon) {
            auto* headingRow=new QHBoxLayout;headingRow->setSpacing(8);
            auto* mark=new QLabel(this);mark->setPixmap(VectorIcons::getPixmap(headingIcon==1?IconType::AspectRatio:IconType::Resolution,22,"#ffffff"));mark->setFixedSize(24,24);
            headingRow->addWidget(mark);headingRow->addWidget(heading,1);root->addLayout(headingRow);
        } else root->addWidget(heading);
        PopupMotion::dragHandle(this,heading);
        auto* scroll=new QScrollArea(this);scroll->setWidgetResizable(true);auto* content=new QWidget(scroll);content->setObjectName("generationOptions");auto* rows=new QGridLayout(content);rows->setContentsMargins(0,0,0,0);rows->setSpacing(7);
        int providerRows[2]={1,1};
        if(!grid){for(int column=0;column<2;++column){auto* group=new QLabel(column==0?"GOOGLE GEMINI":"OPENAI",content);group->setObjectName("generationProviderGroup");group->setStyleSheet("font-size:12px;font-weight:700;color:#57d9ff;padding:6px;");rows->addWidget(group,0,column);}rows->setColumnStretch(0,1);rows->setColumnStretch(1,1);}
        int index=0,gridRow=0,gridColumn=0;QString currentGroup;for(const auto& option:options) {
            if(grid && !option.group.isEmpty() && option.group!=currentGroup) {
                if(gridColumn){++gridRow;gridColumn=0;}
                auto* label=new QLabel(option.group,content);label->setStyleSheet("font-size:12px;font-weight:700;color:#57d9ff;padding:6px;");
                rows->addWidget(label,gridRow++,0,1,2);currentGroup=option.group;
            }
            auto* button=new QPushButton(content);button->setObjectName("generationChoice");button->setProperty("optionId",option.id);button->setCheckable(true);button->setChecked(option.id==current);button->setCursor(Qt::PointingHandCursor);button->setAutoDefault(false);
            auto* box=new QVBoxLayout(button);box->setContentsMargins(13,10,13,10);box->setSpacing(5);
            if(grid)box->setAlignment(Qt::AlignTop);
            auto* name=new QLabel((option.id==current&&!option.iconKind?"✓  ":"")+option.title,button);name->setStyleSheet("font-size:14px;font-weight:700;color:#e0f3ff;");name->setAttribute(Qt::WA_TransparentForMouseEvents);
            if(!grid) { // model icon before the name; star on the right marks the favourite of the provider
                auto* top=new QHBoxLayout;top->setContentsMargins(0,0,0,0);top->setSpacing(8);
                auto* icon=new QLabel(button);icon->setPixmap(VectorIcons::getPixmap(modelIcon(option.id),22,"#57d9ff"));icon->setFixedSize(24,24);icon->setAttribute(Qt::WA_TransparentForMouseEvents);
                top->addWidget(icon);top->addWidget(name,1);
                if(!favoriteGemini.isEmpty()) {
                    auto* star=new QPushButton(button);star->setFlat(true);star->setCursor(Qt::PointingHandCursor);star->setFixedSize(26,26);star->setIconSize(QSize(18,18));star->setAutoDefault(false);star->setFocusPolicy(Qt::NoFocus);
                    star->setStyleSheet("QPushButton{background:transparent;border:0;border-radius:6px;} QPushButton:hover{background:#2a4a66;}");
                    star->setToolTip("Избранная модель");stars.push_back({option.id,star});top->addWidget(star);
                    connect(star,&QPushButton::clicked,this,[this,id=option.id]{(id.startsWith("gpt-")?favoriteOpenai:favoriteGemini)=id;refreshStars();});
                }
                box->addLayout(top);
            } else if(option.iconKind) {
                auto* top=new QHBoxLayout;top->setContentsMargins(0,0,0,0);top->setSpacing(8);
                auto* icon=new QLabel(button);
                icon->setPixmap(option.iconKind==1?ratioFramePixmap(option.id,24,"#ffffff"):VectorIcons::getPixmap(IconType::Resolution,22,"#ffffff"));
                icon->setFixedSize(26,26);icon->setAlignment(Qt::AlignCenter);icon->setAttribute(Qt::WA_TransparentForMouseEvents);
                top->addWidget(icon);top->addWidget(name,1);box->addLayout(top);
            } else box->addWidget(name);
            if(!option.badge.isEmpty()){auto* badge=new QLabel(option.badge,button);badge->setStyleSheet("font-size:10px;font-weight:600;color:#57d9ff;");badge->setAttribute(Qt::WA_TransparentForMouseEvents);box->addWidget(badge);}
            auto* description=new QLabel(option.subtitle,button);description->setWordWrap(true);description->setStyleSheet("font-size:11px;color:#a5bfd8;");description->setAttribute(Qt::WA_TransparentForMouseEvents);box->addWidget(description);
            const int column=option.id.startsWith("gpt-")?1:0;
            button->setMinimumHeight(grid?80:112);rows->addWidget(button,grid?gridRow:providerRows[column]++,grid?gridColumn:column);++index;
            if(grid && ++gridColumn==2){gridColumn=0;++gridRow;}
            connect(button,&QPushButton::clicked,this,[this,id=option.id]{selection=id;accept();});
        }
        rows->setRowStretch(grid?gridRow+(gridColumn?1:0):qMax(providerRows[0],providerRows[1]),1);scroll->setWidget(content);root->addWidget(scroll,1);resize(grid?360:860,grid?430:620);
        refreshStars();
    }
protected:
    // The menu moves when it is dragged by any empty background area (child widgets that handle the mouse keep their clicks).
    void mousePressEvent(QMouseEvent* event) override {
        if(event->button()==Qt::LeftButton&&rect().contains(event->position().toPoint())){dragging=true;dragOffset=event->globalPosition().toPoint()-pos();event->accept();return;}
        QDialog::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if(dragging){move(event->globalPosition().toPoint()-dragOffset);event->accept();return;}
        QDialog::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event) override {dragging=false;QDialog::mouseReleaseEvent(event);}
    void paintEvent(QPaintEvent* event) override {
        if(!property("canvasGlassEnabled").toBool()) {
            QPainter painter(this);painter.fillRect(rect(),UI::Theme::color("#141f30"));
        }
        QDialog::paintEvent(event);
    }
public:
    QString selection,favoriteGemini,favoriteOpenai;
    // Opens below the anchor (the bottom-left corner of the button), left-aligned; flips above only when there is no room.
    void placeBelow(QPoint anchor) {
        auto* screen=QGuiApplication::screenAt(anchor);if(!screen)screen=QGuiApplication::primaryScreen();const auto area=screen->availableGeometry();resize(qMin(width(),area.width()-16),qMin(height(),area.height()-16));
        // Always drops down from the button; when the screen is short the menu gets shorter (it scrolls) instead of jumping above.
        int y=anchor.y()+4;const int room=area.bottom()-7-y;if(room>=300&&height()>room)resize(width(),room);
        move(qBound(area.left()+8,anchor.x(),area.right()-width()-7),qBound(area.top()+8,y,area.bottom()-height()-7));
        QPainterPath shape;shape.addRoundedRect(QRectF(rect()),10,10);setMask(QRegion(shape.toFillPolygon().toPolygon()));
    }
    void place(QPoint anchor) {
        auto* screen=QGuiApplication::screenAt(anchor);if(!screen)screen=QGuiApplication::primaryScreen();const auto area=screen->availableGeometry();resize(qMin(width(),area.width()-16),qMin(height(),area.height()-16));
        int y=anchor.y()-height()-8;if(y<area.top()+8)y=anchor.y()+8;
        move(qBound(area.left()+8,anchor.x()-width()/2,area.right()-width()-7),qBound(area.top()+8,y,area.bottom()-height()-7));
        QPainterPath shape;shape.addRoundedRect(QRectF(rect()),10,10);setMask(QRegion(shape.toFillPolygon().toPolygon()));
    }
private:
    void refreshStars() {
        for(const auto& [id,star]:stars) {
            const bool on=id==(id.startsWith("gpt-")?favoriteOpenai:favoriteGemini);
            QPixmap pixmap(36,36);pixmap.fill(Qt::transparent);
            {   // five-point star, filled when this model is the favourite
                QPainter painter(&pixmap);painter.setRenderHint(QPainter::Antialiasing);
                QPainterPath path;const QPointF center(18,18.8);
                for(int i=0;i<10;++i){const double radius=i%2?7.2:16.5,angle=-1.5707963267949+i*0.62831853071796;const QPointF point(center.x()+radius*std::cos(angle),center.y()+radius*std::sin(angle));if(i)path.lineTo(point);else path.moveTo(point);}
                path.closeSubpath();
                painter.setPen(QPen(on?QColor("#fbbf24"):QColor("#7b95b0"),2.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));painter.setBrush(on?QBrush(QColor("#fbbf24")):Qt::NoBrush);painter.drawPath(path);
            }
            pixmap.setDevicePixelRatio(2.0);star->setIcon(QIcon(pixmap));
        }
    }
    std::vector<std::pair<QString,QPushButton*>> stars;
    bool dragging=false;QPoint dragOffset;
};
}
