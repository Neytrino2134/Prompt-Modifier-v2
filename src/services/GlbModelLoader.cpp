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

void GlbMesh::computeNormalsAndBounds() {
    if (vertices.empty()) return;

    minBounds = vertices[0].position;
    maxBounds = vertices[0].position;

    for (const auto& v : vertices) {
        minBounds.setX(std::min(minBounds.x(), v.position.x()));
        minBounds.setY(std::min(minBounds.y(), v.position.y()));
        minBounds.setZ(std::min(minBounds.z(), v.position.z()));

        maxBounds.setX(std::max(maxBounds.x(), v.position.x()));
        maxBounds.setY(std::max(maxBounds.y(), v.position.y()));
        maxBounds.setZ(std::max(maxBounds.z(), v.position.z()));
    }

    center = (minBounds + maxBounds) * 0.5f;

    float maxDistSq = 0.0f;
    for (const auto& v : vertices) {
        float dsq = (v.position - center).lengthSquared();
        if (dsq > maxDistSq) maxDistSq = dsq;
    }
    boundingRadius = std::sqrt(maxDistSq);
    if (boundingRadius < 0.0001f) boundingRadius = 1.0f;

    // Center and normalize vertex coordinates into [-1, 1] range for uniform camera framing
    const float scale = 1.0f / boundingRadius;
    for (auto& v : vertices) {
        v.position = (v.position - center) * scale;
    }
    center = QVector3D(0.0f, 0.0f, 0.0f);
    boundingRadius = 1.0f;
    minBounds = (minBounds - center) * scale;
    maxBounds = (maxBounds - center) * scale;

    // Compute face normals and smooth vertex normals
    for (auto& tri : triangles) {
        if (tri.i0 < vertices.size() && tri.i1 < vertices.size() && tri.i2 < vertices.size()) {
            const auto& p0 = vertices[tri.i0].position;
            const auto& p1 = vertices[tri.i1].position;
            const auto& p2 = vertices[tri.i2].position;
            tri.faceNormal = QVector3D::crossProduct(p1 - p0, p2 - p0).normalized();
        }
    }
}

GlbModelLoader& GlbModelLoader::instance() {
    static GlbModelLoader loader;
    return loader;
}

void GlbModelLoader::clearCache() {
    m_meshCache.clear();
}

