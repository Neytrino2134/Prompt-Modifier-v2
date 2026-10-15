#include "ImageInputService.h"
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
            int left = std::clamp(int(std::floor(bounds.left() * source.width())), 0, source.width() - 1);
            int top = std::clamp(int(std::floor(bounds.top() * source.height())), 0, source.height() - 1);
            int right =
                std::clamp(int(std::floor(bounds.right() * source.width())), left + 1, source.width());
            int bottom =
                std::clamp(int(std::floor(bounds.bottom() * source.height())), top + 1, source.height());
            if (mode == 3 && config.isBorderThicknessEnabled()) {
                bool ok = false;
                const auto raw =
                    QString::fromStdString(config.getImageInputSetting("grid_border_width", "2")).toInt(&ok);
                const int border = ok ? std::clamp(raw, 0, 200) : 2;
                const bool all = config.getImageInputSetting("grid_border_mode", "inner") == "all";
                if (all || bounds.left() > config.getCropX() + 1e-6)
                    left += border / 2;
                if (all || bounds.top() > config.getCropY() + 1e-6)
                    top += border / 2;
                if (all || bounds.right() < config.getCropX() + config.getCropW() - 1e-6)
                    right -= (border + 1) / 2;
                if (all || bounds.bottom() < config.getCropY() + config.getCropH() - 1e-6)
                    bottom -= (border + 1) / 2;
                if (right <= left || bottom <= top)
                    return fail("Grid border removes an entire cell; reduce its width.");
            }
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            if (!source.copy(left, top, right - left, bottom - top).save(&buffer, "PNG"))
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
