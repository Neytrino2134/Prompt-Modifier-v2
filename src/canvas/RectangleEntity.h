#pragma once

#include "CanvasEntity.h"
#include <DirectXMath.h>
#include <algorithm>

namespace Canvas {

// A visual mark: only the border of a rectangle is drawn (same line style as mind-map arrows), above nodes
// and nodeless elements. Drawn over an image or text frame it is attached to it and follows its position and
// size; otherwise it lies freely on the canvas. Being an entity, it can be selected, moved, resized, grouped.
class RectangleEntity : public CanvasEntity {
public:
    // Half width of the clickable border band, in world units; the canvas keeps it ~8 screen pixels.
    static inline float hitTolerance = 8.f;

    RectangleEntity(EntityId id, const Rect& bounds) : CanvasEntity(id, EntityType::Rectangle, bounds) {}

    DirectX::XMFLOAT4 color{0.133f, 0.827f, 0.933f, 1.0f}; // cyan #22d3ee, like new arrows
    EntityId attachedId{0};   // image or text frame this mark sticks to, 0 = free
    // Bookkeeping of CanvasScene::syncRectangles: where the object and the mark were when last in step.
    Rect lastParent{0, 0, 1, 1}, lastSelf{0, 0, 1, 1};
    bool anchored{false};

    // Hollow: only the border band is hit, so objects under the interior keep their clicks. While the mark is
    // selected its whole body is a move handle.
    bool hitTest(float x, float y) const override {
        const float t = hitTolerance;
        if (x < m_bounds.x - t || x > m_bounds.right() + t || y < m_bounds.y - t || y > m_bounds.bottom() + t)
            return false;
        if (m_isSelected)
            return true;
        const float inner = std::min(t, std::min(m_bounds.width, m_bounds.height) * .5f);
        const bool deep = x > m_bounds.x + inner && x < m_bounds.right() - inner && y > m_bounds.y + inner &&
                          y < m_bounds.bottom() - inner;
        return !deep;
    }
};

} // namespace Canvas
