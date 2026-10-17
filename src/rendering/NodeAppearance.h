#pragma once
namespace Rendering {
// Cached application preferences: no settings/registry access during rendering.
struct NodeAppearance {
    inline static bool glowEnabled=true;
    inline static bool hoverBringToFront=true;
    inline static bool filledIcons=false;
};
}
