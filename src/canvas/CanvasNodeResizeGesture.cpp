#include "ImageInputPreviewGeometry.h"
#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

int CanvasWidget::imageResizeHandleAt(const Canvas::Point2D &worldPos, Canvas::EntityId *entityId) const {
    const float tol = 8.f / std::max(0.01f, m_camera.getZoom());
    auto nearby = m_scene.queryVisible(Canvas::Rect{worldPos.x - tol, worldPos.y - tol, tol * 2.f, tol * 2.f});
    for (auto it = nearby.rbegin(); it != nearby.rend(); ++it) {
        if ((*it)->getType() != Canvas::EntityType::Image && (*it)->getType() != Canvas::EntityType::Rectangle)
            continue;
        if (m_scene.isLockedMember((*it)->getId())) // the content of a locked group cannot be resized
            continue;
        const auto b = (*it)->getBounds();
        const float inner = std::min(tol, std::min(b.width, b.height) * .25f);
        const bool outside = worldPos.x < b.x - tol || worldPos.x > b.right() + tol || worldPos.y < b.y - tol ||
                             worldPos.y > b.bottom() + tol;
        const bool deep = worldPos.x > b.x + inner && worldPos.x < b.right() - inner && worldPos.y > b.y + inner &&
                          worldPos.y < b.bottom() - inner;
        if (outside || deep)
            continue;
        int handle = 0;
        const float corner = std::min(tol * 2.f, std::min(b.width, b.height) * .3f);
        if (worldPos.x <= b.x + corner) handle |= 1;
        if (worldPos.x >= b.right() - corner) handle |= 2;
        if (worldPos.y <= b.y + corner) handle |= 4;
        if (worldPos.y >= b.bottom() - corner) handle |= 8;
        // A point in the middle of one edge only drags that edge.
        const bool nearX = std::abs(worldPos.x - b.x) <= tol || std::abs(worldPos.x - b.right()) <= tol;
        const bool nearY = std::abs(worldPos.y - b.y) <= tol || std::abs(worldPos.y - b.bottom()) <= tol;
        if (!nearX) handle &= ~3;
        if (!nearY) handle &= ~12;
        if (handle == 0)
            continue;
        if (entityId)
            *entityId = (*it)->getId();
        return handle;
    }
    return 0;
}

