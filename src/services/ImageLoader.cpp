#include "debug/IdleCpuProfiler.h"
#include "ImageLoader.h"
#include <QImageReader>
#include <QFileInfo>
#include <iostream>
#include <QElapsedTimer>

namespace Services {

class ImageDecodeTask : public QRunnable {
  public:
    ImageDecodeTask(Canvas::EntityId entityId, const std::string &filePath, bool preferThumbnailFirst,
                    ThumbnailCache *cache, std::function<void(DecodedImageResult)> callback,
                    std::string resultKey = {}, int maxDimension = 0, bool autoTransform = true)
        : m_entityId(entityId), m_filePath(filePath), m_preferThumbnailFirst(preferThumbnailFirst),
          m_cache(cache), m_callback(callback), m_resultKey(std::move(resultKey)),
          m_maxDimension(maxDimension), m_autoTransform(autoTransform) {
        setAutoDelete(true);
    }

    void run() override {
        DecodedImageResult result;
        result.entityId = m_entityId;
        result.key = m_resultKey.empty() ? m_filePath : m_resultKey;
        QElapsedTimer timing;
        timing.start();

        QImage img;
        bool loaded = false;

        // 1. Try disk thumbnail cache if preferred
        if (m_preferThumbnailFirst && m_cache) {
            if (m_cache->getThumbnail(m_filePath, 512, img)) {
                loaded = true;
                result.isThumbnail = true;
            }
        }

        // 2. Load from original file if not cached
        if (!loaded) {
            QImageReader reader(QString::fromStdString(m_filePath));
            reader.setAutoTransform(m_autoTransform);
            const auto originalSize = reader.size();
            if (m_maxDimension > 0 && originalSize.isValid() &&
                std::max(originalSize.width(), originalSize.height()) > m_maxDimension)
                reader.setScaledSize(
                    originalSize.scaled(m_maxDimension, m_maxDimension, Qt::KeepAspectRatio));
            img = reader.read();
            if (m_maxDimension > 0 && !img.isNull() && std::max(img.width(), img.height()) > m_maxDimension)
                img =
                    img.scaled(m_maxDimension, m_maxDimension, Qt::KeepAspectRatio, Qt::SmoothTransformation);

            if (!img.isNull()) {
                loaded = true;
                result.isThumbnail = m_maxDimension > 0;

                // Save thumbnail to cache in background for future instant launches
                if (m_cache && m_maxDimension == 0 && (img.width() > 512 || img.height() > 512)) {
                    QImage thumb = img.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    m_cache->saveThumbnail(m_filePath, 512, thumb);
                }
            }
        }
        result.decodeMs = timing.nsecsElapsed() / 1000000.;

        if (loaded && !img.isNull()) {
            timing.restart();
            QImage rgbaImg = img.convertToFormat(QImage::Format_RGBA8888);
            result.convertMs = timing.nsecsElapsed() / 1000000.;
            timing.restart();
            result.width = rgbaImg.width();
            result.height = rgbaImg.height();
            result.rgbaPixels.resize(rgbaImg.sizeInBytes());
            memcpy(result.rgbaPixels.data(), rgbaImg.constBits(), rgbaImg.sizeInBytes());
            result.copyMs = timing.nsecsElapsed() / 1000000.;
            result.success = true;
        } else {
            result.success = false;
        }

        m_callback(std::move(result));
    }

  private:
    Canvas::EntityId m_entityId;
    std::string m_filePath;
    bool m_preferThumbnailFirst;
    ThumbnailCache *m_cache;
    std::function<void(DecodedImageResult)> m_callback;
    std::string m_resultKey;
    int m_maxDimension;
    bool m_autoTransform;
};

ImageLoader::ImageLoader() {
    m_thumbnailCache.cleanOldCache();
    // Decoders can hold temporary original buffers even for scaled PNG requests.
    // Four concurrent jobs avoid multiplying those buffers across all CPU cores.
    int maxThreads = std::clamp(QThread::idealThreadCount() - 1, 1, 4);
    m_threadPool.setMaxThreadCount(maxThreads);
}

void ImageLoader::queuePreview(const std::string &path, const std::string &key, int maxDimension,
                               bool autoTransform) {
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        if (m_failedPreviews.contains(key) || !m_previewPending.insert(key).second)
            return;
    }
    ++m_pendingLoads;
    m_threadPool.start(new ImageDecodeTask(
                           0, path, false, nullptr,
                           [this](DecodedImageResult result) {
                               enqueueResult(std::move(result));
                               --m_pendingLoads;
                           },
                           key, maxDimension, autoTransform),
                       maxDimension >= 512 ? 1 : 0);
}
bool ImageLoader::previewPending(const std::string &key) {
    std::lock_guard<std::mutex> lock(m_queueMutex);
    return m_previewPending.contains(key);
}
bool ImageLoader::hasReadyImages() {
    std::lock_guard<std::mutex> lock(m_queueMutex);
    return !m_readyQueue.empty();
}

