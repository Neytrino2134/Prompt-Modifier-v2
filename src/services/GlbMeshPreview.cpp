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

QImage GlbModelLoader::renderMesh(const GlbMesh &mesh, const GlbRenderOptions &options) {
    int w = std::max(64, options.width);
    int h = std::max(64, options.height);

    QImage img(w, h, QImage::Format_RGBA8888);
    img.fill(options.backgroundColor);

    if (mesh.vertices.empty() || mesh.triangles.empty()) {
        return img;
    }

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const float yawRad = qDegreesToRadians(options.yaw);
    const float pitchRad = qDegreesToRadians(options.pitch);
    const float cosY = std::cos(yawRad), sinY = std::sin(yawRad);
    const float cosP = std::cos(pitchRad), sinP = std::sin(pitchRad);

    const float dist = std::max(0.8f, options.distance);
    const float fovScale = 1.8f;
    const float halfW = w * 0.5f;
    const float halfH = h * 0.5f;

    // Transform all vertices
    struct TransformedVertex {
        QPointF screen;
        float camZ{0.0f};
        QVector3D normal;
    };

    std::vector<TransformedVertex> xformVerts(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto &v = mesh.vertices[i];

        // Orbit rotation around Y then X
        float x1 = v.position.x() * cosY + v.position.z() * sinY;
        float y1 = v.position.y();
        float z1 = -v.position.x() * sinY + v.position.z() * cosY;

        float x2 = x1;
        float y2 = y1 * cosP - z1 * sinP;
        float z2 = y1 * sinP + z1 * cosP;

        float camZ = z2 + dist;
        if (camZ < 0.1f)
            camZ = 0.1f;

        float sx = (x2 / camZ) * fovScale * halfH + halfW;
        float sy = (-y2 / camZ) * fovScale * halfH + halfH;

        // Rotate normal
        float nx1 = v.normal.x() * cosY + v.normal.z() * sinY;
        float ny1 = v.normal.y();
        float nz1 = -v.normal.x() * sinY + v.normal.z() * cosY;

        float nx2 = nx1;
        float ny2 = ny1 * cosP - nz1 * sinP;
        float nz2 = ny1 * sinP + nz1 * cosP;

        xformVerts[i] = {QPointF(sx, sy), camZ, QVector3D(nx2, ny2, nz2)};
    }

    // Directional light from upper-right-front
    const QVector3D lightDir = QVector3D(0.4f, 0.7f, 0.6f).normalized();

    // Prepare and sort triangles
    struct RenderTriangle {
        QPointF p0, p1, p2;
        float avgZ{0.0f};
        QColor color;
    };

    std::vector<RenderTriangle> renderQueue;
    renderQueue.reserve(mesh.triangles.size());

    for (const auto &tri : mesh.triangles) {
        if (tri.i0 >= xformVerts.size() || tri.i1 >= xformVerts.size() || tri.i2 >= xformVerts.size())
            continue;

        const auto &tv0 = xformVerts[tri.i0];
        const auto &tv1 = xformVerts[tri.i1];
        const auto &tv2 = xformVerts[tri.i2];

        // 2D Cross product for backface culling
        float cross = (tv1.screen.x() - tv0.screen.x()) * (tv2.screen.y() - tv0.screen.y()) -
                      (tv1.screen.y() - tv0.screen.y()) * (tv2.screen.x() - tv0.screen.x());

        if (!options.wireframe && cross >= 0.0f) {
            continue; // Backface culled
        }

        float avgZ = (tv0.camZ + tv1.camZ + tv2.camZ) / 3.0f;

        // Normal for lighting
        QVector3D avgNorm = (tv0.normal + tv1.normal + tv2.normal).normalized();
        float diffuse = std::max(0.0f, QVector3D::dotProduct(avgNorm, lightDir));
        float ambient = 0.22f;
        float intensity = std::clamp((ambient + diffuse * 0.78f) * options.exposure, 0.05f, 1.0f);

        QColor col = QColor::fromRgbF(std::clamp(options.meshColor.redF() * intensity, 0.0f, 1.0f),
                                      std::clamp(options.meshColor.greenF() * intensity, 0.0f, 1.0f),
                                      std::clamp(options.meshColor.blueF() * intensity, 0.0f, 1.0f));

        renderQueue.push_back({tv0.screen, tv1.screen, tv2.screen, avgZ, col});
    }

    // Sort furthest to nearest for Painter's algorithm
    std::sort(renderQueue.begin(), renderQueue.end(),
              [](const RenderTriangle &a, const RenderTriangle &b) { return a.avgZ > b.avgZ; });

    if (options.wireframe) {
        p.setPen(QPen(options.meshColor, 1.0));
        p.setBrush(Qt::NoBrush);
        for (const auto &tri : renderQueue) {
            p.drawLine(tri.p0, tri.p1);
            p.drawLine(tri.p1, tri.p2);
            p.drawLine(tri.p2, tri.p0);
        }
    } else {
        p.setPen(QPen(QColor(15, 23, 42, 60), 0.75)); // Subtle edge accent
        for (const auto &tri : renderQueue) {
            p.setBrush(tri.color);
            const QPointF pts[3] = {tri.p0, tri.p1, tri.p2};
            p.drawPolygon(pts, 3);
        }
    }

    return img;
}

} // namespace Services
