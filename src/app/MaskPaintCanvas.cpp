#include "MaskPaintCanvas.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QFocusEvent>
#include <cmath>

namespace UI {

static QBrush createCheckerboardBrush() {
    QPixmap pm(20, 20);
    QPainter p(&pm);
    p.fillRect(0, 0, 10, 10, QColor("#cccccc"));
    p.fillRect(10, 10, 10, 10, QColor("#cccccc"));
    p.fillRect(10, 0, 10, 10, QColor("#ffffff"));
    p.fillRect(0, 10, 10, 10, QColor("#ffffff"));
    return QBrush(pm);
}

static double snapValue(double val, double target, double threshold) {
    return std::abs(val - target) < threshold ? target : val;
}

MaskPaintCanvas::MaskPaintCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    updateCursor();
}

void MaskPaintCanvas::setImage(const QImage& img) {
    finishGesture(true);
    m_sourceImage = img;
    m_undo.clear();
    m_redo.clear();
    m_maskImage = {};
    m_rasterEdits = {};
    m_zoom = 1.0;
    m_viewOffset = {};
    m_hovering = false;
    m_isFlipped = false;

    if (!img.isNull()) {
        m_maskImage = QImage(img.size(), QImage::Format_ARGB32_Premultiplied);
        m_maskImage.fill(Qt::transparent);
        m_rasterEdits = QImage(img.size(), QImage::Format_ARGB32_Premultiplied);
        m_rasterEdits.fill(Qt::transparent);

        m_canvasSize = img.size();
        m_imageState = QRectF(0, 0, img.width(), img.height());
    } else {
        m_canvasSize = QSize(1024, 1024);
        m_imageState = QRectF(0, 0, 1024, 1024);
    }

    notifyHistory();
    emit viewChanged(m_zoom);
    emit canvasSizeChanged(m_canvasSize);
    update();
}

void MaskPaintCanvas::setTool(Tool tool) {
    finishGesture();
    m_tool = tool;
    updateCursor();
    update();
}

void MaskPaintCanvas::setBrushSize(int size) {
    m_brushSize = std::clamp(size, 1, 500);
    emit brushSizeChanged(m_brushSize);
    update();
}

void MaskPaintCanvas::updateCursor() {
    if (m_isPanning) {
        setCursor(Qt::ClosedHandCursor);
    } else if (m_tool == Tool::Hand || m_spaceHeld) {
        setCursor(Qt::OpenHandCursor);
    } else if (m_tool == Tool::Zoom) {
        setCursor(Qt::SizeAllCursor);
    } else if (m_tool == Tool::Eyedropper) {
        setCursor(Qt::CrossCursor);
    } else if (m_tool == Tool::Transform) {
        switch (m_activeHandle) {
        case TransformHandle::TopLeft:
        case TransformHandle::BottomRight:
            setCursor(Qt::SizeFDiagCursor);
            break;
        case TransformHandle::TopRight:
        case TransformHandle::BottomLeft:
            setCursor(Qt::SizeBDiagCursor);
            break;
        case TransformHandle::Body:
            setCursor(Qt::SizeAllCursor);
            break;
        default:
            setCursor(Qt::ArrowCursor);
            break;
        }
    } else {
        setCursor(Qt::CrossCursor);
    }
}

QRectF MaskPaintCanvas::computeImageBoardRect() const {
    const double boardW = m_canvasSize.width();
    const double boardH = m_canvasSize.height();
    const double imgW = m_imageState.width();
    const double imgH = m_imageState.height();
    const double imgX = (boardW / 2.0) + m_imageState.x() - (imgW / 2.0);
    const double imgY = (boardH / 2.0) + m_imageState.y() - (imgH / 2.0);
    return QRectF(imgX, imgY, imgW, imgH);
}

QPointF MaskPaintCanvas::imagePosition(const QPointF& viewportPoint) const {
    if (m_sourceImage.isNull() || m_zoom <= 0.0) return {};
    const QPointF boardPt = (viewportPoint - m_viewOffset) / m_zoom;
    const QRectF imgRect = computeImageBoardRect();
    const double scaleX = imgRect.width() / double(m_sourceImage.width() > 0 ? m_sourceImage.width() : 1);
    const double scaleY = imgRect.height() / double(m_sourceImage.height() > 0 ? m_sourceImage.height() : 1);
    if (scaleX <= 0.0 || scaleY <= 0.0) return {};

    double xInImg = (boardPt.x() - imgRect.left()) / scaleX;
    double yInImg = (boardPt.y() - imgRect.top()) / scaleY;
    if (m_isFlipped) xInImg = m_sourceImage.width() - xInImg;
    return QPointF(xInImg, yInImg);
}

