#include "MaskPaintCanvasSupport.h"

namespace UI {

void MaskPaintCanvas::notifyHistory() {
    emit historyChanged(canUndo(), canRedo());
}

void MaskPaintCanvas::clearMask() {
    finishGesture();
    if (m_maskImage.isNull())
        return;
    rememberSnapshot();
    m_maskImage.fill(Qt::transparent);
    notifyHistory();
    update();
}

void MaskPaintCanvas::clearRasterEdits() {
    finishGesture();
    if (m_rasterEdits.isNull())
        return;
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

void MaskPaintCanvas::applySnapshot(const Snapshot &s) {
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
        if (m_undo.size() > 1)
            m_undo.removeFirst();
        else if (!m_redo.isEmpty())
            m_redo.removeFirst();
        else
            break;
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
    if (m_undo.isEmpty())
        return;
    m_redo.push_back(takeSnapshot());
    applySnapshot(m_undo.takeLast());
    notifyHistory();
}

void MaskPaintCanvas::redo() {
    finishGesture();
    if (m_redo.isEmpty())
        return;
    m_undo.push_back(takeSnapshot());
    applySnapshot(m_redo.takeLast());
    notifyHistory();
}

void MaskPaintCanvas::setMask(const QImage &mask) {
    if (mask.isNull() || m_sourceImage.isNull() || mask.size() != m_sourceImage.size())
        return;
    finishGesture(true);
    m_maskImage = QImage(mask.size(), QImage::Format_ARGB32_Premultiplied);
    const auto rgb = mask.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < rgb.height(); ++y) {
        const auto *source = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        auto *target = reinterpret_cast<QRgb *>(m_maskImage.scanLine(y));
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

void MaskPaintCanvas::setRasterEdits(const QImage &edits) {
    if (edits.isNull() || m_sourceImage.isNull())
        return;
    finishGesture(true);
    m_rasterEdits = edits.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    update();
}

QImage MaskPaintCanvas::getMask() const {
    if (m_maskImage.isNull())
        return {};
    QImage mask(m_maskImage.size(), QImage::Format_RGB32);
    for (int y = 0; y < mask.height(); ++y) {
        const auto *source = reinterpret_cast<const QRgb *>(m_maskImage.constScanLine(y));
        auto *row = reinterpret_cast<QRgb *>(mask.scanLine(y));
        for (int x = 0; x < mask.width(); ++x) {
            const int a = qAlpha(source[x]);
            row[x] = qRgb(a, a, a);
        }
    }
    return mask;
}

} // namespace UI
