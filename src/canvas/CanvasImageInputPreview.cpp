#include "CanvasWidgetSupport.h"
#include "ImageInputPreviewGeometry.h"
#include <QImageReader>
#include <QClipboard>
#include "ImageInputSliceGeometry.h"
#include "services/PreviewImageCache.h"
namespace UI {
bool CanvasWidget::handleImageInputPreviewPress(const std::shared_ptr<Canvas::NodeEntity> &node, float x,
                                                float y, QMouseEvent *event, const Canvas::Point2D &world) {
    const QPointF point(x, y);
    const Canvas::ImageInputLayout layout(*node);
    if (!layout.dropZone().contains(point))
        return false;
    if (layout.fullscreen && layout.fsPanel.contains(point))
        return true; // the floating settings panel swallows clicks that miss its controls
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
        m_cropInitialPolygon.clear();
        if (const auto items = node->getFrameItems(); node->getSelectedFrameIndex() >= 0 && node->getSelectedFrameIndex() < int(items.size()))
            m_cropInitialPolygon = items[node->getSelectedFrameIndex()].polygon;
        m_draggingCropNodeId = node->getId();
        m_draggingCropHandle = handle;
        m_cropDragStartWorldPos = world;
        m_cropInitialBounds = bounds;
        m_cropImageRect = preview.image;
        return true;
    };
    const auto hit = preview.hit(point);
    auto changed = [&] {
        node->setGeneratedSlicePaths({});
        node->setProperty("input_revision", std::to_string(QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    };
    if (hit.handle == 310 || hit.handle == 320) { // check mark / click on the first point closes the N-gon
        finishPolygonDraft(node);
        return true;
    }
    const bool polygonTool = layout.effectiveMode == 2 && node->getFrameTool() == "polygon";
    const QPointF normalized(std::clamp((x - preview.image.x()) / preview.image.width(), 0., 1.),
                             std::clamp((y - preview.image.y()) / preview.image.height(), 0., 1.));
    if (polygonTool && preview.image.adjusted(-6, -6, 6, 6).contains(point) && !(hit.handle >= 300 && hit.handle < 310)) {
        auto draft = node->getPolygonDraft();
        if (!draft.empty() || hit.handle < 0) { // every click while building adds a point
            draft.push_back(normalized);
            node->setPolygonDraft(draft);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
    }
    if (hit.handle >= 400) { // edit an existing N-gon: drag points, click an edge to add one, Ctrl+click deletes
        auto items = node->getFrameItems();
        const int selected = node->getSelectedFrameIndex();
        if (selected < 0 || selected >= int(items.size()) || items[selected].polygon.empty())
            return true;
        auto &poly = items[selected].polygon;
        int vertex = hit.handle;
        if (hit.handle >= 700) {
            const int edge = hit.handle - 700;
            if (edge >= int(poly.size()))
                return true;
            double along = 0;
            const auto a = preview.viewPoint(poly[edge]), b = preview.viewPoint(poly[(edge + 1) % poly.size()]);
            Canvas::ImageInputPreviewGeometry::segmentDistance(point, a, b, &along);
            poly.insert(poly.begin() + edge + 1, poly[edge] + (poly[(edge + 1) % poly.size()] - poly[edge]) * along);
            vertex = 400 + edge + 1;
        } else if ((event->modifiers() & Qt::ControlModifier) && poly.size() > 3) {
            poly.erase(poly.begin() + (hit.handle - 400));
            items[selected].rect = Canvas::NodeEntity::polygonBounds(poly);
            node->setFrameItems(items);
            changed();
            return true;
        }
        items[selected].rect = Canvas::NodeEntity::polygonBounds(poly);
        node->setFrameItems(items);
        changed();
        return start(vertex, items[selected].rect);
    }
    if(hit.handle>=300 && hit.handle<310) {
        const int tool=hit.handle-300;
        {   // last tool of the strip: copy the cropped image to the clipboard
            const auto items=node->getFrameItems();const int sel=node->getSelectedFrameIndex();
            if(sel>=0&&sel<int(items.size())&&tool==(items[sel].polygon.empty()?5:1)) {
                QImageReader reader(QString::fromStdString(node->getImagePathA()));
                QImage image=reader.read();
                if(!image.isNull()) {
                    const auto pixels=Canvas::imageSlicePixels(items[sel].rect,image.size());
                    QImage crop=image.copy(pixels);
                    if(!items[sel].polygon.empty())Canvas::fillOutsidePolygon(crop,items[sel].polygon,pixels,image.size());
                    QApplication::clipboard()->setImage(crop);
                    emit statusMessageChanged("Cropped image copied to clipboard");
                }
                return true;
            }
        }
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
    if (layout.effectiveMode == 2 && !polygonTool && preview.image.contains(point)) {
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
void CanvasWidget::finishPolygonDraft(const std::shared_ptr<Canvas::NodeEntity> &node) {
    const auto draft = node->getPolygonDraft();
    if (draft.size() >= 3)
        node->addPolygonFrame(draft);
    node->setPolygonDraft({});
    node->setGeneratedSlicePaths({});
    node->setProperty("input_revision", std::to_string(QString::fromStdString(node->getProperty("input_revision", "0")).toULongLong() + 1));
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    scheduleImageInputPreview(node);
    update();
}

bool CanvasWidget::finishPendingPolygon(bool cancel) {
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node || node->getKind() != Canvas::NodeKind::ImageInput)
            continue;
        const auto draft = node->getPolygonDraft();
        if (draft.empty())
            continue;
        if (cancel) {
            node->setPolygonDraft({});
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
        if (draft.size() >= 3) {
            finishPolygonDraft(node);
            return true;
        }
    }
    return false;
}
} // namespace UI
