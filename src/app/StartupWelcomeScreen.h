#pragma once

#include <QWidget>
#include <QElapsedTimer>
#include <QPushButton>
#include <QTimer>
#include <functional>
#include <QPixmap>
class QLabel;

namespace UI {

class StartupWelcomeScreen final : public QWidget {
    Q_OBJECT
public:
    enum class Action { Dismissed, Resume, StartNew };

    explicit StartupWelcomeScreen(bool canResume, QWidget *parent = nullptr);
    Action selectedAction() const { return m_action; }
    int hoveredNode() const { return m_hoveredNode; }
    QList<QRectF> backgroundNodes() const;
    // With deferred dismissal choose() leaves the screen visible; the owner then calls dismissAnimated().
    void setDeferredDismiss(bool deferred) { m_deferredDismiss = deferred; }
    void dismissAnimated();
    static void playTransition(QWidget *host, const QPixmap &snapshot, bool fadeIn, std::function<void()> done = {});

signals:
    void actionSelected();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setupUi(bool canResume);
    void openApiSettings();
    void refreshApiState();
    void choose(Action action);

    struct Decor { int kind; qreal u, v, size, phase; };
    QList<Decor> m_decor;
    struct Pulse { int node; qint64 start; };
    QList<Pulse> m_pulses;
    bool m_dragArmed{false};
    bool m_deferredDismiss{false};
    QPoint m_dragOrigin;
    Action m_action{Action::Dismissed};
    int m_hoveredNode{-1};
    QTimer m_animation;
    QElapsedTimer m_clock;
    QLabel *m_apiState{nullptr};
    QLabel *m_slogan{nullptr};
};

} // namespace UI
