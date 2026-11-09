#pragma once
#include "../canvas/NodeEntity.h"
#include <memory>
#include <string>
#include <vector>

namespace Rendering {
// A docked node drawn over the canvas (or into its own window) with a camera of its own.
struct HostedNodeView {
    std::shared_ptr<Canvas::NodeEntity> node;
    Canvas::CanvasCamera camera;
    Canvas::Rect screenRect;
    float frameWidth{0.f}; // > 0: always outline the card with this width (mini-app window frame)
};

// A pre-rasterized card: ghost cards live in world space, dock UI sprites in canvas pixels.
struct HostedSprite {
    Canvas::Rect rect;
    std::string textureKey;
    float opacity{1.f};
};

// A node group frame in world space, drawn under the wires and nodes.
struct GroupFrameView {
    Canvas::Rect rect;
    bool active{false}; // drop target or being dragged
    bool tinted{false}; // the group has its own colour (header, outline and background take its tone)
    float r{0.f}, g{0.f}, b{0.f};
};

struct HostedNodeFrame {
    std::vector<GroupFrameView> groupFrames;
    std::vector<HostedSprite> groupLabels; // world space, over the frames
    std::vector<HostedSprite> ghosts;
    std::vector<std::shared_ptr<Canvas::NodeEntity>> ghostNodes; // ports drawn on the ghost cards
    std::vector<HostedSprite> backdrops; // canvas pixels, under the docked nodes
    std::vector<HostedNodeView> docked;
    std::vector<HostedSprite> overlays; // canvas pixels, drawn over the glass panels below
    // Backgrounds of the dock target panels and labels: they go through the app's glass panel
    // material (glass or flat gradient, border colour/visibility from the appearance settings).
    struct Panel {
        Canvas::Rect rect;
        float radius;
        float opacity;
    };
    std::vector<Panel> glassPanels;
};
} // namespace Rendering
