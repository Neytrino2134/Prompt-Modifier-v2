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
    static GraphExecutionEngine& instance();

    void executeGraph(Canvas::CanvasScene& scene, std::function<void(bool success, const QString& message)> onComplete = nullptr, const QString& documentId = {});
    void cancelExecution();
    bool isRunning() const { return m_isRunning; }

signals:
    void stepStarted(const QString& nodeTitle, const QString& action);
    void stepCompleted(const QString& nodeTitle, bool success);
    void pipelineFinished(bool success, const QString& summary);

private:
    explicit GraphExecutionEngine(QObject* parent = nullptr);
    ~GraphExecutionEngine() override = default;

    void processNextNode(Canvas::CanvasScene& scene, size_t index, std::function<void(bool success, const QString& message)> onComplete);

    bool m_isRunning{false};
    bool m_cancelled{false};
    uint64_t m_runVersion{0};
    QString m_activeImageTask;
    QStringList m_activeEditorTasks;
    QString m_documentId;
    std::weak_ptr<Canvas::NodeEntity> m_activeEditorNode;
    QString m_activeTripoTask;
    std::weak_ptr<Canvas::NodeEntity> m_activeTripoNode;
    std::function<void(bool,const QString&)> m_completion;
    std::vector<Canvas::EntityId> m_executionOrder;
    std::map<std::pair<Canvas::EntityId,std::string>,PortValue> m_portOutputs;
    std::map<Canvas::EntityId, PortValue> m_nodeOutputs;
};

} // namespace Services
