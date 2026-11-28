#pragma once
#include <QList>
#include <QWidget>

class QLabel;
class QTimer;

namespace MeshFlow {class ActivityTracker;class ToolDispatcher;}

namespace MeshFlow::Ui {
class FlowBar;

// Small always-on-top panel: state of MeshFlow, the running tasks and the last successful
// ones. It stays on screen while the main window is hidden in the notification area.
class MiniWindow final : public QWidget {
    Q_OBJECT
public:
    static constexpr int kRunningRows=3;
    static constexpr int kRecentRows=3;
    MiniWindow(ActivityTracker& tracker,ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void setPack(const QString& root);
    void refresh();
    // The user's choice, restored at the next start.
    static bool wasVisible();
    void setShown(bool shown);
signals:
    void openRequested(const QString& page); // empty page: just bring MeshFlow to front
    void shownChanged(bool shown);
    void moved();
protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
private:
    struct Running {
        QWidget* row=nullptr;
        QLabel* title=nullptr;
        QLabel* elapsed=nullptr;
        QLabel* detail=nullptr;
        FlowBar* bar=nullptr;
    };
    struct Recent {
        QWidget* row=nullptr;
        QLabel* title=nullptr;
        QLabel* when=nullptr;
    };
    void restorePosition();
    void keepOnScreen();

    ActivityTracker& m_tracker;
    ToolDispatcher& m_dispatcher;
    QLabel* m_chip=nullptr;
    QLabel* m_pack=nullptr;
    QLabel* m_info=nullptr;
    QLabel* m_noRunning=nullptr;
    QLabel* m_moreRunning=nullptr;
    QLabel* m_noRecent=nullptr;
    QList<Running> m_running;
    QList<Recent> m_recent;
    QTimer* m_timer=nullptr;
    bool m_lastFailed=false;
    bool m_lastWarned=false; // shown on the chip until the next task starts or succeeds
    bool m_placed=false;
};
}
