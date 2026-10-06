#include "MaskPaintCanvasSupport.h"

namespace UI {

MaskPaintCanvas::MaskPaintCanvas(QWidget *parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    updateCursor();
}

void MaskPaintCanvas::setImage(const QImage &img) {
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

} // namespace UI
