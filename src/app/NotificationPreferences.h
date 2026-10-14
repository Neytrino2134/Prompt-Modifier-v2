#pragma once
#include <QApplication>
#include <QSettings>
#include <QEvent>
#include <QWidget>
#include <functional>
namespace UI::NotificationPreferences {
inline bool enabled(){QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");return s.value("notifications/enabled",true).toBool();}
inline int seconds(){QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");return qBound(1,s.value("notifications/duration_seconds",6).toInt(),30);}
inline QEvent::Type changeEvent(){static auto type=static_cast<QEvent::Type>(QEvent::registerEventType());return type;}
class Observer final:public QObject {
public:
    Observer(QWidget* root,std::function<void()> callback):QObject(root),m_callback(std::move(callback)){root->installEventFilter(this);m_callback();}
protected:
    bool eventFilter(QObject*,QEvent* event)override{if(event->type()==changeEvent())m_callback();return false;}
private:std::function<void()> m_callback;
};
inline void set(bool show,int duration){
    duration=qBound(1,duration,30);
    if(show==enabled() && duration==seconds())return;
    QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");s.setValue("notifications/enabled",show);s.setValue("notifications/duration_seconds",duration);s.sync();
    for(auto* widget:QApplication::allWidgets()){QEvent event(changeEvent());QApplication::sendEvent(widget,&event);}
}
}
