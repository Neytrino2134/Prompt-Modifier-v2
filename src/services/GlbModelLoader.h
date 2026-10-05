#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QString>
#include <QImage>
#include <QColor>
#include <QVector3D>
#include <QMatrix4x4>
#include <vector>
#include <memory>
#include <unordered_map>
#include <string>

namespace Services {

struct GlbVertex {
    QVector3D position;
    QVector3D normal;
    QVector3D color{1.0f, 1.0f, 1.0f};
};

struct GlbTriangle {
    uint32_t i0{0};
    uint32_t i1{0};
    uint32_t i2{0};
    QVector3D faceNormal;
};

struct GlbMesh {
    QString name{"Unnamed Model"};
    std::vector<GlbVertex> vertices;
    std::vector<GlbTriangle> triangles;
    QVector3D minBounds;
    QVector3D maxBounds;
    QVector3D center;
    float boundingRadius{1.0f};

    void computeNormalsAndBounds();
};

struct GlbRenderOptions {
    int width{400};
    int height{300};
    float yaw{30.0f};       // Degrees around Y axis
    float pitch{20.0f};     // Degrees around X axis
    float distance{2.5f};   // Camera distance
    QColor backgroundColor{30, 41, 59};
    QColor meshColor{0, 210, 255};
    bool wireframe{false};
    float exposure{1.0f};
};

class GlbModelLoader {
public:
    static GlbModelLoader& instance();

    // Loads or retrieves cached mesh from a local .glb file or returns procedural demo if empty
    std::shared_ptr<GlbMesh> loadModel(const QString& pathOrUrl, QString* error = nullptr);

    // Procedural sample models
    static std::shared_ptr<GlbMesh> createCubeMesh();
    static std::shared_ptr<GlbMesh> createGemMesh();

    // Render mesh to QImage
    static QImage renderMesh(const GlbMesh& mesh, const GlbRenderOptions& options);

    void clearCache();

private:
    GlbModelLoader() = default;
    std::shared_ptr<GlbMesh> parseGlb(const QByteArray& data, const QString& name, QString* error);

    std::unordered_map<std::string, std::shared_ptr<GlbMesh>> m_meshCache;
};

} // namespace Services
