#include "CanvasWidgetSupport.h"
#include "MediaViewerLayout.h"
#include "services/MediaPlayback.h"
#include "services/MediaFiles.h"
#include "services/DataReaderPayload.h"
#include <QSettings>
namespace UI {
void CanvasWidget::appendMediaFiles(const std::shared_ptr<Canvas::NodeEntity>& node,const QStringList& files) {
    auto paths=Services::MediaFiles::local(*node);for(const auto& file:files)if(!paths.contains(file))paths<<file;
    Services::MediaFiles::save(*node,paths);m_readerProjectionDirty=true;m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
}
void CanvasWidget::refreshMediaViewers() {
    auto& player=Services::MediaPlayback::instance();
    for(const auto& [id,entity]:m_scene.getAllEntities())if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);node&&(node->getKind()==Canvas::NodeKind::MediaViewer||node->getKind()==Canvas::NodeKind::DataReader)) {
        if(!node->isCollapsed()&&(node->getKind()==Canvas::NodeKind::MediaViewer||node->getProperty("reader_view","0")=="3"||!Core::Text::DataReaderNodeState::fromNode(*node).mediaFiles.empty())){auto bounds=node->getBounds();if(bounds.width<560||bounds.height<600){bounds.width=std::max(bounds.width,560.f);bounds.height=std::max(bounds.height,600.f);m_scene.updateEntityBounds(id,bounds);}}
        if(!node->findPort("out_video"))node->addOutputPort("out_video","Video",Canvas::PortDataType::Video);
        if(!node->findPort("out_audio"))node->addOutputPort("out_audio","Audio",Canvas::PortDataType::Audio);
        if(node->getKind()==Canvas::NodeKind::MediaViewer) {
            if(!node->findPort("in_video"))node->addInputPort("in_video","Video",Canvas::PortDataType::Video);
            if(!node->findPort("in_audio"))node->addInputPort("in_audio","Audio",Canvas::PortDataType::Audio);
            if(auto* p=node->findPort("in_media"))p->dataType=Canvas::PortDataType::Any;if(auto* p=node->findPort("out_media"))p->dataType=Canvas::PortDataType::Any;
            QStringList paths;for(const auto& path:Services::DataReaderPayload::connected(m_scene,id).mediaFiles)paths<<QString::fromStdString(path);
            const auto json=QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact).toStdString();
            if(node->getProperty("media_live_files","[]")!=json){node->setProperty("media_live_files",json);m_imageRenderer->getNodeUiRenderer().invalidateNode(id);}
        }
        if(player.owner()==m_documentId+":"+QString::number(id))player.load(player.owner(),Services::MediaFiles::paths(*node),player.index(),false);
        const std::string active=player.owner()==m_documentId+":"+QString::number(id)?"1":"0";if(node->getProperty("media_active","0")!=active){node->setProperty("media_active",active);m_imageRenderer->getNodeUiRenderer().invalidateNode(id);}node->updatePortLayout();
    }
}
void CanvasWidget::handleMediaViewerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node,float x,float y) {
    const Canvas::MediaViewerLayout layout(*node);const int action=layout.hit({x,y});if(action<0)return;
    auto& player=Services::MediaPlayback::instance();auto files=Services::MediaFiles::paths(*node);
    int index=files.isEmpty()?0:std::clamp(QString::fromStdString(node->getProperty("media_index","0")).toInt(),0,int(files.size())-1);
    if(action==0){const auto added=QFileDialog::getOpenFileNames(this,I18n::text("Add media files"),Services::StoragePaths::directory(Services::StoragePaths::Category::Images),Services::MediaFiles::filter());if(!added.isEmpty())appendMediaFiles(node,added);return;}
    if(action==1){Services::MediaFiles::save(*node,{});m_readerProjectionDirty=true;}
    else if(action==8){node->setProperty("media_send_all",node->getProperty("media_send_all","1")=="1"?"0":"1");m_readerProjectionDirty=true;}
    else if(action==10||action==11){for(int i=0;i<files.size();++i)if(Services::MediaFiles::audio(files[i])==(action==11)){index=i;break;}player.load(m_documentId+":"+QString::number(node->getId()),files,index,false);}
    else if(action==12){auto local=Services::MediaFiles::local(*node);if(index<local.size()){local.removeAt(index);Services::MediaFiles::save(*node,local);m_readerProjectionDirty=true;}}
    else {
        if(files.isEmpty())return;
        const auto owner=m_documentId+":"+QString::number(node->getId());if(player.owner()!=owner)player.load(owner,files,index,false);
        if(action>=100){const int selected=player.index()/3*3+action-100;if(selected<files.size())player.load(owner,files,selected,false);}
        else if(action==2)player.toggle();else if(action==3)player.next(-1);else if(action==4)player.next();else if(action==5)player.stop();else if(action==6)player.mute();else if(action==7)player.loop(!player.looping());else if(action==9)player.fullscreen(this);
        else if(action==20||action==21){if(action==20)player.seek(qint64(std::clamp((x-layout.seek().left())/layout.seek().width(),0.,1.)*player.duration()));else player.volume(int(std::clamp((x-layout.volume().left())/layout.volume().width(),0.,1.)*100));setProperty("mediaSliderNode",QVariant::fromValue<qulonglong>(node->getId()));setProperty("mediaSliderControl",action);}
    }
    if(player.owner()==m_documentId+":"+QString::number(node->getId()))node->setProperty("media_index",std::to_string(player.index()));
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
}
}
