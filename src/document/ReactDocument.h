#pragma once

#include <QJsonObject>
#include <QJsonArray>
#include <QPointF>
#include <QStringList>
#include <optional>
#include <utility>

namespace Document {

// String values are the wire contract from React types.ts, never native enum ordinals.
enum class NodeType {
    TextInput, ImageInput, PromptProcessor, VideoPromptProcessor, ImageOutput, VideoOutput,
    PromptAnalyzer, CharacterAnalyzer, CharacterGenerator, CharacterCard, ImageAnalyzer,
    ImageEditor, ImageSequenceGenerator, PromptSequenceEditor, GeminiChat, Translator,
    ScriptGenerator, ScriptViewer, Note, RerouteDot, PromptSanitizer, DataReader, VideoEditor,
    MediaViewer, DataProtection, PoseCreator, ThreeDGenerator
};
QString nodeTypeName(NodeType type);
std::optional<NodeType> nodeTypeFromName(const QString& name);

// JSON is the single authoritative record. Optional and unknown fields survive edits.
class NodeRecord {
public:
    explicit NodeRecord(QJsonObject json) : m_json(std::move(json)) {}
    QString id() const { return m_json[QLatin1String("id")].toString(); }
    QString typeName() const { return m_json[QLatin1String("type")].toString(); }
    std::optional<NodeType> type() const { return nodeTypeFromName(typeName()); }
    QString title() const { return m_json[QLatin1String("title")].toString(); }
    QString value() const { return m_json[QLatin1String("value")].toString(); }
    QPointF position() const;
    void setPosition(QPointF position);
    void setValue(const QString& value) { m_json[QLatin1String("value")] = value; }
    void setTitle(const QString& title) { m_json[QLatin1String("title")] = title; }
    const QJsonObject& json() const { return m_json; }
private:
    QJsonObject m_json;
};

enum class Format { Canvas, Project };

class ReactDocument {
public:
    Format format() const { return m_format; }
    const QJsonObject& json() const { return m_json; }
    // For PMC this is the root; for PMP it is a tab's state. No render/GPU resources here.
    QJsonObject canvas(const QString& tabId = {}) const;
    bool replaceNode(const NodeRecord& node, const QString& tabId = {}, QString* error = nullptr);
    QString activeTabId() const { return m_json[QLatin1String("activeTabId")].toString(); }
private:
    friend class ReactDocumentCodec;
    QJsonObject m_json;
    Format m_format{Format::Canvas};
};

struct DecodeResult {
    std::optional<ReactDocument> document;
    QString error;
    QStringList warnings;
    explicit operator bool() const { return document.has_value(); }
};

class ReactDocumentCodec {
public:
    static DecodeResult decode(const QByteArray& bytes);
    static DecodeResult load(const QString& path);
    static bool save(const QString& path, const ReactDocument& document, QString* error = nullptr);
    static QByteArray encode(const ReactDocument& document);
};

} // namespace Document
