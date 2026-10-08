#include "MoveTool.h"
#include "../document/Document.h"
#include "../commands/CanvasCommands.h"

namespace QuickCanvas {

void MoveTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    // Auto-select layer if Ctrl is held or no active layer
    if (event->modifiers() & Qt::ControlModifier || !doc->getLayerStack().getActiveLayer()) {
        auto clickedLayer = doc->getLayerStack().findLayerAt(docPos);
        if (clickedLayer) {
            doc->getLayerStack().setActiveLayer(clickedLayer);
        }
    }

    auto layer = doc->getLayerStack().getActiveLayer();
    if (layer && !layer->isPositionLocked()) {
        m_isDragging = true;
        m_dragStartPos = docPos;
        m_layerInitialPos = layer->getPosition();
    }
}

void MoveTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(event);
    if (!doc || !m_isDragging) return;

    auto layer = doc->getLayerStack().getActiveLayer();
    if (layer && !layer->isPositionLocked()) {
        QPointF delta = docPos - m_dragStartPos;
        layer->setPosition(m_layerInitialPos + delta);
        emit doc->contentChanged();
    }
}

void MoveTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(docPos);
    if (!doc || event->button() != Qt::LeftButton || !m_isDragging) return;

    m_isDragging = false;
    auto layer = doc->getLayerStack().getActiveLayer();
    if (layer && layer->getPosition() != m_layerInitialPos) {
        doc->getUndoStack().push(new MoveLayerCommand(layer, m_layerInitialPos, layer->getPosition()));
        doc->setModified(true);
    }
}

void MoveTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    if (!doc) return;
    auto layer = doc->getLayerStack().getActiveLayer();
    if (!layer || !layer->isVisible()) return;

    QRectF bounds = layer->getBounds();
    if (bounds.isEmpty()) return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Blue dashed bounding box
    QPen pen(QColor(0, 120, 215), 1.5 / zoom, Qt::DashLine);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(bounds);

    // Transform corner handles
    qreal handleSize = 8.0 / zoom;
    qreal half = handleSize / 2.0;

    QPointF corners[8] = {
        bounds.topLeft(),
        QPointF(bounds.center().x(), bounds.top()),
        bounds.topRight(),
        QPointF(bounds.right(), bounds.center().y()),
        bounds.bottomRight(),
        QPointF(bounds.center().x(), bounds.bottom()),
        bounds.bottomLeft(),
        QPointF(bounds.left(), bounds.center().y())
    };

    painter.setPen(QPen(QColor(0, 120, 215), 1.0 / zoom));
    painter.setBrush(Qt::white);

    for (int i = 0; i < 8; ++i) {
        painter.drawRect(QRectF(corners[i].x() - half, corners[i].y() - half, handleSize, handleSize));
    }

    painter.restore();
}

} // namespace QuickCanvas
