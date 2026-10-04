#include "PreviewImageCache.h"
#include <QFileInfo>
#include <QDateTime>
#include <QImageReader>
#include <algorithm>

namespace Services {
PreviewImageCache& PreviewImageCache::instance() {static PreviewImageCache cache;return cache;}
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
