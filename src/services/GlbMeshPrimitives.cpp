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
#include <atomic>

namespace Services {

void GlbMesh::computeNormalsAndBounds() {
    if (vertices.empty())
        return;

    minBounds = vertices[0].position;
    maxBounds = vertices[0].position;

    for (const auto &v : vertices) {
        minBounds.setX(std::min(minBounds.x(), v.position.x()));
        minBounds.setY(std::min(minBounds.y(), v.position.y()));
        minBounds.setZ(std::min(minBounds.z(), v.position.z()));

        maxBounds.setX(std::max(maxBounds.x(), v.position.x()));
        maxBounds.setY(std::max(maxBounds.y(), v.position.y()));
        maxBounds.setZ(std::max(maxBounds.z(), v.position.z()));
    }

    center = (minBounds + maxBounds) * 0.5f;

    float maxDistSq = 0.0f;
    for (const auto &v : vertices) {
        float dsq = (v.position - center).lengthSquared();
        if (dsq > maxDistSq)
            maxDistSq = dsq;
    }
    boundingRadius = std::sqrt(maxDistSq);
    if (boundingRadius < 0.0001f)
        boundingRadius = 1.0f;

    // Center and normalize vertex coordinates into [-1, 1] range for uniform camera framing
    static std::atomic<quint64> nextIdentity{1};
    identity = nextIdentity.fetch_add(1, std::memory_order_relaxed);
    const float scale = 1.0f / boundingRadius;
    for (auto &v : vertices) {
        v.position = (v.position - center) * scale;
    }
    minBounds = (minBounds - center) * scale;
    maxBounds = (maxBounds - center) * scale;
    center = {};
    boundingRadius = 1.f;

    // Compute face normals and smooth vertex normals
    for (auto &tri : triangles) {
        if (tri.i0 < vertices.size() && tri.i1 < vertices.size() && tri.i2 < vertices.size()) {
            const auto &p0 = vertices[tri.i0].position;
            const auto &p1 = vertices[tri.i1].position;
            const auto &p2 = vertices[tri.i2].position;
            tri.faceNormal = QVector3D::crossProduct(p1 - p0, p2 - p0).normalized();
        }
    }
}

std::shared_ptr<GlbMesh> GlbModelLoader::createCubeMesh() {
    auto mesh = std::make_shared<GlbMesh>();
    mesh->name = "Procedural Cube";

    // 8 cube corners
    const float s = 0.75f;
    const QVector3D p[8] = {{-s, -s, -s}, {s, -s, -s}, {s, s, -s}, {-s, s, -s},
                            {-s, -s, s},  {s, -s, s},  {s, s, s},  {-s, s, s}};

    // 6 faces (each 2 triangles)
    struct FaceDef {
        int i0, i1, i2, i3;
        QVector3D n;
    };
    const FaceDef faces[6] = {
        {0, 3, 2, 1, {0, 0, -1}}, // Front
        {4, 5, 6, 7, {0, 0, 1}},  // Back
        {0, 1, 5, 4, {0, -1, 0}}, // Bottom
        {2, 3, 7, 6, {0, 1, 0}},  // Top
        {0, 4, 7, 3, {-1, 0, 0}}, // Left
        {1, 2, 6, 5, {1, 0, 0}}   // Right
    };

    for (const auto &f : faces) {
        uint32_t base = static_cast<uint32_t>(mesh->vertices.size());
        mesh->vertices.push_back({p[f.i0], f.n, {0.9f, 0.9f, 0.95f}});
        mesh->vertices.push_back({p[f.i1], f.n, {0.9f, 0.9f, 0.95f}});
        mesh->vertices.push_back({p[f.i2], f.n, {0.9f, 0.9f, 0.95f}});
        mesh->vertices.push_back({p[f.i3], f.n, {0.9f, 0.9f, 0.95f}});

        mesh->triangles.push_back({base, base + 1, base + 2, f.n});
        mesh->triangles.push_back({base, base + 2, base + 3, f.n});
    }

    mesh->computeNormalsAndBounds();
    return mesh;
}

std::shared_ptr<GlbMesh> GlbModelLoader::createGemMesh() {
    auto mesh = std::make_shared<GlbMesh>();
    mesh->name = "Procedural Diamond";

    const float topY = 0.8f;
    const float midY = 0.2f;
    const float botY = -0.9f;
    const int segments = 8;

    mesh->vertices.push_back({{0.0f, topY, 0.0f}, {0, 1, 0}, {0.3f, 0.8f, 1.0f}});  // Apex
    mesh->vertices.push_back({{0.0f, botY, 0.0f}, {0, -1, 0}, {0.1f, 0.5f, 0.9f}}); // Tip

    for (int i = 0; i < segments; ++i) {
        float a = (i * 2.0f * M_PI) / segments;
        float r = 0.85f;
        mesh->vertices.push_back(
            {{r * std::cos(a), midY, r * std::sin(a)}, {std::cos(a), 0.5f, std::sin(a)}, {0.5f, 0.9f, 1.0f}});
    }

    // Top triangles
    for (int i = 0; i < segments; ++i) {
        uint32_t cur = 2 + i;
        uint32_t next = 2 + ((i + 1) % segments);
        mesh->triangles.push_back({0, cur, next, {}});
    }

    // Bottom triangles
    for (int i = 0; i < segments; ++i) {
        uint32_t cur = 2 + i;
        uint32_t next = 2 + ((i + 1) % segments);
        mesh->triangles.push_back({1, next, cur, {}});
    }

    mesh->computeNormalsAndBounds();
    return mesh;
}

} // namespace Services
