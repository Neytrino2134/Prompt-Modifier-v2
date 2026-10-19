#include "BottomMediaDock.h"
#include "UiDesign.h"
#include "Localization.h"
#include "services/MediaPlayback.h"
#include <QVBoxLayout>
#include <QSignalBlocker>
#include <QFileInfo>
#include <QMouseEvent>
#include <algorithm>
namespace UI {
BottomMediaDock::BottomMediaDock(QWidget* parent):ToolPanelSurface(parent,12) {
    setObjectName("mediaDockContainer");setFixedHeight(100);setMinimumWidth(380);setStyleSheet(Design::content());
    auto* root=new QVBoxLayout(this);root->setContentsMargins(12,8,12,8);root->setSpacing(4);auto* heading=new QHBoxLayout;title=new QLabel(this);heading->addWidget(title,1);
    title->setCursor(Qt::SizeAllCursor);title->installEventFilter(this);
    auto button=[&](QHBoxLayout* row,IconType icon,const QString& tip,auto run){auto* b=new QPushButton(this);b->setProperty("designIconOnly",true);Design::iconButton(b,icon,28);b->setToolTip(tip);b->setAccessibleName(tip);row->addWidget(b);connect(b,&QPushButton::clicked,this,run);return b;};
    button(heading,IconType::WinClose,"Hide media controls",[this]{hide();});root->addLayout(heading);
    auto* seekRow=new QHBoxLayout;seekSlider=new QSlider(Qt::Horizontal,this);seekSlider->setRange(0,10000);seekRow->addWidget(seekSlider,1);time=new QLabel(this);seekRow->addWidget(time);root->addLayout(seekRow);
    auto* row=new QHBoxLayout;auto& player=Services::MediaPlayback::instance();
    button(row,IconType::MediaPrevious,"Previous media",[&player]{player.next(-1);});playButton=button(row,IconType::MediaPlay,"Play / Pause",[&player]{player.toggle();});button(row,IconType::MediaNext,"Next media",[&player]{player.next();});button(row,IconType::MediaStop,"Stop",[&player]{player.stop();});
    loopButton=button(row,IconType::ReloadArrow,"Loop playback",[&player]{player.loop(!player.looping());});loopButton->setCheckable(true);
    muteButton=button(row,IconType::MediaVolume,"Mute / Unmute",[&player]{player.mute();});muteButton->setCheckable(true);
    volumeSlider=new QSlider(Qt::Horizontal,this);volumeSlider->setRange(0,100);volumeSlider->setMaximumWidth(90);row->addWidget(volumeSlider,1);
    button(row,IconType::FullscreenBox,"Fullscreen",[this,&player]{player.fullscreen(this);emit fullscreenRequested();});root->addLayout(row);
    connect(seekSlider,&QSlider::sliderMoved,this,[&player](int value){player.seek(player.duration()*value/10000);});connect(volumeSlider,&QSlider::valueChanged,this,[&player](int value){player.volume(value);});
    connect(&player,&Services::MediaPlayback::changed,this,&BottomMediaDock::refresh);refresh();
}
void BottomMediaDock::reposition(){
    if(!parentWidget())return;
    resize(std::min(460,parentWidget()->width()),height());
    if(!positioned){move(parentWidget()->width()-width()-16,parentWidget()->height()-height()-106);positioned=true;}
    move(std::clamp(x(),0,std::max(0,parentWidget()->width()-width())),std::clamp(y(),0,std::max(0,parentWidget()->height()-height())));
}
bool BottomMediaDock::eventFilter(QObject* watched,QEvent* event){
    if(watched==title){
        if(event->type()==QEvent::MouseButtonPress){auto* mouse=static_cast<QMouseEvent*>(event);if(mouse->button()==Qt::LeftButton){dragging=true;dragOffset=mouse->globalPosition().toPoint()-mapToGlobal(QPoint());raise();return true;}}
        if(event->type()==QEvent::MouseMove&&dragging){auto* mouse=static_cast<QMouseEvent*>(event);move(parentWidget()->mapFromGlobal(mouse->globalPosition().toPoint()-dragOffset));positioned=true;reposition();return true;}
        if(event->type()==QEvent::MouseButtonRelease&&dragging){dragging=false;return true;}
    }
    return ToolPanelSurface::eventFilter(watched,event);
}
void BottomMediaDock::refresh(){auto& p=Services::MediaPlayback::instance();title->setText(p.path().isEmpty()?I18n::text("No media selected"):QString("%1 / %2  ·  %3").arg(p.index()+1).arg(p.files().size()).arg(QFileInfo(p.path()).fileName()));title->setToolTip(p.information());auto format=[](qint64 ms){return QString("%1:%2").arg(ms/60000,2,10,QChar('0')).arg(ms/1000%60,2,10,QChar('0'));};time->setText(format(p.position())+" / "+format(p.duration()));{QSignalBlocker block(seekSlider);if(!seekSlider->isSliderDown())seekSlider->setValue(p.duration()?int(p.position()*10000/p.duration()):0);}{QSignalBlocker block(volumeSlider);volumeSlider->setValue(p.volume());}playButton->setIcon(VectorIcons::get(p.playing()?IconType::MediaPause:IconType::MediaPlay));loopButton->setChecked(p.looping());muteButton->setChecked(p.muted());emit playbackStateChanged(p.playing());if(lastPath!=p.path()){lastPath=p.path();if(!lastPath.isEmpty()){show();emit mediaLoaded();}}}
void BottomMediaDock::play(){auto& p=Services::MediaPlayback::instance();if(!p.playing())p.toggle();}void BottomMediaDock::pause(){auto& p=Services::MediaPlayback::instance();if(p.playing())p.toggle();}void BottomMediaDock::stop(){Services::MediaPlayback::instance().stop();}void BottomMediaDock::loadMedia(const QString& path,float){Services::MediaPlayback::instance().load("dock",{path});}
}