QPointF MaskPaintCanvas::viewportPosition(const QPointF& imagePoint) const {
    if (m_sourceImage.isNull()) return m_viewOffset;
    const QRectF imgRect = computeImageBoardRect();
    const double scaleX = imgRect.width() / double(m_sourceImage.width() > 0 ? m_sourceImage.width() : 1);
    const double scaleY = imgRect.height() / double(m_sourceImage.height() > 0 ? m_sourceImage.height() : 1);

    const double xInImg = m_isFlipped ? (m_sourceImage.width() - imagePoint.x()) : imagePoint.x();
    const double bx = imgRect.left() + xInImg * scaleX;
    const double by = imgRect.top() + imagePoint.y() * scaleY;
    return m_viewOffset + QPointF(bx, by) * m_zoom;
}

void MaskPaintCanvas::zoomAt(double value, const QPointF& anchor) {
    if (m_sourceImage.isNull() || !std::isfinite(value)) return;
    finishGesture();
    const QPointF boardAnchor = (anchor - m_viewOffset) / m_zoom;
    m_zoom = std::clamp(value, 0.05, 8.0);
    m_viewOffset = anchor - boardAnchor * m_zoom;
    emit viewChanged(m_zoom);
    update();
}

void MaskPaintCanvas::fitView() {
    const double boardW = m_canvasSize.width() > 0 ? m_canvasSize.width() : (m_sourceImage.width() > 0 ? m_sourceImage.width() : 800);
    const double boardH = m_canvasSize.height() > 0 ? m_canvasSize.height() : (m_sourceImage.height() > 0 ? m_sourceImage.height() : 600);
    if (width() <= 0 || height() <= 0) return;

    finishGesture();
    m_zoom = std::clamp(std::min(double(width()) / boardW, double(height()) / boardH), 0.05, 8.0);
    m_viewOffset = QPointF((width() - boardW * m_zoom) / 2.0, (height() - boardH * m_zoom) / 2.0);
    emit viewChanged(m_zoom);
    update();
}

void MaskPaintCanvas::actualSize() {
    zoomAt(1.0, QPointF(width() / 2.0, height() / 2.0));
}

void MaskPaintCanvas::notifyHistory() {
    emit historyChanged(canUndo(), canRedo());
}

void MaskPaintCanvas::clearMask() {
    finishGesture();
    if (m_maskImage.isNull()) return;
    rememberSnapshot();
    m_maskImage.fill(Qt::transparent);
    notifyHistory();
    update();
}

void MaskPaintCanvas::clearRasterEdits() {
    finishGesture();
    if (m_rasterEdits.isNull()) return;
    rememberSnapshot();
    m_rasterEdits.fill(Qt::transparent);
    notifyHistory();
    update();
}

MaskPaintCanvas::Snapshot MaskPaintCanvas::takeSnapshot() const {
    Snapshot s;
    s.mask = m_maskImage;
    s.rasterEdits = m_rasterEdits;
    s.imageState = m_imageState;
    s.isFlipped = m_isFlipped;
    s.canvasSize = m_canvasSize;
    s.backgroundType = m_backgroundType;
    return s;
}

void MaskPaintCanvas::applySnapshot(const Snapshot& s) {
    m_maskImage = s.mask;
    m_rasterEdits = s.rasterEdits;
    m_imageState = s.imageState;
    m_isFlipped = s.isFlipped;
    m_canvasSize = s.canvasSize;
    m_backgroundType = s.backgroundType;
    emit canvasSizeChanged(m_canvasSize);
    update();
}

void MaskPaintCanvas::trimHistory() {
    const qint64 maskBytes = m_maskImage.sizeInBytes() + m_rasterEdits.sizeInBytes();
    const int count = maskBytes > 0 ? std::clamp(int((128LL * 1024 * 1024) / maskBytes), 2, 16) : 16;
    while (m_undo.size() + m_redo.size() > count) {
        if (m_undo.size() > 1) m_undo.removeFirst();
        else if (!m_redo.isEmpty()) m_redo.removeFirst();
        else break;
    }
}

