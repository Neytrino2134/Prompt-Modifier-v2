#include "SceneSerializer.h"
#include "../canvas/NodeEntity.h"
#include "../canvas/NodeFactory.h"
#include "../canvas/ConnectionEntity.h"
#include "../core/batch/BatchPrepareNodeState.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <unordered_map>
#include <QHash>
#include <QUrl>
#include <QSet>
#include <cmath>
#include <QImage>
#include <QDir>
#include <QStandardPaths>
#include <QCryptographicHash>

namespace Serialization {
static QJsonArray serializePorts(const std::vector<Canvas::NodePort>& ports){QJsonArray result;for(const auto& p:ports)result.append(QJsonObject{{"id",QString::fromStdString(p.id)},{"name",QString::fromStdString(p.name)},{"dataType",int(p.dataType)}});return result;}
static void restorePorts(const QJsonObject& object,const std::shared_ptr<Canvas::NodeEntity>& node){
    for(const auto& key:{QString("inputPorts"),QString("outputPorts")})for(const auto& value:object[key].toArray()){
        const auto p=value.toObject();const auto id=p["id"].toString().toStdString();if(id.empty())continue;
        const int type=p["dataType"].toInt();if(type<0 || type>int(Canvas::PortDataType::Model3D))continue;
        const auto name=p["name"].toString().toStdString();
        if(auto* existing=node->findPort(id)){existing->name=name;existing->dataType=Canvas::PortDataType(type);}
        else if(key=="inputPorts")node->addInputPort(id,name,Canvas::PortDataType(type));else node->addOutputPort(id,name,Canvas::PortDataType(type));
    }
}

static void restoreCollections(const QJsonObject& o,Canvas::NodeEntity& node) {
    if(node.getKind()==Canvas::NodeKind::BatchPrepare){
        auto state=Core::Batch::BatchPrepareNodeState::fromNode(node);state.isBatchRunning=false;
        for(auto& pack:state.packs)if(pack.status=="running" || pack.status=="uploading"){pack.status="interrupted";pack.error="Monitoring interrupted. Resume the stored remote task; do not resubmit.";}
        state.saveToNode(node);
    }
    auto strings=[](const QJsonArray& a){std::vector<std::string> result;for(const auto& v:a)result.push_back(v.toString().toStdString());return result;};
    node.setEditorInputImages(strings(o["editorInputImages"].toArray()));node.setEditorInputImagesB(strings(o["editorInputImagesB"].toArray()));
    node.setEditorOutputImages(strings(o["editorOutputImages"].toArray()));node.setGeneratedSlicePaths(strings(o["generatedSlicePaths"].toArray()));
    node.setBatchFiles(strings(o["batchFiles"].toArray()));
    node.setSelectedBatchIndex(std::clamp(o["selectedBatchIndex"].toInt(),0,std::max(0,int(node.getBatchFiles().size())-1)));
    node.setSelectedFrameIndex(std::clamp(o["selectedFrameIndex"].toInt(),0,std::max(0,int(node.getFrames().size())-1)));
    for(const auto& v:o["historyOutputs"].toArray())node.addHistoryOutput(v.toString().toStdString());
}


bool SceneSerializer::saveToFile(
    const std::string& filePath,
    const Canvas::CanvasScene& scene,
    const Canvas::CanvasCamera& camera
) {
    QByteArray data = serializeToByteArray(scene, camera);
    QSaveFile file(QString::fromStdString(filePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(data)==data.size() && file.commit();
}

bool SceneSerializer::loadFromFile(
    const std::string& filePath,
    Canvas::CanvasScene& outScene,
    Canvas::CanvasCamera& outCamera
) {
    QFile file(QString::fromStdString(filePath));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    return deserializeFromByteArray(file.readAll(), outScene, outCamera);
}

QByteArray SceneSerializer::serializeToByteArray(
    const Canvas::CanvasScene& scene,
    const Canvas::CanvasCamera& camera
) {
    QJsonObject root;
    root["version"] = 3;
    root["format"] = "PromptModifier2.Canvas";

    // 1. Save Camera
    QJsonObject camObj;
    camObj["posX"] = camera.getPosition().x;
    camObj["posY"] = camera.getPosition().y;
    camObj["zoom"] = camera.getZoom();
    root["camera"] = camObj;

    // 2. Save Entities
    QJsonArray entityArray;
    const auto& allEntities = scene.getAllEntities();
    for (const auto& [id, entity] : allEntities) {
        if (!entity) continue;
        QJsonObject entObj;
        entObj["id"] = static_cast<qint64>(entity->getId());
        entObj["type"] = static_cast<int>(entity->getType());
        entObj["title"] = QString::fromStdString(entity->getTitle());
        entObj["zOrder"] = entity->getZOrder();

        const Canvas::Rect& b = entity->getBounds();
        entObj["x"] = b.x;
        entObj["y"] = b.y;
        entObj["width"] = b.width;
        entObj["height"] = b.height;

        if (entity->getType() == Canvas::EntityType::Image) {
            auto img = std::dynamic_pointer_cast<Canvas::ImageEntity>(entity);
            if (img) {
                entObj["filePath"] = QString::fromStdString(img->getFilePath());
                entObj["origWidth"] = img->getOriginalWidth();
                entObj["origHeight"] = img->getOriginalHeight();
            }
        } else if (entity->getType() == Canvas::EntityType::Node) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (node) {
                entObj["kind"] = static_cast<int>(node->getKind());
                entObj["inputPorts"]=serializePorts(node->getInputPorts());entObj["outputPorts"]=serializePorts(node->getOutputPorts());
                entObj["subtitle"] = QString::fromStdString(node->getSubtitle());
                entObj["contentText"] = QString::fromStdString(node->getContentText());
                entObj["imagePathA"] = QString::fromStdString(node->getImagePathA());
                entObj["imagePathB"] = QString::fromStdString(node->getImagePathB());
                entObj["outputImagePath"] = QString::fromStdString(node->getOutputImagePath());
                entObj["aspectRatio"] = QString::fromStdString(node->getAspectRatio());
                entObj["resolution"] = QString::fromStdString(node->getResolution());
                entObj["model"] = QString::fromStdString(node->getModel());
                entObj["autoDownload"] = node->isAutoDownload();
                entObj["batchApiMode"] = node->isBatchApiMode();
                entObj["collapsed"] = node->isCollapsed();
                entObj["pinned"] = node->isPinned();
                auto strings=[](const auto& values) { QJsonArray a; for(const auto& v:values) a.append(QString::fromStdString(v)); return a; };
                entObj["editorInputImages"] = strings(node->getEditorInputImages());
                entObj["editorInputImagesB"] = strings(node->getEditorInputImagesB());
                entObj["editorOutputImages"] = strings(node->getEditorOutputImages());
                entObj["generatedSlicePaths"] = strings(node->getGeneratedSlicePaths());
                entObj["historyOutputs"] = strings(node->getHistoryOutputs());
                entObj["batchFiles"] = strings(node->getBatchFiles());
                entObj["selectedBatchIndex"] = node->getSelectedBatchIndex();
                entObj["selectedFrameIndex"] = node->getSelectedFrameIndex();

                QJsonObject propsObj;
                for (const auto& [k, v] : node->getProperties()) {
                    if(k=="active_task_ids" || k=="active_batch_id" || k.starts_with("frame_status_")) continue;
                    propsObj[QString::fromStdString(k)] = QString::fromStdString(v);
                }
                entObj["properties"] = propsObj;

                QJsonArray tagsArr;
                for (const auto& tag : node->getTags()) {
                    tagsArr.append(QString::fromStdString(tag));
                }
                entObj["tags"] = tagsArr;
            }
        }

        entityArray.append(entObj);
    }
    root["entities"] = entityArray;

    // 3. Save Connections
    QJsonArray connArray;
    const auto& allConnections = scene.getAllConnections();
    for (const auto& [cid, conn] : allConnections) {
        if (!conn) continue;
        QJsonObject cObj;
        cObj["id"] = static_cast<qint64>(conn->getId());
        cObj["fromNodeId"] = static_cast<qint64>(conn->getFromNodeId());
        cObj["fromPortId"] = QString::fromStdString(conn->getFromPortId());
        cObj["toNodeId"] = static_cast<qint64>(conn->getToNodeId());
        cObj["toPortId"] = QString::fromStdString(conn->getToPortId());
        cObj["dataType"] = static_cast<int>(conn->getDataType());
        connArray.append(cObj);
    }
    root["connections"] = connArray;

    QJsonDocument doc(root);
    return doc.toJson(QJsonDocument::Indented);
}

static Canvas::NodeKind mapReactTypeToNodeKind(const QString& typeStr) {
    if (typeStr == "TEXT_INPUT") return Canvas::NodeKind::TextInput;
    if (typeStr == "IMAGE_INPUT") return Canvas::NodeKind::ImageInput;
    if (typeStr == "IMAGE_VIEWER") return Canvas::NodeKind::ImageViewer;
    if (typeStr == "MEDIA_VIEWER") return Canvas::NodeKind::MediaViewer;
    if (typeStr == "PROMPT_PROCESSOR") return Canvas::NodeKind::PromptProcessor;
    if (typeStr == "VIDEO_PROMPT_PROCESSOR") return Canvas::NodeKind::VideoPromptProcessor;
    if (typeStr == "IMAGE_OUTPUT") return Canvas::NodeKind::ImageOutput;
    if (typeStr == "VIDEO_OUTPUT") return Canvas::NodeKind::VideoOutput;
    if (typeStr == "IMAGE_EDITOR") return Canvas::NodeKind::ImageEditor;
    if (typeStr == "IMAGE_SEQUENCE_GENERATOR") return Canvas::NodeKind::ImageSequenceGenerator;
    if (typeStr == "PROMPT_SEQUENCE_EDITOR") return Canvas::NodeKind::PromptSequenceEditor;
    if (typeStr == "PROMPT_ANALYZER") return Canvas::NodeKind::PromptAnalyzer;
    if (typeStr == "CHARACTER_CARD") return Canvas::NodeKind::CharacterCard;
    if (typeStr == "CHARACTER_GENERATOR") return Canvas::NodeKind::CharacterGenerator;
    if (typeStr == "CHARACTER_ANALYZER") return Canvas::NodeKind::CharacterAnalyzer;
    if (typeStr == "POSE_CREATOR") return Canvas::NodeKind::PoseCreator;
    if (typeStr == "IMAGE_ANALYZER") return Canvas::NodeKind::ImageAnalyzer;
    if (typeStr == "TRANSLATOR") return Canvas::NodeKind::Translator;
    if (typeStr == "GEMINI_CHAT") return Canvas::NodeKind::GeminiChat;
    if (typeStr == "SCRIPT_GENERATOR") return Canvas::NodeKind::ScriptGenerator;
    if (typeStr == "SCRIPT_VIEWER") return Canvas::NodeKind::ScriptViewer;
    if (typeStr == "VIDEO_EDITOR") return Canvas::NodeKind::VideoEditor;
    if (typeStr == "THREE_D_GENERATOR") return Canvas::NodeKind::ThreeDGenerator;
    if (typeStr == "DATA_READER") return Canvas::NodeKind::DataReader;
    if (typeStr == "DATA_PROTECTION") return Canvas::NodeKind::DataProtection;
    if (typeStr == "NOTE") return Canvas::NodeKind::Note;
    if (typeStr == "REROUTE_DOT") return Canvas::NodeKind::RerouteDot;
    if (typeStr == "PROMPT_SANITIZER") return Canvas::NodeKind::PromptSanitizer;
    if (typeStr == "COMFY_WORKFLOW") return Canvas::NodeKind::ComfyWorkflow;
    if (typeStr == "THREE_D_VIEWER") return Canvas::NodeKind::ThreeDViewer;
    if (typeStr == "BATCH_PREPARE") return Canvas::NodeKind::BatchPrepare;
    return Canvas::NodeKind::Custom;
}

bool SceneSerializer::importReactCanvas(
    const QJsonObject& root,
    Canvas::CanvasScene& outScene,
    Canvas::CanvasCamera& outCamera,
    QSizeF viewportSize
) {
    if(!root["nodes"].isArray() || (root.contains("connections") && !root["connections"].isArray()))return false;
    Canvas::CanvasScene staging;Canvas::CanvasCamera camera;
    if(root.contains("viewTransform")) {
        if(!root["viewTransform"].isObject())return false;
        const auto vt=root["viewTransform"].toObject();const double scale=vt["scale"].toDouble(1);
        const auto tr=vt["translate"].toObject();const double x=tr["x"].toDouble(0),y=tr["y"].toDouble(0);
        if(!std::isfinite(scale) || scale<=0 || !std::isfinite(x) || !std::isfinite(y))return false;
        camera.setZoom(float(scale));camera.setPosition(float((viewportSize.width()*0.5-x)/scale),float((viewportSize.height()*0.5-y)/scale));
    }
    bool assetsOk=true;
    auto imagePath=[&](QString source) {
        if(source.startsWith("file:"))return QUrl(source).toLocalFile();
        if(!source.startsWith("data:image/"))return source;
        const int comma=source.indexOf(',');if(comma<0 || !source.left(comma).endsWith(";base64") || source.size()>90*1024*1024){assetsOk=false;return QString{};}
        const auto encoded=source.mid(comma+1).toLatin1();const auto bytes=QByteArray::fromBase64(encoded);const auto image=QImage::fromData(bytes);
        if(image.isNull()){assetsOk=false;return QString{};}
        const auto folder=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/imported-assets";
        const auto path=folder+"/"+QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())+".png";
        if(QFile::exists(path))return path;QDir().mkpath(folder);QSaveFile file(path);
        if(!file.open(QIODevice::WriteOnly) || !image.save(&file,"PNG") || !file.commit()){assetsOk=false;return QString{};}return path;
    };
    QHash<QString,std::shared_ptr<Canvas::NodeEntity>> nodes;
    const auto array=root["nodes"].toArray();if(array.size()>10000)return false;
    for(const auto& value:array) {
        if(!value.isObject())return false;const auto o=value.toObject();const auto id=o["id"].toString();
        if(id.isEmpty() || nodes.contains(id) || !o["type"].isString() || !o["position"].isObject())return false;
        const auto position=o["position"].toObject();const double x=position["x"].toDouble(),y=position["y"].toDouble();
        const double w=o["width"].toDouble(300),h=o["height"].toDouble(200);
        if(!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) || w<=0 || h<=0 || w>16384 || h>16384)return false;
        const auto kind=mapReactTypeToNodeKind(o["type"].toString());auto n=Canvas::NodeFactory::createNode(kind,staging.generateId(),float(x),float(y));if(!n)return false;
        if(o["title"].isString())n->setTitle(o["title"].toString().toStdString());
        n->setBounds({float(x),float(y),float(w),float(h)});n->setCollapsed(o["isCollapsed"].toBool(o["collapsed"].toBool()));n->setPinned(o["isPinned"].toBool(o["pinned"].toBool()));
        n->setProperty("react_original_id",id.toStdString());n->setProperty("react_original_node",QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString());
        const auto text=o["value"].toString();n->setContentText(text.toStdString());
        auto vo=QJsonDocument::fromJson(text.toUtf8()).object();
        // JSON typed into Text Input is user text, not a node configuration envelope.
        if(kind!=Canvas::NodeKind::TextInput && !vo.isEmpty()) {
            if(vo["prompt"].isString())n->setContentText(vo["prompt"].toString().toStdString());
            else if(vo["text"].isString())n->setContentText(vo["text"].toString().toStdString());
            auto strings=[&](const QString& key){std::vector<std::string> result;int index=0;
                const auto cache=root["fullSizeImageCache"].toObject()[id].toObject();
                for(const auto& v:vo[key].toArray()){
                    const int frame=key=="inputImagesB"?2001+index:key=="sequenceOutputs"?1000+index:1+index;
                    const auto original=cache[QString::number(frame)].toString();
                    result.push_back(imagePath(original.isEmpty()?(v.isObject()?v.toObject()["thumbnail"].toString():v.toString()):original).toStdString());++index;
                }return result;};
            if(kind==Canvas::NodeKind::ImageEditor){
                n->setEditorInputImages(strings("inputImages"));n->setEditorInputImagesB(strings("inputImagesB"));n->setEditorOutputImages(strings("sequenceOutputs"));
                if(vo["outputImage"].isString()){const auto original=root["fullSizeImageCache"].toObject()[id].toObject()["0"].toString();n->setOutputImagePath(imagePath(original.isEmpty()?vo["outputImage"].toString():original).toStdString());}
                n->setSequenceMode(vo["isSequenceMode"].toBool());n->setSequentialCombinationMode(vo["isSequentialCombinationMode"].toBool());n->setSequentialPromptMode(vo["isSequentialPromptMode"].toBool());n->setSequentialEditingWithPrompts(vo["isSequentialEditingWithPrompts"].toBool());
                n->setProperty("editor_frame_prompts",QJsonDocument(vo["framePrompts"].toObject()).toJson(QJsonDocument::Compact).toStdString());
                n->setProperty("editor_create_zip",vo["createZip"].toBool()?"1":"0");
                for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{{"enableAspectRatio","enable_aspect_ratio"},{"enableOutpainting","enable_outpainting"},{"autoCrop169","auto_crop_169"}})n->setProperty(pair.second,vo[pair.first].toBool()?"1":"0");
                if(vo["outpaintingPrompt"].isString())n->setProperty("outpainting_prompt",vo["outpaintingPrompt"].toString().toStdString());
                for(const auto& key:{QString("checkedInputIndices"),QString("checkedSequenceOutputIndices")})if(vo[key].isArray()) {
                    QSet<int> checked;for(const auto& index:vo[key].toArray())checked.insert(index.toInt(-1));
                    for(int i=0;i<64;++i)if(key=="checkedInputIndices")n->setEditorInputChecked(i,checked.contains(i));else n->setEditorOutputChecked(i,checked.contains(i));
                }
            }
            if(kind==Canvas::NodeKind::ThreeDGenerator){
                const auto views=vo["multiview"].toObject();
                for(const auto& view:{QString("front"),QString("left"),QString("back"),QString("right")})if(views[view].isString())n->setProperty(("threed_"+view+"_path").toStdString(),imagePath(views[view].toString()).toStdString());
                if(vo["image"].isString() && !vo["image"].toString().isEmpty())n->setImagePathA(imagePath(vo["image"].toString()).toStdString());
                for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{{"mode","threed_mode"},{"modelVersion","threed_model_version"},{"textureQuality","threed_texture_quality"},{"textureAlignment","threed_texture_alignment"},{"modelUrl","threed_model_url"},{"taskId","threed_task_id"},{"modelBg","threed_background"}})if(vo[pair.first].isString())n->setProperty(pair.second,vo[pair.first].toString().toStdString());
                for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{{"texture","threed_texture"},{"pbr","threed_pbr"},{"quadMesh","threed_quad_mesh"},{"isBatchMode","threed_batch_mode"}})if(vo[pair.first].isBool())n->setProperty(pair.second,vo[pair.first].toBool()?"true":"false");
                for(const auto& pair:std::initializer_list<std::pair<const char*,const char*>>{{"faceLimit","threed_face_limit"},{"modelSeed","threed_model_seed"},{"textureSeed","threed_texture_seed"}})if(vo[pair.first].isDouble())n->setProperty(pair.second,std::to_string(vo[pair.first].toInt()));
                if(vo["renderedImageUrl"].isString())n->setOutputImagePath(imagePath(vo["renderedImageUrl"].toString()).toStdString());
                const auto status=vo["status"].toString("idle");n->setProperty("threed_status",(status=="running" || status=="queued" || status=="uploading"?QString("interrupted"):status).toStdString());
            }
            if(kind==Canvas::NodeKind::ThreeDViewer){
                if(vo["modelUrl"].isString())n->setProperty("threed_model_url",vo["modelUrl"].toString().toStdString());
                if(vo["fileName"].isString())n->setProperty("threed_file_name",vo["fileName"].toString().toStdString());
                if(vo["modelBg"].isString())n->setProperty("threed_bg",vo["modelBg"].toString().toStdString());
                if(vo["autoRotate"].isBool())n->setProperty("threed_auto_rotate",vo["autoRotate"].toBool()?"true":"false");
                if(vo["wireframe"].isBool())n->setProperty("threed_wireframe",vo["wireframe"].toBool()?"true":"false");
                if(vo["rotationSpeed"].isDouble())n->setProperty("threed_rotation_speed",std::to_string(vo["rotationSpeed"].toDouble()));
                if(vo["exposure"].isDouble())n->setProperty("threed_exposure",std::to_string(vo["exposure"].toDouble()));
                if(vo["environment"].isString())n->setProperty("threed_environment",vo["environment"].toString().toStdString());
                if(vo["snapshotUrl"].isString())n->setOutputImagePath(imagePath(vo["snapshotUrl"].toString()).toStdString());
            }
            if(kind==Canvas::NodeKind::BatchPrepare){
                Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromJson(vo);
                for(auto& path:state.inputImages)path=imagePath(path);
                for(auto& path:state.slicedImages)path=imagePath(path);
                auto decodeViews=[&](Core::Batch::BatchPrepareViews& views){for(const auto& key:{QString("front"),QString("back"),QString("left"),QString("right")})views.setView(key,imagePath(views.getView(key)));};
                decodeViews(state.activeViews);
                state.isBatchRunning=false;
                for(auto& pack:state.packs){decodeViews(pack.views);pack.thumbnailUrl=imagePath(pack.thumbnailUrl);pack.renderedImageUrl=imagePath(pack.renderedImageUrl);if(pack.status=="running" || pack.status=="uploading")pack.status="interrupted";}
                state.saveToNode(*n);
            }
            if(kind==Canvas::NodeKind::ImageInput){
                const auto mode=vo["mode"].toString("full");n->setImageInputMode((mode=="crop" || mode=="single")?1:mode=="frames"?2:mode=="grid"?3:mode=="batch"?4:0);
                const auto crop=vo["cropRect"].toObject();if(!crop.isEmpty())n->setCropBounds(float(crop["x"].toDouble()),float(crop["y"].toDouble()),float(crop["width"].toDouble(1)),float(crop["height"].toDouble(1)));
                auto applyGrid=[&](const QJsonObject& grid) {
                    if(grid.isEmpty())return;
                    n->setGridRows(grid["rows"].toInt(1));n->setGridCols(grid["cols"].toInt(2));
                    const auto bounds=grid["bounds"].toObject();if(!bounds.isEmpty())n->setCropBounds(float(bounds["x"].toDouble()),float(bounds["y"].toDouble()),float(bounds["width"].toDouble(1)),float(bounds["height"].toDouble(1)));
                    n->setBorderThicknessEnabled(grid["enableBorder"].toBool());n->setCustomDividersEnabled(grid["customDividers"].toBool());
                    n->setImageInputSetting("grid_border_width",std::to_string(grid["borderWidth"].toInt(2)));n->setImageInputSetting("grid_border_mode",grid["borderMode"].toString("inner").toStdString());
                    for(const auto& [source,target]:std::vector<std::pair<QString,std::string>>{{"colDividers","grid_col_dividers"},{"rowDividers","grid_row_dividers"}})n->setImageInputSetting(target,QJsonDocument(grid[source].toArray()).toJson(QJsonDocument::Compact).toStdString());
                };
                applyGrid(vo["grid"].toObject());
                if(n->getImageInputMode()==1 && !crop.isEmpty())n->setCropBounds(float(crop["x"].toDouble()),float(crop["y"].toDouble()),float(crop["width"].toDouble(1)),float(crop["height"].toDouble(1)));
                const auto batchConfig=vo["batchConfig"].toObject();
                n->setBatchSubMode(batchConfig["subMode"].toString("grid")=="crop"?0:1);
                n->setIncludeOriginal(batchConfig["includeOriginal"].toBool(true));
                if(batchConfig["assetName"].isString())n->setAssetName(batchConfig["assetName"].toString().toStdString());
                std::vector<std::string> files;for(const auto& file:vo["batchFiles"].toArray()){const auto path=imagePath(file.toObject()["dataUrl"].toString());if(!path.isEmpty())files.push_back(path.toStdString());}
                n->setBatchFiles(files);n->setIndividualGridSettings(batchConfig["individualGridSettings"].toBool());
                int index=0;for(const auto& file:vo["batchFiles"].toArray()) {
                    if(index>=int(files.size()))break;
                    n->setSelectedBatchIndex(index++);const auto item=file.toObject();
                    if(n->isIndividualGridSettings()){applyGrid(item["gridConfig"].toObject());const auto rect=item["cropRect"].toObject();if(!rect.isEmpty())n->setCropBounds(float(rect["x"].toDouble()),float(rect["y"].toDouble()),float(rect["width"].toDouble(1)),float(rect["height"].toDouble(1)));}
                }
                n->setSelectedBatchIndex(0);
                const auto frameConfig=vo["framesConfig"].toObject();
                if(frameConfig["frames"].isArray()) {
                    std::vector<QRectF> frames;for(const auto& frame:frameConfig["frames"].toArray()){const auto rect=frame.toObject()["rect"].toObject();frames.emplace_back(rect["x"].toDouble(),rect["y"].toDouble(),rect["width"].toDouble(1),rect["height"].toDouble(1));}
                    n->setFrames(frames);n->setSelectedFrameIndex(std::clamp(frameConfig["selectedFrameIndex"].toInt(),0,std::max(0,int(frames.size())-1)));
                    n->setIncludeOriginal(frameConfig["includeOriginal"].toBool(true));
                }

            }
            if(kind==Canvas::NodeKind::Translator && vo["inputText"].isString())n->setContentText(vo["inputText"].toString().toStdString());
            if(vo["targetLanguage"].isString())n->setProperty("target_language",vo["targetLanguage"].toString().toStdString());
            if(vo["instructions"].isString())n->setProperty("instructions",vo["instructions"].toString().toStdString());
            if(vo.contains("softPrompt"))n->setProperty("soft_prompt",vo["softPrompt"].toBool()?"true":"false");
            if(vo["filePath"].isString())n->setProperty("file_path",vo["filePath"].toString().toStdString());
            if(vo["image"].isString())n->setImagePathA(imagePath(vo["image"].toString()).toStdString());
        }
        if(kind==Canvas::NodeKind::ImageInput || kind==Canvas::NodeKind::ImageOutput){if(text.startsWith("data:image/") || text.startsWith("file:"))n->setImagePathA(imagePath(text).toStdString());}
        if(!n->getEditorInputImages().empty())n->setImagePathA(n->getEditorInputImages().front());
        if(!n->getEditorInputImagesB().empty())n->setImagePathB(n->getEditorInputImagesB().front());
        for(const auto& key:{QString("model"),QString("aspectRatio"),QString("resolution")}) {
            const auto field=o[key].isString()?o[key]:vo[key];if(!field.isString())continue;
            if(key=="model")n->setModel(field.toString().toStdString());else if(key=="aspectRatio")n->setAspectRatio(field.toString().toStdString());else n->setResolution(field.toString().toStdString());
        }
        n->setAutoDownload(o["autoSaveImages"].toBool(o["autoDownload"].toBool(vo["autoSaveImages"].toBool(vo["autoDownload"].toBool()))));
        n->setBatchApiMode(o["useBatch"].toBool(vo["useBatch"].toBool()));
        nodes.insert(id,n);staging.addEntity(n);
    }
    auto resolvePort=[](const std::shared_ptr<Canvas::NodeEntity>& node,QString handle,bool output) {
        const auto& ports=output?node->getOutputPorts():node->getInputPorts();
        for(const auto& p:ports)if(p.id==handle.toStdString())return p.id;
        if(handle.isEmpty() && !ports.empty())return ports.front().id;
        QString mapped;
        if(output){if(handle=="image" || handle=="all_images")mapped=node->getKind()==Canvas::NodeKind::BatchPrepare?(handle=="all_images"?"out_images":"out_image"):"out_image";else if(handle=="text")mapped=node->getKind()==Canvas::NodeKind::ThreeDGenerator?"out_mesh":"out_text";else if(handle=="model" || handle=="mesh" || handle=="glb")mapped=node->getKind()==Canvas::NodeKind::ThreeDViewer?"out_model":"out_mesh";else if(handle=="snapshot")mapped="out_snapshot";else if(handle=="front"||handle=="back"||handle=="left"||handle=="right")mapped="out_"+handle;else if(handle=="multiview"||handle=="views")mapped="out_multiview";else if(handle=="zip")mapped="out_zip";}
        else {if(node->getKind()==Canvas::NodeKind::ThreeDGenerator && handle=="image")mapped="in_front";else if(node->getKind()==Canvas::NodeKind::BatchPrepare && (handle=="images" || handle=="batch"))mapped="in_images";else if(node->getKind()==Canvas::NodeKind::BatchPrepare && handle=="image")mapped="in_image";else if(node->getKind()==Canvas::NodeKind::ThreeDViewer && (handle=="model" || handle=="mesh" || handle=="glb" || handle=="input"))mapped="in_model";else if(node->getKind()==Canvas::NodeKind::ThreeDViewer && (handle=="url" || handle=="path" || handle=="text"))mapped="in_url";else if(handle=="image" || handle=="image_a" || handle=="input_a")mapped="in_image_a";else if(handle=="image_b" || handle=="input_b")mapped="in_image_b";else if(handle=="text" || handle=="prompt")mapped="in_prompt";else if(handle=="front" || handle=="left" || handle=="back" || handle=="right")mapped="in_"+handle;}
        for(const auto& p:ports)if(p.id==mapped.toStdString())return p.id;
        // Preserve unsupported/dynamic handle identity instead of silently connecting another output.
        const auto type=(handle.contains("model") || handle.contains("mesh") || handle.contains("glb"))?Canvas::PortDataType::Model3D:((handle.contains("image") || handle.contains("render"))?Canvas::PortDataType::Image:Canvas::PortDataType::Text);
        auto id=handle.isEmpty()?std::string(output?"react_output":"react_input"):handle.toStdString();
        if(output)node->addOutputPort(id,id,type);else node->addInputPort(id,id,type);return id;
    };
    for(const auto& value:root["connections"].toArray()) {
        if(!value.isObject())return false;const auto c=value.toObject();auto from=nodes.value(c["fromNodeId"].toString()),to=nodes.value(c["toNodeId"].toString());if(!from || !to)return false;
        const auto fp=resolvePort(from,c["fromHandleId"].toString(),true),tp=resolvePort(to,c["toHandleId"].toString(),false);
        const auto* port=from->findPort(fp);if(!port)return false;
        staging.addConnection(from->getId(),fp,to->getId(),tp,port->dataType);
    }
    // Commit only after every node/edge passed validation. Keep future/unsupported source data.
    if(!array.isEmpty()) {
        auto context=root;context.remove("nodes");context.remove("connections");
        nodes.value(array.first().toObject()["id"].toString())->setProperty("react_import_context",QJsonDocument(context).toJson(QJsonDocument::Compact).toStdString());
    }
    if(!assetsOk)return false;
    const auto native=serializeToByteArray(staging,camera);
    return deserializeFromByteArray(native,outScene,outCamera);
}

