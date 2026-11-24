#include "HeaderAppearance.h"
#pragma once
#include <QDialog>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QVBoxLayout>
#include <QSizeGrip>
#include <QTabBar>
#include <QTabWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QResizeEvent>
#include <QWheelEvent>
#include "UiDesign.h"
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QWindow>
#include <QScreen>
#include <QTimer>

namespace UI {
// Maximize/restore that also works when the platform ignores showMaximized() for a frameless dialog:
// then the dialog is stretched over the screen's available area by hand and restored from its saved geometry.
inline void toggleMaximize(QDialog* dialog) {
    if(dialog->isMaximized()) { dialog->showNormal(); return; }
    if(dialog->property("manualMaximize").toBool()) {
        dialog->setProperty("manualMaximize",false);
        dialog->setGeometry(dialog->property("normalGeometry").toRect());
        return;
    }
    const QRect normal=dialog->geometry();
    dialog->showMaximized();
    QTimer::singleShot(80,dialog,[dialog,normal] {
        if(dialog->isMaximized()||!dialog->isVisible()||!dialog->screen()) return;
        dialog->setProperty("normalGeometry",normal);
        dialog->setProperty("manualMaximize",true);
        dialog->setGeometry(dialog->screen()->availableGeometry());
    });
}
}namespace UI {
class DialogOutline final : public QWidget {
public:
    explicit DialogOutline(QDialog* dialog):QWidget(dialog),owner(dialog) {
        setObjectName("DialogOutline");setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);setFocusPolicy(Qt::NoFocus);
        owner->installEventFilter(this);
    }
protected:
    bool eventFilter(QObject* target,QEvent* event) override {
        if(target==owner && (event->type()==QEvent::Resize || event->type()==QEvent::Show || event->type()==QEvent::WindowStateChange)) {
            setGeometry(owner->rect());
            if(owner->isMaximized())owner->clearMask();
            else {QPainterPath path;path.addRoundedRect(QRectF(owner->rect()),Design::windowRadius,Design::windowRadius);owner->setMask(QRegion(path.toFillPolygon().toPolygon()));}
            show();raise();update();
        }
        return QWidget::eventFilter(target,event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Theme::border(QColor("#304962")),1));painter.setBrush(Qt::NoBrush);
        const auto radius=owner->isMaximized()?0:Design::windowRadius-.5;
        painter.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),radius,radius);
    }
