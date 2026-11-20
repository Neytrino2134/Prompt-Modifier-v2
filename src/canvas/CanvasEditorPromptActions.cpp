#include "CanvasWidgetSupport.h"
#include "ImageInputSources.h"
#include "services/DataReaderPayload.h"
#include <QSet>

namespace UI {

void CanvasWidget::syncEditorPrompts(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    Services::EditorInputs gathered;
    for (const auto &[id, c] : m_scene.getAllConnections()) {
        if (c && c->getToNodeId() == node->getId()) {
            auto srcNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
            if (srcNode) {
                if (c->getDataType() == Canvas::PortDataType::Text ||
                    c->getDataType() == Canvas::PortDataType::Prompt ||
                    c->getDataType() == Canvas::PortDataType::Any) {
                    QString text = QString::fromStdString(srcNode->getContentText());
                    Services::ImageEditorPlan::addPromptInput(gathered, text);
                    if (srcNode->getKind() == Canvas::NodeKind::PromptSequenceEditor) {
                        auto seqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*srcNode);
                        int pIdx = 0;
                        for (const auto &p : seqState.sourcePrompts) {
                            if (!p.prompt.empty())
                                gathered.framePrompts[pIdx] = QString::fromStdString(p.prompt);
                            pIdx++;
                        }
                    }
                }
            }
        }
    }

    if (!gathered.framePrompts.isEmpty()) {
        QJsonObject localObj;
        for (auto it = gathered.framePrompts.begin(); it != gathered.framePrompts.end(); ++it) {
            localObj[QString::number(it.key())] = it.value();
        }
        node->setProperty("editor_frame_prompts",
                          QJsonDocument(localObj).toJson(QJsonDocument::Compact).toStdString());
        node->setSequentialPromptMode(true);
        node->setSequenceMode(true);
        if (!gathered.framePrompts.value(0).isEmpty()) {
            node->setContentText(gathered.framePrompts.value(0).toStdString());
        }
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(
            QString("Synced %1 frame prompts from upstream sequence").arg(gathered.framePrompts.size()));
    } else if (!gathered.text.isEmpty()) {
        node->setContentText(gathered.text.join(", ").toStdString());
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Synced prompt from upstream text");
    } else {
        bool hasPromptConn = false;
        for (const auto &[id, c] : m_scene.getAllConnections()) {
            if (c && c->getToNodeId() == node->getId() && c->getToPortId() == "in_prompt") {
                hasPromptConn = true;
                break;
            }
        }
        if (hasPromptConn) {
            node->setContentText("");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        emit statusMessageChanged("No upstream sequence prompts found to sync");
    }
}

void CanvasWidget::syncEditorImages(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getKind() != Canvas::NodeKind::ImageEditor)
        return;

    std::vector<std::string> imagesA;
    std::vector<std::string> imagesB;
    bool hasConnA = false;
    bool hasConnB = false;
    std::vector<std::shared_ptr<Canvas::ConnectionEntity>> connections;
    for(const auto& [id,c]:m_scene.getAllConnections())if(c&&c->getToNodeId()==node->getId())connections.push_back(c);
    std::sort(connections.begin(),connections.end(),[](const auto& a,const auto& b){return a->getId()<b->getId();});
    for (const auto &c : connections) {
        if (!c || c->getToNodeId() != node->getId())
            continue;

        const bool isA = (c->getToPortId() == "in_image_a" || c->getToPortId() == "in_image");
        const bool isB = (c->getToPortId() == "in_image_b");
        if (!isA && !isB)
            continue;

        if (isA) hasConnA = true;
        if (isB) hasConnB = true;

        auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
        if (!srcNode)
            continue;

        Services::DataReaderPayload::State projected;
        Services::DataReaderPayload::append(projected,Services::DataReaderPayload::snapshot(m_scene,c->getFromNodeId(),c->getFromPortId()));
        const auto& paths=projected.images;
        auto &dest = isB ? imagesB : imagesA;
        for (const auto &p : paths) {
            dest.push_back(p);
        }
    }

