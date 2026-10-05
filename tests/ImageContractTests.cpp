#include <QStandardPaths>
#include "services/GeminiClient.h"
#include "services/ImageExecutionService.h"
#include <QDir>
#include <QElapsedTimer>
#include <QThread>
#include "app/ImageEditorSettingsDialog.h"
#include "app/PromptLibraryDialog.h"
#include <QPlainTextEdit>
#include "services/PromptLibrary.h"
#include "services/FrameExport.h"
#include "commands/EditorSettingsCommand.h"
#include "commands/BatchPrepareSettingsCommand.h"
#include <QFile>
#include "services/BatchImageService.h"
#include "services/ImageEditorPlan.h"
#include "services/ImageInputService.h"
#include "services/ImageProcessing.h"
#include "services/PreviewImageCache.h"
#include "services/ThumbnailCache.h"
#include "services/ImageRecipeRestore.h"
#include "serialization/SceneSerializer.h"
#include "canvas/NodeFactory.h"
#include "canvas/NodeLayout.h"
#include <QApplication>
#include <QMouseEvent>
#include "app/ImageEditorModal.h"
#include "app/ThreeDViewerModal.h"
#include "app/ComfyWorkflowModal.h"
#include "services/TripoClient.h"
#include "services/GraphExecutionEngine.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include "services/GeminiChatService.h"
#include "core/batch/BatchPrepareNodeState.h"
#include "canvas/EditorCanvasPaging.h"
#include <QTemporaryDir>
#include <QImage>
#include <QBuffer>
#include <iostream>
#include <stdexcept>
static void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
int main(int argc,char** argv) {
    QApplication app(argc,argv);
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
        check(error.isEmpty() && batch["batch"].toObject()["inputConfig"].toObject()["requests"].toObject()["requests"].toArray().size()==2,"batch request contract failed");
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
        savedRequest.outputFormat="jpeg";savedRequest.quality="standard";
        const auto jpegResult=dir.path()+"/result.jpeg";
        check(Services::ImageProcessing::saveResult(landscape,savedRequest,jpegResult,&error),"JPEG result encoding failed");
        QFile jpegFile(jpegResult);jpegFile.open(QIODevice::ReadOnly);
        check(jpegFile.read(2)==QByteArray::fromHex("ffd8") && QImage(jpegResult).size()==QSize(160,90),"JPEG selector produced PNG or wrong dimensions");
        savedRequest.outputFormat="invalid";
        check(!Services::ImageProcessing::saveResult(landscape,savedRequest,dir.path()+"/invalid.bin",&error) && !error.isEmpty(),"Unknown result format silently accepted");
        QImage mask(8,8,QImage::Format_RGB32);mask.fill(Qt::white);const auto maskPath=dir.path()+"/mask.png";mask.save(maskPath);
        Services::ImageRequest masked;masked.prompt="Edit";masked.images<<path;masked.maskPath=maskPath;
        Services::GeminiClient::buildImagePayload(masked,&error);check(!error.isEmpty(),"mismatched mask accepted");
        editor->setSequenceFrameCount(64);editor->setEditorInputImages(std::vector<std::string>(25,"fixture"));
        Canvas::EditorCanvasPaging::turn(*editor,false,1);check(Canvas::EditorCanvasPaging::index(*editor,false,0)==12,"input paging lost index");
        Canvas::EditorCanvasPaging::turn(*editor,true,5);check(Canvas::EditorCanvasPaging::index(*editor,true,3)==63,"last output frame inaccessible");
        Canvas::EditorCanvasPaging::turn(*editor,true,1);check(Canvas::EditorCanvasPaging::page(*editor,true)==5,"output page exceeded limit");
        editor->setProperty("editor_source_bank","B");check(Canvas::EditorCanvasPaging::page(*editor,false)==0 && Canvas::EditorCanvasPaging::inputs(*editor).front()=="reference","A/B pages or sources mixed");
        const double gridY=editor->getHeaderHeight()+38;
        check(Canvas::EditorCanvasPaging::inputCell(*editor,{11,gridY+2})==0 && Canvas::EditorCanvasPaging::inputCell(*editor,{103,gridY+2})==-1,"input hit geometry disagrees with cell gap");
        UI::MaskPaintCanvas painter;painter.setImage(image);painter.setBrushSize(5);painter.setBrushOpacity(1);
        QMouseEvent press(QEvent::MouseButtonPress,QPointF(8,6),QPointF(8,6),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,QPointF(8,6),QPointF(8,6),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&painter,&press);QApplication::sendEvent(&painter,&release);
        check(qGray(painter.getMask().pixel(8,6))>240 && painter.getMask().size()==image.size(),"mask brush or size contract failed");
        painter.undoMask();check(qGray(painter.getMask().pixel(8,6))==0,"mask undo failed");painter.redoMask();check(qGray(painter.getMask().pixel(8,6))>240,"mask redo failed");
        painter.clearMask();check(qGray(painter.getMask().pixel(8,6))==0,"mask clear failed");painter.undoMask();check(qGray(painter.getMask().pixel(8,6))>240,"clear was not undoable");
        auto painted=painter.getMask();painter.setMask(painted);check(painter.getMask()==painted,"saved mask did not round trip");
        QImage precision(128,96,QImage::Format_RGB32);precision.fill(Qt::white);painter.setImage(precision);painter.resize(512,384);painter.setBrushSize(6);painter.zoomAt(2,{0,0});
        auto mouse=[&](QEvent::Type type,QPointF point,Qt::MouseButton button,Qt::MouseButtons buttons,Qt::KeyboardModifiers modifiers=Qt::NoModifier){QMouseEvent event(type,point,point,button,buttons,modifiers);QApplication::sendEvent(&painter,&event);};
        mouse(QEvent::MouseButtonPress,painter.viewportPosition({20,20}),Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,painter.viewportPosition({20,20}),Qt::LeftButton,Qt::NoButton);
        check(qGray(painter.getMask().pixel(20,20))>240 && qGray(painter.getMask().pixel(40,40))==0,"zoom painted viewport coordinates into mask");
        const auto exactMask=painter.getMask();const QPointF zoomAnchor(95,75);const auto beforeAnchor=painter.imagePosition(zoomAnchor);painter.zoomAt(3,zoomAnchor);
        check(QLineF(painter.imagePosition(zoomAnchor),beforeAnchor).length()<0.001 && painter.getMask()==exactMask,"zoom changed source mask or anchor");
        auto beforePan=painter.viewportPosition({20,20});mouse(QEvent::MouseButtonPress,{100,100},Qt::MiddleButton,Qt::MiddleButton);mouse(QEvent::MouseMove,{140,120},Qt::NoButton,Qt::MiddleButton);mouse(QEvent::MouseButtonRelease,{140,120},Qt::MiddleButton,Qt::NoButton);
        check(QLineF(painter.viewportPosition({20,20}),beforePan+QPointF(40,20)).length()<0.001 && painter.getMask()==exactMask,"middle pan changed mask or lost viewport offset");
        painter.clearMask();painter.setTool(UI::MaskPaintCanvas::Tool::Rectangle);painter.setBrushSize(4);
        mouse(QEvent::MouseButtonPress,painter.viewportPosition({10,10}),Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseMove,painter.viewportPosition({50,40}),Qt::NoButton,Qt::LeftButton);
        check(qGray(painter.getMask().pixel(30,10))==0,"rectangle preview mutated saved mask");
        mouse(QEvent::MouseButtonRelease,painter.viewportPosition({50,40}),Qt::LeftButton,Qt::NoButton);
        check(qGray(painter.getMask().pixel(30,10))>240 && qGray(painter.getMask().pixel(30,25))==0,"rectangle outline is not in source coordinates");
        painter.undoMask();check(qGray(painter.getMask().pixel(30,10))==0 && painter.canRedo(),"rectangle undo failed");
        const auto beforeCancel=painter.getMask();painter.setTool(UI::MaskPaintCanvas::Tool::Brush);
        mouse(QEvent::MouseButtonPress,painter.viewportPosition({80,60}),Qt::LeftButton,Qt::LeftButton);QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(&painter,&escape);
        check(painter.getMask()==beforeCancel && painter.canRedo(),"cancelled stroke damaged mask or redo history");painter.redoMask();
        painter.setEraser(true);mouse(QEvent::MouseButtonPress,painter.viewportPosition({30,10}),Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,painter.viewportPosition({30,10}),Qt::LeftButton,Qt::NoButton);
        check(qGray(painter.getMask().pixel(30,10))==0,"scaled eraser failed");painter.undoMask();check(qGray(painter.getMask().pixel(30,10))>240,"eraser undo failed");
        const auto beforeFit=painter.getMask();painter.fitView();check(painter.getMask()==beforeFit && painter.zoom()==4,"fit resampled mask");painter.actualSize();check(painter.zoom()==1 && painter.getMask()==beforeFit,"100 percent view changed mask");
        const auto beforeWheel=painter.imagePosition({100,100});QWheelEvent wheel({100,100},{100,100},{},{0,120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(&painter,&wheel);
        check(painter.zoom()>1 && QLineF(beforeWheel,painter.imagePosition({100,100})).length()<0.001,"wheel zoom lost cursor anchor");
        painter.zoomAt(100,{0,0});check(painter.zoom()==8,"zoom upper limit failed");painter.zoomAt(0.001,{0,0});check(painter.zoom()==0.05,"zoom lower limit failed");
        QImage grayscale(128,96,QImage::Format_Grayscale8);grayscale.fill(128);painter.setMask(grayscale);check(qGray(painter.getMask().pixel(40,40))==128,"grayscale mask alpha import failed");
        painter.setEraser(false);painter.setBrushOpacity(0.25);painter.clearMask();painter.zoomAt(1,{0,0});mouse(QEvent::MouseButtonPress,painter.viewportPosition({40,40}),Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,painter.viewportPosition({40,40}),Qt::LeftButton,Qt::NoButton);
        check(qGray(painter.getMask().pixel(40,40))>=60 && qGray(painter.getMask().pixel(40,40))<=65,"brush opacity lost in exported mask");
        QImage visual(800,450,QImage::Format_RGB32);visual.fill(QColor("#26364a"));
        {QPainter fixture(&visual);fixture.fillRect(QRect(120,100,240,220),QColor("#38bdf8"));fixture.setPen(QPen(Qt::white,4));fixture.drawEllipse(QPoint(560,230),110,110);fixture.setPen(Qt::white);fixture.drawText(QPoint(20,30),"Native mask viewport: source pixels remain unchanged");}
        const auto visualPath=dir.path()+"/mask-visual.png";visual.save(visualPath);UI::ImageEditorModal maskDialog(visualPath);maskDialog.show();QApplication::processEvents();
        auto* modalCanvas=maskDialog.findChild<UI::MaskPaintCanvas*>();check(modalCanvas && modalCanvas->zoom()>0,"mask modal viewport missing");modalCanvas->setBrushSize(60);modalCanvas->setBrushOpacity(0.8);
        const auto mark=modalCanvas->viewportPosition({220,180});QMouseEvent markPress(QEvent::MouseButtonPress,mark,mark,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QMouseEvent markRelease(QEvent::MouseButtonRelease,mark,mark,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(modalCanvas,&markPress);QApplication::sendEvent(modalCanvas,&markRelease);
        auto* promptField=maskDialog.findChild<QLineEdit*>();promptField->setText("original");promptField->insert(" changed");const auto markedMask=modalCanvas->getMask();QKeyEvent textUndo(QEvent::KeyPress,Qt::Key_Z,Qt::ControlModifier);QApplication::sendEvent(promptField,&textUndo);
        check(promptField->text()=="original" && modalCanvas->getMask()==markedMask,"prompt Undo consumed mask history");
        maskDialog.grab().save(QCoreApplication::applicationDirPath()+"/mask-editor-viewport.png");maskDialog.hide();

        // Extended Raster & Transform Parity Contracts
        painter.setImage(visual);
        painter.setResolution("1920x1080");
        check(painter.canvasSize() == QSize(1920, 1080), "canvas resolution 1920x1080 failed");
        painter.setResolution("auto");
        painter.setAspectRatio("16:9");
        check(painter.canvasSize() == QSize(800, 450), "aspect ratio 16:9 auto sizing failed");
        painter.setBackgroundType("#000000");
        check(painter.backgroundType() == "#000000", "background type set failed");
        painter.setFlipped(true);
        check(painter.isFlipped(), "horizontal flip enable failed");
        painter.toggleFlip();
        check(!painter.isFlipped(), "horizontal flip toggle failed");
        painter.fitImageToCanvas();
        check(painter.imageState().width() == 800 && painter.imageState().height() == 450, "fit image to canvas failed");
        painter.fillImageToCanvas();
        check(painter.imageState().width() >= 800, "fill image to canvas failed");

        // Color Pencil & Color Rectangle raster tools
        painter.setTool(UI::MaskPaintCanvas::Tool::Pencil);
        painter.setDrawColor(QColor("#ef4444"));
        painter.setBrushSize(12);
        const auto pencilPt = painter.viewportPosition({150, 120});
        mouse(QEvent::MouseButtonPress, pencilPt, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, painter.viewportPosition({160, 120}), Qt::NoButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({160, 120}), Qt::LeftButton, Qt::NoButton);
        check(painter.getRasterEdits().pixelColor(150, 120).red() > 200, "color pencil raster draw failed");
        painter.undo();
        check(painter.getRasterEdits().pixelColor(150, 120).alpha() == 0, "color pencil undo failed");
        painter.redo();
        check(painter.getRasterEdits().pixelColor(150, 120).red() > 200, "color pencil redo failed");

        painter.setTool(UI::MaskPaintCanvas::Tool::ColorRectangle);
        painter.setDrawColor(QColor("#10b981"));
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({200, 200}), Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({260, 260}), Qt::LeftButton, Qt::NoButton);
        check(painter.getRasterEdits().pixelColor(230, 200).green() > 150, "color rectangle outline raster draw failed");

        const auto renderedComp = painter.renderComposite();
        check(renderedComp.size() == painter.canvasSize() && !renderedComp.isNull(), "renderComposite output size mismatch");

        // ColorPickerWidget test
        UI::ColorPickerWidget colorPicker;
        colorPicker.setColor(QColor("#10b981"));
        check(colorPicker.color() == QColor("#10b981"), "ColorPickerWidget setColor failed");

        editor->setProperty("editor_source_bank","A");editor->setSequenceFrameCount(3);editor->setEditorRangeEnd(3);editor->setEditorInputImages({"first","second","third"});editor->setEditorInputChecked(1,true);
        editor->setProperty("editor_mask_source","second");editor->setProperty("editor_mask_frame","1");editor->setProperty("editor_mask_path","mask.png");
        plan=Services::ImageEditorPlan::build(*editor,{},"test");check(plan.frames.size()==3 && plan.frames[0].request.maskPath.isEmpty() && plan.frames[1].request.maskPath=="mask.png" && plan.frames[2].request.maskPath.isEmpty(),"mask leaked to other frames");
        Services::PreviewImageCache previews;
        check(!previews.get(path,100).isNull(),"preview decode failed");const auto reads=previews.decodeCount();
        previews.get(path,100);check(previews.decodeCount()==reads,"repaint decoded the original again");
        QImage replacement(32,24,QImage::Format_RGB32);replacement.fill(Qt::blue);replacement.save(path);
        check(previews.get(path,100).size()==replacement.size() && previews.decodeCount()==reads+1,"changed image reused stale preview");
        scene.clear();check(lifetime.expired(),"clear did not invalidate old graph execution");
        const auto saved=Serialization::SceneSerializer::serializeToByteArray(loaded,loadedCamera);
        check(!Serialization::SceneSerializer::deserializeFromByteArray("{\"version\":3}",loaded,loadedCamera),"invalid canvas accepted");
        check(saved==Serialization::SceneSerializer::serializeToByteArray(loaded,loadedCamera),"invalid canvas erased current data");
        const auto version=restored->getVersion();restored->setContentText("cache changed");
        check(restored->getVersion()>version,"data setter failed to invalidate rendered texture");
        const auto stable=restored->getVersion();restored->setContentText("cache changed");check(restored->getVersion()==stable,"unchanged data invalidated texture");
        Services::PromptLibrary library(dir.path()+"/library.json");
        const auto folder=library.add("Folder",{}, {},true);const auto prompt=library.add("Prompt","Unicode текст",folder);
        check(!prompt.isEmpty(),"library save failed");Services::PromptLibrary reopened(dir.path()+"/library.json");
        check(reopened.items().size()==library.items().size(),"library persistence failed");
        const auto catalog=library.exportCatalog(folder);check(reopened.importCatalog(catalog),"React library catalog round trip failed");
        const auto beforeCount=reopened.items().size();check(!reopened.importCatalog("{}") && reopened.items().size()==beforeCount,"bad catalog changed library");
        check(library.remove(folder) && library.items().size()==4,"folder deletion lost unrelated prompts");
        QFile damaged(dir.path()+"/damaged-library.json");check(damaged.open(QIODevice::WriteOnly),"corrupt fixture open failed");damaged.write("damaged");damaged.close();
        Services::PromptLibrary recovery(damaged.fileName());check(!recovery.error().isEmpty() && !recovery.add("Recovered","text").isEmpty(),"damaged library recovery failed");
        check(QDir(dir.path()).entryList({"damaged-library.json.corrupt-*"},QDir::Files).size()==1,"damaged library was not preserved");
        const auto originalPrompt=editor->getContentText();{UI::ImageEditorSettingsDialog dialog(editor);auto* field=dialog.findChild<QPlainTextEdit*>();check(field!=nullptr,"settings prompt missing");field->setPlainText("cancelled draft");dialog.reject();}
        check(editor->getContentText()==originalPrompt,"cancelled settings changed live node");
        QStandardPaths::setTestModeEnabled(true);{UI::PromptLibraryDialog dialog("test",{},nullptr);check(dialog.findChild<QTreeWidget*>()->topLevelItemCount()>0,"library dialog tree empty");}
        const auto beforeState=Commands::EditorSettingsState::capture(*editor);auto afterState=beforeState;afterState.prompt="new prompt";afterState.inputsA={"new source"};
        Commands::EditorSettingsCommand change(editor,afterState);change.execute();editor->setEditorOutputImages({path.toStdString(),"",path.toStdString()});editor->setProperty("generation_token","new job");change.undo();
        check(editor->getContentText()==beforeState.prompt && editor->getEditorOutputImages().size()==3 && editor->getProperty("generation_token","")=="new job","settings undo rolled back generated results");change.execute();check(editor->getContentText()=="new prompt","settings redo failed");
        editor->setEditorOutputChecked(0,false);editor->setEditorOutputChecked(2,true);auto selected=Services::exportFrames(*editor,false);check(selected.size()==1 && selected[0].frame==3,"export compacted or ignored selection");
        const auto zipPath=QCoreApplication::applicationDirPath()+"/editor-export-fixture.zip";
        check(Services::exportFramesZip(selected,zipPath).count==1,"ZIP export failed");
        QFile zip(zipPath);check(zip.open(QIODevice::ReadOnly),"ZIP read failed");const auto originalZip=zip.readAll();zip.close();
        check(!Services::exportFramesZip({{1,dir.path()+"/missing.png"}},zipPath).error.isEmpty(),"missing ZIP image accepted");zip.open(QIODevice::ReadOnly);check(zip.readAll()==originalZip,"failed ZIP replaced existing export");zip.close();
        check(Services::exportFramesFolder(selected,dir.path()).count==1 && Services::exportFramesFolder(selected,dir.path()).count==1,"folder collision did not preserve exports");
        // 3D Pipeline & Tripo API Contract Tests
        Services::TripoGenerateRequest tripoReq;
        tripoReq.prompt = "cyberpunk hovercar";
        tripoReq.pbr = true;
        tripoReq.textureQuality = "detailed";
        const auto payloadSingle = Services::TripoClient::buildImageToModelPayload("file_token_abc", tripoReq);
        check(payloadSingle["type"].toString() == "image_to_model", "tripo single type mismatch");
        check(payloadSingle["file"].toObject()["file_token"].toString() == "file_token_abc", "tripo file token mismatch");
        check(payloadSingle["prompt"].toString() == "cyberpunk hovercar", "tripo prompt mismatch");
        const auto payloadMulti = Services::TripoClient::buildMultiviewPayload({"tok_f", "tok_l", "tok_b", "tok_r"}, tripoReq);
        check(payloadMulti["type"].toString() == "multiview_to_model", "tripo multi type mismatch");
        check(payloadMulti["files"].toArray().size() == 4, "tripo files count mismatch");
        QJsonObject okObj;
        okObj["code"] = 0;
        QJsonObject dataObj;
        dataObj["task_id"] = "task_999";
        dataObj["status"] = "success";
        dataObj["progress"] = 100;
        QJsonObject outputObj;
        outputObj["model"] = "https://tripo3d.ai/mesh.glb";
        outputObj["rendered_image"] = "https://tripo3d.ai/preview.webp";
        dataObj["output"] = outputObj;
        okObj["data"] = dataObj;
        QString parseErr;
        const auto res = Services::TripoClient::parseTaskResponse(okObj, &parseErr);
        check(res.status == "success" && res.progress == 100 && res.output.modelUrl == "https://tripo3d.ai/mesh.glb" && res.output.renderedImageUrl == "https://tripo3d.ai/preview.webp", "parseTaskResponse success failed");
        QJsonObject failObj;
        failObj["code"] = 2001;
        failObj["message"] = "Invalid API key";
        const auto failRes = Services::TripoClient::parseTaskResponse(failObj, &parseErr);
        check(failRes.status == "failed" && failRes.errorMessage.contains("Invalid API key"), "parseTaskResponse fail handling mismatch");
        UI::ThreeDViewerModal viewerModal("https://tripo3d.ai/mesh.glb", dir.path() + "/preview.png");
        check(viewerModal.modelPath() == "https://tripo3d.ai/mesh.glb", "ThreeDViewerModal modelPath mismatch");

        // PromptSanitizer, DataReader, Translator and React .PMC / .PMP Import Tests
        auto sanitizer = Canvas::NodeFactory::createNode(Canvas::NodeKind::PromptSanitizer, 1001, 10, 20);
        check(sanitizer != nullptr && sanitizer->getKind() == Canvas::NodeKind::PromptSanitizer, "PromptSanitizer creation failed");
        check(sanitizer->getInputPorts().size() == 1 && sanitizer->getOutputPorts().size() == 1, "PromptSanitizer ports mismatch");

        auto translator = Canvas::NodeFactory::createNode(Canvas::NodeKind::Translator, 1002, 30, 40);
        translator->setProperty("target_language", "Japanese");
        check(translator->getProperty("target_language", "") == "Japanese", "Translator property failed");

        auto dataReader = Canvas::NodeFactory::createNode(Canvas::NodeKind::DataReader, 1003, 50, 60);
        QString sampleTxt = dir.path() + "/data_sample.txt";
        QFile sf(sampleTxt); check(sf.open(QIODevice::WriteOnly | QIODevice::Text), "sample file create failed");
        sf.write("cyberpunk samurai prompt data"); sf.close();
        dataReader->setProperty("file_path", sampleTxt.toStdString());
        check(dataReader->getProperty("file_path", "") == sampleTxt.toStdString(), "DataReader file_path failed");

        // ComfyWorkflow Node Factory, Properties, Ports & Modal Smoke Test
        auto comfyNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow, 1004, 80, 90);
        check(comfyNode != nullptr && comfyNode->getKind() == Canvas::NodeKind::ComfyWorkflow, "ComfyWorkflow creation failed");
        check(comfyNode->getTitle() == "ComfyUI Workflow", "ComfyWorkflow title mismatch");
        check(comfyNode->getProperty("comfy_server_url", "") == "http://127.0.0.1:8188", "ComfyWorkflow default server URL mismatch");
        check(comfyNode->getProperty("comfy_status", "") == "idle", "ComfyWorkflow default status mismatch");
        check(comfyNode->findPort("in_prompt") != nullptr, "ComfyWorkflow in_prompt port missing");
        check(comfyNode->findPort("in_image_a") != nullptr, "ComfyWorkflow in_image_a port missing");
        check(comfyNode->findPort("in_image_b") != nullptr, "ComfyWorkflow in_image_b port missing");
        check(comfyNode->findPort("in_mask") != nullptr, "ComfyWorkflow in_mask port missing");
        check(comfyNode->findPort("out_image") != nullptr, "ComfyWorkflow out_image port missing");
        check(comfyNode->findPort("out_images") != nullptr, "ComfyWorkflow out_images port missing");

        check(Canvas::NodeLayout::getTextFields(*comfyNode).empty(),"Comfy specialized card must not have a full-body text editor");
        UI::ComfyWorkflowModal comfyModal(comfyNode);
        check(comfyModal.windowTitle().contains("ComfyUI"), "ComfyWorkflowModal window title mismatch");

        // Native Scene Serialization Roundtrip for ComfyWorkflow
        comfyNode->setProperty("comfy_workflow_name", "test_workflow.json");
        comfyNode->setProperty("comfy_output_nodes", "461");
        Canvas::CanvasScene testScene;
        Canvas::CanvasCamera testCam;
        testScene.addEntity(comfyNode);
        QByteArray serialized = Serialization::SceneSerializer::serializeToByteArray(testScene, testCam);
        Canvas::CanvasScene deserializedScene;
        Canvas::CanvasCamera deserializedCam;
        check(Serialization::SceneSerializer::deserializeFromByteArray(serialized, deserializedScene, deserializedCam), "ComfyWorkflow scene deserialization failed");
        auto restoredComfy = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedScene.getEntity(1004));
        check(restoredComfy != nullptr && restoredComfy->getKind() == Canvas::NodeKind::ComfyWorkflow, "ComfyWorkflow restored node mismatch");
        check(restoredComfy->getProperty("comfy_workflow_name", "") == "test_workflow.json", "ComfyWorkflow restored property mismatch");
        check(restoredComfy->getProperty("comfy_output_nodes", "") == "461", "ComfyWorkflow restored output nodes mismatch");

        QJsonObject reactCanvas;
        reactCanvas["type"] = "prompt-modifier-canvas";
        QJsonArray rNodes;
        QJsonObject rNode1;
        rNode1["id"] = "rn-1";
        rNode1["type"] = "TEXT_INPUT";
        rNode1["title"] = "Imported Text";
        rNode1["value"] = "sunset on mars";
        QJsonObject rPos1; rPos1["x"] = 150.0; rPos1["y"] = 250.0;
        rNode1["position"] = rPos1;
        rNode1["width"] = 320.0; rNode1["height"] = 200.0;
        rNodes.append(rNode1);

        QJsonObject rNode2;
        rNode2["id"] = "rn-2";
        rNode2["type"] = "PROMPT_SANITIZER";
        rNode2["title"] = "Imported Sanitizer";
        rNode2["value"] = "safe keywords";
        QJsonObject rPos2; rPos2["x"] = 550.0; rPos2["y"] = 250.0;
        rNode2["position"] = rPos2;
        rNode2["width"] = 280.0; rNode2["height"] = 180.0;
        rNodes.append(rNode2);

        QJsonObject rNode3;
        rNode3["id"] = "rn-3";
        rNode3["type"] = "COMFY_WORKFLOW";
        rNode3["title"] = "Imported Comfy";
        QJsonObject rPos3; rPos3["x"] = 850.0; rPos3["y"] = 250.0;
        rNode3["position"] = rPos3;
        rNode3["width"] = 340.0; rNode3["height"] = 280.0;
        rNodes.append(rNode3);

        reactCanvas["nodes"] = rNodes;
        QJsonArray rConns;
        QJsonObject rConn;
        rConn["id"] = "rc-1";
        rConn["fromNodeId"] = "rn-1";
        rConn["toNodeId"] = "rn-2";
        rConn["fromHandleId"] = "out_text";
        rConn["toHandleId"] = "in_prompt";
        rConns.append(rConn);
        reactCanvas["connections"] = rConns;

        Canvas::CanvasScene importedScene;
        Canvas::CanvasCamera importedCam;
        check(Serialization::SceneSerializer::deserializeFromByteArray(QJsonDocument(reactCanvas).toJson(), importedScene, importedCam), "React canvas import failed");
        check(importedScene.getAllEntities().size() == 3, "React canvas imported node count mismatch");
        check(importedScene.getAllConnections().size() == 1, "React canvas imported connection count mismatch");

        // Import is transactional, preserves JSON user text, and restores image port typing.
        auto invalid=reactCanvas;auto invalidNodes=rNodes;invalidNodes.append(rNode1);invalid["nodes"]=invalidNodes;
        const auto beforeImport=Serialization::SceneSerializer::serializeToByteArray(importedScene,importedCam);
        check(!Serialization::SceneSerializer::importReactCanvas(invalid,importedScene,importedCam),"duplicate React ID accepted");
        check(Serialization::SceneSerializer::serializeToByteArray(importedScene,importedCam)==beforeImport,"failed import damaged current document");
        auto jsonNode=rNode1;jsonNode["id"]="1";jsonNode["value"]="{\"text\":\"must remain JSON\"}";jsonNode["isPinned"]=true;jsonNode["isCollapsed"]=true;
        auto imageNode=rNode2;imageNode["id"]="2";imageNode["type"]="IMAGE_INPUT";
        auto sink=rNode2;sink["id"]="foo";sink["type"]="IMAGE_EDITOR";sink["model"]="fixture-model";
        sink["value"]=QString::fromUtf8(QJsonDocument(QJsonObject{{"prompt","fixture"},{"isSequenceMode",true},{"inputImages",QJsonArray{"a.png",QJsonValue::Null,"c.png"}},{"checkedInputIndices",QJsonArray{2}}}).toJson(QJsonDocument::Compact));
        auto edge=rConn;edge["fromNodeId"]="2";edge["toNodeId"]="foo";edge["fromHandleId"]="out_image";edge["toHandleId"]="in_image_a";
        auto exact=reactCanvas;exact["nodes"]=QJsonArray{jsonNode,imageNode,sink};exact["connections"]=QJsonArray{edge};
        check(Serialization::SceneSerializer::importReactCanvas(exact,importedScene,importedCam),"numeric and nonnumeric React ID import failed");
        for(const auto& [id,entity]:importedScene.getAllEntities()){
            auto n=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);check(bool(n),"imported non-node");
            if(n->getProperty("react_original_id","")=="1")check(n->getContentText()=="{\"text\":\"must remain JSON\"}" && n->isPinned() && n->isCollapsed(),"JSON text or React flags lost");
            if(n->getKind()==Canvas::NodeKind::ImageEditor)check(n->getModel()=="fixture-model" && n->isSequenceMode() && n->getEditorInputImages().size()==3 && n->getEditorInputImages()[1].empty(),"editor settings or sparse slots lost");
        }
        const auto importedConnection=importedScene.getAllConnections().begin()->second;
        check(importedConnection->getDataType()==Canvas::PortDataType::Image,"React image edge imported as text");
        auto full=QImage(32,24,QImage::Format_RGB32);full.fill(Qt::green);QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);check(full.save(&buffer,"PNG"),"import fixture encoding failed");
        const auto dataUrl="data:image/png;base64,"+QString::fromLatin1(png.toBase64());
        auto assetNode=imageNode;assetNode["title"]="Restored title";assetNode["value"]=dataUrl;
        auto custom=sink;custom["type"]="FUTURE_IMAGE_NODE";custom["value"]="future settings";
        auto customEdge=edge;customEdge["toHandleId"]="new_image_slot";
        exact["nodes"]=QJsonArray{assetNode,custom};exact["connections"]=QJsonArray{customEdge};exact["viewTransform"]=QJsonObject{{"scale",2},{"translate",QJsonObject{{"x",40},{"y",60}}}};
        check(Serialization::SceneSerializer::importReactCanvas(exact,importedScene,importedCam,QSizeF(800,600)),"embedded asset/custom port import failed");
        for(const auto& [id,entity]:importedScene.getAllEntities()){
            auto n=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if(n->getKind()==Canvas::NodeKind::ImageInput)check(n->getTitle()=="Restored title" && QImage(QString::fromStdString(n->getImagePathA())).size()==QSize(32,24),"title or embedded image lost");
            if(n->getKind()==Canvas::NodeKind::Custom)check(n->findPort("new_image_slot")!=nullptr,"dynamic port lost during native conversion");
        }
        const auto screen=importedCam.worldToScreen(0,0,800,600);check(screen.x==40 && screen.y==60,"React camera viewport compensation failed");
        auto corruptAsset=assetNode;corruptAsset["value"]="data:image/png;base64,broken";auto corrupt=exact;corrupt["nodes"]=QJsonArray{corruptAsset,custom};
        const auto beforeCorrupt=Serialization::SceneSerializer::serializeToByteArray(importedScene,importedCam);
        check(!Serialization::SceneSerializer::importReactCanvas(corrupt,importedScene,importedCam),"broken image accepted");check(Serialization::SceneSerializer::serializeToByteArray(importedScene,importedCam)==beforeCorrupt,"broken embedded asset changed document");
        // Execute real DataReader path and verify failures never pass stale content downstream.
        // Paths containing separators must survive image routing as one typed asset.
        Canvas::CanvasScene imageScene;auto imageSource=Canvas::NodeFactory::createImageInputNode(1,0,0);
        auto imageRelay=Canvas::NodeFactory::createRerouteDotNode(2,0,0,Canvas::PortDataType::Any);
        auto imageSink=Canvas::NodeFactory::createImageViewerNode(3,0,0);
        const auto semicolonPath=dir.filePath("original;unicode.png");check(image.save(semicolonPath,"PNG"),"semicolon source write");
        imageSource->setImagePathA(semicolonPath.toStdString());imageSource->setImageInputMode(0);imageSink->addInputPort("in_image","Image",Canvas::PortDataType::Image);imageSink->setGeneratedSlicePaths({"stale.png"});imageScene.addEntity(imageSource);imageScene.addEntity(imageRelay);imageScene.addEntity(imageSink);
        imageScene.addConnection(1,"out_image",2,"in",Canvas::PortDataType::Any);imageScene.addConnection(2,"out",3,"in_image",Canvas::PortDataType::Any);
        bool imageGraphOK=false,imageGraphDone=false;Services::GraphExecutionEngine::instance().executeGraph(imageScene,[&](bool ok,const QString&){imageGraphOK=ok;imageGraphDone=true;});
        QElapsedTimer imageGraphWait;imageGraphWait.start();while(!imageGraphDone && imageGraphWait.elapsed()<3000){QCoreApplication::processEvents();QThread::msleep(1);}
        check(imageGraphOK && imageSink->getImagePathA()==semicolonPath.toStdString(),"typed image/Any relay split a filename or dropped an image");
        check(imageSink->getGeneratedSlicePaths().size()==1,"single image must reset stale collections");
        Canvas::CanvasScene dataScene;auto reader=Canvas::NodeFactory::createDataReaderNode(1,0,0);auto textSink=Canvas::NodeFactory::createRerouteDotNode(2,0,0,Canvas::PortDataType::Text);
        reader->setProperty("file_path",sampleTxt.toStdString());dataScene.addEntity(reader);dataScene.addEntity(textSink);dataScene.addConnection(1,"out_data",2,"in",Canvas::PortDataType::Text);
        bool completed=false,graphOK=false;Services::GraphExecutionEngine::instance().executeGraph(dataScene,[&](bool ok,const QString&){completed=true;graphOK=ok;});
        check(completed && graphOK && textSink->getContentText()=="cyberpunk samurai prompt data","DataReader execution did not propagate file contents");
        reader->setProperty("file_path",dir.filePath("missing.txt").toStdString());textSink->setContentText("unchanged");completed=false;
        Services::GraphExecutionEngine::instance().executeGraph(dataScene,[&](bool ok,const QString&){completed=true;graphOK=ok;});
        check(completed && !graphOK && textSink->getContentText()=="unchanged","missing file falsely succeeded or changed downstream");

        // Graph editor uses the same sparse frame plan and provenance as direct generation.
        // Cancel queued work synchronously before processing events: no external requests.
        Canvas::CanvasScene editorScene;auto plannedEditor=Canvas::NodeFactory::createImageEditorNode(77,0,0);
        plannedEditor->setContentText("fixture prompt");plannedEditor->setSequenceMode(true);plannedEditor->setSequenceFrameCount(3);plannedEditor->setEditorRangeStart(2);plannedEditor->setEditorRangeEnd(3);plannedEditor->setEditorOutputChecked(1,false);editorScene.addEntity(plannedEditor);
        int editorCompletion=0;Services::GraphExecutionEngine::instance().executeGraph(editorScene,[&](bool ok,const QString&){check(!ok,"cancelled graph editor succeeded");++editorCompletion;},"audit-tab");
        check(Services::GraphExecutionEngine::instance().isRunning() && plannedEditor->isGenerating(),"graph editor plan did not enqueue");
        const auto ids=QString::fromStdString(plannedEditor->getProperty("active_task_ids","")).split(';',Qt::SkipEmptyParts);check(ids.size()==1,"graph ignored sparse frame selection");
        bool foundTask=false;for(const auto& task:Services::GenerationQueue::instance().tasks())if(task.id==ids.first()){foundTask=true;check(task.owner=="audit-tab:77" && task.frame==2 && task.prompt=="fixture prompt","graph editor provenance or frame lost");}
        check(foundTask,"graph editor task missing");Services::GraphExecutionEngine::instance().cancelExecution();
        check(editorCompletion==1 && !plannedEditor->isGenerating() && plannedEditor->getProperty("active_task_ids","").empty(),"graph editor cancellation left active state");

        std::cout<<"PASS: mask/reference distinction, model config, Batch payload/key validation, missing assets, editor round trip, IDs, scene lifetime, frame planning, B references, output processing, 3D Tripo pipeline, PromptSanitizer, DataReader, Translator, React canvas import, and metadata\n";
        // A late successful reply must not target a replacement node with the same numeric ID.
        Services::GenerationQueue::Done lateReply;
        Services::ImageExecutionService::instance().registerProvider("gemini",[&](const Services::ImageRequest&,Services::GenerationQueue::Done done){lateReply=done;return Services::GenerationQueue::Cancel{};});
        Canvas::CanvasScene replacedScene;auto originalOutput=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput,20,0,0);originalOutput->setContentText("offline fixture");replacedScene.addEntity(originalOutput);
        bool originFinished=false,originOK=true;Services::GraphExecutionEngine::instance().executeGraph(replacedScene,[&](bool ok,const QString&){originFinished=true;originOK=ok;},"replacement-test");
        for(int i=0;i<15;++i)QCoreApplication::processEvents();check(bool(lateReply),"shared graph dispatch did not start");
        replacedScene.removeEntity(20);auto replacementOutput=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput,20,0,0);replacedScene.addEntity(replacementOutput);
        lateReply(true,semicolonPath,{});check(originFinished && !originOK && replacementOutput->getOutputImagePath().empty(),"late result was attached to replacement node");
        // Whole-run configuration/edges are captured before the first async node.
        QVector<Services::ImageRequest> snapshots;Services::GenerationQueue::Done pendingSnapshot;
        Services::ImageExecutionService::instance().registerProvider("gemini",[&](const Services::ImageRequest& request,Services::GenerationQueue::Done done){snapshots<<request;pendingSnapshot=done;return Services::GenerationQueue::Cancel{};});
        Canvas::CanvasScene snapshotScene;auto sourceOutput=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput,1,0,0);sourceOutput->setContentText("first stage");
        auto frozenText=Canvas::NodeFactory::createNode(Canvas::NodeKind::TextInput,2,0,0);frozenText->setContentText("frozen text");
        auto targetOutput=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput,3,0,0);targetOutput->setModel("frozen-model");targetOutput->addInputPort("in_image","Image",Canvas::PortDataType::Image);
        auto unrelated=Canvas::NodeFactory::createNode(Canvas::NodeKind::VideoEditor,9,0,0);
        for(const auto& n:{sourceOutput,frozenText,targetOutput,unrelated})snapshotScene.addEntity(n);
        snapshotScene.addConnection(1,"out_image",3,"in_image",Canvas::PortDataType::Image);auto frozenEdge=snapshotScene.addConnection(2,"out_text",3,"in_prompt",Canvas::PortDataType::Text);
        bool snapshotFinished=false,snapshotOK=false;Services::GraphExecutionEngine::instance().executeGraph(snapshotScene,[&](bool ok,const QString&){snapshotFinished=true;snapshotOK=ok;},"snapshot-test",3);
        for(int i=0;i<15;++i)QCoreApplication::processEvents();check(snapshots.size()==1,"snapshot first stage");
        frozenText->setContentText("edited while running");targetOutput->setModel("edited-model");snapshotScene.removeConnection(frozenEdge->getId());
        pendingSnapshot(true,semicolonPath,{});for(int i=0;i<15;++i)QCoreApplication::processEvents();
        check(snapshots.size()==2 && snapshots[1].prompt=="frozen text" && snapshots[1].model=="frozen-model","whole graph snapshot drifted after UI edits");
        pendingSnapshot(true,semicolonPath,{});check(snapshotFinished && snapshotOK,"selected target ran unrelated unsupported nodes");
        // Shared graph builder preserves all input references and endpoint, rather than silently dropping them.
        auto& imageService=Services::ImageExecutionService::instance();imageService.registerResolver("comfy-local",{});
        Services::ImageRequest capturedComfy;Services::GenerationQueue::Done pendingComfy;Services::ImageExecutionService::ResultDone pendingComfyResult;
        imageService.registerResultProvider("comfy-local",[&](const Services::ImageRequest& r,Services::ImageExecutionService::ResultDone done){capturedComfy=r;pendingComfyResult=done;return Services::GenerationQueue::Cancel{};});
        Canvas::CanvasScene comfyScene;
        auto reference=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput,11,0,0);reference->setImagePathA(path.toStdString());
        reference->setImageInputMode(0);
        auto comfyTarget=Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow,12,0,0);
        comfyTarget->setImagePathA("stale-local-A.png");comfyTarget->setImagePathB(semicolonPath.toStdString());comfyTarget->setProperty("comfy_server_url","http://127.0.0.1:9191/proxy");
        comfyTarget->setProperty("comfy_workflow_json",R"({"1":{"class_type":"LoadImage","inputs":{"image":"a.png"}},"2":{"class_type":"LoadImage","inputs":{"image":"b.png"}},"9":{"class_type":"PreviewImage","inputs":{"images":["1",0]}}})");
        comfyTarget->setProperty("comfy_image_bindings",R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"2","input":"image"}})");
        comfyScene.addEntity(reference);comfyScene.addEntity(comfyTarget);comfyScene.addConnection(11,"out_image",12,"in_image_a",Canvas::PortDataType::Image);
        auto collectionRelay=Canvas::NodeFactory::createNode(Canvas::NodeKind::RerouteDot,20,0,0);auto primaryRelay=Canvas::NodeFactory::createNode(Canvas::NodeKind::RerouteDot,21,0,0);
        comfyScene.addEntity(collectionRelay);comfyScene.addEntity(primaryRelay);comfyScene.addConnection(12,"out_images",20,"in",Canvas::PortDataType::Image);comfyScene.addConnection(12,"out_image",21,"in",Canvas::PortDataType::Image);
        bool comfyFinished=false;Services::GraphExecutionEngine::instance().executeGraph(comfyScene,[&](bool ok,const QString&){check(ok,"Comfy graph projection");comfyFinished=true;},"comfy-document");
        QElapsedTimer inputWorkerWait;inputWorkerWait.start();
        while(!pendingComfyResult && inputWorkerWait.elapsed()<3000){QCoreApplication::processEvents();QThread::msleep(1);}
        check(bool(pendingComfyResult) && !capturedComfy.images.contains("stale-local-A.png") && capturedComfy.images.contains(path) && capturedComfy.images.contains(semicolonPath),"Comfy graph dropped upstream A or local B");
        check(capturedComfy.providerOptions["serverUrl"].toString()=="http://127.0.0.1:9191/proxy/" && capturedComfy.owner=="comfy-document:12","Comfy graph profile or origin drifted");
        Services::ImageResult outputs;outputs.paths={path,semicolonPath};pendingComfyResult(true,outputs,{});
        check(comfyFinished && comfyTarget->getOutputImagePath()==path.toStdString(),"Comfy result projection missing");
        check(collectionRelay->getGeneratedSlicePaths().size()==2 && primaryRelay->getGeneratedSlicePaths().size()==1,"out_images and out_image must have distinct collection semantics");
        check(QJsonDocument::fromJson(QByteArray::fromStdString(comfyTarget->getProperty("comfy_outputs","[]"))).array().size()==2,"all Comfy outputs must survive native node serialization");
        // Inspector cancellation retains Run lock until remote completion, even after a Stop click.
        auto modalNode=Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow,13,0,0);
        modalNode->setProperty("comfy_workflow_json",comfyTarget->getProperty("comfy_workflow_json",""));
        UI::ComfyWorkflowModal cancellingModal(modalNode,nullptr,"comfy-document:13");
        imageService.registerProvider("comfy-local",[&](const Services::ImageRequest&,Services::GenerationQueue::Done done){pendingComfy=done;return []{};},{},"modal-test-gpu",true);
        check(QMetaObject::invokeMethod(&cancellingModal,"onRunWorkflow",Qt::DirectConnection),"invoke inspector Run");
        for(int i=0;i<15;++i)QCoreApplication::processEvents();
        auto runButton=cancellingModal.findChild<QPushButton*>("runBtn");check(runButton && !runButton->isEnabled(),"Run should lock during execution");
        check(QMetaObject::invokeMethod(&cancellingModal,"onStopWorkflow",Qt::DirectConnection),"invoke inspector Stop");
        check(!runButton->isEnabled() && modalNode->getProperty("comfy_status","")=="cancelling","Stop unlocked before confirmation");
        pendingComfy(false,{},"Cancelled");check(runButton->isEnabled() && modalNode->getProperty("comfy_status","")=="cancelled","confirmed cancellation did not settle UI");
        check(QMetaObject::invokeMethod(&cancellingModal,"onRunWorkflow",Qt::DirectConnection),"run again after terminal cancellation");
        for(int i=0;i<15;++i)QCoreApplication::processEvents();pendingComfy(true,path,{});
        check(modalNode->getOutputImagePath()==path.toStdString(),"inspector must project result to node without Apply");
        auto closingNode=Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow,14,0,0);
        closingNode->setProperty("comfy_workflow_json",comfyTarget->getProperty("comfy_workflow_json",""));
        auto closingModal=new UI::ComfyWorkflowModal(closingNode,nullptr,"comfy-document:14");
        check(QMetaObject::invokeMethod(closingModal,"onRunWorkflow",Qt::DirectConnection),"run from closing inspector");
        for(int i=0;i<15;++i)QCoreApplication::processEvents();auto closedCompletion=pendingComfy;delete closingModal;
        UI::ComfyWorkflowModal reopenedModal(closingNode,nullptr,"comfy-document:14");
        check(!reopenedModal.findChild<QPushButton*>("runBtn")->isEnabled(),"reopening must reattach busy UI");
        check(QMetaObject::invokeMethod(&reopenedModal,"onRunWorkflow",Qt::DirectConnection),"invoke busy inspector");
        closedCompletion(true,path,{});
        check(closingNode->getOutputImagePath()==path.toStdString() && reopenedModal.findChild<QPushButton*>("runBtn")->isEnabled(),"closed inspector lost projection or reopened state");

        // === Gemini Chat Node Parity & State Contract Tests ===
        // 1. Persona lookup & prompt extraction
        const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
        check(personas.size() >= 6, "All 6 chat personas must be defined");
        const auto* promptPers = Core::Chat::ChatPersona::findPersona("prompt");
        check(promptPers != nullptr && promptPers->label == "Prompt", "Prompt persona lookup failed");
        check(promptPers->systemPrompt.find("Expert Image Prompt Engineer") != std::string::npos, "Prompt persona instruction mismatch");

        std::string rawReply = "Sure! Here is your Midjourney prompt:\n```prompt\nA majestic cyberpunk dragon with neon wings in rainfall, 8k hyperdetailed\n```\nHope you like it!";
        std::string extractedPrompt = Core::Chat::ChatNodeState::extractPromptBlock(rawReply);
        check(extractedPrompt == "A majestic cyberpunk dragon with neon wings in rainfall, 8k hyperdetailed", "Prompt block extraction failed");

        // 2. ChatNodeState serialization & round-trip
        Core::Chat::ChatNodeState chatState;
        chatState.style = "prompt";
        chatState.model = "pro";
        chatState.useSearch = true;
        chatState.currentInput = "Generate an anime hero";

        Core::Chat::ChatAttachment att1;
        att1.name = "pose.png";
        att1.type = "image/png";
        att1.data = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUg==";
        chatState.attachments.push_back(att1);

        Core::Chat::ChatMessage userMsg;
        userMsg.role = "user";
        userMsg.content = "Create prompt for this character";
        userMsg.images.push_back(att1.data);
        chatState.messages.push_back(userMsg);

        Core::Chat::ChatMessage assistantMsg;
        assistantMsg.role = "model";
        assistantMsg.content = rawReply;
        assistantMsg.groundingSources.push_back("https://example.com/source");
        chatState.messages.push_back(assistantMsg);
        chatState.lastPrompt = extractedPrompt;

        std::string serializedJson = chatState.toJsonString(true);
        Core::Chat::ChatNodeState roundTripState = Core::Chat::ChatNodeState::fromJsonString(serializedJson);
        check(roundTripState.style == "prompt", "Chat style lost in round-trip");
        check(roundTripState.model == "pro", "Chat model lost in round-trip");
        check(roundTripState.useSearch == true, "Chat useSearch lost in round-trip");
        check(roundTripState.currentInput == "Generate an anime hero", "Chat currentInput lost in round-trip");
        check(roundTripState.attachments.size() == 1 && roundTripState.attachments[0].name == "pose.png", "Chat attachments lost");
        check(roundTripState.messages.size() == 2, "Chat messages count lost");
        check(roundTripState.messages[1].groundingSources.size() == 1, "Chat grounding sources lost");
        check(roundTripState.lastPrompt == extractedPrompt, "Chat lastPrompt lost");
        check(roundTripState.getResolvedModelName() == "gemini-2.0-pro-exp-02-05", "Pro model resolution incorrect");

        // 3. GeminiChatService payload construction & response parsing
        auto chatPayload = Services::GeminiChatService::instance().buildChatPayload(chatState);
        check(chatPayload.contains("systemInstruction"), "Chat payload missing systemInstruction");
        check(chatPayload.contains("tools") && chatPayload["tools"].toArray().size() == 1, "Chat payload missing googleSearch tool");
        auto contentTurns = chatPayload["contents"].toArray();
        check(contentTurns.size() == 2, "Chat payload contents turn count mismatch");
        check(contentTurns[0].toObject()["role"].toString() == "user", "User turn role mismatch");
        check(contentTurns[1].toObject()["role"].toString() == "model", "Model turn role mismatch");

        // Test response parsing
        QJsonObject mockResponse;
        QJsonArray mockCandidates;
        QJsonObject candidateObj;
        QJsonObject contentObj;
        QJsonArray partsArr;
        QJsonObject textPart;
        textPart["text"] = QString::fromStdString("Here is another prompt:\n```prompt\nFuturistic city skyline at sunset\n```\n");
        partsArr.append(textPart);
        contentObj["parts"] = partsArr;
        candidateObj["content"] = contentObj;
        QJsonObject mockGMeta;
        QJsonArray gChunks;
        QJsonObject chunkObj;
        QJsonObject webObj;
        webObj["uri"] = "https://gemini.google.com";
        chunkObj["web"] = webObj;
        gChunks.append(chunkObj);
        mockGMeta["groundingChunks"] = gChunks;
        candidateObj["groundingMetadata"] = mockGMeta;
        mockCandidates.append(candidateObj);
        mockResponse["candidates"] = mockCandidates;

        Core::Chat::ChatNodeState testParseState;
        QString chatParseErr;
        bool parseOk = Services::GeminiChatService::instance().parseChatResponse(mockResponse, testParseState, &chatParseErr);
        check(parseOk && chatParseErr.isEmpty(), "Failed to parse mock Gemini chat response");
        check(testParseState.messages.size() == 1, "Response candidate not appended to messages");
        check(testParseState.lastPrompt == "Futuristic city skyline at sunset", "Extracted prompt not set from candidate");
        check(testParseState.messages[0].groundingSources.size() == 1 && testParseState.messages[0].groundingSources[0] == "https://gemini.google.com", "Grounding source not parsed");

        // 4. NodeFactory & Layout Contract for GeminiChat
        auto chatNode = Canvas::NodeFactory::createGeminiChatNode(50, 100.0f, 200.0f);
        check(chatNode != nullptr, "NodeFactory::createGeminiChatNode returned null");
        check(chatNode->getBounds().width == 400.0f && chatNode->getBounds().height == 640.0f, "GeminiChat dimensions must be 400x640");
        check(std::abs(chatNode->getHeaderColor().y - 0.725f) < 0.05f, "GeminiChat header color must be emerald green");
        check(chatNode->findPort("in_query") != nullptr, "GeminiChat missing in_query port");
        check(chatNode->findPort("in_context_image") != nullptr, "GeminiChat missing in_context_image port");
        check(chatNode->findPort("out_response") != nullptr, "GeminiChat missing out_response port");

        auto chatFields = Canvas::NodeLayout::getTextFields(*chatNode);
        check(chatFields.size() == 1 && chatFields[0].fieldKey == "chat_input", "GeminiChat layout field must be chat_input");
        check(chatFields[0].bounds.y() > 500.0f && chatFields[0].bounds.height() < 100.0f, "chat_input must be located inside the composer, not covering node card");

        // 5. Scene serialization with GeminiChat
        Canvas::CanvasScene chatScene;
        chatState.saveToNode(*chatNode);
        chatScene.addEntity(chatNode);
        auto chatData = Serialization::SceneSerializer::serializeToByteArray(chatScene, camera);
        Canvas::CanvasScene loadedChatScene;
        Canvas::CanvasCamera loadedChatCamera;
        bool loadedOk = Serialization::SceneSerializer::deserializeFromByteArray(chatData, loadedChatScene, loadedChatCamera);
        check(loadedOk, "Deserialization of GeminiChat scene failed");
        auto loadedChatNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedChatScene.getEntity(50));
        check(loadedChatNode != nullptr, "Loaded GeminiChat node not found");
        auto loadedState = Core::Chat::ChatNodeState::fromNode(*loadedChatNode);
        check(loadedState.style == "prompt" && loadedState.messages.size() == 2, "GeminiChat state not preserved across scene serialization");

        // 6. Milestone R04 / R05 Contracts: PromptProcessor, Translator, PromptSanitizer
        // PromptProcessor contract
        auto procNode = Canvas::NodeFactory::createPromptProcessorNode(60, 200.0f, 200.0f);
        check(procNode != nullptr, "createPromptProcessorNode returned null");
        check(procNode->getBounds().width == 360.0f && procNode->getBounds().height == 400.0f, "PromptProcessor dimensions must be 360x400");
        check(std::abs(procNode->getHeaderColor().x - 0.388f) < 0.05f, "PromptProcessor header color must be indigo");
        check(procNode->findPort("in_prompt") != nullptr, "PromptProcessor missing in_prompt");
        check(procNode->findPort("out_prompt") != nullptr, "PromptProcessor missing out_prompt");

        Core::Text::PromptProcessorNodeState procState;
        procState.inputPrompt = "Cyberpunk street in rain";
        procState.prompt = "Cyberpunk street in neon rain, raytraced reflections, cinematic lighting";
        procState.safePrompt = true;
        procState.technicalPrompt = true;
        procState.model = "pro";
        procState.saveToNode(*procNode);

        auto parsedProcState = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
        check(parsedProcState.inputPrompt == "Cyberpunk street in rain", "PromptProcessor inputPrompt not preserved");
        check(parsedProcState.prompt == "Cyberpunk street in neon rain, raytraced reflections, cinematic lighting", "PromptProcessor prompt not preserved");
        check(parsedProcState.technicalPrompt == true, "PromptProcessor technicalPrompt flag not preserved");
        check(parsedProcState.model == "pro", "PromptProcessor model not preserved");

        // Translator contract
        auto transNode = Canvas::NodeFactory::createTranslatorNode(61, 300.0f, 300.0f);
        check(transNode != nullptr, "createTranslatorNode returned null");
        check(transNode->getBounds().width == 340.0f && transNode->getBounds().height == 380.0f, "Translator dimensions must be 340x380");
        check(std::abs(transNode->getHeaderColor().z - 0.922f) < 0.05f, "Translator header color must be blue");
        check(transNode->findPort("in_source") != nullptr, "Translator missing in_source");
        check(transNode->findPort("out_translated") != nullptr, "Translator missing out_translated");

        Core::Text::TranslatorNodeState transState;
        transState.inputText = "Космический корабль";
        transState.targetLanguage = "en";
        transState.translatedText = "Spaceship drifting in deep space";
        transState.model = "flash";
        transState.saveToNode(*transNode);

        auto parsedTransState = Core::Text::TranslatorNodeState::fromNode(*transNode);
        check(parsedTransState.inputText == "Космический корабль", "Translator inputText not preserved");
        check(parsedTransState.targetLanguage == "en", "Translator targetLanguage not preserved");
        check(parsedTransState.translatedText == "Spaceship drifting in deep space", "Translator translatedText not preserved");

        // PromptSanitizer contract
        auto sanNode = Canvas::NodeFactory::createPromptSanitizerNode(62, 400.0f, 400.0f);
        check(sanNode != nullptr, "createPromptSanitizerNode returned null");
        check(sanNode->getBounds().width == 300.0f && sanNode->getBounds().height == 220.0f, "PromptSanitizer dimensions must be 300x220");
        check(std::abs(sanNode->getHeaderColor().y - 0.569f) < 0.05f, "PromptSanitizer header color must be cyan");
        check(sanNode->findPort("in_prompt") != nullptr, "PromptSanitizer missing in_prompt");
        check(sanNode->findPort("out_sanitized") != nullptr, "PromptSanitizer missing out_sanitized");

        Core::Text::PromptSanitizerNodeState sanState;
        sanState.sanitizedPrompt = "A serene forest path";
        sanState.saveToNode(*sanNode);

        auto parsedSanState = Core::Text::PromptSanitizerNodeState::fromNode(*sanNode);
        check(parsedSanState.sanitizedPrompt == "A serene forest path", "PromptSanitizer sanitizedPrompt not preserved");

        // Scene round-trip with all text nodes
        Canvas::CanvasScene textScene;
        textScene.addEntity(procNode);
        textScene.addEntity(transNode);
        textScene.addEntity(sanNode);

        auto textData = Serialization::SceneSerializer::serializeToByteArray(textScene, camera);
        Canvas::CanvasScene loadedTextScene;
        Canvas::CanvasCamera loadedTextCamera;
        bool loadedTextOk = Serialization::SceneSerializer::deserializeFromByteArray(textData, loadedTextScene, loadedTextCamera);
        check(loadedTextOk, "Deserialization of text processing scene failed");
        auto loadedProc = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedTextScene.getEntity(60));
        auto loadedTrans = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedTextScene.getEntity(61));
        auto loadedSan = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedTextScene.getEntity(62));
        check(loadedProc && loadedTrans && loadedSan, "Not all text nodes restored from scene");
        check(Core::Text::PromptProcessorNodeState::fromNode(*loadedProc).technicalPrompt == true, "PromptProcessor state not restored from scene");
        check(Core::Text::TranslatorNodeState::fromNode(*loadedTrans).targetLanguage == "en", "Translator state not restored from scene");
        check(Core::Text::PromptSanitizerNodeState::fromNode(*loadedSan).sanitizedPrompt == "A serene forest path", "PromptSanitizer state not restored from scene");

        // 7. Milestone R04 (Pt. 2) & R05 Contracts: PromptAnalyzer, ImageAnalyzer, DataReader, Note, RerouteDot
        // PromptAnalyzer contract
        auto analyzerNode = Canvas::NodeFactory::createPromptAnalyzerNode(70, 500.0f, 500.0f);
        check(analyzerNode != nullptr, "createPromptAnalyzerNode returned null");
        check(analyzerNode->getBounds().width == 360.0f && analyzerNode->getBounds().height == 540.0f, "PromptAnalyzer dimensions must be 360x540");
        check(std::abs(analyzerNode->getHeaderColor().x - 0.549f) < 0.05f, "PromptAnalyzer header color must be violet");
        check(analyzerNode->findPort("in_prompt") != nullptr, "PromptAnalyzer missing in_prompt");
        check(analyzerNode->findPort("out_optimized") != nullptr, "PromptAnalyzer missing out_optimized");
        check(analyzerNode->findPort("out_environment") != nullptr, "PromptAnalyzer missing out_environment");
        check(analyzerNode->findPort("out_characters") != nullptr, "PromptAnalyzer missing out_characters");
        check(analyzerNode->findPort("out_action") != nullptr, "PromptAnalyzer missing out_action");
        check(analyzerNode->findPort("out_emotion") != nullptr, "PromptAnalyzer missing out_emotion");
        check(analyzerNode->findPort("out_style") != nullptr, "PromptAnalyzer missing out_style");

        Core::Text::PromptAnalyzerNodeState analyzerState;
        analyzerState.environment = "A moody rain-soaked alley in Neo-Tokyo";
        analyzerState.characters = {"A detective in a dark trench coat with a cybernetic glowing eye"};
        analyzerState.action = "Smoking a cigarette under flickering neon light";
        analyzerState.emotion = "Melancholy, mysterious, isolated";
        analyzerState.style = "Cinematic film noir, 35mm lens, anamorphic flare";
        analyzerState.softPrompt = true;
        analyzerState.saveToNode(*analyzerNode);

        auto parsedAnalyzerState = Core::Text::PromptAnalyzerNodeState::fromNode(*analyzerNode);
        check(parsedAnalyzerState.environment == "A moody rain-soaked alley in Neo-Tokyo", "PromptAnalyzer environment not preserved");
        check(parsedAnalyzerState.characters.size() == 1 && parsedAnalyzerState.characters[0] == "A detective in a dark trench coat with a cybernetic glowing eye", "PromptAnalyzer characters not preserved");
        check(parsedAnalyzerState.action == "Smoking a cigarette under flickering neon light", "PromptAnalyzer action not preserved");
        check(parsedAnalyzerState.emotion == "Melancholy, mysterious, isolated", "PromptAnalyzer emotion not preserved");
        check(parsedAnalyzerState.style == "Cinematic film noir, 35mm lens, anamorphic flare", "PromptAnalyzer style not preserved");
        check(parsedAnalyzerState.softPrompt == true, "PromptAnalyzer softPrompt flag not preserved");
        check(!parsedAnalyzerState.getCombinedPrompt().empty(), "PromptAnalyzer getCombinedPrompt returned empty");

        // ImageAnalyzer contract
        auto imgAnalyzerNode = Canvas::NodeFactory::createImageAnalyzerNode(71, 600.0f, 600.0f);
        check(imgAnalyzerNode != nullptr, "createImageAnalyzerNode returned null");
        check(imgAnalyzerNode->getBounds().width == 340.0f && imgAnalyzerNode->getBounds().height == 480.0f, "ImageAnalyzer dimensions must be 340x480");
        check(std::abs(imgAnalyzerNode->getHeaderColor().x - 0.851f) < 0.05f, "ImageAnalyzer header color must be amber");
        check(imgAnalyzerNode->findPort("in_image") != nullptr, "ImageAnalyzer missing in_image");
        check(imgAnalyzerNode->findPort("out_description") != nullptr, "ImageAnalyzer missing out_description");
        check(imgAnalyzerNode->findPort("out_tags") != nullptr, "ImageAnalyzer missing out_tags");

        Core::Text::ImageAnalyzerNodeState imgAnalyzerState;
        imgAnalyzerState.imagePath = "path/to/detected_artifact.png";
        imgAnalyzerState.description = "A futuristic city skyline at twilight with flying vehicles";
        imgAnalyzerState.softPrompt = true;
        imgAnalyzerState.saveToNode(*imgAnalyzerNode);

        auto parsedImgAnalyzerState = Core::Text::ImageAnalyzerNodeState::fromNode(*imgAnalyzerNode);
        check(parsedImgAnalyzerState.imagePath == "path/to/detected_artifact.png", "ImageAnalyzer imagePath not preserved");
        check(parsedImgAnalyzerState.description == "A futuristic city skyline at twilight with flying vehicles", "ImageAnalyzer description not preserved");
        check(parsedImgAnalyzerState.softPrompt == true, "ImageAnalyzer softPrompt flag not preserved");

        // DataReader contract
        auto dataReaderNode = Canvas::NodeFactory::createDataReaderNode(72, 700.0f, 700.0f);
        check(dataReaderNode != nullptr, "createDataReaderNode returned null");
        check(dataReaderNode->getBounds().width == 360.0f && dataReaderNode->getBounds().height == 420.0f, "DataReader dimensions must be 360x420");
        check(std::abs(dataReaderNode->getHeaderColor().y - 0.600f) < 0.05f, "DataReader header color must be teal");
        check(dataReaderNode->findPort("in_data") != nullptr, "DataReader missing in_data");
        check(dataReaderNode->findPort("out_text") != nullptr, "DataReader missing out_text");
        check(dataReaderNode->findPort("out_images") != nullptr, "DataReader missing out_images");

        Core::Text::DataReaderNodeState dataReaderState;
        dataReaderState.text = "Extracted data content for node pipeline";
        dataReaderState.images = {"img1.png", "img2.png"};
        dataReaderState.selectedImageIndex = 1;
        dataReaderState.saveToNode(*dataReaderNode);

        auto parsedDataReaderState = Core::Text::DataReaderNodeState::fromNode(*dataReaderNode);
        check(parsedDataReaderState.text == "Extracted data content for node pipeline", "DataReader text not preserved");
        check(parsedDataReaderState.images.size() == 2, "DataReader images count not preserved");
        check(parsedDataReaderState.selectedImageIndex == 1, "DataReader selectedImageIndex not preserved");

        // Note contract
        auto noteNode = Canvas::NodeFactory::createNoteNode(73, 800.0f, 800.0f);
        check(noteNode != nullptr, "createNoteNode returned null");
        check(noteNode->getBounds().width == 340.0f && noteNode->getBounds().height == 360.0f, "Note dimensions must be 340x360");
        check(std::abs(noteNode->getHeaderColor().x - 0.840f) < 0.05f, "Note header color must be goldenrod");
        check(noteNode->findPort("in_prompt_data") != nullptr, "Note missing in_prompt_data");
        check(noteNode->findPort("out_note") != nullptr, "Note missing out_note");

        Core::Text::NoteNodeState noteState;
        noteState.text = "Documentation: connect image analyzer output to prompt processor for best results";
        noteState.activeTab = "reference";
        Core::Text::NoteReferenceItem refItem;
        refItem.id = "ref_1";
        refItem.image = "thumb.png";
        refItem.caption = "Lighting reference";
        noteState.references.push_back(refItem);
        noteState.saveToNode(*noteNode);

        auto parsedNoteState = Core::Text::NoteNodeState::fromNode(*noteNode);
        check(parsedNoteState.text == "Documentation: connect image analyzer output to prompt processor for best results", "Note text not preserved");
        check(parsedNoteState.activeTab == "reference", "Note activeTab not preserved");
        check(parsedNoteState.references.size() == 1 && parsedNoteState.references[0].caption == "Lighting reference", "Note references not preserved");

        // RerouteDot contract
        auto rerouteNode = Canvas::NodeFactory::createRerouteDotNode(74, 900.0f, 900.0f);
        check(rerouteNode != nullptr, "createRerouteDotNode returned null");
        check(rerouteNode->getBounds().width == 36.0f && rerouteNode->getBounds().height == 36.0f, "RerouteDot dimensions must be 36x36");
        check(rerouteNode->findPort("in") != nullptr, "RerouteDot missing in port");
        check(rerouteNode->findPort("out") != nullptr, "RerouteDot missing out port");

        // Scene round-trip with all R04 Pt.2 and R05 nodes
        Canvas::CanvasScene r04r05Scene;
        r04r05Scene.addEntity(analyzerNode);
        r04r05Scene.addEntity(imgAnalyzerNode);
        r04r05Scene.addEntity(dataReaderNode);
        r04r05Scene.addEntity(noteNode);
        r04r05Scene.addEntity(rerouteNode);

        auto r04r05Data = Serialization::SceneSerializer::serializeToByteArray(r04r05Scene, camera);
        Canvas::CanvasScene loadedR04R05Scene;
        Canvas::CanvasCamera loadedR04R05Camera;
        bool loadedR04R05Ok = Serialization::SceneSerializer::deserializeFromByteArray(r04r05Data, loadedR04R05Scene, loadedR04R05Camera);
        check(loadedR04R05Ok, "Deserialization of R04/R05 scene failed");
        auto loadedAnalyzer = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(70));
        auto loadedImgAnalyzer = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(71));
        auto loadedDataReader = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(72));
        auto loadedNote = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(73));
        auto loadedReroute = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR04R05Scene.getEntity(74));
        check(loadedAnalyzer && loadedImgAnalyzer && loadedDataReader && loadedNote && loadedReroute, "Not all R04/R05 nodes restored from scene");

        check(Core::Text::PromptAnalyzerNodeState::fromNode(*loadedAnalyzer).environment == "A moody rain-soaked alley in Neo-Tokyo", "Restored PromptAnalyzer environment mismatch");
        check(Core::Text::ImageAnalyzerNodeState::fromNode(*loadedImgAnalyzer).description == "A futuristic city skyline at twilight with flying vehicles", "Restored ImageAnalyzer description mismatch");
        check(Core::Text::DataReaderNodeState::fromNode(*loadedDataReader).images.size() == 2, "Restored DataReader images mismatch");
        check(Core::Text::NoteNodeState::fromNode(*loadedNote).references.size() == 1, "Restored Note references mismatch");

        // Milestone R06: PromptSequenceEditor contract
        auto seqNode = Canvas::NodeFactory::createPromptSequenceEditorNode(75, 1000.0f, 1000.0f);
        check(seqNode != nullptr, "createPromptSequenceEditorNode returned null");
        check(seqNode->getBounds().width == 380.0f && seqNode->getBounds().height == 480.0f, "PromptSequenceEditor dimensions must be 380x480");
        check(std::abs(seqNode->getHeaderColor().x - 0.659f) < 0.05f, "PromptSequenceEditor header color must be fuchsia");
        check(seqNode->findPort("in_sequence") != nullptr, "PromptSequenceEditor missing in_sequence");
        check(seqNode->findPort("in_prompt") != nullptr, "PromptSequenceEditor missing in_prompt");
        check(seqNode->findPort("out_sequence") != nullptr, "PromptSequenceEditor missing out_sequence");
        check(seqNode->findPort("out_prompt_data") != nullptr, "PromptSequenceEditor missing out_prompt_data");
        check(seqNode->findPort("out_all_data") != nullptr, "PromptSequenceEditor missing out_all_data");

        Core::Sequence::PromptSequenceEditorNodeState seqState;
        seqState.instruction = "Apply cinematic moody lighting across all scenes";
        seqState.styleOverride = "Cyberpunk Neo-Noir";
        seqState.model = "gemini-2.5-pro";
        seqState.targetLanguage = "en";
        Core::Sequence::PromptSequenceItem sceneItem1;
        sceneItem1.sceneNumber = 1;
        sceneItem1.sceneTitle = "Opening shot";
        sceneItem1.prompt = "Wide shot of wet street with reflections";
        sceneItem1.videoPrompt = "Slow pan down from skyscraper to street";
        seqState.addSourcePrompt(sceneItem1);
        Core::Sequence::PromptSequenceItem sceneItem2;
        sceneItem2.sceneNumber = 2;
        sceneItem2.sceneTitle = "Character intro";
        sceneItem2.prompt = "Close up on detective holding umbrella";
        seqState.addSourcePrompt(sceneItem2);
        seqState.saveToNode(*seqNode);

        auto parsedSeqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*seqNode);
        check(parsedSeqState.instruction == "Apply cinematic moody lighting across all scenes", "PromptSequenceEditor instruction not preserved");
        check(parsedSeqState.styleOverride == "Cyberpunk Neo-Noir", "PromptSequenceEditor styleOverride not preserved");
        check(parsedSeqState.sourcePrompts.size() == 2, "PromptSequenceEditor sourcePrompts count not preserved");
        check(parsedSeqState.sourcePrompts[0].prompt == "Wide shot of wet street with reflections", "PromptSequenceEditor scene prompt not preserved");
        check(parsedSeqState.getCombinedSourcePrompts().find("Wide shot") != std::string::npos, "PromptSequenceEditor combined source prompts mismatch");

        // Milestone R06: ImageSequenceGenerator contract
        auto imgSeqNode = Canvas::NodeFactory::createImageSequenceGeneratorNode(76, 1100.0f, 1100.0f);
        check(imgSeqNode != nullptr, "createImageSequenceGeneratorNode returned null");
        check(imgSeqNode->getBounds().width == 400.0f && imgSeqNode->getBounds().height == 520.0f, "ImageSequenceGenerator dimensions must be 400x520");
        check(std::abs(imgSeqNode->getHeaderColor().x - 0.882f) < 0.05f, "ImageSequenceGenerator header color must be rose");
        check(imgSeqNode->findPort("in_prompts") != nullptr, "ImageSequenceGenerator missing in_prompts");
        check(imgSeqNode->findPort("in_images") != nullptr, "ImageSequenceGenerator missing in_images");
        check(imgSeqNode->findPort("out_images") != nullptr, "ImageSequenceGenerator missing out_images");
        check(imgSeqNode->findPort("out_prompts") != nullptr, "ImageSequenceGenerator missing out_prompts");
        check(imgSeqNode->findPort("out_data") != nullptr, "ImageSequenceGenerator missing out_data");

        Core::Sequence::ImageSequenceGeneratorNodeState imgSeqState;
        imgSeqState.model = "imagen-3.0-generate-002";
        imgSeqState.aspectRatio = "16:9";
        imgSeqState.resolution = "2K";
        imgSeqState.autoCrop169 = true;
        Core::Sequence::ImageSequenceItem frame1;
        frame1.frameNumber = 1;
        frame1.sceneTitle = "Scene 1: Establishing";
        frame1.prompt = "Futuristic city street at dusk";
        frame1.imagePath = "path/to/frame1.png";
        imgSeqState.addFrame(frame1);
        Core::Sequence::ImageSequenceItem frame2;
        frame2.frameNumber = 2;
        frame2.sceneTitle = "Scene 2: Alleyway";
        frame2.prompt = "Dark alley with neon sign flickering";
        frame2.imagePath = "path/to/frame2.png";
        imgSeqState.addFrame(frame2);
        Core::Sequence::SequenceCharacterConcept concept1;
        concept1.id = "concept_hero";
        concept1.name = "Detective Miller";
        concept1.prompt = "weathered man in trench coat";
        imgSeqState.concepts.push_back(concept1);
        imgSeqState.saveToNode(*imgSeqNode);

        auto parsedImgSeqState = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*imgSeqNode);
        check(parsedImgSeqState.model == "imagen-3.0-generate-002", "ImageSequenceGenerator model not preserved");
        check(parsedImgSeqState.aspectRatio == "16:9", "ImageSequenceGenerator aspectRatio not preserved");
        check(parsedImgSeqState.autoCrop169, "ImageSequenceGenerator autoCrop169 not preserved");
        check(parsedImgSeqState.frames.size() == 2, "ImageSequenceGenerator frames count not preserved");
        check(parsedImgSeqState.concepts.size() == 1 && parsedImgSeqState.concepts[0].name == "Detective Miller", "ImageSequenceGenerator concepts not preserved");
        check(parsedImgSeqState.getGeneratedImagePaths().size() == 2, "ImageSequenceGenerator generated image paths count mismatch");

        // Scene round-trip for R06 sequence nodes
        Canvas::CanvasScene r06Scene;
        r06Scene.addEntity(seqNode);
        r06Scene.addEntity(imgSeqNode);

        auto r06Data = Serialization::SceneSerializer::serializeToByteArray(r06Scene, camera);
        Canvas::CanvasScene loadedR06Scene;
        Canvas::CanvasCamera loadedR06Camera;
        bool loadedR06Ok = Serialization::SceneSerializer::deserializeFromByteArray(r06Data, loadedR06Scene, loadedR06Camera);
        check(loadedR06Ok, "Deserialization of R06 scene failed");

        auto loadedSeq = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR06Scene.getEntity(75));
        auto loadedImgSeq = std::dynamic_pointer_cast<Canvas::NodeEntity>(loadedR06Scene.getEntity(76));
        check(loadedSeq && loadedImgSeq, "Not all R06 nodes restored from scene");

        auto restoredSeqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*loadedSeq);
        check(restoredSeqState.instruction == "Apply cinematic moody lighting across all scenes", "Restored PromptSequenceEditor instruction mismatch");
        check(restoredSeqState.sourcePrompts.size() == 2, "Restored PromptSequenceEditor sourcePrompts mismatch");

        auto restoredImgSeqState = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*loadedImgSeq);
        check(restoredImgSeqState.frames.size() == 2, "Restored ImageSequenceGenerator frames mismatch");
        check(restoredImgSeqState.concepts.size() == 1, "Restored ImageSequenceGenerator concepts mismatch");

        // R08: per-file batch transforms, apply/reset, divider geometry and durable output identities.
        QImage batchFixture(120,80,QImage::Format_RGB32);batchFixture.fill(Qt::red);
        const auto batchA=dir.path()+"/batchA.png",batchB=dir.path()+"/batchB.png";
        batchFixture.save(batchA);batchFixture.fill(Qt::blue);batchFixture.save(batchB);
        auto batchInput=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput,79,0,0);
        batchInput->setBatchFiles({batchA.toStdString(),batchB.toStdString()});batchInput->setImageInputMode(4);batchInput->setBatchSubMode(1);batchInput->setIndividualGridSettings(true);batchInput->setIncludeOriginal(false);
        batchInput->setSelectedBatchIndex(0);batchInput->setGridRows(1);batchInput->setGridCols(1);batchInput->setCropBounds(0,0,0.5f,1);
        batchInput->setSelectedBatchIndex(1);batchInput->setGridRows(1);batchInput->setGridCols(2);batchInput->setCropBounds(0,0,1,1);
        auto batchSlices=Services::ImageInputService::prepare(*batchInput,dir.path()+"/owned-inputs");
        check(batchSlices.error.isEmpty() && batchSlices.frames.size()==3,"Batch grid did not apply each file's settings");
        check(QImage(batchSlices.frames[0].path).size()==QSize(60,80) && QImage(batchSlices.frames[2].path).size()==QSize(60,80),"Batch per-file crop dimensions lost");
        const auto retainedSlice=batchSlices.frames[0].path;
        batchInput->setSelectedBatchIndex(0);batchInput->applyCurrentGridToAll();
        batchSlices=Services::ImageInputService::prepare(*batchInput,dir.path()+"/owned-inputs");
        check(batchSlices.frames.size()==2,"Apply current grid to all did not update actual transforms");
        batchInput->resetGridForAll();batchSlices=Services::ImageInputService::prepare(*batchInput,dir.path()+"/owned-inputs");
        check(batchSlices.frames.size()==8 && QImage(retainedSlice).size()==QSize(60,80),"Reset-all failed or subsequent run overwrote historical slice");
        batchInput->setImageInputMode(3);batchInput->setImagePathA(batchA.toStdString());batchInput->setGridRows(1);batchInput->setGridCols(2);batchInput->setCustomDividersEnabled(true);batchInput->setImageInputSetting("grid_col_dividers","[0.25]");
        auto customSlices=Services::ImageInputService::prepare(*batchInput,dir.path()+"/owned-inputs");
        check(customSlices.frames.size()==2 && QImage(customSlices.frames[0].path).width()==30 && QImage(customSlices.frames[1].path).width()==90,"Custom divider ignored by actual slicing");
        batchInput->setBorderThicknessEnabled(true);batchInput->setImageInputSetting("grid_border_width","4");
        auto borderSlices=Services::ImageInputService::prepare(*batchInput,dir.path()+"/owned-inputs");
        check(QImage(borderSlices.frames[0].path).width()==28 && QImage(borderSlices.frames[1].path).width()==88,"Grid gutters not applied to outputs");
        batchInput->setImagePathA(dir.path().toStdString()+"/missing.png");
        check(!Services::ImageInputService::prepare(*batchInput,dir.path()+"/owned-inputs").error.isEmpty(),"Missing batch source silently omitted");

        batchInput->setImagePathA(batchA.toStdString());batchInput->setImageInputMode(4);batchInput->setSelectedBatchIndex(1);
        Canvas::CanvasScene batchDocument;batchDocument.addEntity(batchInput);batchDocument.select(batchInput->getId());
        const auto copiedBatch=Serialization::SceneSerializer::serializeSelected(batchDocument);
        Canvas::CanvasScene pastedBatchScene;const auto pastedBatch=Serialization::SceneSerializer::pasteFromByteArray(copiedBatch,pastedBatchScene);
        check(pastedBatch.size()==1,"Batch clipboard paste failed");
        auto pastedInput=std::dynamic_pointer_cast<Canvas::NodeEntity>(pastedBatch.front());
        check(pastedInput && pastedInput->getBatchFiles()==batchInput->getBatchFiles() && pastedInput->getSelectedBatchIndex()==1 && pastedInput->getProperty("batch_file_settings")==batchInput->getProperty("batch_file_settings"),"Clipboard dropped batch files, selection or per-file settings");
        Canvas::CanvasScene reopenedBatch;Canvas::CanvasCamera batchCamera;
        check(Serialization::SceneSerializer::deserializeFromByteArray(Serialization::SceneSerializer::serializeToByteArray(batchDocument,batchCamera),reopenedBatch,batchCamera),"Batch document round trip failed");
        auto reopenedInput=std::dynamic_pointer_cast<Canvas::NodeEntity>(reopenedBatch.getEntity(79));
        check(reopenedInput && reopenedInput->getBatchFiles().size()==2 && reopenedInput->getSelectedBatchIndex()==1,"Native document lost batch sources/selection");
        Canvas::CanvasScene workerScene;auto workerInput=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput,80,0,0);
        workerInput->setImagePathA(batchA.toStdString());workerScene.addEntity(workerInput);
        bool workerFinished=false,workerOK=true;
        Services::GraphExecutionEngine::instance().executeGraph(workerScene,[&](bool ok,const QString&){workerFinished=true;workerOK=ok;},"input-worker",80);
        check(!workerFinished,"Local image transform blocked the graph caller instead of dispatching background work");
        workerScene.removeEntity(80);auto workerReplacement=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput,80,0,0);workerScene.addEntity(workerReplacement);
        QElapsedTimer workerWait;workerWait.start();while(!workerFinished && workerWait.elapsed()<3000){QCoreApplication::processEvents();QThread::msleep(1);}
        check(workerFinished && !workerOK && workerReplacement->getGeneratedSlicePaths().empty(),"Background slice result leaked into a replacement node");

        // Milestone R07: AI ImageEditor provider selection & parity contracts
        auto editorR07 = Canvas::NodeFactory::createImageEditorNode(77, 1200.0f, 1200.0f);
        editorR07->setContentText("Futuristic cyberpunk city skyline");
        editorR07->setEditorInputImages({path.toStdString()});
        editorR07->setEditorInputImagesB({"ref_b.png"});

        // 1. Provider routing in plan
        editorR07->setProperty("provider", "comfy-local");
        auto missingWorkflowPlan=Services::ImageEditorPlan::build(*editorR07,{},"test_doc");
        check(!missingWorkflowPlan.error.isEmpty() && missingWorkflowPlan.frames.isEmpty(),"Unconfigured Comfy editor admitted to queue");
        editorR07->setProperty("comfy_workflow_json",R"({"1":{"class_type":"LoadImage","inputs":{"image":"a.png"}},"2":{"class_type":"LoadImage","inputs":{"image":"b.png"}},"3":{"class_type":"CLIPTextEncode","inputs":{"text":"Original"}},"9":{"class_type":"PreviewImage","inputs":{"images":["1",0]}}})");
        editorR07->setProperty("comfy_image_bindings",R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"2","input":"image"}})");
        editorR07->setProperty("comfy_prompt_binding_node","3");editorR07->setProperty("comfy_prompt_binding_input","text");
        editorR07->setProperty("comfy_server_url","http://127.0.0.1:9191/proxy");
        auto comfyPlan = Services::ImageEditorPlan::build(*editorR07, {}, "test_doc");
        check(comfyPlan.error.isEmpty(), "Comfy plan failed to build");
        check(comfyPlan.frames.first().request.provider == "comfy-local", "ImageEditorPlan did not propagate comfy-local provider");
        const auto& prepared=comfyPlan.frames.first().request;
        check(prepared.providerOptions["workflow"].toObject().size()==4 && prepared.providerOptions["outputNodes"].toArray().contains("9"),"Editor omitted workflow/output selection");
        check(prepared.imageRoles["a"]==QStringList{path} && prepared.imageRoles["b"]==QStringList{"ref_b.png"},"Editor flattened A/B roles");
        check(prepared.providerOptions["serverUrl"].toString()=="http://127.0.0.1:9191/proxy/" && prepared.providerOptions["promptBinding"].toObject()["nodeId"]=="3","Editor omitted endpoint/prompt binding");
        editorR07->setProperty("comfy_image_bindings",R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"1","input":"image"}})");
        check(!Services::ImageEditorPlan::build(*editorR07,{},"test_doc").error.isEmpty(),"Colliding A/B bindings accepted");
        editorR07->setProperty("comfy_image_bindings",R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"2","input":"image"}})");
        editorR07->setBatchApiMode(true);
        check(!Services::ImageEditorPlan::build(*editorR07,{},"test_doc").error.isEmpty(),"Comfy admitted to Gemini Batch API");
        editorR07->setBatchApiMode(false);
        editorR07->setProperty("comfy_use_workflow_prompt","true");editorR07->setContentText("");
        check(Services::ImageEditorPlan::build(*editorR07,{},"test_doc").error.isEmpty(),"Workflow-owned prompt incorrectly requires editor text");
        editorR07->setContentText("Futuristic cyberpunk city skyline");
        UI::ComfyWorkflowModal editorSettings(editorR07);
        check(editorSettings.windowTitle().contains("Provider Settings"),"Image editor configured as independent workflow runner");
        QMetaObject::invokeMethod(&editorSettings,"onApplyAndClose",Qt::DirectConnection);
        check(editorR07->getEditorInputImagesB()==std::vector<std::string>{"ref_b.png"} && editorR07->getContentText()=="Futuristic cyberpunk city skyline","Provider settings overwrote node-owned input state");
        // Exercise the actual editor -> graph -> shared provider boundary, not just factory defaults.
        imageService.registerResultProvider("comfy-local",[&](const Services::ImageRequest& r,Services::ImageExecutionService::ResultDone done){capturedComfy=r;pendingComfyResult=done;return Services::GenerationQueue::Cancel{};});
        Canvas::CanvasScene editorComfyScene;editorComfyScene.addEntity(editorR07);
        bool editorComfyDone=false;
        Services::GraphExecutionEngine::instance().executeGraph(editorComfyScene,[&](bool ok,const QString& message){if(!ok)throw std::runtime_error(message.toStdString());editorComfyDone=true;},"editor-comfy-test",77);
        pendingComfyResult={};for(int i=0;i<15;++i)QCoreApplication::processEvents();
        check(bool(pendingComfyResult) && capturedComfy.providerOptions["workflow"].toObject().size()==4 && capturedComfy.imageRoles["b"]==QStringList{"ref_b.png"},"Native editor dispatch omitted executable Comfy configuration");
        Services::ImageResult editorResult;editorResult.paths={path};pendingComfyResult(true,editorResult,{});
        check(editorComfyDone && !editorR07->isGenerating() && editorR07->getEditorOutputImages().front()==path.toStdString(),"Comfy editor completion failed to project to node");
        auto galleryNode=Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageViewer,78,0,0);
        galleryNode->setGalleryIndex(100);galleryNode->setGallerySources({path.toStdString(),semicolonPath.toStdString()});
        check(galleryNode->getGalleryIndex()==1,"Gallery retained invalid selection after source replacement");
        galleryNode->cycleGallery(-1001);check(galleryNode->getGalleryIndex()==0,"Gallery negative navigation produced invalid index");
        galleryNode->setGallerySources({});check(galleryNode->getGallerySources().empty() && galleryNode->getImagePathA().empty(),"Cleared gallery resurrected previous image");

        editorR07->setProperty("provider", "gemini");
        auto geminiPlan = Services::ImageEditorPlan::build(*editorR07, {}, "test_doc");
        check(geminiPlan.frames.first().request.provider == "gemini", "ImageEditorPlan did not propagate gemini provider");

        // 2. Upstream sequence prompt sync test
        Services::EditorInputs seqInputs;
        Core::Sequence::PromptSequenceEditorNodeState upstreamSeq;
        upstreamSeq.addSourcePrompt(1, "Scene 1: Rainy alley");
        upstreamSeq.addSourcePrompt(2, "Scene 2: Neon bridge");
        Services::ImageEditorPlan::addPromptInput(seqInputs, QString::fromStdString(upstreamSeq.toJsonString()));
        check(seqInputs.framePrompts.size() == 2, "ImageEditorPlan failed to extract upstream sequence prompts");
        check(seqInputs.framePrompts[0] == "Scene 1: Rainy alley", "Synced frame prompt 0 mismatch");
        check(seqInputs.framePrompts[1] == "Scene 2: Neon bridge", "Synced frame prompt 1 mismatch");

        // 3. Note export contract for ImageEditor
        Core::Text::NoteNodeState noteExportState;
        noteExportState.text = "References from ImageEditor (Generated Outputs)";
        noteExportState.activeTab = "reference";
        Core::Text::NoteReferenceItem ref1;
        ref1.id = "out_ref_1";
        ref1.image = path.toStdString();
        ref1.caption = "Frame #1 Output";
        noteExportState.references.push_back(ref1);
        auto noteNodeR07 = Canvas::NodeFactory::createNoteNode(78, 1600.0f, 1200.0f);
        noteExportState.saveToNode(*noteNodeR07);
        auto parsedNoteExport = Core::Text::NoteNodeState::fromNode(*noteNodeR07);
        check(parsedNoteExport.references.size() == 1, "ImageEditor Note export references count mismatch");
        check(parsedNoteExport.references[0].caption == "Frame #1 Output", "ImageEditor Note export caption mismatch");

        // 4. R08 Frame subdivision contract
        auto framesNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 90, 0, 0);
        Canvas::NodeEntity::FrameItem fItem;
        fItem.rect = QRectF(0.0, 0.0, 1.0, 1.0);
        fItem.name = "sub_frame";
        fItem.cols = 2;
        fItem.rows = 3;
        framesNode->setFrameItems({ fItem });
        auto subSlices = framesNode->computeFrameSliceRects();
        check(subSlices.size() == 6, "Frame subdivision failed to compute 2x3=6 subcells");
        check(subSlices[0].second == "sub_frame_r1c1", "Subcell naming mismatch");
        check(subSlices[5].second == "sub_frame_r3c2", "Subcell naming mismatch");
        check(std::abs(subSlices[0].first.width() - 0.5) < 1e-4 && std::abs(subSlices[0].first.height() - 1.0/3.0) < 1e-4, "Subcell geometry mismatch");

        // 5. R08 Frame layout and aspect presets
        framesNode->applyFramesPresetLayout(2, 2);
        check(framesNode->getFrameItems().size() == 4, "applyFramesPresetLayout 2x2 failed");
        check(framesNode->getSelectedFrameIndex() == 0, "preset layout did not reset selection to 0");
        framesNode->applyAspectToSelectedFrame("16:9");
        auto itemsAfterAspect = framesNode->getFrameItems();
        check(std::abs(itemsAfterAspect[0].rect.height() - (itemsAfterAspect[0].rect.width() * 9.0 / 16.0)) < 1e-4, "applyAspectToSelectedFrame 16:9 mismatch");

        // 6. R08 Grid selectedCells filtering
        auto gridNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 91, 0, 0);
        gridNode->setImageInputMode(3);
        gridNode->setGridRows(2);
        gridNode->setGridCols(2);
        auto allGridSlices = gridNode->computeGridSliceRects();
        check(allGridSlices.size() == 4, "Unfiltered grid should produce 4 slices");

        // Select only cells #0 and #3
        gridNode->setSelectedGridCells({ 0, 3 });
        check(gridNode->isGridCellSelected(0) && !gridNode->isGridCellSelected(1) && gridNode->isGridCellSelected(3), "isGridCellSelected mismatch");
        auto filteredGridSlices = gridNode->computeGridSliceRects();
        check(filteredGridSlices.size() == 2, "computeGridSliceRects failed to filter by selectedCells");
        check(filteredGridSlices[0].second == "r1c1" && filteredGridSlices[1].second == "r2c2", "Filtered slice names mismatch");

        // Toggle cell selection
        gridNode->toggleGridCellSelected(1);
        check(gridNode->isGridCellSelected(1), "toggleGridCellSelected failed to enable cell 1");
        gridNode->clearSelectedGridCells();
        check(gridNode->computeGridSliceRects().size() == 4, "clearSelectedGridCells failed to restore all 4 cells");

        // 7. R09 PortDataType::Model3D contract
        check(Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Model3D, Canvas::PortDataType::Model3D), "Model3D <-> Model3D should be compatible");
        check(Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Model3D, Canvas::PortDataType::Any), "Model3D <-> Any should be compatible");
        check(Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Any, Canvas::PortDataType::Model3D), "Any <-> Model3D should be compatible");
        check(!Canvas::NodePort::areDataTypesCompatible(Canvas::PortDataType::Model3D, Canvas::PortDataType::Image), "Model3D <-> Image should NOT be compatible");

        // 8. R09 ThreeDGenerator Node Factory & Port Configuration
        auto gen3d = Canvas::NodeFactory::createThreeDGeneratorNode(101, 100.0f, 200.0f);
        check(gen3d != nullptr, "createThreeDGeneratorNode returned null");
        check(gen3d->getKind() == Canvas::NodeKind::ThreeDGenerator, "ThreeDGenerator kind mismatch");
        check(gen3d->getBounds().width == 420.0f && gen3d->getBounds().height == 480.0f, "ThreeDGenerator bounds mismatch");
        auto* meshPort = gen3d->findPort("out_mesh");
        check(meshPort != nullptr && meshPort->dataType == Canvas::PortDataType::Model3D, "out_mesh port must be Model3D");
        auto* renderPort = gen3d->findPort("out_rendered");
        check(renderPort != nullptr && renderPort->dataType == Canvas::PortDataType::Image, "out_rendered port must be Image");
        check(gen3d->findPort("in_front") != nullptr, "in_front port missing");
        check(gen3d->findPort("in_left") != nullptr, "in_left port missing");
        check(gen3d->findPort("in_back") != nullptr, "in_back port missing");
        check(gen3d->findPort("in_right") != nullptr, "in_right port missing");
        check(gen3d->getProperty("threed_mode") == "multiview_to_3d", "default mode must be multiview_to_3d");

        // 9. R09 ThreeDViewer Node Factory & Port Configuration
        auto view3d = Canvas::NodeFactory::createThreeDViewerNode(102, 300.0f, 400.0f);
        check(view3d != nullptr, "createThreeDViewerNode returned null");
        check(view3d->getKind() == Canvas::NodeKind::ThreeDViewer, "ThreeDViewer kind mismatch");
        check(view3d->getBounds().width == 420.0f && view3d->getBounds().height == 480.0f, "ThreeDViewer bounds mismatch");
        auto* inModelPort = view3d->findPort("in_model");
        check(inModelPort != nullptr && inModelPort->dataType == Canvas::PortDataType::Model3D, "in_model port must be Model3D");
        auto* outModelPort = view3d->findPort("out_model");
        check(outModelPort != nullptr && outModelPort->dataType == Canvas::PortDataType::Model3D, "out_model port must be Model3D");
        auto* outSnapshotPort = view3d->findPort("out_snapshot");
        check(outSnapshotPort != nullptr && outSnapshotPort->dataType == Canvas::PortDataType::Image, "out_snapshot port must be Image");

        // 10. R09 SceneSerializer serialization & deserialization round-trip
        Canvas::CanvasScene r09Scene;
        Canvas::CanvasCamera r09Camera;
        view3d->setProperty("threed_bg", "#000000");
        view3d->setProperty("threed_wireframe", "true");
        view3d->setProperty("threed_yaw", "45.0");
        r09Scene.addEntity(gen3d);
        r09Scene.addEntity(view3d);
        auto serializedR09 = Serialization::SceneSerializer::serializeToByteArray(r09Scene, r09Camera);
        Canvas::CanvasScene deserializedR09;
        Canvas::CanvasCamera deserializedCamera;
        check(Serialization::SceneSerializer::deserializeFromByteArray(serializedR09, deserializedR09, deserializedCamera), "R09 scene deserialization failed");
        auto restoredGen3d = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedR09.getEntity(101));
        auto restoredView3d = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedR09.getEntity(102));
        check(restoredGen3d != nullptr && restoredGen3d->getKind() == Canvas::NodeKind::ThreeDGenerator, "ThreeDGenerator not restored");
        check(restoredView3d != nullptr && restoredView3d->getKind() == Canvas::NodeKind::ThreeDViewer, "ThreeDViewer not restored");
        check(restoredView3d->getProperty("threed_bg") == "#000000", "ThreeDViewer threed_bg lost");
        check(restoredView3d->getProperty("threed_wireframe") == "true", "ThreeDViewer threed_wireframe lost");
        check(restoredView3d->findPort("in_model") != nullptr && restoredView3d->findPort("in_model")->dataType == Canvas::PortDataType::Model3D, "restored in_model port is not Model3D");

        // 11. R10 BatchPrepare Node Factory & Port Configuration
        auto batchNode = Canvas::NodeFactory::createBatchPrepareNode(103, 50.0f, 60.0f);
        check(batchNode != nullptr, "createBatchPrepareNode returned null");
        check(batchNode->getKind() == Canvas::NodeKind::BatchPrepare, "BatchPrepare kind mismatch");
        check(batchNode->getBounds().width == 680.0f && batchNode->getBounds().height == 480.0f, "BatchPrepare bounds mismatch");
        check(batchNode->findPort("in_image") != nullptr && batchNode->findPort("in_image")->dataType == Canvas::PortDataType::Image, "in_image must be Image");
        check(batchNode->findPort("in_images") != nullptr && batchNode->findPort("in_images")->dataType == Canvas::PortDataType::Any, "in_images must be Any");
        check(batchNode->findPort("out_front") != nullptr && batchNode->findPort("out_front")->dataType == Canvas::PortDataType::Image, "out_front must be Image");
        check(batchNode->findPort("out_back") != nullptr && batchNode->findPort("out_back")->dataType == Canvas::PortDataType::Image, "out_back must be Image");
        check(batchNode->findPort("out_left") != nullptr && batchNode->findPort("out_left")->dataType == Canvas::PortDataType::Image, "out_left must be Image");
        check(batchNode->findPort("out_right") != nullptr && batchNode->findPort("out_right")->dataType == Canvas::PortDataType::Image, "out_right must be Image");
        check(batchNode->findPort("out_multiview") != nullptr && batchNode->findPort("out_multiview")->dataType == Canvas::PortDataType::Any, "out_multiview must be Any");
        check(batchNode->findPort("out_mesh") != nullptr && batchNode->findPort("out_mesh")->dataType == Canvas::PortDataType::Model3D, "out_mesh must be Model3D");
        check(batchNode->findPort("out_zip") != nullptr && batchNode->findPort("out_zip")->dataType == Canvas::PortDataType::Flow, "out_zip must be Flow");

        // 12. R10 BatchPrepareNodeState Logic (presets, slicing, packs)
        Core::Batch::BatchPrepareNodeState bpState;
        bpState.assetBaseName = "HeroWarrior";
        bpState.gridConfig.applyPreset("2x2");
        check(bpState.gridConfig.cols == 2 && bpState.gridConfig.rows == 2, "2x2 preset failed");
        auto rects2x2 = bpState.computeSliceRects(1000, 1000);
        check(rects2x2.size() == 4, "2x2 slice rect count must be 4");

        bpState.gridConfig.applyPreset("1x4");
        check(bpState.gridConfig.cols == 4 && bpState.gridConfig.rows == 1, "1x4 preset failed");
        auto rects1x4 = bpState.computeSliceRects(1000, 250);
        check(rects1x4.size() == 4, "1x4 slice rect count must be 4");

        bpState.activeViews.front = "test_front.png";
        bpState.activeViews.back = "test_back.png";
        bpState.activeViews.left = "test_left.png";
        bpState.activeViews.right = "test_right.png";
        bpState.addPackFromActiveViews();
        check(bpState.packs.size() == 1, "pack creation failed");
        check(bpState.packs[0].name.startsWith("HeroWarrior"), "pack name should start with base name");
        check(bpState.packs[0].views.front == "test_front.png", "pack front view mismatch");

        bpState.duplicatePack(bpState.packs[0].id);
        check(bpState.packs.size() == 2, "pack duplicate failed");
        check(bpState.packs[1].name.contains("Copy"), "duplicated pack name missing Copy");

        bpState.invertPacksSelection();
        check(!bpState.packs[0].enabled && !bpState.packs[1].enabled, "invert selection failed");

        bpState.deletePack(bpState.packs[1].id);
        check(bpState.packs.size() == 1, "pack delete failed");

        bpState.saveToNode(*batchNode);
        auto loadedBpState = Core::Batch::BatchPrepareNodeState::fromNode(*batchNode);
        check(loadedBpState.assetBaseName == "HeroWarrior", "BatchPrepareNodeState assetBaseName lost");
        check(loadedBpState.packs.size() == 1, "BatchPrepareNodeState packs lost");
        check(loadedBpState.packs[0].views.front == "test_front.png", "restored pack views lost");

        // 13. R10 SceneSerializer round-trip & React BATCH_PREPARE import
        Canvas::CanvasScene r10Scene;
        Canvas::CanvasCamera r10Camera;
        r10Scene.addEntity(batchNode);
        auto serializedR10 = Serialization::SceneSerializer::serializeToByteArray(r10Scene, r10Camera);
        Canvas::CanvasScene deserializedR10;
        Canvas::CanvasCamera deserializedR10Cam;
        check(Serialization::SceneSerializer::deserializeFromByteArray(serializedR10, deserializedR10, deserializedR10Cam), "R10 scene deserialization failed");
        auto restoredBatchNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedR10.getEntity(103));
        check(restoredBatchNode != nullptr && restoredBatchNode->getKind() == Canvas::NodeKind::BatchPrepare, "BatchPrepare not restored");
        auto restoredState = Core::Batch::BatchPrepareNodeState::fromNode(*restoredBatchNode);
        check(restoredState.assetBaseName == "HeroWarrior" && restoredState.packs.size() == 1, "restored BatchPrepareNodeState corrupted");

        // React Canvas BATCH_PREPARE import
        QJsonObject reactBpDoc;
        QJsonArray reactBpNodes;
        QJsonObject reactBpNode;
        reactBpNode["id"] = "react-bp-1";
        reactBpNode["type"] = "BATCH_PREPARE";
        reactBpNode["title"] = "Batch Prepare React";
        QJsonObject rBpPos; rBpPos["x"] = 200.0; rBpPos["y"] = 300.0;
        reactBpNode["position"] = rBpPos;
        reactBpNode["width"] = 680.0; reactBpNode["height"] = 480.0;
        reactBpNode["value"] = QString::fromUtf8(QJsonDocument(bpState.toJson()).toJson(QJsonDocument::Compact));
        reactBpNodes.append(reactBpNode);
        reactBpDoc["nodes"] = reactBpNodes;
        reactBpDoc["connections"] = QJsonArray{};

        Canvas::CanvasScene importedBpScene;
        Canvas::CanvasCamera importedBpCam;
        check(Serialization::SceneSerializer::importReactCanvas(reactBpDoc, importedBpScene, importedBpCam), "React BATCH_PREPARE import failed");
        check(importedBpScene.getAllEntities().size() == 1, "Imported entity count mismatch");
        auto impBpNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(importedBpScene.getAllEntities().begin()->second);
        check(impBpNode != nullptr && impBpNode->getKind() == Canvas::NodeKind::BatchPrepare, "Imported node is not BatchPrepare");
        auto impState = Core::Batch::BatchPrepareNodeState::fromNode(*impBpNode);
        check(impState.assetBaseName == "HeroWarrior", "Imported BatchPrepareNodeState assetBaseName lost");

        // 14. R11 ThumbnailCache bounded cleanup test
        {
            QTemporaryDir thumbDir;
            Services::ThumbnailCache cache(thumbDir.path().toStdString());
            QImage testImg(64, 64, QImage::Format_RGB32);
            testImg.fill(Qt::yellow);
            QString sourceImgPath = dir.path() + "/cache_source.png";
            check(testImg.save(sourceImgPath, "PNG"), "source save failed");

            check(cache.saveThumbnail(sourceImgPath.toStdString(), 64, testImg), "thumbnail save failed");
            QImage readBack;
            check(cache.getThumbnail(sourceImgPath.toStdString(), 64, readBack), "thumbnail readback failed");

            // Verify cleanOldCache removes cache files without touching original source
            cache.cleanOldCache(0, 0); // 0 max days and 0 max bytes forces eviction
            check(QFile::exists(sourceImgPath), "original source image was deleted by thumbnail cache cleanup!");
        }

        // 15. R11 SceneSerializer serializeSelected & pasteFromByteArray round-trip for 3D/Batch nodes
        {
            Canvas::CanvasScene copyScene;
            auto bpOrig = Canvas::NodeFactory::createBatchPrepareNode(201, 100.0f, 100.0f);
            bpOrig->setProperty("test_key", "custom_value");
            Core::Batch::BatchPrepareNodeState s;
            s.assetBaseName = "PastedHero";s.activeViews.front=path;s.addPackFromActiveViews();s.packs.back().status="success";s.packs.back().modelUrl="cube";
            s.saveToNode(*bpOrig);

            auto tvOrig = Canvas::NodeFactory::createThreeDViewerNode(202, 800.0f, 100.0f);
            tvOrig->setProperty("threed_bg", "#374151");

            auto tgOrig=Canvas::NodeFactory::createThreeDGeneratorNode(203,1200,100);tgOrig->setProperty("threed_face_limit","12000");
            copyScene.addEntity(tgOrig);
            copyScene.addEntity(bpOrig);
            copyScene.addEntity(tvOrig);
            copyScene.select(201, false);
            copyScene.select(202, false);copyScene.select(203,false);copyScene.addConnection(201,"out_mesh",202,"in_model",Canvas::PortDataType::Model3D);

            auto clipData = Serialization::SceneSerializer::serializeSelected(copyScene);
            check(!clipData.isEmpty(), "serializeSelected returned empty");

            Canvas::CanvasScene targetScene;
            auto pastedEntities = Serialization::SceneSerializer::pasteFromByteArray(clipData, targetScene, 40.0f, 40.0f);
            check(pastedEntities.size() == 3, "pasted entity count mismatch");

            std::shared_ptr<Canvas::NodeEntity> pastedBp, pastedTv,pastedTg;
            for (const auto& ent : pastedEntities) {
                auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
                if (node && node->getKind() == Canvas::NodeKind::BatchPrepare) pastedBp = node;
                if (node && node->getKind() == Canvas::NodeKind::ThreeDViewer) pastedTv = node;
                if(node && node->getKind()==Canvas::NodeKind::ThreeDGenerator)pastedTg=node;
            }
            check(pastedBp != nullptr, "pasted BatchPrepare missing");
            check(pastedTv != nullptr, "pasted ThreeDViewer missing");
            check(pastedTg && pastedTg->getId()!=203 && pastedTg->getProperty("threed_face_limit")=="12000","ThreeDGenerator clipboard properties or fresh ID lost");
            check(targetScene.getAllConnections().size()==1,"clipboard model connection lost");
            check(pastedBp->getId() != 201, "pasted entity must receive a fresh ID");
            check(pastedTv->getId() != 202, "pasted entity must receive a fresh ID");
            check(pastedBp->getProperty("test_key") == "custom_value", "custom property lost in copy/paste");
            auto restoredBpState = Core::Batch::BatchPrepareNodeState::fromNode(*pastedBp);
            check(restoredBpState.assetBaseName == "PastedHero" && restoredBpState.packs.size()==1 && restoredBpState.packs[0].views.front==path && restoredBpState.packs[0].modelUrl=="cube", "BatchPrepareNodeState lost in copy/paste");
            check(pastedTv->getProperty("threed_bg") == "#374151", "ThreeDViewer threed_bg lost in copy/paste");
        }

        {
            Core::Batch::BatchPrepareNodeState state;state.gridConfig.cols=2;state.gridConfig.rows=1;state.gridConfig.enableBorder=false;state.gridConfig.colDividers={0.25f};
            auto rects=state.computeSliceRects(100,100);check(rects[0].width()==25 && rects[1].x()==25,"custom divider ignored");
            const auto sliceSource=dir.filePath("immutable-source.png");QImage sliceFixture(100,100,QImage::Format_RGB32);sliceFixture.fill(Qt::blue);check(sliceFixture.save(sliceSource),"slice fixture write");
            const auto first=state.sliceImage(sliceSource,dir.filePath("slices"));state.gridConfig.colDividers={0.75f};const auto second=state.sliceImage(sliceSource,dir.filePath("slices"));
            check(first.size()==2 && second.size()==2 && first[0]!=second[0],"slices overwrite saved pack assets");
            check(QImage(first[0]).width()==25 && QImage(second[0]).width()==75,"old slice changed after re-slice");
            QTemporaryDir cacheDir;Services::ThumbnailCache cache(cacheDir.path().toStdString());
            cache.saveThumbnail(path.toStdString(),60,image);const auto thumb=QString::fromStdString(cache.getCacheFilePath(path.toStdString(),60));
            QFile unrelated(cacheDir.filePath("user-original.png"));check(unrelated.open(QIODevice::WriteOnly),"foreign cache file");unrelated.write("original");unrelated.close();
            cache.cleanOldCache(7,1);check(!QFile::exists(thumb) && QFile::exists(unrelated.fileName()) && QFile::exists(path),"quota or cache ownership violation");
            Canvas::CanvasScene scene;auto batch=Canvas::NodeFactory::createBatchPrepareNode(401,0,0);auto viewer=Canvas::NodeFactory::createImageViewerNode(402,0,0);
            state.activeViews.front=path;state.saveToNode(*batch);scene.addEntity(batch);scene.addEntity(viewer);scene.addConnection(401,"out_front",402,"in_image",Canvas::PortDataType::Image);
            bool done=false,ok=false;Services::GraphExecutionEngine::instance().executeGraph(scene,[&](bool success,const QString&){done=true;ok=success;});
            check(done && ok && viewer->getImagePathA()==path.toStdString(),"BatchPrepare named image output not executable");
            auto changed=state;changed.activeViews.front=first[0];changed.addPackFromActiveViews();changed.packs.back().status="success";changed.packs.back().modelUrl="cube";changed.saveToNode(*batch);
            auto edited=changed;edited.activeViews.front=second[0];Commands::BatchPrepareSettingsCommand editPack(batch,edited);editPack.execute();
            auto editedState=Core::Batch::BatchPrepareNodeState::fromNode(*batch);check(editedState.packs.back().views.front==second[0] && editedState.packs.back().status=="queued" && editedState.packs.back().modelUrl.isEmpty(),"active pack view change retained stale 3D result");
            editPack.undo();check(Core::Batch::BatchPrepareNodeState::fromNode(*batch).activeViews.front==first[0],"batch settings undo lost original view");
            state.addPackFromActiveViews();state.packs.back().modelUrl="cube";state.packs.back().status="success";state.saveToNode(*batch);
            auto modelViewer=Canvas::NodeFactory::createThreeDViewerNode(404,0,0);scene.addEntity(modelViewer);scene.addConnection(401,"out_mesh",404,"in_model",Canvas::PortDataType::Model3D);
            done=false;ok=false;Services::GraphExecutionEngine::instance().executeGraph(scene,[&](bool success,const QString&){done=true;ok=success;});
            check(done && ok && modelViewer->getProperty("threed_model_url")=="cube","BatchPrepare mesh to ThreeDViewer contract failed");

            state.activeViews.back=first[0];state.activeViews.left=second[0];state.mutedViews.front=true;state.saveToNode(*batch);
            auto collectionViewer=Canvas::NodeFactory::createImageViewerNode(405,0,0);scene.addEntity(collectionViewer);scene.addConnection(401,"out_images",405,"in_image",Canvas::PortDataType::Image);
            done=false;ok=false;Services::GraphExecutionEngine::instance().executeGraph(scene,[&](bool success,const QString&){done=true;ok=success;});
            check(done && ok && collectionViewer->getGeneratedSlicePaths().size()==2 && collectionViewer->getImagePathA()==first[0].toStdString(),"BatchPrepare active image collection reduced to one view");
            Services::ImageRequest recipe;recipe.prompt="restore";recipe.model="test-model";recipe.provider="comfy-local";recipe.imageRoles["a"]={path};recipe.aspectRatio="16:9";recipe.providerOptions={{"serverUrl","http://localhost:8188"},{"workflow",QJsonObject{{"1",QJsonObject{{"class_type","SaveImage"}}}}},{"outputNodes",QJsonArray{"1"}}};
            auto editor=Canvas::NodeFactory::createImageEditorNode(403,0,0);Services::restoreImageRecipe(*editor,recipe.recipe());
            check(editor->getModel()=="test-model" && editor->getProperty("provider")=="comfy-local" && editor->getAspectRatio()=="16:9" && editor->getProperty("comfy_output_nodes")=="1","history recipe settings lost");
            QBuffer buffer;buffer.open(QIODevice::WriteOnly);image.save(&buffer,"PNG");const auto inlineImage="data:image/png;base64,"+QString::fromLatin1(buffer.data().toBase64());
            state.inputImages={inlineImage};state.activeViews.front=inlineImage;state.addPackFromActiveViews();
            const QJsonObject react{{"nodes",QJsonArray{QJsonObject{{"id","batch"},{"type","BATCH_PREPARE"},{"position",QJsonObject{{"x",0},{"y",0}}},{"value",QString::fromUtf8(QJsonDocument(state.toJson()).toJson(QJsonDocument::Compact))}}}},{"connections",QJsonArray{}}};
            Canvas::CanvasScene imported;Canvas::CanvasCamera camera;check(Serialization::SceneSerializer::importReactCanvas(react,imported,camera),"inline React batch import");
            for(const auto& [id,entity]:imported.getAllEntities())if(auto n=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity)){const auto loaded=Core::Batch::BatchPrepareNodeState::fromNode(*n);check(QFile::exists(loaded.inputImages.first()) && QFile::exists(loaded.packs.back().views.front),"React batch inline assets not materialized");}
        }
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
