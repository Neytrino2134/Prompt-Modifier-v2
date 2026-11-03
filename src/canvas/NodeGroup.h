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
// Header buttons, left to right, as in the Electron GroupView.
enum class Button { Rename, Copy, Duplicate, SaveToCatalog, SaveToDisk, Ungroup, Count };
constexpr int buttonCount = int(Button::Count);
constexpr float buttonSize = 30.f, buttonGap = 2.f;
inline Rect button(const Rect &frame, int index) {
    const auto h = header(frame);
    const float right = h.right() - 4.f - (buttonCount - 1 - index) * (buttonSize + buttonGap);
    return {right - buttonSize, h.y + 5.f, buttonSize, buttonSize};
}
inline Rect buttonStrip(const Rect &frame) {
    const auto first = button(frame, 0), last = button(frame, buttonCount - 1);
    return {first.x, first.y, last.right() - first.x, first.height};
}
// Header button under a point, or -1.
inline int buttonAt(const Rect &frame, float x, float y) {
    for (int i = 0; i < buttonCount; ++i)
        if (button(frame, i).contains(x, y))
            return i;
    return -1;
}
} // namespace NodeGroupLayout

} // namespace Canvas
