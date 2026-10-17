#include "NodePaintPrimitives.h"
#include "NodePainters.h"
#include "canvas/MediaViewerLayout.h"
#include "services/MediaFiles.h"
#include "services/MediaPlayback.h"
#include "app/VectorIcons.h"
#include "app/Localization.h"
#include <QSvgRenderer>
namespace Rendering::Nodes {
static QString mediaTime(qint64 ms){const auto seconds=ms/1000;return QString("%1:%2").arg(seconds/60,2,10,QChar('0')).arg(seconds%60,2,10,QChar('0'));}
void paintMediaViewer(const NodePaintContext& context) {
    auto& p=context.painter;const auto& node=context.node;const Canvas::MediaViewerLayout l(node);const auto files=Services::MediaFiles::paths(node);auto& player=Services::MediaPlayback::instance();
    const bool active=player.owner().endsWith(":"+QString::number(node.getId()))&&node.getProperty("media_active","0")=="1";
    const int index=files.isEmpty()?0:std::clamp(active?player.index():QString::fromStdString(node.getProperty("media_index","0")).toInt(),0,int(files.size())-1);
    const auto path=files.value(index);const bool audio=Services::MediaFiles::audio(path);const int hover=QString::fromStdString(node.getProperty("media_hover","-1")).toInt();
    auto box=[&](QRectF r,bool selected=false,int id=-1){p.setPen(QPen(UI::Theme::color(43,64,81),1));p.setBrush(UI::Theme::color(selected?QColor(0,111,156):(id>=0&&hover==id)?QColor(29,77,101):QColor(18,29,43)));p.drawRoundedRect(r,7,7);};
    auto text=[&](QRectF r,QString text){p.setPen(UI::Theme::color(204,224,244));p.setFont(makeNodeFont(8));p.drawText(r,Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text(text));};
    auto icon=[&](QRectF r,UI::IconType type){auto svg=UI::VectorIcons::getSvgTemplate(type);svg.replace("COLOR",UI::Theme::primary().name());QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,QRectF(r.center()-QPointF(8,8),QSizeF(16,16)));};
    box(l.button(10),!audio,10);box(l.button(11),audio,11);text(l.button(10).adjusted(12,0,-4,0),"Video");text(l.button(11).adjusted(12,0,-4,0),"Audio");
    box(l.preview());
    if(active&&!audio&&!player.frame().isNull()) {const auto size=player.frame().size().scaled(l.preview().size().toSize(),Qt::KeepAspectRatio);p.drawImage(QRectF(l.preview().center()-QPointF(size.width()/2.,size.height()/2.),size),player.frame());}
    else if(audio) {
        text(l.preview().adjusted(18,12,-12,-12),QFileInfo(path).fileName());const auto wave=active?player.waveform():QVector<float>{};
        const auto r=l.preview().adjusted(16,48,-16,-28);p.setPen(Qt::NoPen);p.setBrush(UI::Theme::primary());
        if(wave.isEmpty()){p.fillRect(QRectF(r.left(),r.center().y(),r.width(),1),UI::Theme::color(72,103,135));text(r.adjusted(0,8,0,0),"Play audio to view its waveform");}
        else for(int i=0;i<wave.size();++i){const double h=std::max(2.,wave[i]*r.height());p.drawRoundedRect(QRectF(r.left()+i*r.width()/wave.size(),r.center().y()-h/2,std::max(1.,r.width()/wave.size()-2),h),1,1);}
    } else {icon(QRectF(l.preview().center()-QPointF(20,34),QSizeF(40,40)),UI::IconType::MediaPlay);text(QRectF(l.preview().left()+14,l.preview().center().y()+16,l.preview().width()-28,26),path.isEmpty()?"Add audio or video files":QFileInfo(path).fileName());}
    const UI::IconType types[]={UI::IconType::Folder,UI::IconType::TrashCan,active&&player.playing()?UI::IconType::MediaPause:UI::IconType::MediaPlay,UI::IconType::MediaPrevious,UI::IconType::MediaNext,UI::IconType::MediaStop,UI::IconType::MediaVolume,UI::IconType::ReloadArrow,UI::IconType::Stack,UI::IconType::FullscreenBox,UI::IconType::FilmReel,UI::IconType::Document,UI::IconType::Minus};
    for(int id:{0,1,2,3,4,5,6,7,8,9,12}){box(l.button(id),(id==7&&active&&player.looping())||(id==8&&node.getProperty("media_send_all","1")=="1"),id);icon(l.button(id),types[id]);}
    const auto track=l.seek().adjusted(0,9,0,-9);p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(45,62,83));p.drawRoundedRect(track,3,3);
    const double progress=active&&player.duration()?double(player.position())/player.duration():0;p.setBrush(UI::Theme::primary());p.drawRoundedRect(QRectF(track.x(),track.y(),track.width()*progress,track.height()),3,3);
    text(QRectF(12,l.seek().y(),50,24),mediaTime(active?player.position():0));text(QRectF(l.width-58,l.seek().y(),50,24),mediaTime(active?player.duration():0));
    const auto vol=l.volume().adjusted(0,8,0,-8);p.setBrush(UI::Theme::color(45,62,83));p.drawRoundedRect(vol,3,3);p.setBrush(UI::Theme::primary());p.drawRoundedRect(QRectF(vol.x(),vol.y(),vol.width()*(active?player.volume():80)/100.,vol.height()),3,3);
    p.setPen(UI::Theme::color(170,197,221));p.setFont(makeNodeFont(7));p.drawText(l.information(),Qt::AlignVCenter|Qt::TextWordWrap,active&&!player.error().isEmpty()?player.error():active?player.information():QString("%1 files · %2").arg(files.size()).arg(QFileInfo(path).suffix().toUpper()));
    const int first=index/3*3;for(int row=0;row<3&&first+row<files.size();++row){const int i=first+row;box(l.item(row),i==index,100+row);text(l.item(row).adjusted(10,0,-8,0),QString("%1  %2").arg(i+1).arg(QFileInfo(files[i]).fileName()));}
}
}
