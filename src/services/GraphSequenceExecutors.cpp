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

void GraphExecutionEngine::executePromptSequenceEditor(NodeExecutionContext &context) {
    auto &upstream = context.upstream;
    auto &config = context.config;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    auto seqNode = originNode(scene, nodeId);
    Core::Sequence::PromptSequenceEditorNodeState state =
        Core::Sequence::PromptSequenceEditorNodeState::fromNode(*config);

    if (!upstream.empty() && !incomingText.isEmpty()) {
        QStringList lines = incomingText.split('\n', Qt::SkipEmptyParts);
        if (lines.size() > 1) {
            state.sourcePrompts.clear();
            int fNum = 1;
            for (const auto &line : lines) {
                QString clean = line.trimmed();
                if (clean.isEmpty())
                    continue;
                Core::Sequence::PromptSequenceItem item;
                item.frameNumber = fNum++;
                item.sceneNumber = item.frameNumber;
                item.prompt = clean.toStdString();
                state.sourcePrompts.push_back(item);
            }
        } else {
            state.instruction = incomingText.toStdString();
        }
        if (seqNode)
            state.saveToNode(*seqNode);
    }

    std::string combined = state.getCombinedSourcePrompts();
    QString seqText = QString::fromStdString(combined.empty() ? state.instruction : combined);
    m_nodeOutputs[nodeId] = seqText;
    m_portOutputs[{nodeId, "out_sequence"}] = seqText;
    m_portOutputs[{nodeId, "out_prompt_data"}] = seqText;
    m_portOutputs[{nodeId, "out_all_data"}] = QString::fromStdString(state.toJsonString());

    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

void GraphExecutionEngine::executeImageSequenceGenerator(NodeExecutionContext &context) {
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

    auto seqNode = originNode(scene, nodeId);
    Core::Sequence::ImageSequenceGeneratorNodeState state =
        Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*config);

    if (!upstream.empty()) {
        if (!incomingImages.isEmpty()) {
            for (int i = 0; i < incomingImages.size(); ++i) {
                if (i < static_cast<int>(state.frames.size())) {
                    state.frames[i].imagePath = incomingImages[i].toStdString();
                    state.frames[i].status = "completed";
                } else {
                    state.addFrame(i + 1, "");
                    state.frames.back().imagePath = incomingImages[i].toStdString();
                    state.frames.back().status = "completed";
                }
            }
        } else if (!incomingImage.isEmpty() && !state.frames.empty()) {
            state.frames[state.selectedFrameIndex].imagePath = incomingImage.toStdString();
            state.frames[state.selectedFrameIndex].status = "completed";
        }

        if (!incomingText.isEmpty()) {
            QStringList lines = incomingText.split('\n', Qt::SkipEmptyParts);
            if (lines.size() > 1) {
                for (int i = 0; i < lines.size(); ++i) {
                    if (i < static_cast<int>(state.frames.size())) {
                        state.frames[i].prompt = lines[i].trimmed().toStdString();
                    } else {
                        state.addFrame(i + 1, lines[i].trimmed().toStdString());
                    }
                }
            } else if (!state.frames.empty()) {
                state.frames[state.selectedFrameIndex].prompt = incomingText.trimmed().toStdString();
            }
        }

        if (seqNode)
            state.saveToNode(*seqNode);
    }

    auto genPaths = state.getGeneratedImagePaths();
    QStringList qPaths;
    for (const auto &p : genPaths)
        qPaths.append(QString::fromStdString(p));

    if (!qPaths.isEmpty()) {
        m_nodeOutputs[nodeId] = PortValue::images(qPaths);
        m_portOutputs[{nodeId, "out_images"}] = PortValue::images(qPaths);
    } else {
        m_nodeOutputs[nodeId] = QString::fromStdString(state.frames.empty() ? "" : state.frames[0].prompt);
    }
    m_portOutputs[{nodeId, "out_prompts"}] =
        QString::fromStdString(state.frames.empty() ? "" : state.frames[0].prompt);
    m_portOutputs[{nodeId, "out_data"}] = QString::fromStdString(state.toJsonString());

    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

} // namespace Services
