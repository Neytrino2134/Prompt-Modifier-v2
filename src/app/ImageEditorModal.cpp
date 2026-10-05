#include "ImageEditorModal.h"
#include "../services/GeminiClient.h"
#include <QPainterPath>
#include <QColor>
#include <QMessageBox>
#include <QBuffer>
#include <QDir>
#include <QPointer>
#include <QUuid>
#include <QStandardPaths>
#include <QTimer>
#include <QGroupBox>
#include <QScrollArea>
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

// ============================================================================
// ColorPickerWidget Implementation
// ============================================================================

ColorPickerWidget::ColorPickerWidget(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    // Current Color Swatch & Hex Input row
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);

    m_previewSwatch = new QFrame(this);
    m_previewSwatch->setFixedSize(30, 30);
    m_previewSwatch->setFrameShape(QFrame::Box);
    m_previewSwatch->setStyleSheet("border: 1px solid #475569; border-radius: 4px;");
    topRow->addWidget(m_previewSwatch);

    m_hexInput = new QLineEdit(this);
    m_hexInput->setPlaceholderText("#RRGGBB");
    m_hexInput->setMaxLength(7);
    m_hexInput->setStyleSheet("background: #0f172a; color: #f8fafc; border: 1px solid #334155; border-radius: 4px; padding: 4px 8px; font-family: monospace; font-size: 11px;");
    connect(m_hexInput, &QLineEdit::editingFinished, this, &ColorPickerWidget::onHexEdited);
    topRow->addWidget(m_hexInput, 1);

    auto* pickBtn = new QPushButton("Pick...", this);
    pickBtn->setStyleSheet("background: #1e293b; color: #e2e8f0; border: 1px solid #334155; border-radius: 4px; padding: 4px 8px; font-size: 11px;");
    connect(pickBtn, &QPushButton::clicked, this, &ColorPickerWidget::onPickCustom);
    topRow->addWidget(pickBtn);

    layout->addLayout(topRow);

    // Preset Swatches Grid (12 presets matching React ImageEditorModal)
    const QStringList presets = {
        "#ef4444", "#f97316", "#f59e0b", "#84cc16",
        "#10b981", "#06b6d4", "#3b82f6", "#8b5cf6",
        "#d946ef", "#f43f5e", "#ffffff", "#000000"
    };

    auto* gridLayout = new QGridLayout();
    gridLayout->setSpacing(5);
    gridLayout->setContentsMargins(0, 0, 0, 0);

    for (int i = 0; i < presets.size(); ++i) {
        const QString hex = presets[i];
        auto* btn = new QPushButton(this);
        btn->setFixedSize(22, 22);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(hex == "#ef4444" ? "Red (Remove Object)" : hex == "#10b981" ? "Green (Keep Object)" : hex);
        btn->setStyleSheet(QString("QPushButton { background-color: %1; border: 1px solid #475569; border-radius: 11px; } "
                                   "QPushButton:hover { border: 2px solid #ffffff; }").arg(hex));
        connect(btn, &QPushButton::clicked, this, [this, hex]() {
            setColor(QColor(hex));
            emit colorChanged(m_color);
        });
        m_presetBtns.push_back(btn);
        gridLayout->addWidget(btn, i / 6, i % 6);
    }
    layout->addLayout(gridLayout);

    // RGB label
    m_rgbLabel = new QLabel(this);
    m_rgbLabel->setStyleSheet("color: #64748b; font-size: 10px; font-family: monospace;");
    layout->addWidget(m_rgbLabel);

    updateUiFromColor();
}

void ColorPickerWidget::setColor(const QColor& c) {
    if (!c.isValid() || c == m_color) return;
    m_color = c;
    updateUiFromColor();
}

void ColorPickerWidget::updateUiFromColor() {
    if (m_previewSwatch) {
        m_previewSwatch->setStyleSheet(QString("background-color: %1; border: 1px solid #94a3b8; border-radius: 4px;").arg(m_color.name()));
    }
    if (m_hexInput && !m_hexInput->hasFocus()) {
        m_hexInput->setText(m_color.name().toUpper());
    }
    if (m_rgbLabel) {
        m_rgbLabel->setText(QString("R:%1  G:%2  B:%3").arg(m_color.red()).arg(m_color.green()).arg(m_color.blue()));
    }
}

void ColorPickerWidget::onHexEdited() {
    QString text = m_hexInput->text().trimmed();
    if (!text.startsWith('#')) text = "#" + text;
    QColor c(text);
    if (c.isValid()) {
        setColor(c);
        emit colorChanged(m_color);
    } else {
        updateUiFromColor();
    }
}

