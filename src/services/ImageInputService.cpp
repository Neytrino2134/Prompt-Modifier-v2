#include "ImageInputService.h"
#include "canvas/ImageInputSliceGeometry.h"
#include "../core/assets/AssetStore.h"
#include <QImage>
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <cmath>
#include <algorithm>

namespace Services {
ImageInputResult ImageInputService::prepare(const Canvas::NodeEntity &node, const QString &assetRoot) {
    ImageInputResult result;
    AssetStore assets(assetRoot);
    int sequence = 1;
    auto fail = [&](const QString &error) {
        result.frames.clear();
        result.error = error;
        return result;
    };
    const bool batch = node.getImageInputMode() == 4;
    const bool collection = batch || node.getImageInputMode() == 0 || node.getImageInputMode() == 1;
    auto files = collection ? node.getBatchFiles() : std::vector<std::string>{node.getImagePathA()};
    if (files.empty() && !node.getImagePathA().empty())
        files.push_back(node.getImagePathA());
    if (files.empty())
        return fail("No input images selected.");
    // One frozen settings copy per run, not one copy of the entire batch per source.
    auto config = node;
    for (size_t fileIndex = 0; fileIndex < files.size(); ++fileIndex) {
        const auto path = QString::fromStdString(files[fileIndex]);
        QImageReader reader(path);
        // Resolve references without allocating original pixel buffers. Consumers validate the
        // full stream when they actually decode it; routing validates the image header here.
        if (!reader.canRead() || !reader.size().isValid())
            return fail("Cannot decode input image: " + path);
        config.setSelectedBatchIndex(int(fileIndex));
        const int mode = batch ? (node.getBatchSubMode() == 0 ? 1 : 3) : node.getImageInputMode();
        if (mode == 0) {
            result.frames.push_back({sequence++, path});
            continue;
        }
        std::vector<std::pair<QRectF, QString>> rectangles;
        if (mode == 1)
            rectangles.push_back(
                {QRectF(config.getCropX(), config.getCropY(), config.getCropW(), config.getCropH()), "crop"});
        else if (mode == 2)
            rectangles = config.computeFrameSliceRects();
        else if (mode == 3)
            rectangles = config.computeGridSliceRects();
        else
            return fail("Unsupported input image mode.");
        const bool includeSource = mode >= 1 && node.isIncludeOriginal();
        const auto outputsForSource = int(rectangles.size()) + (includeSource ? 1 : 0);
        if (rectangles.size() > 1024 || result.frames.size() + outputsForSource > 4096)
            return fail("Image transform exceeds the 4096-output safety limit.");
        if (includeSource)
            result.frames.push_back({sequence++, path});
        QImage source;
        for (const auto &[rect, label] : rectangles) {
            Q_UNUSED(label);
            if (!std::isfinite(rect.x()) || !std::isfinite(rect.y()) || !std::isfinite(rect.width()) ||
                !std::isfinite(rect.height()) || rect.width() <= 0 || rect.height() <= 0)
                return fail("Input crop/frame rectangle is invalid.");
            const auto bounds = rect.intersected(QRectF(0, 0, 1, 1));
            if (bounds.isEmpty())
                return fail("Input crop/frame is outside the image.");
            // Batch crop defaults cover the whole original. Preserve its file identity and
            // encoded bytes rather than generating an identical PNG for every connection/run.
            if (mode == 1 && bounds == QRectF(0, 0, 1, 1)) {
                result.frames.push_back({sequence++, path});
                continue;
            }
            if (source.isNull()) {
                source = reader.read();
                ++result.decodedSources;
                if (source.isNull())
                    return fail("Cannot decode input image: " + path);
            }
            const auto pixels=mode==3?Canvas::gridSlicePixels(config,bounds,source.size()):
                Canvas::imageSlicePixels(bounds,source.size());
            if(pixels.isEmpty())return fail("Gutter removes an entire cell; reduce its width.");
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            if (!source.copy(pixels).save(&buffer, "PNG"))
                return fail("Cannot encode input image slice.");
            AssetRef asset;
            QString error;
            if (!assets.writeImage(bytes, &asset, &error))
                return fail(error);
            result.frames.push_back({sequence++, asset.path});
        }
    }
    if (result.frames.isEmpty())
        return fail("No input frames available.");
    return result;
}
} // namespace Services
