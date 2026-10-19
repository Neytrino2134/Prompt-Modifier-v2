#include "CanvasWidgetSupport.h"
#include "ImageInputPreviewGeometry.h"
#include <QImageReader>
#include "services/PreviewImageCache.h"
namespace UI {
bool CanvasWidget::handleImageInputPreviewPress(const std::shared_ptr<Canvas::NodeEntity> &node, float x,
                                                float y, QMouseEvent *event, const Canvas::Point2D &world) {
    const QPointF point(x, y);
    const Canvas::ImageInputLayout layout(*node);
    if (!layout.dropZone().contains(point))
        return false;
    const auto source=Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(node->getImagePathA()));
    const Canvas::ImageInputPreviewGeometry preview(*node, source.size());
    if (!preview.image.isValid())
        return true;
    if (node->getImageInputMode() == 0) {
        if (preview.image.contains(point)) {
            node->setProperty("input_drag_path", node->getImagePathA());
            node->setProperty("input_drag_bank","source");
            m_dragImageCandidateNodeId = node->getId();
            m_dragImageStartPos = event->pos();
        }
        return true;
    }
    auto start = [&](int handle, const QRectF &bounds) {
        m_draggingCropNodeId = node->getId();
        m_draggingCropHandle = handle;
        m_cropDragStartWorldPos = world;
        m_cropInitialBounds = bounds;
        m_cropImageRect = preview.image;
        return true;
    };
    const auto hit = preview.hit(point);
    if(hit.handle>=300) {
        const int tool=hit.handle-300;
        const auto rect=tool==0?layout.frameAction(2):layout.frameGridControl((tool-1)*2);
        const auto center=rect.center();
        return handleImageInputSettingsPress(node,float(center.x()),float(center.y()),event,world);
    }
    if (hit.handle >= 0) {
        if (hit.frame >= 0 && node->getSelectedFrameIndex() != hit.frame) {
            node->setSelectedFrameIndex(hit.frame);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        if(hit.handle==10)return true;
        return start(hit.handle, hit.bounds);
    }
    if (layout.effectiveMode == 2 && preview.image.contains(point)) {
        const auto nx = std::clamp((x - preview.image.x()) / preview.image.width(), 0., .95);
        const auto ny = std::clamp((y - preview.image.y()) / preview.image.height(), 0., .95);
        const QRectF frame(nx, ny, .05, .05);
        setProperty("inputNewFramePending",true);
        // Create only after an actual drag; clicking blank space never adds a frame.
        // Handle 9 marks rubber-band drawing: the seed's top-left corner is the anchor and the
        // final frame spans the anchor and the current pointer position in any drag direction.
        return start(9, frame);
    }
    return true;
}
} // namespace UI
