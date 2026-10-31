#pragma once
#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QHash>
#include <QPainter>
#include <QSettings>
#include <QSvgRenderer>
#include <QWidget>
#include <QTimer>

namespace UI {
// Leave widget cursor roles untouched; one override avoids native cursor flashes.
class CursorStyle final:public QObject {
public:
    static CursorStyle& instance(){static auto* value=new CursorStyle;return *value;}
    bool rounded()const{return m_rounded;}
    void setRounded(bool enabled){
        QSettings("PromptModifier2","PromptModifierApp").setValue("interface/cursor_style",enabled?"rounded_gradient":"system");
        if(m_rounded==enabled)return;
        m_rounded=enabled;
        if(enabled)scheduleUpdate();else release();
    }
protected:
    bool eventFilter(QObject* object,QEvent* event)override{
        if(event->type()==QEvent::ApplicationDeactivate){release();return false;}
        if(!m_rounded)return false;
        if(event->type()==QEvent::ApplicationActivate||
           (qobject_cast<QWidget*>(object)&&(event->type()==QEvent::MouseMove||event->type()==QEvent::Enter||
            event->type()==QEvent::Leave||event->type()==QEvent::CursorChange||event->type()==QEvent::Show||event->type()==QEvent::Hide)))
            scheduleUpdate();
        return false;
    }
private:
    CursorStyle():QObject(qApp){
        qApp->installEventFilter(this);
        m_rounded=QSettings("PromptModifier2","PromptModifierApp").value("interface/cursor_style","system")=="rounded_gradient";
    }
    void release(){
        if(m_override){m_override=false;QApplication::restoreOverrideCursor();}
        m_currentKey.clear();
    }
    void scheduleUpdate(){
        if(m_pending)return;
        m_pending=true;
        QTimer::singleShot(0,this,[this]{
            m_pending=false;
            auto* widget=QApplication::widgetAt(QCursor::pos());
            if(!m_rounded||!widget||QApplication::applicationState()!=Qt::ApplicationActive){release();return;}
            apply(widget);
        });
    }
    void apply(QWidget* widget){
        const auto original=widget->cursor();
        const char* name=nullptr;QPoint hotspot(14,14);
        switch(original.shape()){
        case Qt::ArrowCursor:name="default";hotspot={4,3};break;
        case Qt::PointingHandCursor:name="pointer";hotspot={4,2};break;
        case Qt::IBeamCursor:name="text";break;
        case Qt::SizeAllCursor:name="move";break;
        case Qt::OpenHandCursor:name="grab";break;
        case Qt::ClosedHandCursor:name="grabbing";break;
        case Qt::CrossCursor:
            if(widget->property("cutterToolActive").toBool())name="cutter";
            else if(widget->property("rerouteTargetActive").toBool())name="rerouteTarget";
            else name="crosshair";
            break;
        case Qt::SizeHorCursor:case Qt::SplitHCursor:name="ewResize";break;
        case Qt::SizeVerCursor:case Qt::SplitVCursor:name="nsResize";break;
        case Qt::SizeFDiagCursor:name="nwseResize";break;
        case Qt::SizeBDiagCursor:name="neswResize";break;
        case Qt::ForbiddenCursor:name="notAllowed";break;
        case Qt::WaitCursor:case Qt::BusyCursor:name="wait";break;
        default:release();return;
        }
        const qreal dpr=widget->devicePixelRatioF();
        const auto key=QString::fromLatin1(name)+QString::number(dpr);
        if(!m_cache.contains(key)){
            QSvgRenderer renderer(QString(":/cursors/rounded-gradient/%1.svg").arg(name));
            if(!renderer.isValid())return;
            QPixmap image(qRound(28*dpr),qRound(28*dpr));image.setDevicePixelRatio(dpr);image.fill(Qt::transparent);
            {QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);renderer.render(&painter,QRectF(0,0,28,28));}
            m_cache.insert(key,QCursor(image,hotspot.x(),hotspot.y()));
        }
        if(m_override&&m_currentKey==key)return;
        if(m_override)QApplication::changeOverrideCursor(m_cache.value(key));
        else {QApplication::setOverrideCursor(m_cache.value(key));m_override=true;}
        m_currentKey=key;
    }
    bool m_rounded{false},m_override{false},m_pending{false};
    QString m_currentKey;
    QHash<QString,QCursor> m_cache;
};
}
