#pragma once

#include <QWidget>
#include <QPushButton>
#include <QSlider>
#include <QLabel>
#include <QHBoxLayout>
#include <QTimer>

namespace UI {

class WaveformWidget : public QWidget {
    Q_OBJECT
public:
    explicit WaveformWidget(QWidget* parent = nullptr);

    void setProgress(float progress); // 0.0f to 1.0f

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    float m_progress{0.0f};
    std::vector<float> m_amplitudes;
};

class BottomMediaDock : public QWidget {
    Q_OBJECT
public:
    explicit BottomMediaDock(QWidget* parent = nullptr);

    void loadMedia(const QString& title, float durationSec);
    void play();
    void pause();
    void stop();

signals:
    void playbackStateChanged(bool isPlaying);
    void fullscreenRequested();

private slots:
    void onPlayPauseClicked();
    void onScrubberChanged(int value);
    void onVolumeChanged(int value);
    void onTimerTick();

private:
    void setupUI();
    QString formatTime(float seconds) const;

    QPushButton* m_playPauseBtn{nullptr};
    QPushButton* m_rewindBtn{nullptr};
    QPushButton* m_forwardBtn{nullptr};
    QPushButton* m_loopBtn{nullptr};
    QPushButton* m_muteBtn{nullptr};
    QPushButton* m_fullscreenBtn{nullptr};
    QPushButton* m_collapseBtn{nullptr};

    QSlider* m_scrubberSlider{nullptr};
    QSlider* m_volumeSlider{nullptr};
    QLabel* m_trackTitleLabel{nullptr};
    QLabel* m_timeLabel{nullptr};
    WaveformWidget* m_waveform{nullptr};

    QTimer m_playbackTimer;
    bool m_isPlaying{false};
    bool m_isLooping{false};
    bool m_isMuted{false};
    float m_currentTimeSec{0.0f};
    float m_durationSec{30.0f};
    int m_volume{80};
};

} // namespace UI