void ColorPickerWidget::onPickCustom() {
    QColor c = QColorDialog::getColor(m_color, this, "Choose Color");
    if (c.isValid()) {
        setColor(c);
        emit colorChanged(m_color);
    }
}

// ============================================================================
// MaskPaintCanvas Implementation
// ============================================================================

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

// ============================================================================
// ImageEditorModal Implementation
// ============================================================================

ImageEditorModal::ImageEditorModal(const QString& sourceImagePath, QWidget* parent)
    : QDialog(parent), m_sourcePath(sourceImagePath) {
    setWindowTitle("Inpainting Mask & AI Image Editor — Precision Canvas");
    resize(1280, 820);
    setMinimumSize(960, 640);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 12px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton:disabled { color: #64748b; background-color: #172033; border-color: #263449; }"
        "QComboBox { background-color: #1e293b; color: #e2e8f0; border: 1px solid #334155; border-radius: 6px; padding: 5px; min-width: 120px; font-size: 11px; }"
        "QComboBox::drop-down { border: none; }"
        "QComboBox QAbstractItemView { background-color: #1e293b; color: #f8fafc; selection-background-color: #0284c7; }"
        "QPushButton#primaryBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #06b6d4); color: #ffffff; border: none; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background-color: #0ea5e9; }"
        "QPushButton#dangerBtn { background-color: #dc2626; color: #ffffff; border: 1px solid #ef4444; }"
        "QPushButton#dangerBtn:hover { background-color: #b91c1c; }"
        "QPushButton#tealBtn { background-color: #0d9488; color: #ffffff; border: 1px solid #14b8a6; }"
        "QPushButton#tealBtn:hover { background-color: #0f766e; }"
        "QLineEdit, QTextEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px; font-size: 12px; }"
        "QLineEdit:focus, QTextEdit:focus { border-color: #00d2ff; }"
        "QLabel { color: #94a3b8; font-size: 11px; }"
        "QCheckBox { color: #cbd5e1; font-size: 11px; spacing: 6px; }"
        "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 14px; margin: -4px 0; border-radius: 7px; }"
    );

    m_sourceImage.load(m_sourcePath);
    setupUi();
}

ImageEditorModal::~ImageEditorModal() {
    if (!m_taskId.isEmpty()) {
        Services::GenerationQueue::instance().cancel(m_taskId);
    }
}

void ImageEditorModal::setInitialMask(const QString& path) {
    if (m_paintCanvas) m_paintCanvas->setMask(QImage(path));
}

void ImageEditorModal::setInitialPrompt(const QString& prompt) {
    if (m_promptEdit) m_promptEdit->setText(prompt);
}

void ImageEditorModal::setGenerationSettings(const QString& model, const QString& ratio, const QString& resolution) {
    m_model = model;
    m_ratio = ratio;
    m_resolution = resolution;
}

