#pragma once

#include "ThumbnailCache.h"
#include "../rendering/TextureManager.h"
#include "../canvas/CanvasScene.h"
#include <QThreadPool>
#include <QRunnable>
#include <string>
#include <vector>
#include <mutex>
#include <memory>
#include <unordered_set>

namespace Services {

struct DecodedImageResult {
    Canvas::EntityId entityId = 0;
    std::string key;
    std::vector<uint8_t> rgbaPixels;
    int width = 0;
    int height = 0;
    bool isThumbnail = false;
    bool success = false;
    double decodeMs = 0, convertMs = 0, copyMs = 0;
};

class ImageLoader {
  public:
    ImageLoader();
    ~ImageLoader();

    void queueLoad(Canvas::EntityId entityId, const std::string &filePath, bool preferThumbnailFirst = true);
    void queuePreview(const std::string &filePath, const std::string &key, int maxDimension,
                      bool autoTransform);
    bool previewPending(const std::string &key);
    bool hasReadyImages();
    void queueInlineData(Canvas::EntityId entityId, const std::string &key,
                         const std::vector<uint8_t> &rawData, int width, int height);

    // Called on the main/render thread to upload ready images to D3D11 TextureManager
    int processReadyImages(Rendering::TextureManager *textureManager, Canvas::CanvasScene *scene);

    size_t getPendingCount() const;
    void setReadyCallback(std::function<void()> callback);
    ThumbnailCache &getThumbnailCache() { return m_thumbnailCache; }

  private:
    void enqueueResult(DecodedImageResult result);

    QThreadPool m_threadPool;
    ThumbnailCache m_thumbnailCache;

    std::vector<DecodedImageResult> m_readyQueue;
    std::mutex m_queueMutex;
    std::function<void()> m_readyCallback;
    std::unordered_set<std::string> m_previewPending;
    std::unordered_set<std::string> m_failedPreviews;
    std::atomic<size_t> m_pendingLoads{0};
};

} // namespace Services
