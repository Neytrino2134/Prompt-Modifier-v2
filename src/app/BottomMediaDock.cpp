#include "BottomMediaDock.h"
#include <QPainter>
#include <QGraphicsDropShadowEffect>
#include <random>

namespace UI {

WaveformWidget::WaveformWidget(QWidget* parent)
    : QWidget(parent) {
    setFixedHeight(28);
    setMinimumWidth(180);

    // Generate simulated audio waveform pattern
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(0.15f, 0.95f);
    m_amplitudes.resize(48);
    for (size_t i = 0; i < m_amplitudes.size(); ++i) {
        m_amplitudes[i] = dist(rng);
    }
}

void WaveformWidget::setProgress(float progress) {
    m_progress = std::clamp(progress, 0.0f, 1.0f);
    update();
}

void WaveformWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);

    int count = static_cast<int>(m_amplitudes.size());
    if (count == 0) return;

    float barWidth = static_cast<float>(width()) / count;
    float h = static_cast<float>(height());
    float halfH = h * 0.5f;

    for (int i = 0; i < count; ++i) {
        float barH = m_amplitudes[i] * halfH;
        float x = i * barWidth;
        float frac = static_cast<float>(i) / count;

        QColor color = (frac <= m_progress) ? QColor("#00d2ff") : QColor("#334155");
        painter.fillRect(QRectF(x + 1, halfH - barH, std::max(1.0f, barWidth - 1), barH * 2.0f), color);
    }
}

// ------------------------------------------------------------------------------------------------

BottomMediaDock::BottomMediaDock(QWidget* parent)
    : QWidget(parent) {
    setupUI();

    m_playbackTimer.setInterval(100);
    connect(&m_playbackTimer, &QTimer::timeout, this, &BottomMediaDock::onTimerTick);
}

void BottomMediaDock::setupUI() {
    setFixedHeight(56);
    setStyleSheet(
        "QWidget#mediaDockContainer {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #181d28, stop:1 #0f131a);"
        "  border-top: 1px solid #283344;"
        "}"
        "QPushButton {"
        "  background-color: #1e293b;"
        "  color: #cbd5e1;"
        "  border: 1px solid #334155;"
        "  border-radius: 4px;"
        "  font-size: 11px;"
        "  font-weight: bold;"
        "  padding: 4px 8px;"
        "  min-width: 28px;"
        "  min-height: 24px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #334155;"
        "  color: #ffffff;"
        "  border-color: transparent;"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "  border-color: transparent;"
        "}"
        "QSlider::groove:horizontal {"
        "  background: #1e293b;"
        "  height: 4px;"
        "  border-radius: 2px;"
        "}"
        "QSlider::sub-page:horizontal {"
        "  background: #00d2ff;"
        "  border-radius: 2px;"
        "}"
        "QSlider::handle:horizontal {"
        "  background: #ffffff;"
        "  border: 1px solid #00d2ff;"
        "  width: 10px;"
        "  margin-top: -3px;"
        "  margin-bottom: -3px;"
        "  border-radius: 5px;"
        "}"
    );

    auto mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(12, 6, 12, 6);
    mainLayout->setSpacing(10);
    setObjectName("mediaDockContainer");

    // Track Title
    m_trackTitleLabel = new QLabel("🎬 Generated AI Media Preview", this);
    m_trackTitleLabel->setStyleSheet("color: #e2e8f0; font-weight: bold; font-size: 11px; min-width: 140px;");
    mainLayout->addWidget(m_trackTitleLabel);

    // Controls
    m_rewindBtn = new QPushButton("⏪ 5s", this);
    connect(m_rewindBtn, &QPushButton::clicked, this, [this]() {
        m_currentTimeSec = std::max(0.0f, m_currentTimeSec - 5.0f);
        m_scrubberSlider->setValue(static_cast<int>((m_currentTimeSec / m_durationSec) * 1000));
        m_timeLabel->setText(formatTime(m_currentTimeSec) + " / " + formatTime(m_durationSec));
    });
    mainLayout->addWidget(m_rewindBtn);

    m_playPauseBtn = new QPushButton("▶ Play", this);
    m_playPauseBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "  border: 1px solid #00d2ff;"
        "  font-weight: bold;"
        "}"
        "QPushButton:hover { background-color: #0369a1; }"
    );
    connect(m_playPauseBtn, &QPushButton::clicked, this, &BottomMediaDock::onPlayPauseClicked);
    mainLayout->addWidget(m_playPauseBtn);

    m_forwardBtn = new QPushButton("5s ⏩", this);
    connect(m_forwardBtn, &QPushButton::clicked, this, [this]() {
        m_currentTimeSec = std::min(m_durationSec, m_currentTimeSec + 5.0f);
        m_scrubberSlider->setValue(static_cast<int>((m_currentTimeSec / m_durationSec) * 1000));
        m_timeLabel->setText(formatTime(m_currentTimeSec) + " / " + formatTime(m_durationSec));
    });
    mainLayout->addWidget(m_forwardBtn);

    m_loopBtn = new QPushButton("🔁", this);
    m_loopBtn->setCheckable(true);
    m_loopBtn->setToolTip("Loop playback");
    connect(m_loopBtn, &QPushButton::toggled, this, [this](bool checked) {
        m_isLooping = checked;
    });
    mainLayout->addWidget(m_loopBtn);

    // Waveform
    m_waveform = new WaveformWidget(this);
    mainLayout->addWidget(m_waveform, 1);

    // Scrubber
    m_scrubberSlider = new QSlider(Qt::Horizontal, this);
    m_scrubberSlider->setRange(0, 1000);
    m_scrubberSlider->setValue(0);
    connect(m_scrubberSlider, &QSlider::sliderMoved, this, &BottomMediaDock::onScrubberChanged);
    mainLayout->addWidget(m_scrubberSlider, 2);

    // Time label
    m_timeLabel = new QLabel("00:00 / 00:30", this);
    m_timeLabel->setStyleSheet("color: #94a3b8; font-family: monospace; font-size: 11px; min-width: 90px;");
    m_timeLabel->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(m_timeLabel);

    // Volume & Mute
    m_muteBtn = new QPushButton("🔊", this);
    connect(m_muteBtn, &QPushButton::clicked, this, [this]() {
        m_isMuted = !m_isMuted;
        m_muteBtn->setText(m_isMuted ? "🔇" : "🔊");
    });
    mainLayout->addWidget(m_muteBtn);

    m_volumeSlider = new QSlider(Qt::Horizontal, this);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(80);
    m_volumeSlider->setMaximumWidth(70);
    connect(m_volumeSlider, &QSlider::valueChanged, this, &BottomMediaDock::onVolumeChanged);
    mainLayout->addWidget(m_volumeSlider);

    // Fullscreen
    m_fullscreenBtn = new QPushButton("⛶ Fullscreen", this);
    connect(m_fullscreenBtn, &QPushButton::clicked, this, &BottomMediaDock::fullscreenRequested);
    mainLayout->addWidget(m_fullscreenBtn);
}