Qt::CursorShape CanvasWidget::imageResizeCursor(int handle) {
    const bool h = handle & 3, v = handle & 12;
    if (h && v)
        return ((handle & 1) && (handle & 4)) || ((handle & 2) && (handle & 8)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
    return h ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

bool CanvasWidget::updateNodeResizeCropGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if (m_isResizingNode && m_imageResizeHandle != 0) {
        const float dx = worldPos.x - m_resizeStartWorldPos.x, dy = worldPos.y - m_resizeStartWorldPos.y;
        const auto b0 = m_resizeInitialBounds;
        const int handle = m_imageResizeHandle;
        float left = b0.x, right = b0.right(), top = b0.y, bottom = b0.bottom();
        if (handle & 1) left += dx;
        if (handle & 2) right += dx;
        if (handle & 4) top += dy;
        if (handle & 8) bottom += dy;
        float w = std::max(32.f, right - left), h = std::max(32.f, bottom - top);
        // Aspect ratio is kept by default; hold Shift for a free resize.
        const auto resizedEntity = m_scene.getEntity(m_resizingNodeId);
        const auto resized = std::dynamic_pointer_cast<Canvas::ImageEntity>(resizedEntity);
        // Text frames and rectangle marks always resize freely.
        const bool textFrame = (resized && resized->isTextFrame()) ||
                               (resizedEntity && resizedEntity->getType() == Canvas::EntityType::Rectangle);
        if (!textFrame && !(event->modifiers() & Qt::ShiftModifier) && b0.width > 0.f && b0.height > 0.f) {
            const float ratio = b0.width / b0.height;
            const bool horizontal = handle & 3, vertical = handle & 12;
            if (horizontal && vertical) {
                const float scale = std::max(w / b0.width, h / b0.height);
                w = b0.width * scale;
                h = w / ratio;
            } else if (horizontal) {
                h = w / ratio;
            } else {
                w = h * ratio;
            }
        }
        const float x = (handle & 1) ? b0.right() - w : (handle & 2) ? b0.x : b0.x + (b0.width - w) * .5f;
        const float y = (handle & 4) ? b0.bottom() - h : (handle & 8) ? b0.y : b0.y + (b0.height - h) * .5f;
        m_scene.updateEntityBounds(m_resizingNodeId, Canvas::Rect{x, y, w, h});
        update();
        return true;
    }
    if (m_isResizingNode) {
        float dx = worldPos.x - m_resizeStartWorldPos.x;
        float dy = worldPos.y - m_resizeStartWorldPos.y;

        auto ent = m_scene.getEntity(m_resizingNodeId);
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            const auto minimum = node->minimumSize();
            const float minW = minimum.x, minH = minimum.y;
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
            float dx = (worldPos.x - m_cropDragStartWorldPos.x) / std::max(1.0, m_cropImageRect.width());
            float dy = (worldPos.y - m_cropDragStartWorldPos.y) / std::max(1.0, m_cropImageRect.height());

            if (m_draggingCropHandle >= 400) { // drag one point of an N-gon
                auto frames = node->getFrameItems();
                const int selected = node->getSelectedFrameIndex();
                const int index = m_draggingCropHandle - 400;
                if (selected < 0 || selected >= int(frames.size()) || frames[selected].polygon.empty() ||
                    index >= int(frames[selected].polygon.size()))
                    return true;
                const QPointF target(
                    std::clamp((worldPos.x - node->getBounds().x - m_cropImageRect.x()) / std::max(1.0, m_cropImageRect.width()), 0.0, 1.0),
                    std::clamp((worldPos.y - node->getBounds().y - m_cropImageRect.y()) / std::max(1.0, m_cropImageRect.height()), 0.0, 1.0));
                frames[selected].polygon[index] = target;
                frames[selected].rect = Canvas::NodeEntity::polygonBounds(frames[selected].polygon);
                node->setFrameItems(frames);
                node->setGeneratedSlicePaths({});
                node->setProperty("input_revision", std::to_string(QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return true;
            }
            if (m_draggingCropHandle >= 100) {
                const bool row=m_draggingCropHandle>=200;
                const int index=m_draggingCropHandle-(row?200:100);
                const bool frameMode=node->getImageInputMode()==2;
                auto frames=node->getFrameItems();
                const int selected=node->getSelectedFrameIndex();
                if(frameMode && (selected<0 || selected>=int(frames.size())))return true;
                const Canvas::ImageInputPreviewGeometry preview(*node,QSize());
                auto cuts=frameMode?Canvas::ImageInputPreviewGeometry::cuts(
                    row?frames[selected].rows:frames[selected].cols,
                    row?frames[selected].rowDividers:frames[selected].colDividers):preview.gridCuts(row);
                if(index<0 || index>=int(cuts.size()))return true;
                const auto bounds=frameMode?frames[selected].rect:
                    QRectF(node->getCropX(),node->getCropY(),node->getCropW(),node->getCropH());
                const double coordinate=row?(worldPos.y-node->getBounds().y-m_cropImageRect.y())/m_cropImageRect.height():
                    (worldPos.x-node->getBounds().x-m_cropImageRect.x())/m_cropImageRect.width();
                const double local=(coordinate-(row?bounds.y():bounds.x()))/(row?bounds.height():bounds.width());
                const double low=index>0?cuts[index-1]+.001:.001;
                const double high=index+1<int(cuts.size())?cuts[index+1]-.001:.999;
                if(low>high)return true;
                cuts[index]=std::clamp(local,low,high);
                if(frameMode) {
                    auto& values=row?frames[selected].rowDividers:frames[selected].colDividers;
                    values.assign(cuts.begin(),cuts.end());node->setFrameItems(frames);
                } else {
                    QJsonArray values;for(double cut:cuts)values.append(cut);
                    node->setImageInputSetting(row?"grid_row_dividers":"grid_col_dividers",
                        QJsonDocument(values).toJson(QJsonDocument::Compact).toStdString());
                }
                node->setGeneratedSlicePaths({});
                node->setProperty("input_revision",std::to_string(
                    QString::fromStdString(node->getProperty("input_revision","0")).toULongLong()+1));
                node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
                return true;
            }
            if (m_draggingCropHandle == 9) { // Rubber-band a new frame in any drag direction.
                if (node->getImageInputMode() != 2)
                    return true;
                if(property("inputNewFramePending").toBool()){
                    const float distance=std::hypot(worldPos.x-m_cropDragStartWorldPos.x,worldPos.y-m_cropDragStartWorldPos.y)*m_camera.getZoom();
                    if(distance<QApplication::startDragDistance())return true;
                    node->addFrame(m_cropInitialBounds);setProperty("inputNewFramePending",false);
                }
                auto bandFrames = node->getFrameItems();
                const int bandIndex = node->getSelectedFrameIndex();
                if (bandIndex < 0 || bandIndex >= int(bandFrames.size()))
                    return true;
                // Anchor = the seed frame's top-left corner (the press point, normalized).
                const float ax = m_cropInitialBounds.x();
                const float ay = m_cropInitialBounds.y();
                const float cx =
                    (worldPos.x - node->getBounds().x - m_cropImageRect.x()) /
                    std::max(1.0, m_cropImageRect.width());
                const float cy =
                    (worldPos.y - node->getBounds().y - m_cropImageRect.y()) /
                    std::max(1.0, m_cropImageRect.height());
                const float x0 = std::clamp(std::min(ax, cx), 0.0f, 0.95f);
                const float y0 = std::clamp(std::min(ay, cy), 0.0f, 0.95f);
                const float x1 = std::clamp(std::max(ax, cx), 0.05f, 1.0f);
                const float y1 = std::clamp(std::max(ay, cy), 0.05f, 1.0f);
                const QRectF rect(x0, y0, x1 - x0, y1 - y0);
                if (bandFrames[bandIndex].rect == rect)
                    return true;
                bandFrames[bandIndex].rect = rect;
                node->setFrameItems(bandFrames);
                node->setGeneratedSlicePaths({});
                node->setProperty(
                    "input_revision",
                    std::to_string(
                        QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return true;
            }
            if (m_draggingCropHandle == 8 && node->getImageInputMode() == 2 && !m_cropInitialPolygon.empty()) { // move an N-gon
                auto frames = node->getFrameItems();
                const int selected = node->getSelectedFrameIndex();
                if (selected < 0 || selected >= int(frames.size()) || frames[selected].polygon.size() != m_cropInitialPolygon.size())
                    return true;
                const QPointF shift(std::clamp(double(dx), -m_cropInitialBounds.left(), 1.0 - m_cropInitialBounds.right()),
                                    std::clamp(double(dy), -m_cropInitialBounds.top(), 1.0 - m_cropInitialBounds.bottom()));
                for (size_t i = 0; i < m_cropInitialPolygon.size(); ++i)
                    frames[selected].polygon[i] = m_cropInitialPolygon[i] + shift;
                frames[selected].rect = Canvas::NodeEntity::polygonBounds(frames[selected].polygon);
                node->setFrameItems(frames);
                node->setGeneratedSlicePaths({});
                node->setProperty("input_revision", std::to_string(QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return true;
            }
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

            const bool frameMode = node->getImageInputMode() == 2;
            auto frames = node->getFrameItems();
            int frameIndex = node->getSelectedFrameIndex();
            const QRectF current =
                frameMode && frameIndex >= 0 && frameIndex < int(frames.size())
                    ? frames[frameIndex].rect
                    : QRectF(node->getCropX(), node->getCropY(), node->getCropW(), node->getCropH());
            if (current == QRectF(nx, ny, nw, nh))
                return true;
            if (frameMode) {
                if (frameIndex < 0 || frameIndex >= int(frames.size()))
                    return true;
                frames[frameIndex].rect = QRectF(nx, ny, nw, nh);
                node->setFrameItems(frames);
            } else
                node->setCropBounds(nx, ny, nw, nh);
            node->setGeneratedSlicePaths({});
            node->setProperty(
                "input_revision",
                std::to_string(
                    QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return true;
    }

    return false;
}

} // namespace UI