void ImageEditorModal::setupUi() {
    m_promptEdit = new QLineEdit(this);
    m_promptEdit->setObjectName("promptEdit");
    m_promptEdit->setPlaceholderText("Inpaint / modification prompt (e.g. 'cybernetic arm')...");

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(8);

    // ========================================================================
    // Center Row: Left Sidebar (260px) + Viewport (Flex 1) + Right Panel (230px)
    // ========================================================================
    auto* centerRow = new QHBoxLayout();
    centerRow->setSpacing(8);

    // ------------------------------------------------------------------------
    // LEFT SIDEBAR: Canvas Resolution, Aspect, Background, Transforms & AI
    // ------------------------------------------------------------------------
    auto* leftSidebar = new QWidget(this);
    leftSidebar->setFixedWidth(260);
    leftSidebar->setStyleSheet("background-color: #1e293b; border: 1px solid #334155; border-radius: 8px;");
    auto* sideScroll = new QScrollArea(this);
    sideScroll->setWidgetResizable(true);
    sideScroll->setFrameShape(QFrame::NoFrame);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->setFixedWidth(260);
    sideScroll->setStyleSheet("background: transparent; border: none;");

    auto* leftLayout = new QVBoxLayout(leftSidebar);
    leftLayout->setContentsMargins(12, 12, 12, 12);
    leftLayout->setSpacing(10);

    // 1. Canvas Resolution
    leftLayout->addWidget(new QLabel("CANVAS RESOLUTION", leftSidebar));
    m_resCombo = new QComboBox(leftSidebar);
    m_resCombo->addItems({"Auto (Fit Image)", "1920x1080", "1080x1920", "512x512", "1024x1024", "2048x2048", "4096x4096"});
    connect(m_resCombo, &QComboBox::currentIndexChanged, this, &ImageEditorModal::onResolutionChanged);
    leftLayout->addWidget(m_resCombo);

    m_canvasDimLabel = new QLabel(QString("%1 x %2 px").arg(m_sourceImage.width()).arg(m_sourceImage.height()), leftSidebar);
    m_canvasDimLabel->setAlignment(Qt::AlignRight);
    m_canvasDimLabel->setStyleSheet("color: #64748b; font-size: 10px; font-family: monospace;");
    leftLayout->addWidget(m_canvasDimLabel);

    // 2. Aspect Ratio
    leftLayout->addWidget(new QLabel("ASPECT RATIO", leftSidebar));
    m_ratioCombo = new QComboBox(leftSidebar);
    m_ratioCombo->addItems({"Free", "16:9", "9:16", "4:3", "3:4", "1:1"});
    connect(m_ratioCombo, &QComboBox::currentIndexChanged, this, &ImageEditorModal::onAspectRatioChanged);
    leftLayout->addWidget(m_ratioCombo);

    // 3. Canvas Background
    leftLayout->addWidget(new QLabel("BACKGROUND", leftSidebar));
    auto* bgRow = new QHBoxLayout();
    bgRow->setSpacing(5);

    auto addBgBtn = [this, bgRow, leftSidebar](const QString& title, const QString& val, const QString& style) {
        auto* btn = new QPushButton(title, leftSidebar);
        btn->setFixedSize(26, 26);
        btn->setToolTip(val);
        btn->setStyleSheet(style);
        connect(btn, &QPushButton::clicked, this, [this, val]() { onBackgroundButtonClicked(val); });
        bgRow->addWidget(btn);
        m_bgButtons.push_back(btn);
    };

    addBgBtn("🏁", "checkerboard", "background: #334155; border: 1px solid #475569; border-radius: 4px; font-size: 11px;");
    addBgBtn("", "#ffffff", "background-color: #ffffff; border: 1px solid #475569; border-radius: 13px;");
    addBgBtn("", "#808080", "background-color: #808080; border: 1px solid #475569; border-radius: 13px;");
    addBgBtn("", "#000000", "background-color: #000000; border: 1px solid #475569; border-radius: 13px;");
    addBgBtn("", "#1f2937", "background-color: #1f2937; border: 1px solid #475569; border-radius: 13px;");

    auto* customBgBtn = new QPushButton("🎨", leftSidebar);
    customBgBtn->setFixedSize(26, 26);
    customBgBtn->setToolTip("Custom Background Color");
    customBgBtn->setStyleSheet("background: #0f172a; border: 1px solid #475569; border-radius: 4px; font-size: 11px;");
    connect(customBgBtn, &QPushButton::clicked, this, &ImageEditorModal::onPickCustomBackground);
    bgRow->addWidget(customBgBtn);

    leftLayout->addLayout(bgRow);

    // 4. Transform Settings
    leftLayout->addWidget(new QLabel("TRANSFORM SETTINGS", leftSidebar));
    m_snapCheck = new QCheckBox("Snap to edges & center", leftSidebar);
    m_snapCheck->setChecked(true);
    connect(m_snapCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_paintCanvas) m_paintCanvas->setSnappingEnabled(val);
    });
    leftLayout->addWidget(m_snapCheck);

    m_freeAspectCheck = new QCheckBox("Free aspect ratio resize", leftSidebar);
    m_freeAspectCheck->setChecked(false);
    connect(m_freeAspectCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_paintCanvas) m_paintCanvas->setFreeAspect(val);
    });
    leftLayout->addWidget(m_freeAspectCheck);

    // 5. Brush Settings
    leftLayout->addWidget(new QLabel("BRUSH / PENCIL SETTINGS", leftSidebar));
    auto* brushSizeRow = new QHBoxLayout();
    brushSizeRow->addWidget(new QLabel("Size:", leftSidebar));
    m_brushSizeSlider = new QSlider(Qt::Horizontal, leftSidebar);
    m_brushSizeSlider->setRange(1, 500);
    m_brushSizeSlider->setValue(35);
    connect(m_brushSizeSlider, &QSlider::valueChanged, this, &ImageEditorModal::onBrushSizeChanged);
    brushSizeRow->addWidget(m_brushSizeSlider, 1);
    m_brushSizeLabel = new QLabel("35px", leftSidebar);
    m_brushSizeLabel->setFixedWidth(38);
    brushSizeRow->addWidget(m_brushSizeLabel);
    leftLayout->addLayout(brushSizeRow);

    auto* opacityRow = new QHBoxLayout();
    opacityRow->addWidget(new QLabel("Opacity:", leftSidebar));
    m_opacitySlider = new QSlider(Qt::Horizontal, leftSidebar);
    m_opacitySlider->setRange(10, 100);
    m_opacitySlider->setValue(80);
    connect(m_opacitySlider, &QSlider::valueChanged, this, &ImageEditorModal::onOpacityChanged);
    opacityRow->addWidget(m_opacitySlider, 1);
    m_opacityLabel = new QLabel("80%", leftSidebar);
    m_opacityLabel->setFixedWidth(38);
    opacityRow->addWidget(m_opacityLabel);
    leftLayout->addLayout(opacityRow);

    // 6. AI Actions Section
    leftLayout->addWidget(new QLabel("AI TOOLS & REQUESTS", leftSidebar));
    leftLayout->addWidget(m_promptEdit);

    m_sendModificationBtn = new QPushButton("Send AI Request", leftSidebar);
    connect(m_sendModificationBtn, &QPushButton::clicked, this, &ImageEditorModal::onRequestModification);
    leftLayout->addWidget(m_sendModificationBtn);

    auto* aiRow = new QHBoxLayout();
    aiRow->setSpacing(6);
    m_removeObjectBtn = new QPushButton("Remove Object", leftSidebar);
    m_removeObjectBtn->setObjectName("dangerBtn");
    m_removeObjectBtn->setToolTip("Remove areas painted in RED, preserve GREEN");
    connect(m_removeObjectBtn, &QPushButton::clicked, this, &ImageEditorModal::onRemoveObject);
    aiRow->addWidget(m_removeObjectBtn);

    m_removeBgBtn = new QPushButton("Remove BG", leftSidebar);
    m_removeBgBtn->setObjectName("tealBtn");
    m_removeBgBtn->setToolTip("Replace background with solid black, keeping subject");
    connect(m_removeBgBtn, &QPushButton::clicked, this, &ImageEditorModal::onRemoveBackground);
    aiRow->addWidget(m_removeBgBtn);
    leftLayout->addLayout(aiRow);

    m_runInpaintBtn = new QPushButton("⚡ RUN INPAINT (Gemini)", leftSidebar);
    m_runInpaintBtn->setObjectName("primaryBtn");
    connect(m_runInpaintBtn, &QPushButton::clicked, this, &ImageEditorModal::onRunInpaint);
    leftLayout->addWidget(m_runInpaintBtn);

    leftLayout->addStretch(1);
    sideScroll->setWidget(leftSidebar);
    centerRow->addWidget(sideScroll);

    // ------------------------------------------------------------------------
    // CENTER VIEWPORT: Canvas with Floating Toolbars
    // ------------------------------------------------------------------------
    auto* canvasContainer = new QWidget(this);
    canvasContainer->setStyleSheet("background-color: #030712; border: 1px solid #334155; border-radius: 8px;");
    auto* canvasContainerLayout = new QVBoxLayout(canvasContainer);
    canvasContainerLayout->setContentsMargins(0, 0, 0, 0);
    canvasContainerLayout->setSpacing(0);

    // Floating Toolbars Container (Top overlay bar)
    auto* floatingBar = new QWidget(canvasContainer);
    floatingBar->setStyleSheet("background-color: rgba(15, 23, 42, 0.85); border-bottom: 1px solid #334155; padding: 4px;");
    auto* floatingLayout = new QHBoxLayout(floatingBar);
    floatingLayout->setContentsMargins(8, 4, 8, 4);
    floatingLayout->setSpacing(6);

    auto addToolBtn = [this, floatingLayout, floatingBar](const QString& title, MaskPaintCanvas::Tool tool) -> QPushButton* {
        auto* btn = new QPushButton(title, floatingBar);
        btn->setCheckable(true);
        btn->setStyleSheet("QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; padding: 4px 8px; border-radius: 4px; font-size: 11px; } "
                           "QPushButton:checked { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; font-weight: bold; }");
        connect(btn, &QPushButton::clicked, this, [this, tool]() { onToolButtonClicked(tool); });
        floatingLayout->addWidget(btn);
        m_toolButtons.push_back(btn);
        return btn;
    };

    m_transformBtn = addToolBtn("📐 Transform", MaskPaintCanvas::Tool::Transform);
    m_handBtn = addToolBtn("✋ Hand", MaskPaintCanvas::Tool::Hand);
    m_zoomBtn = addToolBtn("🔍 Zoom", MaskPaintCanvas::Tool::Zoom);
    m_pencilBtn = addToolBtn("✏️ Pencil", MaskPaintCanvas::Tool::Pencil);
    m_colorRectBtn = addToolBtn("▢ Rectangle", MaskPaintCanvas::Tool::ColorRectangle);
    m_eyedropperBtn = addToolBtn("💉 Eyedropper", MaskPaintCanvas::Tool::Eyedropper);

    auto* sep1 = new QFrame(floatingBar);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setStyleSheet("color: #475569;");
    floatingLayout->addWidget(sep1);

    m_brushBtn = addToolBtn("🖌️ Mask Brush", MaskPaintCanvas::Tool::Brush);
    m_eraserBtn = new QPushButton("🧹 Mask Eraser", floatingBar);
    m_eraserBtn->setCheckable(true);
    m_eraserBtn->setStyleSheet("QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; padding: 4px 8px; border-radius: 4px; font-size: 11px; } "
                               "QPushButton:checked { background-color: #ef4444; border-color: #f87171; color: #ffffff; font-weight: bold; }");
    connect(m_eraserBtn, &QPushButton::toggled, this, &ImageEditorModal::onToggleEraser);
    floatingLayout->addWidget(m_eraserBtn);

    m_clearMaskBtn = new QPushButton("🗑️ Clear Mask", floatingBar);
    connect(m_clearMaskBtn, &QPushButton::clicked, this, &ImageEditorModal::onClearMask);
    floatingLayout->addWidget(m_clearMaskBtn);

    floatingLayout->addStretch(1);

    // Transform Fit/Fill/Flip buttons
    auto* fitImgBtn = new QPushButton("⛶ Fit", floatingBar);
    fitImgBtn->setToolTip("Fit Image to Canvas Bounds");
    connect(fitImgBtn, &QPushButton::clicked, this, &ImageEditorModal::onFitImage);
    floatingLayout->addWidget(fitImgBtn);

    auto* fillImgBtn = new QPushButton("⬛ Fill", floatingBar);
    fillImgBtn->setToolTip("Scale Image to Fill Canvas");
    connect(fillImgBtn, &QPushButton::clicked, this, &ImageEditorModal::onFillImage);
    floatingLayout->addWidget(fillImgBtn);

    auto* flipImgBtn = new QPushButton("↔ Flip", floatingBar);
    flipImgBtn->setToolTip("Flip Image Horizontally");
    connect(flipImgBtn, &QPushButton::clicked, this, &ImageEditorModal::onFlipImage);
    floatingLayout->addWidget(flipImgBtn);

    canvasContainerLayout->addWidget(floatingBar);

    // Actual Canvas Viewport
    m_paintCanvas = new MaskPaintCanvas(canvasContainer);
    m_paintCanvas->setMinimumSize(320, 240);
    m_paintCanvas->setImage(m_sourceImage);
    canvasContainerLayout->addWidget(m_paintCanvas, 1);

    centerRow->addWidget(canvasContainer, 1);

    // ------------------------------------------------------------------------
    // RIGHT PANEL: Palette & Color Swatches
    // ------------------------------------------------------------------------
    auto* rightPanel = new QWidget(this);
    rightPanel->setFixedWidth(230);
    rightPanel->setStyleSheet("background-color: #1e293b; border: 1px solid #334155; border-radius: 8px;");
    auto* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(12, 12, 12, 12);
    rightLayout->setSpacing(12);

    rightLayout->addWidget(new QLabel("PALETTE & COLOR", rightPanel));
    m_colorPicker = new ColorPickerWidget(rightPanel);
    connect(m_colorPicker, &ColorPickerWidget::colorChanged, this, &ImageEditorModal::onColorChanged);
    rightLayout->addWidget(m_colorPicker);

    // Tips box
    auto* tipsBox = new QFrame(rightPanel);
    tipsBox->setStyleSheet("background-color: #0f172a; border: 1px solid #334155; border-radius: 6px; padding: 8px;");
    auto* tipsLayout = new QVBoxLayout(tipsBox);
    tipsLayout->setContentsMargins(6, 6, 6, 6);
    tipsLayout->setSpacing(6);

    auto* tipsTitle = new QLabel("🎨 AI Marking Tips:", tipsBox);
    tipsTitle->setStyleSheet("color: #38bdf8; font-weight: bold; font-size: 11px;");
    tipsLayout->addWidget(tipsTitle);

    auto addTip = [tipsLayout, tipsBox](const QString& text) {
        auto* lbl = new QLabel(text, tipsBox);
        lbl->setWordWrap(true);
        lbl->setStyleSheet("color: #94a3b8; font-size: 10px;");
        tipsLayout->addWidget(lbl);
    };

    addTip("• Red markings (#ef4444): Remove object");
    addTip("• Green markings (#10b981): Preserve object");
    addTip("• Eyedropper: Pick color from canvas");
    addTip("• Wheel: Zoom · Space+drag: Pan");
    addTip("• [ and ]: Adjust brush size");
    addTip("• Ctrl+Z / Ctrl+Y: Undo / Redo");

    rightLayout->addWidget(tipsBox);
    rightLayout->addStretch(1);
    centerRow->addWidget(rightPanel);

    mainLayout->addLayout(centerRow, 1);

    // ========================================================================
    // Bottom Controls & Status Bar
    // ========================================================================
    auto* bottomControls = new QWidget(this);
    auto* bottomLayout = new QHBoxLayout(bottomControls);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(8);

    m_fitBtn = new QPushButton("Fit view", bottomControls);
    m_actualBtn = new QPushButton("100%", bottomControls);
    auto* zoomOut = new QPushButton("−", bottomControls);
    zoomOut->setFixedWidth(28);
    auto* zoomIn = new QPushButton("+", bottomControls);
    zoomIn->setFixedWidth(28);

    m_zoomSlider = new QSlider(Qt::Horizontal, bottomControls);
    m_zoomSlider->setRange(5, 500);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(100);

    m_zoomLabel = new QLabel("100%", bottomControls);
    m_zoomLabel->setFixedWidth(40);

    bottomLayout->addWidget(m_fitBtn);
    bottomLayout->addWidget(m_actualBtn);
    bottomLayout->addWidget(zoomOut);
    bottomLayout->addWidget(m_zoomSlider);
    bottomLayout->addWidget(zoomIn);
    bottomLayout->addWidget(m_zoomLabel);

    m_undoBtn = new QPushButton("Undo", bottomControls);
    m_undoBtn->setToolTip("Ctrl+Z");
    m_redoBtn = new QPushButton("Redo", bottomControls);
    m_redoBtn->setToolTip("Ctrl+Y");
    m_resetBtn = new QPushButton("Reset", bottomControls);
    m_resetBtn->setToolTip("Reset canvas transform and clear edits");

    bottomLayout->addWidget(m_undoBtn);
    bottomLayout->addWidget(m_redoBtn);
    bottomLayout->addWidget(m_resetBtn);

    bottomLayout->addSpacing(12);

    m_statusLabel = new QLabel("Ready. Paint mask or draw color annotations.", bottomControls);
    m_statusLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    bottomLayout->addWidget(m_statusLabel, 1);

    m_cancelBtn = new QPushButton("Cancel", bottomControls);
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomLayout->addWidget(m_cancelBtn);

    m_applyBtn = new QPushButton("Apply & Close", bottomControls);
    m_applyBtn->setObjectName("primaryBtn");
    connect(m_applyBtn, &QPushButton::clicked, this, &ImageEditorModal::onApplyAndClose);
    bottomLayout->addWidget(m_applyBtn);

    mainLayout->addWidget(bottomControls);

    // Connect Canvas signals
    connect(m_fitBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::fitView);
    connect(m_actualBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::actualSize);
    auto zoomFunc = [this](double factor) {
        m_paintCanvas->zoomAt(m_paintCanvas->zoom() * factor, QPointF(m_paintCanvas->width() / 2.0, m_paintCanvas->height() / 2.0));
    };
    connect(zoomOut, &QPushButton::clicked, this, [zoomFunc]() { zoomFunc(0.8); });
    connect(zoomIn, &QPushButton::clicked, this, [zoomFunc]() { zoomFunc(1.25); });

    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_paintCanvas && std::abs(m_paintCanvas->zoom() * 100.0 - val) > 1.0) {
            m_paintCanvas->zoomAt(val / 100.0, QPointF(m_paintCanvas->width() / 2.0, m_paintCanvas->height() / 2.0));
        }
    });

    connect(m_undoBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::undo);
    connect(m_redoBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::redo);
    connect(m_resetBtn, &QPushButton::clicked, this, &ImageEditorModal::onResetCanvas);

    connect(m_paintCanvas, &MaskPaintCanvas::viewChanged, this, [this](double val) {
        m_zoomLabel->setText(QString("%1%").arg(qRound(val * 100)));
        if (!m_zoomSlider->isSliderDown()) m_zoomSlider->setValue(qRound(val * 100));
    });

    connect(m_paintCanvas, &MaskPaintCanvas::historyChanged, this, [this](bool u, bool r) {
        m_undoBtn->setEnabled(u);
        m_redoBtn->setEnabled(r);
    });

    connect(m_paintCanvas, &MaskPaintCanvas::brushSizeChanged, m_brushSizeSlider, &QSlider::setValue);
    connect(m_paintCanvas, &MaskPaintCanvas::colorPicked, this, &ImageEditorModal::onColorPickedFromCanvas);
    connect(m_paintCanvas, &MaskPaintCanvas::canvasSizeChanged, this, [this](const QSize&) { updateCanvasSizeDisplay(); });

    m_undoBtn->setEnabled(false);
    m_redoBtn->setEnabled(false);

    // Initial tool selection: Transform
    onToolButtonClicked(MaskPaintCanvas::Tool::Transform);

    // Initial fit view
    QTimer::singleShot(0, m_paintCanvas, &MaskPaintCanvas::fitView);
}