void MaskPaintCanvas::rememberSnapshot() {
    m_redo.clear();
    m_undo.push_back(takeSnapshot());
    trimHistory();
    notifyHistory();
}

void MaskPaintCanvas::undo() {
    finishGesture();
    if (m_undo.isEmpty()) return;
    m_redo.push_back(takeSnapshot());
    applySnapshot(m_undo.takeLast());
    notifyHistory();
}

void MaskPaintCanvas::redo() {
    finishGesture();
    if (m_redo.isEmpty()) return;
    m_undo.push_back(takeSnapshot());
    applySnapshot(m_redo.takeLast());
    notifyHistory();
}

void MaskPaintCanvas::setMask(const QImage& mask) {
    if (mask.isNull() || m_sourceImage.isNull() || mask.size() != m_sourceImage.size()) return;
    finishGesture(true);
    m_maskImage = QImage(mask.size(), QImage::Format_ARGB32_Premultiplied);
    const auto rgb = mask.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < rgb.height(); ++y) {
        const auto* source = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        auto* target = reinterpret_cast<QRgb*>(m_maskImage.scanLine(y));
        for (int x = 0; x < rgb.width(); ++x) {
            const int alpha = qGray(source[x]);
            target[x] = qPremultiply(qRgba(0, 210, 255, alpha));
        }
    }
    m_undo.clear();
    m_redo.clear();
    notifyHistory();
    update();
}

void MaskPaintCanvas::setRasterEdits(const QImage& edits) {
    if (edits.isNull() || m_sourceImage.isNull()) return;
    finishGesture(true);
    m_rasterEdits = edits.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    update();
}

QImage MaskPaintCanvas::getMask() const {
    if (m_maskImage.isNull()) return {};
    QImage mask(m_maskImage.size(), QImage::Format_RGB32);
    for (int y = 0; y < mask.height(); ++y) {
        const auto* source = reinterpret_cast<const QRgb*>(m_maskImage.constScanLine(y));
        auto* row = reinterpret_cast<QRgb*>(mask.scanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            const int a = qAlpha(source[x]);
            row[x] = qRgb(a, a, a);
        }
    }
    return mask;
}

QImage MaskPaintCanvas::getCompositeImage() const {
    if (m_sourceImage.isNull()) return {};
    QImage composite = m_sourceImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&composite);
    if (!m_rasterEdits.isNull()) p.drawImage(0, 0, m_rasterEdits);
    if (!m_maskImage.isNull()) p.drawImage(0, 0, m_maskImage);
    return composite;
}

QImage MaskPaintCanvas::renderComposite() const {
    if (m_sourceImage.isNull()) return {};
    const QSize size = m_canvasSize.isValid() && !m_canvasSize.isEmpty() ? m_canvasSize : m_sourceImage.size();
    QImage composite(size, QImage::Format_ARGB32_Premultiplied);
    if (m_backgroundType == "checkerboard") {
        composite.fill(Qt::transparent);
    } else {
        composite.fill(QColor(m_backgroundType));
    }

    QPainter p(&composite);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::Antialiasing);

    const double boardW = size.width();
    const double boardH = size.height();
    const double imgW = m_imageState.width();
    const double imgH = m_imageState.height();
    const double imgX = (boardW / 2.0) + m_imageState.x() - (imgW / 2.0);
    const double imgY = (boardH / 2.0) + m_imageState.y() - (imgH / 2.0);

    p.save();
    p.translate(imgX + imgW / 2.0, imgY + imgH / 2.0);
    if (m_isFlipped) p.scale(-1, 1);
    p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_sourceImage);
    if (!m_rasterEdits.isNull()) {
        p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_rasterEdits);
    }
    p.restore();

    return composite;
}

// Canvas resolution, aspect ratio and background
void MaskPaintCanvas::setCanvasSize(const QSize& sz) {
    if (!sz.isValid() || sz.isEmpty()) return;
    rememberSnapshot();
    m_canvasSize = sz;
    emit canvasSizeChanged(m_canvasSize);
    update();
}

