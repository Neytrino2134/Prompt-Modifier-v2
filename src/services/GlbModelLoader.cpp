#include "GlbModelLoader.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace Services {

GlbModelLoader &GlbModelLoader::instance() {
    static GlbModelLoader loader;
    return loader;
}

void GlbModelLoader::clearCache() { m_meshCache.clear(); }

std::shared_ptr<GlbMesh> GlbModelLoader::loadModel(const QString &pathOrUrl, QString *error) {
    if (pathOrUrl.isEmpty() || pathOrUrl == "cube" || pathOrUrl == "default") {
        return createCubeMesh();
    }
    if (pathOrUrl == "gem" || pathOrUrl == "diamond") {
        return createGemMesh();
    }

    const std::string key = pathOrUrl.toStdString();
    auto it = m_meshCache.find(key);
    if (it != m_meshCache.end()) {
        return it->second;
    }

    QFile file(pathOrUrl);
    if (!file.exists()) {
        // Fallback to cube if file doesn't exist locally
        auto fallback = createCubeMesh();
        fallback->name = QFileInfo(pathOrUrl).fileName();
        return fallback;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = "Cannot open local file: " + pathOrUrl;
        return createCubeMesh();
    }

    const QByteArray data = file.read(64 * 1024 * 1024); // Cap at 64MB
    auto mesh = parseGlb(data, QFileInfo(pathOrUrl).fileName(), error);
    if (!mesh) {
        mesh = createCubeMesh();
    }

    m_meshCache[key] = mesh;
    return mesh;
}

} // namespace Services
