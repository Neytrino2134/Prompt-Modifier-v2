#pragma once
#include <QObject>
#include <QImage>
#include <QStringList>
#include <QVector>
#include <memory>
class QMediaPlayer;class QVideoSink;class QWidget;
namespace Services {
class MediaPlayback final:public QObject {
    Q_OBJECT
public:
    static MediaPlayback& instance();
    void load(QString owner,QStringList files,int selected=0,bool autoplay=false);
    void toggle();void stop();void next(int delta=1);void seek(qint64 ms);void volume(int value);void mute();void loop(bool on);
    void fullscreen(QWidget* parent);
    QString owner()const;QString path()const;QStringList files()const;int index()const;
    bool playing()const;bool muted()const;bool looping()const;int volume()const;
    qint64 position()const;qint64 duration()const;QString information()const;QString error()const;
    const QImage& frame()const;const QVector<float>& waveform()const;
signals:
    void changed();void frameReady();
private:
    MediaPlayback();~MediaPlayback()override;
    struct State;std::unique_ptr<State> s;
};
}
