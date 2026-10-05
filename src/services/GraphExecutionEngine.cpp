#include "GraphExecutionEngine.h"
#include "GeminiClient.h"
#include "AudioService.h"
#include "TripoClient.h"
#include "ImageEditorPlan.h"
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
#include <QJsonDocument>
#include <QJsonArray>
#include <QRegularExpression>

namespace Services {

GraphExecutionEngine& GraphExecutionEngine::instance() {
    static GraphExecutionEngine s_engine;
    return s_engine;
}

GraphExecutionEngine::GraphExecutionEngine(QObject* parent)
    : QObject(parent) {
}

void GraphExecutionEngine::cancelExecution() {
    if(!m_isRunning) return;
    ++m_runVersion;
    if(!m_activeImageTask.isEmpty()) { const auto id=m_activeImageTask;m_activeImageTask.clear();GenerationQueue::instance().cancel(id); }
    if(auto node=m_activeEditorNode.lock()){node->setGenerating(false);node->setProperty("active_task_ids","");for(const auto& [key,value]:node->getProperties())if(key.starts_with("frame_status_") && (value=="queued" || value=="running"))node->setProperty(key,"cancelled");}
    m_activeEditorNode.reset();
    const auto editorTasks=m_activeEditorTasks;m_activeEditorTasks.clear();for(const auto& id:editorTasks)GenerationQueue::instance().cancel(id);
    if(auto node=m_activeTripoNode.lock()){node->setProperty("threed_status","interrupted");node->setProperty("threed_error","Local monitoring stopped; remote task may continue.");}m_activeTripoNode.reset();
    if(!m_activeTripoTask.isEmpty()){const auto id=m_activeTripoTask;m_activeTripoTask.clear();TripoClient::instance().cancelTask(id);}
    auto complete=std::move(m_completion);
    m_cancelled = true;
    emit pipelineFinished(false,"Cancelled");
    if(complete) complete(false,"Cancelled");
    m_isRunning = false;
}

std::shared_ptr<Canvas::NodeEntity> GraphExecutionEngine::originNode(Canvas::CanvasScene& scene,Canvas::EntityId id) const {
    auto it=m_origins.find(id);if(it==m_origins.end())return {};
    auto node=it->second.lock();return node && scene.getEntity(id)==node?node:nullptr;
}
void GraphExecutionEngine::executeGraph(Canvas::CanvasScene& scene, std::function<void(bool success, const QString& message)> onComplete, const QString& documentId,Canvas::EntityId targetNode) {
    if (m_isRunning) {
        if (onComplete) onComplete(false, "Graph execution already in progress.");
        return;
    }

    ++m_runVersion; m_completion=onComplete;m_documentId=documentId;m_activeEditorTasks.clear();
    m_isRunning = true;
    m_cancelled = false;
    m_executionOrder.clear();
    m_nodeOutputs.clear();m_portOutputs.clear();m_activeImageTask.clear();m_activeTripoTask.clear();

    m_configurations.clear();m_origins.clear();m_connections.clear();
    for(const auto& [id,entity]:scene.getAllEntities())if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity)) {
        m_configurations[id]=std::make_shared<const Canvas::NodeEntity>(*node);m_origins[id]=node;
    }
    for(const auto& [id,connection]:scene.getAllConnections())if(connection)m_connections.push_back(std::make_shared<const Canvas::ConnectionEntity>(*connection));
    std::sort(m_connections.begin(),m_connections.end(),[](const auto& a,const auto& b){return a->getId()<b->getId();});
    std::set<Canvas::EntityId> selected;
    if(targetNode) {
        if(!m_configurations.contains(targetNode)){m_isRunning=false;m_completion={};if(onComplete)onComplete(false,"Execution target does not exist.");return;}
        std::vector<Canvas::EntityId> pending{targetNode};
        while(!pending.empty()){auto id=pending.back();pending.pop_back();if(!selected.insert(id).second)continue;for(const auto& connection:m_connections)if(connection->getToNodeId()==id)pending.push_back(connection->getFromNodeId());}
    }else for(const auto& [id,node]:m_configurations)selected.insert(id);

    // 1. Collect all node entities
    std::map<Canvas::EntityId, int> inDegree;
    std::map<Canvas::EntityId, std::vector<Canvas::EntityId>> adj;

    // Iterate through entities to initialize graph nodes
    for(auto id:selected){if(!m_configurations.contains(id)){m_isRunning=false;m_completion={};if(onComplete)onComplete(false,"Graph contains a dangling dependency.");return;}inDegree[id]=0;adj[id]={};}

    for (const auto& conn : m_connections) {
        if (!conn) continue;
        Canvas::EntityId fromId = conn->getFromNodeId();
        Canvas::EntityId toId = conn->getToNodeId();
        if (inDegree.find(toId) != inDegree.end()) {
            if(!inDegree.contains(fromId)){m_isRunning=false;m_completion={};if(onComplete)onComplete(false,"Graph contains a dangling dependency.");return;}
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

    if(m_executionOrder.size()!=inDegree.size()) {
        m_isRunning=false; m_completion={};
        if(onComplete) onComplete(false,"Graph contains a cycle. No requests were submitted.");
        emit pipelineFinished(false,"Graph contains a cycle."); return;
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
    auto node = originNode(scene,nodeId);
    if (!node) {
        m_isRunning=false;m_completion={};emit pipelineFinished(false,"Graph origin changed during execution.");if(onComplete)onComplete(false,"Graph origin changed during execution.");
        return;
    }
    auto config=std::make_shared<Canvas::NodeEntity>(*m_configurations.at(nodeId));

    // Determine incoming data from upstream connections
    QString incomingText = QString::fromStdString(config->getContentText());
    QString incomingImage = QString::fromStdString(config->getImagePathA());
    QStringList incomingImages;if(!incomingImage.isEmpty())incomingImages<<incomingImage;
    QMap<QString,QStringList> comfyRoles;if(!incomingImages.isEmpty())comfyRoles["a"]=incomingImages;
    QSet<QString> connectedComfyRoles;
    const auto comfyImageB=QString::fromStdString(config->getImagePathB());if(!comfyImageB.isEmpty())comfyRoles["b"]={comfyImageB};
    QString comfyMask=QString::fromStdString(config->getProperty("comfy_mask_path",""));
    PortValue relayValue;bool hasRelayValue=false;

    EditorInputs editorInputs;
    std::vector<std::shared_ptr<const Canvas::ConnectionEntity>> upstream;
    for(const auto& connection:m_connections)if(connection->getToNodeId()==nodeId)upstream.push_back(connection);
    for (const auto& conn : upstream) {
        if (conn && conn->getToNodeId() == nodeId && m_nodeOutputs.find(conn->getFromNodeId()) != m_nodeOutputs.end()) {
            const auto port=m_portOutputs.find({conn->getFromNodeId(),conn->getFromPortId()});
            const auto& value=port==m_portOutputs.end()?m_nodeOutputs[conn->getFromNodeId()]:port->second;
            relayValue=value;hasRelayValue=true;
            const auto outVal=value.text();
            if (conn->getDataType() == Canvas::PortDataType::Text || conn->getDataType() == Canvas::PortDataType::Prompt || (conn->getDataType()==Canvas::PortDataType::Any && !value.isImages())) {
                incomingText = outVal;
                if(config->getKind()==Canvas::NodeKind::ImageEditor)ImageEditorPlan::addPromptInput(editorInputs,outVal);
                else {node->setContentText(outVal.toStdString());config->setContentText(outVal.toStdString());}
            } else if (conn->getDataType() == Canvas::PortDataType::Image || (conn->getDataType()==Canvas::PortDataType::Any && value.isImages())) {
                const auto allImgs=value.imagePaths();
                if(config->getKind()==Canvas::NodeKind::ComfyWorkflow) {
                    if(conn->getToPortId()=="in_mask")comfyMask=allImgs.value(0);
                    else {
                        const auto role=conn->getToPortId()=="in_image_b"?QString("b"):QString("a");
                        if(!connectedComfyRoles.contains(role)){comfyRoles[role].clear();connectedComfyRoles.insert(role);}
                        comfyRoles[role]<<allImgs;
                    }
                    continue;
                }
                if(config->getKind()==Canvas::NodeKind::ImageEditor){auto& paths=conn->getToPortId()=="in_image_b"?editorInputs.imagesB:editorInputs.imagesA;paths<<allImgs;continue;}
                const auto firstImg=allImgs.value(0);
                if(config->getKind()==Canvas::NodeKind::ThreeDGenerator && conn->getToPortId()!="in_prompt"){const auto key="threed_"+conn->getToPortId().substr(3)+"_path";node->setProperty(key,firstImg.toStdString());config->setProperty(key,firstImg.toStdString());continue;}
                if(conn->getToPortId()=="in_image_b") {node->setImagePathB(firstImg.toStdString());continue;}
                incomingImage = firstImg;incomingImages=allImgs;
                node->setImagePathA(firstImg.toStdString());
                config->setImagePathA(firstImg.toStdString());
                {
                    std::vector<std::string> stdImgs;
                    for (const auto& s : allImgs) stdImgs.push_back(s.toStdString());
                    node->setGeneratedSlicePaths(stdImgs);
                    config->setGeneratedSlicePaths(stdImgs);
                }
            }
        }
    }

    QString title = QString::fromStdString(config->getTitle());
    emit stepStarted(title, "Processing node...");

    auto kind = config->getKind();
    if (kind == Canvas::NodeKind::TextInput) {
        m_nodeOutputs[nodeId] = QString::fromStdString(config->getContentText());
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::ImageInput) {
        std::string primaryImg = config->getImagePathA();
        int mode = config->getImageInputMode();
        if (mode == 3 && !primaryImg.empty() && QFile::exists(QString::fromStdString(primaryImg))) {
            // Cut grid slices and cache paths
            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/PM2_Slices";
            QDir().mkpath(tmpDir);
            QImage srcImg(QString::fromStdString(primaryImg));
            if(srcImg.isNull()) {m_isRunning=false;if(onComplete)onComplete(false,"Cannot decode input image.");return;}
            auto slices = config->computeGridSliceRects();
            QStringList slicePaths;
            if (config->isIncludeOriginal()) {
                slicePaths.append(QString::fromStdString(primaryImg));
            }
            for (size_t i = 0; i < slices.size(); ++i) {
                QRectF normR = slices[i].first;
                int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);
                QImage sub = srcImg.copy(sx, sy, sw, sh);
                QString p = tmpDir + QString("/slice_%1_%2.png").arg(nodeId).arg(i + 1);
                sub.save(p, "PNG");
                slicePaths.append(p);
            }
            std::vector<std::string> stdPaths;
            for (const auto& sp : slicePaths) stdPaths.push_back(sp.toStdString());
            node->setGeneratedSlicePaths(stdPaths);
            m_nodeOutputs[nodeId] = PortValue::images(slicePaths);
        } else if (mode == 2 && !primaryImg.empty() && QFile::exists(QString::fromStdString(primaryImg))) {
            // Multiple Frames output
            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/PM2_Slices";
            QDir().mkpath(tmpDir);
            QImage srcImg(QString::fromStdString(primaryImg));
            if(srcImg.isNull()) {m_isRunning=false;if(onComplete)onComplete(false,"Cannot decode input image.");return;}
            auto frames = config->computeFrameSliceRects();
            QStringList framePaths;
            if (config->isIncludeOriginal()) {
                framePaths.append(QString::fromStdString(primaryImg));
            }
            for (size_t i = 0; i < frames.size(); ++i) {
                QRectF normR = frames[i].first;
                int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);
                QImage sub = srcImg.copy(sx, sy, sw, sh);
                QString p = tmpDir + QString("/frame_%1_%2.png").arg(nodeId).arg(i + 1);
                sub.save(p, "PNG");
                framePaths.append(p);
            }
            std::vector<std::string> stdPaths;
            for (const auto& sp : framePaths) stdPaths.push_back(sp.toStdString());
            node->setGeneratedSlicePaths(stdPaths);
            m_nodeOutputs[nodeId] = PortValue::images(framePaths);
        } else if (mode == 4 && !config->getBatchFiles().empty()) {
            QStringList batchPaths;
            for (const auto& bf : config->getBatchFiles()) {
                if (QFile::exists(QString::fromStdString(bf))) {
                    batchPaths.append(QString::fromStdString(bf));
                }
            }
            if (batchPaths.isEmpty() && !primaryImg.empty()) {
                batchPaths.append(QString::fromStdString(primaryImg));
            }
            m_nodeOutputs[nodeId] = PortValue::images(batchPaths);
        } else if (mode == 1 && !primaryImg.empty() && QFile::exists(QString::fromStdString(primaryImg))) {
            // Single Crop output
            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/PM2_Slices";
            QDir().mkpath(tmpDir);
            QImage srcImg(QString::fromStdString(primaryImg));
            if(srcImg.isNull()) {m_isRunning=false;if(onComplete)onComplete(false,"Cannot decode input image.");return;}
            int sx = std::clamp(static_cast<int>(config->getCropX() * srcImg.width()), 0, srcImg.width() - 1);
            int sy = std::clamp(static_cast<int>(config->getCropY() * srcImg.height()), 0, srcImg.height() - 1);
            int sw = std::clamp(static_cast<int>(config->getCropW() * srcImg.width()), 1, srcImg.width() - sx);
            int sh = std::clamp(static_cast<int>(config->getCropH() * srcImg.height()), 1, srcImg.height() - sy);
            QImage sub = srcImg.copy(sx, sy, sw, sh);
            QString p = tmpDir + QString("/crop_%1.png").arg(nodeId);
            sub.save(p, "PNG");
            m_nodeOutputs[nodeId] = PortValue::images({p});
        } else {
            m_nodeOutputs[nodeId] = PortValue::images({QString::fromStdString(primaryImg)});
        }
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::PromptProcessor) {
        auto procNode = originNode(scene, nodeId);
        Core::Text::PromptProcessorNodeState state = procNode ? Core::Text::PromptProcessorNodeState::fromNode(*procNode) : Core::Text::PromptProcessorNodeState();
        QString promptToEnhance = incomingText.trimmed().isEmpty() ? QString::fromStdString(state.inputPrompt) : incomingText;
        if (procNode) procNode->setProperty("is_enhancing", "true");
        GeminiClient::instance().enhancePrompt(
            promptToEnhance,
            state.technicalPrompt,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                auto n = originNode(scene, nodeId);
                if (n) n->setProperty("is_enhancing", "false");
                if(token.expired() || !n || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto state = Core::Text::PromptProcessorNodeState::fromNode(*n);
                    state.prompt = result.toStdString();
                    state.saveToNode(*n);
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::Translator) {
        auto transNode = originNode(scene, nodeId);
        Core::Text::TranslatorNodeState state = transNode ? Core::Text::TranslatorNodeState::fromNode(*transNode) : Core::Text::TranslatorNodeState();
        QString sourceToTranslate = incomingText.trimmed().isEmpty() ? QString::fromStdString(state.inputText) : incomingText;
        QString targetLang = QString::fromStdString(state.targetLanguage.empty() ? "ru" : state.targetLanguage);
        if (transNode) transNode->setProperty("is_translating", "true");
        GeminiClient::instance().translateToPrompt(
            sourceToTranslate,
            targetLang,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                auto n = originNode(scene, nodeId);
                if (n) n->setProperty("is_translating", "false");
                if(token.expired() || !n || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto state = Core::Text::TranslatorNodeState::fromNode(*n);
                    state.translatedText = result.toStdString();
                    state.saveToNode(*n);
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::PromptAnalyzer) {
        auto anzNode = originNode(scene, nodeId);
        Core::Text::PromptAnalyzerNodeState state = anzNode ? Core::Text::PromptAnalyzerNodeState::fromNode(*anzNode) : Core::Text::PromptAnalyzerNodeState();
        QString promptText = incomingText.trimmed().isEmpty() ? QString::fromStdString(state.getCombinedPrompt()) : incomingText;
        if (promptText.trimmed().isEmpty() && anzNode) {
            promptText = QString::fromStdString(anzNode->getContentText());
        }

        if (anzNode) anzNode->setProperty("is_analyzing", "true");
        GeminiClient::instance().analyzePromptStructure(
            promptText,
            state.softPrompt,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                auto n = originNode(scene, nodeId);
                if (n) n->setProperty("is_analyzing", "false");
                if(token.expired() || !n || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    auto s = Core::Text::PromptAnalyzerNodeState::fromJsonString(result.toStdString());
                    s.saveToNode(*n);
                    m_nodeOutputs[nodeId] = QString::fromStdString(s.getCombinedPrompt());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::PromptSanitizer) {
        auto sanNode = originNode(scene, nodeId);
        Core::Text::PromptSanitizerNodeState state = sanNode ? Core::Text::PromptSanitizerNodeState::fromNode(*sanNode) : Core::Text::PromptSanitizerNodeState();
        QString promptToSanitize = incomingText.trimmed().isEmpty() ? QString::fromStdString(state.sanitizedPrompt) : incomingText;
        if (sanNode) sanNode->setProperty("is_sanitizing", "true");
        GeminiClient::instance().sanitizePrompt(
            promptToSanitize,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                auto n = originNode(scene, nodeId);
                if (n) n->setProperty("is_sanitizing", "false");
                if(token.expired() || !n || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*n);
                    state.sanitizedPrompt = result.toStdString();
                    state.saveToNode(*n);
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::DataReader) {
        auto drNode = originNode(scene, nodeId);
        Core::Text::DataReaderNodeState state = drNode ? Core::Text::DataReaderNodeState::fromNode(*drNode) : Core::Text::DataReaderNodeState();

        bool hadIncoming = false;
        if (!upstream.empty()) {
            if (!incomingImages.isEmpty()) {
                state.images.clear();
                for (const auto& p : incomingImages) {
                    state.images.push_back(p.toStdString());
                }
                hadIncoming = true;
            } else if (!incomingImage.isEmpty()) {
                state.images = { incomingImage.toStdString() };
                hadIncoming = true;
            }

            if (!incomingText.isEmpty()) {
                state.text = incomingText.toStdString();
                hadIncoming = true;
            }
        }

        if (!hadIncoming) {
            QString filePath = QString::fromStdString(config->getProperty("file_path", ""));
            if (!filePath.isEmpty() || (state.text.empty() && state.images.empty())) {
                QFile file(filePath);
                if (filePath.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > 16*1024*1024) {
                    m_isRunning = false; m_completion = {};
                    const QString message = "Cannot read data file (missing, unreadable, or larger than 16 MB): " + filePath;
                    emit stepCompleted(title, false); emit pipelineFinished(false, message);
                    if (onComplete) onComplete(false, message);
                    return;
                }
                const QByteArray bytes = file.readAll();
                if (file.error() != QFileDevice::NoError) {
                    m_isRunning = false; m_completion = {};
                    const QString message = file.errorString();
                    emit pipelineFinished(false, message);
                    if (onComplete) onComplete(false, message);
                    return;
                }
                state.text = QString::fromUtf8(bytes).toStdString();
            }
        }

        if (drNode) {
            state.saveToNode(*drNode);
            drNode->setContentText(state.text);
        }

        if (!state.images.empty()) {
            QStringList qImages;
            for (const auto& s : state.images) qImages.append(QString::fromStdString(s));
            m_nodeOutputs[nodeId] = PortValue::images(qImages);
        } else {
            m_nodeOutputs[nodeId] = QString::fromStdString(state.text);
        }

        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::PromptSequenceEditor) {
        auto seqNode = originNode(scene, nodeId);
        Core::Sequence::PromptSequenceEditorNodeState state = seqNode ? Core::Sequence::PromptSequenceEditorNodeState::fromNode(*seqNode) : Core::Sequence::PromptSequenceEditorNodeState();

        if (!upstream.empty() && !incomingText.isEmpty()) {
            QStringList lines = incomingText.split('\n', Qt::SkipEmptyParts);
            if (lines.size() > 1) {
                state.sourcePrompts.clear();
                int fNum = 1;
                for (const auto& line : lines) {
                    QString clean = line.trimmed();
                    if (clean.isEmpty()) continue;
                    Core::Sequence::PromptSequenceItem item;
                    item.frameNumber = fNum++;
                    item.sceneNumber = item.frameNumber;
                    item.prompt = clean.toStdString();
                    state.sourcePrompts.push_back(item);
                }
            } else {
                state.instruction = incomingText.toStdString();
            }
            if (seqNode) state.saveToNode(*seqNode);
        }

        std::string combined = state.getCombinedSourcePrompts();
        QString seqText = QString::fromStdString(combined.empty() ? state.instruction : combined);
        m_nodeOutputs[nodeId] = seqText;
        m_portOutputs[{nodeId, "out_sequence"}] = seqText;
        m_portOutputs[{nodeId, "out_prompt_data"}] = seqText;
        m_portOutputs[{nodeId, "out_all_data"}] = QString::fromStdString(state.toJsonString());

        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::ImageSequenceGenerator) {
        auto seqNode = originNode(scene, nodeId);
        Core::Sequence::ImageSequenceGeneratorNodeState state = seqNode ? Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*seqNode) : Core::Sequence::ImageSequenceGeneratorNodeState();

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

            if (seqNode) state.saveToNode(*seqNode);
        }

        auto genPaths = state.getGeneratedImagePaths();
        QStringList qPaths;
        for (const auto& p : genPaths) qPaths.append(QString::fromStdString(p));

        if (!qPaths.isEmpty()) {
            m_nodeOutputs[nodeId] = PortValue::images(qPaths);
            m_portOutputs[{nodeId, "out_images"}] = PortValue::images(qPaths);
        } else {
            m_nodeOutputs[nodeId] = QString::fromStdString(state.frames.empty() ? "" : state.frames[0].prompt);
        }
        m_portOutputs[{nodeId, "out_prompts"}] = QString::fromStdString(state.frames.empty() ? "" : state.frames[0].prompt);
        m_portOutputs[{nodeId, "out_data"}] = QString::fromStdString(state.toJsonString());

        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::ImageAnalyzer || kind == Canvas::NodeKind::CharacterAnalyzer) {
        auto anzNode = originNode(scene, nodeId);
        Core::Text::ImageAnalyzerNodeState state = anzNode ? Core::Text::ImageAnalyzerNodeState::fromNode(*anzNode) : Core::Text::ImageAnalyzerNodeState();
        QString imgToAnalyze = incomingImage.isEmpty() ? QString::fromStdString(state.imagePath) : incomingImage;

        if (anzNode) anzNode->setProperty("is_analyzing", "true");
        QString instruction = state.softPrompt
            ? "Analyze this image and describe the subjects, atmosphere, colors and lighting in poetic and safe terms for text-to-image generation."
            : "Analyze this image and describe the subject, style, composition, colors, lighting, and detail tags for text-to-image generation.";

        GeminiClient::instance().analyzeImage(
            imgToAnalyze,
            instruction,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                auto n = originNode(scene, nodeId);
                if (n) n->setProperty("is_analyzing", "false");
                if(token.expired() || !n || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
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
            }
        );
    } else if (kind == Canvas::NodeKind::GeminiChat) {
        auto chatNode = originNode(scene, nodeId);
        if (!chatNode) {
            emit stepCompleted(title, false);
            processNextNode(scene, index + 1, onComplete);
            return;
        }

        Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*chatNode);
        if (!incomingText.isEmpty()) {
            state.currentInput = incomingText.toStdString();
        }

        if (state.currentInput.empty() && state.attachments.empty()) {
            QString latestText = QString::fromStdString(!state.lastPrompt.empty() ? state.lastPrompt : (state.messages.empty() ? chatNode->getContentText() : state.messages.back().content));
            m_nodeOutputs[nodeId] = latestText;
            emit stepCompleted(title, true);
            processNextNode(scene, index + 1, onComplete);
            return;
        }

        Core::Chat::ChatMessage userMsg;
        userMsg.role = "user";
        userMsg.content = state.currentInput;
        for (const auto& att : state.attachments) {
            if (!att.data.empty()) userMsg.images.push_back(att.data);
        }
        state.messages.push_back(userMsg);
        state.currentInput.clear();
        state.attachments.clear();

        chatNode->setGenerating(true);
        state.saveToNode(*chatNode);

        Services::GeminiChatService::instance().sendChatTurn(
            state,
            [this, &scene, index, nodeId, title, onComplete, token = scene.lifetime(), run = m_runVersion](bool success, const Core::Chat::ChatNodeState& newState, const QString& errorMsg) {
                if (run != m_runVersion) return;
                auto n = originNode(scene, nodeId);
                if (token.expired() || !n || !success) {
                    if (n) n->setGenerating(false);
                    m_isRunning = false;
                    m_completion = {};
                    const QString message = token.expired() ? "Canvas changed during execution." : (errorMsg.isEmpty() ? ("Node failed: " + title) : errorMsg);
                    emit stepCompleted(title, false);
                    emit pipelineFinished(false, message);
                    if (onComplete) onComplete(false, message);
                    return;
                }

                n->setGenerating(false);
                newState.saveToNode(*n);
                QString resultText = QString::fromStdString(!newState.lastPrompt.empty() ? newState.lastPrompt : (newState.messages.empty() ? "" : newState.messages.back().content));
                m_nodeOutputs[nodeId] = resultText;
                emit stepCompleted(title, true);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ScriptGenerator) {
        GeminiClient::instance().enhancePrompt(
            "Write a screenplay script scene breakdown with shot list for: " + incomingText,
            false,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !originNode(scene,nodeId) || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = originNode(scene,nodeId);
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
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !originNode(scene,nodeId) || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = originNode(scene,nodeId);
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ThreeDGenerator) {
        if(config->getProperty("threed_batch_mode","false")=="true"){
            m_isRunning=false;m_completion={};const QString message="3D Batch preparation has not been migrated. No 3D request was submitted.";
            emit stepCompleted(title,false);emit pipelineFinished(false,message);if(onComplete)onComplete(false,message);return;
        }
        TripoGenerateRequest request;
        auto property=[&](const char* key,const char* fallback=""){return QString::fromStdString(config->getProperty(key,fallback));};
        request.mode=property("threed_mode","multiview_to_3d");
        request.frontImagePath=property("threed_front_path");if(request.frontImagePath.isEmpty())request.frontImagePath=incomingImage.split(';').first();
        request.leftImagePath=property("threed_left_path");request.backImagePath=property("threed_back_path");request.rightImagePath=property("threed_right_path");
        request.prompt=incomingText;request.modelVersion=property("threed_model_version","v2.5-20250123");
        request.texture=property("threed_texture","true")=="true";request.pbr=property("threed_pbr","true")=="true";
        request.textureQuality=property("threed_texture_quality","standard");request.textureAlignment=property("threed_texture_alignment","original_image");
        request.quadMesh=property("threed_quad_mesh","false")=="true";request.faceLimit=property("threed_face_limit","0").toInt();
        request.modelSeed=property("threed_model_seed","-1").toInt();request.textureSeed=property("threed_texture_seed","-1").toInt();
        m_activeTripoNode=node;node->setProperty("threed_status","uploading");
        m_activeTripoTask=TripoClient::instance().startGeneration(request,
            [this,weak=std::weak_ptr<Canvas::NodeEntity>(node),run=m_runVersion,token=scene.lifetime()](int progress,const QString& status){
                if(run!=m_runVersion || token.expired())return;
                if(auto n=weak.lock()){n->setProperty("threed_status",status.toStdString());n->setProperty("threed_progress",std::to_string(progress));}
            },
            [this,&scene,index,nodeId,title,onComplete,weak=std::weak_ptr<Canvas::NodeEntity>(node),token=scene.lifetime(),run=m_runVersion](bool success,const TripoTaskResult& result){
                if(run!=m_runVersion)return;m_activeTripoTask.clear();m_activeTripoNode.reset();
                auto n=weak.lock();
                if(token.expired() || !n || scene.getEntity(nodeId)!=n || !success){
                    m_isRunning=false;m_completion={};
                    const QString message=token.expired()?"Canvas changed during 3D generation.":(result.errorMessage.isEmpty()?"3D generation failed: "+title:result.errorMessage);
                    if(n){n->setProperty("threed_status",result.status.toStdString());n->setProperty("threed_error",message.toStdString());n->setProperty("threed_task_id",result.taskId.toStdString());}
                    emit stepCompleted(title,false);emit pipelineFinished(false,message);if(onComplete)onComplete(false,message);return;
                }
                n->setProperty("threed_status","success");n->setProperty("threed_model_url",result.output.modelUrl.toStdString());n->setProperty("threed_task_id",result.taskId.toStdString());
                n->setProperty("threed_error","");n->setOutputImagePath(result.output.renderedImageUrl.toStdString());
                m_nodeOutputs[nodeId]=result.output.modelUrl;
                m_portOutputs[{nodeId,"out_mesh"}]=result.output.modelUrl;m_portOutputs[{nodeId,"out_rendered"}]=PortValue::images({result.output.renderedImageUrl});
                emit stepCompleted(title,true);processNextNode(scene,index+1,onComplete);
            });
    } else if (kind == Canvas::NodeKind::ImageEditor) {
        if(config->isBatchApiMode()) {
            m_isRunning=false;m_completion={};
            if(onComplete) onComplete(false,"Run deferred editor generation from the node; graph Batch dependencies require migration."); return;
        }
        const auto plan=ImageEditorPlan::build(*config,std::move(editorInputs),m_documentId);
        if(!plan.error.isEmpty()){
            m_isRunning=false;m_completion={};emit stepCompleted(title,false);emit pipelineFinished(false,plan.error);if(onComplete)onComplete(false,plan.error);return;
        }
        m_activeEditorNode=node;node->setGenerating(true);const auto generationToken=QUuid::createUuid().toString(QUuid::WithoutBraces);node->setProperty("generation_token",generationToken.toStdString());
        auto error=std::make_shared<QString>();
        const auto run=m_runVersion;const auto lifetime=scene.lifetime();
        for(const auto& frame:plan.frames)node->setProperty("frame_status_"+std::to_string(frame.index),"queued");
        m_activeEditorTasks=ImageExecutionService::instance().submitFrames(plan.frames,generationToken,
                [this,&scene,nodeId,title,weak=std::weak_ptr<Canvas::NodeEntity>(node),run,lifetime,error,generationToken](int frameIndex,bool success,const QString& path,const QString& message){
                    if(run!=m_runVersion)return;
                    auto n=weak.lock();const bool valid=!lifetime.expired() && n && scene.getEntity(nodeId)==n && QString::fromStdString(n->getProperty("generation_token",""))==generationToken;
                    if(!valid && error->isEmpty())*error="Canvas changed during editor generation.";
                    if(valid){
                        n->setProperty("frame_status_"+std::to_string(frameIndex),success?"done":(message=="Cancelled"?"cancelled":"failed"));n->setProperty("frame_error_"+std::to_string(frameIndex),message.toStdString());
                        if(success){auto outputs=n->getEditorOutputImages();if(frameIndex>=int(outputs.size()))outputs.resize(frameIndex+1);outputs[frameIndex]=path.toStdString();n->setEditorOutputImages(outputs);n->setOutputImagePath(path.toStdString());n->addHistoryOutput(path.toStdString());}
                        else if(error->isEmpty())*error=message.isEmpty()?"Editor frame failed: "+title:message;
                    }
                },[this,&scene,index,nodeId,title,onComplete,weak=std::weak_ptr<Canvas::NodeEntity>(node),run,lifetime,error,generationToken](const FrameRunSummary& summary){
                    if(run!=m_runVersion)return;
                    auto n=weak.lock();const bool valid=!lifetime.expired() && n && scene.getEntity(nodeId)==n && QString::fromStdString(n->getProperty("generation_token",""))==generationToken;
                    if(!valid && error->isEmpty())*error="Canvas changed during editor generation.";
                    if(!summary.success() && error->isEmpty())*error=summary.error;
                    m_activeEditorTasks.clear();m_activeEditorNode.reset();if(valid){n->setGenerating(false);n->setProperty("active_task_ids","");}
                    if(!error->isEmpty()){m_isRunning=false;m_completion={};emit stepCompleted(title,false);emit pipelineFinished(false,*error);if(onComplete)onComplete(false,*error);return;}
                    QStringList paths;for(const auto& output:n->getEditorOutputImages())paths<<QString::fromStdString(output);
                    m_nodeOutputs[nodeId]=PortValue::images(paths);emit stepCompleted(title,true);processNextNode(scene,index+1,onComplete);
                });
        node->setProperty("active_task_ids",m_activeEditorTasks.join(';').toStdString());
    } else if (kind == Canvas::NodeKind::ImageOutput) {
        ImageRequest request;
        request.prompt = !incomingText.isEmpty() ? incomingText : QString::fromStdString(config->getProperty("custom_prompt", config->getContentText()));
        request.model = QString::fromStdString(config->getModel());
        request.aspectRatio = QString::fromStdString(config->getAspectRatio());
        request.resolution = QString::fromStdString(config->getResolution());
        request.provider = QString::fromStdString(config->getProperty("provider", "gemini"));
        request.nodeTitle = title;
        request.owner = m_documentId + ":" + QString::number(nodeId);
        request.generationToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
        node->setProperty("generation_token", request.generationToken.toStdString());
        m_activeImageTask = ImageExecutionService::instance().submit(request,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion, weak=std::weak_ptr<Canvas::NodeEntity>(node), generationToken=request.generationToken](bool success, const QString& savedPath, const QString& error) {
                if(run!=m_runVersion) return;
                auto origin=weak.lock();
                const bool valid=!token.expired() && origin && scene.getEntity(nodeId)==origin && QString::fromStdString(origin->getProperty("generation_token",""))==generationToken;
                if(!valid || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=!valid?"Generation origin changed during execution.":("Node failed: "+title+". "+error);
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = PortValue::images({savedPath});
                    origin->setOutputImagePath(savedPath.toStdString());
                    origin->setImagePathA(savedPath.toStdString());
                    origin->addHistoryOutput(savedPath.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ComfyWorkflow) {
        ImageRequest request;
        request.prompt=incomingText;
        request.nodeTitle=title;request.owner=m_documentId+":"+QString::number(nodeId);
        request.generationToken=QUuid::createUuid().toString(QUuid::WithoutBraces);
        request.imageRoles=comfyRoles;for(const auto& role:comfyRoles)request.images<<role;request.maskPath=comfyMask;
        QJsonObject graph;QString error;
        const auto outputs=QString::fromStdString(config->getProperty("comfy_output_nodes","")).split(QRegularExpression("[,;\\s]+"),Qt::SkipEmptyParts);
        const ComfyBinding binding{QString::fromStdString(config->getProperty("comfy_prompt_binding_node","")),QString::fromStdString(config->getProperty("comfy_prompt_binding_input",""))};
        if(!ComfyWorkflow::parseApi(QByteArray::fromStdString(config->getProperty("comfy_workflow_json","")),&graph,&error)
           || !ComfyWorkflow::prepare(&request,graph,outputs,QString::fromStdString(config->getProperty("comfy_server_url","http://127.0.0.1:8188")),
               config->getProperty("comfy_use_workflow_prompt","false")=="true",binding,&error)) {
            m_isRunning=false;m_completion={};node->setProperty("comfy_status","failed");node->setProperty("comfy_error",error.toStdString());
            emit stepCompleted(title,false);emit pipelineFinished(false,error);if(onComplete)onComplete(false,error);return;
        }
        request.providerOptions["imageBindings"]=QJsonDocument::fromJson(QByteArray::fromStdString(config->getProperty("comfy_image_bindings","{}"))).object();
        node->setProperty("generation_token",request.generationToken.toStdString());
        node->setProperty("comfy_status","running");node->setProperty("comfy_error","");

        m_activeImageTask = ImageExecutionService::instance().submitResult(request,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion, weak=std::weak_ptr<Canvas::NodeEntity>(node), generationToken=request.generationToken](bool success, const ImageResult& result, const QString& error) {
                if (run != m_runVersion) return;
                auto origin = weak.lock();
                const bool valid = !token.expired() && origin && scene.getEntity(nodeId) == origin && QString::fromStdString(origin->getProperty("generation_token", "")) == generationToken;
                if (!valid || !success) {
                    m_isRunning = false; m_completion = {};
                    if (origin) {
                        origin->setProperty("comfy_status", error=="Cancelled"?"cancelled":"failed");
                        origin->setProperty("comfy_error", error.toStdString());
                    }
                    const QString message = !valid ? "Generation origin changed during execution." : ("Node failed: " + title + ". " + error);
                    emit stepCompleted(title, false); emit pipelineFinished(false, message);
                    if (onComplete) onComplete(false, message); return;
                }
                const auto savedPath=result.primary();
                if (origin) {
                    origin->setProperty("comfy_status", "done");
                    origin->setOutputImagePath(savedPath.toStdString());
                    for(const auto& path:result.paths)origin->addHistoryOutput(path.toStdString());
                    origin->setProperty("comfy_outputs",QJsonDocument(QJsonArray::fromStringList(result.paths)).toJson(QJsonDocument::Compact).toStdString());
                    origin->setProperty("comfy_artifacts",QJsonDocument(result.artifacts).toJson(QJsonDocument::Compact).toStdString());
                }
                PortValue all=PortValue::images(result.paths);
                if(result.artifacts.size()==result.paths.size()){
                    PortValue::Images assets;for(auto item:result.artifacts){auto a=item.toObject();assets.push_back({a["id"].toString(),a["path"].toString(),a["mime"].toString(),QSize(a["width"].toInt(),a["height"].toInt()),qint64(a["bytes"].toDouble())});}all=PortValue::assets(assets);
                }
                m_nodeOutputs[nodeId]=all;m_portOutputs[{nodeId,"out_images"}]=all;
                m_portOutputs[{nodeId,"out_image"}]=PortValue::images({savedPath});
                emit stepCompleted(title, true);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ImageViewer) {
        if (!incomingImages.isEmpty()) {
            m_nodeOutputs[nodeId] = PortValue::images(incomingImages);
            node->setImagePathA(incomingImages.first().toStdString());
            std::vector<std::string> stdPaths;
            for (const auto& p : incomingImages) stdPaths.push_back(p.toStdString());
            node->setGeneratedSlicePaths(stdPaths);
        } else if (!config->getImagePathA().empty()) {
            m_nodeOutputs[nodeId] = PortValue::images({QString::fromStdString(config->getImagePathA())});
        } else {
            m_nodeOutputs[nodeId] = PortValue(incomingText);
        }
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind==Canvas::NodeKind::MediaViewer || kind==Canvas::NodeKind::Note || kind==Canvas::NodeKind::RerouteDot || kind==Canvas::NodeKind::CharacterCard || kind==Canvas::NodeKind::ScriptViewer) {
        m_nodeOutputs[nodeId]=(kind==Canvas::NodeKind::RerouteDot && hasRelayValue)?relayValue:(incomingImages.isEmpty()?PortValue(incomingText):PortValue::images(incomingImages));
        emit stepCompleted(title,true);processNextNode(scene,index+1,onComplete);
    } else {
        m_isRunning=false;m_completion={};
        const QString message="Execution of this node has not been migrated: "+title;
        emit stepCompleted(title,false);emit pipelineFinished(false,message);
        if(onComplete)onComplete(false,message);
    }
}
} // namespace Services
