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
#include "ImageOutputInputs.h"
#include "canvas/ImageInputSources.h"

namespace Services {

void GraphExecutionEngine::resolveNodeInputs(NodeExecutionContext &context) {
    auto &scene = context.scene;
    auto &node = context.node;
    auto &config = context.config;
    const auto nodeId = context.nodeId;
    // Determine incoming data from upstream connections
    QString incomingText = QString::fromStdString(config->getContentText());
    QString incomingImage = QString::fromStdString(config->getImagePathA());
    QStringList incomingImages;
    if (!incomingImage.isEmpty())
        incomingImages << incomingImage;
    QMap<QString, QStringList> comfyRoles;
    if (!incomingImages.isEmpty())
        comfyRoles["a"] = incomingImages;
    QSet<QString> connectedComfyRoles;
    const auto comfyImageB = QString::fromStdString(config->getImagePathB());
    if (!comfyImageB.isEmpty())
        comfyRoles["b"] = {comfyImageB};
    QString comfyMask = QString::fromStdString(config->getProperty("comfy_mask_path", ""));
    PortValue relayValue;
    bool hasRelayValue = false;

    EditorInputs editorInputs;
    std::vector<std::shared_ptr<const Canvas::ConnectionEntity>> upstream;
    for (const auto &connection : m_connections)
        if (connection->getToNodeId() == nodeId)
            upstream.push_back(connection);
    QStringList outputPrompts;
    std::vector<std::string> linkedImageInputs;
    bool hasLinkedImageInputs = false;
    if(config->getKind()==Canvas::NodeKind::ImageOutput) {
        incomingText=QString::fromStdString(config->getProperty("output_live_prompt","0")=="1"?config->getProperty("output_local_prompt",""):config->getContentText());
        if(!incomingText.isEmpty())outputPrompts<<incomingText;
        incomingImages=Services::ImageOutputInputs::localImages(*config);
    }
    for (const auto &conn : upstream) {
        if (conn && conn->getToNodeId() == nodeId &&
            m_nodeOutputs.find(conn->getFromNodeId()) != m_nodeOutputs.end()) {
            const auto port = m_portOutputs.find({conn->getFromNodeId(), conn->getFromPortId()});
            const auto &value =
                port == m_portOutputs.end() ? m_nodeOutputs[conn->getFromNodeId()] : port->second;
            if(config->getKind()==Canvas::NodeKind::DataReader) {
                context.readerInputs.push_back(value);
                continue;
            }
            relayValue = value;
            hasRelayValue = true;
            const auto outVal = value.text();
            if (config->getKind() == Canvas::NodeKind::ThreeDGenerator &&
                std::holds_alternative<QJsonObject>(value.data())) {
                const auto views = std::get<QJsonObject>(value.data());
                for (const auto &key :
                     {QString("front"), QString("left"), QString("back"), QString("right")}) {
                    const auto property = ("threed_" + key + "_path").toStdString();
                    node->setProperty(property, views[key].toString().toStdString());
                    config->setProperty(property, views[key].toString().toStdString());
                }
                continue;
            }

            if (conn->getDataType() == Canvas::PortDataType::Text ||
                conn->getDataType() == Canvas::PortDataType::Prompt ||
                conn->getDataType() == Canvas::PortDataType::Model3D ||
                (conn->getDataType() == Canvas::PortDataType::Any && !value.isImages())) {
                if(config->getKind()==Canvas::NodeKind::ImageOutput) {
                    if(!outVal.isEmpty())outputPrompts<<outVal;
                    incomingText=outputPrompts.join('\n');
                    continue;
                }
                if(config->getKind()==Canvas::NodeKind::PromptProcessor) {
                    if(!outVal.trimmed().isEmpty())outputPrompts<<outVal;
                    if(!outputPrompts.isEmpty())incomingText=outputPrompts.join(", ");
                    continue;
                }
                incomingText = outVal;
                if (config->getKind() == Canvas::NodeKind::ImageEditor) {
                    ImageEditorPlan::addPromptInput(editorInputs, outVal);
                    node->setContentText(outVal.toStdString());
                    config->setContentText(outVal.toStdString());
                }
                else {
                    node->setContentText(outVal.toStdString());
                    config->setContentText(outVal.toStdString());
                }
            } else if (conn->getDataType() == Canvas::PortDataType::Image || conn->getDataType() == Canvas::PortDataType::Svg ||
                       (conn->getDataType() == Canvas::PortDataType::Any && value.isImages())) {
                const auto allImgs = value.imagePaths();
                if (config->getKind() == Canvas::NodeKind::ImageInput && conn->getToPortId() == "in_image") {
                    hasLinkedImageInputs = true;
                    for (const auto& path : allImgs)
                        if (!path.isEmpty()) linkedImageInputs.push_back(path.toStdString());
                    continue;
                }
                if(config->getKind()==Canvas::NodeKind::ImageOutput){incomingImages<<allImgs;continue;}
                if (config->getKind() == Canvas::NodeKind::ComfyWorkflow) {
                    if (conn->getToPortId() == "in_mask")
                        comfyMask = allImgs.value(0);
                    else {
                        const auto role = conn->getToPortId() == "in_image_b" ? QString("b") : QString("a");
                        if (!connectedComfyRoles.contains(role)) {
                            comfyRoles[role].clear();
                            connectedComfyRoles.insert(role);
                        }
                        comfyRoles[role] << allImgs;
                    }
                    continue;
                }
                if (config->getKind() == Canvas::NodeKind::ImageEditor) {
                    auto &paths =
                        conn->getToPortId() == "in_image_b" ? editorInputs.imagesB : editorInputs.imagesA;
                    paths << allImgs;
                    continue;
                }
                const auto firstImg = allImgs.value(0);
                if (config->getKind() == Canvas::NodeKind::ThreeDGenerator &&
                    conn->getToPortId() != "in_prompt") {
                    const auto key = "threed_" + conn->getToPortId().substr(3) + "_path";
                    node->setProperty(key, firstImg.toStdString());
                    config->setProperty(key, firstImg.toStdString());
                    continue;
                }
                if (conn->getToPortId() == "in_image_b") {
                    node->setImagePathB(firstImg.toStdString());
                    continue;
                }
                incomingImage = firstImg;
                incomingImages = allImgs;
                node->setImagePathA(firstImg.toStdString());
                config->setImagePathA(firstImg.toStdString());
                {
                    std::vector<std::string> stdImgs;
                    for (const auto &s : allImgs)
                        stdImgs.push_back(s.toStdString());
                    node->setGeneratedSlicePaths(stdImgs);
                    config->setGeneratedSlicePaths(stdImgs);
                }
            }
        }
    }

    if (hasLinkedImageInputs) {
        Canvas::ImageInputSources::setLinked(*config, linkedImageInputs);
        Canvas::ImageInputSources::setLinked(*node, linkedImageInputs);
        incomingImage = QString::fromStdString(config->getImagePathA());
    }

    context.incomingText = std::move(incomingText);
    context.incomingImage = std::move(incomingImage);
    context.incomingImages = std::move(incomingImages);
    context.comfyRoles = std::move(comfyRoles);
    context.connectedComfyRoles = std::move(connectedComfyRoles);
    context.comfyMask = std::move(comfyMask);
    context.relayValue = std::move(relayValue);
    context.hasRelayValue = std::move(hasRelayValue);
    context.editorInputs = std::move(editorInputs);
    context.upstream = std::move(upstream);
}

} // namespace Services
