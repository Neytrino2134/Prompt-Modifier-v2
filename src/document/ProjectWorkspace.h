#pragma once
#include "ReactDocument.h"
#include "canvas/CanvasScene.h"
#include "commands/CommandHistory.h"
#include <QHash>
#include <QSizeF>

namespace Document {

// A retained render projection carries the full source record, including unsupported controls.
class ReactNodeEntity final : public Canvas::NodeEntity {
public:
    ReactNodeEntity(Canvas::EntityId renderId, QJsonObject source);
    QJsonObject sourceJson() const;
    QString sourceId() const { return m_source[QLatin1String("id")].toString(); }
    bool supportsTextEditing() const;
    bool isMovable() const override { return !m_source[QLatin1String("isPinned")].toBool(); }
    float collapsedHeight() const override { return 44.0f; }
    QString editableText() const;
    QString sourceValue() const { return m_source[QLatin1String("value")].toString(); }
    void setSourceValue(const QString& value);
private:
    void refreshPreview();
    QJsonObject m_source;
    Canvas::Rect m_initialBounds;
};

struct WorkspaceTab {
    QString id, name;
    std::shared_ptr<Canvas::CanvasScene> scene = std::make_shared<Canvas::CanvasScene>();
    std::shared_ptr<Canvas::CanvasCamera> camera = std::make_shared<Canvas::CanvasCamera>();
    std::shared_ptr<Commands::CommandHistory> history = std::make_shared<Commands::CommandHistory>();
    Canvas::Point2D initialCamera;
    float initialZoom = 1;
    QJsonObject sourceState;
    QHash<QString, Canvas::EntityId> nodeIds;
    QHash<QString, Canvas::EntityId> groupIds;
    QHash<Canvas::ConnectionId, QJsonObject> connectionRecords;
    QHash<QString, Canvas::ConnectionId> connectionIds;
    QJsonArray unprojectedConnections;
};

class ProjectWorkspace {
public:
    static std::unique_ptr<ProjectWorkspace> create(const ReactDocument& document, QSizeF viewport, QString* error = nullptr);
    const std::vector<std::shared_ptr<WorkspaceTab>>& tabs() const { return m_tabs; }
    std::shared_ptr<WorkspaceTab> activeTab() const;
    bool activate(const QString& tabId);
    std::shared_ptr<WorkspaceTab> addTab(const QString& name);
    void setViewport(QSizeF viewport);
    DecodeResult snapshot() const;
    bool editText(const QString& sourceNodeId, const QString& text, QString* error = nullptr);
    std::shared_ptr<ReactNodeEntity> addTextNode(bool note, Canvas::Point2D center);
    bool isModified() const;
    void markSaved(const ReactDocument& document) { m_savedJson = document.json(); }
    QStringList warnings() const { return m_warnings; }
private:
    QJsonObject snapshotJson() const;
    QJsonObject capture(const WorkspaceTab& tab) const;
    QJsonObject m_root, m_savedJson;
    Format m_format{Format::Canvas};
    QString m_activeId;
    QSizeF m_viewport;
    std::vector<std::shared_ptr<WorkspaceTab>> m_tabs;
    QStringList m_warnings;
};
} // namespace Document
