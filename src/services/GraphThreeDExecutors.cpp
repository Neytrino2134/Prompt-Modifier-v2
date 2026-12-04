#include "GraphExecutionEngine.h"
#include "GeminiClient.h"
#include "AudioService.h"
#include "ThreeDProvider.h"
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

#include "GraphExecutionContext.h"

namespace Services {

void GraphExecutionEngine::executeThreeDViewer(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &hasRelayValue = context.hasRelayValue;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    const auto model =
        hasRelayValue ? incomingText : QString::fromStdString(config->getProperty("threed_model_url"));
    node->setProperty("threed_model_url", model.toStdString());
    m_nodeOutputs[nodeId] = model;
    m_portOutputs[{nodeId, "out_model"}] = model;
    const auto snapshot = QString::fromStdString(config->getOutputImagePath());
    m_portOutputs[{nodeId, "out_snapshot"}] =
        PortValue::images(snapshot.isEmpty() ? QStringList() : QStringList{snapshot});
    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

void GraphExecutionEngine::executeBatchPrepare(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingImages = context.incomingImages;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto state = Core::Batch::BatchPrepareNodeState::fromNode(*config);
    for (const auto &path : incomingImages)
        if (!path.isEmpty() && !state.inputImages.contains(path))
            state.inputImages.append(path);
    state.saveToNode(*node);
    QJsonObject views;
    for (const auto &key : {QString("front"), QString("back"), QString("left"), QString("right")}) {
        const auto path = state.mutedViews.isMuted(key) ? QString() : state.activeViews.getView(key);
        views[key] = path;
        m_portOutputs[{nodeId, ("out_" + key).toStdString()}] =
            PortValue::images(path.isEmpty() ? QStringList() : QStringList{path});
    }
    QStringList allViews;
    for (const auto &key : {QString("front"), QString("back"), QString("left"), QString("right")})
        if (!views[key].toString().isEmpty())
            allViews << views[key].toString();
    const auto primary = !views["front"].toString().isEmpty()  ? views["front"].toString()
                         : !views["left"].toString().isEmpty() ? views["left"].toString()
                         : !views["back"].toString().isEmpty() ? views["back"].toString()
                                                               : views["right"].toString();
    m_portOutputs[{nodeId, "out_images"}] = PortValue::images(allViews);
    m_portOutputs[{nodeId, "out_image"}] =
        PortValue::images(primary.isEmpty() ? QStringList() : QStringList{primary});
    auto multi = PortValue::typed(views);
    m_portOutputs[{nodeId, "out_multiview"}] = multi;
    m_nodeOutputs[nodeId] = multi;
    QString model;
    for (const auto &pack : state.packs)
        if (pack.id == state.activePackId)
            model = pack.modelUrl;
    m_portOutputs[{nodeId, "out_mesh"}] = model;
    m_portOutputs[{nodeId, "out_zip"}] = QString::fromStdString(config->getProperty("batch_zip_path"));
    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

void GraphExecutionEngine::executeThreeDGenerator(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingImage = context.incomingImage;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    if (config->getProperty("threed_batch_mode", "false") == "true") {
        m_isRunning = false;
        m_completion = {};
        const QString message = "3D Batch preparation has not been migrated. No 3D request was submitted.";
        emit stepCompleted(title, false);
        emit pipelineFinished(false, message);
        if (onComplete)
            onComplete(false, message);
        return;
    }
    ThreeDRequest request;
    auto property = [&](const char *key, const char *fallback = "") {
        return QString::fromStdString(config->getProperty(key, fallback));
    };
    auto &provider = ThreeDProviders::get(property("threed_provider", ThreeDProviders::kDefault));
    request.mode = property("threed_mode", "multiview_to_3d");
    request.frontImagePath = property("threed_front_path");
    if (request.frontImagePath.isEmpty())
        request.frontImagePath = incomingImage.split(';').first();
    request.leftImagePath = property("threed_left_path");
    request.backImagePath = property("threed_back_path");
    request.rightImagePath = property("threed_right_path");
    request.prompt = incomingText;
    request.model = property("threed_model_version", "v3.1-20260211");
    request.texture = property("threed_texture", "true") == "true";
    request.pbr = property("threed_pbr", "true") == "true";
    request.faceLimit = property("threed_face_limit", "0").toInt();
    request.options = {{"texture_quality", property("threed_texture_quality", "standard")},
                       {"texture_alignment", property("threed_texture_alignment", "original_image")},
                       {"quad", property("threed_quad_mesh", "false") == "true"},
                       {"model_seed", property("threed_model_seed", "-1").toInt()},
                       {"texture_seed", property("threed_texture_seed", "-1").toInt()}};
    m_activeTripoNode = node;
    node->setProperty("threed_status", "uploading");
    m_activeTripoTask = provider.startGeneration(
        request,
        [this, weak = std::weak_ptr<Canvas::NodeEntity>(node), run = m_runVersion,
         token = scene.lifetime()](int progress, const QString &status) {
            if (run != m_runVersion || token.expired())
                return;
            if (auto n = weak.lock()) {
                n->setProperty("threed_status", status.toStdString());
                n->setProperty("threed_progress", std::to_string(progress));
            }
        },
        [this, &scene, index, nodeId, title, onComplete, weak = std::weak_ptr<Canvas::NodeEntity>(node),
         token = scene.lifetime(), run = m_runVersion](bool success, const ThreeDResult &result) {
            if (run != m_runVersion)
                return;
            m_activeTripoTask.clear();
            m_activeTripoNode.reset();
            auto n = weak.lock();
            if (token.expired() || !n || scene.getEntity(nodeId) != n || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during 3D generation."
                                    : (result.errorMessage.isEmpty() ? "3D generation failed: " + title
                                                                     : result.errorMessage);
                if (n) {
                    n->setProperty("threed_status", result.status.toStdString());
                    n->setProperty("threed_error", message.toStdString());
                    n->setProperty("threed_task_id", result.taskId.toStdString());
                }
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            n->setProperty("threed_status", "success");
            n->setProperty("threed_model_url", result.modelUrl.toStdString());
            n->setProperty("threed_task_id", result.taskId.toStdString());
            n->setProperty("threed_error", "");
            n->setOutputImagePath(result.renderUrl.toStdString());
            m_nodeOutputs[nodeId] = result.modelUrl;
            m_portOutputs[{nodeId, "out_mesh"}] = result.modelUrl;
            m_portOutputs[{nodeId, "out_rendered"}] = PortValue::images({result.renderUrl});
            emit stepCompleted(title, true);
            processNextNode(scene, index + 1, onComplete);
        });
}

} // namespace Services
