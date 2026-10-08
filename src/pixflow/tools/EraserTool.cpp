#include "EraserTool.h"
#include "ToolManager.h"
#include "../document/Document.h"
#include "../layers/BitmapLayer.h"
#include "../commands/CanvasCommands.h"

namespace QuickCanvas {

EraserTool::EraserTool(ToolManager* toolManager) : m_toolManager(toolManager) {}

void EraserTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    auto activeLayer = doc->getLayerStack().getActiveLayer();
    if (!activeLayer || activeLayer->getType() != LayerType::Bitmap || activeLayer->isPixelsLocked()) {
        return;
    }

    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (!bmp) return;

    m_isErasing = true;
    m_lastPos = docPos;
    m_strokeInitialImage = bmp->getImage().copy();

    eraseSegment(doc, docPos, docPos);
}

void EraserTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(event);
    m_currentHoverPos = docPos;
    if (!doc || !m_isErasing) return;

    eraseSegment(doc, m_lastPos, docPos);
    m_lastPos = docPos;
}

void EraserTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(docPos);
    if (!doc || !m_isErasing || event->button() != Qt::LeftButton) return;
    m_isErasing = false;

    auto activeLayer = doc->getLayerStack().getActiveLayer();
    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (bmp) {
        doc->getUndoStack().push(new BitmapEditCommand(bmp, m_strokeInitialImage, bmp->getImage(), "Использование ластика"));
        doc->setModified(true);
    }
}

void EraserTool::eraseSegment(Document* doc, const QPointF& p1, const QPointF& p2) {
    auto activeLayer = doc->getLayerStack().getActiveLayer();
    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (!bmp) return;

    QImage& img = bmp->getImage();
    QPointF offset = bmp->getPosition();
    QPointF localP1 = p1 - offset;
    QPointF localP2 = p2 - offset;

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);

    int size = m_toolManager ? m_toolManager->getBrushSize() : 16;
    QPen pen(Qt::transparent, size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.drawLine(localP1, localP2);
    painter.end();

    emit doc->contentChanged();
}

void EraserTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    int size = m_toolManager ? m_toolManager->getBrushSize() : 16;
    qreal radius = (size / 2.0);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(255, 100, 100, 200), 1.0 / zoom));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(m_currentHoverPos, radius, radius);
    painter.restore();
}

} // namespace QuickCanvas
