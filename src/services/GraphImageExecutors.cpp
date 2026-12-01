#include "GraphExecutionEngine.h"
#include "DataReaderPayload.h"
#include "canvas/ImageInputOutputSelection.h"
#include "ModelCatalog.h"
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

#include "GraphExecutionContext.h"

namespace Services {

void GraphExecutionEngine::executeImageInput(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingImage = context.incomingImage;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    if (!incomingImage.isEmpty())
        config->setImagePathA(incomingImage.toStdString());
    const auto root =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/input-assets";
    QPointer<GraphExecutionEngine> guard(this);
    const auto lifetime = scene.lifetime();
    const auto run = m_runVersion;
    QThreadPool::globalInstance()->start(
        [guard, config, root, lifetime, run, &scene, nodeId, title, index, onComplete] {
            const auto prepared = ImageInputService::prepare(*config, root);
            if (!guard)
                return;
            QMetaObject::invokeMethod(
                guard,
                [guard, prepared, lifetime, run, &scene, nodeId, title, index, onComplete,
                 revision=config->getProperty("input_revision","0"),preparedMode=config->getImageInputMode()] {
                    if (!guard || run != guard->m_runVersion)
                        return;
                    const auto origin = lifetime.expired() ? nullptr : guard->originNode(scene, nodeId);
                    const auto error =
                        !origin ? QString("Canvas changed during image processing.") : prepared.error;
                    if (!error.isEmpty()) {
                        guard->m_isRunning = false;
                        guard->m_completion = {};
                        emit guard->stepCompleted(title, false);
                        emit guard->pipelineFinished(false, error);
                        if (onComplete)
                            onComplete(false, error);
                        return;
                    }
                    QStringList paths;
                    std::vector<std::string> nativePaths;
                    for (const auto &frame : prepared.frames) {
                        paths << frame.path;
                        nativePaths.push_back(frame.path.toStdString());
                    }
                    origin->setGeneratedSlicePaths(nativePaths);
                    origin->setProperty("input_prepared_revision",revision);
                    origin->setProperty("input_prepared_mode",std::to_string(preparedMode));
                    origin->setProperty("input_result_groups",QJsonDocument(prepared.groups).toJson(QJsonDocument::Compact).toStdString());
                    if(preparedMode!=0)paths.erase(std::remove_if(paths.begin(),paths.end(),[&](const QString& path){return !Canvas::ImageInputOutputSelection::enabled(*origin,path.toStdString());}),paths.end());
                    guard->m_nodeOutputs[nodeId] = PortValue::images(paths);
                    emit guard->stepCompleted(title, true);
                    guard->processNextNode(scene, index + 1, onComplete);
                },
                Qt::QueuedConnection);
        });
}

void GraphExecutionEngine::executeImageEditor(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &editorInputs = context.editorInputs;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    const auto publishOutputs = [this, nodeId](const Canvas::NodeEntity& editor) {
        auto image = DataReaderPayload::editorOutput(editor, "out_image");
        auto sequence = editor.isSequenceMode() ? image : DataReaderPayload::editorOutput(editor, "out_sequence");
        m_nodeOutputs[nodeId] = image;
        m_portOutputs[{nodeId, "out_image"}] = std::move(image);
        m_portOutputs[{nodeId, "out_sequence"}] = std::move(sequence);
        m_portOutputs[{nodeId, "out_history"}] = DataReaderPayload::editorOutput(editor, "out_history");
    };
    if (config->isBatchApiMode()) {
        const auto output = DataReaderPayload::editorOutput(*config, "out_image");
        if (config->isGenerating() || output.imagePaths().isEmpty()) {
            const auto error = config->isGenerating()
                ? QString("Batch images are still processing in %1.").arg(title)
                : QString("Generate Batch images from %1 first.").arg(title);
            m_isRunning = false;
            m_completion = {};
            emit stepCompleted(title, false);
            emit pipelineFinished(false, error);
            if (onComplete) onComplete(false, error);
            return;
        }
        publishOutputs(*config);
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
        return;
    }
    const auto plan = ImageEditorPlan::build(*config, std::move(editorInputs), m_documentId);
    if (!plan.error.isEmpty()) {
        m_isRunning = false;
        m_completion = {};
        emit stepCompleted(title, false);
        emit pipelineFinished(false, plan.error);
        if (onComplete)
            onComplete(false, plan.error);
        return;
    }
    m_activeEditorNode = node;
    node->setGenerating(true);
    const auto generationToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token", generationToken.toStdString());
    auto error = std::make_shared<QString>();
    const auto run = m_runVersion;
    const auto lifetime = scene.lifetime();
    for (const auto &frame : plan.frames)
        node->setProperty("frame_status_" + std::to_string(frame.index), "queued");
    m_activeEditorTasks = ImageExecutionService::instance().submitFrames(
        plan.frames, generationToken,
        [this, &scene, nodeId, title, weak = std::weak_ptr<Canvas::NodeEntity>(node), run, lifetime, error,
         generationToken](int frameIndex, bool success, const QString &path, const QString &message) {
            if (run != m_runVersion)
                return;
            auto n = weak.lock();
            const bool valid =
                !lifetime.expired() && n && scene.getEntity(nodeId) == n &&
                QString::fromStdString(n->getProperty("generation_token", "")) == generationToken;
            if (!valid && error->isEmpty())
                *error = "Canvas changed during editor generation.";
            if (valid) {
                n->setProperty("frame_status_" + std::to_string(frameIndex),
                               success ? "done" : (message == "Cancelled" ? "cancelled" : "failed"));
                n->setProperty("frame_error_" + std::to_string(frameIndex), message.toStdString());
                if (success) {
                    auto outputs = n->getEditorOutputImages();
                    if (frameIndex >= int(outputs.size()))
                        outputs.resize(frameIndex + 1);
                    outputs[frameIndex] = path.toStdString();
                    n->setEditorOutputImages(outputs);
                    n->setOutputImagePath(path.toStdString());
                    n->addHistoryOutput(path.toStdString());
                } else if (error->isEmpty())
                    *error = message.isEmpty() ? "Editor frame failed: " + title : message;
            }
        },
        [this, &scene, index, nodeId, title, onComplete, weak = std::weak_ptr<Canvas::NodeEntity>(node), run,
         lifetime, error, generationToken, publishOutputs](const FrameRunSummary &summary) {
            if (run != m_runVersion)
                return;
            auto n = weak.lock();
            const bool valid =
                !lifetime.expired() && n && scene.getEntity(nodeId) == n &&
                QString::fromStdString(n->getProperty("generation_token", "")) == generationToken;
            if (!valid && error->isEmpty())
                *error = "Canvas changed during editor generation.";
            if (!summary.success() && error->isEmpty())
                *error = summary.error;
            m_activeEditorTasks.clear();
            m_activeEditorNode.reset();
            if (valid) {
                n->setGenerating(false);
                n->setProperty("active_task_ids", "");
            }
            if (!error->isEmpty()) {
                m_isRunning = false;
                m_completion = {};
                emit stepCompleted(title, false);
                emit pipelineFinished(false, *error);
                if (onComplete)
                    onComplete(false, *error);
                return;
            }
            publishOutputs(*n);
            emit stepCompleted(title, true);
            processNextNode(scene, index + 1, onComplete);
        });
    node->setProperty("active_task_ids", m_activeEditorTasks.join(';').toStdString());
}

void GraphExecutionEngine::executeImageOutput(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    ImageRequest request;
    request.images=context.incomingImages;
    request.autoSave = config->isAutoDownload();
    request.prompt =
        !incomingText.isEmpty()
            ? incomingText
            : QString::fromStdString(config->getProperty("custom_prompt", config->getContentText()));
    request.model = QString::fromStdString(config->getModel());
    request.aspectRatio = QString::fromStdString(config->getAspectRatio());
    request.resolution = QString::fromStdString(config->getResolution());
    request.provider = QString::fromStdString(config->getProperty("provider", "gemini"));
    if(request.provider!="comfy-local")request.provider=Models::provider(request.model);
    request.quality = QString::fromStdString(config->getQuality());
    request.outputFormat = QString::fromStdString(config->getOutputFormat());
    request.providerOptions["complexity"] = QString::fromStdString(config->getProperty("openai_complexity", "high"));
    request.providerOptions["svgModel"] = QString::fromStdString(config->getProperty("openai_svg_model", "gpt-6.1-sol"));
    request.nodeTitle = title;
    request.owner = m_documentId + ":" + QString::number(nodeId);
    request.generationToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token", request.generationToken.toStdString());
    if (request.provider == "comfy-local") {
        QString error;
        if (!ComfyWorkflow::prepareNode(&request, *config, &error)) {
            m_isRunning = false;
            m_completion = {};
            emit stepCompleted(title, false);
            emit pipelineFinished(false, error);
            if (onComplete)
                onComplete(false, error);
            return;
        }
    }
    m_activeImageTask = ImageExecutionService::instance().submit(
        request, [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
                  run = m_runVersion, weak = std::weak_ptr<Canvas::NodeEntity>(node),
                  generationToken = request.generationToken](bool success, const QString &savedPath,
                                                             const QString &error) {
            if (run != m_runVersion)
                return;
            auto origin = weak.lock();
            const bool valid =
                !token.expired() && origin && scene.getEntity(nodeId) == origin &&
                QString::fromStdString(origin->getProperty("generation_token", "")) == generationToken;
            if (!valid || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message = !valid ? "Generation origin changed during execution."
                                               : ("Node failed: " + title + ". " + error);
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = PortValue::images({savedPath});
                origin->setOutputImagePath(savedPath.toStdString());
                origin->setImagePathA(savedPath.toStdString());
                origin->addHistoryOutput(savedPath.toStdString());
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executeComfyWorkflow(NodeExecutionContext &context) {
    auto &comfyMask = context.comfyMask;
    auto &comfyRoles = context.comfyRoles;
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    ImageRequest request;
    request.prompt = incomingText;
    request.nodeTitle = title;
    request.owner = m_documentId + ":" + QString::number(nodeId);
    request.generationToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.imageRoles = comfyRoles;
    for (const auto &role : comfyRoles)
        request.images << role;
    request.maskPath = comfyMask;
    QString error;
    if (!ComfyWorkflow::prepareNode(&request, *config, &error)) {
        m_isRunning = false;
        m_completion = {};
        node->setProperty("comfy_status", "failed");
        node->setProperty("comfy_error", error.toStdString());
        emit stepCompleted(title, false);
        emit pipelineFinished(false, error);
        if (onComplete)
            onComplete(false, error);
        return;
    }
    node->setProperty("generation_token", request.generationToken.toStdString());
    node->setProperty("comfy_status", "running");
    node->setProperty("comfy_error", "");

    m_activeImageTask = ImageExecutionService::instance().submitResult(
        request, [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
                  run = m_runVersion, weak = std::weak_ptr<Canvas::NodeEntity>(node),
                  generationToken = request.generationToken](bool success, const ImageResult &result,
                                                             const QString &error) {
            if (run != m_runVersion)
                return;
            auto origin = weak.lock();
            const bool valid =
                !token.expired() && origin && scene.getEntity(nodeId) == origin &&
                QString::fromStdString(origin->getProperty("generation_token", "")) == generationToken;
            if (!valid || !success) {
                m_isRunning = false;
                m_completion = {};
                if (origin) {
                    origin->setProperty("comfy_status", error == "Cancelled" ? "cancelled" : "failed");
                    origin->setProperty("comfy_error", error.toStdString());
                }
                const QString message = !valid ? "Generation origin changed during execution."
                                               : ("Node failed: " + title + ". " + error);
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            const auto savedPath = result.primary();
            if (origin) {
                origin->setProperty("comfy_status", "done");
                origin->setOutputImagePath(savedPath.toStdString());
                for (const auto &path : result.paths)
                    origin->addHistoryOutput(path.toStdString());
                origin->setProperty("comfy_outputs", QJsonDocument(QJsonArray::fromStringList(result.paths))
                                                         .toJson(QJsonDocument::Compact)
                                                         .toStdString());
                origin->setProperty(
                    "comfy_artifacts",
                    QJsonDocument(result.artifacts).toJson(QJsonDocument::Compact).toStdString());
            }
            PortValue all = PortValue::images(result.paths);
            if (result.artifacts.size() == result.paths.size()) {
                PortValue::Images assets;
                for (auto item : result.artifacts) {
                    auto a = item.toObject();
                    assets.push_back({a["id"].toString(), a["path"].toString(), a["mime"].toString(),
                                      QSize(a["width"].toInt(), a["height"].toInt()),
                                      qint64(a["bytes"].toDouble())});
                }
                all = PortValue::assets(assets);
            }
            m_nodeOutputs[nodeId] = all;
            m_portOutputs[{nodeId, "out_images"}] = all;
            m_portOutputs[{nodeId, "out_image"}] = PortValue::images({savedPath});
            emit stepCompleted(title, true);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executeImageViewer(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingImages = context.incomingImages;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &node = context.node;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    if (!incomingImages.isEmpty()) {
        m_nodeOutputs[nodeId] = PortValue::images(incomingImages);
        node->setImagePathA(incomingImages.first().toStdString());
        std::vector<std::string> stdPaths;
        for (const auto &p : incomingImages)
            stdPaths.push_back(p.toStdString());
        node->setGeneratedSlicePaths(stdPaths);
        node->setGallerySources(stdPaths);
    } else if (!config->getImagePathA().empty()) {
        m_nodeOutputs[nodeId] = PortValue::images({QString::fromStdString(config->getImagePathA())});
    } else {
        m_nodeOutputs[nodeId] = PortValue(incomingText);
    }
    m_portOutputs[{nodeId,"out_text"}]=PortValue(QJsonDocument::fromJson(QByteArray::fromStdString(node->getProperty("image_generation_metadata","{}"))).object()["prompt"].toString());
    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

} // namespace Services

