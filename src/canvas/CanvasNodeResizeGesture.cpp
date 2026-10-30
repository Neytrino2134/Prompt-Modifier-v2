#include "ImageInputPreviewGeometry.h"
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
                minW = 1260.0f;
                minH = 960.0f;
            }
            if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                minW = 640.0f;
                minH = 960.0f;
            }
            if (node->getKind() == Canvas::NodeKind::TextInput) {
                minW = 640.0f;
                minH = 480.0f;
            }
            if (node->getKind() == Canvas::NodeKind::ImageViewer) {
                minW = 640.0f;
                minH = 520.0f;
            }
            if (node->getKind() == Canvas::NodeKind::MediaViewer) {
                minW = 640.0f;
                minH = 730.0f;
            }
            if (node->getKind() == Canvas::NodeKind::ImageInput) {
                minW = 640.0f;
                minH = 960.0f;
            }
            if(node->getKind()==Canvas::NodeKind::DataReader) {minW=360.f;minH=420.f;}
            if(node->getKind()==Canvas::NodeKind::IconConverter) {minW=640.f;minH=540.f;}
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