void ImageEditorModal::updateCanvasSizeDisplay() {
    if (m_canvasDimLabel && m_paintCanvas) {
        const QSize sz = m_paintCanvas->canvasSize();
        m_canvasDimLabel->setText(QString("%1 x %2 px").arg(sz.width()).arg(sz.height()));
    }
}

void ImageEditorModal::updateToolButtonsState() {
    const MaskPaintCanvas::Tool curTool = m_paintCanvas ? m_paintCanvas->tool() : MaskPaintCanvas::Tool::Transform;
    if (m_transformBtn) m_transformBtn->setChecked(curTool == MaskPaintCanvas::Tool::Transform);
    if (m_handBtn) m_handBtn->setChecked(curTool == MaskPaintCanvas::Tool::Hand);
    if (m_zoomBtn) m_zoomBtn->setChecked(curTool == MaskPaintCanvas::Tool::Zoom);
    if (m_pencilBtn) m_pencilBtn->setChecked(curTool == MaskPaintCanvas::Tool::Pencil);
    if (m_colorRectBtn) m_colorRectBtn->setChecked(curTool == MaskPaintCanvas::Tool::ColorRectangle);
    if (m_eyedropperBtn) m_eyedropperBtn->setChecked(curTool == MaskPaintCanvas::Tool::Eyedropper);
    if (m_brushBtn) m_brushBtn->setChecked(curTool == MaskPaintCanvas::Tool::Brush && !m_paintCanvas->isEraser());
}

