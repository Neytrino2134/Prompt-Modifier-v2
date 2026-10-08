#pragma once

namespace Canvas {
struct NodeVisualGeometry {
    static constexpr float frameInset=2.f;
    static constexpr float controlMargin=10.f;
    inline static int buttonSize=32;
    inline static float controlRadius=7.f;
    // Concentric outer/inner corners: outer radius = inner radius + spacing.
    inline static float frameRadius=15.f;
};
}
