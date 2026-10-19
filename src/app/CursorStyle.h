#pragma once
#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QHash>
#include <QPainter>
#include <QSettings>
#include <QSvgRenderer>
#include <QWidget>

namespace UI {
// Keep Qt's semantic cursor choices so returning to System restores every role.
class CursorStyle final:public QObject {
public:
    static CursorStyle& instance(){static auto* value=new CursorStyle;return *value;}
    bool rounded()const{return m_rounded;}
    void setRounded(bool enabled){
        QSettings("PromptModifier2","PromptModifierApp").setValue("interface/cursor_style",enabled?"rounded_gradient":"system");
        if(m_rounded==enabled)return;
        m_rounded=enabled;
        const auto widgets=QApplication::allWidgets();
        if(enabled)for(auto* widget:widgets)remember(widget);
        m_applying=true;
        for(auto* widget:widgets){
            if(enabled)apply(widget);
            else if(m_original.contains(widget))widget->setCursor(m_original.value(widget));
        }
        m_applying=false;
    }
protected:
    bool eventFilter(QObject* object,QEvent* event)override{
        auto* widget=qobject_cast<QWidget*>(object);
        if(!widget||m_applying)return false;
        if(event->type()==QEvent::CursorChange){
            remember(widget);
            if(widget->cursor().shape()!=Qt::BitmapCursor)m_original[widget]=widget->cursor();
            if(m_rounded){remember(widget);m_applying=true;apply(widget);m_applying=false;}
        }else if(m_rounded&&(event->type()==QEvent::Enter||event->type()==QEvent::Show)){
            remember(widget);m_applying=true;apply(widget);m_applying=false;
        }
        return false;
    }
private:
    CursorStyle():QObject(qApp){
        qApp->installEventFilter(this);
        m_rounded=QSettings("PromptModifier2","PromptModifierApp").value("interface/cursor_style","system")=="rounded_gradient";
    }
    void remember(QWidget* widget){
        if(m_original.contains(widget))return;
        auto cursor=widget->cursor();
        if(cursor.shape()==Qt::BitmapCursor)for(auto* parent=widget->parentWidget();parent;parent=parent->parentWidget())
            if(m_original.contains(parent)){cursor=m_original.value(parent);break;}
        m_original.insert(widget,cursor);
        connect(widget,&QObject::destroyed,this,[this,widget]{m_original.remove(widget);});
    }
    void apply(QWidget* widget){
        const auto original=m_original.value(widget);
        const char* name=nullptr;QPoint hotspot(14,14);
        switch(original.shape()){
        case Qt::ArrowCursor:name="default";hotspot={4,3};break;
        case Qt::PointingHandCursor:name="pointer";hotspot={4,2};break;
        case Qt::IBeamCursor:name="text";break;
        case Qt::SizeAllCursor:name="move";break;
        case Qt::OpenHandCursor:name="grab";break;
        case Qt::ClosedHandCursor:name="grabbing";break;
        case Qt::CrossCursor:name="crosshair";break;
        case Qt::SizeHorCursor:case Qt::SplitHCursor:name="ewResize";break;
        case Qt::SizeVerCursor:case Qt::SplitVCursor:name="nsResize";break;
        case Qt::SizeFDiagCursor:name="nwseResize";break;
        case Qt::SizeBDiagCursor:name="neswResize";break;
        case Qt::ForbiddenCursor:name="notAllowed";break;
        case Qt::WaitCursor:case Qt::BusyCursor:name="wait";break;
        default:return;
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
        widget->setCursor(m_cache.value(key));
    }
    bool m_rounded{false},m_applying{false};
    QHash<QWidget*,QCursor> m_original;
    QHash<QString,QCursor> m_cache;
};
}
