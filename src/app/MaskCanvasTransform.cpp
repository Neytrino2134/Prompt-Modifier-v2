#include "MaskPaintCanvasSupport.h"

namespace UI {

QRectF MaskPaintCanvas::computeImageBoardRect() const {
    const double boardW = m_canvasSize.width();
    const double boardH = m_canvasSize.height();
    const double imgW = m_imageState.width();
    const double imgH = m_imageState.height();
    const double imgX = (boardW / 2.0) + m_imageState.x() - (imgW / 2.0);
    const double imgY = (boardH / 2.0) + m_imageState.y() - (imgH / 2.0);
    return QRectF(imgX, imgY, imgW, imgH);
}

QPointF MaskPaintCanvas::imagePosition(const QPointF &viewportPoint) const {
    if (m_sourceImage.isNull() || m_zoom <= 0.0)
        return {};
    const QPointF boardPt = (viewportPoint - m_viewOffset) / m_zoom;
    const QRectF imgRect = computeImageBoardRect();
    const double scaleX = imgRect.width() / double(m_sourceImage.width() > 0 ? m_sourceImage.width() : 1);
    const double scaleY = imgRect.height() / double(m_sourceImage.height() > 0 ? m_sourceImage.height() : 1);
    if (scaleX <= 0.0 || scaleY <= 0.0)
        return {};

    double xInImg = (boardPt.x() - imgRect.left()) / scaleX;
    double yInImg = (boardPt.y() - imgRect.top()) / scaleY;
    if (m_isFlipped)
        xInImg = m_sourceImage.width() - xInImg;
    return QPointF(xInImg, yInImg);
}

QPointF MaskPaintCanvas::viewportPosition(const QPointF &imagePoint) const {
    if (m_sourceImage.isNull())
        return m_viewOffset;
    const QRectF imgRect = computeImageBoardRect();
    const double scaleX = imgRect.width() / double(m_sourceImage.width() > 0 ? m_sourceImage.width() : 1);
    const double scaleY = imgRect.height() / double(m_sourceImage.height() > 0 ? m_sourceImage.height() : 1);

    const double xInImg = m_isFlipped ? (m_sourceImage.width() - imagePoint.x()) : imagePoint.x();
    const double bx = imgRect.left() + xInImg * scaleX;
    const double by = imgRect.top() + imagePoint.y() * scaleY;
    return m_viewOffset + QPointF(bx, by) * m_zoom;
}

void MaskPaintCanvas::zoomAt(double value, const QPointF &anchor) {
    if (m_sourceImage.isNull() || !std::isfinite(value))
        return;
    finishGesture();
    const QPointF boardAnchor = (anchor - m_viewOffset) / m_zoom;
    m_zoom = std::clamp(value, 0.05, 8.0);
    m_viewOffset = anchor - boardAnchor * m_zoom;
    emit viewChanged(m_zoom);
    update();
}

void MaskPaintCanvas::fitView() {
    const double boardW = m_canvasSize.width() > 0
                              ? m_canvasSize.width()
                              : (m_sourceImage.width() > 0 ? m_sourceImage.width() : 800);
    const double boardH = m_canvasSize.height() > 0
                              ? m_canvasSize.height()
                              : (m_sourceImage.height() > 0 ? m_sourceImage.height() : 600);
    if (width() <= 0 || height() <= 0)
        return;

    finishGesture();
    m_zoom = std::clamp(std::min(double(width()) / boardW, double(height()) / boardH), 0.05, 8.0);
    m_viewOffset = QPointF((width() - boardW * m_zoom) / 2.0, (height() - boardH * m_zoom) / 2.0);
    emit viewChanged(m_zoom);
    update();
}

void MaskPaintCanvas::actualSize() {
    zoomAt(1.0, QPointF(width() / 2.0, height() / 2.0));
}

void MaskPaintCanvas::setCanvasSize(const QSize &sz) {
    if (!sz.isValid() || sz.isEmpty())
        return;
    rememberSnapshot();
    m_canvasSize = sz;
    emit canvasSizeChanged(m_canvasSize);
    update();
}

void MaskPaintCanvas::setResolution(const QString &res) {
    m_resolution = res;
    recalculateCanvasSize();
}

void MaskPaintCanvas::setAspectRatio(const QString &ratio) {
    m_aspectRatio = ratio;
    recalculateCanvasSize();
}

void MaskPaintCanvas::recalculateCanvasSize() {
    rememberSnapshot();
    int newW = 1024, newH = 1024;
    if (m_resolution != "auto") {
        const auto parts = m_resolution.split('x');
        if (parts.size() == 2) {
            newW = parts[0].toInt();
            newH = parts[1].toInt();
        }
    } else if (!m_sourceImage.isNull()) {
        const int imgW = m_sourceImage.width();
        const int imgH = m_sourceImage.height();
        if (m_aspectRatio != "free") {
            const auto parts = m_aspectRatio.split(':');
            if (parts.size() == 2 && parts[1].toDouble() > 0.0) {
                const double targetRatio = parts[0].toDouble() / parts[1].toDouble();
                const double imgRatio = double(imgW) / double(imgH);
                if (imgRatio > targetRatio) {
                    newW = imgW;
                    newH = qRound(imgW / targetRatio);
                } else {
                    newH = imgH;
                    newW = qRound(imgH * targetRatio);
                }
            } else {
                newW = imgW;
                newH = imgH;
            }
        } else {
            newW = imgW;
            newH = imgH;
        }
    }
    m_canvasSize = QSize(std::max(16, newW), std::max(16, newH));
    emit canvasSizeChanged(m_canvasSize);
    update();
}

void MaskPaintCanvas::setBackgroundType(const QString &bg) {
    if (m_backgroundType == bg)
        return;
    rememberSnapshot();
    m_backgroundType = bg;
    update();
}

void MaskPaintCanvas::setFlipped(bool flipped) {
    if (m_isFlipped == flipped)
        return;
    rememberSnapshot();
    m_isFlipped = flipped;
    update();
}

void MaskPaintCanvas::setImageState(const QRectF &state) {
    rememberSnapshot();
    m_imageState = state;
    update();
}

void MaskPaintCanvas::fitImageToCanvas() {
    if (m_sourceImage.isNull())
        return;
    rememberSnapshot();
    const double ratio = std::min(double(m_canvasSize.width()) / m_sourceImage.width(),
                                  double(m_canvasSize.height()) / m_sourceImage.height());
    m_imageState = QRectF(0, 0, m_sourceImage.width() * ratio, m_sourceImage.height() * ratio);
    update();
}

void MaskPaintCanvas::fillImageToCanvas() {
    if (m_sourceImage.isNull())
        return;
    rememberSnapshot();
    const double ratio = std::max(double(m_canvasSize.width()) / m_sourceImage.width(),
                                  double(m_canvasSize.height()) / m_sourceImage.height());
    m_imageState = QRectF(0, 0, m_sourceImage.width() * ratio, m_sourceImage.height() * ratio);
    update();
}

void MaskPaintCanvas::resetCanvas() {
    if (m_sourceImage.isNull())
        return;
    rememberSnapshot();
    m_imageState = QRectF(0, 0, m_sourceImage.width(), m_sourceImage.height());
    m_isFlipped = false;
    m_aspectRatio = "free";
    m_resolution = "auto";
    m_canvasSize = m_sourceImage.size();
    if (!m_rasterEdits.isNull())
        m_rasterEdits.fill(Qt::transparent);
    fitView();
    emit canvasSizeChanged(m_canvasSize);
    update();
}

} // namespace UI
