#include "services/BatchImageService.h"
#include "services/ImageEditorPlan.h"
#include "services/ImageProcessing.h"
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
        node->setEditorInputImages({path.toStdString()});node->setEditorInputImagesB({path.toStdString()});node->setEditorOutputImages({"one.png","two.png"});node->setBounds({10,20,1250,810});
        node->setPinned(true);node->setBatchApiMode(true);node->setAutoDownload(true);node->setProperty("active_task_ids","transient");
        node->setProperty("generation_token","stable-origin");scene.addEntity(node);
        check(scene.generateId()>900,"loaded ID collides with new node");
        auto lifetime=scene.lifetime();
        auto data=Serialization::SceneSerializer::serializeToByteArray(scene,camera);
        Canvas::CanvasScene loaded;Canvas::CanvasCamera loadedCamera;
        check(Serialization::SceneSerializer::deserializeFromByteArray(data,loaded,loadedCamera),"scene load failed");
        auto restored=std::dynamic_pointer_cast<Canvas::NodeEntity>(loaded.getEntity(900));
        check(restored && restored->getEditorOutputImages().size()==2 && restored->getEditorInputImages().size()==1,"editor assets lost");
        check(restored->getEditorInputImagesB().size()==1,"source B references lost");
        check(restored->getBounds().width==1250 && restored->isPinned() && restored->isBatchApiMode() && restored->isAutoDownload(),"editor flags or size lost");
        check(restored->getProperty("active_task_ids","").empty() && restored->getProperty("generation_token","")=="stable-origin","transient tasks persisted or origin lost");
        auto editor=Canvas::NodeFactory::createImageEditorNode(1,0,0);
        editor->setContentText("Base");editor->setSequenceMode(true);editor->setSequenceFrameCount(3);editor->setEditorRangeEnd(3);
        editor->setEditorInputImages({"first","second","third"});editor->setEditorInputChecked(1,false);
        auto plan=Services::ImageEditorPlan::build(*editor,{},"test");
        check(plan.error.isEmpty() && plan.frames.size()==2 && plan.frames[1].index==2 && plan.frames[1].request.images.first()=="third","unchecked inputs compacted frame indices");
        editor->setSequentialCombinationMode(true);editor->setEditorInputImagesB({"reference"});
        plan=Services::ImageEditorPlan::build(*editor,{},"test");check(plan.frames.first().request.images==QStringList({"first","reference"}),"B combination lost");
        editor->setSequentialEditingWithPrompts(true);editor->setSequentialPromptMode(true);
        editor->setProperty("editor_frame_prompts",R"({"0":"Local"})");
        Services::EditorInputs inputs;Services::ImageEditorPlan::addPromptInput(inputs,R"({"sourcePrompts":[{"frameNumber":1,"prompt":"Source"}],"modifiedPrompts":[{"frameNumber":1,"prompt":"Modified"}]})");
        Services::ImageEditorPlan::addPromptInput(inputs,"Connected");plan=Services::ImageEditorPlan::build(*editor,inputs,"test");
        check(plan.frames.first().request.prompt=="Modified, Connected" && plan.frames.first().request.images==QStringList({"reference"}),"frame prompt priority or B-only editing failed");
        editor->setEditorInputImages({});editor->setSequentialEditingWithPrompts(false);editor->setSequentialCombinationMode(false);
        Services::EditorInputs sparse;sparse.imagesA={"upstream-first","","upstream-third"};
        plan=Services::ImageEditorPlan::build(*editor,sparse,"test");
        check(plan.frames.size()==2 && plan.frames[1].index==2 && plan.frames[1].request.images.first()=="upstream-third","upstream missing frame compacted indices");
        Services::EditorInputs literal;Services::ImageEditorPlan::addPromptInput(literal,"[1,2,3]");check(literal.text.size()==1,"literal JSON text swallowed");
        const auto padded=Services::ImageProcessing::fitAspect(image,"1:1");
        check(padded.size()==QSize(16,16) && padded.pixelColor(0,0)==QColor(Qt::white),"aspect padding contract failed");
        QImage landscape(160,100,QImage::Format_RGB32);landscape.fill(Qt::red);
        check(Services::ImageProcessing::cropLandscape169(landscape).size()==QSize(160,90),"landscape crop incorrect");
        check(Services::ImageProcessing::cropLandscape169(padded).size()==padded.size(),"square image unexpectedly cropped");
        Services::ImageRequest savedRequest;savedRequest.prompt="Metadata prompt";savedRequest.frame=2;savedRequest.crop169=true;
        const auto savedImage=dir.path()+"/result.png";check(Services::ImageProcessing::saveResult(landscape,savedRequest,savedImage,&error),"result save failed");
        QImage decoded(savedImage);check(decoded.size()==QSize(160,90) && decoded.text("prompt")=="Metadata prompt" && decoded.text("frame")=="3","output processing or PNG metadata lost");
        QImage mask(8,8,QImage::Format_RGB32);mask.fill(Qt::white);const auto maskPath=dir.path()+"/mask.png";mask.save(maskPath);
        Services::ImageRequest masked;masked.prompt="Edit";masked.images<<path;masked.maskPath=maskPath;
        Services::GeminiClient::buildImagePayload(masked,&error);check(!error.isEmpty(),"mismatched mask accepted");
        scene.clear();check(lifetime.expired(),"clear did not invalidate old graph execution");
        const auto saved=Serialization::SceneSerializer::serializeToByteArray(loaded,loadedCamera);
        check(!Serialization::SceneSerializer::deserializeFromByteArray("{\"version\":3}",loaded,loadedCamera),"invalid canvas accepted");
        check(saved==Serialization::SceneSerializer::serializeToByteArray(loaded,loadedCamera),"invalid canvas erased current data");
        const auto version=restored->getVersion();restored->setContentText("cache changed");
        check(restored->getVersion()>version,"data setter failed to invalidate rendered texture");
        const auto stable=restored->getVersion();restored->setContentText("cache changed");check(restored->getVersion()==stable,"unchanged data invalidated texture");
        std::cout<<"PASS: mask/reference distinction, model config, Batch payload/key validation, missing assets, editor round trip, IDs, scene lifetime, frame planning, B references, output processing and metadata\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
