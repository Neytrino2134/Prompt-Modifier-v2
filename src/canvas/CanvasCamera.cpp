#include "CanvasCamera.h"
#include "NodePresentation.h"
#include <algorithm>
#include <cmath>

namespace Canvas {

CanvasCamera::CanvasCamera()
    : m_position{0.0f, 0.0f}, m_zoom{1.0f} {
}

void CanvasCamera::setZoom(float zoom) {
    m_zoom = std::clamp(zoom, MIN_ZOOM, MAX_ZOOM);
    NodePresentation::zoom=m_zoom;
}

void CanvasCamera::pan(float deltaScreenX, float deltaScreenY) {
    // Screen delta divided by zoom equals world delta to move opposite
    m_position.x -= deltaScreenX / m_zoom;
    m_position.y -= deltaScreenY / m_zoom;
}

void CanvasCamera::zoomAt(float screenX, float screenY, float zoomDeltaFactor, float viewportWidth, float viewportHeight) {
    // 1. Convert cursor screen pos to world pos before zoom
    Point2D worldBefore = screenToWorld(screenX, screenY, viewportWidth, viewportHeight);

    // 2. Adjust zoom
    float newZoom = std::clamp(m_zoom * zoomDeltaFactor, MIN_ZOOM, MAX_ZOOM);
    if (std::abs(newZoom - m_zoom) < 1e-6f) {
        return;
    }
    m_zoom = newZoom;
    NodePresentation::zoom=m_zoom;

    // 3. Adjust camera center so that worldBefore is still at screenX, screenY
    // screenX = (worldX - camX) * zoom + vw/2  =>  worldX - (screenX - vw/2)/zoom = camX
    m_position.x = worldBefore.x - (screenX - viewportWidth * 0.5f) / m_zoom;
    m_position.y = worldBefore.y - (screenY - viewportHeight * 0.5f) / m_zoom;
}

Point2D CanvasCamera::screenToWorld(float screenX, float screenY, float viewportWidth, float viewportHeight) const {
    float worldX = m_position.x + (screenX - viewportWidth * 0.5f) / m_zoom;
    float worldY = m_position.y + (screenY - viewportHeight * 0.5f) / m_zoom;
    return {worldX, worldY};
}

Point2D CanvasCamera::worldToScreen(float worldX, float worldY, float viewportWidth, float viewportHeight) const {
    float screenX = (worldX - m_position.x) * m_zoom + viewportWidth * 0.5f;
    float screenY = (worldY - m_position.y) * m_zoom + viewportHeight * 0.5f;
    return {screenX, screenY};
}

Rect CanvasCamera::getVisibleWorldBounds(float viewportWidth, float viewportHeight) const {
    Point2D topLeft = screenToWorld(0.0f, 0.0f, viewportWidth, viewportHeight);
    Point2D bottomRight = screenToWorld(viewportWidth, viewportHeight, viewportWidth, viewportHeight);
    return Rect{
        topLeft.x,
        topLeft.y,
        bottomRight.x - topLeft.x,
        bottomRight.y - topLeft.y
    };
}

void CanvasCamera::frameRect(const Rect& bounds, float viewportWidth, float viewportHeight, float marginFraction) {
    if (bounds.width <= 0.0f || bounds.height <= 0.0f || viewportWidth <= 0.0f || viewportHeight <= 0.0f) {
        return;
    }

    m_position.x = bounds.x + bounds.width * 0.5f;
    m_position.y = bounds.y + bounds.height * 0.5f;

    float availableW = viewportWidth * (1.0f - marginFraction * 2.0f);
    float availableH = viewportHeight * (1.0f - marginFraction * 2.0f);

    float zoomX = availableW / bounds.width;
    float zoomY = availableH / bounds.height;
    setZoom(std::min(zoomX, zoomY));
}

DirectX::XMMATRIX CanvasCamera::getViewProjectionMatrix(float viewportWidth, float viewportHeight) const {
    // Orthographic 2D projection matrix mapped to screen coordinates with camera transform:
    // Screen: [0, viewportWidth] -> [-1, 1], [0, viewportHeight] -> [1, -1] (Y down)
    // World to Screen: screen = (world - cam) * zoom + viewport/2
    // Screen to NDC: ndcX = 2 * screenX / viewportW - 1
    //                ndcY = 1 - 2 * screenY / viewportH
    // Combine:
    // ndcX = 2 * ((worldX - camX) * zoom + viewportW * 0.5) / viewportW - 1
    //      = 2 * (worldX - camX) * zoom / viewportW
    // ndcY = 1 - 2 * ((worldY - camY) * zoom + viewportH * 0.5) / viewportH
    //      = -2 * (worldY - camY) * zoom / viewportH

    float sx = (2.0f * m_zoom) / viewportWidth;
    float sy = (-2.0f * m_zoom) / viewportHeight;
    float tx = -2.0f * m_position.x * m_zoom / viewportWidth;
    float ty = 2.0f * m_position.y * m_zoom / viewportHeight;

    // DirectX uses row-major matrix layout in DirectXMath
    return DirectX::XMMATRIX(
        sx,   0.0f, 0.0f, 0.0f,
        0.0f, sy,   0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        tx,   ty,   0.0f, 1.0f
    );
}

} // namespace Canvas
