#include "BrushTool.h"
#include "ToolManager.h"
#include "../document/Document.h"
#include "../layers/BitmapLayer.h"
#include "../commands/CanvasCommands.h"

namespace QuickCanvas {

BrushTool::BrushTool(ToolManager* toolManager) : m_toolManager(toolManager) {}

void BrushTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    auto activeLayer = doc->getLayerStack().getActiveLayer();
    if (!activeLayer || activeLayer->getType() != LayerType::Bitmap || activeLayer->isPixelsLocked()) {
        return;
    }

    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (!bmp) return;

    m_isPainting = true;
    m_lastPos = docPos;
    m_strokeInitialImage = bmp->getImage().copy();

    drawSegment(doc, docPos, docPos);
}

void BrushTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(event);
    m_currentHoverPos = docPos;
    if (!doc || !m_isPainting) return;

    drawSegment(doc, m_lastPos, docPos);
    m_lastPos = docPos;
}

void BrushTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(docPos);
    if (!doc || !m_isPainting || event->button() != Qt::LeftButton) return;
    m_isPainting = false;

    auto activeLayer = doc->getLayerStack().getActiveLayer();
    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (bmp) {
        doc->getUndoStack().push(new BitmapEditCommand(bmp, m_strokeInitialImage, bmp->getImage(), "Рисование кистью"));
        doc->setModified(true);
    }
}

void BrushTool::drawSegment(Document* doc, const QPointF& p1, const QPointF& p2) {
    auto activeLayer = doc->getLayerStack().getActiveLayer();
    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (!bmp) return;

    QImage& img = bmp->getImage();
    QPointF offset = bmp->getPosition();
    QPointF localP1 = p1 - offset;
    QPointF localP2 = p2 - offset;

    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);

    int size = m_toolManager ? m_toolManager->getBrushSize() : 12;
    double opacity = m_toolManager ? m_toolManager->getBrushOpacity() : 1.0;
    QColor color = m_toolManager ? m_toolManager->getForegroundColor() : Qt::white;
    color.setAlphaF(color.alphaF() * opacity);

    QPen pen(color, size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.drawLine(localP1, localP2);
    painter.end();

    emit doc->contentChanged();
}

void BrushTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    int size = m_toolManager ? m_toolManager->getBrushSize() : 12;
    qreal radius = (size / 2.0);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(255, 255, 255, 200), 1.0 / zoom));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(m_currentHoverPos, radius, radius);
    painter.restore();
}

} // namespace QuickCanvas
