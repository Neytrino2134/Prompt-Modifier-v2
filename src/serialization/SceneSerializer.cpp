#include "SceneSerializer.h"
#include "../canvas/NodeEntity.h"
#include "../canvas/NodeFactory.h"
#include "../canvas/ConnectionEntity.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <unordered_map>

namespace Serialization {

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
    return Canvas::NodeKind::Custom;
}

bool SceneSerializer::importReactCanvas(
    const QJsonObject& root,
    Canvas::CanvasScene& outScene,
    Canvas::CanvasCamera& outCamera
) {
    if (!root.contains("nodes") || !root["nodes"].isArray()) return false;
    outScene.clear();

    // 1. Camera transform
    if (root.contains("viewTransform") && root["viewTransform"].isObject()) {
        const auto vt = root["viewTransform"].toObject();
        float scale = static_cast<float>(vt["scale"].toDouble(1.0));
        if (scale > 0.05f && scale < 20.0f) outCamera.setZoom(scale);
        if (vt.contains("translate") && vt["translate"].isObject()) {
            const auto tr = vt["translate"].toObject();
            outCamera.setPosition(static_cast<float>(tr["x"].toDouble(0.0)), static_cast<float>(tr["y"].toDouble(0.0)));
        }
    }

    // 2. Nodes
    std::unordered_map<QString, Canvas::EntityId> reactIdToNativeId;
    const auto nodesArr = root["nodes"].toArray();
    for (const auto& val : nodesArr) {
        if (!val.isObject()) continue;
        const auto nodeObj = val.toObject();
        QString reactId = nodeObj["id"].toString();
        QString typeStr = nodeObj["type"].toString();
        QString title = nodeObj["title"].toString();
        if (title.isEmpty()) title = nodeObj["customTitle"].toString();

        float x = static_cast<float>(nodeObj["position"].toObject()["x"].toDouble(0.0));
        float y = static_cast<float>(nodeObj["position"].toObject()["y"].toDouble(0.0));
        float w = static_cast<float>(nodeObj["width"].toDouble(300.0));
        float h = static_cast<float>(nodeObj["height"].toDouble(200.0));

        Canvas::EntityId nativeId = outScene.generateId();
        bool okNum = false;
        uint64_t numId = reactId.toULongLong(&okNum);
        if (okNum && numId > 0) nativeId = numId;
        reactIdToNativeId[reactId] = nativeId;

        Canvas::NodeKind kind = mapReactTypeToNodeKind(typeStr);
        auto entity = Canvas::NodeFactory::createNode(kind, nativeId, x, y, title.toStdString());
        if (!entity) continue;

        entity->setBounds({x, y, w, h});

        // Value handling: parse JSON or string
        QString valStr = nodeObj["value"].toString();
        if (valStr.startsWith('{') && valStr.endsWith('}')) {
            QJsonDocument valDoc = QJsonDocument::fromJson(valStr.toUtf8());
            if (valDoc.isObject()) {
                const auto vo = valDoc.object();
                if (vo.contains("prompt")) entity->setContentText(vo["prompt"].toString().toStdString());
                else if (vo.contains("text")) entity->setContentText(vo["text"].toString().toStdString());
                if (vo.contains("model")) entity->setModel(vo["model"].toString().toStdString());
                if (vo.contains("aspectRatio")) entity->setAspectRatio(vo["aspectRatio"].toString().toStdString());
                if (vo.contains("resolution")) entity->setResolution(vo["resolution"].toString().toStdString());
                if (vo.contains("targetLanguage")) entity->setProperty("target_language", vo["targetLanguage"].toString().toStdString());
                if (vo.contains("softPrompt")) entity->setProperty("soft_prompt", vo["softPrompt"].toBool() ? "true" : "false");
                if (vo.contains("image")) {
                    QString img = vo["image"].toString();
                    if (!img.isEmpty() && !img.startsWith("data:")) entity->setImagePathA(img.toStdString());
                }
            }
        } else if (!valStr.isEmpty()) {
            entity->setContentText(valStr.toStdString());
        }

        if (nodeObj.contains("collapsed")) entity->setCollapsed(nodeObj["collapsed"].toBool(false));
        if (nodeObj.contains("pinned")) entity->setPinned(nodeObj["pinned"].toBool(false));

        outScene.addEntity(entity);
    }

    // 3. Connections
    if (root.contains("connections") && root["connections"].isArray()) {
        const auto connArr = root["connections"].toArray();
        for (const auto& val : connArr) {
            if (!val.isObject()) continue;
            const auto cObj = val.toObject();
            QString fromId = cObj["fromNodeId"].toString();
            QString toId = cObj["toNodeId"].toString();
            if (!reactIdToNativeId.count(fromId) || !reactIdToNativeId.count(toId)) continue;

            Canvas::EntityId fNative = reactIdToNativeId[fromId];
            Canvas::EntityId tNative = reactIdToNativeId[toId];
            std::string fromPort = cObj["fromHandleId"].toString().toStdString();
            std::string toPort = cObj["toHandleId"].toString().toStdString();

            Canvas::ConnectionId cid = outScene.generateId();
            auto conn = std::make_shared<Canvas::ConnectionEntity>(cid, fNative, fromPort, tNative, toPort);
            outScene.addConnection(conn);
        }
    }

    return true;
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
                    auto strings=[](const QJsonArray& a) { std::vector<std::string> values; for(const auto& v:a) values.push_back(v.toString().toStdString()); return values; };
                    node->setEditorInputImages(strings(entObj["editorInputImages"].toArray()));
                    node->setEditorInputImagesB(strings(entObj["editorInputImagesB"].toArray()));
                    node->setEditorOutputImages(strings(entObj["editorOutputImages"].toArray()));
                    node->setGeneratedSlicePaths(strings(entObj["generatedSlicePaths"].toArray()));
                    for(const auto& v:entObj["historyOutputs"].toArray()) node->addHistoryOutput(v.toString().toStdString());

                    if (entObj.contains("properties") && entObj["properties"].isObject()) {
                        QJsonObject propsObj = entObj["properties"].toObject();
                        for (auto it = propsObj.begin(); it != propsObj.end(); ++it) {
                            node->setProperty(it.key().toStdString(), it.value().toString().toStdString());
                        }
                    }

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
    auto selected = scene.getSelectedEntities();
    if (selected.empty()) return QByteArray();

    std::unordered_set<Canvas::EntityId> selSet;
    for (const auto& ent : selected) selSet.insert(ent->getId());

    QJsonObject root;
    root["version"] = 2;

    QJsonArray entityArray;
    for (const auto& entity : selected) {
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
                entObj["subtitle"] = QString::fromStdString(node->getSubtitle());
                entObj["contentText"] = QString::fromStdString(node->getContentText());
                entObj["imagePathA"] = QString::fromStdString(node->getImagePathA());
                entObj["imagePathB"] = QString::fromStdString(node->getImagePathB());
                entObj["outputImagePath"] = QString::fromStdString(node->getOutputImagePath());
                entObj["aspectRatio"] = QString::fromStdString(node->getAspectRatio());
                entObj["resolution"] = QString::fromStdString(node->getResolution());
                entObj["model"] = QString::fromStdString(node->getModel());

                QJsonObject propsObj;
                for (const auto& [k, v] : node->getProperties()) {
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

    QJsonArray connArray;
    const auto& allConnections = scene.getAllConnections();
    for (const auto& [cid, conn] : allConnections) {
        if (!conn) continue;
        if (selSet.count(conn->getFromNodeId()) > 0 && selSet.count(conn->getToNodeId()) > 0) {
            QJsonObject cObj;
            cObj["id"] = static_cast<qint64>(conn->getId());
            cObj["fromNodeId"] = static_cast<qint64>(conn->getFromNodeId());
            cObj["fromPortId"] = QString::fromStdString(conn->getFromPortId());
            cObj["toNodeId"] = static_cast<qint64>(conn->getToNodeId());
            cObj["toPortId"] = QString::fromStdString(conn->getToPortId());
            cObj["dataType"] = static_cast<int>(conn->getDataType());
            connArray.append(cObj);
        }
    }
    root["connections"] = connArray;

    QJsonDocument doc(root);
    return doc.toJson(QJsonDocument::Indented);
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
