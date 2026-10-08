#pragma once
#include "UiDesign.h"
#include <QApplication>
#include <QSettings>
#include <QEvent>
#include <functional>

namespace UI::HeaderAppearance {
inline int size() { QSettings s("PromptModifier2","PromptModifierApp"); int v=s.value("interface/window_header_button_size",32).toInt(); return v==18 || v==24 ? v : 32; }
inline int radius() { QSettings s("PromptModifier2","PromptModifierApp"); return qBound(0,s.value("interface/window_header_button_radius",7).toInt(),size()/2); }
inline int iconSize() { return qMax(12,size()-8); }
inline QEvent::Type changeEvent() { static auto type=static_cast<QEvent::Type>(QEvent::registerEventType()); return type; }
class Observer final : public QObject {
public:
    Observer(QWidget* root,std::function<void()> apply):QObject(root),callback(std::move(apply)) { root->installEventFilter(this); callback(); }
protected:
    bool eventFilter(QObject*,QEvent* e) override { if(e->type()==changeEvent())callback(); return false; }
private:
    std::function<void()> callback;
};
inline void notify() { for(auto* widget:QApplication::allWidgets()) { QEvent event(changeEvent()); QApplication::sendEvent(widget,&event); } }
inline void button(QPushButton* b,bool square=true) {
    if(square)b->setFixedSize(size(),size()); else b->setFixedHeight(size());
    b->setIconSize(QSize(iconSize(),iconSize()));
    b->setStyleSheet(Design::buttons()+QString("QPushButton {border-radius:%1px;padding:%2;font-size:%3px;}").arg(radius()).arg(square?"0":"0 8px").arg(size()==18?10:12));
}
}
