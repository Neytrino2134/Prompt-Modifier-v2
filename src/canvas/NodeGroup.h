#pragma once

#include "CanvasEntity.h"
#include "NodePresentation.h"
#include <algorithm>
#include <string>
#include <vector>

namespace Canvas {

// A titled frame around canvas entities. Only membership is stored: the frame follows its
// members (CanvasScene::groupFrame), so moving a group is moving its members.
struct NodeGroup {
    uint64_t id{0};
    std::string title;
    std::vector<EntityId> members; // ids of deleted entities stay, so undoing a delete restores them
    bool collapsed{false}; // only the header is shown; members are hidden
    bool grouping{false};  // the alignment toolbar under the header is open
    bool locked{false};    // members cannot be selected, moved or resized; the frame cannot be dragged
    bool palette{false};   // the colour panel above the header is open
    std::string color;     // "#rrggbb" tint of the header, outline and background; empty = theme default
    bool operator==(const NodeGroup &) const = default;
};

namespace NodeGroupLayout {
// Same margins as the Electron build's calculateGroupBounds.
constexpr float padding = 30.f, topPadding = 70.f, headerHeight = 40.f, headerInset = 3.f, radius = 12.f;
// Adaptive titles: the header grows when zoomed out (capped to fit the top padding); below 30 % the
// group switches to a simple mode with only its title.
inline float headerScale() { return std::min(1.6f, NodePresentation::titleScale()); }
inline bool simpleMode() { return NodePresentation::simple(); }
inline Rect header(const Rect &frame) {
    return {frame.x + headerInset, frame.y + headerInset, frame.width - headerInset * 2.f, headerHeight * headerScale()};
}
// Header buttons, left to right, as in the Electron GroupView.
enum class Button { Collapse, Grouping, Lock, Palette, Rename, Copy, Duplicate, SaveToCatalog, SaveToDisk, Ungroup, Count };
constexpr int buttonCount = int(Button::Count);
constexpr float buttonSize = 30.f, buttonGap = 2.f;
// Collapse, Grouping, Lock and Palette sit left of the title, the rest on the right.
constexpr int leftButtonCount = 4;
inline Rect button(const Rect &frame, int index) {
    const auto h = header(frame);
    const float s = headerScale(), size = buttonSize * s, gap = buttonGap * s;
    if (index < leftButtonCount)
        return {h.x + 4.f * s + index * (size + gap), h.y + 5.f * s, size, size};
    const float right = h.right() - 4.f * s - (buttonCount - 1 - index) * (size + gap);
    return {right - size, h.y + 5.f * s, size, size};
}
inline Rect stripOf(const Rect &frame, int firstIndex, int lastIndex) {
    const auto first = button(frame, firstIndex), last = button(frame, lastIndex);
    return {first.x, first.y, last.right() - first.x, first.height};
}
inline Rect leftStrip(const Rect &frame) { return stripOf(frame, 0, leftButtonCount - 1); }
inline Rect buttonStrip(const Rect &frame) { return stripOf(frame, leftButtonCount, buttonCount - 1); }
// Header button under a point, or -1.
inline int buttonAt(const Rect &frame, float x, float y) {
    if (simpleMode())
        return -1;
    for (int i = 0; i < buttonCount; ++i)
        if (button(frame, i).contains(x, y))
            return i;
    return -1;
}
// Alignment toolbar under the header (shown by the Grouping button): align x6, distribute/pack X, distribute/pack Y.
constexpr int toolCount = 12; // undo, redo, align x6, distribute/pack X, distribute/pack Y
constexpr float toolSize = 22.f, toolGap = 2.f, toolSeparator = 8.f;
// It floats above the frame and scales with the header, so it always has room.
inline bool toolbarVisible() { return !simpleMode(); }
inline Rect toolbarButton(const Rect &frame, int index) {
    const float s = headerScale();
    const int separators = (index >= 2) + (index >= 5) + (index >= 8) + (index >= 10);
    return {frame.x + (12.f + index * (toolSize + toolGap) + separators * toolSeparator) * s,
            frame.y - (toolSize + 8.f) * s, toolSize * s, toolSize * s};
}
inline Rect toolbarRect(const Rect &frame) {
    const auto first = toolbarButton(frame, 0), last = toolbarButton(frame, toolCount - 1);
    const float s = headerScale();
    return {first.x - 4.f * s, first.y - 3.f * s, last.right() - first.x + 8.f * s, (toolSize + 6.f) * s};
}
inline int toolbarAt(const Rect &frame, float x, float y) {
    if (!toolbarVisible())
        return -1;
    for (int i = 0; i < toolCount; ++i)
        if (toolbarButton(frame, i).contains(x, y))
            return i;
    return -1;
}
// Colour panel (Palette button): index 0 resets to the theme colour, 1.. are the swatches. It floats above the
// frame like the alignment toolbar and steps one row higher while that toolbar is open too.
constexpr int paletteCount = 10;
inline const char *paletteColor(int index) {
    static const char *const colors[paletteCount] = {"",        "#22d3ee", "#3b82f6", "#a855f7", "#ec4899",
                                                     "#ef4444", "#f97316", "#facc15", "#22c55e", "#e2e8f0"};
    return colors[index];
}
inline Rect paletteButton(const Rect &frame, int index, bool raised) {
    const float s = headerScale();
    return {frame.x + (12.f + index * (toolSize + toolGap)) * s,
            frame.y - (toolSize + 8.f) * s * (raised ? 2.f : 1.f), toolSize * s, toolSize * s};
}
inline Rect paletteRect(const Rect &frame, bool raised) {
    const auto first = paletteButton(frame, 0, raised), last = paletteButton(frame, paletteCount - 1, raised);
    const float s = headerScale();
    return {first.x - 4.f * s, first.y - 3.f * s, last.right() - first.x + 8.f * s, (toolSize + 6.f) * s};
}
inline int paletteAt(const Rect &frame, bool raised, float x, float y) {
    if (!toolbarVisible())
        return -1;
    for (int i = 0; i < paletteCount; ++i)
        if (paletteButton(frame, i, raised).contains(x, y))
            return i;
    return -1;
}
// Frame height with only the header showing.
inline float collapsedHeight() { return headerInset * 2.f + headerHeight * headerScale(); }
} // namespace NodeGroupLayout

} // namespace Canvas