bool SceneSerializer::deserializeFromByteArray(
    const QByteArray& data,
    Canvas::CanvasScene& outScene,
    Canvas::CanvasCamera& outCamera
) {
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull() || !doc.isObject()) {
        return false;
    }

    QJsonObject root = doc.object();
    // Check if this is a React Canvas (.PMC)
    if ((root.contains("nodes") && root["nodes"].isArray() && root.contains("connections") && root["connections"].isArray() && !root.contains("format")) ||
        root["type"].toString() == "prompt-modifier-canvas") {
        return importReactCanvas(root, outScene, outCamera);
    }

    if(!root["entities"].isArray() || !root["connections"].isArray() || !root["camera"].isObject()) return false;
    if(root["version"].toInt()<2 || root["version"].toInt()>3) return false;
    if(root.contains("format") && root["format"].toString()!="PromptModifier2.Canvas") return false;
    outScene.clear();

    // 1. Load Camera
    if (root.contains("camera") && root["camera"].isObject()) {
        QJsonObject camObj = root["camera"].toObject();
        float px = camObj["posX"].toDouble(0.0);
        float py = camObj["posY"].toDouble(0.0);
        float zoom = camObj["zoom"].toDouble(1.0);
        outCamera.setPosition(px, py);
        outCamera.setZoom(zoom);
    }

    // 2. Load Entities
    if (root.contains("entities") && root["entities"].isArray()) {
        QJsonArray entityArray = root["entities"].toArray();
        for (const auto& val : entityArray) {
            if (!val.isObject()) continue;
            QJsonObject entObj = val.toObject();

            Canvas::EntityId id = static_cast<Canvas::EntityId>(entObj["id"].toInteger(outScene.generateId()));
            Canvas::EntityType type = static_cast<Canvas::EntityType>(entObj["type"].toInt(0));
            float x = entObj["x"].toDouble(0.0);
            float y = entObj["y"].toDouble(0.0);
            float w = entObj["width"].toDouble(300.0);
            float h = entObj["height"].toDouble(200.0);
            float zOrder = entObj["zOrder"].toDouble(1.0);
            std::string title = entObj["title"].toString().toStdString();

            if (type == Canvas::EntityType::Image) {
                std::string imgPath = entObj["filePath"].toString().toStdString();
                int origW = entObj["origWidth"].toInt(0);
                int origH = entObj["origHeight"].toInt(0);

                auto imgEntity = std::make_shared<Canvas::ImageEntity>(
                    id,
                    imgPath,
                    Canvas::Rect{x, y, w, h},
                    origW,
                    origH
                );
                imgEntity->setZOrder(zOrder);
                imgEntity->setTitle(title);
                outScene.addEntity(imgEntity);
            } else if (type == Canvas::EntityType::Node) {
                Canvas::NodeKind kind = static_cast<Canvas::NodeKind>(entObj["kind"].toInt(0));
                auto node = Canvas::NodeFactory::createNode(kind, id, x, y, title);
                if (node) {
                    restorePorts(entObj,node);
                    node->setBounds({x,y,w,h});
                    node->setZOrder(zOrder);
                    if (entObj.contains("subtitle")) node->setSubtitle(entObj["subtitle"].toString().toStdString());
                    if (entObj.contains("contentText")) node->setContentText(entObj["contentText"].toString().toStdString());
                    if (entObj.contains("imagePathA")) node->setImagePathA(entObj["imagePathA"].toString().toStdString());
                    if (entObj.contains("imagePathB")) node->setImagePathB(entObj["imagePathB"].toString().toStdString());
                    if (entObj.contains("outputImagePath")) node->setOutputImagePath(entObj["outputImagePath"].toString().toStdString());
                    if (entObj.contains("aspectRatio")) node->setAspectRatio(entObj["aspectRatio"].toString().toStdString());
                    if (entObj.contains("resolution")) node->setResolution(entObj["resolution"].toString().toStdString());
                    if (entObj.contains("model")) node->setModel(entObj["model"].toString().toStdString());
                    node->setAutoDownload(entObj["autoDownload"].toBool(false));
                    node->setBatchApiMode(entObj["batchApiMode"].toBool(false));
                    node->setCollapsed(entObj["collapsed"].toBool(false));
                    node->setPinned(entObj["pinned"].toBool(false));
                    if (entObj.contains("properties") && entObj["properties"].isObject()) {
                        QJsonObject propsObj = entObj["properties"].toObject();
                        for (auto it = propsObj.begin(); it != propsObj.end(); ++it) {
                            node->setProperty(it.key().toStdString(), it.value().toString().toStdString());
                        }
                    }

                    restoreCollections(entObj,*node);
                    if (entObj.contains("tags") && entObj["tags"].isArray()) {
                        QJsonArray tagsArr = entObj["tags"].toArray();
                        std::vector<std::string> tags;
                        for (const auto& t : tagsArr) {
                            tags.push_back(t.toString().toStdString());
                        }
                        node->setTags(tags);
                    }

                    outScene.addEntity(node);
                }
            }
        }
    }

    // 3. Load Connections
    if (root.contains("connections") && root["connections"].isArray()) {
        QJsonArray connArray = root["connections"].toArray();
        for (const auto& val : connArray) {
            if (!val.isObject()) continue;
            QJsonObject cObj = val.toObject();

            Canvas::EntityId fromNodeId = static_cast<Canvas::EntityId>(cObj["fromNodeId"].toInteger(0));
            std::string fromPortId = cObj["fromPortId"].toString().toStdString();
            Canvas::EntityId toNodeId = static_cast<Canvas::EntityId>(cObj["toNodeId"].toInteger(0));
            std::string toPortId = cObj["toPortId"].toString().toStdString();
            Canvas::PortDataType dType = static_cast<Canvas::PortDataType>(cObj["dataType"].toInt(0));

            outScene.addConnection(fromNodeId, fromPortId, toNodeId, toPortId, dType);
        }
    }

    return true;
}

