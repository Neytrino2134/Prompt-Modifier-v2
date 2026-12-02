#include "GlbModelLoader.h"
#include <QBuffer>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuaternion>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>

namespace Services {
namespace {
QJsonObject objectAt(const QJsonArray& array, int index) {
    return index >= 0 && index < array.size() ? array.at(index).toObject() : QJsonObject{};
}

float component(const char* ptr) {
    float value;
    std::memcpy(&value, ptr, sizeof(value));
    return value;
}

struct Accessor {
    QByteArrayView bytes;
    qsizetype count{}, stride{};
    int componentType{};
    const char* at(qsizetype index) const { return bytes.data() + index * stride; }
};

QMatrix4x4 nodeTransform(const QJsonObject& node) {
    QMatrix4x4 matrix;
    const auto values = node["matrix"].toArray();
    if (values.size() == 16) {
        for (int i = 0; i < 16; ++i) matrix(i % 4, i / 4) = float(values[i].toDouble());
        return matrix;
    }
    const auto t = node["translation"].toArray(), r = node["rotation"].toArray(), s = node["scale"].toArray();
    if (t.size() == 3) matrix.translate(float(t[0].toDouble()), float(t[1].toDouble()), float(t[2].toDouble()));
    if (r.size() == 4)
        matrix.rotate(QQuaternion(float(r[3].toDouble()), float(r[0].toDouble()),
                                  float(r[1].toDouble()), float(r[2].toDouble())).normalized());
    if (s.size() == 3) matrix.scale(float(s[0].toDouble(1)), float(s[1].toDouble(1)), float(s[2].toDouble(1)));
    return matrix;
}
}

std::shared_ptr<GlbMesh> GlbModelLoader::parseGlb(const QByteArray& data, const QString& name, QString* error) {
    const auto fail = [error](const QString& reason) -> std::shared_ptr<GlbMesh> {
        if (error) *error = reason;
        return {};
    };
    if (error) error->clear();
    if (data.size() < 12 || qFromLittleEndian<quint32>(data.constData()) != 0x46546c67 ||
        qFromLittleEndian<quint32>(data.constData() + 4) != 2 ||
        qFromLittleEndian<quint32>(data.constData() + 8) != data.size())
        return fail("Invalid or unsupported GLB 2.0 header.");

    QByteArrayView json, bin;
    for (qsizetype offset = 12; offset < data.size();) {
        if (data.size() - offset < 8) return fail("Truncated GLB chunk header.");
        const auto length = qFromLittleEndian<quint32>(data.constData() + offset);
        const auto kind = qFromLittleEndian<quint32>(data.constData() + offset + 4);
        offset += 8;
        if (length > data.size() - offset) return fail("Truncated GLB chunk.");
        if (kind == 0x4e4f534a && json.empty()) json = QByteArrayView(data.constData() + offset, length);
        if (kind == 0x004e4942 && bin.empty()) bin = QByteArrayView(data.constData() + offset, length);
        offset += length;
    }
    const auto root = QJsonDocument::fromJson(json.toByteArray()).object();
    if (root.isEmpty() || bin.empty()) return fail("GLB JSON or binary data is missing.");
    const auto accessors = root["accessors"].toArray(), views = root["bufferViews"].toArray();
    const auto meshes = root["meshes"].toArray(), nodes = root["nodes"].toArray();
    const auto textures = root["textures"].toArray(), images = root["images"].toArray();
    const auto boundedView = [&](int index) -> QByteArrayView {
        const auto view = objectAt(views, index);
        const auto offset = view["byteOffset"].toInteger(0), length = view["byteLength"].toInteger(-1);
        if (view["buffer"].toInt(0) != 0 || offset < 0 || length <= 0 ||
            offset > bin.size() || length > bin.size() - offset) return {};
        return bin.sliced(offset, length);
    };
    const auto readAccessor = [&](int index, const QString& shape, int lanes) -> Accessor {
        const auto a = objectAt(accessors, index);
        const auto viewIndex = a["bufferView"].toInt(-1);
        const auto view = boundedView(viewIndex);
        const auto count = a["count"].toInteger(0), offset = a["byteOffset"].toInteger(0);
        const int type = a["componentType"].toInt(0);
        const int size = type == 5121 ? 1 : type == 5123 ? 2 : (type == 5125 || type == 5126 ? 4 : 0);
        const auto step = objectAt(views, viewIndex)["byteStride"].toInteger(size * lanes);
        if (view.empty() || size == 0 || a["type"].toString() != shape || a.contains("sparse") ||
            count <= 0 || offset < 0 || offset > view.size() || step < size * lanes ||
            view.size() - offset < size * lanes || count - 1 > (view.size() - offset - size * lanes) / step)
            return {};
        return {view.sliced(offset), count, step, type};
    };
    const auto model = std::make_shared<GlbMesh>();
    model->name = name;
    QHash<int, QImage> decoded;
    qint64 textureBytes = 0;
    const auto loadTexture = [&](const QJsonObject& textureInfo) -> QImage {
        const auto texture = objectAt(textures, textureInfo["index"].toInt(-1));
        const int source = texture["source"].toInt(-1);
        if (source < 0 || textureInfo["texCoord"].toInt(0) != 0) return {};
        if (!decoded.contains(source) && textureBytes < 128LL * 1024 * 1024) {
            const auto image = objectAt(images, source);
            const auto encoded = boundedView(image["bufferView"].toInt(-1));
            QBuffer buffer;
            buffer.setData(encoded.toByteArray());
            buffer.open(QIODevice::ReadOnly);
            QImageReader reader(&buffer);
            const auto size = reader.size();
            if (size.isValid() && qint64(size.width()) * size.height() <= 67'108'864) {
                if (qMax(size.width(), size.height()) > 2048)
                    reader.setScaledSize(size.scaled(2048, 2048, Qt::KeepAspectRatio));
                auto image = reader.read().convertToFormat(QImage::Format_RGBA8888);
                textureBytes += image.sizeInBytes();
                decoded.insert(source, std::move(image));
            }
        }
        return decoded.value(source);
    };
    for (const auto& item : root["materials"].toArray()) {
        const auto material = item.toObject();
        const auto pbr = material["pbrMetallicRoughness"].toObject();
        GlbMaterial result;
        const auto factor = pbr["baseColorFactor"].toArray();
        if (factor.size() == 4)
            result.baseColor = QColor::fromRgbF(factor[0].toDouble(1), factor[1].toDouble(1),
                                              factor[2].toDouble(1), factor[3].toDouble(1));
        if (material["alphaMode"].toString() == "MASK") result.alphaCutoff = float(material["alphaCutoff"].toDouble(.5));
        result.baseTexture = loadTexture(pbr["baseColorTexture"].toObject());
        result.metallicRoughnessTexture = loadTexture(pbr["metallicRoughnessTexture"].toObject());
        // glTF defaults both factors to 1.0, which turns plain exports into chrome. Without a
        // metallic-roughness map a missing factor means matte dielectric; explicit factors win.
        const bool mapped = !result.metallicRoughnessTexture.isNull();
        result.metallic = float(pbr["metallicFactor"].toDouble(mapped ? 1. : 0.));
        result.roughness = float(pbr["roughnessFactor"].toDouble(mapped ? 1. : .85));
        model->materials.push_back(std::move(result));
    }

    QString sceneError;
    const auto appendMesh = [&](int index, const QMatrix4x4& transform) {
        if (!sceneError.isEmpty()) return;
        const auto normalMatrix = transform.normalMatrix();
        const auto mapNormal = [&](const QVector3D& v) {
            return QVector3D(normalMatrix(0,0)*v.x()+normalMatrix(0,1)*v.y()+normalMatrix(0,2)*v.z(),
                             normalMatrix(1,0)*v.x()+normalMatrix(1,1)*v.y()+normalMatrix(1,2)*v.z(),
                             normalMatrix(2,0)*v.x()+normalMatrix(2,1)*v.y()+normalMatrix(2,2)*v.z()).normalized();
        };
        const bool mirror = transform.determinant() < 0;
        for (const auto& value : objectAt(meshes, index)["primitives"].toArray()) {
            const auto primitive = value.toObject();
            if (primitive["mode"].toInt(4) != 4) continue;
            const auto attrs = primitive["attributes"].toObject();
            const auto positions = readAccessor(attrs["POSITION"].toInt(-1), "VEC3", 3);
            auto normals = readAccessor(attrs["NORMAL"].toInt(-1), "VEC3", 3);
            auto uv = readAccessor(attrs["TEXCOORD_0"].toInt(-1), "VEC2", 2);
            if (positions.componentType != 5126) continue;
            if (normals.componentType != 5126 || normals.count != positions.count) normals = {};
            if (uv.componentType != 5126 || uv.count != positions.count) uv = {};
            const bool indexed = primitive.contains("indices");
            const auto indices = readAccessor(primitive["indices"].toInt(-1), "SCALAR", 1);
            if (indexed && (indices.count == 0 || indices.componentType == 5126)) continue;
            const auto count = indexed ? indices.count : positions.count;
            if (quint64(model->vertices.size()) + positions.count > quint64(std::numeric_limits<quint32>::max()) + 1) {
                sceneError = "GLB scene cannot be represented with 32-bit vertex indices.";
                return;
            }
            const auto indexAt = [&](qsizetype i) -> quint32 {
                if (!indexed) return quint32(i);
                const auto* bytes = indices.at(i);
                if (indices.componentType == 5121) return static_cast<quint8>(*bytes);
                if (indices.componentType == 5123) return qFromLittleEndian<quint16>(bytes);
                return qFromLittleEndian<quint32>(bytes);
            };
            const auto firstVertex = quint32(model->vertices.size());
            if (model->vertices.empty()) model->vertices.reserve(positions.count);
            for (qsizetype i = 0; i < positions.count; ++i) {
                const auto* p = positions.at(i);
                auto vertex = GlbVertex{transform.map(QVector3D(component(p), component(p+4), component(p+8))), {}, {1,1,1}, {}};
                if (!std::isfinite(vertex.position.x()) || !std::isfinite(vertex.position.y()) ||
                    !std::isfinite(vertex.position.z())) {
                    model->vertices.resize(firstVertex);
                    return;
                }
                if (normals.count) {
                    const auto* n = normals.at(i);
                    vertex.normal = mapNormal({component(n), component(n+4), component(n+8)});
                }
                if (uv.count) { const auto* t = uv.at(i); vertex.uv = {component(t), component(t+4)}; }
                model->vertices.push_back(vertex);
            }
            const auto start = model->triangles.size();
            if (model->triangles.empty()) model->triangles.reserve(count / 3);
            for (qsizetype i = 0; i+2 < count; i += 3) {
                const auto a = indexAt(i), b = indexAt(i+1), c = indexAt(i+2);
                if (a >= positions.count || b >= positions.count || c >= positions.count) continue;
                model->triangles.push_back({firstVertex+a, firstVertex+(mirror?c:b), firstVertex+(mirror?b:c), {}});
            }
            if (model->triangles.size() > start)
                model->primitives.push_back({start, model->triangles.size()-start, primitive["material"].toInt(-1)});
        }
    };
    if (nodes.isEmpty()) {
        for (int i = 0; i < meshes.size() && sceneError.isEmpty(); ++i) appendMesh(i, {});
    } else {
        auto roots = objectAt(root["scenes"].toArray(), root["scene"].toInt(0))["nodes"].toArray();
        if (roots.isEmpty() && root["scenes"].toArray().isEmpty()) {
            QSet<int> children;
            for (const auto& node : nodes)
                for (const auto& child : node.toObject()["children"].toArray()) children.insert(child.toInt(-1));
            for (int i = 0; i < nodes.size(); ++i) if (!children.contains(i)) roots.append(i);
        }
        QSet<int> ancestry;
        int visits = 0;
        const std::function<void(int, const QMatrix4x4&)> visit = [&](int index, const QMatrix4x4& parent) {
            if (!sceneError.isEmpty() || index < 0 || index >= nodes.size() || ancestry.contains(index)) return;
            if (ancestry.size() >= 128 || ++visits > 100'000) {
                sceneError = "GLB scene hierarchy is too deep or has too many node instances.";
                return;
            }
            const auto node = objectAt(nodes,index);
            const auto transform = parent * nodeTransform(node);
            appendMesh(node["mesh"].toInt(-1), transform);
            ancestry.insert(index);
            for (const auto& child : node["children"].toArray()) visit(child.toInt(-1), transform);
            ancestry.remove(index);
        };
        for (const auto& root : roots) visit(root.toInt(-1), {});
    }
    if (!sceneError.isEmpty()) return fail(sceneError);
    if (model->triangles.empty()) return fail("No supported triangle meshes in GLB. Compressed or sparse geometry needs decoding before preview.");
    model->computeNormalsAndBounds();
    return model;
}
}
