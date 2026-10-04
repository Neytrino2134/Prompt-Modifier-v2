#pragma once
#include <QCache>
#include <QImage>
#include <QString>

namespace Services {
// GUI-thread previews. Full-resolution images remain owned by viewers/exporters.
class PreviewImageCache {
public:
    PreviewImageCache():m_images(64*1024) {}
    static PreviewImageCache& instance();
    QImage get(const QString& path,int maxDimension);
    void clear() {m_images.clear();}
    int decodeCount() const {return m_decodeCount;}
private:
    QCache<QString,QImage> m_images; // Cost in KiB, capped at 64 MiB.
    int m_decodeCount{0};
};
}
