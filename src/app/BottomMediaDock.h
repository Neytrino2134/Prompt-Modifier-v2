#pragma once
#include "ToolPanelSurface.h"
#include <QPushButton>
#include <QSlider>
#include <QLabel>
namespace UI {
class BottomMediaDock final:public ToolPanelSurface {
    Q_OBJECT
public:
    explicit BottomMediaDock(QWidget* parent=nullptr);
    void play();void pause();void stop();void loadMedia(const QString& path,float duration=0);
    void reposition();
protected:
    bool eventFilter(QObject* watched,QEvent* event) override;
signals:
    void playbackStateChanged(bool playing);void fullscreenRequested();void mediaLoaded();
private:
    QPoint dragOffset;bool dragging{false},positioned{false};
    void refresh();QPushButton *playButton{},*loopButton{},*muteButton{};QSlider *seekSlider{},*volumeSlider{};QLabel *title{},*time{};QString lastPath;
};
}