private:
    QDialog* owner;
};
class DialogTitleBar final : public QWidget {
public:
    explicit DialogTitleBar(QDialog* dialog) : QWidget(dialog), owner(dialog) {
        setObjectName("DialogTitleBar");
        setAttribute(Qt::WA_StyledBackground,true);
        // Catalog already owns a matching outline and rounded resize mask.
        if(dialog->objectName()!="CatalogModal" && !dialog->findChild<QWidget*>("DialogOutline"))new DialogOutline(dialog);
        setFixedHeight(60);
        setStyleSheet("#DialogTitleBar { background:#0d1725; border-bottom:1px solid #304962; border-top-left-radius:12px; border-top-right-radius:12px; } #DialogTitleBar QLabel { background:transparent; border:0; }");
        auto* row=new QHBoxLayout(this);
        row->setContentsMargins(12,10,10,10);row->setSpacing(8);
        auto* badge=new QLabel(this);badge->setFixedSize(40,40);
        const auto name=dialog->windowTitle().toLower();
        auto icon=IconType::Document;
        if(name.contains("settings") || name.contains("preferences"))icon=IconType::SettingsGear;
        else if(name.contains("history"))icon=IconType::HistoryClock;
        else if(name.contains("queue"))icon=IconType::QueueDrawerDoc;
        else if(name.contains("help") || name.contains("reference"))icon=IconType::HelpQuestion;
        else if(name.contains("catalog") || name.contains("library"))icon=IconType::Folder;
        else if(name.contains("logs"))icon=IconType::TerminalConsole;
        badge->setPixmap(VectorIcons::getPixmap(icon,28,"#9ad8ff"));badge->setAlignment(Qt::AlignCenter);
        badge->setStyleSheet("background:#102e48;border:1px solid #304962;border-radius:8px;");
        badge->setAttribute(Qt::WA_TransparentForMouseEvents);row->addWidget(badge);
        auto* title=new QLabel(dialog->windowTitle(),this);title->setObjectName("dialogTitle");
        title->setStyleSheet("color:#e2ecfa;font-size:15px;font-weight:600;background:transparent;");
        title->setAttribute(Qt::WA_TransparentForMouseEvents);row->addWidget(title,1);
        connect(dialog,&QDialog::windowTitleChanged,title,&QLabel::setText);
        const auto button=[&](IconType icon,const QString& tip,auto action) {
            auto* b=new QPushButton(this);Design::iconButton(b,icon);
            b->setProperty("designIconOnly",true);b->setToolTip(tip);
            row->addWidget(b);connect(b,&QPushButton::clicked,dialog,action);return b;
        };
        button(IconType::WinMinimize,"Minimize",[dialog]{dialog->showMinimized();});
        button(IconType::WinMaximize,"Maximize / Restore",[dialog]{toggleMaximize(dialog);});
        auto* close=button(IconType::WinClose,"Close",[dialog]{dialog->reject();});
        close->setObjectName("dialogClose");Design::role(close,"danger");
        new HeaderAppearance::Observer(this,[this,badge,title,icon,row] {
            const int size=HeaderAppearance::size();setFixedHeight(size+16);
            row->setContentsMargins(12,8,10,8);row->setSpacing(2);
            badge->setFixedSize(size,size);badge->setPixmap(VectorIcons::getPixmap(icon,HeaderAppearance::iconSize(),"#9ad8ff"));
            badge->setStyleSheet(QString("background:#102e48;border:1px solid #304962;border-radius:%1px;").arg(HeaderAppearance::radius()));
            title->setStyleSheet(QString("color:#e2ecfa;font-size:%1px;font-weight:600;background:transparent;").arg(size==18?12:14));
            for(auto* b:findChildren<QPushButton*>())HeaderAppearance::button(b);
        });
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton && owner->property("nativeTitleDrag").toBool() &&
           owner->windowHandle() && owner->windowHandle()->startSystemMove()) {
            dragging=false;e->accept();return;
        }
        if(e->button()==Qt::LeftButton){ dragging=true; offset=e->globalPosition().toPoint()-owner->pos(); e->accept(); }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(dragging && !owner->isMaximized()) owner->move(e->globalPosition().toPoint()-offset);
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragging=false; }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if(e->button()==Qt::LeftButton) toggleMaximize(owner);
    }
private:
    QDialog* owner;
    QPoint offset;
    bool dragging{false};
};
inline void installDialogChrome(QDialog* dialog,QVBoxLayout* layout) {
    if(!layout)return;
    dialog->setWindowFlag(Qt::FramelessWindowHint);
    layout->insertWidget(0,new DialogTitleBar(dialog));
    layout->addWidget(new QSizeGrip(dialog),0,Qt::AlignRight);
}
// Keep the complete selected tab visible when the catalog is resized as well
// as when the external arrows change the active page.
// Wheel up selects the next (right) tab, wheel down the previous (left) one.
inline void stepTabByWheel(QTabBar* bar,int delta) {
    if(!bar||delta==0)return;
    const int next=bar->currentIndex()+(delta>0?1:-1);
    if(next>=0&&next<bar->count())bar->setCurrentIndex(next);
}
class NavigationTabBar final : public QTabBar {
protected:
    void wheelEvent(QWheelEvent* event) override {stepTabByWheel(this,event->angleDelta().y());event->accept();}
};
class TabNavigationScrollArea final : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    void showCurrentTab() {
        auto* bar=qobject_cast<QTabBar*>(widget());
        if(!bar) return;
        // The bar must always be as wide as its tabs (style and font can change after creation), or the last tab is cut off.
        bar->resize(bar->sizeHint().width(),height());
        if(bar->currentIndex()<0) return;
        const QRect tab=bar->tabRect(bar->currentIndex());
        ensureVisible(tab.right(),tab.center().y(),0,0);
        ensureVisible(tab.left(),tab.center().y(),0,0);
    }