QString BottomMediaDock::formatTime(float seconds) const {
    int totalSec = static_cast<int>(seconds);
    int mins = totalSec / 60;
    int secs = totalSec % 60;
    return QString("%1:%2").arg(mins, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0'));
}

void BottomMediaDock::loadMedia(const QString& title, float durationSec) {
    m_trackTitleLabel->setText(title);
    m_durationSec = std::max(1.0f, durationSec);
    m_currentTimeSec = 0.0f;
    m_scrubberSlider->setValue(0);
    m_waveform->setProgress(0.0f);
    m_timeLabel->setText(formatTime(0.0f) + " / " + formatTime(m_durationSec));
}

void BottomMediaDock::play() {
    m_isPlaying = true;
    m_playPauseBtn->setText("⏸ Pause");
    m_playbackTimer.start();
    emit playbackStateChanged(true);
}

void BottomMediaDock::pause() {
    m_isPlaying = false;
    m_playPauseBtn->setText("▶ Play");
    m_playbackTimer.stop();
    emit playbackStateChanged(false);
}

void BottomMediaDock::stop() {
    pause();
    m_currentTimeSec = 0.0f;
    m_scrubberSlider->setValue(0);
    m_waveform->setProgress(0.0f);
    m_timeLabel->setText(formatTime(0.0f) + " / " + formatTime(m_durationSec));
}

void BottomMediaDock::onPlayPauseClicked() {
    if (m_isPlaying) {
        pause();
    } else {
        play();
    }
}

void BottomMediaDock::onScrubberChanged(int value) {
    float frac = static_cast<float>(value) / 1000.0f;
    m_currentTimeSec = frac * m_durationSec;
    m_waveform->setProgress(frac);
    m_timeLabel->setText(formatTime(m_currentTimeSec) + " / " + formatTime(m_durationSec));
}

void BottomMediaDock::onVolumeChanged(int value) {
    m_volume = value;
    if (m_volume == 0) {
        m_muteBtn->setText("🔇");
    } else {
        m_muteBtn->setText("🔊");
        m_isMuted = false;
    }
}

void BottomMediaDock::onTimerTick() {
    m_currentTimeSec += 0.1f;
    if (m_currentTimeSec >= m_durationSec) {
        if (m_isLooping) {
            m_currentTimeSec = 0.0f;
        } else {
            m_currentTimeSec = m_durationSec;
            pause();
        }
    }

    float frac = m_currentTimeSec / m_durationSec;
    m_scrubberSlider->blockSignals(true);
    m_scrubberSlider->setValue(static_cast<int>(frac * 1000.0f));
    m_scrubberSlider->blockSignals(false);

    m_waveform->setProgress(frac);
    m_timeLabel->setText(formatTime(m_currentTimeSec) + " / " + formatTime(m_durationSec));
}

} // namespace UI