ImageLoader::~ImageLoader() {
    m_threadPool.clear();
    // Workers capture this and the thumbnail cache: both must outlive every decode.
    m_threadPool.waitForDone();
}

void ImageLoader::queueLoad(Canvas::EntityId entityId, const std::string &filePath,
                            bool preferThumbnailFirst) {
    m_pendingLoads++;
    auto task = new ImageDecodeTask(entityId, filePath, preferThumbnailFirst, &m_thumbnailCache,
                                    [this](DecodedImageResult res) {
                                        enqueueResult(std::move(res));
                                        m_pendingLoads--;
                                    });
    m_threadPool.start(task);
}

void ImageLoader::queueInlineData(Canvas::EntityId entityId, const std::string &key,
                                  const std::vector<uint8_t> &rawData, int width, int height) {
    DecodedImageResult res;
    res.entityId = entityId;
    res.key = key;
    res.width = width;
    res.height = height;
    res.rgbaPixels = rawData;
    res.isThumbnail = false;
    res.success = true;
    enqueueResult(std::move(res));
}

void ImageLoader::enqueueResult(DecodedImageResult result) {
    std::function<void()> ready;
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        const bool wasEmpty = m_readyQueue.empty();
        m_readyQueue.push_back(std::move(result));
        if (wasEmpty)
            ready = m_readyCallback;
    }
    if (ready)
        ready();
}

void ImageLoader::setReadyCallback(std::function<void()> callback) {
    std::lock_guard<std::mutex> lock(m_queueMutex);
    m_readyCallback = std::move(callback);
}

int ImageLoader::processReadyImages(Rendering::TextureManager *textureManager, Canvas::CanvasScene *scene) {
    PM_CPU_SCOPE("ImageLoader::processReadyImages");
    if (!textureManager)
        return 0;

    std::vector<DecodedImageResult> batch;
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        if (m_readyQueue.empty())
            return 0;
        // Drain a bounded upload batch; another event-driven frame handles the rest.
        const auto count = std::min(size_t(4), m_readyQueue.size());
        batch.reserve(count);
        for (size_t i = 0; i < count; ++i)
            batch.push_back(std::move(m_readyQueue[i]));
        m_readyQueue.erase(m_readyQueue.begin(), m_readyQueue.begin() + count);
    }

    int processedCount = 0;
    for (auto &item : batch) {
        {
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_previewPending.erase(item.key);
            if (!item.success)
                m_failedPreviews.insert(item.key);
        }
        Debug::IdleCpu::add("worker_decode_us", quint64(item.decodeMs * 1000));
        Debug::IdleCpu::add("worker_convert_us", quint64(item.convertMs * 1000));
        Debug::IdleCpu::add("worker_copy_us", quint64(item.copyMs * 1000));
        if (item.success && !item.rgbaPixels.empty()) {
            textureManager->createTextureRGBA(item.key, item.rgbaPixels.data(), item.width, item.height,
                                              item.isThumbnail);

            if (scene && item.entityId != 0) {
                auto entity = scene->getEntity(item.entityId);
                if (entity && entity->getType() == Canvas::EntityType::Image) {
                    auto imgEntity = std::static_pointer_cast<Canvas::ImageEntity>(entity);
                    imgEntity->setTextureKey(item.key);
                    imgEntity->setTextureState(item.isThumbnail ? Canvas::TextureLoadState::ThumbnailReady
                                                                : Canvas::TextureLoadState::FullResReady);

                    // Update entity dimensions if it had default size
                    if (imgEntity->getOriginalWidth() <= 0 && item.width > 0) {
                        imgEntity->setOriginalDimensions(item.width, item.height);
                        Canvas::Rect b = imgEntity->getBounds();
                        float targetWidth = b.width;
                        float targetHeight = targetWidth / imgEntity->getAspectRatio();
                        scene->updateEntityBounds(item.entityId,
                                                  Canvas::Rect{b.x, b.y, targetWidth, targetHeight});
                    }
                }
            }
            processedCount++;
        }
    }

    return processedCount;
}

size_t ImageLoader::getPendingCount() const { return m_pendingLoads.load(); }

} // namespace Services