void ImageEditorModal::onToolButtonClicked(MaskPaintCanvas::Tool tool) {
    if (!m_paintCanvas) return;
    if (tool == MaskPaintCanvas::Tool::Brush) {
        m_paintCanvas->setEraser(false);
        if (m_eraserBtn) m_eraserBtn->setChecked(false);
    }
    m_paintCanvas->setTool(tool);
    updateToolButtonsState();
}

void ImageEditorModal::onBrushSizeChanged(int val) {
    if (m_brushSizeLabel) m_brushSizeLabel->setText(QString("%1px").arg(val));
    if (m_paintCanvas) m_paintCanvas->setBrushSize(val);
}

void ImageEditorModal::onOpacityChanged(int val) {
    if (m_opacityLabel) m_opacityLabel->setText(QString("%1%").arg(val));
    if (m_paintCanvas) m_paintCanvas->setBrushOpacity(val / 100.0f);
}

void ImageEditorModal::onToggleEraser(bool checked) {
    if (!m_paintCanvas) return;
    m_paintCanvas->setEraser(checked);
    if (checked) {
        m_paintCanvas->setTool(MaskPaintCanvas::Tool::Brush);
    }
    updateToolButtonsState();
}

void ImageEditorModal::onClearMask() {
    if (m_paintCanvas) m_paintCanvas->clearMask();
}