void MaskPaintCanvas::setResolution(const QString& res) {
    m_resolution = res;
    recalculateCanvasSize();
}

void MaskPaintCanvas::setAspectRatio(const QString& ratio) {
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
                newW = imgW; newH = imgH;
            }
        } else {
            newW = imgW; newH = imgH;
        }
    }
    m_canvasSize = QSize(std::max(16, newW), std::max(16, newH));
    emit canvasSizeChanged(m_canvasSize);
    update();
}

void MaskPaintCanvas::setBackgroundType(const QString& bg) {
    if (m_backgroundType == bg) return;
    rememberSnapshot();
    m_backgroundType = bg;
    update();
}

void MaskPaintCanvas::setFlipped(bool flipped) {
    if (m_isFlipped == flipped) return;
    rememberSnapshot();
    m_isFlipped = flipped;
    update();
}

void MaskPaintCanvas::setImageState(const QRectF& state) {
    rememberSnapshot();
    m_imageState = state;
    update();
}

void MaskPaintCanvas::fitImageToCanvas() {
    if (m_sourceImage.isNull()) return;
    rememberSnapshot();
    const double ratio = std::min(double(m_canvasSize.width()) / m_sourceImage.width(),
                                  double(m_canvasSize.height()) / m_sourceImage.height());
    m_imageState = QRectF(0, 0, m_sourceImage.width() * ratio, m_sourceImage.height() * ratio);
    update();
}

void MaskPaintCanvas::fillImageToCanvas() {
    if (m_sourceImage.isNull()) return;
    rememberSnapshot();
    const double ratio = std::max(double(m_canvasSize.width()) / m_sourceImage.width(),
                                  double(m_canvasSize.height()) / m_sourceImage.height());
    m_imageState = QRectF(0, 0, m_sourceImage.width() * ratio, m_sourceImage.height() * ratio);
    update();
}

void MaskPaintCanvas::resetCanvas() {
    if (m_sourceImage.isNull()) return;
    rememberSnapshot();
    m_imageState = QRectF(0, 0, m_sourceImage.width(), m_sourceImage.height());
    m_isFlipped = false;
    m_aspectRatio = "free";
    m_resolution = "auto";
    m_canvasSize = m_sourceImage.size();
    if (!m_rasterEdits.isNull()) m_rasterEdits.fill(Qt::transparent);
    fitView();
    emit canvasSizeChanged(m_canvasSize);
    update();
}

MaskPaintCanvas::TransformHandle MaskPaintCanvas::hitTestHandle(const QPointF& boardPt) const {
    const QRectF imgRect = computeImageBoardRect();
    const double handleSize = 12.0 / m_zoom;

    const auto nearPt = [handleSize](const QPointF& p1, const QPointF& p2) {
        return QLineF(p1, p2).length() <= handleSize;
    };

    if (nearPt(boardPt, imgRect.topLeft())) return TransformHandle::TopLeft;
    if (nearPt(boardPt, imgRect.topRight())) return TransformHandle::TopRight;
    if (nearPt(boardPt, imgRect.bottomLeft())) return TransformHandle::BottomLeft;
    if (nearPt(boardPt, imgRect.bottomRight())) return TransformHandle::BottomRight;
    if (imgRect.contains(boardPt)) return TransformHandle::Body;
    return TransformHandle::None;
}

void MaskPaintCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#030712")); // Canvas surrounding background
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1.0);
    p.setRenderHint(QPainter::Antialiasing);

    p.translate(m_viewOffset);
    p.scale(m_zoom, m_zoom);

    const double boardW = m_canvasSize.width();
    const double boardH = m_canvasSize.height();
    const QRectF boardRect(0, 0, boardW, boardH);

    // Board shadow
    p.fillRect(boardRect.translated(4.0 / m_zoom, 4.0 / m_zoom), QColor(0, 0, 0, 90));

    // Board background (Checkerboard or solid color)
    if (m_backgroundType == "checkerboard") {
        p.fillRect(boardRect, createCheckerboardBrush());
    } else {
        p.fillRect(boardRect, QColor(m_backgroundType));
    }

    // Clip rendering strictly to board rect
    p.save();
    p.setClipRect(boardRect);

    // Image Placement
    const QRectF imgRect = computeImageBoardRect();
    const double imgW = imgRect.width();
    const double imgH = imgRect.height();

    p.save();
    p.translate(imgRect.left() + imgW / 2.0, imgRect.top() + imgH / 2.0);
    if (m_isFlipped) p.scale(-1, 1);

    if (!m_sourceImage.isNull()) {
        p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_sourceImage);
    }
    if (!m_rasterEdits.isNull()) {
        p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_rasterEdits);
    }
    if (!m_maskImage.isNull()) {
        p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_maskImage);
    }

    // Interactive in-progress stroke / shape previews
    if (m_isDrawing && m_tool == Tool::Rectangle) {
        const double scaleX = imgW / double(m_sourceImage.width() > 0 ? m_sourceImage.width() : 1);
        const double scaleY = imgH / double(m_sourceImage.height() > 0 ? m_sourceImage.height() : 1);
        const QPointF s(m_startPos.x() * scaleX - imgW / 2.0, m_startPos.y() * scaleY - imgH / 2.0);
        const QPointF cur(m_lastPos.x() * scaleX - imgW / 2.0, m_lastPos.y() * scaleY - imgH / 2.0);
        p.setPen(QPen(m_isEraser ? QColor("#ffffff") : QColor(0, 210, 255, int(m_brushOpacity * 255)), m_brushSize));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(s, cur).normalized());
    } else if (m_isDrawing && m_tool == Tool::ColorRectangle) {
        const double scaleX = imgW / double(m_sourceImage.width() > 0 ? m_sourceImage.width() : 1);
        const double scaleY = imgH / double(m_sourceImage.height() > 0 ? m_sourceImage.height() : 1);
        const QPointF s(m_startPos.x() * scaleX - imgW / 2.0, m_startPos.y() * scaleY - imgH / 2.0);
        const QPointF cur(m_lastPos.x() * scaleX - imgW / 2.0, m_lastPos.y() * scaleY - imgH / 2.0);
        p.setPen(QPen(m_drawColor, m_brushSize));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(s, cur).normalized());
    }
    p.restore();

    p.restore(); // unclip board

    // Board outline border
    p.setPen(QPen(QColor("#38bdf8"), 1.0 / m_zoom, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawRect(boardRect);

    // Transform Bounding Box & Handles
    if (m_tool == Tool::Transform && !m_sourceImage.isNull()) {
        p.setPen(QPen(QColor("#22d3ee"), 2.0 / m_zoom));
        p.setBrush(Qt::NoBrush);
        p.drawRect(imgRect);

        const double handleSize = 8.0 / m_zoom;
        p.setBrush(QColor("#22d3ee"));
        p.setPen(Qt::NoPen);
        const QPointF corners[4] = {
            imgRect.topLeft(),
            imgRect.topRight(),
            imgRect.bottomLeft(),
            imgRect.bottomRight()
        };
        for (const auto& c : corners) {
            p.drawRect(QRectF(c.x() - handleSize / 2.0, c.y() - handleSize / 2.0, handleSize, handleSize));
        }
    }

    // Brush circle preview under cursor
    if (m_hovering && !m_isPanning && !m_spaceHeld && !m_isTransforming &&
        (m_tool == Tool::Brush || m_tool == Tool::Rectangle || m_tool == Tool::Pencil || m_tool == Tool::ColorRectangle)) {
        const QPointF boardHover = (m_hoverPos - m_viewOffset) / m_zoom;
        const QColor curColor = (m_tool == Tool::Pencil || m_tool == Tool::ColorRectangle) ? m_drawColor : (m_isEraser ? Qt::white : Qt::cyan);
        QPen pen(curColor);
        pen.setCosmetic(true);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(boardHover, m_brushSize / 2.0, m_brushSize / 2.0);
    }
}

void MaskPaintCanvas::paintBrushLine(const QPointF& from, const QPointF& to) {
    if (m_maskImage.isNull()) return;
    QPainter p(&m_maskImage);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_isEraser) {
        p.setCompositionMode(QPainter::CompositionMode_Clear);
    }
    p.setPen(QPen(QColor(0, 210, 255, int(m_brushOpacity * 255)), m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(from, to);
    update();
}

void MaskPaintCanvas::paintBrushStroke(const QPointF& pos) {
    if (m_maskImage.isNull()) return;
    QPainter p(&m_maskImage);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_isEraser) {
        p.setCompositionMode(QPainter::CompositionMode_Clear);
    }
    p.setBrush(QColor(0, 210, 255, int(m_brushOpacity * 255)));
    p.setPen(Qt::NoPen);
    p.drawEllipse(pos, m_brushSize / 2.0, m_brushSize / 2.0);
    update();
}

void MaskPaintCanvas::paintPencilLine(const QPointF& from, const QPointF& to) {
    if (m_rasterEdits.isNull()) return;
    QPainter p(&m_rasterEdits);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(m_drawColor, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(from, to);
    update();
}

void MaskPaintCanvas::paintPencilStroke(const QPointF& pos) {
    if (m_rasterEdits.isNull()) return;
    QPainter p(&m_rasterEdits);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(m_drawColor);
    p.setPen(Qt::NoPen);
    p.drawEllipse(pos, m_brushSize / 2.0, m_brushSize / 2.0);
    update();
}

void MaskPaintCanvas::finishGesture(bool cancel) {
    if (m_isDrawing) {
        if (cancel) {
            applySnapshot(m_gestureBefore);
        } else if (m_tool == Tool::Rectangle) {
            if (!m_maskImage.isNull()) {
                QPainter p(&m_maskImage);
                p.setRenderHint(QPainter::Antialiasing);
                if (m_isEraser) p.setCompositionMode(QPainter::CompositionMode_Clear);
                p.setPen(QPen(QColor(0, 210, 255, int(m_brushOpacity * 255)), m_brushSize));
                p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(m_startPos, m_lastPos).normalized());
            }
        } else if (m_tool == Tool::ColorRectangle) {
            if (!m_rasterEdits.isNull()) {
                QPainter p(&m_rasterEdits);
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(m_drawColor, m_brushSize));
                p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(m_startPos, m_lastPos).normalized());
            }
        }
        if (!cancel) {
            m_redo.clear();
            m_undo.push_back(m_gestureBefore);
            trimHistory();
        }
    } else if (m_isTransforming) {
        if (cancel) {
            applySnapshot(m_gestureBefore);
        } else {
            m_redo.clear();
            m_undo.push_back(m_gestureBefore);
            trimHistory();
        }
    }

    m_isDrawing = false;
    m_isPanning = false;
    m_isTransforming = false;
    m_activeHandle = TransformHandle::None;
    notifyHistory();
    updateCursor();
    update();
}

