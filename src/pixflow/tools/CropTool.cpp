#include "CropTool.h"
#include "../document/Document.h"

namespace QuickCanvas {

void CropTool::onActivate(Document* doc) {
    if (doc) {
        m_cropRect = QRectF(0, 0, doc->getWidth(), doc->getHeight());
    }
}

void CropTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;
    m_isAdjusting = true;
    m_startPos = docPos;
    m_cropRect = QRectF(docPos, docPos);
}

void CropTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(event);
    if (!doc || !m_isAdjusting) return;
    m_cropRect = QRectF(m_startPos, docPos).normalized();
    emit doc->contentChanged();
}

void CropTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(docPos);
    if (!doc || !m_isAdjusting || event->button() != Qt::LeftButton) return;
    m_isAdjusting = false;
    emit doc->contentChanged();
}

void CropTool::keyPress(Document* doc, QKeyEvent* event) {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        applyCrop(doc);
    } else if (event->key() == Qt::Key_Escape) {
        if (doc) {
            m_cropRect = QRectF(0, 0, doc->getWidth(), doc->getHeight());
            emit doc->contentChanged();
        }
    }
}

void CropTool::applyCrop(Document* doc) {
    if (!doc || m_cropRect.width() < 10 || m_cropRect.height() < 10) return;

    QRect r = m_cropRect.toRect();
    QPointF offset = -m_cropRect.topLeft();

    // Shift all layers by offset
    for (const auto& layer : doc->getLayerStack().getLayers()) {
        layer->setPosition(layer->getPosition() + offset);
    }

    doc->setSize(r.size());
    m_cropRect = QRectF(0, 0, r.width(), r.height());
    doc->setModified(true);
    emit doc->contentChanged();
}

void CropTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    if (!doc) return;

    painter.save();

    // Darken outside crop
    QRectF docRect(0, 0, doc->getWidth(), doc->getHeight());
    QRegion outer(docRect.toRect());
    outer = outer.subtracted(QRegion(m_cropRect.toRect()));

    painter.setClipRegion(outer);
    painter.fillRect(docRect, QColor(0, 0, 0, 160));
    painter.setClipping(false);

    // Crop border and rule-of-thirds grid
    painter.setPen(QPen(Qt::white, 1.5 / zoom));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(m_cropRect);

    // Rule of thirds lines
    qreal w3 = m_cropRect.width() / 3.0;
    qreal h3 = m_cropRect.height() / 3.0;
    painter.setPen(QPen(QColor(255, 255, 255, 100), 1.0 / zoom, Qt::DashLine));
    painter.drawLine(QPointF(m_cropRect.left() + w3, m_cropRect.top()), QPointF(m_cropRect.left() + w3, m_cropRect.bottom()));
    painter.drawLine(QPointF(m_cropRect.left() + 2 * w3, m_cropRect.top()), QPointF(m_cropRect.left() + 2 * w3, m_cropRect.bottom()));
    painter.drawLine(QPointF(m_cropRect.left(), m_cropRect.top() + h3), QPointF(m_cropRect.right(), m_cropRect.top() + h3));
    painter.drawLine(QPointF(m_cropRect.left(), m_cropRect.top() + 2 * h3), QPointF(m_cropRect.right(), m_cropRect.top() + 2 * h3));

    painter.restore();
}

} // namespace QuickCanvas