std::shared_ptr<GlbMesh> GlbModelLoader::createCubeMesh() {
    auto mesh = std::make_shared<GlbMesh>();
    mesh->name = "Procedural Cube";

    // 8 cube corners
    const float s = 0.75f;
    const QVector3D p[8] = {
        {-s, -s, -s}, { s, -s, -s}, { s,  s, -s}, {-s,  s, -s},
        {-s, -s,  s}, { s, -s,  s}, { s,  s,  s}, {-s,  s,  s}
    };

    // 6 faces (each 2 triangles)
    struct FaceDef { int i0, i1, i2, i3; QVector3D n; };
    const FaceDef faces[6] = {
        {0, 3, 2, 1, { 0,  0, -1}}, // Front
        {4, 5, 6, 7, { 0,  0,  1}}, // Back
        {0, 1, 5, 4, { 0, -1,  0}}, // Bottom
        {2, 3, 7, 6, { 0,  1,  0}}, // Top
        {0, 4, 7, 3, {-1,  0,  0}}, // Left
        {1, 2, 6, 5, { 1,  0,  0}}  // Right
    };

    for (const auto& f : faces) {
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

    mesh->vertices.push_back({{0.0f, topY, 0.0f}, {0, 1, 0}, {0.3f, 0.8f, 1.0f}}); // Apex
    mesh->vertices.push_back({{0.0f, botY, 0.0f}, {0, -1, 0}, {0.1f, 0.5f, 0.9f}}); // Tip

    for (int i = 0; i < segments; ++i) {
        float a = (i * 2.0f * M_PI) / segments;
        float r = 0.85f;
        mesh->vertices.push_back({{r * std::cos(a), midY, r * std::sin(a)}, {std::cos(a), 0.5f, std::sin(a)}, {0.5f, 0.9f, 1.0f}});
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

std::shared_ptr<GlbMesh> GlbModelLoader::parseGlb(const QByteArray& data, const QString& name, QString* error) {
    if (data.size() < 12) {
        if (error) *error = "Invalid GLB: file too small (< 12 bytes)";
        return nullptr;
    }

    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(data.constData());
    const uint32_t magic = *reinterpret_cast<const uint32_t*>(ptr);
    const uint32_t version = *reinterpret_cast<const uint32_t*>(ptr + 4);
    const uint32_t totalLength = *reinterpret_cast<const uint32_t*>(ptr + 8);

    if (magic != 0x46546C67) { // "glTF"
        if (error) *error = "Invalid GLB header magic (not glTF)";
        return nullptr;
    }
    if (version < 1 || version > 2) {
        if (error) *error = QString("Unsupported glTF version: %1").arg(version);
        return nullptr;
    }

    size_t offset = 12;
    QByteArray jsonBytes;
    const uint8_t* binData = nullptr;
    size_t binLength = 0;

    while (offset + 8 <= static_cast<size_t>(data.size())) {
        uint32_t chunkLength = *reinterpret_cast<const uint32_t*>(ptr + offset);
        uint32_t chunkType = *reinterpret_cast<const uint32_t*>(ptr + offset + 4);
        offset += 8;

        if (offset + chunkLength > static_cast<size_t>(data.size())) {
            chunkLength = static_cast<uint32_t>(data.size() - offset);
        }

        if (chunkType == 0x4E4F534A && jsonBytes.isEmpty()) { // "JSON"
            jsonBytes = QByteArray(reinterpret_cast<const char*>(ptr + offset), chunkLength);
        } else if (chunkType == 0x004E4942 && binData == nullptr) { // "BIN\0"
            binData = ptr + offset;
            binLength = chunkLength;
        }

        offset += chunkLength;
    }

    if (jsonBytes.isEmpty() || binData == nullptr) {
        if (error) *error = "Missing JSON or BIN chunk in GLB file";
        return nullptr;
    }

    QJsonParseError parseErr;
    QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (doc.isNull() || !doc.isObject()) {
        if (error) *error = "Failed to parse glTF JSON: " + parseErr.errorString();
        return nullptr;
    }

    QJsonObject root = doc.object();
    QJsonArray accessors = root["accessors"].toArray();
    QJsonArray bufferViews = root["bufferViews"].toArray();
    QJsonArray meshes = root["meshes"].toArray();

    if (meshes.isEmpty()) {
        if (error) *error = "glTF contains no meshes";
        return nullptr;
    }

    auto mesh = std::make_shared<GlbMesh>();
    mesh->name = name.isEmpty() ? root["meshes"].toArray()[0].toObject()["name"].toString("Model.glb") : name;

    // Helper to read accessor
    auto readAccessorBuffer = [&](int accessorIdx, size_t* outCount, int* outCompType, QString* outType) -> const uint8_t* {
        if (accessorIdx < 0 || accessorIdx >= accessors.size()) return nullptr;
        QJsonObject acc = accessors[accessorIdx].toObject();
        int viewIdx = acc["bufferView"].toInt(-1);
        if (viewIdx < 0 || viewIdx >= bufferViews.size()) return nullptr;
        QJsonObject bv = bufferViews[viewIdx].toObject();

        size_t bvOffset = bv["byteOffset"].toInteger(0);
        size_t accOffset = acc["byteOffset"].toInteger(0);
        size_t totalOffset = bvOffset + accOffset;

        if (totalOffset >= binLength) return nullptr;

        if (outCount) *outCount = acc["count"].toInteger(0);
        if (outCompType) *outCompType = acc["componentType"].toInt(5126);
        if (outType) *outType = acc["type"].toString("SCALAR");

        return binData + totalOffset;
    };

    // Iterate through primitives of first mesh
    QJsonObject firstMesh = meshes[0].toObject();
    QJsonArray primitives = firstMesh["primitives"].toArray();

    for (const auto& primVal : primitives) {
        QJsonObject prim = primVal.toObject();
        QJsonObject attrs = prim["attributes"].toObject();

        int posAccIdx = attrs["POSITION"].toInt(-1);
        if (posAccIdx < 0) continue;

        size_t vertexCount = 0;
        int compType = 0;
        QString typeStr;
        const uint8_t* posBuf = readAccessorBuffer(posAccIdx, &vertexCount, &compType, &typeStr);
        if (!posBuf || compType != 5126 || typeStr != "VEC3") continue;

        uint32_t vertexBase = static_cast<uint32_t>(mesh->vertices.size());
        const float* floatPtr = reinterpret_cast<const float*>(posBuf);

        // Read positions
        for (size_t i = 0; i < vertexCount; ++i) {
            float x = floatPtr[i * 3 + 0];
            float y = floatPtr[i * 3 + 1];
            float z = floatPtr[i * 3 + 2];
            mesh->vertices.push_back({{x, y, z}, {0, 1, 0}, {0.8f, 0.85f, 0.95f}});
        }

        // Read normals if present
        int normAccIdx = attrs["NORMAL"].toInt(-1);
        if (normAccIdx >= 0) {
            size_t normCount = 0;
            const uint8_t* normBuf = readAccessorBuffer(normAccIdx, &normCount, &compType, &typeStr);
            if (normBuf && compType == 5126 && typeStr == "VEC3") {
                const float* nPtr = reinterpret_cast<const float*>(normBuf);
                size_t count = std::min(vertexCount, normCount);
                for (size_t i = 0; i < count; ++i) {
                    mesh->vertices[vertexBase + i].normal = QVector3D(nPtr[i * 3], nPtr[i * 3 + 1], nPtr[i * 3 + 2]).normalized();
                }
            }
        }

        // Read indices
        int idxAccIdx = prim["indices"].toInt(-1);
        if (idxAccIdx >= 0) {
            size_t idxCount = 0;
            const uint8_t* idxBuf = readAccessorBuffer(idxAccIdx, &idxCount, &compType, &typeStr);
            if (idxBuf) {
                for (size_t i = 0; i + 2 < idxCount; i += 3) {
                    uint32_t i0 = 0, i1 = 0, i2 = 0;
                    if (compType == 5123) { // UNSIGNED_SHORT
                        const uint16_t* u16 = reinterpret_cast<const uint16_t*>(idxBuf);
                        i0 = u16[i]; i1 = u16[i + 1]; i2 = u16[i + 2];
                    } else if (compType == 5125) { // UNSIGNED_INT
                        const uint32_t* u32 = reinterpret_cast<const uint32_t*>(idxBuf);
                        i0 = u32[i]; i1 = u32[i + 1]; i2 = u32[i + 2];
                    } else if (compType == 5121) { // UNSIGNED_BYTE
                        i0 = idxBuf[i]; i1 = idxBuf[i + 1]; i2 = idxBuf[i + 2];
                    }
                    mesh->triangles.push_back({vertexBase + i0, vertexBase + i1, vertexBase + i2, {}});
                }
            }
        } else {
            // Non-indexed triangles
            for (size_t i = 0; i + 2 < vertexCount; i += 3) {
                mesh->triangles.push_back({
                    vertexBase + static_cast<uint32_t>(i),
                    vertexBase + static_cast<uint32_t>(i + 1),
                    vertexBase + static_cast<uint32_t>(i + 2),
                    {}
                });
            }
        }
    }

    if (mesh->vertices.empty() || mesh->triangles.empty()) {
        if (error) *error = "No geometric triangles found in GLB";
        return nullptr;
    }

    mesh->computeNormalsAndBounds();
    return mesh;
}

std::shared_ptr<GlbMesh> GlbModelLoader::loadModel(const QString& pathOrUrl, QString* error) {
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
        if (error) *error = "Cannot open local file: " + pathOrUrl;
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

QImage GlbModelLoader::renderMesh(const GlbMesh& mesh, const GlbRenderOptions& options) {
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
        const auto& v = mesh.vertices[i];

        // Orbit rotation around Y then X
        float x1 = v.position.x() * cosY + v.position.z() * sinY;
        float y1 = v.position.y();
        float z1 = -v.position.x() * sinY + v.position.z() * cosY;

        float x2 = x1;
        float y2 = y1 * cosP - z1 * sinP;
        float z2 = y1 * sinP + z1 * cosP;

        float camZ = z2 + dist;
        if (camZ < 0.1f) camZ = 0.1f;

        float sx = (x2 / camZ) * fovScale * halfH + halfW;
        float sy = (-y2 / camZ) * fovScale * halfH + halfH;

        // Rotate normal
        float nx1 = v.normal.x() * cosY + v.normal.z() * sinY;
        float ny1 = v.normal.y();
        float nz1 = -v.normal.x() * sinY + v.normal.z() * cosY;

        float nx2 = nx1;
        float ny2 = ny1 * cosP - nz1 * sinP;
        float nz2 = ny1 * sinP + nz1 * cosP;

        xformVerts[i] = { QPointF(sx, sy), camZ, QVector3D(nx2, ny2, nz2) };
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

    for (const auto& tri : mesh.triangles) {
        if (tri.i0 >= xformVerts.size() || tri.i1 >= xformVerts.size() || tri.i2 >= xformVerts.size()) continue;

        const auto& tv0 = xformVerts[tri.i0];
        const auto& tv1 = xformVerts[tri.i1];
        const auto& tv2 = xformVerts[tri.i2];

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

        QColor col = QColor::fromRgbF(
            std::clamp(options.meshColor.redF() * intensity, 0.0f, 1.0f),
            std::clamp(options.meshColor.greenF() * intensity, 0.0f, 1.0f),
            std::clamp(options.meshColor.blueF() * intensity, 0.0f, 1.0f)
        );

        renderQueue.push_back({tv0.screen, tv1.screen, tv2.screen, avgZ, col});
    }

    // Sort furthest to nearest for Painter's algorithm
    std::sort(renderQueue.begin(), renderQueue.end(), [](const RenderTriangle& a, const RenderTriangle& b) {
        return a.avgZ > b.avgZ;
    });

    if (options.wireframe) {
        p.setPen(QPen(options.meshColor, 1.0));
        p.setBrush(Qt::NoBrush);
        for (const auto& tri : renderQueue) {
            p.drawLine(tri.p0, tri.p1);
            p.drawLine(tri.p1, tri.p2);
            p.drawLine(tri.p2, tri.p0);
        }
    } else {
        p.setPen(QPen(QColor(15, 23, 42, 60), 0.75)); // Subtle edge accent
        for (const auto& tri : renderQueue) {
            p.setBrush(tri.color);
            const QPointF pts[3] = { tri.p0, tri.p1, tri.p2 };
            p.drawPolygon(pts, 3);
        }
    }

    return img;
}

} // namespace Services
