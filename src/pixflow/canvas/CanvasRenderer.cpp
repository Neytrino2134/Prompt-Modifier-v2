#include "CanvasRenderer.h"
#include <QPainterPath>

namespace QuickCanvas {

CanvasRenderer::CanvasRenderer() {
    initCheckerboardPixmap();
}

void CanvasRenderer::initCheckerboardPixmap() {
    int tileSize = 16;
    QPixmap pix(tileSize * 2, tileSize * 2);
    QPainter p(&pix);

    QColor lightColor(45, 46, 51);
    QColor darkColor(35, 36, 40);

    p.fillRect(0, 0, tileSize, tileSize, lightColor);
    p.fillRect(tileSize, tileSize, tileSize, tileSize, lightColor);
    p.fillRect(tileSize, 0, tileSize, tileSize, darkColor);
    p.fillRect(0, tileSize, tileSize, tileSize, darkColor);
    p.end();

    m_checkerboardPixmap = pix;
}

void CanvasRenderer::drawCheckerboard(QPainter& painter, const QRectF& rect, double zoom) const {
    Q_UNUSED(zoom);
    painter.save();
    painter.drawTiledPixmap(rect, m_checkerboardPixmap);
    painter.restore();
}

void CanvasRenderer::drawDocument(QPainter& painter, const Document* doc, double zoom, int marchingAntsPhase) const {
    if (!doc) return;

    QRectF docRect(0, 0, doc->getWidth(), doc->getHeight());

    // 1. Draw Checkerboard background
    drawCheckerboard(painter, docRect, zoom);

    // 2. Render Layer Stack
    doc->getLayerStack().render(painter, docRect);

    // 3. Draw Marching Ants Selection Boundary
    if (!doc->getSelectionMask().isEmpty()) {
        drawMarchingAnts(painter, doc->getSelectionMask(), zoom, marchingAntsPhase);
    }
}

void CanvasRenderer::drawMarchingAnts(QPainter& painter, const SelectionMask& mask, double zoom, int phase) const {
    Q_UNUSED(zoom);
    QPainterPath docPath = mask.getOutlinePath();
    if (docPath.isEmpty()) return;

    painter.save();

    // Map the document outline path to exact screen viewport coordinates
    QTransform tf = painter.worldTransform();
    QPainterPath screenPath = tf.map(docPath);

    // Reset transform to draw in razor-sharp 1px screen space
    painter.resetTransform();
    painter.setRenderHint(QPainter::Antialiasing, false);

    // 1. Black underlying stroke (1 pixel wide in screen coordinates)
    QPen blackPen(QColor(0, 0, 0, 220), 1.0, Qt::SolidLine);
    blackPen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(blackPen);
    painter.drawPath(screenPath);

    // 2. White marching dashed stroke (4px on, 4px off in screen coordinates)
    QPen whitePen(QColor(255, 255, 255, 255), 1.0, Qt::CustomDashLine);
    whitePen.setJoinStyle(Qt::MiterJoin);
    whitePen.setDashPattern({4, 4});
    whitePen.setDashOffset(phase % 8);
    painter.setPen(whitePen);
    painter.drawPath(screenPath);

    painter.restore();
}

} // namespace QuickCanvas
