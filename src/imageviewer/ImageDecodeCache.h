#pragma once
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QThreadPool>

namespace ImageViewerApp {
// Decodes off the UI thread so stepping through large photos never blocks input.
// Full images are kept only for the current neighbourhood (see retain()).
class ImageDecodeCache final:public QObject {
    Q_OBJECT
public:
    explicit ImageDecodeCache(QObject* parent=nullptr);
    ~ImageDecodeCache() override;
    QImage cached(const QString& path) const;
    void request(const QString& path);
    void requestThumbnail(const QString& path,int size);
    void retain(const QStringList& paths);
    void forget(const QString& path);
signals:
    void imageReady(const QString& path,const QImage& image,const QString& error);
    void thumbnailReady(const QString& path,const QImage& image);
private:
    struct Entry {QImage image;QDateTime modified;};
    QThreadPool m_images,m_thumbnails;
    QHash<QString,Entry> m_cache;
    QSet<QString> m_pending,m_thumbnailPending;
};
}
