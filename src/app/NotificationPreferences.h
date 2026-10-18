#pragma once
#include <QApplication>
#include <QSettings>
#include <QEvent>
#include <QWidget>
#include <functional>
namespace UI::NotificationPreferences {
enum class Mode { All=0, None=1, Important=2 };
inline Mode mode(){QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");return Mode(qBound(0,s.value("notifications/mode",s.value("notifications/enabled",true).toBool()?0:1).toInt(),2));}
inline bool enabled(){return mode()!=Mode::None;}
inline int seconds(){QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");return qBound(1,s.value("notifications/duration_seconds",6).toInt(),30);}
inline QEvent::Type changeEvent(){static auto type=static_cast<QEvent::Type>(QEvent::registerEventType());return type;}
class Observer final:public QObject {
public:
    Observer(QWidget* root,std::function<void()> callback):QObject(root),m_callback(std::move(callback)){root->installEventFilter(this);m_callback();}
protected:
    bool eventFilter(QObject*,QEvent* event)override{if(event->type()==changeEvent())m_callback();return false;}
private:std::function<void()> m_callback;
};
inline void set(Mode selection,int duration){
    duration=qBound(1,duration,30);
    if(selection==mode() && duration==seconds())return;
    QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");s.setValue("notifications/mode",int(selection));s.setValue("notifications/enabled",selection!=Mode::None);s.setValue("notifications/duration_seconds",duration);s.sync();
    for(auto* widget:QApplication::allWidgets()){QEvent event(changeEvent());QApplication::sendEvent(widget,&event);}
}
inline void set(bool show,int duration){set(show?Mode::All:Mode::None,duration);}
}
