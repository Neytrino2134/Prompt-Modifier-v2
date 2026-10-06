#include "SceneSerializerSupport.h"

namespace Serialization {

bool SceneSerializer::saveToFile(const std::string &filePath, const Canvas::CanvasScene &scene,
                                 const Canvas::CanvasCamera &camera) {
    QByteArray data = serializeToByteArray(scene, camera);
    QSaveFile file(QString::fromStdString(filePath));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(data) == data.size() && file.commit();
}

bool SceneSerializer::loadFromFile(const std::string &filePath, Canvas::CanvasScene &outScene,
                                   Canvas::CanvasCamera &outCamera) {
    QFile file(QString::fromStdString(filePath));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    return deserializeFromByteArray(file.readAll(), outScene, outCamera);
}

} // namespace Serialization