void MaskPaintCanvas::mousePressEvent(QMouseEvent* event) {
    if (m_sourceImage.isNull()) return;
    setFocus();

    // Pan with Middle Click, or Left Click in Hand tool / Space held
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && (m_tool == Tool::Hand || m_spaceHeld))) {
        finishGesture();
        m_isPanning = true;
        m_panStart = event->position();
        m_panOrigin = m_viewOffset;
        updateCursor();
        event->accept();
        return;
    }

    if (event->button() != Qt::LeftButton) return;

    // Eyedropper tool: sample exact pixel color under cursor
    if (m_tool == Tool::Eyedropper) {
        const QPoint pos = event->position().toPoint();
        const QImage px = grab(QRect(pos, QSize(1, 1))).toImage();
        const QColor picked = px.pixelColor(0, 0);
        if (picked.isValid()) {
            setDrawColor(picked);
            emit colorPicked(picked);
        }
        event->accept();
        return;
    }

    // Zoom tool
    if (m_tool == Tool::Zoom) {
        zoomAt(m_zoom * ((event->modifiers() & Qt::AltModifier) ? 0.8 : 1.25), event->position());
        event->accept();
        return;
    }

    const QPointF boardPt = (event->position() - m_viewOffset) / m_zoom;

    // Transform Tool
    if (m_tool == Tool::Transform) {
        const TransformHandle handle = hitTestHandle(boardPt);
        if (handle != TransformHandle::None) {
            m_gestureBefore = takeSnapshot();
            m_isTransforming = true;
            m_activeHandle = handle;
            m_transformStartMouse = event->position();
            m_transformStartRect = m_imageState;
            m_transformStartAspect = (m_imageState.height() > 0.0) ? (m_imageState.width() / m_imageState.height()) : 1.0;
            updateCursor();
            event->accept();
            return;
        }
    }

    // Mask & Raster Drawing Tools
    const QPointF point = imagePosition(event->position());
    if (!QRectF(QPointF{}, m_sourceImage.size()).contains(point)) return;

    m_gestureBefore = takeSnapshot();
    m_isDrawing = true;
    m_startPos = m_lastPos = point;

    if (m_tool == Tool::Brush) {
        paintBrushStroke(point);
    } else if (m_tool == Tool::Pencil) {
        paintPencilStroke(point);
    }
    event->accept();
}

