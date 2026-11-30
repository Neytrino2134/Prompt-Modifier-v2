#pragma once
#include <QString>
#include <QVector>
namespace Canvas { class NodeEntity; }
namespace Services {
struct ExportFrame { int frame; QString path; QString archiveName; };
struct ExportResult { int count{0}; QString error; };
QVector<ExportFrame> exportFrames(const Canvas::NodeEntity& node, bool all);
ExportResult exportFramesZip(const QVector<ExportFrame>& frames, const QString& destination,
                             const QString& prefix = {}, const QString& manifestName = QStringLiteral("manifest.json"));
ExportResult exportFramesFolder(const QVector<ExportFrame>& frames, const QString& directory);
}
