#pragma once
#include "CanvasCamera.h"
#include <QString>
#include <array>

namespace Canvas {
// A node can live outside the canvas: pinned into a dock slot over the canvas or in its own
// top-level window. Its canvas place is then taken by a small ghost card that keeps the ports.
enum class DockSlot { None, Full, Left, Right, TopLeft, TopRight, BottomLeft, BottomRight, Q1, Q2, Q3, Q4 };

namespace NodeHosting {
inline constexpr float ghostWidth = 240.f;
inline constexpr float ghostMinHeight = 56.f;
inline constexpr float ghostPortPitch = 18.f;
// Hosted nodes keep their full layout in an empty part of the world, one column per node,
// so dock panels and windows can hit-test and paint them with their own cameras.
inline constexpr float hostOrigin = 100000.f;
inline constexpr float hostStride = 20000.f;
inline constexpr float panelGap = 12.f;

// "Return to canvas" button of a ghost card, in card-local coordinates.
inline Rect ghostReturnButton(const Rect& ghost) { return {ghost.width - 66.f, ghost.height * .5f - 12.f, 54.f, 24.f}; }

inline const std::array<DockSlot, 11>& allSlots() { // not "slots": a Qt macro
    static const std::array<DockSlot, 11> all{DockSlot::Q1, DockSlot::Q2, DockSlot::TopLeft, DockSlot::BottomLeft,
                                              DockSlot::Left, DockSlot::Full, DockSlot::Right, DockSlot::TopRight,
                                              DockSlot::BottomRight, DockSlot::Q3, DockSlot::Q4};
    return all;
}

inline QString slotKey(DockSlot slot) {
    switch (slot) {
    case DockSlot::Full: return "full";
    case DockSlot::Left: return "left";
    case DockSlot::Right: return "right";
    case DockSlot::TopLeft: return "tl";
    case DockSlot::TopRight: return "tr";
    case DockSlot::BottomLeft: return "bl";
    case DockSlot::BottomRight: return "br";
    case DockSlot::Q1: return "q1";
    case DockSlot::Q2: return "q2";
    case DockSlot::Q3: return "q3";
    case DockSlot::Q4: return "q4";
    case DockSlot::None: break;
    }
    return {};
}

inline DockSlot slotFromKey(const QString& key) {
    for (auto slot : allSlots())
        if (slotKey(slot) == key) return slot;
    return DockSlot::None;
}

// English source text; callers translate it with I18n::text.
inline QString slotTitle(DockSlot slot) {
    switch (slot) {
    case DockSlot::Full: return "Full Screen";
    case DockSlot::Left: return "Left Half";
    case DockSlot::Right: return "Right Half";
    case DockSlot::TopLeft: return "Top Left";
    case DockSlot::TopRight: return "Top Right";
    case DockSlot::BottomLeft: return "Bottom Left";
    case DockSlot::BottomRight: return "Bottom Right";
    case DockSlot::Q1: return "Left Quarter";
    case DockSlot::Q2: return "Second Quarter";
    case DockSlot::Q3: return "Third Quarter";
    case DockSlot::Q4: return "Right Quarter";
    case DockSlot::None: break;
    }
    return {};
}

// Screen rectangle of a slot inside the free canvas area (canvas pixels).
inline Rect slotRect(DockSlot slot, const Rect& area) {
    const float g = panelGap, halfW = (area.width - g) * .5f, halfH = (area.height - g) * .5f;
    const float quarter = (area.width - 3 * g) * .25f;
    switch (slot) {
    case DockSlot::Full: return area;
    case DockSlot::Left: return {area.x, area.y, halfW, area.height};
    case DockSlot::Right: return {area.right() - halfW, area.y, halfW, area.height};
    case DockSlot::TopLeft: return {area.x, area.y, halfW, halfH};
    case DockSlot::TopRight: return {area.right() - halfW, area.y, halfW, halfH};
    case DockSlot::BottomLeft: return {area.x, area.bottom() - halfH, halfW, halfH};
    case DockSlot::BottomRight: return {area.right() - halfW, area.bottom() - halfH, halfW, halfH};
    case DockSlot::Q1: return {area.x, area.y, quarter, area.height};
    case DockSlot::Q2: return {area.x + quarter + g, area.y, quarter, area.height};
    case DockSlot::Q3: return {area.x + 2 * (quarter + g), area.y, quarter, area.height};
    case DockSlot::Q4: return {area.right() - quarter, area.y, quarter, area.height};
    case DockSlot::None: break;
    }
    return {};
}
} // namespace NodeHosting
} // namespace Canvas
