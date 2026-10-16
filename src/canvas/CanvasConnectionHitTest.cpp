#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"

namespace UI {

std::shared_ptr<Canvas::ConnectionEntity> CanvasWidget::hitTestConnection(const Canvas::Point2D &worldPos,
                                                                          float hitThreshold) const {
    std::shared_ptr<Canvas::ConnectionEntity> bestConn = nullptr;
    float minDistance = hitThreshold;

    for (const auto &[cid, conn] : m_scene.getAllConnections()) {
        auto fromNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getFromNodeId()));
        auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getToNodeId()));
        if (!fromNode || !toNode)
            continue;

        Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
        Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());

        // Fast bounding box check
        Canvas::Rect connBounds{std::min(p0.x, p3.x) - hitThreshold - 20.0f,
                                std::min(p0.y, p3.y) - hitThreshold - 20.0f,
                                std::abs(p3.x - p0.x) + (hitThreshold + 20.0f) * 2.0f,
                                std::abs(p3.y - p0.y) + (hitThreshold + 20.0f) * 2.0f};
        if (!connBounds.contains(worldPos.x, worldPos.y))
            continue;

        float d = hitThreshold + 1.0f;
        if (m_wireStyle==2) {
            d=distanceToSegment(worldPos,p0,p3);
        } else if (m_orthogonalWires) {
            std::vector<Canvas::Point2D> pts;
            pts.push_back(p0);
            const float margin = 24.0f;
            if (p3.x > p0.x + margin * 2.0f) {
                float midX = (p0.x + p3.x) * 0.5f;
                pts.push_back({midX, p0.y});
                pts.push_back({midX, p3.y});
            } else {
                float stepOutX = p0.x + margin;
                float stepInX = p3.x - margin;
                float midY = (p0.y + p3.y) * 0.5f;
                pts.push_back({stepOutX, p0.y});
                pts.push_back({stepOutX, midY});
                pts.push_back({stepInX, midY});
                pts.push_back({stepInX, p3.y});
            }
            pts.push_back(p3);

            for (size_t i = 0; i < pts.size() - 1; ++i) {
                float segDist = distanceToSegment(worldPos, pts[i], pts[i + 1]);
                if (segDist < d)
                    d = segDist;
            }
        } else {
            float dx = std::abs(p3.x - p0.x);
            float handleOffset = std::max(60.0f, dx * 0.5f);
            Canvas::Point2D p1{p0.x + handleOffset, p0.y};
            Canvas::Point2D p2{p3.x - handleOffset, p3.y};

            const int segments = 24;
            Canvas::Point2D prevPt = p0;
            for (int i = 1; i <= segments; ++i) {
                float t = static_cast<float>(i) / static_cast<float>(segments);
                float u = 1.0f - t;
                Canvas::Point2D pt{
                    u * u * u * p0.x + 3.0f * u * u * t * p1.x + 3.0f * u * t * t * p2.x + t * t * t * p3.x,
                    u * u * u * p0.y + 3.0f * u * u * t * p1.y + 3.0f * u * t * t * p2.y + t * t * t * p3.y};
                float segDist = distanceToSegment(worldPos, prevPt, pt);
                if (segDist < d)
                    d = segDist;
                prevPt = pt;
            }
        }

        if (d < minDistance) {
            minDistance = d;
            bestConn = conn;
        }
    }

    return bestConn;
}

} // namespace UI