QByteArray SceneSerializer::serializeSelected(const Canvas::CanvasScene& scene) {
    const auto selected=scene.getSelectedEntities();if(selected.empty())return {};
    std::unordered_set<Canvas::EntityId> ids;for(const auto& entity:selected)if(entity)ids.insert(entity->getId());
    auto root=QJsonDocument::fromJson(serializeToByteArray(scene,Canvas::CanvasCamera{})).object();
    QJsonArray entities,connections;
    for(const auto& value:root["entities"].toArray())if(ids.contains(static_cast<Canvas::EntityId>(value.toObject()["id"].toInteger())))entities.append(value);
    for(const auto& value:root["connections"].toArray()) {
        const auto c=value.toObject();if(ids.contains(static_cast<Canvas::EntityId>(c["fromNodeId"].toInteger())) && ids.contains(static_cast<Canvas::EntityId>(c["toNodeId"].toInteger())))connections.append(value);
    }
    root["entities"]=entities;root["connections"]=connections;root.remove("camera");
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

std::vector<std::shared_ptr<Canvas::CanvasEntity>> SceneSerializer::pasteFromByteArray(
    const QByteArray& data,
    Canvas::CanvasScene& scene,
    float offsetX,
    float offsetY
) {
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> createdEntities;
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull() || !doc.isObject()) return createdEntities;

    QJsonObject root = doc.object();
    std::unordered_map<Canvas::EntityId, Canvas::EntityId> idMapping;

    scene.clearSelection();

    if (root.contains("entities") && root["entities"].isArray()) {
        QJsonArray entityArray = root["entities"].toArray();
        for (const auto& val : entityArray) {
            if (!val.isObject()) continue;
            QJsonObject entObj = val.toObject();

            Canvas::EntityId oldId = static_cast<Canvas::EntityId>(entObj["id"].toInteger(0));
            Canvas::EntityId newId = scene.generateId();
            idMapping[oldId] = newId;

            Canvas::EntityType type = static_cast<Canvas::EntityType>(entObj["type"].toInt(0));
            float x = entObj["x"].toDouble(0.0) + offsetX;
            float y = entObj["y"].toDouble(0.0) + offsetY;
            float w = entObj["width"].toDouble(300.0);
            float h = entObj["height"].toDouble(200.0);
            float zOrder = entObj["zOrder"].toDouble(1.0);
            std::string title = entObj["title"].toString().toStdString();

            if (type == Canvas::EntityType::Image) {
                std::string imgPath = entObj["filePath"].toString().toStdString();
                int origW = entObj["origWidth"].toInt(0);
                int origH = entObj["origHeight"].toInt(0);

                auto imgEntity = std::make_shared<Canvas::ImageEntity>(
                    newId, imgPath, Canvas::Rect{x, y, w, h}, origW, origH
                );
                imgEntity->setZOrder(zOrder);
                imgEntity->setTitle(title);
                imgEntity->setSelected(true);
                scene.addEntity(imgEntity);
                createdEntities.push_back(imgEntity);
            } else if (type == Canvas::EntityType::Node) {
                Canvas::NodeKind kind = static_cast<Canvas::NodeKind>(entObj["kind"].toInt(0));
                auto node = Canvas::NodeFactory::createNode(kind, newId, x, y, title);
                if (node) {
                    restorePorts(entObj,node);
                    node->setBounds({x,y,w,h});
                    node->setAutoDownload(entObj["autoDownload"].toBool(false));node->setBatchApiMode(entObj["batchApiMode"].toBool(false));
                    node->setCollapsed(entObj["collapsed"].toBool(false));node->setPinned(entObj["pinned"].toBool(false));
                    node->setZOrder(zOrder);
                    if (entObj.contains("subtitle")) node->setSubtitle(entObj["subtitle"].toString().toStdString());
                    if (entObj.contains("contentText")) node->setContentText(entObj["contentText"].toString().toStdString());
                    if (entObj.contains("imagePathA")) node->setImagePathA(entObj["imagePathA"].toString().toStdString());
                    if (entObj.contains("imagePathB")) node->setImagePathB(entObj["imagePathB"].toString().toStdString());
                    if (entObj.contains("outputImagePath")) node->setOutputImagePath(entObj["outputImagePath"].toString().toStdString());
                    if (entObj.contains("aspectRatio")) node->setAspectRatio(entObj["aspectRatio"].toString().toStdString());
                    if (entObj.contains("resolution")) node->setResolution(entObj["resolution"].toString().toStdString());
                    if (entObj.contains("model")) node->setModel(entObj["model"].toString().toStdString());

                    if (entObj.contains("properties") && entObj["properties"].isObject()) {
                        QJsonObject propsObj = entObj["properties"].toObject();
                        for (auto it = propsObj.begin(); it != propsObj.end(); ++it) {
                            node->setProperty(it.key().toStdString(), it.value().toString().toStdString());
                        }
                    }

                    restoreCollections(entObj,*node);
                    if(node->getKind()==Canvas::NodeKind::BatchPrepare)node->setProperty("batch_checkpoint_id","");
                    if (entObj.contains("tags") && entObj["tags"].isArray()) {
                        QJsonArray tagsArr = entObj["tags"].toArray();
                        std::vector<std::string> tags;
                        for (const auto& t : tagsArr) {
                            tags.push_back(t.toString().toStdString());
                        }
                        node->setTags(tags);
                    }

                    node->setSelected(true);
                    scene.addEntity(node);
                    createdEntities.push_back(node);
                }
            }
        }
    }

    if (root.contains("connections") && root["connections"].isArray()) {
        QJsonArray connArray = root["connections"].toArray();
        for (const auto& val : connArray) {
            if (!val.isObject()) continue;
            QJsonObject cObj = val.toObject();

            Canvas::EntityId oldFrom = static_cast<Canvas::EntityId>(cObj["fromNodeId"].toInteger(0));
            Canvas::EntityId oldTo = static_cast<Canvas::EntityId>(cObj["toNodeId"].toInteger(0));

            if (idMapping.count(oldFrom) > 0 && idMapping.count(oldTo) > 0) {
                Canvas::EntityId newFrom = idMapping[oldFrom];
                Canvas::EntityId newTo = idMapping[oldTo];
                std::string fromPortId = cObj["fromPortId"].toString().toStdString();
                std::string toPortId = cObj["toPortId"].toString().toStdString();
                Canvas::PortDataType dType = static_cast<Canvas::PortDataType>(cObj["dataType"].toInt(0));

                scene.addConnection(newFrom, fromPortId, newTo, toPortId, dType);
            }
        }
    }

    return createdEntities;
}

} // namespace Serialization
