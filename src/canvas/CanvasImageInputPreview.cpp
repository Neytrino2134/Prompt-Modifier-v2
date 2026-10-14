#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"
#include <QImageReader>
namespace UI {
bool CanvasWidget::handleImageInputPreviewPress(const std::shared_ptr<Canvas::NodeEntity> &n, float x,
                                                float y, QMouseEvent *event, const Canvas::Point2D &world) {
    Canvas::ImageInputLayout l(*n);
    QPointF point(x, y);
    if (!l.dropZone().contains(point))
        return false;
    QImageReader reader(QString::fromStdString(n->getImagePathA()));
    auto size = reader.size();
    if (!size.isValid())
        return true;
    auto fitted = size.scaled(l.dropZone().size().toSize(), Qt::KeepAspectRatio);
    QRectF image(l.dropZone().center().x() - fitted.width() / 2.,
                 l.dropZone().center().y() - fitted.height() / 2., fitted.width(), fitted.height());
    if (!image.contains(point))
        return true;
    if (n->getImageInputMode() == 0) {
        n->setProperty("input_drag_path", n->getImagePathA());
        m_dragImageCandidateNodeId = n->getId();
        m_dragImageStartPos = event->pos();
        return true;
    }
    auto start = [&](int handle, const QRectF &bounds) {
        m_draggingCropNodeId = n->getId();
        m_draggingCropHandle = handle;
        m_cropDragStartWorldPos = world;
        m_cropInitialBounds = bounds;
        m_cropImageRect = image;
        return true;
    };
    auto handleAt = [&](const QRectF &r) {
        auto view = QRectF(image.x() + r.x() * image.width(), image.y() + r.y() * image.height(),
                           r.width() * image.width(), r.height() * image.height());
        const QPointF anchors[]{view.topLeft(),
                                view.topRight(),
                                view.bottomRight(),
                                view.bottomLeft(),
                                {view.center().x(), view.top()},
                                {view.center().x(), view.bottom()},
                                {view.left(), view.center().y()},
                                {view.right(), view.center().y()}};
        for (int i = 0; i < 8; ++i)
            if (std::abs(x - anchors[i].x()) < 10 && std::abs(y - anchors[i].y()) < 10)
                return i;
        return view.contains(point) ? 8 : -1;
    };
    if (l.effectiveMode == 3 && n->isCustomDividersEnabled()) {
        for (int axis = 0; axis < 2; ++axis) {
            auto cuts = QJsonDocument::fromJson(QByteArray::fromStdString(n->getImageInputSetting(
                                                    axis ? "grid_row_dividers" : "grid_col_dividers", "[]")))
                            .array();
            auto crop = QRectF(n->getCropX(), n->getCropY(), n->getCropW(), n->getCropH());
            double norm = axis ? (y - image.y()) / image.height() : (x - image.x()) / image.width();
            double orth = axis ? (x - image.x()) / image.width() : (y - image.y()) / image.height();
            if (orth < (axis ? crop.left() : crop.top()) || orth > (axis ? crop.right() : crop.bottom()))
                continue;
            for (int i = 0; i < cuts.size(); ++i) {
                double position =
                    (axis ? crop.y() : crop.x()) + cuts[i].toDouble() * (axis ? crop.height() : crop.width());
                if (std::abs(norm - position) * (axis ? image.height() : image.width()) < 7)
                    return start((axis ? 200 : 100) + i, crop);
            }
        }
    }
    if (l.effectiveMode == 2) {
        const auto frames = n->getFrames();
        int selected = n->getSelectedFrameIndex();
        if (selected >= 0 && selected < int(frames.size())) {
            int h = handleAt(frames[selected]);
            if (h >= 0)
                return start(h, frames[selected]);
        }
        for (int i = int(frames.size()) - 1; i >= 0; --i) {
            if (handleAt(frames[i]) >= 0) {
                n->setSelectedFrameIndex(i);
                update();
                return start(8, frames[i]);
            }
        }
        // Draw a new frame from an empty part of the source image.
        double nx = std::clamp((x - image.x()) / image.width(), 0., .95);
        double ny = std::clamp((y - image.y()) / image.height(), 0., .95);
        QRectF frame(nx, ny, .05, .05);
        n->addFrame(frame);
        update();
        return start(2, frame);
    }
    const QRectF bounds(n->getCropX(), n->getCropY(), n->getCropW(), n->getCropH());
    int h = handleAt(bounds);
    if (h >= 0)
        return start(h, bounds);
    return true;
}
} // namespace UI
