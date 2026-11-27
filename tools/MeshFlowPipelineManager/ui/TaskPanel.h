#pragma once
#include <QElapsedTimer>
#include <QFrame>
#include <QList>
#include <QPointer>

class QLabel;
class QToolButton;
class QTimer;

namespace MeshFlow {class ToolCall;class ToolDispatcher;}

namespace MeshFlow::Ui {
class FlowBar;
// Pinned at the bottom of the window: every tool call of the core (buttons and agent jobs)
// with one row per worker slot. The title shows "Running n/max" and the queue.
class TaskPanel final : public QFrame {
    Q_OBJECT
public:
    explicit TaskPanel(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
private:
    struct Slot {
        QPointer<ToolCall> call;
        QString tool;
        QElapsedTimer timer;
        QLabel* title=nullptr;
        QLabel* detail=nullptr;
        QLabel* elapsed=nullptr;
        FlowBar* bar=nullptr;
        QToolButton* cancel=nullptr;
    };
    void track(ToolCall* call);
    void place(ToolCall* call);
    void release(ToolCall* call,bool ok,bool cancelled,const QString& error);
    void showIdle(Slot& slot);
    // A resting row is faded and its Cancel button looks switched off.
    void setResting(Slot& slot,bool resting);
    void updateHeader();
    void tick();
    QString titleOf(const QString& toolId) const;

    ToolDispatcher& m_dispatcher;
    QLabel* m_counter=nullptr;
    QList<Slot> m_slots;
    QList<QPointer<ToolCall>> m_queue;
    QTimer* m_timer=nullptr;
};
}
