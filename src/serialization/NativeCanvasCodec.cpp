#include "SceneSerializerSupport.h"
#include "core/text/NoteNodeState.h"

namespace Serialization {

QByteArray SceneSerializer::serializeToByteArray(const Canvas::CanvasScene &scene,
                                                 const Canvas::CanvasCamera &camera) {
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
    const auto &allEntities = scene.getAllEntities();
    for (const auto &[id, entity] : allEntities) {
        if (!entity)
            continue;
        QJsonObject entObj;
        entObj["id"] = static_cast<qint64>(entity->getId());
        entObj["type"] = static_cast<int>(entity->getType());
        entObj["title"] = QString::fromStdString(entity->getTitle());
        entObj["zOrder"] = entity->getZOrder();

        // A docked/detached node is stored at its canvas place and size; the host is reapplied on load.
        const auto hosted = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        const Canvas::Rect &b = hosted && hosted->isHosted() ? hosted->restoreBounds() : entity->getBounds();
        if (hosted && hosted->dockSlot() != Canvas::DockSlot::None)
            entObj["dock"] = Canvas::NodeHosting::slotKey(hosted->dockSlot());
        if (hosted && hosted->isInWindow())
            entObj["detachedWindow"] = true;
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
                if (img->isTextFrame()) {
                    entObj["textFrame"] = true;
                    entObj["text"] = QString::fromStdString(img->getText());
                    entObj["fontSize"] = img->textStyle().fontSize;
                    entObj["bold"] = img->textStyle().bold;
                    entObj["italic"] = img->textStyle().italic;
                    entObj["align"] = img->textStyle().align;
                    entObj["textColor"] = QString::fromStdString(img->textStyle().color);
                }
            }
        } else if (entity->getType() == Canvas::EntityType::Rectangle) {
            if (auto mark = std::dynamic_pointer_cast<Canvas::RectangleEntity>(entity)) {
                entObj["rectColor"] = QJsonArray{mark->color.x, mark->color.y, mark->color.z, mark->color.w};
                if (mark->attachedId)
                    entObj["attachedTo"] = static_cast<qint64>(mark->attachedId);
            }
        } else if (entity->getType() == Canvas::EntityType::Node) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (node) {
                entObj["kind"] = static_cast<int>(node->getKind());
                entObj["inputPorts"] = serializePorts(node->getInputPorts());
                entObj["outputPorts"] = serializePorts(node->getOutputPorts());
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
                entObj["headerHidden"] = node->isHeaderHidden();
                entObj["pinned"] = node->isPinned();
                auto strings = [](const auto &values) {
                    QJsonArray a;
                    for (const auto &v : values)
                        a.append(QString::fromStdString(v));
                    return a;
                };
                entObj["editorInputImages"] = strings(node->getEditorInputImages());
                entObj["editorInputImagesB"] = strings(node->getEditorInputImagesB());
                entObj["editorOutputImages"] = strings(node->getEditorOutputImages());
                entObj["generatedSlicePaths"] = strings(node->getGeneratedSlicePaths());
                entObj["historyOutputs"] = strings(node->getHistoryOutputs());
                entObj["batchFiles"] = strings(node->getBatchFiles());
                entObj["selectedBatchIndex"] = node->getSelectedBatchIndex();
                entObj["selectedFrameIndex"] = node->getSelectedFrameIndex();

                QJsonObject propsObj;
                for (const auto &[k, v] : node->getProperties()) {
                    if (k == "active_task_ids" || k == "active_batch_id" || k.starts_with("frame_status_"))
                        continue;
                    propsObj[QString::fromStdString(k)] = QString::fromStdString(v);
                }
                entObj["properties"] = propsObj;

                QJsonArray tagsArr;
                for (const auto &tag : node->getTags()) {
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
    const auto &allConnections = scene.getAllConnections();
    for (const auto &[cid, conn] : allConnections) {
        if (!conn)
            continue;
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

    // 4. Save Groups (members that no longer exist are dropped)
    QJsonArray groupArray;
    for (const auto &group : scene.groups()) {
        QJsonArray members;
        for (auto id : group.members)
            if (scene.getEntity(id))
                members.append(static_cast<qint64>(id));
        if (members.isEmpty())
            continue;
        QJsonObject gObj;
        gObj["id"] = static_cast<qint64>(group.id);
        gObj["title"] = QString::fromStdString(group.title);
        gObj["nodeIds"] = members;
        if (group.collapsed)
            gObj["collapsed"] = true;
        if (group.locked)
            gObj["locked"] = true;
        if (!group.color.empty())
            gObj["color"] = QString::fromStdString(group.color);
        groupArray.append(gObj);
    }
    if (!groupArray.isEmpty())
        root["groups"] = groupArray;

    // 5. Save mind-map arrows (arrows of deleted objects are dropped)
    QJsonArray arrowArray;
    for (const auto &[aid, arrow] : scene.getAllArrows()) {
        if ((arrow->fromId && !scene.getEntity(arrow->fromId)) || (arrow->toId && !scene.getEntity(arrow->toId)))
            continue;
        QJsonObject aObj;
        aObj["id"] = static_cast<qint64>(arrow->id);
        aObj["from"] = static_cast<qint64>(arrow->fromId);
        aObj["to"] = static_cast<qint64>(arrow->toId);
        aObj["fromX"] = arrow->fromPoint.x;
        aObj["fromY"] = arrow->fromPoint.y;
        aObj["toX"] = arrow->toPoint.x;
        aObj["toY"] = arrow->toPoint.y;
        aObj["style"] = static_cast<int>(arrow->style);
        aObj["color"] = QJsonArray{arrow->color.x, arrow->color.y, arrow->color.z, arrow->color.w};
        arrowArray.append(aObj);
    }
    if (!arrowArray.isEmpty())
        root["arrows"] = arrowArray;

    QJsonDocument doc(root);
    return doc.toJson(QJsonDocument::Indented);
}

bool SceneSerializer::deserializeFromByteArray(const QByteArray &data, Canvas::CanvasScene &outScene,
                                               Canvas::CanvasCamera &outCamera) {
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull() || !doc.isObject()) {
        return false;
    }

    QJsonObject root = doc.object();
    // Check if this is a React Canvas (.PMC)
    if ((root.contains("nodes") && root["nodes"].isArray() && root.contains("connections") &&
         root["connections"].isArray() && !root.contains("format")) ||
        root["type"].toString() == "prompt-modifier-canvas") {
        return importReactCanvas(root, outScene, outCamera);
    }

    if (!root["entities"].isArray() || !root["connections"].isArray() || !root["camera"].isObject())
        return false;
    if (root["version"].toInt() < 2 || root["version"].toInt() > 3)
        return false;
    if (root.contains("format") && root["format"].toString() != "PromptModifier2.Canvas")
        return false;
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
        for (const auto &val : entityArray) {
            if (!val.isObject())
                continue;
            QJsonObject entObj = val.toObject();

            Canvas::EntityId id =
                static_cast<Canvas::EntityId>(entObj["id"].toInteger(outScene.generateId()));
            Canvas::EntityType type = static_cast<Canvas::EntityType>(entObj["type"].toInt(0));
            float x = entObj["x"].toDouble(0.0);
            float y = entObj["y"].toDouble(0.0);
            float w = entObj["width"].toDouble(300.0);
            float h = entObj["height"].toDouble(200.0);
            float zOrder = entObj["zOrder"].toDouble(1.0);
            std::string title = entObj["title"].toString().toStdString();
            if (title == "Gemini Chat") title = "AI Chat"; // the node now serves Google and OpenAI models

            if (type == Canvas::EntityType::Image) {
                std::string imgPath = entObj["filePath"].toString().toStdString();
                int origW = entObj["origWidth"].toInt(0);
                int origH = entObj["origHeight"].toInt(0);

                auto imgEntity = std::make_shared<Canvas::ImageEntity>(id, imgPath, Canvas::Rect{x, y, w, h},
                                                                       origW, origH);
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
                outScene.addEntity(imgEntity);
            } else if (type == Canvas::EntityType::Rectangle) {
                auto mark = std::make_shared<Canvas::RectangleEntity>(id, Canvas::Rect{x, y, w, h});
                const auto c = entObj["rectColor"].toArray();
                if (c.size() == 4)
                    mark->color = {float(c[0].toDouble()), float(c[1].toDouble()), float(c[2].toDouble()), float(c[3].toDouble())};
                mark->attachedId = static_cast<Canvas::EntityId>(entObj["attachedTo"].toInteger(0));
                mark->setZOrder(zOrder);
                mark->setTitle(title);
                outScene.addEntity(mark);
            } else if (type == Canvas::EntityType::Node) {
                Canvas::NodeKind kind = static_cast<Canvas::NodeKind>(entObj["kind"].toInt(0));
                auto node = Canvas::NodeFactory::createNode(kind, id, x, y, title);
                if (node) {
                    restorePorts(entObj, node);
                    node->setBounds(kind == Canvas::NodeKind::RerouteDot ? Canvas::Rect{x, y, 80.0f, 40.0f}
                                                                         : Canvas::Rect{x, y, w, h});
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
                    node->setAutoDownload(entObj["autoDownload"].toBool(false));
                    node->setBatchApiMode(entObj["batchApiMode"].toBool(false));
                    node->setCollapsed(kind != Canvas::NodeKind::RerouteDot &&
                                       entObj["collapsed"].toBool(false));
                    node->setHeaderHidden(kind != Canvas::NodeKind::RerouteDot &&
                                          entObj["headerHidden"].toBool(false));
                    node->setPinned(entObj["pinned"].toBool(false));
                    if (entObj.contains("properties") && entObj["properties"].isObject()) {
                        QJsonObject propsObj = entObj["properties"].toObject();
                        for (auto it = propsObj.begin(); it != propsObj.end(); ++it) {
                            node->setProperty(it.key().toStdString(), it.value().toString().toStdString());
                        }
                    }

                    restoreCollections(entObj, *node);
                    if(kind==Canvas::NodeKind::Note)Core::Text::NoteNodeState::fromNode(*node).saveToNode(*node);
                    const auto dock = Canvas::NodeHosting::slotFromKey(entObj["dock"].toString());
                    if (kind != Canvas::NodeKind::RerouteDot && (dock != Canvas::DockSlot::None || entObj["detachedWindow"].toBool()))
                        node->setHosting(dock, dock == Canvas::DockSlot::None, node->getBounds());
                    if (entObj.contains("tags") && entObj["tags"].isArray()) {
                        QJsonArray tagsArr = entObj["tags"].toArray();
                        std::vector<std::string> tags;
                        for (const auto &t : tagsArr) {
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
        for (const auto &val : connArray) {
            if (!val.isObject())
                continue;
            QJsonObject cObj = val.toObject();

            Canvas::EntityId fromNodeId = static_cast<Canvas::EntityId>(cObj["fromNodeId"].toInteger(0));
            std::string fromPortId = cObj["fromPortId"].toString().toStdString();
            Canvas::EntityId toNodeId = static_cast<Canvas::EntityId>(cObj["toNodeId"].toInteger(0));
            std::string toPortId = cObj["toPortId"].toString().toStdString();
            Canvas::PortDataType dType = static_cast<Canvas::PortDataType>(cObj["dataType"].toInt(0));

            outScene.addConnection(fromNodeId, fromPortId, toNodeId, toPortId, dType);
        }
    }

    // 4. Load Groups
    std::vector<Canvas::NodeGroup> groups;
    for (const auto &val : root["groups"].toArray()) {
        const auto gObj = val.toObject();
        Canvas::NodeGroup group;
        group.id = static_cast<uint64_t>(gObj["id"].toInteger(0));
        group.title = gObj["title"].toString().toStdString();
        group.collapsed = gObj["collapsed"].toBool(false);
        group.locked = gObj["locked"].toBool(false);
        group.color = gObj["color"].toString().toStdString();
        for (const auto &member : gObj["nodeIds"].toArray())
            if (const auto id = static_cast<Canvas::EntityId>(member.toInteger(0)); outScene.getEntity(id))
                group.members.push_back(id);
        if (group.members.empty())
            continue;
        groups.push_back(std::move(group));
    }
    uint64_t nextId = 1;
    for (const auto &group : groups)
        nextId = std::max(nextId, group.id + 1);
    for (auto &group : groups)
        if (!group.id)
            group.id = nextId++;
    outScene.setGroups(std::move(groups));

    // 5. Load mind-map arrows
    for (const auto &val : root["arrows"].toArray()) {
        const auto aObj = val.toObject();
        auto arrow = std::make_shared<Canvas::CanvasArrow>();
        arrow->id = static_cast<Canvas::ArrowId>(aObj["id"].toInteger(0));
        if (!arrow->id)
            arrow->id = outScene.generateArrowId();
        arrow->fromId = static_cast<Canvas::EntityId>(aObj["from"].toInteger(0));
        arrow->toId = static_cast<Canvas::EntityId>(aObj["to"].toInteger(0));
        if ((arrow->fromId && !outScene.getEntity(arrow->fromId)) || (arrow->toId && !outScene.getEntity(arrow->toId)))
            continue;
        arrow->fromPoint = {float(aObj["fromX"].toDouble()), float(aObj["fromY"].toDouble())};
        arrow->toPoint = {float(aObj["toX"].toDouble()), float(aObj["toY"].toDouble())};
        arrow->style = static_cast<Canvas::ArrowStyle>(std::clamp(aObj["style"].toInt(0), 0, 2));
        if (const auto c = aObj["color"].toArray(); c.size() == 4)
            arrow->color = {float(c[0].toDouble()), float(c[1].toDouble()), float(c[2].toDouble()), float(c[3].toDouble())};
        outScene.addArrow(arrow);
    }

    return true;
}

} // namespace Serialization
