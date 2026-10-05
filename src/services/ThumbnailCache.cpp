#include "ThumbnailCache.h"
#include <QDir>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QDateTime>
#include <QFile>

namespace Services {

ThumbnailCache::ThumbnailCache() {
    QString defaultPath = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/PromptModifier2/thumbnails";
    QDir().mkpath(defaultPath);
    m_cacheDir = defaultPath.toStdString();
}

ThumbnailCache::ThumbnailCache(const std::string& cacheDirectory)
    : m_cacheDir(cacheDirectory) {
    QDir().mkpath(QString::fromStdString(m_cacheDir));
}

std::string ThumbnailCache::getCacheKey(const std::string& sourcePath, int targetMaxDim) const {
    QFileInfo fi(QString::fromStdString(sourcePath));
    if (!fi.exists()) {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        hash.addData(sourcePath.data(), static_cast<qsizetype>(sourcePath.size()));
        return (hash.result().toHex() + "_" + QString::number(targetMaxDim)).toStdString();
    }

    QString rawKey = fi.absoluteFilePath() + "_" + QString::number(fi.size()) + "_" + QString::number(fi.lastModified().toMSecsSinceEpoch()) + "_" + QString::number(targetMaxDim);
    QByteArray hashBytes = QCryptographicHash::hash(rawKey.toUtf8(), QCryptographicHash::Sha256);
    return hashBytes.toHex().toStdString();
}

std::string ThumbnailCache::getCacheFilePath(const std::string& sourcePath, int targetMaxDim) const {
    std::string key = getCacheKey(sourcePath, targetMaxDim);
    return m_cacheDir + "/" + key + ".png";
}

bool ThumbnailCache::getThumbnail(const std::string& sourcePath, int targetMaxDim, QImage& outImage) {
    std::string cacheFile = getCacheFilePath(sourcePath, targetMaxDim);
    if (QFile::exists(QString::fromStdString(cacheFile))) {
        if (outImage.load(QString::fromStdString(cacheFile))) {
            return true;
        }
    }
    return false;
}

bool ThumbnailCache::saveThumbnail(const std::string& sourcePath, int targetMaxDim, const QImage& image) {
    if (image.isNull()) return false;
    std::string cacheFile = getCacheFilePath(sourcePath, targetMaxDim);
    return image.save(QString::fromStdString(cacheFile), "PNG", 90);
}

void ThumbnailCache::clearDiskCache() {
    QDir dir(QString::fromStdString(m_cacheDir));
    dir.removeRecursively();
    dir.mkpath(".");
}

void ThumbnailCache::cleanOldCache(int maxAgeDays, qint64 maxTotalBytes) {
    QDir dir(QString::fromStdString(m_cacheDir));
    QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Time); // newest first
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-maxAgeDays);

    qint64 totalBytes = 0;
    for (const auto& fi : files) {
        if (fi.lastModified() < cutoff || totalBytes > maxTotalBytes) {
            QFile::remove(fi.absoluteFilePath());
        } else {
            totalBytes += fi.size();
        }
    }
}

} // namespace Services
