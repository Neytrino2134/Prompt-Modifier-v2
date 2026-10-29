#pragma once
#include <QPainter>
#include <QTimer>
#include <QWidget>

namespace UI {
// Rotating arc shown while a heavy page or list is being built.
class LoadingSpinner final : public QWidget {
public:
    explicit LoadingSpinner(QWidget *parent) : QWidget(parent) {
        setFixedSize(44, 44);
        m_timer.setInterval(16);
        connect(&m_timer, &QTimer::timeout, this, [this] { m_angle = (m_angle + 8) % 360; update(); });
        m_timer.start();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF arc = QRectF(rect()).adjusted(5, 5, -5, -5);
        painter.setPen(QPen(QColor("#1d3047"), 4));
        painter.drawEllipse(arc);
        painter.setPen(QPen(QColor("#25baf0"), 4, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(arc, -m_angle * 16, 100 * 16);
    }
private:
    QTimer m_timer;
    int m_angle{0};
};
}
