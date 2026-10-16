#include "app/Localization.h"
#pragma once

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#include <cmath>

namespace UI {
class StartupSplash final : public QWidget {
public:
    static constexpr int minimumDurationMs = 2200;

    StartupSplash() : QWidget(nullptr, Qt::FramelessWindowHint | Qt::SplashScreen) {
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(700, 440);
        if (auto *screen = QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center() - rect().center());
        m_clock.start();
        m_animation.setTimerType(Qt::PreciseTimer);
        m_animation.setInterval(16);
        connect(&m_animation, &QTimer::timeout, this, qOverload<>(&QWidget::update));
        m_animation.start();
    }

    static qreal progressForElapsed(qint64 elapsed, bool ready) {
        if(ready && elapsed>=minimumDurationMs)return 100;
        return 3.+94.*(1.-std::exp(-std::max<qint64>(0,elapsed)/750.));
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

    void markReady() {
        if (!m_ready) {
            m_readyAt = m_clock.elapsed();
            m_readyProgress = progressForElapsed(m_readyAt, false);
        }
        m_ready = true;
        update();
    }
    int remainingMinimumTime() const {
        return std::max({0, minimumDurationMs - int(m_clock.elapsed()),
                         m_ready ? 250 - int(m_clock.elapsed() - m_readyAt) : 0});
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

        qreal progress = progressForElapsed(m_clock.elapsed(), false);
        if (m_ready) {
            const qreal t = std::clamp((m_clock.elapsed() - m_readyAt) / 250.0, 0.0, 1.0);
            progress = m_readyProgress + (100 - m_readyProgress) * t * t * (3 - 2 * t);
        }
        const double seconds=m_clock.nsecsElapsed()/1.e9;
        constexpr double pi=3.141592653589793;
        const double amplitudes[]{27,18,11};
        const double baselines[]{246,262,278};
        const double speeds[]{.55,.42,.32};
        const QColor colors[]{QColor(0,189,226,145),QColor(49,117,201,105),QColor(120,220,255,65)};
        p.setBrush(Qt::NoBrush);
        for(int layer=0;layer<3;++layer) {
            const auto point=[&](double x) {
                return QPointF(x,baselines[layer]+amplitudes[layer]*std::sin(
                    (x-55)/590.*4*pi-seconds*speeds[layer]+layer*pi/2));
            };
            QPainterPath wave(point(55));
            for(double x=56;x<645;x+=1.5)wave.lineTo(point(x));
            wave.lineTo(point(645));
            p.setPen(QPen(colors[layer],1.6-layer*.3));p.drawPath(wave);
            const double phase=std::fmod(seconds/(4.2+layer*.6)+layer*.27,1.);
            p.setPen(QPen(QColor(90,225,255,int(210*std::sin(pi*phase))),4-layer*.5,
                          Qt::SolidLine,Qt::RoundCap));
            p.drawPoint(point(55+590*phase));
        }
        QFont font("Segoe UI");
        font.setPixelSize(12);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 4);
        p.setFont(font);
        p.setPen(QColor("#68d8ff"));
        p.drawText(QRect(40, 52, 620, 26), Qt::AlignCenter, UI::I18n::text("CREATIVE WORKSPACE"));
        font.setPixelSize(34);
        font.setLetterSpacing(QFont::AbsoluteSpacing, 0);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        p.setPen(QColor("#edf6ff"));
        p.drawText(QRect(30, 91, 640, 52), Qt::AlignCenter, UI::I18n::text("Prompt Modifier 2"));

        font.setPixelSize(13);
        font.setWeight(QFont::Normal);
        p.setFont(font);
        p.setPen(QColor("#91acc7"));
        p.drawText(QRect(40, 157, 620, 25), Qt::AlignCenter, UI::I18n::text(phaseForProgress(progress)));
        font.setPixelSize(11);
        p.setPen(QColor("#57738d"));
        p.drawText(QRect(40, 184, 620, 22), Qt::AlignCenter, UI::I18n::text(QString("Function map %1 / 128").arg(std::min(128, int(progress * 128 / 100)))));

        const QRectF track(90, 344, 520, 8);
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
        p.drawText(QRect(90, 364, 520, 22), Qt::AlignCenter, UI::I18n::text(QString("%1%").arg(int(progress))));
    }

private:
    QElapsedTimer m_clock;
    QTimer m_animation;
    bool m_ready{false};
    qint64 m_readyAt{0};
    qreal m_readyProgress{0};
};
} // namespace UI
