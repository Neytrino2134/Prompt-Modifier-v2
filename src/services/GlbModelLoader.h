#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QString>
#include <QImage>
#include <QColor>
#include <QVector3D>
#include <QMatrix4x4>
#include <QVector2D>
#include <QCache>
#include <QMutex>
#include <vector>
#include <memory>
#include <string>

namespace Services {

struct GlbVertex {
    QVector3D position;
    QVector3D normal;
    QVector3D color{1.0f, 1.0f, 1.0f};
    QVector2D uv;
};

struct GlbTriangle {
    uint32_t i0{0};
    uint32_t i1{0};
    uint32_t i2{0};
    QVector3D faceNormal;
};

struct GlbMaterial {
    QColor baseColor{Qt::white};
    QImage baseTexture;
    QImage metallicRoughnessTexture; // glTF: G = roughness, B = metallic
    float metallic{0.f};
    float roughness{.85f};
    float alphaCutoff{0.f};
};

struct GlbPrimitive {
    size_t firstTriangle{0};
    size_t triangleCount{0};
    int material{-1};
};

struct GlbMesh {
    QString name{"Unnamed Model"};
    std::vector<GlbVertex> vertices;
    std::vector<GlbTriangle> triangles;
    std::vector<GlbMaterial> materials;
    std::vector<GlbPrimitive> primitives;
    QVector3D minBounds;
    QVector3D maxBounds;
    QVector3D center;
    float boundingRadius{1.0f};
    quint64 identity{0};

    void computeNormalsAndBounds();
};

struct GlbRenderOptions {
    int width{400};
    int height{300};
    float yaw{0.0f};        // Degrees around Y axis; 0 looks at the glTF front (+Z)
    float pitch{20.0f};     // Degrees around X axis
    float distance{2.5f};   // Camera distance
    float panX{0.0f};       // Screen-space camera offset in model units (right / up)
    float panY{0.0f};
    QColor backgroundColor{56, 58, 62};
    QColor meshColor{0, 210, 255};
    bool wireframe{false};
    float exposure{1.0f};
    bool perspective{false};
    bool operator==(const GlbRenderOptions&) const = default;
};

class GlbModelLoader {
public:
    static GlbModelLoader& instance();

    // Loads or retrieves cached mesh from a local .glb file or returns procedural demo if empty
    std::shared_ptr<GlbMesh> loadModel(const QString& pathOrUrl, QString* error = nullptr);

    std::shared_ptr<GlbMesh> loadFile(const QString& path, QString* error = nullptr);
    static std::shared_ptr<GlbMesh> parseGlb(const QByteArray& data, const QString& name, QString* error = nullptr);
    static constexpr qint64 maxRemoteFileBytes = 256LL * 1024 * 1024;

    // Procedural sample models
    static std::shared_ptr<GlbMesh> createCubeMesh();
    static std::shared_ptr<GlbMesh> createGemMesh();

    // Render mesh to QImage
    static QImage renderMesh(const GlbMesh& mesh, const GlbRenderOptions& options);

    void clearCache();

private:
    GlbModelLoader() = default;
    QMutex m_cacheMutex;
    QCache<QString, std::shared_ptr<GlbMesh>> m_meshCache{192 * 1024}; // KiB
};

} // namespace Services
