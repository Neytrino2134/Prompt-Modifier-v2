#pragma once
#include <QSizeF>

#include "../canvas/CanvasScene.h"
#include "../canvas/CanvasCamera.h"
#include <string>
#include <QByteArray>
#include <QJsonObject>

namespace Serialization {

class SceneSerializer {
public:
    static bool saveToFile(
        const std::string& filePath,
        const Canvas::CanvasScene& scene,
        const Canvas::CanvasCamera& camera
    );

    static bool loadFromFile(
        const std::string& filePath,
        Canvas::CanvasScene& outScene,
        Canvas::CanvasCamera& outCamera
    );

    static QByteArray serializeToByteArray(
        const Canvas::CanvasScene& scene,
        const Canvas::CanvasCamera& camera
    );

    static bool deserializeFromByteArray(
        const QByteArray& data,
        Canvas::CanvasScene& outScene,
        Canvas::CanvasCamera& outCamera
    );

    static bool importReactCanvas(
        const QJsonObject& reactCanvasObj,
        Canvas::CanvasScene& outScene,
        Canvas::CanvasCamera& outCamera,
        QSizeF viewportSize = {}
    );

    static QByteArray serializeSelected(const Canvas::CanvasScene& scene);
    static std::vector<std::shared_ptr<Canvas::CanvasEntity>> pasteFromByteArray(
        const QByteArray& data,
        Canvas::CanvasScene& scene,
        float offsetX = 40.0f,
        float offsetY = 40.0f
    );
};

} // namespace Serialization
