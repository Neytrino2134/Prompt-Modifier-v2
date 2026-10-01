#include "SceneSerializer.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>

namespace Serialization {

bool SceneSerializer::saveToFile(
    const std::string& filePath,
    const Canvas::CanvasScene& scene,
    const Canvas::CanvasCamera& camera
) {
    QJsonObject root;
    root["version"] = 1;

    // Save Camera
    QJsonObject camObj;
    camObj["posX"] = camera.getPosition().x;
    camObj["posY"] = camera.getPosition().y;
    camObj["zoom"] = camera.getZoom();
    root["camera"] = camObj;

    // Save Entities
    QJsonArray entityArray;
    const auto& allEntities = scene.getAllEntities();
    for (const auto& [id, entity] : allEntities) {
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
            auto img = std::static_pointer_cast<Canvas::ImageEntity>(entity);
            entObj["filePath"] = QString::fromStdString(img->getFilePath());
            entObj["origWidth"] = img->getOriginalWidth();
            entObj["origHeight"] = img->getOriginalHeight();
        }

        entityArray.append(entObj);
    }
    root["entities"] = entityArray;

    QJsonDocument doc(root);
    QFile file(QString::fromStdString(filePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(doc.toJson(QJsonDocument::Indented));
    return true;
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

    QByteArray data = file.readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull() || !doc.isObject()) {
        return false;
    }

    QJsonObject root = doc.object();

    outScene.clear();

    // Load Camera
    if (root.contains("camera") && root["camera"].isObject()) {
        QJsonObject camObj = root["camera"].toObject();
        float px = camObj["posX"].toDouble(0.0);
        float py = camObj["posY"].toDouble(0.0);
        float zoom = camObj["zoom"].toDouble(1.0);
        outCamera.setPosition(px, py);
        outCamera.setZoom(zoom);
    }

    // Load Entities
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
            }
        }
    }

    return true;
}

} // namespace Serialization