    const auto version=node->getVersion();
    Canvas::ImageInputSources::setLinked(*node,imagesA,false);
    Canvas::ImageInputSources::setLinked(*node,imagesB,true);
    node->setProperty("editor_live_input_a",hasConnA?"1":"0");
    node->setProperty("editor_live_input_b",hasConnB?"1":"0");
    const auto selected=Canvas::EditorCanvasPaging::selectedSources(*node);
    const int count=int(selected.size());
    if(node->isSequenceMode()&&!node->isGenerating()) {
        QJsonArray keys;const auto& inputs=node->getEditorInputImages();
        auto key=[&](int i){return QString::number(i)+"|"+QString::fromStdString(i<int(inputs.size())?inputs[i]:node->getImagePathA());};
        for(int i:selected)keys.append(key(i));
        const auto before=QJsonDocument::fromJson(QByteArray::fromStdString(node->getProperty("editor_sequence_sources","[]"))).array();
        if(keys!=before) {
            auto results=QJsonDocument::fromJson(QByteArray::fromStdString(node->getProperty("editor_sequence_results","{}"))).object();
            const auto outputs=node->getEditorOutputImages();
            if(before.isEmpty()&&node->getProperty("editor_sequence_sources","").empty()) {
                for(int i=0;i<int(outputs.size())&&i<int(inputs.size());++i)if(!outputs[i].empty())results.insert(key(i),QString::fromStdString(outputs[i]));
            } else for(int i=0;i<before.size();++i) {
                const auto path=i<int(outputs.size())?QString::fromStdString(outputs[i]):QString();
                if(path.isEmpty())results.remove(before[i].toString());else results.insert(before[i].toString(),path);
            }
            QSet<QString> valid;for(int i=0;i<std::max(int(inputs.size()),node->getImagePathA().empty()?0:1);++i)valid.insert(key(i));
            for(auto it=results.begin();it!=results.end();)if(!valid.contains(it.key()))it=results.erase(it);else ++it;
            std::vector<std::string> remapped;
            for(int i=0;i<keys.size();++i){auto path=results[keys[i].toString()].toString();remapped.push_back(path.toStdString());node->setEditorOutputChecked(i,true);node->setProperty("frame_status_"+std::to_string(i),path.isEmpty()?"":"done");}
            if(remapped!=outputs)node->setEditorOutputImages(remapped);
            node->setOutputImagePath(remapped.empty()?"":remapped.front());
            node->setProperty("editor_sequence_sources",QJsonDocument(keys).toJson(QJsonDocument::Compact).toStdString());
            node->setProperty("editor_sequence_results",QJsonDocument(results).toJson(QJsonDocument::Compact).toStdString());
            node->setProperty("editor_output_page","0");
        }
    }
    const int previous=QString::fromStdString(node->getProperty("editor_projected_count","-1")).toInt();
    // Until the user edits the range by hand, it always covers every selected input (1 .. count).
    if(node->isSequenceMode() && !node->isGenerating() && count>0 && node->getProperty("editor_range_manual","0")!="1") {
        if(node->getEditorRangeStart()!=1)node->setEditorRangeStart(1);
        if(node->getEditorRangeEnd()!=count)node->setEditorRangeEnd(count);
    } else
    if(node->isSequenceMode() && count>0 && count!=previous &&
       ((previous<0&&node->getEditorRangeEnd()==12)||node->getEditorRangeEnd()==previous||node->getEditorRangeEnd()>count))node->setEditorRangeEnd(count);
    node->setProperty("editor_projected_count",std::to_string(count));
    if(version!=node->getVersion())m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
}

void CanvasWidget::syncEditorConnections(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getKind() != Canvas::NodeKind::ImageEditor)
        return;
    syncEditorPrompts(node);
    syncEditorImages(node);
}

void CanvasWidget::syncAllEditorNodes() {
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (node && node->getKind() == Canvas::NodeKind::ImageEditor) {
            syncEditorConnections(node);
        }
    }
}

void CanvasWidget::moveSelectedInputToB(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    auto inImgs = Canvas::ImageInputSources::manual(*node);
    int selIdx = node->getSelectedSourceFrameIndex();
    if (selIdx >= 0 && selIdx < static_cast<int>(inImgs.size())) {
        std::string imgPath = inImgs[selIdx];
        if (!imgPath.empty()) {
            auto bImgs = Canvas::ImageInputSources::manual(*node,true);
            bImgs.push_back(imgPath);
            Canvas::ImageInputSources::setManual(*node,bImgs,true);
            if (bImgs.size() == 1)
                node->setImagePathB(imgPath);

            inImgs.erase(inImgs.begin() + selIdx);
            Canvas::ImageInputSources::setManual(*node,inImgs);
            if (!inImgs.empty())
                node->setImagePathA(inImgs[0]);
            else
                node->setImagePathA("");
            node->setSelectedSourceFrameIndex(
                std::max(0, std::min(selIdx, static_cast<int>(inImgs.size()) - 1)));

            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Moved input image to Slot B");
            return;
        }
    }
    emit statusMessageChanged("No valid input image selected in Slot A to move to B");
}

} // namespace UI
