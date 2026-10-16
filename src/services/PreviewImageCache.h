#pragma once
#include <QCache>
#include <QImage>
#include <QString>
#include <QSet>
#include <QThreadPool>

namespace Services {
// GUI-thread previews. Full-resolution images remain owned by viewers/exporters.
class PreviewImageCache {
public:
    PreviewImageCache():m_images(64*1024),m_originals(256*1024) {}
    static PreviewImageCache& instance();
    QImage get(const QString& path,int maxDimension);
    QImage getAsync(const QString& path,int maxDimension);
    unsigned asyncRevision() const { return m_asyncRevision; }
    QImage getOriginal(const QString& path,bool autoTransform=false);
    void clear() {m_images.clear();m_originals.clear();}
    int decodeCount() const {return m_decodeCount;}
private:
    QCache<QString,QImage> m_images; // Cost in KiB, capped at 64 MiB.
    QCache<QString,QImage> m_originals; // Original pixels, capped at 256 MiB.
    int m_decodeCount{0};
    QThreadPool m_previewPool;
    QSet<QString> m_pending, m_failed;
    unsigned m_asyncRevision{0};
};
}
