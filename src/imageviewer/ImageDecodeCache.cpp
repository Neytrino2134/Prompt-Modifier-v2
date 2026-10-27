#include "ImageDecodeCache.h"
#include <QFileInfo>
#include <QImageReader>

namespace ImageViewerApp {
ImageDecodeCache::ImageDecodeCache(QObject* parent):QObject(parent) {
    m_images.setMaxThreadCount(2);
    m_thumbnails.setMaxThreadCount(2);
}

ImageDecodeCache::~ImageDecodeCache() {
    // Workers post results back to this object; none may outlive it.
    m_images.clear();m_thumbnails.clear();
    m_images.waitForDone();m_thumbnails.waitForDone();
}

QImage ImageDecodeCache::cached(const QString& path) const {
    const auto entry=m_cache.constFind(path);
    if(entry==m_cache.cend()||entry->modified!=QFileInfo(path).lastModified())return {};
    return entry->image;
}

void ImageDecodeCache::request(const QString& path) {
    if(path.isEmpty()||m_pending.contains(path)||!cached(path).isNull())return;
    m_pending.insert(path);
    m_images.start([this,path] {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QDateTime modified=QFileInfo(path).lastModified();
        QImage image=reader.read();
        const QString error=image.isNull()?reader.errorString():QString();
        QMetaObject::invokeMethod(this,[this,path,image,error,modified] {
            m_pending.remove(path);
            if(!image.isNull())m_cache.insert(path,{image,modified});
            emit imageReady(path,image,error);
        },Qt::QueuedConnection);
    });
}

void ImageDecodeCache::requestThumbnail(const QString& path,int size) {
    if(path.isEmpty()||m_thumbnailPending.contains(path))return;
    m_thumbnailPending.insert(path);
    m_thumbnails.start([this,path,size] {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        // Let JPEG/WebP decoders downscale while reading instead of decoding full size.
        const QSize source=reader.size();
        if(source.isValid()&&(source.width()>size||source.height()>size))
            reader.setScaledSize(source.scaled(size,size,Qt::KeepAspectRatio));
        QImage image=reader.read();
        if(!image.isNull()&&(image.width()>size||image.height()>size))
            image=image.scaled(size,size,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        QMetaObject::invokeMethod(this,[this,path,image] {
            m_thumbnailPending.remove(path);
            emit thumbnailReady(path,image);
        },Qt::QueuedConnection);
    });
}

void ImageDecodeCache::retain(const QStringList& paths) {
    const QSet<QString> keep(paths.cbegin(),paths.cend());
    m_cache.removeIf([&keep](const auto& item){return !keep.contains(item.key());});
}

void ImageDecodeCache::forget(const QString& path) {
    m_cache.remove(path);
}
}
