#include "DataReaderPayload.h"
#include <QImageReader>
#include "GraphExecutionEngine.h"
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

void GraphExecutionEngine::executePromptProcessor(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto procNode = originNode(scene, nodeId);
    Core::Text::PromptProcessorNodeState state = Core::Text::PromptProcessorNodeState::fromNode(*config);
    const bool multiview = state.isMultiview();
    QString image;
    if (multiview) {
        const bool linked = std::any_of(context.upstream.begin(), context.upstream.end(),
                                        [](const auto &c) { return c->getToPortId() == "in_image"; });
        image = linked ? context.incomingImage : QString();
        if (image.isEmpty())
            image = QString::fromStdString(config->getProperty("prompt_processor_upstream_image", ""));
        if (image.isEmpty())
            image = QString::fromStdString(state.multiviewInputImage);
    }
    if (procNode)
        procNode->setProperty("is_enhancing", "true");
    auto finished =
        [this, &scene, index, nodeId, title, onComplete, multiview, image, token = scene.lifetime(),
         run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            auto n = originNode(scene, nodeId);
            if (n)
                n->setProperty("is_enhancing", "false");
            if (token.expired() || !n || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = result;
                auto state = Core::Text::PromptProcessorNodeState::fromNode(*n);
                state.prompt = result.toStdString();
                if (multiview) {
                    state.multiviewOutput = state.prompt;
                    m_portOutputs[{nodeId, "out_image"}] = PortValue::images({image});
                }
                state.saveToNode(*n);
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        };
    if (multiview) {
        const QString instruction = QString::fromStdString(state.multiviewPrompt).trimmed().isEmpty()
                                        ? QString::fromStdString(state.defaultMultiviewPrompt())
                                        : QString::fromStdString(state.multiviewPrompt);
        GeminiClient::instance().analyzeImage(image, instruction, finished, state.multiviewModel == "pro");
        return;
    }
    // A connected input replaces the local one; the projection covers an upstream node outside this run.
    QString promptToEnhance = incomingText;
    if (config->getProperty("prompt_processor_text_connected", "0") == "1" &&
        incomingText.trimmed() == QString::fromStdString(state.inputPrompt).trimmed())
        promptToEnhance = QString::fromStdString(config->getProperty("prompt_processor_upstream_text", ""));
    GeminiClient::instance().enhancePrompt(promptToEnhance, state.safePrompt, state.technicalPrompt, state.model == "pro", finished);
}

void GraphExecutionEngine::executeTranslator(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto transNode = originNode(scene, nodeId);
    Core::Text::TranslatorNodeState state = Core::Text::TranslatorNodeState::fromNode(*config);
    QString sourceToTranslate =
        incomingText.trimmed().isEmpty() ? QString::fromStdString(state.inputText) : incomingText;
    QString targetLang = QString::fromStdString(state.targetLanguage.empty() ? "ru" : state.targetLanguage);
    if (transNode)
        transNode->setProperty("is_translating", "true");
    GeminiClient::instance().translateToPrompt(
        sourceToTranslate, targetLang,
        [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
         run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            auto n = originNode(scene, nodeId);
            if (n)
                n->setProperty("is_translating", "false");
            if (token.expired() || !n || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = result;
                auto state = Core::Text::TranslatorNodeState::fromNode(*n);
                state.translatedText = result.toStdString();
                state.saveToNode(*n);
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executePromptAnalyzer(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto anzNode = originNode(scene, nodeId);
    Core::Text::PromptAnalyzerNodeState state = Core::Text::PromptAnalyzerNodeState::fromNode(*config);
    QString promptText =
        incomingText.trimmed().isEmpty() ? QString::fromStdString(state.getCombinedPrompt()) : incomingText;
    if (promptText.trimmed().isEmpty() && anzNode) {
        promptText = QString::fromStdString(anzNode->getContentText());
    }

    if (anzNode)
        anzNode->setProperty("is_analyzing", "true");
    GeminiClient::instance().analyzePromptStructure(
        promptText, state.softPrompt,
        [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
         run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            auto n = originNode(scene, nodeId);
            if (n)
                n->setProperty("is_analyzing", "false");
            if (token.expired() || !n || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                auto s = Core::Text::PromptAnalyzerNodeState::fromJsonString(result.toStdString());
                s.saveToNode(*n);
                m_nodeOutputs[nodeId] = QString::fromStdString(s.getCombinedPrompt());
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executePromptSanitizer(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto sanNode = originNode(scene, nodeId);
    Core::Text::PromptSanitizerNodeState state = Core::Text::PromptSanitizerNodeState::fromNode(*config);
    QString promptToSanitize =
        incomingText.trimmed().isEmpty() ? QString::fromStdString(state.sanitizedPrompt) : incomingText;
    if (sanNode)
        sanNode->setProperty("is_sanitizing", "true");
    GeminiClient::instance().sanitizePrompt(
        promptToSanitize, [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
                           run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            auto n = originNode(scene, nodeId);
            if (n)
                n->setProperty("is_sanitizing", "false");
            if (token.expired() || !n || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = result;
                auto state = Core::Text::PromptSanitizerNodeState::fromNode(*n);
                state.sanitizedPrompt = result.toStdString();
                state.saveToNode(*n);
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executeDataReader(NodeExecutionContext &context) {
    auto &upstream = context.upstream;
    auto &config = context.config;
    auto &incomingImage = context.incomingImage;
    auto &incomingImages = context.incomingImages;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto drNode = originNode(scene, nodeId);
    Core::Text::DataReaderNodeState state = Core::Text::DataReaderNodeState::fromNode(*config);

    const bool hadIncoming = !upstream.empty();
    if (hadIncoming) {
        state = {};
        for (const auto &value : context.readerInputs)
            DataReaderPayload::append(state, value);
    }

    if (!hadIncoming) {
        QString filePath = QString::fromStdString(config->getProperty("file_path", ""));
        if (!filePath.isEmpty()) {
            if(MediaFiles::supported(filePath)){state={};state.mediaFiles={filePath.toStdString()};state.mediaUrl=filePath.toStdString();}else if (QImageReader(filePath).canRead()) {
                state = {};
                state.images = {filePath.toStdString()};
            } else {
                QFile file(filePath);
                if (filePath.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > 16 * 1024 * 1024) {
                    m_isRunning = false;
                    m_completion = {};
                    const QString message =
                        "Cannot read data file (missing, unreadable, or larger than 16 MB): " + filePath;
                    emit stepCompleted(title, false);
                    emit pipelineFinished(false, message);
                    if (onComplete)
                        onComplete(false, message);
                    return;
                }
                const QByteArray bytes = file.readAll();
                if (file.error() != QFileDevice::NoError) {
                    m_isRunning = false;
                    m_completion = {};
                    const QString message = file.errorString();
                    emit pipelineFinished(false, message);
                    if (onComplete)
                        onComplete(false, message);
                    return;
                }
                state = {};
                state.text = QString::fromUtf8(bytes).toStdString();
            }
        }
    }

    if (drNode) {
        state.saveToNode(*drNode);
        drNode->setContentText(state.text);
    }

    QStringList paths;
    for (const auto &path : state.images)
        paths << QString::fromStdString(path);
    m_portOutputs[{nodeId, "out_text"}] = PortValue(QString::fromStdString(state.text));
    m_portOutputs[{nodeId, "out_images"}] = PortValue::images(paths);
    m_portOutputs[{nodeId,"out_video"}]=DataReaderPayload::snapshot(scene,nodeId,"out_video");m_portOutputs[{nodeId,"out_audio"}]=DataReaderPayload::snapshot(scene,nodeId,"out_audio");
    const auto data =
        context.readerInputs.size() == 1 ? context.readerInputs.front() : DataReaderPayload::value(state);
    m_portOutputs[{nodeId, "out_data"}] = data;
    m_nodeOutputs[nodeId] = data;

    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

void GraphExecutionEngine::executeImageAnalyzer(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingImage = context.incomingImage;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto anzNode = originNode(scene, nodeId);
    Core::Text::ImageAnalyzerNodeState state = Core::Text::ImageAnalyzerNodeState::fromNode(*config);
    QString imgToAnalyze = incomingImage.isEmpty() ? QString::fromStdString(state.imagePath) : incomingImage;

    if (anzNode)
        anzNode->setProperty("is_analyzing", "true");
    QString instruction = state.softPrompt
                              ? "Analyze this image and describe the subjects, atmosphere, colors and "
                                "lighting in poetic and safe terms for text-to-image generation."
                              : "Analyze this image and describe the subject, style, composition, colors, "
                                "lighting, and detail tags for text-to-image generation.";

    GeminiClient::instance().analyzeImage(
        imgToAnalyze, instruction,
        [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
         run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            auto n = originNode(scene, nodeId);
            if (n)
                n->setProperty("is_analyzing", "false");
            if (token.expired() || !n || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = result;
                if (n) {
                    auto s = Core::Text::ImageAnalyzerNodeState::fromNode(*n);
                    s.description = result.toStdString();
                    s.saveToNode(*n);
                }
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executeGeminiChat(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto chatNode = originNode(scene, nodeId);
    if (!chatNode) {
        emit stepCompleted(title, false);
        processNextNode(scene, index + 1, onComplete);
        return;
    }

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*config);
    if (!incomingText.isEmpty()) {
        state.currentInput = incomingText.toStdString();
    }

    if (state.currentInput.empty() && state.attachments.empty()) {
        QString latestText = QString::fromStdString(
            !state.lastPrompt.empty()
                ? state.lastPrompt
                : (state.messages.empty() ? chatNode->getContentText() : state.messages.back().content));
        m_nodeOutputs[nodeId] = latestText;
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
        return;
    }

    Core::Chat::ChatMessage userMsg;
    userMsg.role = "user";
    userMsg.content = state.currentInput;
    for (const auto &att : state.attachments) {
        if (!att.data.empty())
            userMsg.images.push_back(att.data);
    }
    state.messages.push_back(userMsg);
    state.currentInput.clear();
    state.attachments.clear();

    chatNode->setGenerating(true);
    state.saveToNode(*chatNode);

    Services::GeminiChatService::instance().sendChatTurn(
        state, [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(), run = m_runVersion](
                   bool success, const Core::Chat::ChatNodeState &newState, const QString &errorMsg) {
            if (run != m_runVersion)
                return;
            auto n = originNode(scene, nodeId);
            if (token.expired() || !n || !success) {
                if (n)
                    n->setGenerating(false);
                m_isRunning = false;
                m_completion = {};
                const QString message = token.expired()
                                            ? "Canvas changed during execution."
                                            : (errorMsg.isEmpty() ? ("Node failed: " + title) : errorMsg);
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }

            n->setGenerating(false);
            newState.saveToNode(*n);
            QString resultText = QString::fromStdString(
                !newState.lastPrompt.empty()
                    ? newState.lastPrompt
                    : (newState.messages.empty() ? "" : newState.messages.back().content));
            m_nodeOutputs[nodeId] = resultText;
            emit stepCompleted(title, true);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executeScriptGenerator(NodeExecutionContext &context) {
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    GeminiClient::instance().enhancePrompt(
        "Write a screenplay script scene breakdown with shot list for: " + incomingText, false,
        [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
         run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            if (token.expired() || !originNode(scene, nodeId) || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = result;
                auto n = originNode(scene, nodeId);
                if (n)
                    n->setContentText(result.toStdString());
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

void GraphExecutionEngine::executeVideoPromptProcessor(NodeExecutionContext &context) {
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    GeminiClient::instance().enhancePrompt(
        "Convert to structured cinematic video camera prompt: " + incomingText, false,
        [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(),
         run = m_runVersion](bool success, const QString &result) {
            if (run != m_runVersion)
                return;
            if (token.expired() || !originNode(scene, nodeId) || !success) {
                m_isRunning = false;
                m_completion = {};
                const QString message =
                    token.expired() ? "Canvas changed during execution." : "Node failed: " + title;
                emit stepCompleted(title, false);
                emit pipelineFinished(false, message);
                if (onComplete)
                    onComplete(false, message);
                return;
            }
            if (success) {
                m_nodeOutputs[nodeId] = result;
                auto n = originNode(scene, nodeId);
                if (n)
                    n->setContentText(result.toStdString());
            }
            emit stepCompleted(title, success);
            processNextNode(scene, index + 1, onComplete);
        });
}

} // namespace Services
