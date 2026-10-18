#include "GraphExecutionEngine.h"
#include "NotificationEvents.h"
#include "GraphExecutionContext.h"
#include "GeminiClient.h"
#include "AudioService.h"
#include "TripoClient.h"
#include "core/batch/BatchPrepareNodeState.h"
#include "ImageEditorPlan.h"
#include "ImageInputService.h"
#include "ImageExecutionService.h"
#include "ComfyWorkflow.h"
#include "GeminiChatService.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QUuid>
#include <queue>
#include <set>
#include <map>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QThreadPool>
#include <QPointer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>

namespace Services {

GraphExecutionEngine &GraphExecutionEngine::instance() {
    static GraphExecutionEngine s_engine;
    return s_engine;
}

GraphExecutionEngine::GraphExecutionEngine(QObject *parent) : QObject(parent) {}

void GraphExecutionEngine::cancelExecution() {
    if (!m_isRunning)
        return;
    ++m_runVersion;
    if (!m_activeImageTask.isEmpty()) {
        const auto id = m_activeImageTask;
        m_activeImageTask.clear();
        GenerationQueue::instance().cancel(id);
    }
    if (auto node = m_activeEditorNode.lock()) {
        node->setGenerating(false);
        node->setProperty("active_task_ids", "");
        for (const auto &[key, value] : node->getProperties())
            if (key.starts_with("frame_status_") && (value == "queued" || value == "running"))
                node->setProperty(key, "cancelled");
    }
    m_activeEditorNode.reset();
    const auto editorTasks = m_activeEditorTasks;
    m_activeEditorTasks.clear();
    for (const auto &id : editorTasks)
        GenerationQueue::instance().cancel(id);
    if (auto node = m_activeTripoNode.lock()) {
        node->setProperty("threed_status", "interrupted");
        node->setProperty("threed_error", "Local monitoring stopped; remote task may continue.");
    }
    m_activeTripoNode.reset();
    if (!m_activeTripoTask.isEmpty()) {
        const auto id = m_activeTripoTask;
        m_activeTripoTask.clear();
        TripoClient::instance().cancelTask(id);
    }
    auto complete = std::move(m_completion);
    m_cancelled = true;
    emit pipelineFinished(false, "Cancelled");
    if (complete)
        complete(false, "Cancelled");
    m_isRunning = false;
}

std::shared_ptr<Canvas::NodeEntity> GraphExecutionEngine::originNode(Canvas::CanvasScene &scene,
                                                                     Canvas::EntityId id) const {
    auto it = m_origins.find(id);
    if (it == m_origins.end())
        return {};
    auto node = it->second.lock();
    return node && scene.getEntity(id) == node ? node : nullptr;
}

void GraphExecutionEngine::processNextNode(
    Canvas::CanvasScene &scene, size_t index,
    std::function<void(bool success, const QString &message)> onComplete) {
    if (m_cancelled) {
        m_isRunning = false;
        AudioService::instance().playSound(SoundEffect::TaskError);
        emit pipelineFinished(false, "Graph execution cancelled by user.");
        if (onComplete)
            onComplete(false, "Cancelled");
        return;
    }

    if (index >= m_executionOrder.size()) {
        m_isRunning = false;
        AudioService::instance().playSound(SoundEffect::TaskSuccess);
        emit pipelineFinished(true, "Pipeline completed successfully!");
        Notifications::post("Выполнение графа завершено", "success",{},true);
        if (onComplete)
            onComplete(true, "All nodes processed successfully.");
        return;
    }

    Canvas::EntityId nodeId = m_executionOrder[index];
    auto node = originNode(scene, nodeId);
    if (!node) {
        m_isRunning = false;
        m_completion = {};
        emit pipelineFinished(false, "Graph origin changed during execution.");
        if (onComplete)
            onComplete(false, "Graph origin changed during execution.");
        return;
    }
    auto config = std::make_shared<Canvas::NodeEntity>(*m_configurations.at(nodeId));

    NodeExecutionContext context(scene, index, onComplete, nodeId, node, config);
    resolveNodeInputs(context);
    emit stepStarted(context.title, "Processing node...");
    if (context.kind == Canvas::NodeKind::TextInput)
        executeTextInput(context);
    else if (context.kind == Canvas::NodeKind::ImageInput)
        executeImageInput(context);
    else if (context.kind == Canvas::NodeKind::PromptProcessor)
        executePromptProcessor(context);
    else if (context.kind == Canvas::NodeKind::Translator)
        executeTranslator(context);
    else if (context.kind == Canvas::NodeKind::PromptAnalyzer)
        executePromptAnalyzer(context);
    else if (context.kind == Canvas::NodeKind::PromptSanitizer)
        executePromptSanitizer(context);
    else if (context.kind == Canvas::NodeKind::DataReader)
        executeDataReader(context);
    else if (context.kind == Canvas::NodeKind::PromptSequenceEditor)
        executePromptSequenceEditor(context);
    else if (context.kind == Canvas::NodeKind::ImageSequenceGenerator)
        executeImageSequenceGenerator(context);
    else if (context.kind == Canvas::NodeKind::ImageAnalyzer ||
             context.kind == Canvas::NodeKind::CharacterAnalyzer)
        executeImageAnalyzer(context);
    else if (context.kind == Canvas::NodeKind::GeminiChat)
        executeGeminiChat(context);
    else if (context.kind == Canvas::NodeKind::ScriptGenerator)
        executeScriptGenerator(context);
    else if (context.kind == Canvas::NodeKind::VideoPromptProcessor)
        executeVideoPromptProcessor(context);
    else if (context.kind == Canvas::NodeKind::ThreeDViewer)
        executeThreeDViewer(context);
    else if (context.kind == Canvas::NodeKind::BatchPrepare)
        executeBatchPrepare(context);
    else if (context.kind == Canvas::NodeKind::ThreeDGenerator)
        executeThreeDGenerator(context);
    else if (context.kind == Canvas::NodeKind::ImageEditor)
        executeImageEditor(context);
    else if (context.kind == Canvas::NodeKind::ImageOutput)
        executeImageOutput(context);
    else if (context.kind == Canvas::NodeKind::ComfyWorkflow)
        executeComfyWorkflow(context);
    else if (context.kind == Canvas::NodeKind::ImageViewer)
        executeImageViewer(context);
    else if (context.kind == Canvas::NodeKind::MediaViewer || context.kind == Canvas::NodeKind::Note ||
             context.kind == Canvas::NodeKind::RerouteDot ||
             context.kind == Canvas::NodeKind::CharacterCard ||
             context.kind == Canvas::NodeKind::ScriptViewer)
        executeMediaViewer(context);
    else
        executeUnsupported(context);
}
} // namespace Services
