#include "GraphExecutionEngine.h"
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

void GraphExecutionEngine::executeGraph(Canvas::CanvasScene &scene,
                                        std::function<void(bool success, const QString &message)> onComplete,
                                        const QString &documentId, Canvas::EntityId targetNode) {
    if (m_isRunning) {
        if (onComplete)
            onComplete(false, "Graph execution already in progress.");
        return;
    }

    ++m_runVersion;
    m_completion = onComplete;
    m_documentId = documentId;
    m_activeEditorTasks.clear();
    m_isRunning = true;
    m_cancelled = false;
    m_executionOrder.clear();
    m_nodeOutputs.clear();
    m_portOutputs.clear();
    m_activeImageTask.clear();
    m_activeTripoTask.clear();

    m_configurations.clear();
    m_origins.clear();
    m_connections.clear();
    for (const auto &[id, entity] : scene.getAllEntities())
        if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity)) {
            m_configurations[id] = std::make_shared<const Canvas::NodeEntity>(*node);
            m_origins[id] = node;
        }
    for (const auto &[id, connection] : scene.getAllConnections())
        if (connection)
            m_connections.push_back(std::make_shared<const Canvas::ConnectionEntity>(*connection));
    std::sort(m_connections.begin(), m_connections.end(),
              [](const auto &a, const auto &b) { return a->getId() < b->getId(); });
    std::set<Canvas::EntityId> selected;
    if (targetNode) {
        if (!m_configurations.contains(targetNode)) {
            m_isRunning = false;
            m_completion = {};
            if (onComplete)
                onComplete(false, "Execution target does not exist.");
            return;
        }
        std::vector<Canvas::EntityId> pending{targetNode};
        while (!pending.empty()) {
            auto id = pending.back();
            pending.pop_back();
            if (!selected.insert(id).second)
                continue;
            for (const auto &connection : m_connections)
                if (connection->getToNodeId() == id)
                    pending.push_back(connection->getFromNodeId());
        }
    } else
        for (const auto &[id, node] : m_configurations)
            selected.insert(id);

    // 1. Collect all node entities
    std::map<Canvas::EntityId, int> inDegree;
    std::map<Canvas::EntityId, std::vector<Canvas::EntityId>> adj;

    // Iterate through entities to initialize graph nodes
    for (auto id : selected) {
        if (!m_configurations.contains(id)) {
            m_isRunning = false;
            m_completion = {};
            if (onComplete)
                onComplete(false, "Graph contains a dangling dependency.");
            return;
        }
        inDegree[id] = 0;
        adj[id] = {};
    }

    for (const auto &conn : m_connections) {
        if (!conn)
            continue;
        Canvas::EntityId fromId = conn->getFromNodeId();
        Canvas::EntityId toId = conn->getToNodeId();
        if (inDegree.find(toId) != inDegree.end()) {
            if (!inDegree.contains(fromId)) {
                m_isRunning = false;
                m_completion = {};
                if (onComplete)
                    onComplete(false, "Graph contains a dangling dependency.");
                return;
            }
            inDegree[toId]++;
            adj[fromId].push_back(toId);
        }
    }

    // 2. Queue all root nodes (in-degree == 0)
    std::queue<Canvas::EntityId> q;
    for (const auto &pair : inDegree) {
        if (pair.second == 0) {
            q.push(pair.first);
        }
    }

    while (!q.empty()) {
        Canvas::EntityId curr = q.front();
        q.pop();
        m_executionOrder.push_back(curr);

        for (Canvas::EntityId neighbor : adj[curr]) {
            inDegree[neighbor]--;
            if (inDegree[neighbor] == 0) {
                q.push(neighbor);
            }
        }
    }

    if (m_executionOrder.size() != inDegree.size()) {
        m_isRunning = false;
        m_completion = {};
        if (onComplete)
            onComplete(false, "Graph contains a cycle. No requests were submitted.");
        emit pipelineFinished(false, "Graph contains a cycle.");
        return;
    }
    if (m_executionOrder.empty()) {
        m_isRunning = false;
        AudioService::instance().playSound(SoundEffect::TaskError);
        if (onComplete)
            onComplete(false, "No executable nodes found in canvas graph.");
        return;
    }

    // 3. Begin step-by-step pipeline execution
    processNextNode(scene, 0, onComplete);
}

} // namespace Services
