#pragma once
#include <QString>
#include <QSize>
#include <QByteArray>
#include <utility>

namespace Services {
struct AssetRef {
    QString id, path, mime;
    QSize dimensions;
    qint64 bytes{0};
};
// Owns original bytes. Previews and server filenames never identify local artifacts.
class AssetStore {
public:
    explicit AssetStore(QString root):m_root(std::move(root)) {}
    bool writeImage(const QByteArray& bytes,AssetRef* asset,QString* error) const;
    bool importImage(const QString& path,AssetRef* asset,QString* error) const;
private:
    QString m_root;
};
}
