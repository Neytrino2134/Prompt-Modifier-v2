#include "BlurPixelateTool.h"
#include "../document/Document.h"
#include "../layers/BitmapLayer.h"
#include "../commands/CanvasCommands.h"
#include <algorithm>

namespace QuickCanvas {

BlurPixelateTool::BlurPixelateTool(CensorMode mode) : m_mode(mode) {}

void BlurPixelateTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;
    m_isSelecting = true;
    m_startPos = docPos;
    m_currentPos = docPos;
}

void BlurPixelateTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(event);
    if (!doc || !m_isSelecting) return;
    m_currentPos = docPos;
    emit doc->contentChanged();
}

void BlurPixelateTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(docPos);
    if (!doc || !m_isSelecting || event->button() != Qt::LeftButton) return;
    m_isSelecting = false;

    auto activeLayer = doc->getLayerStack().getActiveLayer();
    if (!activeLayer || activeLayer->getType() != LayerType::Bitmap || activeLayer->isPixelsLocked()) {
        return;
    }

    auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
    if (!bmp) return;

    QRect targetRect = QRectF(m_startPos, m_currentPos).normalized().toRect();
    QRect localRect = targetRect.translated(-bmp->getPosition().toPoint()).intersected(bmp->getImage().rect());

    if (localRect.width() < 3 || localRect.height() < 3) return;

    QImage initialImage = bmp->getImage().copy();

    if (m_mode == CensorMode::Blur) {
        applyBlur(bmp->getImage(), localRect, 8);
    } else {
        applyPixelate(bmp->getImage(), localRect, 10);
    }

    doc->getUndoStack().push(new BitmapEditCommand(bmp, initialImage, bmp->getImage(), getLocalizedName()));
    doc->setModified(true);
    emit doc->contentChanged();
}

void BlurPixelateTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    if (!m_isSelecting) return;

    QRectF r = QRectF(m_startPos, m_currentPos).normalized();
    painter.save();
    painter.setPen(QPen(QColor(255, 165, 0), 1.0 / zoom, Qt::DashLine));
    painter.setBrush(QColor(255, 165, 0, 40));
    painter.drawRect(r);
    painter.restore();
}

void BlurPixelateTool::applyBlur(QImage& img, const QRect& rect, int radius) {
    if (rect.isEmpty() || radius <= 0) return;

    QRect r = rect.intersected(img.rect());
    QImage copy = img.copy(r);
    int w = copy.width();
    int h = copy.height();

    // Horizontal box blur
    QImage temp(copy.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        const QRgb* src = reinterpret_cast<const QRgb*>(copy.constScanLine(y));
        QRgb* dst = reinterpret_cast<QRgb*>(temp.scanLine(y));
        for (int x = 0; x < w; ++x) {
            int sumR = 0, sumG = 0, sumB = 0, sumA = 0, count = 0;
            for (int k = -radius; k <= radius; ++k) {
                int nx = std::clamp(x + k, 0, w - 1);
                QRgb p = src[nx];
                sumR += qRed(p); sumG += qGreen(p); sumB += qBlue(p); sumA += qAlpha(p);
                count++;
            }
            dst[x] = qRgba(sumR / count, sumG / count, sumB / count, sumA / count);
        }
    }

    // Vertical pass back to img
    for (int y = 0; y < h; ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(img.scanLine(r.top() + y));
        for (int x = 0; x < w; ++x) {
            int sumR = 0, sumG = 0, sumB = 0, sumA = 0, count = 0;
            for (int k = -radius; k <= radius; ++k) {
                int ny = std::clamp(y + k, 0, h - 1);
                QRgb p = *reinterpret_cast<const QRgb*>(temp.constScanLine(ny) + x * 4);
                sumR += qRed(p); sumG += qGreen(p); sumB += qBlue(p); sumA += qAlpha(p);
                count++;
            }
            dst[r.left() + x] = qRgba(sumR / count, sumG / count, sumB / count, sumA / count);
        }
    }
}

void BlurPixelateTool::applyPixelate(QImage& img, const QRect& rect, int blockSize) {
    if (rect.isEmpty() || blockSize <= 1) return;

    QRect r = rect.intersected(img.rect());

    for (int by = r.top(); by < r.bottom(); by += blockSize) {
        for (int bx = r.left(); bx < r.right(); bx += blockSize) {
            QRect block(bx, by, blockSize, blockSize);
            block = block.intersected(r);

            // Compute average color in block
            int sumR = 0, sumG = 0, sumB = 0, sumA = 0, count = 0;
            for (int y = block.top(); y <= block.bottom(); ++y) {
                const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
                for (int x = block.left(); x <= block.right(); ++x) {
                    QRgb p = line[x];
                    sumR += qRed(p); sumG += qGreen(p); sumB += qBlue(p); sumA += qAlpha(p);
                    count++;
                }
            }

            if (count > 0) {
                QRgb avg = qRgba(sumR / count, sumG / count, sumB / count, sumA / count);
                for (int y = block.top(); y <= block.bottom(); ++y) {
                    QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
                    for (int x = block.left(); x <= block.right(); ++x) {
                        line[x] = avg;
                    }
                }
            }
        }
    }
}

} // namespace QuickCanvas
