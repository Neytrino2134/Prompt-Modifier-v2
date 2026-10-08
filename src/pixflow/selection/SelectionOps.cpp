#include "SelectionOps.h"
#include "../document/Document.h"
#include "../layers/BitmapLayer.h"
#include <QPainter>

namespace QuickCanvas {

std::shared_ptr<BitmapLayer> SelectionOps::extractToLayer(Document& doc) {
    auto activeLayer = doc.getLayerStack().getActiveLayer();
    const auto& selection = doc.getSelectionMask();
    if (!activeLayer || selection.isEmpty()) {
        return nullptr;
    }

    QRect bounds = selection.getBoundingRect();
    if (bounds.isEmpty()) return nullptr;

    // Render active layer into an image matching canvas
    QImage layerImg = activeLayer->renderToImage();
    if (layerImg.isNull()) return nullptr;

    // Ensure size matches
    QImage fullCanvas(doc.getSize(), QImage::Format_ARGB32_Premultiplied);
    fullCanvas.fill(Qt::transparent);
    {
        QPainter p(&fullCanvas);
        activeLayer->render(p);
    }

    // Extract pixels within selection mask
    QImage extracted(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    extracted.fill(Qt::transparent);

    const auto& maskImg = selection.getMaskImage();

    for (int y = 0; y < bounds.height(); ++y) {
        int srcY = bounds.y() + y;
        if (srcY >= fullCanvas.height()) break;

        const QRgb* srcLine = reinterpret_cast<const QRgb*>(fullCanvas.constScanLine(srcY));
        const uchar* maskLine = maskImg.constScanLine(srcY);
        QRgb* dstLine = reinterpret_cast<QRgb*>(extracted.scanLine(y));

        for (int x = 0; x < bounds.width(); ++x) {
            int srcX = bounds.x() + x;
            if (srcX >= fullCanvas.width()) break;

            int alphaMask = maskLine[srcX];
            if (alphaMask > 0) {
                QRgb p = srcLine[srcX];
                int finalAlpha = (qAlpha(p) * alphaMask) / 255;
                dstLine[x] = qRgba((qRed(p) * alphaMask) / 255,
                                   (qGreen(p) * alphaMask) / 255,
                                   (qBlue(p) * alphaMask) / 255,
                                   finalAlpha);
            }
        }
    }

    QString layerName = QString("%1 (Вырезано)").arg(activeLayer->getName());
    auto newLayer = std::make_shared<BitmapLayer>(layerName, extracted);
    newLayer->setPosition(bounds.topLeft());

    int currentIdx = doc.getLayerStack().getActiveIndex();
    doc.getLayerStack().insertLayer(currentIdx + 1, newLayer);

    return newLayer;
}

std::shared_ptr<BitmapLayer> SelectionOps::cutToLayer(Document& doc) {
    auto extracted = extractToLayer(doc);
    if (extracted) {
        deleteSelection(doc);
    }
    return extracted;
}

QImage SelectionOps::copyMergedSelection(const Document& doc) {
    const auto& selection = doc.getSelectionMask();
    if (selection.isEmpty()) {
        return copyMerged(doc);
    }

    QRect bounds = selection.getBoundingRect();
    if (bounds.isEmpty()) return QImage();

    QImage composite = doc.renderComposite();
    if (composite.isNull()) return QImage();

    QImage result(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);

    const auto& maskImg = selection.getMaskImage();

    for (int y = 0; y < bounds.height(); ++y) {
        int srcY = bounds.y() + y;
        if (srcY >= composite.height()) break;

        const QRgb* srcLine = reinterpret_cast<const QRgb*>(composite.constScanLine(srcY));
        const uchar* maskLine = maskImg.constScanLine(srcY);
        QRgb* dstLine = reinterpret_cast<QRgb*>(result.scanLine(y));

        for (int x = 0; x < bounds.width(); ++x) {
            int srcX = bounds.x() + x;
            if (srcX >= composite.width()) break;

            int alphaMask = maskLine[srcX];
            if (alphaMask > 0) {
                QRgb p = srcLine[srcX];
                int finalAlpha = (qAlpha(p) * alphaMask) / 255;
                dstLine[x] = qRgba((qRed(p) * alphaMask) / 255,
                                   (qGreen(p) * alphaMask) / 255,
                                   (qBlue(p) * alphaMask) / 255,
                                   finalAlpha);
            }
        }
    }

    return result;
}

QImage SelectionOps::copyMerged(const Document& doc) {
    return doc.renderComposite();
}

bool SelectionOps::deleteSelection(Document& doc) {
    auto activeLayer = doc.getLayerStack().getActiveLayer();
    const auto& selection = doc.getSelectionMask();
    if (!activeLayer || selection.isEmpty() || activeLayer->isPixelsLocked()) {
        return false;
    }

    if (activeLayer->getType() == LayerType::Bitmap) {
        auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
        if (bmp) {
            QImage& img = bmp->getImage();
            QPointF layerPos = bmp->getPosition();
            const auto& maskImg = selection.getMaskImage();

            for (int y = 0; y < img.height(); ++y) {
                int maskY = static_cast<int>(layerPos.y()) + y;
                if (maskY < 0 || maskY >= maskImg.height()) continue;

                const uchar* maskLine = maskImg.constScanLine(maskY);
                QRgb* imgLine = reinterpret_cast<QRgb*>(img.scanLine(y));

                for (int x = 0; x < img.width(); ++x) {
                    int maskX = static_cast<int>(layerPos.x()) + x;
                    if (maskX < 0 || maskX >= maskImg.width()) continue;

                    if (maskLine[maskX] > 127) {
                        imgLine[x] = qRgba(0, 0, 0, 0);
                    }
                }
            }
            doc.setModified(true);
            return true;
        }
    }

    return false;
}

bool SelectionOps::fillSelection(Document& doc, const QColor& color) {
    auto activeLayer = doc.getLayerStack().getActiveLayer();
    const auto& selection = doc.getSelectionMask();
    if (!activeLayer || selection.isEmpty() || activeLayer->isPixelsLocked()) {
        return false;
    }

    if (activeLayer->getType() == LayerType::Bitmap) {
        auto bmp = std::dynamic_pointer_cast<BitmapLayer>(activeLayer);
        if (bmp) {
            QImage& img = bmp->getImage();
            QPointF layerPos = bmp->getPosition();
            const auto& maskImg = selection.getMaskImage();
            QRgb fillRgb = color.rgba();

            for (int y = 0; y < img.height(); ++y) {
                int maskY = static_cast<int>(layerPos.y()) + y;
                if (maskY < 0 || maskY >= maskImg.height()) continue;

                const uchar* maskLine = maskImg.constScanLine(maskY);
                QRgb* imgLine = reinterpret_cast<QRgb*>(img.scanLine(y));

                for (int x = 0; x < img.width(); ++x) {
                    int maskX = static_cast<int>(layerPos.x()) + x;
                    if (maskX < 0 || maskX >= maskImg.width()) continue;

                    if (maskLine[maskX] > 127) {
                        imgLine[x] = fillRgb;
                    }
                }
            }
            doc.setModified(true);
            return true;
        }
    }

    return false;
}

} // namespace QuickCanvas
