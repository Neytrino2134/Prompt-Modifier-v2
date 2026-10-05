#pragma once

#include <string>
#include <vector>
#include <QImage>

namespace Services {

class ThumbnailCache {
public:
    ThumbnailCache();
    explicit ThumbnailCache(const std::string& cacheDirectory);

    bool getThumbnail(const std::string& sourcePath, int targetMaxDim, QImage& outImage);
    bool saveThumbnail(const std::string& sourcePath, int targetMaxDim, const QImage& image);

    std::string getCacheKey(const std::string& sourcePath, int targetMaxDim) const;
    std::string getCacheFilePath(const std::string& sourcePath, int targetMaxDim) const;

    void clearDiskCache();
    void cleanOldCache(int maxAgeDays = 7, qint64 maxTotalBytes = 100 * 1024 * 1024);

private:
    std::string m_cacheDir;
};

} // namespace Services
