#include "PreviewImageCache.h"
#include "debug/IdleCpuProfiler.h"
#include <QFileInfo>
#include <QDateTime>
#include <QImageReader>
#include <algorithm>
#include <QApplication>
#include <QWidget>

namespace Services {
PreviewImageCache& PreviewImageCache::instance() {static PreviewImageCache cache;return cache;}
QImage PreviewImageCache::getAsync(const QString& path,int maxDimension) {
    const QFileInfo file(path);if(!file.isFile())return {};
    const int bucket=std::clamp(maxDimension,128,512);
    const QString key="async|"+file.absoluteFilePath()+"|"+QString::number(file.size())+"|"+QString::number(file.lastModified().toMSecsSinceEpoch())+"|"+QString::number(bucket);
    if(const auto* image=m_images.object(key))return *image;
    if(m_pending.contains(key)||m_failed.contains(key)||m_pending.size()>=32)return {};
    m_pending.insert(key);m_previewPool.setMaxThreadCount(2);
    m_previewPool.start([this,key,path,bucket] {
        QImageReader reader(path);reader.setAutoTransform(true);
        const auto size=reader.size();QImage image;
        if(size.isValid() && qint64(size.width())*size.height()<=256000000) {
            reader.setScaledSize(size.scaled(bucket,bucket,Qt::KeepAspectRatio));
            image=reader.read();
            if(!image.isNull())image=image.scaled(bucket,bucket,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        }
        QMetaObject::invokeMethod(qApp,[this,key,image] {
            m_pending.remove(key);
            if(image.isNull())m_failed.insert(key);
            else m_images.insert(key,new QImage(image),std::max(1,int((image.sizeInBytes()+1023)/1024)));
            ++m_asyncRevision;
            for(auto* widget:QApplication::allWidgets())if(widget->isVisible())widget->update();
        },Qt::QueuedConnection);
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
