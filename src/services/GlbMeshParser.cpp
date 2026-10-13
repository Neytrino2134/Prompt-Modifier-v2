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

std::shared_ptr<GlbMesh> GlbModelLoader::parseGlb(const QByteArray &data, const QString &name,
                                                  QString *error) {
    if (data.size() < 12) {
        if (error)
            *error = "Invalid GLB: file too small (< 12 bytes)";
        return nullptr;
    }

    const uint8_t *ptr = reinterpret_cast<const uint8_t *>(data.constData());
    const uint32_t magic = *reinterpret_cast<const uint32_t *>(ptr);
    const uint32_t version = *reinterpret_cast<const uint32_t *>(ptr + 4);
    const uint32_t totalLength = *reinterpret_cast<const uint32_t *>(ptr + 8);

    if (magic != 0x46546C67) { // "glTF"
        if (error)
            *error = "Invalid GLB header magic (not glTF)";
        return nullptr;
    }
    if (version < 1 || version > 2) {
        if (error)
            *error = QString("Unsupported glTF version: %1").arg(version);
        return nullptr;
    }

    size_t offset = 12;
    QByteArray jsonBytes;
    const uint8_t *binData = nullptr;
    size_t binLength = 0;

    while (offset + 8 <= static_cast<size_t>(data.size())) {
        uint32_t chunkLength = *reinterpret_cast<const uint32_t *>(ptr + offset);
        uint32_t chunkType = *reinterpret_cast<const uint32_t *>(ptr + offset + 4);
        offset += 8;

        if (offset + chunkLength > static_cast<size_t>(data.size())) {
            chunkLength = static_cast<uint32_t>(data.size() - offset);
        }

        if (chunkType == 0x4E4F534A && jsonBytes.isEmpty()) { // "JSON"
            jsonBytes = QByteArray(reinterpret_cast<const char *>(ptr + offset), chunkLength);
        } else if (chunkType == 0x004E4942 && binData == nullptr) { // "BIN\0"
            binData = ptr + offset;
            binLength = chunkLength;
        }

        offset += chunkLength;
    }

    if (jsonBytes.isEmpty() || binData == nullptr) {
        if (error)
            *error = "Missing JSON or BIN chunk in GLB file";
        return nullptr;
    }

    QJsonParseError parseErr;
    QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (doc.isNull() || !doc.isObject()) {
        if (error)
            *error = "Failed to parse glTF JSON: " + parseErr.errorString();
        return nullptr;
    }

    QJsonObject root = doc.object();
    QJsonArray accessors = root["accessors"].toArray();
    QJsonArray bufferViews = root["bufferViews"].toArray();
    QJsonArray meshes = root["meshes"].toArray();

    if (meshes.isEmpty()) {
        if (error)
            *error = "glTF contains no meshes";
        return nullptr;
    }

    auto mesh = std::make_shared<GlbMesh>();
    mesh->name = name.isEmpty() ? root["meshes"].toArray()[0].toObject()["name"].toString("Model.glb") : name;

    // Helper to read accessor
    auto readAccessorBuffer = [&](int accessorIdx, size_t *outCount, int *outCompType,
                                  QString *outType) -> const uint8_t * {
        if (accessorIdx < 0 || accessorIdx >= accessors.size())
            return nullptr;
        QJsonObject acc = accessors[accessorIdx].toObject();
        int viewIdx = acc["bufferView"].toInt(-1);
        if (viewIdx < 0 || viewIdx >= bufferViews.size())
            return nullptr;
        QJsonObject bv = bufferViews[viewIdx].toObject();

        size_t bvOffset = bv["byteOffset"].toInteger(0);
        size_t accOffset = acc["byteOffset"].toInteger(0);
        size_t totalOffset = bvOffset + accOffset;

        if (totalOffset >= binLength)
            return nullptr;

        if (outCount)
            *outCount = acc["count"].toInteger(0);
        if (outCompType)
            *outCompType = acc["componentType"].toInt(5126);
        if (outType)
            *outType = acc["type"].toString("SCALAR");

        return binData + totalOffset;
    };

    // Iterate through primitives of first mesh
    QJsonObject firstMesh = meshes[0].toObject();
    QJsonArray primitives = firstMesh["primitives"].toArray();

    for (const auto &primVal : primitives) {
        QJsonObject prim = primVal.toObject();
        QJsonObject attrs = prim["attributes"].toObject();

        int posAccIdx = attrs["POSITION"].toInt(-1);
        if (posAccIdx < 0)
            continue;

        size_t vertexCount = 0;
        int compType = 0;
        QString typeStr;
        const uint8_t *posBuf = readAccessorBuffer(posAccIdx, &vertexCount, &compType, &typeStr);
        if (!posBuf || compType != 5126 || typeStr != "VEC3")
            continue;

        uint32_t vertexBase = static_cast<uint32_t>(mesh->vertices.size());
        const float *floatPtr = reinterpret_cast<const float *>(posBuf);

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
            const uint8_t *normBuf = readAccessorBuffer(normAccIdx, &normCount, &compType, &typeStr);
            if (normBuf && compType == 5126 && typeStr == "VEC3") {
                const float *nPtr = reinterpret_cast<const float *>(normBuf);
                size_t count = std::min(vertexCount, normCount);
                for (size_t i = 0; i < count; ++i) {
                    mesh->vertices[vertexBase + i].normal =
                        QVector3D(nPtr[i * 3], nPtr[i * 3 + 1], nPtr[i * 3 + 2]).normalized();
                }
            }
        }

        // Read indices
        int idxAccIdx = prim["indices"].toInt(-1);
        if (idxAccIdx >= 0) {
            size_t idxCount = 0;
            const uint8_t *idxBuf = readAccessorBuffer(idxAccIdx, &idxCount, &compType, &typeStr);
            if (idxBuf) {
                for (size_t i = 0; i + 2 < idxCount; i += 3) {
                    uint32_t i0 = 0, i1 = 0, i2 = 0;
                    if (compType == 5123) { // UNSIGNED_SHORT
                        const uint16_t *u16 = reinterpret_cast<const uint16_t *>(idxBuf);
                        i0 = u16[i];
                        i1 = u16[i + 1];
                        i2 = u16[i + 2];
                    } else if (compType == 5125) { // UNSIGNED_INT
                        const uint32_t *u32 = reinterpret_cast<const uint32_t *>(idxBuf);
                        i0 = u32[i];
                        i1 = u32[i + 1];
                        i2 = u32[i + 2];
                    } else if (compType == 5121) { // UNSIGNED_BYTE
                        i0 = idxBuf[i];
                        i1 = idxBuf[i + 1];
                        i2 = idxBuf[i + 2];
                    }
                    mesh->triangles.push_back({vertexBase + i0, vertexBase + i1, vertexBase + i2, {}});
                }
            }
        } else {
            // Non-indexed triangles
            for (size_t i = 0; i + 2 < vertexCount; i += 3) {
                mesh->triangles.push_back({vertexBase + static_cast<uint32_t>(i),
                                           vertexBase + static_cast<uint32_t>(i + 1),
                                           vertexBase + static_cast<uint32_t>(i + 2),
                                           {}});
            }
        }
    }

    if (mesh->vertices.empty() || mesh->triangles.empty()) {
        if (error)
            *error = "No geometric triangles found in GLB";
        return nullptr;
    }

    mesh->computeNormalsAndBounds();
    return mesh;
}

} // namespace Services
