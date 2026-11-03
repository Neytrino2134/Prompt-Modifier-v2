#pragma once

#include "CanvasEntity.h"
#include <string>
#include <vector>

namespace Canvas {

// A titled frame around canvas entities. Only membership is stored: the frame follows its
// members (CanvasScene::groupFrame), so moving a group is moving its members.
struct NodeGroup {
    uint64_t id{0};
    std::string title;
    std::vector<EntityId> members; // ids of deleted entities stay, so undoing a delete restores them
    bool operator==(const NodeGroup &) const = default;
};

namespace NodeGroupLayout {
// Same margins as the Electron build's calculateGroupBounds.
constexpr float padding = 30.f, topPadding = 70.f, headerHeight = 40.f, headerInset = 3.f, radius = 12.f;
inline Rect header(const Rect &frame) {
    return {frame.x + headerInset, frame.y + headerInset, frame.width - headerInset * 2.f, headerHeight};
}
inline Rect closeButton(const Rect &frame) {
    const auto h = header(frame);
    return {h.right() - 34.f, h.y + 5.f, 30.f, 30.f};
}
} // namespace NodeGroupLayout

} // namespace Canvas
