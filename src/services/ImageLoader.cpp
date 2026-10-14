#include "debug/IdleCpuProfiler.h"
#include "ImageLoader.h"
#include <QImageReader>
#include <QFileInfo>
#include <iostream>

namespace Services {

class ImageDecodeTask : public QRunnable {
public:
    ImageDecodeTask(
        Canvas::EntityId entityId,
        const std::string& filePath,
        bool preferThumbnailFirst,
        ThumbnailCache* cache,
        std::function<void(DecodedImageResult)> callback
    ) : m_entityId(entityId),
        m_filePath(filePath),
        m_preferThumbnailFirst(preferThumbnailFirst),
        m_cache(cache),
        m_callback(callback) {
        setAutoDelete(true);
    }

    void run() override {
        DecodedImageResult result;
        result.entityId = m_entityId;
        result.key = m_filePath;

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
            reader.setAutoTransform(true);
            img = reader.read();

            if (!img.isNull()) {
                loaded = true;
                result.isThumbnail = false;

                // Save thumbnail to cache in background for future instant launches
                if (m_cache && (img.width() > 512 || img.height() > 512)) {
                    QImage thumb = img.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    m_cache->saveThumbnail(m_filePath, 512, thumb);
                }
            }
        }

        if (loaded && !img.isNull()) {
            QImage rgbaImg = img.convertToFormat(QImage::Format_RGBA8888);
            result.width = rgbaImg.width();
            result.height = rgbaImg.height();
            result.rgbaPixels.resize(rgbaImg.sizeInBytes());
            memcpy(result.rgbaPixels.data(), rgbaImg.constBits(), rgbaImg.sizeInBytes());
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
    ThumbnailCache* m_cache;
    std::function<void(DecodedImageResult)> m_callback;
};

ImageLoader::ImageLoader() {
    m_thumbnailCache.cleanOldCache();
    int maxThreads = std::max(2, QThread::idealThreadCount() - 1);
    m_threadPool.setMaxThreadCount(maxThreads);
}

ImageLoader::~ImageLoader() {
    m_threadPool.clear();
    // Workers capture this and the thumbnail cache: both must outlive every decode.
    m_threadPool.waitForDone();
}

void ImageLoader::queueLoad(Canvas::EntityId entityId, const std::string& filePath, bool preferThumbnailFirst) {
    m_pendingLoads++;
    auto task = new ImageDecodeTask(
        entityId,
        filePath,
        preferThumbnailFirst,
        &m_thumbnailCache,
        [this](DecodedImageResult res) {
            enqueueResult(std::move(res));
            m_pendingLoads--;
        }
    );
    m_threadPool.start(task);
}

void ImageLoader::queueInlineData(Canvas::EntityId entityId, const std::string& key, const std::vector<uint8_t>& rawData, int width, int height) {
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
        const bool wasEmpty=m_readyQueue.empty();
        m_readyQueue.push_back(std::move(result));
        if(wasEmpty)ready=m_readyCallback;
    }
    if(ready)ready();
}

void ImageLoader::setReadyCallback(std::function<void()> callback) {
    std::lock_guard<std::mutex> lock(m_queueMutex);
    m_readyCallback=std::move(callback);
}

int ImageLoader::processReadyImages(Rendering::TextureManager* textureManager, Canvas::CanvasScene* scene) {
    PM_CPU_SCOPE("ImageLoader::processReadyImages");
    if (!textureManager) return 0;

    std::vector<DecodedImageResult> batch;
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        if (m_readyQueue.empty()) return 0;
        batch.swap(m_readyQueue);
    }

    int processedCount = 0;
    for (auto& item : batch) {
        if (item.success && !item.rgbaPixels.empty()) {
            textureManager->createTextureRGBA(
                item.key,
                item.rgbaPixels.data(),
                item.width,
                item.height,
                item.isThumbnail
            );

            if (scene && item.entityId != 0) {
                auto entity = scene->getEntity(item.entityId);
                if (entity && entity->getType() == Canvas::EntityType::Image) {
                    auto imgEntity = std::static_pointer_cast<Canvas::ImageEntity>(entity);
                    imgEntity->setTextureKey(item.key);
                    imgEntity->setTextureState(item.isThumbnail ? Canvas::TextureLoadState::ThumbnailReady : Canvas::TextureLoadState::FullResReady);
                    
                    // Update entity dimensions if it had default size
                    if (imgEntity->getOriginalWidth() <= 0 && item.width > 0) {
                        imgEntity->setOriginalDimensions(item.width, item.height);
                        Canvas::Rect b = imgEntity->getBounds();
                        float targetWidth = b.width;
                        float targetHeight = targetWidth / imgEntity->getAspectRatio();
                        scene->updateEntityBounds(item.entityId, Canvas::Rect{b.x, b.y, targetWidth, targetHeight});
                    }
                }
            }
            processedCount++;
        }
    }

    return processedCount;
}

size_t ImageLoader::getPendingCount() const {
    return m_pendingLoads.load();
}

} // namespace Services
