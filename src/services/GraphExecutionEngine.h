#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>
#include <functional>
#include <map>

#include "../canvas/CanvasScene.h"
#include "../core/execution/PortValue.h"

namespace Services {

class GraphExecutionEngine : public QObject {
    Q_OBJECT

  public:
    static GraphExecutionEngine &instance();

    void executeGraph(Canvas::CanvasScene &scene,
                      std::function<void(bool success, const QString &message)> onComplete = nullptr,
                      const QString &documentId = {}, Canvas::EntityId targetNode = 0);
    void cancelExecution();
    bool isRunning() const {
        return m_isRunning;
    }

  signals:
    void stepStarted(const QString &nodeTitle, const QString &action);
    void stepCompleted(const QString &nodeTitle, bool success);
    void pipelineFinished(bool success, const QString &summary);

  private:
    struct NodeExecutionContext;
    void resolveNodeInputs(NodeExecutionContext &context);
    void executeTextInput(NodeExecutionContext &context);
    void executeImageInput(NodeExecutionContext &context);
    void executePromptProcessor(NodeExecutionContext &context);
    void executeTranslator(NodeExecutionContext &context);
    void executePromptAnalyzer(NodeExecutionContext &context);
    void executePromptSanitizer(NodeExecutionContext &context);
    void executeDataReader(NodeExecutionContext &context);
    void executePromptSequenceEditor(NodeExecutionContext &context);
    void executeImageSequenceGenerator(NodeExecutionContext &context);
    void executeImageAnalyzer(NodeExecutionContext &context);
    void executeGeminiChat(NodeExecutionContext &context);
    void executeScriptGenerator(NodeExecutionContext &context);
    void executeVideoPromptProcessor(NodeExecutionContext &context);
    void executeThreeDViewer(NodeExecutionContext &context);
    void executeBatchPrepare(NodeExecutionContext &context);
    void executeThreeDGenerator(NodeExecutionContext &context);
    void executeImageEditor(NodeExecutionContext &context);
    void executeImageOutput(NodeExecutionContext &context);
    void executeComfyWorkflow(NodeExecutionContext &context);
    void executeImageViewer(NodeExecutionContext &context);
    void executeMediaViewer(NodeExecutionContext &context);
    void executeUnsupported(NodeExecutionContext &context);
    explicit GraphExecutionEngine(QObject *parent = nullptr);
    ~GraphExecutionEngine() override = default;

    void processNextNode(Canvas::CanvasScene &scene, size_t index,
                         std::function<void(bool success, const QString &message)> onComplete);
    std::shared_ptr<Canvas::NodeEntity> originNode(Canvas::CanvasScene &scene, Canvas::EntityId id) const;

    bool m_isRunning{false};
    bool m_cancelled{false};
    uint64_t m_runVersion{0};
    QString m_activeImageTask;
    QStringList m_activeEditorTasks;
    QString m_documentId;
    std::weak_ptr<Canvas::NodeEntity> m_activeEditorNode;
    QString m_activeTripoTask;
    std::weak_ptr<Canvas::NodeEntity> m_activeTripoNode;
    std::function<void(bool, const QString &)> m_completion;
    std::vector<Canvas::EntityId> m_executionOrder;
    std::map<Canvas::EntityId, std::shared_ptr<const Canvas::NodeEntity>> m_configurations;
    std::map<Canvas::EntityId, std::weak_ptr<Canvas::NodeEntity>> m_origins;
    std::vector<std::shared_ptr<const Canvas::ConnectionEntity>> m_connections;
    std::map<std::pair<Canvas::EntityId, std::string>, PortValue> m_portOutputs;
    std::map<Canvas::EntityId, PortValue> m_nodeOutputs;
};

} // namespace Services
