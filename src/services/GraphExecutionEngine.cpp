#include "GraphExecutionEngine.h"
#include "GeminiClient.h"
#include "AudioService.h"
#include <queue>
#include <set>
#include <map>

namespace Services {

GraphExecutionEngine& GraphExecutionEngine::instance() {
    static GraphExecutionEngine s_engine;
    return s_engine;
}

GraphExecutionEngine::GraphExecutionEngine(QObject* parent)
    : QObject(parent) {
}

void GraphExecutionEngine::cancelExecution() {
    m_cancelled = true;
    m_isRunning = false;
}

void GraphExecutionEngine::executeGraph(Canvas::CanvasScene& scene, std::function<void(bool success, const QString& message)> onComplete) {
    if (m_isRunning) {
        if (onComplete) onComplete(false, "Graph execution already in progress.");
        return;
    }

    m_isRunning = true;
    m_cancelled = false;
    m_executionOrder.clear();
    m_nodeOutputs.clear();

    const auto& connections = scene.getAllConnections();

    // 1. Collect all node entities
    std::map<Canvas::EntityId, int> inDegree;
    std::map<Canvas::EntityId, std::vector<Canvas::EntityId>> adj;

    // Iterate through entities to initialize graph nodes
    auto allEntities = scene.queryVisible({-100000.0f, -100000.0f, 200000.0f, 200000.0f});
    for (const auto& ent : allEntities) {
        if (ent && std::dynamic_pointer_cast<Canvas::NodeEntity>(ent)) {
            inDegree[ent->getId()] = 0;
            adj[ent->getId()] = {};
        }
    }

    for (const auto& pair : connections) {
        const auto& conn = pair.second;
        if (!conn) continue;
        Canvas::EntityId fromId = conn->getFromNodeId();
        Canvas::EntityId toId = conn->getToNodeId();
        if (inDegree.find(toId) != inDegree.end()) {
            inDegree[toId]++;
            adj[fromId].push_back(toId);
        }
    }

    // 2. Queue all root nodes (in-degree == 0)
    std::queue<Canvas::EntityId> q;
    for (const auto& pair : inDegree) {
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

    if (m_executionOrder.empty()) {
        m_isRunning = false;
        AudioService::instance().playSound(SoundEffect::TaskError);
        if (onComplete) onComplete(false, "No executable nodes found in canvas graph.");
        return;
    }

    // 3. Begin step-by-step pipeline execution
    processNextNode(scene, 0, onComplete);
}

void GraphExecutionEngine::processNextNode(Canvas::CanvasScene& scene, size_t index, std::function<void(bool success, const QString& message)> onComplete) {
    if (m_cancelled) {
        m_isRunning = false;
        AudioService::instance().playSound(SoundEffect::TaskError);
        emit pipelineFinished(false, "Graph execution cancelled by user.");
        if (onComplete) onComplete(false, "Cancelled");
        return;
    }

    if (index >= m_executionOrder.size()) {
        m_isRunning = false;
        AudioService::instance().playSound(SoundEffect::TaskSuccess);
        emit pipelineFinished(true, "Pipeline completed successfully!");
        if (onComplete) onComplete(true, "All nodes processed successfully.");
        return;
    }

    Canvas::EntityId nodeId = m_executionOrder[index];
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
    if (!node) {
        processNextNode(scene, index + 1, onComplete);
        return;
    }

    // Determine incoming data from upstream connections
    QString incomingText = QString::fromStdString(node->getContentText());
    QString incomingImage = QString::fromStdString(node->getImagePathA());

    for (const auto& pair : scene.getAllConnections()) {
        const auto& conn = pair.second;
        if (conn && conn->getToNodeId() == nodeId && m_nodeOutputs.find(conn->getFromNodeId()) != m_nodeOutputs.end()) {
            QString outVal = m_nodeOutputs[conn->getFromNodeId()];
            if (conn->getDataType() == Canvas::PortDataType::Text || conn->getDataType() == Canvas::PortDataType::Prompt) {
                incomingText = outVal;
                node->setContentText(outVal.toStdString());
            } else if (conn->getDataType() == Canvas::PortDataType::Image) {
                incomingImage = outVal;
                node->setImagePathA(outVal.toStdString());
            }
        }
    }

    QString title = QString::fromStdString(node->getTitle());
    emit stepStarted(title, "Processing node...");

    auto kind = node->getKind();
    if (kind == Canvas::NodeKind::TextInput) {
        m_nodeOutputs[nodeId] = QString::fromStdString(node->getContentText());
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::ImageInput) {
        m_nodeOutputs[nodeId] = QString::fromStdString(node->getImagePathA());
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::PromptProcessor) {
        GeminiClient::instance().enhancePrompt(
            incomingText,
            false,
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& result) {
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::Translator) {
        GeminiClient::instance().translateToPrompt(
            incomingText,
            "English",
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& result) {
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ImageAnalyzer || kind == Canvas::NodeKind::CharacterAnalyzer) {
        GeminiClient::instance().analyzeImage(
            incomingImage,
            "Analyze this image and describe the subject, style, composition, colors, lighting, and detail tags for text-to-image generation.",
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& result) {
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::GeminiChat) {
        GeminiClient::instance().enhancePrompt(
            "User message: " + incomingText,
            true,
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& result) {
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ScriptGenerator) {
        GeminiClient::instance().enhancePrompt(
            "Write a screenplay script scene breakdown with shot list for: " + incomingText,
            false,
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& result) {
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::VideoPromptProcessor) {
        GeminiClient::instance().enhancePrompt(
            "Convert to structured cinematic video camera prompt: " + incomingText,
            false,
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& result) {
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ImageEditor) {
        GeminiClient::instance().editImage(
            incomingImage,
            "",
            incomingText,
            QString::fromStdString(node->getAspectRatio()),
            QString::fromStdString(node->getResolution()),
            false,
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& savedPath, const QString& /*err*/) {
                if (success) {
                    m_nodeOutputs[nodeId] = savedPath;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setImagePathA(savedPath.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ImageOutput) {
        GeminiClient::instance().generateImage(
            incomingText,
            "imagen-3.0-generate-002",
            QString::fromStdString(node->getAspectRatio()),
            QString::fromStdString(node->getResolution()),
            [this, &scene, index, nodeId, title, onComplete](bool success, const QString& savedPath, const QString& /*err*/) {
                if (success) {
                    m_nodeOutputs[nodeId] = savedPath;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setImagePathA(savedPath.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else {
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    }
}

} // namespace Services
