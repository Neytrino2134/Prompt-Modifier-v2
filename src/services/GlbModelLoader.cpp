#include "GlbModelLoader.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <limits>
#include <new>

namespace Services {
GlbModelLoader& GlbModelLoader::instance() {
    static GlbModelLoader loader;
    return loader;
}

void GlbModelLoader::clearCache() {
    const QMutexLocker lock(&m_cacheMutex);
    m_meshCache.clear();
}

std::shared_ptr<GlbMesh> GlbModelLoader::loadModel(const QString& source, QString* error) {
    if (auto mesh = loadFile(source, error)) return mesh;
    // Compatibility for legacy callers. Interactive viewers use loadFile and show its error.
    if (!error) return createCubeMesh();
    return {};
}

std::shared_ptr<GlbMesh> GlbModelLoader::loadFile(const QString& path, QString* error) {
    if (error) error->clear();
    if (path == "cube" || path == "default") {
        static const auto cube = createCubeMesh();
        return cube;
    }
    if (path == "gem" || path == "diamond") {
        static const auto gem = createGemMesh();
        return gem;
    }
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error) *error = "Model file not found.";
        return {};
    }
    const auto key = info.canonicalFilePath() + '|' + QString::number(info.lastModified().toMSecsSinceEpoch()) +
                     '|' + QString::number(info.size());
    {
        const QMutexLocker lock(&m_cacheMutex);
        if (const auto* mesh = m_meshCache.object(key)) return *mesh;
    }
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return {};
    }
    if (file.size() > std::numeric_limits<quint32>::max()) {
        if (error) *error = "File exceeds the size representable by a GLB 2.0 header.";
        return {};
    }
    std::shared_ptr<GlbMesh> mesh;
    try {
        const auto length = file.size();
        const auto* mapped = length > 0 ? file.map(0, length) : nullptr;
        const auto bytes = mapped ? QByteArray::fromRawData(reinterpret_cast<const char*>(mapped), length)
                                  : file.readAll();
        mesh = parseGlb(bytes, info.fileName(), error);
    } catch (const std::bad_alloc&) {
        if (error) *error = "Not enough memory to load this GLB.";
        return {};
    }
    if (mesh) {
        qsizetype bytes = mesh->vertices.size() * sizeof(GlbVertex) + mesh->triangles.size() * sizeof(GlbTriangle);
        for (const auto& material : mesh->materials) bytes += material.baseTexture.sizeInBytes();
        const QMutexLocker lock(&m_cacheMutex);
        m_meshCache.insert(key, new std::shared_ptr<GlbMesh>(mesh), qMax<qsizetype>(1, (bytes + 1023) / 1024));
    }
    return mesh;
}
}
