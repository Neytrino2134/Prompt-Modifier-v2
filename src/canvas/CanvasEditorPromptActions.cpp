#include "CanvasWidgetSupport.h"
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

        std::vector<std::string> paths;
        if (srcNode->getKind() == Canvas::NodeKind::ImageEditor) {
            for (const auto &p : srcNode->getEditorOutputImages()) {
                if (!p.empty() && QFile::exists(QString::fromStdString(p)))
                    paths.push_back(p);
            }
        }
        if (paths.empty()) {
            for (const auto &p : srcNode->getGeneratedSlicePaths()) {
                if (!p.empty() && QFile::exists(QString::fromStdString(p)))
                    paths.push_back(p);
            }
        }
        if(paths.empty() && srcNode->getKind()==Canvas::NodeKind::ImageInput && srcNode->getImageInputMode()==0)
            paths=srcNode->getBatchFiles();
        if (paths.empty() && !srcNode->getOutputImagePath().empty() &&
            QFile::exists(QString::fromStdString(srcNode->getOutputImagePath()))) {
            paths.push_back(srcNode->getOutputImagePath());
        }
        if (paths.empty() && !srcNode->getImagePathA().empty() &&
            QFile::exists(QString::fromStdString(srcNode->getImagePathA()))) {
            paths.push_back(srcNode->getImagePathA());
        }
        if (paths.empty()) {
            std::string prop = srcNode->getProperty("image_path", "");
            if (!prop.empty() && QFile::exists(QString::fromStdString(prop))) {
                paths.push_back(prop);
            }
        }

        auto &dest = isB ? imagesB : imagesA;
        for (const auto &p : paths) {
            dest.push_back(p);
        }
    }

    const bool wasLiveA=node->getProperty("editor_live_input_a","0")=="1";
    const bool wasLiveB=node->getProperty("editor_live_input_b","0")=="1";
    const auto version=node->getVersion();
    if (hasConnA || wasLiveA) {
        const auto oldImages=node->getEditorInputImages();
        const bool changed=node->getEditorInputImages()!=imagesA;
        if(changed)node->setEditorInputImages(imagesA);
        if (!imagesA.empty()) {
            node->setImagePathA(imagesA[0]);
            for (size_t i = 0; changed && i < imagesA.size(); ++i) {
                if(i>=oldImages.size()||oldImages[i]!=imagesA[i])node->setEditorInputChecked(static_cast<int>(i), true);
            }
        } else {
            node->setImagePathA("");
        }
    }

    if (hasConnB || wasLiveB) {
        if(node->getEditorInputImagesB()!=imagesB)node->setEditorInputImagesB(imagesB);
        if (!imagesB.empty()) {
            node->setImagePathB(imagesB[0]);
        } else {
            node->setImagePathB("");
        }
    }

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
    auto inImgs = node->getEditorInputImages();
    int selIdx = node->getSelectedSourceFrameIndex();
    if (selIdx >= 0 && selIdx < static_cast<int>(inImgs.size())) {
        std::string imgPath = inImgs[selIdx];
        if (!imgPath.empty()) {
            auto bImgs = node->getEditorInputImagesB();
            bImgs.push_back(imgPath);
            node->setEditorInputImagesB(bImgs);
            if (bImgs.size() == 1)
                node->setImagePathB(imgPath);

            inImgs.erase(inImgs.begin() + selIdx);
            node->setEditorInputImages(inImgs);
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
