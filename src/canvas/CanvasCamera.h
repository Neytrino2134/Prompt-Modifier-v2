#pragma once

#include <DirectXMath.h>
#include <algorithm>

namespace Canvas {

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    float left() const { return x; }
    float top() const { return y; }
    float right() const { return x + width; }
    float bottom() const { return y + height; }

    bool contains(float px, float py) const {
        return px >= left() && px <= right() && py >= top() && py <= bottom();
    }

    bool intersects(const Rect& o) const {
        return !(left() > o.right() || right() < o.left() ||
                 top() > o.bottom() || bottom() < o.top());
    }

    Rect normalized() const {
        Rect r = *this;
        if (r.width < 0.0f) {
            r.x += r.width;
            r.width = -r.width;
        }
        if (r.height < 0.0f) {
            r.y += r.height;
            r.height = -r.height;
        }
        return r;
    }
};

struct Point2D {
    float x = 0.0f;
    float y = 0.0f;
};

class CanvasCamera {
public:
    CanvasCamera();

    // World coordinates of the center of the camera view
    Point2D getPosition() const { return m_position; }
    void setPosition(const Point2D& pos) { m_position = pos; }
    void setPosition(float x, float y) { m_position = {x, y}; }

    // Zoom level (1.0 = 100%, 0.01 = 1%, 20.0 = 2000%)
    float getZoom() const { return m_zoom; }
    void setZoom(float zoom);

    // Pan camera by delta in screen pixels
    void pan(float deltaScreenX, float deltaScreenY);

    // Zoom camera focused on a specific screen position
    void zoomAt(float screenX, float screenY, float zoomDeltaFactor, float viewportWidth, float viewportHeight);

    // Coordinate conversions
    Point2D screenToWorld(float screenX, float screenY, float viewportWidth, float viewportHeight) const;
    Point2D worldToScreen(float worldX, float worldY, float viewportWidth, float viewportHeight) const;

    // Viewport world bounds for culling
    Rect getVisibleWorldBounds(float viewportWidth, float viewportHeight) const;

    // Frame a bounding rectangle to fit in the viewport
    void frameRect(const Rect& bounds, float viewportWidth, float viewportHeight, float marginFraction = 0.1f);

    // DirectX Matrices
    DirectX::XMMATRIX getViewProjectionMatrix(float viewportWidth, float viewportHeight) const;

    static constexpr float MIN_ZOOM = 0.10f; // 10%
    static constexpr float MAX_ZOOM = 3.00f; // 300%

private:
    Point2D m_position{0.0f, 0.0f};
    float m_zoom{1.0f};
};

} // namespace Canvas
