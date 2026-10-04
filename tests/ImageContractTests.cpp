#include "services/BatchImageService.h"
#include "serialization/SceneSerializer.h"
#include "canvas/NodeFactory.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <iostream>
#include <stdexcept>
static void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir; QImage image(16,12,QImage::Format_RGB32);image.fill(Qt::white);
        const auto path=dir.path()+"/image.png";check(image.save(path),"fixture write failed");
        Services::ImageRequest r;r.prompt="Replace selected area";r.images<<path;r.maskPath=path;
        QString error;auto payload=Services::GeminiClient::buildImagePayload(r,&error);
        check(error.isEmpty(),"valid editor rejected");
        auto parts=payload["contents"].toArray()[0].toObject()["parts"].toArray();
        check(parts.size()==4 && parts[1].toObject().contains("text"),"mask has no distinct role instruction");
        check(!payload["generationConfig"].toObject()["imageConfig"].toObject().contains("imageSize"),"Flash 2.5 received unsupported resolution");
        r.model="gemini-3-pro-image-preview";r.resolution="4K";
        payload=Services::GeminiClient::buildImagePayload(r,&error);
        check(payload["generationConfig"].toObject()["imageConfig"].toObject()["imageSize"].toString()=="4K","Pro resolution lost");
        Services::BatchImageItem a;a.key="frame-0";a.request=r;Services::BatchImageItem b=a;b.key="frame-1";b.frame=1;
        auto batch=Services::BatchImageService::buildPayload({a,b},"Fixture",&error);
        check(error.isEmpty() && batch["batch"].toObject()["input_config"].toObject()["requests"].toObject()["requests"].toArray().size()==2,"batch request contract failed");
        Services::BatchImageService::buildPayload({a,a},"Duplicate",&error);check(!error.isEmpty(),"duplicate batch keys accepted");
        r.images<<dir.path()+"/missing.png";Services::GeminiClient::buildImagePayload(r,&error);check(!error.isEmpty(),"missing image silently omitted");
        Canvas::CanvasScene scene;Canvas::CanvasCamera camera;
        auto node=Canvas::NodeFactory::createImageEditorNode(900,10,20);
        node->setEditorInputImages({path.toStdString()});node->setEditorOutputImages({"one.png","two.png"});node->setBounds({10,20,1250,810});
        node->setPinned(true);node->setBatchApiMode(true);node->setAutoDownload(true);node->setProperty("active_task_ids","transient");
        node->setProperty("generation_token","stable-origin");scene.addEntity(node);
        check(scene.generateId()>900,"loaded ID collides with new node");
        auto lifetime=scene.lifetime();
        auto data=Serialization::SceneSerializer::serializeToByteArray(scene,camera);
        Canvas::CanvasScene loaded;Canvas::CanvasCamera loadedCamera;
        check(Serialization::SceneSerializer::deserializeFromByteArray(data,loaded,loadedCamera),"scene load failed");
        auto restored=std::dynamic_pointer_cast<Canvas::NodeEntity>(loaded.getEntity(900));
        check(restored && restored->getEditorOutputImages().size()==2 && restored->getEditorInputImages().size()==1,"editor assets lost");
        check(restored->getBounds().width==1250 && restored->isPinned() && restored->isBatchApiMode() && restored->isAutoDownload(),"editor flags or size lost");
        check(restored->getProperty("active_task_ids","").empty() && restored->getProperty("generation_token","")=="stable-origin","transient tasks persisted or origin lost");
        scene.clear();check(lifetime.expired(),"clear did not invalidate old graph execution");
        const auto saved=Serialization::SceneSerializer::serializeToByteArray(loaded,loadedCamera);
        check(!Serialization::SceneSerializer::deserializeFromByteArray("{\"version\":3}",loaded,loadedCamera),"invalid canvas accepted");
        check(saved==Serialization::SceneSerializer::serializeToByteArray(loaded,loadedCamera),"invalid canvas erased current data");
        const auto version=restored->getVersion();restored->setContentText("cache changed");
        check(restored->getVersion()>version,"data setter failed to invalidate rendered texture");
        const auto stable=restored->getVersion();restored->setContentText("cache changed");check(restored->getVersion()==stable,"unchanged data invalidated texture");
        std::cout<<"PASS: mask/reference distinction, model config, Batch payload/key validation, missing assets, editor round trip, IDs, scene lifetime\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
