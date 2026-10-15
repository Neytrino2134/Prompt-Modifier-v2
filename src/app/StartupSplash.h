#pragma once

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <algorithm>

namespace UI {
class StartupSplash final : public QWidget {
public:
    static constexpr int minimumDurationMs = 2200;

    StartupSplash() : QWidget(nullptr, Qt::FramelessWindowHint | Qt::SplashScreen) {
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(700, 400);
        if (auto *screen = QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center() - rect().center());
        m_clock.start();
        m_animation.setInterval(33);
        connect(&m_animation, &QTimer::timeout, this, qOverload<>(&QWidget::update));
        m_animation.start();
    }

    static int progressForElapsed(qint64 elapsed, bool ready) {
        struct Step { int time; int progress; };
        static constexpr Step steps[]{{0, 3}, {120, 9}, {260, 9}, {390, 21}, {610, 24},
                                      {790, 42}, {980, 42}, {1130, 57}, {1390, 61}, {1570, 78},
                                      {1790, 78}, {1960, 91}, {minimumDurationMs, 96}};
        int progress = steps[0].progress;
        for (const auto &step : steps) {
            if (elapsed < step.time)
                break;
            progress = step.progress;
        }
        return ready && elapsed >= minimumDurationMs ? 100 : progress;
    }

    static QString phaseForProgress(int progress) {
        if (progress < 18) return "Scanning node registry";
        if (progress < 38) return "Recalculating workspace functions";
        if (progress < 55) return "Indexing render pipelines";
        if (progress < 74) return "Warming preview cache";
        if (progress < 94) return "Linking graph services";
        if (progress < 100) return "Finalizing workspace";
        return "Ready";
    }

    void markReady() { m_ready = true; update(); }
    int remainingMinimumTime() const {
        return std::max(0, minimumDurationMs - int(m_clock.elapsed()));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
        QLinearGradient background(0, 0, width(), height());
        background.setColorAt(0, QColor("#10243a"));
        background.setColorAt(.55, QColor("#091827"));
        background.setColorAt(1, QColor("#060c16"));
        p.setPen(QPen(QColor("#1d7898"), 1));
        p.setBrush(background);
        p.drawRoundedRect(card, 24, 24);

        p.setPen(QColor(17, 88, 113, 95));
        for (int y = 28; y < height() - 28; y += 22)
            for (int x = 28; x < width() - 28; x += 22)
                p.drawPoint(x, y);

        const int progress = progressForElapsed(m_clock.elapsed(), m_ready);
        const qreal pulse = (m_clock.elapsed() % 1200) / 1200.0;
        QPainterPath wire;
        wire.moveTo(55, 215);
        wire.cubicTo(150, 160, 190, 270, 282, 213);
        wire.cubicTo(365, 160, 438, 270, 645, 198);
        p.setPen(QPen(QColor(0, 189, 226, 65), 2));
        p.drawPath(wire);
        p.setPen(QPen(QColor(60, 220, 255, 210), 5, Qt::SolidLine, Qt::RoundCap));
        p.drawPoint(wire.pointAtPercent(pulse));

        QFont font("Segoe UI");
        font.setPixelSize(12);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 4);
        p.setFont(font);
        p.setPen(QColor("#68d8ff"));
        p.drawText(QRect(40, 52, 620, 26), Qt::AlignCenter, "CREATIVE WORKSPACE");
        font.setPixelSize(34);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 0);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.setPen(QColor("#edf6ff"));
        p.drawText(QRect(30, 91, 640, 52), Qt::AlignCenter, "Prompt Modifier 2");

        font.setPixelSize(13);
        font.setWeight(QFont::Normal);
        p.setFont(font);
        p.setPen(QColor("#91acc7"));
        p.drawText(QRect(40, 157, 620, 25), Qt::AlignCenter, phaseForProgress(progress));
        font.setPixelSize(11);
        p.setPen(QColor("#57738d"));
        p.drawText(QRect(40, 184, 620, 22), Qt::AlignCenter,
                   QString("Function map %1 / 128").arg(std::min(128, progress * 128 / 100)));

        const QRectF track(90, 292, 520, 8);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#1b3146"));
        p.drawRoundedRect(track, 4, 4);
        const QRectF fill(track.x(), track.y(), track.width() * progress / 100.0, track.height());
        QLinearGradient fillGradient(fill.left(), 0, fill.right(), 0);
        fillGradient.setColorAt(0, QColor("#2675ee"));
        fillGradient.setColorAt(1, QColor("#05c9df"));
        p.setBrush(fillGradient);
        p.drawRoundedRect(fill, 4, 4);
        p.setPen(QColor("#b7d6e8"));
        font.setPixelSize(11);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.drawText(QRect(90, 312, 520, 22), Qt::AlignCenter, QString("%1%").arg(progress));
    }

private:
    QElapsedTimer m_clock;
    QTimer m_animation;
    bool m_ready{false};
};
} // namespace UI
