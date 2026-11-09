#include "SceneSerializerSupport.h"
#include "core/text/NoteNodeState.h"

namespace Serialization {

QByteArray SceneSerializer::serializeSelected(const Canvas::CanvasScene &scene) {
    const auto selected = scene.getSelectedEntities();
    if (selected.empty())
        return {};
    std::unordered_set<Canvas::EntityId> ids;
    for (const auto &entity : selected)
        if (entity)
            ids.insert(entity->getId());
    auto root = QJsonDocument::fromJson(serializeToByteArray(scene, Canvas::CanvasCamera{})).object();
    QJsonArray entities, connections;
    for (const auto &value : root["entities"].toArray())
        if (ids.contains(static_cast<Canvas::EntityId>(value.toObject()["id"].toInteger())))
            entities.append(value);
    for (const auto &value : root["connections"].toArray()) {
        const auto c = value.toObject();
        if (ids.contains(static_cast<Canvas::EntityId>(c["fromNodeId"].toInteger())) &&
            ids.contains(static_cast<Canvas::EntityId>(c["toNodeId"].toInteger())))
            connections.append(value);
    }
    root["entities"] = entities;
    root["connections"] = connections;
    root.remove("camera");
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

std::vector<std::shared_ptr<Canvas::CanvasEntity>>
SceneSerializer::pasteFromByteArray(const QByteArray &data, Canvas::CanvasScene &scene, float offsetX,
                                    float offsetY) {
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> createdEntities;
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull() || !doc.isObject())
        return createdEntities;

    QJsonObject root = doc.object();
    std::unordered_map<Canvas::EntityId, Canvas::EntityId> idMapping;

    scene.clearSelection();

    if (root.contains("entities") && root["entities"].isArray()) {
        QJsonArray entityArray = root["entities"].toArray();
        for (const auto &val : entityArray) {
            if (!val.isObject())
                continue;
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
                    newId, imgPath, Canvas::Rect{x, y, w, h}, origW, origH);
                imgEntity->setZOrder(zOrder);
                imgEntity->setTitle(title);
                if (entObj["textFrame"].toBool(false)) {
                    imgEntity->setTextFrame(true);
                    imgEntity->setText(entObj["text"].toString().toStdString());
                    Canvas::ImageEntity::TextStyle style;
                    style.fontSize = entObj["fontSize"].toInt(16);
                    style.bold = entObj["bold"].toBool(false);
                    style.italic = entObj["italic"].toBool(false);
                    style.align = entObj["align"].toInt(0);
                    style.color = entObj["textColor"].toString("#e2e8f0").toStdString();
                    imgEntity->setTextStyle(style);
                }
                imgEntity->setSelected(true);
                scene.addEntity(imgEntity);
                createdEntities.push_back(imgEntity);
            } else if (type == Canvas::EntityType::Node) {
                Canvas::NodeKind kind = static_cast<Canvas::NodeKind>(entObj["kind"].toInt(0));
                auto node = Canvas::NodeFactory::createNode(kind, newId, x, y, title);
                if (node) {
                    restorePorts(entObj, node);
                    node->setBounds(kind == Canvas::NodeKind::RerouteDot ? Canvas::Rect{x, y, 80.0f, 40.0f}
                                                                         : Canvas::Rect{x, y, w, h});
                    node->setAutoDownload(entObj["autoDownload"].toBool(false));
                    node->setBatchApiMode(entObj["batchApiMode"].toBool(false));
                    node->setCollapsed(kind != Canvas::NodeKind::RerouteDot &&
                                       entObj["collapsed"].toBool(false));
                    node->setHeaderHidden(kind != Canvas::NodeKind::RerouteDot &&
                                          entObj["headerHidden"].toBool(false));
                    node->setPinned(entObj["pinned"].toBool(false));
                    node->setZOrder(zOrder);
                    if (entObj.contains("subtitle"))
                        node->setSubtitle(entObj["subtitle"].toString().toStdString());
                    if (entObj.contains("contentText"))
                        node->setContentText(entObj["contentText"].toString().toStdString());
                    if (entObj.contains("imagePathA"))
                        node->setImagePathA(entObj["imagePathA"].toString().toStdString());
                    if (entObj.contains("imagePathB"))
                        node->setImagePathB(entObj["imagePathB"].toString().toStdString());
                    if (entObj.contains("outputImagePath"))
                        node->setOutputImagePath(entObj["outputImagePath"].toString().toStdString());
                    if (entObj.contains("aspectRatio"))
                        node->setAspectRatio(entObj["aspectRatio"].toString().toStdString());
                    if (entObj.contains("resolution"))
                        node->setResolution(entObj["resolution"].toString().toStdString());
                    if (entObj.contains("model"))
                        node->setModel(entObj["model"].toString().toStdString());

                    if (entObj.contains("properties") && entObj["properties"].isObject()) {
                        QJsonObject propsObj = entObj["properties"].toObject();
                        for (auto it = propsObj.begin(); it != propsObj.end(); ++it) {
                            node->setProperty(it.key().toStdString(), it.value().toString().toStdString());
                        }
                    }

                    restoreCollections(entObj, *node);
                    if(kind==Canvas::NodeKind::Note)Core::Text::NoteNodeState::fromNode(*node).saveToNode(*node);
                    if (node->getKind() == Canvas::NodeKind::BatchPrepare)
                        node->setProperty("batch_checkpoint_id", "");
                    if (entObj.contains("tags") && entObj["tags"].isArray()) {
                        QJsonArray tagsArr = entObj["tags"].toArray();
                        std::vector<std::string> tags;
                        for (const auto &t : tagsArr) {
                            tags.push_back(t.toString().toStdString());
                        }
                        node->setTags(tags);
                    }

                    node->setSelected(true);
                    scene.addEntity(node);
                    createdEntities.push_back(node);
                }
            } else if (type == Canvas::EntityType::Rectangle) {
                auto mark = std::make_shared<Canvas::RectangleEntity>(newId, Canvas::Rect{x, y, w, h});
                const auto c = entObj["rectColor"].toArray();
                if (c.size() == 4)
                    mark->color = {float(c[0].toDouble()), float(c[1].toDouble()), float(c[2].toDouble()), float(c[3].toDouble())};
                mark->attachedId = static_cast<Canvas::EntityId>(entObj["attachedTo"].toInteger(0)); // remapped below
                mark->setZOrder(zOrder);
                mark->setTitle(title);
                mark->setSelected(true);
                scene.addEntity(mark);
                createdEntities.push_back(mark);
            }
        }
        // A pasted mark stays stuck only to an object pasted with it.
        for (const auto &created : createdEntities)
            if (auto mark = std::dynamic_pointer_cast<Canvas::RectangleEntity>(created); mark && mark->attachedId) {
                const auto mapped = idMapping.find(mark->attachedId);
                mark->attachedId = mapped != idMapping.end() ? mapped->second : 0;
            }
    }

    if (root.contains("connections") && root["connections"].isArray()) {
        QJsonArray connArray = root["connections"].toArray();
        for (const auto &val : connArray) {
            if (!val.isObject())
                continue;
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
