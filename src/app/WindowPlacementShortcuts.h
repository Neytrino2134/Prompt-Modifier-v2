#pragma once
#include <QKeySequence>
#include <QShortcut>
#include <QTimer>
#include <QWidget>
#include <functional>

namespace UI {
// Ordinary Qt window shortcuts; no system hotkeys or keyboard hooks.
class WindowPlacementShortcuts final : public QObject {
public:
    WindowPlacementShortcuts(QWidget* owner,std::function<void(int)> action)
        : QObject(owner) {
        for(int direction:{-1,1}) {
            auto* shortcut=new QShortcut(QKeySequence(Qt::SHIFT | (direction<0?Qt::Key_Left:Qt::Key_Right)),owner);
            shortcut->setContext(Qt::WindowShortcut);
            shortcut->setAutoRepeat(false);
            connect(shortcut,&QShortcut::activated,this,[this,action,direction]{
                QTimer::singleShot(0,this,[action,direction]{action(direction);});
            });
        }
    }
};
}
