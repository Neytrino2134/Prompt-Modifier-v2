#pragma once
#include "core/ActivityTracker.h"
#include <QElapsedTimer>
#include <QList>
#include <QPointer>
#include <QRect>
#include <QWidget>
#include <functional>

class QTimer;
class QVariantAnimation;

namespace MeshFlow::Ui {
// "02:15" / "1:02:15".
QString clockText(qint64 ms);

// One popup card in the corner of the screen. It never takes the focus, waits while the
// mouse is over it, and closes by itself.
class Toast final : public QWidget {
    Q_OBJECT
public:
    explicit Toast(const ActivityEntry& entry);
    const ActivityEntry& entry() const {return m_entry;}
    void appearAt(const QPoint& position);
    void moveTo(const QPoint& position);
    void dismiss();
    bool isLeaving() const {return m_leaving;}
signals:
    void activated(const MeshFlow::ActivityEntry& entry); // a click on the card
    void closed(MeshFlow::Ui::Toast* toast);              // the user or the timer sent it away
protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
private:
    QRect closeRect() const;
    void place();
    void tick();
    ActivityEntry m_entry;
    QPoint m_target;
    double m_shown=0;       // 0 outside, 1 in place
    qint64 m_lifeMs=6000;
    qint64 m_remainingMs=6000;
    bool m_hovered=false;
    bool m_closeHovered=false;
    bool m_leaving=false;
    QTimer* m_timer=nullptr;
    QElapsedTimer m_frame;
    QVariantAnimation* m_fade=nullptr;
    QVariantAnimation* m_slide=nullptr;
};

// Stacks the popups from the bottom right corner of the primary screen, newest at the bottom.
class ToastManager final : public QObject {
    Q_OBJECT
public:
    static constexpr int kMaxVisible=4;
    explicit ToastManager(QObject* parent=nullptr);
    ~ToastManager() override;
    void show(const ActivityEntry& entry);
    void closeAll();
    void reposition() {restack();}
    // A window in that corner (the mini window) which the popups stay above; empty = none.
    void setObstacle(std::function<QRect()> obstacle) {m_obstacle=std::move(obstacle);}
    // Settings: popups for successful tasks, and also for failed ones.
    static bool popupsEnabled();
    static bool failurePopupsEnabled();
signals:
    void activated(const MeshFlow::ActivityEntry& entry);
private:
    void restack(Toast* appearing=nullptr);
    QList<QPointer<Toast>> m_toasts;
    std::function<QRect()> m_obstacle;
};
}
