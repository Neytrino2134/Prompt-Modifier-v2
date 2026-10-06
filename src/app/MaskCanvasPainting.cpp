#include "MaskPaintCanvasSupport.h"

namespace UI {

QImage MaskPaintCanvas::getCompositeImage() const {
    if (m_sourceImage.isNull())
        return {};
    QImage composite = m_sourceImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&composite);
    if (!m_rasterEdits.isNull())
        p.drawImage(0, 0, m_rasterEdits);
    if (!m_maskImage.isNull())
        p.drawImage(0, 0, m_maskImage);
    return composite;
}

QImage MaskPaintCanvas::renderComposite() const {
    if (m_sourceImage.isNull())
        return {};
    const QSize size =
        m_canvasSize.isValid() && !m_canvasSize.isEmpty() ? m_canvasSize : m_sourceImage.size();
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
    if (m_isFlipped)
        p.scale(-1, 1);
    p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_sourceImage);
    if (!m_rasterEdits.isNull()) {
        p.drawImage(QRectF(-imgW / 2.0, -imgH / 2.0, imgW, imgH), m_rasterEdits);
    }
    p.restore();

    return composite;
}

void MaskPaintCanvas::paintEvent(QPaintEvent *) {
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
    if (m_isFlipped)
        p.scale(-1, 1);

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
        p.setPen(QPen(m_isEraser ? QColor("#ffffff") : QColor(0, 210, 255, int(m_brushOpacity * 255)),
                      m_brushSize));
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
        const QPointF corners[4] = {imgRect.topLeft(), imgRect.topRight(), imgRect.bottomLeft(),
                                    imgRect.bottomRight()};
        for (const auto &c : corners) {
            p.drawRect(QRectF(c.x() - handleSize / 2.0, c.y() - handleSize / 2.0, handleSize, handleSize));
        }
    }

    // Brush circle preview under cursor
    if (m_hovering && !m_isPanning && !m_spaceHeld && !m_isTransforming &&
        (m_tool == Tool::Brush || m_tool == Tool::Rectangle || m_tool == Tool::Pencil ||
         m_tool == Tool::ColorRectangle)) {
        const QPointF boardHover = (m_hoverPos - m_viewOffset) / m_zoom;
        const QColor curColor = (m_tool == Tool::Pencil || m_tool == Tool::ColorRectangle)
                                    ? m_drawColor
                                    : (m_isEraser ? Qt::white : Qt::cyan);
        QPen pen(curColor);
        pen.setCosmetic(true);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(boardHover, m_brushSize / 2.0, m_brushSize / 2.0);
    }
}

void MaskPaintCanvas::paintBrushLine(const QPointF &from, const QPointF &to) {
    if (m_maskImage.isNull())
        return;
    QPainter p(&m_maskImage);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_isEraser) {
        p.setCompositionMode(QPainter::CompositionMode_Clear);
    }
    p.setPen(QPen(QColor(0, 210, 255, int(m_brushOpacity * 255)), m_brushSize, Qt::SolidLine, Qt::RoundCap,
                  Qt::RoundJoin));
    p.drawLine(from, to);
    update();
}

void MaskPaintCanvas::paintBrushStroke(const QPointF &pos) {
    if (m_maskImage.isNull())
        return;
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

void MaskPaintCanvas::paintPencilLine(const QPointF &from, const QPointF &to) {
    if (m_rasterEdits.isNull())
        return;
    QPainter p(&m_rasterEdits);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(m_drawColor, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(from, to);
    update();
}

void MaskPaintCanvas::paintPencilStroke(const QPointF &pos) {
    if (m_rasterEdits.isNull())
        return;
    QPainter p(&m_rasterEdits);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(m_drawColor);
    p.setPen(Qt::NoPen);
    p.drawEllipse(pos, m_brushSize / 2.0, m_brushSize / 2.0);
    update();
}

} // namespace UI
