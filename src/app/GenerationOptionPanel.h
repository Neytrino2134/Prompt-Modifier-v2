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
#include <vector>
namespace UI {
struct GenerationOption {QString id,title,subtitle,badge,group;};
class GenerationOptionPanel final:public QDialog {
public:
    GenerationOptionPanel(QString title,const std::vector<GenerationOption>& options,QString current,bool grid,QWidget* parent=nullptr,QString favoriteGeminiId=QString(),QString favoriteOpenaiId=QString()):QDialog(parent,Qt::Popup|Qt::FramelessWindowHint),favoriteGemini(favoriteGeminiId),favoriteOpenai(favoriteOpenaiId) {
        setObjectName("GenerationOptionPanel");setAttribute(Qt::WA_TranslucentBackground);setStyleSheet(Design::content()+
            "QDialog#GenerationOptionPanel {background:#141f30;} QDialog#GenerationOptionPanel[canvasGlassEnabled=\"true\"] {background:transparent;} QPushButton#generationChoice {background:#172538;border:0;border-radius:9px;text-align:left;} QPushButton#generationChoice:hover {background:#20405b;} QPushButton#generationChoice:checked {background:#07698e;} QLabel {background:transparent;border:0;} QScrollArea {background:transparent;border:0;} QWidget#generationOptions {background:transparent;}");
        auto* root=new QVBoxLayout(this);root->setContentsMargins(12,12,12,12);root->setSpacing(10);
        auto* heading=new QLabel(title+QString("  ·  %1").arg(options.size()),this);heading->setStyleSheet("font-size:15px;font-weight:700;color:#d5eeff;");root->addWidget(heading);PopupMotion::dragHandle(this,heading);
        auto* scroll=new QScrollArea(this);scroll->setWidgetResizable(true);auto* content=new QWidget(scroll);content->setObjectName("generationOptions");auto* rows=new QGridLayout(content);rows->setContentsMargins(0,0,0,0);rows->setSpacing(7);
        int providerRows[2]={1,1};
        if(!grid){for(int column=0;column<2;++column){auto* group=new QLabel(column==0?"GOOGLE GEMINI":"OPENAI",content);group->setObjectName("generationProviderGroup");group->setStyleSheet("font-size:12px;font-weight:700;color:#57d9ff;padding:6px;");rows->addWidget(group,0,column);}rows->setColumnStretch(0,1);rows->setColumnStretch(1,1);}
        int index=0,gridRow=0,gridColumn=0;QString currentGroup;for(const auto& option:options) {
            if(grid && !option.group.isEmpty() && option.group!=currentGroup) {
                if(gridColumn){++gridRow;gridColumn=0;}
                auto* label=new QLabel(option.group,content);label->setStyleSheet("font-size:12px;font-weight:700;color:#57d9ff;padding:6px;");
                rows->addWidget(label,gridRow++,0,1,3);currentGroup=option.group;
            }
            auto* button=new QPushButton(content);button->setObjectName("generationChoice");button->setProperty("optionId",option.id);button->setCheckable(true);button->setChecked(option.id==current);button->setCursor(Qt::PointingHandCursor);button->setAutoDefault(false);
            auto* box=new QVBoxLayout(button);box->setContentsMargins(13,10,13,10);box->setSpacing(5);
            auto* name=new QLabel((option.id==current?"✓  ":"")+option.title,button);name->setStyleSheet("font-size:14px;font-weight:700;color:#e0f3ff;");name->setAttribute(Qt::WA_TransparentForMouseEvents);
            if(!grid && !favoriteGemini.isEmpty()) { // star: marks this model as the favourite of its provider
                auto* top=new QHBoxLayout;top->setContentsMargins(0,0,0,0);top->addWidget(name,1);
                auto* star=new QPushButton(button);star->setFlat(true);star->setCursor(Qt::PointingHandCursor);star->setFixedSize(28,28);star->setAutoDefault(false);star->setFocusPolicy(Qt::NoFocus);
                star->setToolTip("Избранная модель");stars.push_back({option.id,star});top->addWidget(star);box->addLayout(top);
                connect(star,&QPushButton::clicked,this,[this,id=option.id]{(id.startsWith("gpt-")?favoriteOpenai:favoriteGemini)=id;refreshStars();});
            } else box->addWidget(name);
            if(!option.badge.isEmpty()){auto* badge=new QLabel(option.badge,button);badge->setStyleSheet("font-size:10px;font-weight:600;color:#57d9ff;");badge->setAttribute(Qt::WA_TransparentForMouseEvents);box->addWidget(badge);}
            auto* description=new QLabel(option.subtitle,button);description->setWordWrap(true);description->setStyleSheet("font-size:11px;color:#a5bfd8;");description->setAttribute(Qt::WA_TransparentForMouseEvents);box->addWidget(description);
            const int column=option.id.startsWith("gpt-")?1:0;
            button->setMinimumHeight(grid?80:112);rows->addWidget(button,grid?gridRow:providerRows[column]++,grid?gridColumn:column);++index;
            if(grid && ++gridColumn==3){gridColumn=0;++gridRow;}
            connect(button,&QPushButton::clicked,this,[this,id=option.id]{selection=id;accept();});
        }
        rows->setRowStretch(grid?gridRow+(gridColumn?1:0):qMax(providerRows[0],providerRows[1]),1);scroll->setWidget(content);root->addWidget(scroll,1);resize(grid?480:860,grid?430:620);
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
        int y=anchor.y()+4;if(y+height()>area.bottom()-7)y=qMax(area.top()+8,anchor.y()-height()-40);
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
            star->setText(on?QString::fromUtf8("★"):QString::fromUtf8("☆"));
            star->setStyleSheet(QString("QPushButton{background:transparent;border:0;font-size:19px;color:%1;} QPushButton:hover{color:#ffe08a;}").arg(on?"#fbbf24":"#6f8aa6"));
        }
    }
    std::vector<std::pair<QString,QPushButton*>> stars;
    bool dragging=false;QPoint dragOffset;
};
}