void ImageEditorModal::onResolutionChanged(int index) {
    if (!m_paintCanvas || !m_resCombo) return;
    const QString val = m_resCombo->itemText(index);
    if (val.startsWith("Auto")) {
        m_paintCanvas->setResolution("auto");
        if (m_ratioCombo) m_ratioCombo->setEnabled(true);
    } else {
        m_paintCanvas->setResolution(val);
        if (m_ratioCombo) m_ratioCombo->setEnabled(false);
    }
}

void ImageEditorModal::onAspectRatioChanged(int index) {
    if (!m_paintCanvas || !m_ratioCombo) return;
    const QString val = m_ratioCombo->itemText(index).toLower();
    m_paintCanvas->setAspectRatio(val);
}

void ImageEditorModal::onBackgroundButtonClicked(const QString& bg) {
    if (m_paintCanvas) m_paintCanvas->setBackgroundType(bg);
}

void ImageEditorModal::onPickCustomBackground() {
    QColor c = QColorDialog::getColor(Qt::white, this, "Choose Background Color");
    if (c.isValid() && m_paintCanvas) {
        m_paintCanvas->setBackgroundType(c.name());
    }
}

void ImageEditorModal::onColorChanged(const QColor& c) {
    if (m_paintCanvas) m_paintCanvas->setDrawColor(c);
}

