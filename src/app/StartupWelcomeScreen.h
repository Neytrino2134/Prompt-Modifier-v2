#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include <QPushButton>
#include <QTimer>

namespace UI {

class StartupWelcomeScreen final : public QDialog {
    Q_OBJECT
public:
    enum class Action { Dismissed, Resume, StartNew };

    explicit StartupWelcomeScreen(bool canResume, QWidget *parent = nullptr);
    Action selectedAction() const { return m_action; }
    int hoveredNode() const { return m_hoveredNode; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void setupUi(bool canResume);
    void openApiSettings();
    void refreshApiState();
    QList<QRectF> backgroundNodes() const;

    Action m_action{Action::Dismissed};
    int m_hoveredNode{-1};
    QTimer m_animation;
    QElapsedTimer m_clock;
    QPushButton *m_apiState{nullptr};
};

} // namespace UI
