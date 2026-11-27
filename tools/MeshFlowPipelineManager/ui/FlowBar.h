#pragma once
#include <QElapsedTimer>
#include <QWidget>

class QTimer;

namespace MeshFlow::Ui {
// Progress bar of a task. While the task runs the track "breathes" and a soft light flows
// along the filled part; a task without a known progress shows a segment gliding to and fro.
// It animates only while running and visible.
class FlowBar final : public QWidget {
    Q_OBJECT
public:
    enum class State { Idle, Running, Done, Failed };
    explicit FlowBar(QWidget* parent=nullptr);
    void setState(State state);
    void setProgress(double progress); // 0..1, negative = unknown
    State state() const {return m_state;}
    // A resting bar: drawn half transparent, keeping the colour of the last result.
    void setDimmed(bool dimmed);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
private:
    void animate(bool visible);
    State m_state=State::Idle;
    bool m_dimmed=false;
    double m_progress=0;
    QTimer* m_timer=nullptr;
    QElapsedTimer m_clock;
};
}
