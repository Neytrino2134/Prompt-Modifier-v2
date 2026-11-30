#pragma once
#include "../canvas/NodeEntity.h"
#include "FrameExport.h"
#include <QDateTime>
#include <QJsonArray>
namespace Services {
struct ImageInputResult {
    QVector<ExportFrame> frames;
    QString error;
    int decodedSources{0}; // Pixel decoding is required only for actual transforms.
    QJsonArray groups;
};
// Local transforms share one implementation for graph, ZIP and Note. Originals are never previews.
class ImageInputService {
public:
    static QString assetPrefix(const Canvas::NodeEntity& node);
    static QString namedFile(const Canvas::NodeEntity& node,const QString& path,const QString& root,int source,int frame=0,QString* error=nullptr);
    static QString archiveName(const Canvas::NodeEntity& node, int count, const QDateTime& exportedAt);
    static QString manifestName(const Canvas::NodeEntity& node);
    static ImageInputResult prepare(const Canvas::NodeEntity& node,const QString& assetRoot);
};
}
