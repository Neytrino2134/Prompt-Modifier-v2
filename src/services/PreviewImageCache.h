#pragma once
#include <QCache>
#include <QObject>
#include <QImage>
#include <QString>
#include <QHash>
#include <QSet>
#include <QThreadPool>

namespace Services {
// GUI-thread previews. Full-resolution images remain owned by viewers/exporters.
class PreviewImageCache : public QObject {
    Q_OBJECT
public:
    PreviewImageCache():m_images(64*1024),m_originals(256*1024) { m_previewPool.setMaxThreadCount(1); }
    ~PreviewImageCache() override { m_previewPool.clear(); m_previewPool.waitForDone(); }
    static PreviewImageCache& instance();
    QImage get(const QString& path,int maxDimension);
    QImage getAsync(const QString& path, int maxDimension, quint64 nodeId = 0) {
        return requestPreview(path, maxDimension, nodeId, false);
    }
    QImage getPanelPreview(const QString& path, int maxDimension) {
        return requestPreview(path, maxDimension, 0, true);
    }
    unsigned asyncRevision(quint64 nodeId) const {
        const auto* revision = m_nodeRevisions.object(nodeId);
        return revision ? *revision : 0;
    }
    QImage getOriginal(const QString& path,bool autoTransform=false);
    void clear() {m_images.clear();m_originals.clear();}
    int decodeCount() const {return m_decodeCount;}
signals:
    void canvasPreviewReady();
    void panelPreviewReady();
private:
    QCache<QString,QImage> m_images; // Cost in KiB, capped at 64 MiB.
    QCache<QString,QImage> m_originals; // Original pixels, capped at 256 MiB.
    int m_decodeCount{0};
    QThreadPool m_previewPool;
    struct PreviewConsumers {
        QSet<quint64> nodes;
        bool panel{false};
    };
    QImage requestPreview(const QString& path, int maxDimension, quint64 nodeId, bool panel);
    QHash<QString, PreviewConsumers> m_pending;
    PreviewConsumers m_deferred;
    mutable QCache<quint64, unsigned> m_nodeRevisions{4096};
    QCache<QString, bool> m_failed{1024};
    unsigned m_asyncRevision{0};
};
}
