#pragma once
#include "GraphExecutionEngine.h"
#include "ImageEditorPlan.h"
#include <QMap>
#include <QSet>

namespace Services {
// Per-node data is borrowed during dispatch; async callbacks retain their existing captures.
struct GraphExecutionEngine::NodeExecutionContext {
    Canvas::CanvasScene &scene;
    size_t index;
    std::function<void(bool, const QString &)> onComplete;
    Canvas::EntityId nodeId;
    std::shared_ptr<Canvas::NodeEntity> node;
    std::shared_ptr<Canvas::NodeEntity> config;
    QString title;
    Canvas::NodeKind kind;
    QString incomingText, incomingImage;
    QStringList incomingImages;
    QMap<QString, QStringList> comfyRoles;
    QSet<QString> connectedComfyRoles;
    QString comfyMask;
    PortValue relayValue;
    bool hasRelayValue{false};
    std::vector<PortValue> readerInputs;
    EditorInputs editorInputs;
    std::vector<std::shared_ptr<const Canvas::ConnectionEntity>> upstream;

    NodeExecutionContext(Canvas::CanvasScene &scene, size_t index,
                         std::function<void(bool, const QString &)> completion, Canvas::EntityId id,
                         std::shared_ptr<Canvas::NodeEntity> node, std::shared_ptr<Canvas::NodeEntity> config)
        : scene(scene), index(index), onComplete(std::move(completion)), nodeId(id), node(std::move(node)),
          config(std::move(config)), title(QString::fromStdString(this->config->getTitle())),
          kind(this->config->getKind()) {}
};
} // namespace Services
