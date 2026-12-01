#pragma once

#include <QJsonObject>
#include <QString>

namespace MeshFlow::Blender {
struct SourceAssetNamingResult {
    QJsonObject data;
    QString error;
};

SourceAssetNamingResult normalizeSourceAssets(const QString& packPath, bool dryRun = false);
}
