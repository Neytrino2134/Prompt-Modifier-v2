#include "ReactDocument.h"
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <cmath>
#include <array>

namespace Document {
namespace {
constexpr std::array names = {
    "TEXT_INPUT", "IMAGE_INPUT", "PROMPT_PROCESSOR", "VIDEO_PROMPT_PROCESSOR", "IMAGE_OUTPUT", "VIDEO_OUTPUT",
    "PROMPT_ANALYZER", "CHARACTER_ANALYZER", "CHARACTER_GENERATOR", "CHARACTER_CARD", "IMAGE_ANALYZER",
    "IMAGE_EDITOR", "IMAGE_SEQUENCE_GENERATOR", "PROMPT_SEQUENCE_EDITOR", "GEMINI_CHAT", "TRANSLATOR",
    "SCRIPT_GENERATOR", "SCRIPT_VIEWER", "NOTE", "REROUTE_DOT", "PROMPT_SANITIZER", "DATA_READER", "VIDEO_EDITOR",
    "MEDIA_VIEWER", "DATA_PROTECTION", "POSE_CREATOR", "THREE_D_GENERATOR"
};
bool number(const QJsonValue& value) { return value.isDouble() && std::isfinite(value.toDouble()); }
bool point(const QJsonValue& value) {
    return value.isObject() && number(value[QLatin1String("x")]) && number(value[QLatin1String("y")]);
}
bool validateCanvas(const QJsonObject& canvas, QString& error, QStringList& warnings, const QString& path) {
    auto fail = [&](const QString& message) { error = path + ": " + message; return false; };
    if (!canvas.contains("nodes") && !canvas.contains("connections")) return fail("missing graph arrays");
    for (const auto* name : {"nodes", "connections", "groups"})
        if (canvas.contains(name) && !canvas[name].isArray()) return fail(QString(name) + " must be an array");
    QSet<QString> nodes;
    for (const auto& value : canvas[QLatin1String("nodes")].toArray()) {
        if (!value.isObject()) return fail("node must be an object");
        const auto node = value.toObject();
        const auto id = node[QLatin1String("id")].toString();
        if (id.isEmpty() || nodes.contains(id)) return fail("empty or duplicate node id: " + id);
        nodes.insert(id);
        if (!node[QLatin1String("type")].isString() || node[QLatin1String("type")].toString().isEmpty()) return fail("missing node type: " + id);
        if (!nodeTypeFromName(node[QLatin1String("type")].toString())) warnings << path + ": unknown node type retained: " + node[QLatin1String("type")].toString();
        if (!point(node[QLatin1String("position")]) || !number(node[QLatin1String("width")]) || !number(node[QLatin1String("height")]) ||
            node[QLatin1String("width")].toDouble() <= 0 || node[QLatin1String("height")].toDouble() <= 0) return fail("invalid node geometry: " + id);
        if (!node[QLatin1String("title")].isString() || !node[QLatin1String("value")].isString()) return fail("node title/value must be strings: " + id);
    }
    QSet<QString> edges;
    for (const auto& value : canvas[QLatin1String("connections")].toArray()) {
        if (!value.isObject()) return fail("connection must be an object");
        const auto edge = value.toObject();
        const auto id = edge[QLatin1String("id")].toString();
        if (id.isEmpty() || edges.contains(id)) return fail("empty or duplicate connection id: " + id);
        edges.insert(id);
        if (!edge[QLatin1String("fromNodeId")].isString() || !edge[QLatin1String("toNodeId")].isString()) return fail("invalid connection endpoints: " + id);
        for (const auto* name : {"fromHandleId", "toHandleId"})
            if (edge.contains(name) && !edge[name].isString()) return fail("invalid handle id: " + id);
        if (!nodes.contains(edge[QLatin1String("fromNodeId")].toString()) || !nodes.contains(edge[QLatin1String("toNodeId")].toString()))
            warnings << path + ": dangling connection retained: " + id;
    }
    QSet<QString> groups;
    for (const auto& value : canvas[QLatin1String("groups")].toArray()) {
        if (!value.isObject()) return fail("group must be an object");
        const auto group = value.toObject();
        const auto id = group[QLatin1String("id")].toString();
        if (id.isEmpty() || groups.contains(id)) return fail("empty or duplicate group id: " + id);
        groups.insert(id);
        if (!group[QLatin1String("nodeIds")].isArray() || !point(group[QLatin1String("position")]) ||
            !number(group[QLatin1String("width")]) || !number(group[QLatin1String("height")]) ||
            group[QLatin1String("width")].toDouble() <= 0 || group[QLatin1String("height")].toDouble() <= 0 || !group[QLatin1String("title")].isString())
            return fail("invalid group: " + id);
        for (const auto& member : group[QLatin1String("nodeIds")].toArray()) {
            if (!member.isString()) return fail("invalid group member: " + id);
            if (!nodes.contains(member.toString())) warnings << path + ": missing group member retained: " + member.toString();
        }
    }
    if (canvas.contains("viewTransform")) {
        const auto transform = canvas[QLatin1String("viewTransform")].toObject();
        if (!canvas[QLatin1String("viewTransform")].isObject() || !number(transform[QLatin1String("scale")]) || transform[QLatin1String("scale")].toDouble() <= 0 ||
            !point(transform[QLatin1String("translate")])) return fail("invalid viewTransform");
    }
    if (canvas.contains("nodeIdCounter") && (!number(canvas[QLatin1String("nodeIdCounter")]) || canvas[QLatin1String("nodeIdCounter")].toDouble() < 0 ||
        std::floor(canvas[QLatin1String("nodeIdCounter")].toDouble()) != canvas[QLatin1String("nodeIdCounter")].toDouble())) return fail("invalid nodeIdCounter");
    if (canvas.contains("fullSizeImageCache") && !canvas[QLatin1String("fullSizeImageCache")].isObject()) return fail("invalid fullSizeImageCache");
    return true;
}
}

QString nodeTypeName(NodeType type) {
    const auto index = static_cast<size_t>(type);
    return index < names.size() ? QString::fromLatin1(names[index]) : QString{};
}
std::optional<NodeType> nodeTypeFromName(const QString& name) {
    for (size_t i = 0; i < names.size(); ++i) if (name == QLatin1String(names[i])) return static_cast<NodeType>(i);
    return std::nullopt;
}
QPointF NodeRecord::position() const {
    const auto position = m_json[QLatin1String("position")].toObject();
    return {position[QLatin1String("x")].toDouble(), position[QLatin1String("y")].toDouble()};
}
void NodeRecord::setPosition(QPointF position) {
    auto record = m_json[QLatin1String("position")].toObject();
    record[QLatin1String("x")] = position.x(); record[QLatin1String("y")] = position.y();
    m_json[QLatin1String("position")] = record;
}
QJsonObject ReactDocument::canvas(const QString& tabId) const {
    if (m_format == Format::Canvas) return m_json;
    const auto target = tabId.isEmpty() ? activeTabId() : tabId;
    for (const auto& tab : m_json[QLatin1String("tabs")].toArray()) if (tab[QLatin1String("id")].toString() == target) return tab[QLatin1String("state")].toObject();
    return {};
}
bool ReactDocument::replaceNode(const NodeRecord& node, const QString& tabId, QString* error) {
    auto state = canvas(tabId);
    auto nodes = state[QLatin1String("nodes")].toArray();
    bool found = false;
    for (qsizetype i = 0; i < nodes.size(); ++i) if (nodes[i][QLatin1String("id")].toString() == node.id()) {
        nodes[i] = node.json(); found = true; break;
    }
    if (!found) { if (error) *error = "Node/tab was not found"; return false; }
    state[QLatin1String("nodes")] = nodes;
    QString failure; QStringList warnings;
    if (!validateCanvas(state, failure, warnings, "canvas")) { if (error) *error = failure; return false; }
    if (m_format == Format::Canvas) m_json = state;
    else {
        auto tabs = m_json[QLatin1String("tabs")].toArray();
        const auto target = tabId.isEmpty() ? activeTabId() : tabId;
        for (qsizetype i = 0; i < tabs.size(); ++i) if (tabs[i][QLatin1String("id")].toString() == target) {
            auto tab = tabs[i].toObject(); tab[QLatin1String("state")] = state; tabs[i] = tab; break;
        }
        m_json[QLatin1String("tabs")] = tabs;
    }
    if (error) error->clear();
    return true;
}
DecodeResult ReactDocumentCodec::decode(const QByteArray& bytes) {
    DecodeResult result;
    QJsonParseError parseError;
    const auto parsed = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
        result.error = "Invalid JSON object: " + parseError.errorString(); return result;
    }
    const auto root = parsed.object();
    const auto marker = root[QLatin1String("type")].toString();
    if (!marker.isEmpty() && marker != "prompt-modifier-project" && marker != "prompt-modifier-canvas") {
        result.error = "Unsupported document type: " + marker; return result;
    }
    if (root.contains("version") && (!number(root[QLatin1String("version")]) || root[QLatin1String("version")].toDouble() != 1)) {
        result.error = "Unsupported document version"; return result;
    }
    ReactDocument document;
    document.m_json = root;
    if (marker == "prompt-modifier-project" || (marker.isEmpty() && root.contains("tabs"))) {
        document.m_format = Format::Project;
        if (!root[QLatin1String("tabs")].isArray() || root[QLatin1String("tabs")].toArray().isEmpty()) { result.error = "Project has no tabs"; return result; }
        QSet<QString> ids;
        for (const auto& value : root[QLatin1String("tabs")].toArray()) {
            const auto tab = value.toObject(); const auto id = tab[QLatin1String("id")].toString();
            if (!value.isObject() || id.isEmpty() || ids.contains(id) || !tab[QLatin1String("name")].isString() || !tab[QLatin1String("state")].isObject()) {
                result.error = "Invalid or duplicate tab: " + id; return result;
            }
            ids.insert(id);
            if (!validateCanvas(tab[QLatin1String("state")].toObject(), result.error, result.warnings, "tab " + id)) return result;
        }
        if (!root[QLatin1String("activeTabId")].isString() || !ids.contains(root[QLatin1String("activeTabId")].toString())) {
            result.error = "Active tab does not exist"; return result;
        }
        for (const auto* name : {"settings", "catalogs"}) if (root.contains(name) && !root[name].isObject()) {
            result.error = QString(name) + " must be an object"; return result;
        }
    } else if (!validateCanvas(root, result.error, result.warnings, "canvas")) return result;
    result.document = std::move(document);
    return result;
}
DecodeResult ReactDocumentCodec::load(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { DecodeResult result; result.error = file.errorString(); return result; }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) { DecodeResult result; result.error = file.errorString(); return result; }
    return decode(bytes);
}
QByteArray ReactDocumentCodec::encode(const ReactDocument& document) {
    return QJsonDocument(document.json()).toJson(QJsonDocument::Indented);
}
bool ReactDocumentCodec::save(const QString& path, const ReactDocument& document, QString* error) {
    const auto bytes = encode(document);
    const auto valid = decode(bytes);
    if (!valid) { if (error) *error = valid.error; return false; }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = file.errorString(); return false;
    }
    if (error) error->clear();
    return true;
}
} // namespace Document
