#pragma once
#include "GlassSurfaceEffect.h"
#include <QPushButton>
#include <QSlider>
#include <QLabel>
namespace UI {
class BottomMediaDock final:public GlassPanel {
    Q_OBJECT
public:
    explicit BottomMediaDock(QWidget* parent=nullptr);
    void play();void pause();void stop();void loadMedia(const QString& path,float duration=0);
signals:
    void playbackStateChanged(bool playing);void fullscreenRequested();void mediaLoaded();
private:
    void refresh();QPushButton *playButton{},*loopButton{},*muteButton{};QSlider *seekSlider{},*volumeSlider{};QLabel *title{},*time{};QString lastPath;
};
}
