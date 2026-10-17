#include "MediaPlayback.h"
#include "MediaFiles.h"
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QAudioBufferOutput>
#include <QAudioBuffer>
#include <QVideoSink>
#include <QVideoWidget>
#include <QVideoFrame>
#include <QMediaMetaData>
#include <QMediaFormat>
#include <QElapsedTimer>
#include <QDialog>
#include <QVBoxLayout>
#include <QApplication>
#include <cmath>
namespace Services {
struct MediaPlayback::State {
    QMediaPlayer player;QAudioOutput audio;QVideoSink sink;QAudioBufferOutput buffers;
    QString owner;QStringList files;int index=0;bool looping=false;QImage frame;QVector<float> wave;
    QElapsedTimer videoGate,audioGate;QSize size;int sampleRate=0,channels=0;
};
MediaPlayback& MediaPlayback::instance(){static auto* instance=new MediaPlayback;return *instance;}
MediaPlayback::MediaPlayback():QObject(qApp),s(std::make_unique<State>()) {
    s->audio.setVolume(.8);s->player.setAudioOutput(&s->audio);s->player.setVideoSink(&s->sink);s->player.setAudioBufferOutput(&s->buffers);
    s->videoGate.start();s->audioGate.start();
    connect(&s->player,&QMediaPlayer::positionChanged,this,[this]{emit changed();});
    connect(&s->player,&QMediaPlayer::durationChanged,this,[this]{emit changed();});
    connect(&s->player,&QMediaPlayer::playbackStateChanged,this,[this]{emit changed();});
    connect(&s->player,&QMediaPlayer::metaDataChanged,this,[this]{emit changed();});
    connect(&s->player,&QMediaPlayer::errorOccurred,this,[this]{emit changed();});
    connect(&s->player,&QMediaPlayer::mediaStatusChanged,this,[this](QMediaPlayer::MediaStatus status){
        if(status==QMediaPlayer::EndOfMedia){if(s->looping){s->player.setPosition(0);s->player.play();}else if(s->index+1<s->files.size())next();}emit changed();
    });
    connect(&s->sink,&QVideoSink::videoFrameChanged,this,[this](const QVideoFrame& video){
        if(!video.isValid()||s->videoGate.elapsed()<33)return;s->videoGate.restart();s->size=video.size();
        const auto original=video.toImage();s->frame=original.width()>1280?original.scaled(1280,720,Qt::KeepAspectRatio,Qt::FastTransformation):original;emit frameReady();
    });
    connect(&s->buffers,&QAudioBufferOutput::audioBufferReceived,this,[this](const QAudioBuffer& buffer){
        if(!buffer.isValid()||s->audioGate.elapsed()<50)return;s->audioGate.restart();
        s->wave.fill(0,64);const auto format=buffer.format();s->sampleRate=format.sampleRate();s->channels=format.channelCount();const int count=buffer.sampleCount();
        for(int i=0;i<count;++i){float sample=0;
            switch(format.sampleFormat()){
                case QAudioFormat::Float:sample=std::abs(buffer.constData<float>()[i]);break;
                case QAudioFormat::Int16:sample=std::abs(float(buffer.constData<qint16>()[i])/32768.f);break;
                case QAudioFormat::Int32:sample=std::abs(float(buffer.constData<qint32>()[i])/2147483648.f);break;
                case QAudioFormat::UInt8:sample=std::abs((int(buffer.constData<quint8>()[i])-128)/128.f);break;
                default:break;
            }
            const int bin=std::min(63,i*64/std::max(1,count));s->wave[bin]=std::max(s->wave[bin],sample);
        }emit frameReady();
    });
}
MediaPlayback::~MediaPlayback()=default;
void MediaPlayback::load(QString owner,QStringList files,int selected,bool autoplay){
    if(files.isEmpty()){if(owner==s->owner){s->player.stop();s->player.setSource({});s->files.clear();s->frame={};s->wave.clear();emit changed();}return;}
    selected=std::clamp(selected,0,int(files.size())-1);
    if(owner==s->owner&&files==s->files&&selected==s->index){if(autoplay)s->player.play();return;}
    s->player.stop();s->owner=owner;s->files=files;s->index=selected;s->frame={};s->wave.clear();s->size={};
    const QUrl url(files[selected]);s->player.setSource(url.scheme()=="http"||url.scheme()=="https"?url:QUrl::fromLocalFile(files[selected]));
    if(autoplay)s->player.play();emit changed();
}
void MediaPlayback::toggle(){if(playing())s->player.pause();else if(!s->files.isEmpty())s->player.play();}
void MediaPlayback::stop(){s->player.stop();emit changed();}
void MediaPlayback::next(int delta){if(s->files.isEmpty())return;const int target=(s->index+delta+int(s->files.size()))%int(s->files.size());load(s->owner,s->files,target,true);}
void MediaPlayback::seek(qint64 ms){s->player.setPosition(std::clamp(ms,qint64(0),duration()));}
void MediaPlayback::volume(int value){s->audio.setVolume(std::clamp(value,0,100)/100.f);emit changed();}
void MediaPlayback::mute(){s->audio.setMuted(!s->audio.isMuted());emit changed();}
void MediaPlayback::loop(bool on){s->looping=on;emit changed();}
QString MediaPlayback::owner()const{return s->owner;}QString MediaPlayback::path()const{return s->files.value(s->index);}QStringList MediaPlayback::files()const{return s->files;}int MediaPlayback::index()const{return s->index;}
bool MediaPlayback::playing()const{return s->player.playbackState()==QMediaPlayer::PlayingState;}bool MediaPlayback::muted()const{return s->audio.isMuted();}bool MediaPlayback::looping()const{return s->looping;}int MediaPlayback::volume()const{return qRound(s->audio.volume()*100);}
qint64 MediaPlayback::position()const{return s->player.position();}qint64 MediaPlayback::duration()const{return s->player.duration();}QString MediaPlayback::error()const{return s->player.errorString();}
const QImage& MediaPlayback::frame()const{return s->frame;}const QVector<float>& MediaPlayback::waveform()const{return s->wave;}
QString MediaPlayback::information()const {
    const auto meta=s->player.metaData();const auto resolution=meta.value(QMediaMetaData::Resolution).toSize();
    QStringList info;info<<QFileInfo(path()).suffix().toUpper()<<QString("%1 MB").arg(QFileInfo(path()).size()/1048576.,0,'f',1);
    if(resolution.isValid())info<<QString("%1 × %2").arg(resolution.width()).arg(resolution.height());
    const auto fps=meta.value(QMediaMetaData::VideoFrameRate).toDouble();if(fps>0)info<<QString("%1 FPS").arg(fps,0,'f',1);
    const auto rate=meta.value(QMediaMetaData::AudioBitRate).toInt();if(rate>0)info<<QString("%1 kbps").arg(rate/1000);
    const auto vc=QMediaFormat::videoCodecDescription(meta.value(QMediaMetaData::VideoCodec).value<QMediaFormat::VideoCodec>());if(meta.value(QMediaMetaData::VideoCodec).isValid()&&!vc.isEmpty())info<<vc;
    const auto ac=QMediaFormat::audioCodecDescription(meta.value(QMediaMetaData::AudioCodec).value<QMediaFormat::AudioCodec>());if(meta.value(QMediaMetaData::AudioCodec).isValid()&&!ac.isEmpty())info<<ac;
    const auto videoRate=meta.value(QMediaMetaData::VideoBitRate).toInt();if(videoRate>0)info<<QString("%1 Mbps").arg(videoRate/1000000.,0,'f',1);
    if(s->sampleRate>0)info<<QString("%1 kHz · %2 ch").arg(s->sampleRate/1000.,0,'f',1).arg(s->channels);
    return info.join(" · ");
}
void MediaPlayback::fullscreen(QWidget* parent){
    if(s->files.isEmpty()||MediaFiles::audio(path()))return;
    auto* dialog=new QDialog(parent,Qt::Window);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle(QFileInfo(path()).fileName());
    auto* layout=new QVBoxLayout(dialog);layout->setContentsMargins(0,0,0,0);auto* video=new QVideoWidget(dialog);layout->addWidget(video);
    s->player.setVideoOutput(video);connect(dialog,&QDialog::finished,this,[this]{s->player.setVideoSink(&s->sink);});dialog->showFullScreen();
}
}