protected:
    void wheelEvent(QWheelEvent* event) override {stepTabByWheel(qobject_cast<QTabBar*>(widget()),event->angleDelta().y());event->accept();}
    void resizeEvent(QResizeEvent* event) override {
        QScrollArea::resizeEvent(event);
        showCurrentTab();
    }
    void showEvent(QShowEvent* event) override {
        QScrollArea::showEvent(event);
        showCurrentTab();
    }
};
inline QWidget* createTabNavigation(QTabWidget* tabs,QWidget* parent) {
    auto* navigation=new QWidget(parent);
    navigation->setObjectName("CatalogTabNavigation");
    navigation->setStyleSheet("#CatalogTabNavigation { background: transparent; }"
        "#CatalogTabNavigation QPushButton { background: #1a2536; color: #38bdf8; border: 1px solid #28374d; border-radius: 6px; padding: 0; font-size: 22px; }"
        "#CatalogTabNavigation QPushButton:hover { background: #0096c7; color: white; }"
        "#CatalogTabNavigation QPushButton:disabled { color: #475569; }");
    auto* row=new QHBoxLayout(navigation); row->setContentsMargins(0,2,0,14); row->setSpacing(2);
    auto* previous=new QPushButton("‹",navigation); previous->setObjectName("previousCatalogTab");
    auto* next=new QPushButton("›",navigation); next->setObjectName("nextCatalogTab");
    for(auto* b:{previous,next}) { b->setFixedSize(44,36); b->setCursor(Qt::PointingHandCursor); b->setAutoDefault(false); }
    Design::iconButton(previous,IconType::ChevronLeft);Design::iconButton(next,IconType::ChevronRight);
    previous->setFixedSize(44,40);next->setFixedSize(44,40);
    previous->setProperty("designIconOnly",true);next->setProperty("designIconOnly",true);
    previous->setToolTip("Previous tab"); next->setToolTip("Next tab");
    auto* scroll=new TabNavigationScrollArea(navigation);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    scroll->viewport()->setAutoFillBackground(false);
    auto* bar=new NavigationTabBar;
    bar->setExpanding(false); bar->setUsesScrollButtons(false);
    bar->setDrawBase(false); bar->setCursor(Qt::PointingHandCursor);
    // Tabs match the 40px arrow buttons in height and share one baseline with them.
    bar->setStyleSheet("QTabBar::tab { padding:0 18px; min-height:40px; max-height:40px; margin:0 4px 0 0; border:0; border-radius:7px; } QTabBar::tab:selected, QTabBar::tab:hover { border:0; }");
    bar->setElideMode(Qt::ElideNone);
    for(int i=0;i<tabs->count();++i)bar->addTab(Design::plainLabel(tabs->tabText(i)));
    bar->setCurrentIndex(tabs->currentIndex());
    scroll->setWidget(bar);
    // Parenting first applies the catalog's tab padding and font. Sizing before
    // this used the native tab height and clipped the styled tabs at the bottom.
    bar->ensurePolished();
    bar->resize(bar->sizeHint());
    scroll->setFixedHeight(40);
    navigation->setFixedHeight(40+16);
    row->setSpacing(6);
    row->addWidget(previous,0,Qt::AlignVCenter); row->addWidget(scroll,1,Qt::AlignVCenter); row->addWidget(next,0,Qt::AlignVCenter);
    tabs->tabBar()->hide();
    const auto update=[tabs,bar,scroll,previous,next](int i) {
        bar->setCurrentIndex(i);
        previous->setEnabled(i>0); next->setEnabled(i<tabs->count()-1);
        scroll->showCurrentTab();
    };
    QObject::connect(bar,&QTabBar::currentChanged,tabs,&QTabWidget::setCurrentIndex);
    QObject::connect(tabs,&QTabWidget::currentChanged,navigation,update);
    QObject::connect(previous,&QPushButton::clicked,tabs,[tabs]{tabs->setCurrentIndex(tabs->currentIndex()-1);});
    QObject::connect(next,&QPushButton::clicked,tabs,[tabs]{tabs->setCurrentIndex(tabs->currentIndex()+1);});
    update(tabs->currentIndex());
    return navigation;
}
}
