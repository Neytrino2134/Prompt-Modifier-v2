#include "AssetStore.h"
#include <QBuffer>
#include <QImageReader>
#include <QImage>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSaveFile>

namespace Services {
namespace {constexpr qint64 limit=512LL*1024*1024;bool fail(QString* error,const QString& message){if(error)*error=message;return false;}}
bool AssetStore::writeImage(const QByteArray& bytes,AssetRef* asset,QString* error) const {
    if(!asset || bytes.isEmpty() || bytes.size()>limit)return fail(error,"Invalid or oversized image asset.");
    QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);
    const auto format=reader.format();const auto size=reader.size();
    if(!size.isValid() || reader.read().isNull())return fail(error,"Downloaded image cannot be decoded.");
    if(m_root.isEmpty() || !QDir().mkpath(m_root))return fail(error,"Cannot create artifact directory.");
    const auto hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
    const auto extension=(format=="png" || format=="jpeg" || format=="webp" || format=="bmp" || format=="tiff" || format=="gif")?format:QByteArray("image");
    const auto path=QDir(m_root).absoluteFilePath(QString::fromLatin1(hash)+"."+QString::fromLatin1(extension));
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())return fail(error,"Cannot save original image atomically.");
    *asset={QString::fromLatin1(hash),path,"image/"+QString::fromLatin1(format),size,bytes.size()};
    if(error)error->clear();return true;
}
bool AssetStore::importImage(const QString& path,AssetRef* asset,QString* error) const {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly) || file.size()>limit)return fail(error,"Cannot read original image: "+path);
    return writeImage(file.readAll(),asset,error);
}
}
