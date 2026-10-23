#pragma once
#include <QApplication>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPropertyAnimation>
#include <QWidgetAction>
#include <QTimer>

namespace UI {
// A closing menu must release its modal loop immediately. Fade a noninteractive
// copy instead of keeping the original menu alive after its action has fired.
class PopupFadeFrame final:public QWidget {
public:
    explicit PopupFadeFrame(QWidget* source,const QPixmap& snapshot):QWidget(nullptr,Qt::ToolTip|Qt::FramelessWindowHint|Qt::WindowDoesNotAcceptFocus|Qt::WindowTransparentForInput),frame(snapshot) {
        setAttribute(Qt::WA_TranslucentBackground);setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);setAttribute(Qt::WA_DeleteOnClose);
        setGeometry(QRect(source->mapToGlobal(QPoint()),source->size()));
        setWindowOpacity(source->windowOpacity());show();
        auto* fade=new QPropertyAnimation(this,"windowOpacity",this);fade->setDuration(90);
        fade->setStartValue(windowOpacity());fade->setEndValue(0.);fade->setEasingCurve(QEasingCurve::OutCubic);
        connect(fade,&QPropertyAnimation::finished,this,&QWidget::close);fade->start();
    }
protected:
    void paintEvent(QPaintEvent*)override {QPainter painter(this);painter.drawPixmap(rect(),frame);}
private:
    QPixmap frame;
};

class PopupMotion final:public QObject {
public:
    static PopupMotion* install(QWidget* surface) {
        if(auto* existing=surface->findChild<QObject*>("popupMotion",Qt::FindDirectChildrenOnly))return static_cast<PopupMotion*>(existing);
        return new PopupMotion(surface);
    }
    static void dragHandle(QWidget* surface,QWidget* handle) {
        auto* motion=install(surface);handle->setProperty("popupDragHandle",true);
        handle->setCursor(Qt::SizeAllCursor);handle->installEventFilter(motion);
    }
    static void prepareMenu(QMenu* menu) {
        install(menu);
        if(menu->property("popupDragTitle").toBool())return;
        menu->setProperty("popupDragTitle",true);
        auto* title=new QLabel(menu->title().isEmpty()?menu->windowTitle():menu->title(),menu);
        if(title->text().isEmpty())title->setText("Меню");
        title->setObjectName("popupMenuTitle");title->setMinimumHeight(30);
        title->setStyleSheet("QLabel {background:transparent;color:#a6c9f0;font-weight:600;padding:4px 10px;border-bottom:1px solid #304962;}");
        auto* action=new QWidgetAction(menu);action->setDefaultWidget(title);
        menu->insertAction(menu->actions().isEmpty()?nullptr:menu->actions().first(),action);
        dragHandle(menu,title);
    }
    static void closingMenu(QMenu* menu) {install(menu)->fadeOut();}
    static void paintedMenu(QMenu* menu) {install(menu)->captureFrame();}
protected:
    bool eventFilter(QObject* watched,QEvent* event)override {
        if(watched==surface) {
            if(event->type()==QEvent::Show) {
                shown=true;dragging=false;snapshot=QPixmap();if(ghost)ghost->close();
                fade.stop();surface->setWindowOpacity(0.);
                fade.setDuration(120);fade.setStartValue(0.);fade.setEndValue(1.);fade.start();
            } else if(event->type()==QEvent::Paint && !capturing && !capturePending) {
                captureFrame();
            } else if(event->type()==QEvent::Hide) {
                if(!qobject_cast<QMenu*>(surface))fadeOut();
                dragging=false;fade.stop();
            }
        } else if(watched->property("popupDragHandle").toBool()) {
            if(event->type()==QEvent::MouseButtonPress) {
                auto* mouse=static_cast<QMouseEvent*>(event);
                if(mouse->button()==Qt::LeftButton){dragging=true;offset=mouse->globalPosition().toPoint()-surface->pos();return true;}
            } else if(event->type()==QEvent::MouseMove&&dragging) {
                surface->move(static_cast<QMouseEvent*>(event)->globalPosition().toPoint()-offset);return true;
            } else if(event->type()==QEvent::MouseButtonRelease&&dragging){dragging=false;return true;}
        }
        return QObject::eventFilter(watched,event);
    }
private:
    void captureFrame() {
        if(capturing||capturePending)return;
        capturePending=true;
        QTimer::singleShot(0,this,[this]{
            capturePending=false;
            if(!shown||!surface->isVisible())return;
            capturing=true;snapshot=surface->grab();capturing=false;
        });
    }
    explicit PopupMotion(QWidget* widget):QObject(widget),surface(widget),fade(widget,"windowOpacity",this) {
        setObjectName("popupMotion");fade.setEasingCurve(QEasingCurve::OutCubic);surface->installEventFilter(this);
    }
    void fadeOut() {
        if(!shown||QCoreApplication::closingDown())return;
        shown=false;fade.stop();if(ghost)ghost->close();
        // Never grab a hidden popup: QWidget::grab can temporarily show it again.
        if(surface->windowOpacity()>.01 && !snapshot.isNull())ghost=new PopupFadeFrame(surface,snapshot);
    }
    QWidget* surface;
    QPropertyAnimation fade;
    QPointer<PopupFadeFrame> ghost;
    QPixmap snapshot;
    bool capturing=false,capturePending=false;
    bool shown=false,dragging=false;
    QPoint offset;
};
}
