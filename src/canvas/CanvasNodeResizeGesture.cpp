#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

bool CanvasWidget::updateNodeResizeCropGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if (m_isResizingNode) {
        float dx = worldPos.x - m_resizeStartWorldPos.x;
        float dy = worldPos.y - m_resizeStartWorldPos.y;

        auto ent = m_scene.getEntity(m_resizingNodeId);
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            float minW = (node->getKind() == Canvas::NodeKind::TextInput)
                             ? 380.0f
                             : ((node->getKind() == Canvas::NodeKind::ImageOutput) ? 480.0f : 220.0f);
            float minH = (node->getKind() == Canvas::NodeKind::TextInput)
                             ? 240.0f
                             : ((node->getKind() == Canvas::NodeKind::ImageOutput)
                                    ? 720.0f
                                    : (node->getHeaderHeight() + 70.0f));
            if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                minW = 1040.0f;
                minH = 700.0f;
            }
            float newW = std::max(minW, m_resizeInitialBounds.width + dx);
            float newH = std::max(minH, m_resizeInitialBounds.height + dy);

            if (m_snapToGrid) {
                newW = std::max(minW, std::round(newW / 20.0f) * 20.0f);
                newH = std::max(minH, std::round(newH / 20.0f) * 20.0f);
            }

            if (node->getBounds().width == newW && node->getBounds().height == newH)
                return true;
            m_scene.updateEntityBounds(
                node->getId(), Canvas::Rect{m_resizeInitialBounds.x, m_resizeInitialBounds.y, newW, newH});
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            if (m_textController.isActive() && m_textController.getActiveNodeId() == node->getId()) {
                m_textController.refreshFieldLayout(m_scene);
            }
        }
        return true;
    }

    if (m_draggingCropNodeId != 0 && m_draggingCropHandle >= 0) {
        auto ent = m_scene.getEntity(m_draggingCropNodeId);
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            float dx = (worldPos.x - m_cropDragStartWorldPos.x) / std::max(50.0f, node->getBounds().width);
            float dy = (worldPos.y - m_cropDragStartWorldPos.y) / std::max(50.0f, node->getBounds().height);

            float nx = m_cropInitialBounds.x();
            float ny = m_cropInitialBounds.y();
            float nw = m_cropInitialBounds.width();
            float nh = m_cropInitialBounds.height();

            if (m_draggingCropHandle == 8) { // Move
                nx = std::clamp(nx + dx, 0.0f, 1.0f - nw);
                ny = std::clamp(ny + dy, 0.0f, 1.0f - nh);
            } else {
                if (m_draggingCropHandle == 0 || m_draggingCropHandle == 3 ||
                    m_draggingCropHandle == 6) { // Left (NW, SW, W)
                    float newX = std::clamp(nx + dx, 0.0f, nx + nw - 0.05f);
                    nw += nx - newX;
                    nx = newX;
                }
                if (m_draggingCropHandle == 1 || m_draggingCropHandle == 2 ||
                    m_draggingCropHandle == 7) { // Right (NE, SE, E)
                    nw = std::clamp(nw + dx, 0.05f, 1.0f - nx);
                }
                if (m_draggingCropHandle == 0 || m_draggingCropHandle == 1 ||
                    m_draggingCropHandle == 4) { // Top (NW, NE, N)
                    float newY = std::clamp(ny + dy, 0.0f, ny + nh - 0.05f);
                    nh += ny - newY;
                    ny = newY;
                }
                if (m_draggingCropHandle == 2 || m_draggingCropHandle == 3 ||
                    m_draggingCropHandle == 5) { // Bottom (SE, SW, S)
                    nh = std::clamp(nh + dy, 0.05f, 1.0f - ny);
                }
            }

            const QRectF current(node->getCropX(),node->getCropY(),node->getCropW(),node->getCropH());
            if (current == QRectF(nx, ny, nw, nh))
                return true;
            node->setCropBounds(nx, ny, nw, nh);
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return true;
    }

    return false;
}

} // namespace UI
