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
#include "DataReaderPayload.h"

namespace Services {

void GraphExecutionEngine::executeTextInput(NodeExecutionContext &context) {
    auto &config = context.config;
    auto &index = context.index;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &scene = context.scene;
    auto &title = context.title;

    m_nodeOutputs[nodeId] = QString::fromStdString(config->getContentText());
    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

void GraphExecutionEngine::executeMediaViewer(NodeExecutionContext &context) {
    auto &hasRelayValue = context.hasRelayValue;
    auto &incomingImages = context.incomingImages;
    auto &incomingText = context.incomingText;
    auto &index = context.index;
    auto &kind = context.kind;
    auto &nodeId = context.nodeId;
    auto &onComplete = context.onComplete;
    auto &relayValue = context.relayValue;
    auto &scene = context.scene;
    auto &title = context.title;

    if(kind==Canvas::NodeKind::MediaViewer){m_portOutputs[{nodeId,"out_audio"}]=DataReaderPayload::snapshot(scene,nodeId,"out_audio");m_portOutputs[{nodeId,"out_video"}]=DataReaderPayload::snapshot(scene,nodeId,"out_video");m_nodeOutputs[nodeId]=DataReaderPayload::snapshot(scene,nodeId,"out_media");emit stepCompleted(title,true);processNextNode(scene,index+1,onComplete);return;}
    if(kind==Canvas::NodeKind::Note) {
        const auto state=Core::Text::NoteNodeState::fromNode(*context.config);
        QStringList paths;for(const auto& reference:state.references)if(!reference.image.empty())paths<<QString::fromStdString(reference.image);
        const PortValue text(QString::fromStdString(state.text));
        m_portOutputs[{nodeId,"out_note"}]=text;
        m_portOutputs[{nodeId,"out_images"}]=PortValue::images(paths);
        m_nodeOutputs[nodeId]=text;
        emit stepCompleted(title,true);
        processNextNode(scene,index+1,onComplete);return;
    }
    m_nodeOutputs[nodeId] =
        (kind == Canvas::NodeKind::RerouteDot && hasRelayValue)
            ? relayValue
            : (incomingImages.isEmpty() ? PortValue(incomingText) : PortValue::images(incomingImages));
    emit stepCompleted(title, true);
    processNextNode(scene, index + 1, onComplete);
}

void GraphExecutionEngine::executeUnsupported(NodeExecutionContext &context) {
    auto &onComplete = context.onComplete;
    auto &title = context.title;

    m_isRunning = false;
    m_completion = {};
    const QString message = "Execution of this node has not been migrated: " + title;
    emit stepCompleted(title, false);
    emit pipelineFinished(false, message);
    if (onComplete)
        onComplete(false, message);
}

} // namespace Services
