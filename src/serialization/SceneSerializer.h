#pragma once

#include "../canvas/CanvasScene.h"
#include "../canvas/CanvasCamera.h"
#include <string>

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
};

} // namespace Serialization
