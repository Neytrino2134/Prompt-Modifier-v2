#include "GraphExecutionEngine.h"
#include "GeminiClient.h"
#include "AudioService.h"
#include "TripoClient.h"
#include "ImageEditorPlan.h"
#include "ImageExecutionService.h"
#include <QUuid>
#include <queue>
#include <set>
#include <map>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QImage>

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

void GraphExecutionEngine::executeGraph(Canvas::CanvasScene& scene, std::function<void(bool success, const QString& message)> onComplete, const QString& documentId) {
    if (m_isRunning) {
        if (onComplete) onComplete(false, "Graph execution already in progress.");
        return;
    }

    ++m_runVersion; m_completion=onComplete;m_documentId=documentId;m_activeEditorTasks.clear();
    m_isRunning = true;
    m_cancelled = false;
    m_executionOrder.clear();
    m_nodeOutputs.clear();m_portOutputs.clear();m_activeImageTask.clear();m_activeTripoTask.clear();

    const auto& connections = scene.getAllConnections();

    // 1. Collect all node entities
    std::map<Canvas::EntityId, int> inDegree;
    std::map<Canvas::EntityId, std::vector<Canvas::EntityId>> adj;

    // Iterate through entities to initialize graph nodes
    const auto& allEntities = scene.getAllEntities();
    for (const auto& [entityId, ent] : allEntities) {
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
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
    if (!node) {
        processNextNode(scene, index + 1, onComplete);
        return;
    }

    // Determine incoming data from upstream connections
    QString incomingText = QString::fromStdString(node->getContentText());
    QString incomingImage = QString::fromStdString(node->getImagePathA());
    QStringList incomingImages;if(!incomingImage.isEmpty())incomingImages<<incomingImage;
    PortValue relayValue;bool hasRelayValue=false;

    EditorInputs editorInputs;
    std::vector<std::shared_ptr<Canvas::ConnectionEntity>> upstream;
    for(const auto& [id,connection]:scene.getAllConnections())if(connection && connection->getToNodeId()==nodeId)upstream.push_back(connection);
    std::sort(upstream.begin(),upstream.end(),[](const auto& a,const auto& b){return a->getId()<b->getId();});
    for (const auto& conn : upstream) {
        if (conn && conn->getToNodeId() == nodeId && m_nodeOutputs.find(conn->getFromNodeId()) != m_nodeOutputs.end()) {
            const auto port=m_portOutputs.find({conn->getFromNodeId(),conn->getFromPortId()});
            const auto& value=port==m_portOutputs.end()?m_nodeOutputs[conn->getFromNodeId()]:port->second;
            relayValue=value;hasRelayValue=true;
            const auto outVal=value.text();
            if (conn->getDataType() == Canvas::PortDataType::Text || conn->getDataType() == Canvas::PortDataType::Prompt || (conn->getDataType()==Canvas::PortDataType::Any && !value.isImages())) {
                incomingText = outVal;
                if(node->getKind()==Canvas::NodeKind::ImageEditor)ImageEditorPlan::addPromptInput(editorInputs,outVal);
                else node->setContentText(outVal.toStdString());
            } else if (conn->getDataType() == Canvas::PortDataType::Image || (conn->getDataType()==Canvas::PortDataType::Any && value.isImages())) {
                const auto allImgs=value.imagePaths();
                if(node->getKind()==Canvas::NodeKind::ImageEditor){auto& paths=conn->getToPortId()=="in_image_b"?editorInputs.imagesB:editorInputs.imagesA;paths<<allImgs;continue;}
                const auto firstImg=allImgs.value(0);
                if(node->getKind()==Canvas::NodeKind::ThreeDGenerator && conn->getToPortId()!="in_prompt"){node->setProperty("threed_"+conn->getToPortId().substr(3)+"_path",firstImg.toStdString());continue;}
                if(conn->getToPortId()=="in_image_b") {node->setImagePathB(firstImg.toStdString());continue;}
                incomingImage = firstImg;incomingImages=allImgs;
                node->setImagePathA(firstImg.toStdString());
                {
                    std::vector<std::string> stdImgs;
                    for (const auto& s : allImgs) stdImgs.push_back(s.toStdString());
                    node->setGeneratedSlicePaths(stdImgs);
                }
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
        std::string primaryImg = node->getImagePathA();
        int mode = node->getImageInputMode();
        if (mode == 3 && !primaryImg.empty() && QFile::exists(QString::fromStdString(primaryImg))) {
            // Cut grid slices and cache paths
            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/PM2_Slices";
            QDir().mkpath(tmpDir);
            QImage srcImg(QString::fromStdString(primaryImg));
            if(srcImg.isNull()) {m_isRunning=false;if(onComplete)onComplete(false,"Cannot decode input image.");return;}
            auto slices = node->computeGridSliceRects();
            QStringList slicePaths;
            if (node->isIncludeOriginal()) {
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
        } else if (mode == 1 && !primaryImg.empty() && QFile::exists(QString::fromStdString(primaryImg))) {
            // Single Crop output
            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/PM2_Slices";
            QDir().mkpath(tmpDir);
            QImage srcImg(QString::fromStdString(primaryImg));
            if(srcImg.isNull()) {m_isRunning=false;if(onComplete)onComplete(false,"Cannot decode input image.");return;}
            int sx = std::clamp(static_cast<int>(node->getCropX() * srcImg.width()), 0, srcImg.width() - 1);
            int sy = std::clamp(static_cast<int>(node->getCropY() * srcImg.height()), 0, srcImg.height() - 1);
            int sw = std::clamp(static_cast<int>(node->getCropW() * srcImg.width()), 1, srcImg.width() - sx);
            int sh = std::clamp(static_cast<int>(node->getCropH() * srcImg.height()), 1, srcImg.height() - sy);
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
        GeminiClient::instance().enhancePrompt(
            incomingText,
            false,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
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
        QString targetLang = QString::fromStdString(node->getProperty("target_language", "English"));
        GeminiClient::instance().translateToPrompt(
            incomingText,
            targetLang,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::PromptAnalyzer) {
        bool softPrompt = node->getProperty("soft_prompt", "false") == "true";
        GeminiClient::instance().analyzePromptStructure(
            incomingText,
            softPrompt,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::PromptSanitizer) {
        GeminiClient::instance().sanitizePrompt(
            incomingText,
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::DataReader) {
        QString filePath = QString::fromStdString(node->getProperty("file_path", ""));
        QFile file(filePath);
        if(filePath.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) {
            m_isRunning=false;m_completion={};
            const QString message="Cannot read data file (missing, unreadable, or larger than 16 MB): "+filePath;
            emit stepCompleted(title,false);emit pipelineFinished(false,message);
            if(onComplete)onComplete(false,message);return;
        }
        const QByteArray bytes=file.readAll();
        if(file.error()!=QFileDevice::NoError){m_isRunning=false;m_completion={};const QString message=file.errorString();emit pipelineFinished(false,message);if(onComplete)onComplete(false,message);return;}
        QString textData=QString::fromUtf8(bytes);
        node->setContentText(textData.toStdString());
        m_nodeOutputs[nodeId] = textData;
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::PromptSequenceEditor) {
        QString seqText = QString::fromStdString(node->getContentText());
        m_nodeOutputs[nodeId] = seqText;
        emit stepCompleted(title, true);
        processNextNode(scene, index + 1, onComplete);
    } else if (kind == Canvas::NodeKind::ImageAnalyzer || kind == Canvas::NodeKind::CharacterAnalyzer) {
        GeminiClient::instance().analyzeImage(
            incomingImage,
            "Analyze this image and describe the subject, style, composition, colors, lighting, and detail tags for text-to-image generation.",
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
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
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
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
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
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
            [this, &scene, index, nodeId, title, onComplete, token=scene.lifetime(), run=m_runVersion](bool success, const QString& result) {
                if(run!=m_runVersion) return;
                if(token.expired() || !success) {
                    m_isRunning=false; m_completion={};
                    const QString message=token.expired()?"Canvas changed during execution.":"Node failed: "+title;
                    emit stepCompleted(title,false); emit pipelineFinished(false,message);
                    if(onComplete) onComplete(false,message); return;
                }
                if (success) {
                    m_nodeOutputs[nodeId] = result;
                    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(nodeId));
                    if (n) n->setContentText(result.toStdString());
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if (kind == Canvas::NodeKind::ThreeDGenerator) {
        if(node->getProperty("threed_batch_mode","false")=="true"){
            m_isRunning=false;m_completion={};const QString message="3D Batch preparation has not been migrated. No 3D request was submitted.";
            emit stepCompleted(title,false);emit pipelineFinished(false,message);if(onComplete)onComplete(false,message);return;
        }
        TripoGenerateRequest request;
        auto property=[&](const char* key,const char* fallback=""){return QString::fromStdString(node->getProperty(key,fallback));};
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
        if(node->isBatchApiMode()) {
            m_isRunning=false;m_completion={};
            if(onComplete) onComplete(false,"Run deferred editor generation from the node; graph Batch dependencies require migration."); return;
        }
        const auto plan=ImageEditorPlan::build(*node,std::move(editorInputs),m_documentId);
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
        ImageRequest request;request.prompt=incomingText;request.model=QString::fromStdString(node->getModel());
        request.aspectRatio=QString::fromStdString(node->getAspectRatio());request.resolution=QString::fromStdString(node->getResolution());request.nodeTitle=title;
        request.owner=m_documentId+":"+QString::number(nodeId);request.generationToken=QUuid::createUuid().toString(QUuid::WithoutBraces);node->setProperty("generation_token",request.generationToken.toStdString());
        m_activeImageTask=ImageExecutionService::instance().submit(request,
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
                }
                emit stepCompleted(title, success);
                processNextNode(scene, index + 1, onComplete);
            }
        );
    } else if(kind==Canvas::NodeKind::ImageViewer || kind==Canvas::NodeKind::MediaViewer || kind==Canvas::NodeKind::Note || kind==Canvas::NodeKind::RerouteDot || kind==Canvas::NodeKind::CharacterCard || kind==Canvas::NodeKind::ScriptViewer) {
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
