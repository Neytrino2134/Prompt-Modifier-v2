#pragma once
#include "SceneSerializer.h"
#include "../canvas/NodeEntity.h"
#include "../canvas/NodeFactory.h"
#include "../canvas/ConnectionEntity.h"
#include "../core/batch/BatchPrepareNodeState.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <unordered_map>
#include <QHash>
#include <QUrl>
#include <QSet>
#include <cmath>
#include <QImage>
#include <QDir>
#include <QStandardPaths>
#include <QCryptographicHash>

namespace Serialization {
inline QJsonArray serializePorts(const std::vector<Canvas::NodePort> &ports) {
    QJsonArray result;
    for (const auto &p : ports)
        result.append(QJsonObject{{"id", QString::fromStdString(p.id)},
                                  {"name", QString::fromStdString(p.name)},
                                  {"dataType", int(p.dataType)}});
    return result;
}
inline void restorePorts(const QJsonObject &object, const std::shared_ptr<Canvas::NodeEntity> &node) {
    for (const auto &key : {QString("inputPorts"), QString("outputPorts")})
        for (const auto &value : object[key].toArray()) {
            const auto p = value.toObject();
            const auto id = p["id"].toString().toStdString();
            if (id.empty())
                continue;
            const int type = p["dataType"].toInt();
            if (type < 0 || type > int(Canvas::PortDataType::Svg))
                continue;
            const auto name = p["name"].toString().toStdString();
            if (auto *existing = node->findPort(id)) {
                existing->name = name;
                existing->dataType = Canvas::PortDataType(type);
            } else if (key == "inputPorts")
                node->addInputPort(id, name, Canvas::PortDataType(type));
            else
                node->addOutputPort(id, name, Canvas::PortDataType(type));
        }
    if (node->getKind() == Canvas::NodeKind::ImageEditor)
        node->addOutputPort("out_history", "Generation History", Canvas::PortDataType::Image);
}

inline void restoreCollections(const QJsonObject &o, Canvas::NodeEntity &node) {
    if (node.getKind() == Canvas::NodeKind::BatchPrepare) {
        auto state = Core::Batch::BatchPrepareNodeState::fromNode(node);
        state.isBatchRunning = false;
        for (auto &pack : state.packs)
            if (pack.status == "running" || pack.status == "uploading") {
                pack.status = "interrupted";
                pack.error = "Monitoring interrupted. Resume the stored remote task; do not resubmit.";
            }
        state.saveToNode(node);
    }
    auto strings = [](const QJsonArray &a) {
        std::vector<std::string> result;
        for (const auto &v : a)
            result.push_back(v.toString().toStdString());
        return result;
    };
    node.setEditorInputImages(strings(o["editorInputImages"].toArray()));
    node.setEditorInputImagesB(strings(o["editorInputImagesB"].toArray()));
    node.setEditorOutputImages(strings(o["editorOutputImages"].toArray()));
    node.setGeneratedSlicePaths(strings(o["generatedSlicePaths"].toArray()));
    node.setBatchFiles(strings(o["batchFiles"].toArray()));
    node.setSelectedBatchIndex(
        std::clamp(o["selectedBatchIndex"].toInt(), 0, std::max(0, int(node.getBatchFiles().size()) - 1)));
    node.setSelectedFrameIndex(
        std::clamp(o["selectedFrameIndex"].toInt(), 0, std::max(0, int(node.getFrames().size()) - 1)));
    for (const auto &v : o["historyOutputs"].toArray())
        node.addHistoryOutput(v.toString().toStdString());
}

inline Canvas::NodeKind mapReactTypeToNodeKind(const QString &typeStr) {
    if (typeStr == "TEXT_INPUT")
        return Canvas::NodeKind::TextInput;
    if (typeStr == "IMAGE_INPUT")
        return Canvas::NodeKind::ImageInput;
    if (typeStr == "IMAGE_VIEWER")
        return Canvas::NodeKind::ImageViewer;
    if (typeStr == "MEDIA_VIEWER")
        return Canvas::NodeKind::MediaViewer;
    if (typeStr == "PROMPT_PROCESSOR")
        return Canvas::NodeKind::PromptProcessor;
    if (typeStr == "VIDEO_PROMPT_PROCESSOR")
        return Canvas::NodeKind::VideoPromptProcessor;
    if (typeStr == "IMAGE_OUTPUT")
        return Canvas::NodeKind::ImageOutput;
    if (typeStr == "VIDEO_OUTPUT")
        return Canvas::NodeKind::VideoOutput;
    if (typeStr == "IMAGE_EDITOR")
        return Canvas::NodeKind::ImageEditor;
    if (typeStr == "IMAGE_SEQUENCE_GENERATOR")
        return Canvas::NodeKind::ImageSequenceGenerator;
    if (typeStr == "PROMPT_SEQUENCE_EDITOR")
        return Canvas::NodeKind::PromptSequenceEditor;
    if (typeStr == "PROMPT_ANALYZER")
        return Canvas::NodeKind::PromptAnalyzer;
    if (typeStr == "CHARACTER_CARD")
        return Canvas::NodeKind::CharacterCard;
    if (typeStr == "CHARACTER_GENERATOR")
        return Canvas::NodeKind::CharacterGenerator;
    if (typeStr == "CHARACTER_ANALYZER")
        return Canvas::NodeKind::CharacterAnalyzer;
    if (typeStr == "POSE_CREATOR")
        return Canvas::NodeKind::PoseCreator;
    if (typeStr == "IMAGE_ANALYZER")
        return Canvas::NodeKind::ImageAnalyzer;
    if (typeStr == "TRANSLATOR")
        return Canvas::NodeKind::Translator;
    if (typeStr == "GEMINI_CHAT")
        return Canvas::NodeKind::GeminiChat;
    if (typeStr == "SCRIPT_GENERATOR")
        return Canvas::NodeKind::ScriptGenerator;
    if (typeStr == "SCRIPT_VIEWER")
        return Canvas::NodeKind::ScriptViewer;
    if (typeStr == "VIDEO_EDITOR")
        return Canvas::NodeKind::VideoEditor;
    if (typeStr == "THREE_D_GENERATOR")
        return Canvas::NodeKind::ThreeDGenerator;
    if (typeStr == "DATA_READER")
        return Canvas::NodeKind::DataReader;
    if (typeStr == "DATA_PROTECTION")
        return Canvas::NodeKind::DataProtection;
    if (typeStr == "NOTE")
        return Canvas::NodeKind::Note;
    if (typeStr == "REROUTE_DOT")
        return Canvas::NodeKind::RerouteDot;
    if (typeStr == "PROMPT_SANITIZER")
        return Canvas::NodeKind::PromptSanitizer;
    if (typeStr == "COMFY_WORKFLOW")
        return Canvas::NodeKind::ComfyWorkflow;
    if (typeStr == "THREE_D_VIEWER")
        return Canvas::NodeKind::ThreeDViewer;
    if (typeStr == "BATCH_PREPARE")
        return Canvas::NodeKind::BatchPrepare;
    return Canvas::NodeKind::Custom;
}

} // namespace Serialization

