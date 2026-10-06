#include "CanvasWidgetSupport.h"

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
        emit statusMessageChanged("No upstream sequence prompts found to sync");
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