void MaskPaintCanvas::mouseMoveEvent(QMouseEvent* event) {
    m_hovering = true;
    m_hoverPos = event->position();

    if (m_isPanning) {
        m_viewOffset = m_panOrigin + event->position() - m_panStart;
        update();
        return;
    }

    if (m_isTransforming && (event->buttons() & Qt::LeftButton)) {
        const double dx = (event->position().x() - m_transformStartMouse.x()) / m_zoom;
        const double dy = (event->position().y() - m_transformStartMouse.y()) / m_zoom;

        const double canvHalfW = m_canvasSize.width() / 2.0;
        const double canvHalfH = m_canvasSize.height() / 2.0;
        const double snapDist = m_isSnappingEnabled ? (10.0 / m_zoom) : 0.0;

        if (m_activeHandle == TransformHandle::Body) {
            double newX = m_transformStartRect.x() + dx;
            double newY = m_transformStartRect.y() + dy;
            const double imgHalfW = m_transformStartRect.width() / 2.0;
            const double imgHalfH = m_transformStartRect.height() / 2.0;

            if (m_isSnappingEnabled) {
                // Snap edges and center to canvas boundaries
                const double leftEdge = newX - imgHalfW;
                const double rightEdge = newX + imgHalfW;
                const double topEdge = newY - imgHalfH;
                const double bottomEdge = newY + imgHalfH;

                if (std::abs(leftEdge - (-canvHalfW)) < snapDist) newX = -canvHalfW + imgHalfW;
                else if (std::abs(rightEdge - canvHalfW) < snapDist) newX = canvHalfW - imgHalfW;
                else if (std::abs(leftEdge) < snapDist) newX = imgHalfW;
                else if (std::abs(rightEdge) < snapDist) newX = -imgHalfW;
                else if (std::abs(newX) < snapDist) newX = 0;

                if (std::abs(topEdge - (-canvHalfH)) < snapDist) newY = -canvHalfH + imgHalfH;
                else if (std::abs(bottomEdge - canvHalfH) < snapDist) newY = canvHalfH - imgHalfH;
                else if (std::abs(topEdge) < snapDist) newY = imgHalfH;
                else if (std::abs(bottomEdge) < snapDist) newY = -imgHalfH;
                else if (std::abs(newY) < snapDist) newY = 0;
            }
            m_imageState = QRectF(newX, newY, m_transformStartRect.width(), m_transformStartRect.height());
        } else {
            // Corner Handles Resizing
            const double origHalfW = m_transformStartRect.width() / 2.0;
            const double origHalfH = m_transformStartRect.height() / 2.0;
            double left = m_transformStartRect.x() - origHalfW;
            double right = m_transformStartRect.x() + origHalfW;
            double top = m_transformStartRect.y() - origHalfH;
            double bottom = m_transformStartRect.y() + origHalfH;

            if (m_activeHandle == TransformHandle::TopLeft) { left += dx; top += dy; }
            if (m_activeHandle == TransformHandle::TopRight) { right += dx; top += dy; }
            if (m_activeHandle == TransformHandle::BottomLeft) { left += dx; bottom += dy; }
            if (m_activeHandle == TransformHandle::BottomRight) { right += dx; bottom += dy; }

            if (m_isSnappingEnabled) {
                if (m_activeHandle == TransformHandle::TopLeft || m_activeHandle == TransformHandle::BottomLeft) {
                    left = snapValue(left, -canvHalfW, snapDist);
                    left = snapValue(left, 0, snapDist);
                }
                if (m_activeHandle == TransformHandle::TopRight || m_activeHandle == TransformHandle::BottomRight) {
                    right = snapValue(right, canvHalfW, snapDist);
                    right = snapValue(right, 0, snapDist);
                }
                if (m_activeHandle == TransformHandle::TopLeft || m_activeHandle == TransformHandle::TopRight) {
                    top = snapValue(top, -canvHalfH, snapDist);
                    top = snapValue(top, 0, snapDist);
                }
                if (m_activeHandle == TransformHandle::BottomLeft || m_activeHandle == TransformHandle::BottomRight) {
                    bottom = snapValue(bottom, canvHalfH, snapDist);
                    bottom = snapValue(bottom, 0, snapDist);
                }
            }

            double newW = std::abs(right - left);
            double newH = std::abs(bottom - top);

            if (!m_isFreeAspect && m_transformStartAspect > 0.0) {
                if (newW / m_transformStartAspect > newH) newH = newW / m_transformStartAspect;
                else newW = newH * m_transformStartAspect;

                if (m_activeHandle == TransformHandle::TopLeft) { left = right - newW; top = bottom - newH; }
                if (m_activeHandle == TransformHandle::TopRight) { right = left + newW; top = bottom - newH; }
                if (m_activeHandle == TransformHandle::BottomLeft) { left = right - newW; bottom = top + newH; }
                if (m_activeHandle == TransformHandle::BottomRight) { right = left + newW; bottom = top + newH; }
            }

            m_imageState = QRectF((left + right) / 2.0, (top + bottom) / 2.0, std::max(10.0, newW), std::max(10.0, newH));
        }
        update();
        return;
    }

    if (!m_isDrawing && m_tool == Tool::Transform) {
        const QPointF boardPt = (event->position() - m_viewOffset) / m_zoom;
        const TransformHandle handle = hitTestHandle(boardPt);
        if (handle != m_activeHandle) {
            m_activeHandle = handle;
            updateCursor();
        }
    }

    if (m_isDrawing && (event->buttons() & Qt::LeftButton)) {
        const QPointF point = imagePosition(event->position());
        if (m_tool == Tool::Brush) {
            paintBrushLine(m_lastPos, point);
        } else if (m_tool == Tool::Pencil) {
            paintPencilLine(m_lastPos, point);
        }
        m_lastPos = point;
    }

    update();
}

void MaskPaintCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isDrawing && event->button() == Qt::LeftButton) {
        const QPointF point = imagePosition(event->position());
        if (m_tool == Tool::Brush && point != m_lastPos) {
            paintBrushLine(m_lastPos, point);
        } else if (m_tool == Tool::Pencil && point != m_lastPos) {
            paintPencilLine(m_lastPos, point);
        }
        m_lastPos = point;
        finishGesture();
    } else if (m_isTransforming && event->button() == Qt::LeftButton) {
        finishGesture();
    } else if (m_isPanning && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
        m_viewOffset = m_panOrigin + event->position() - m_panStart;
        finishGesture();
    }
}

void MaskPaintCanvas::wheelEvent(QWheelEvent* event) {
    const double delta = event->pixelDelta().isNull() ? event->angleDelta().y() : event->pixelDelta().y();
    zoomAt(m_zoom * std::pow(1.0015, delta), event->position());
    event->accept();
}

void MaskPaintCanvas::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape && (m_isDrawing || m_isPanning || m_isTransforming)) {
        finishGesture(true);
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Undo)) { undo(); return; }
    if (event->matches(QKeySequence::Redo)) { redo(); return; }
    if (event->key() == Qt::Key_Space) {
        if (!event->isAutoRepeat()) {
            finishGesture();
            m_spaceHeld = true;
            updateCursor();
        }
        return;
    }
    if (event->key() == Qt::Key_BracketLeft) { setBrushSize(m_brushSize - 5); return; }
    if (event->key() == Qt::Key_BracketRight) { setBrushSize(m_brushSize + 5); return; }
    if (event->key() == Qt::Key_F) { fitView(); return; }
    QWidget::keyPressEvent(event);
}

void MaskPaintCanvas::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) {
        if (!event->isAutoRepeat()) {
            m_spaceHeld = false;
            updateCursor();
        }
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void MaskPaintCanvas::leaveEvent(QEvent* event) {
    m_hovering = false;
    update();
    QWidget::leaveEvent(event);
}

void MaskPaintCanvas::focusOutEvent(QFocusEvent* event) {
    finishGesture();
    m_spaceHeld = false;
    updateCursor();
    QWidget::focusOutEvent(event);
}

} // namespace UI
