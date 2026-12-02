#include "GlbModelLoader.h"
#include "modelviewer/GlbProjection.h"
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
    if (auto frame = ModelViewer::renderGpu(mesh, options); !frame.isNull()) return frame;
    const auto size = ModelViewer::frameSize(options);
    const int w = size.width(), h = size.height();

    QImage img(w, h, QImage::Format_RGBA8888);
    img.fill(options.backgroundColor);

    if (mesh.vertices.empty() || mesh.triangles.empty()) {
        return img;
    }

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const ModelViewer::Projection camera(size, options);
    struct TransformedVertex {
        QPointF screen;
        float depth{};
        QVector3D normal;
    };
    std::vector<TransformedVertex> xformVerts;
    xformVerts.reserve(mesh.vertices.size());
    for (const auto& vertex : mesh.vertices) {
        const auto clip = camera.clip * QVector4D(vertex.position, 1.f);
        const auto ndc = clip.toVector3DAffine();
        xformVerts.push_back({{(1.f + ndc.x()) * w * .5f, (1.f - ndc.y()) * h * .5f},
                              ndc.z(), camera.rotation.mapVector(vertex.normal)});
    }

    // Directional light from upper-right-front
    const QVector3D lightDir = QVector3D(0.4f, 0.7f, -0.85f).normalized();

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

        if (!options.wireframe && cross >= 0.0f) { // y-down screen: front faces are negative
            continue; // Backface culled
        }

        float avgZ = (tv0.depth + tv1.depth + tv2.depth) / 3.0f;

        // Normal for lighting
        QVector3D avgNorm = (tv0.normal + tv1.normal + tv2.normal).normalized();
        if (avgNorm.isNull()) avgNorm = camera.rotation.mapVector(tri.faceNormal);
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