void ImageEditorModal::onColorPickedFromCanvas(const QColor& c) {
    if (m_colorPicker) m_colorPicker->setColor(c);
    if (m_paintCanvas) m_paintCanvas->setDrawColor(c);
    m_statusLabel->setText(QString("Picked color: %1").arg(c.name()));
}

void ImageEditorModal::onFitImage() {
    if (m_paintCanvas) m_paintCanvas->fitImageToCanvas();
}

void ImageEditorModal::onFillImage() {
    if (m_paintCanvas) m_paintCanvas->fillImageToCanvas();
}

void ImageEditorModal::onFlipImage() {
    if (m_paintCanvas) m_paintCanvas->toggleFlip();
}

void ImageEditorModal::onResetCanvas() {
    if (m_paintCanvas) m_paintCanvas->resetCanvas();
}

void ImageEditorModal::onRemoveObject() {
    if (!m_paintCanvas || m_isProcessing) return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending image + markings to REMOVE RED objects and KEEP GREEN objects...");

    m_paintCanvas->commitStroke();

    // Composite base image + raster colored markings
    QImage composite = m_paintCanvas->sourceImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&composite);
        if (!m_paintCanvas->getRasterEdits().isNull()) {
            p.drawImage(0, 0, m_paintCanvas->getRasterEdits());
        }
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    const QString tempMarked = dir + "/obj_remove_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    composite.save(tempMarked, "PNG");

    const QString prompt = "Modify the image based on the colored markings: 1. REMOVE objects covered in RED. 2. STRICTLY PRESERVE and do NOT change objects covered in GREEN. Fill the removed red areas naturally to match the surroundings.";

    Services::ImageRequest request;
    request.images << tempMarked;
    request.prompt = prompt;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Remove Object";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard, tempMarked](bool success, const QString& path, const QString& error) {
            QFile::remove(tempMarked);
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Object removal complete: " + path : "Removal failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRemoveBackground() {
    if (!m_paintCanvas || m_isProcessing) return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending image to replace background with solid pure black...");

    m_paintCanvas->commitStroke();

    const QString prompt = "Replace the background with solid pure black color (#000000). Keep the main subject exactly identical.";

    Services::ImageRequest request;
    request.images << m_sourcePath;
    request.prompt = prompt;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Remove Background";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard](bool success, const QString& path, const QString& error) {
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Background removal complete: " + path : "Removal failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRequestModification() {
    QString p = m_promptEdit ? m_promptEdit->text().trimmed() : "";
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter a modification description.");
        return;
    }

    if (!m_paintCanvas || m_isProcessing) return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Requesting image modifications from Gemini engine...");

    m_paintCanvas->commitStroke();

    QImage composite = m_paintCanvas->sourceImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter painter(&composite);
        if (!m_paintCanvas->getRasterEdits().isNull()) {
            painter.drawImage(0, 0, m_paintCanvas->getRasterEdits());
        }
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    const QString tempMarked = dir + "/mod_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    composite.save(tempMarked, "PNG");

    Services::ImageRequest request;
    request.images << tempMarked;
    request.prompt = p;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Modification";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard, tempMarked](bool success, const QString& path, const QString& error) {
            QFile::remove(tempMarked);
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Modification complete: " + path : "Modification failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRunInpaint() {
    QString p = m_promptEdit ? m_promptEdit->text().trimmed() : "";
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter an inpainting prompt.");
        return;
    }

    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending base image + painted mask to Gemini Image Inpainting engine...");
    m_runInpaintBtn->setEnabled(false);

    m_paintCanvas->commitStroke();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    m_maskPath = dir + "/mask_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    if (!m_paintCanvas->getMask().save(m_maskPath, "PNG")) {
        m_statusLabel->setText("Cannot save selection mask.");
        m_runInpaintBtn->setEnabled(true);
        return;
    }

    Services::ImageRequest request;
    request.images << m_sourcePath;
    request.maskPath = m_maskPath;
    request.prompt = p;
    request.model = m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Mask Editor";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard](bool success, const QString& path, const QString& error) {
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_runInpaintBtn->setEnabled(true);
            guard->m_statusLabel->setText(success ? "Image edited: " + path : "Editing failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
                guard->m_maskPath.clear();
                guard->m_applied = true;
            }
        });
}

void ImageEditorModal::onApplyAndClose() {
    if (!m_taskId.isEmpty()) {
        m_statusLabel->setText("Wait for generation or cancel before applying.");
        return;
    }
    m_paintCanvas->commitStroke();

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);

    // Save mask if painted
    const QImage mask = getGeneratedMask();
    if (!mask.isNull()) {
        m_maskPath = dir + "/mask_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
        mask.save(m_maskPath, "PNG");
    }

    // Save composite if transformed or has raster edits
    const QImage composite = m_paintCanvas->renderComposite();
    if (!composite.isNull()) {
        m_outputPath = dir + "/composite_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
        composite.save(m_outputPath, "PNG");
        m_sourcePath = m_outputPath;
    }

    m_applied = true;
    accept();
}

QString ImageEditorModal::getPrompt() const {
    return m_promptEdit ? m_promptEdit->text().trimmed() : "";
}

QImage ImageEditorModal::getGeneratedMask() const {
    return m_paintCanvas ? m_paintCanvas->getMask() : QImage();
}

} // namespace UI
