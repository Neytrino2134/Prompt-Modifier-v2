#include "PreviewImageCache.h"
#include "debug/IdleCpuProfiler.h"
#include <QFileInfo>
#include <QDateTime>
#include <QImageReader>
#include <algorithm>

namespace Services {
PreviewImageCache& PreviewImageCache::instance() {static PreviewImageCache cache;return cache;}
QImage PreviewImageCache::requestPreview(const QString& path, int maxDimension, quint64 nodeId, bool panel) {
    if (path.isEmpty()) return {};
    const QFileInfo file(path);
    if (!file.isFile()) return {};
    int bucket = 64;
    while (bucket < std::clamp(maxDimension, 64, 1024)) bucket *= 2;
    const QString key = "async|" + file.absoluteFilePath() + "|" + QString::number(file.size()) + "|" +
                        QString::number(file.lastModified().toMSecsSinceEpoch()) + "|" + QString::number(bucket);
    if (const auto* image = m_images.object(key)) return *image;
    const auto subscribe = [nodeId, panel](PreviewConsumers& consumer) {
        consumer.panel |= panel;
        if (!panel) consumer.nodes.insert(nodeId);
    };
    if (auto pending = m_pending.find(key); pending != m_pending.end()) {
        subscribe(pending.value());
        return {};
    }
    if (m_failed.contains(key)) return {};
    if (m_pending.size() >= 32) {
        subscribe(m_deferred);
        return {};
    }
    subscribe(m_pending[key]);
    m_previewPool.start([this, key, path = file.absoluteFilePath(), bucket] {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const auto size = reader.size();
        QImage image;
        if (size.isValid() && qint64(size.width()) * size.height() <= 256000000) {
            if (std::max(size.width(), size.height()) > bucket)
                reader.setScaledSize(size.scaled(bucket, bucket, Qt::KeepAspectRatio));
            image = reader.read();
            if (std::max(image.width(), image.height()) > bucket)
                image = image.scaled(bucket, bucket, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        QMetaObject::invokeMethod(this, [this, key, image = std::move(image)] {
            auto consumers = m_pending.take(key);
            if (image.isNull()) m_failed.insert(key, new bool(true));
            else m_images.insert(key, new QImage(image), std::max(1, int((image.sizeInBytes() + 1023) / 1024)));
            consumers.nodes.unite(m_deferred.nodes);
            consumers.panel |= m_deferred.panel;
            m_deferred = {};
            if (!consumers.nodes.isEmpty()) {
                ++m_asyncRevision;
                for (const auto id : consumers.nodes)
                    if (id) m_nodeRevisions.insert(id, new unsigned(m_asyncRevision));
                emit canvasPreviewReady();
            }
            if (consumers.panel) emit panelPreviewReady();
        }, Qt::QueuedConnection);
    });
    return {};
}
QImage PreviewImageCache::getOriginal(const QString& path,bool autoTransform) {
    PM_CPU_SCOPE("PreviewImageCache::getOriginal");
    const QFileInfo file(path);if(!file.isFile())return {};
    const QString key=file.absoluteFilePath()+"|"+QString::number(file.size())+"|"+QString::number(file.lastModified().toMSecsSinceEpoch())+(autoTransform?"|oriented":"|raw");
    if(const auto* image=m_originals.object(key))return *image;
    ++m_decodeCount;
    Debug::IdleCpu::count("gui_original_decodes");
    // Match QImage(path) orientation/format behavior used by the original painters.
    QImageReader reader(path);reader.setAutoTransform(autoTransform);
    QImage image=reader.read();if(image.isNull())return {};
    m_originals.insert(key,new QImage(image),std::max(1,int((image.sizeInBytes()+1023)/1024)));
    return image;
}
QImage PreviewImageCache::get(const QString& path,int maxDimension) {
    const QFileInfo file(path);if(!file.isFile())return {};
    int bucket=128;while(bucket<std::clamp(maxDimension,1,2048))bucket*=2;
    const QString key=file.absoluteFilePath()+"|"+QString::number(file.size())+"|"+QString::number(file.lastModified().toMSecsSinceEpoch())+"|"+QString::number(bucket);
    if(const auto* image=m_images.object(key))return *image;
    QImageReader reader(path);reader.setAutoTransform(true);
    const auto size=reader.size();
    if(!size.isValid() || qint64(size.width())*size.height()>256000000)return {};
    if(std::max(size.width(),size.height())>bucket)reader.setScaledSize(size.scaled(bucket,bucket,Qt::KeepAspectRatio));
    ++m_decodeCount;QImage image=reader.read();if(image.isNull())return {};
    if(std::max(image.width(),image.height())>bucket)image=image.scaled(bucket,bucket,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    m_images.insert(key,new QImage(image),std::max(1,int((image.sizeInBytes()+1023)/1024)));
    return image;
}
}
