#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handlePromptSequenceEditorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                        float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float padX = 12.0f;
    float boxW = nw - 24.0f;

    // 1. Model pill
    QRectF modelPill(padX, contentY + 4.0f, 80.0f, 26.0f);
    if (modelPill.contains(localX, localY)) {
        state.model = (state.model == "flash") ? "pro" : "flash";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Switched model to %1").arg(QString::fromStdString(state.model)));
        return;
    }

    // 2. Add Scene pill
    QRectF addScenePill(nw - padX - 86.0f, contentY + 4.0f, 86.0f, 26.0f);
    if (addScenePill.contains(localX, localY)) {
        int nextScene = static_cast<int>(state.sourcePrompts.size()) + 1;
        state.addSourcePrompt(nextScene, "Scene " + std::to_string(nextScene) + " new prompt");
        state.selectedFrameIndex = static_cast<int>(state.sourcePrompts.size()) - 1;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Added Scene %1").arg(nextScene));
        return;
    }

    // 3. Middle scenes list rows
    float scenesY = contentY + 34.0f + 46.0f + 8.0f;
    float rowH = 26.0f;
    int numScenes = static_cast<int>(state.sourcePrompts.size());
    for (int i = 0; i < std::min(numScenes, 3); ++i) {
        QRectF rowRect(padX + 4.0f, scenesY + 4.0f + i * (rowH + 3.0f), boxW - 8.0f, rowH);
        if (rowRect.contains(localX, localY)) {
            state.selectedFrameIndex = i;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 4. Modify button
    QRectF modifyBtn(padX, nh - 40.0f, boxW - 84.0f, 32.0f);
    if (modifyBtn.contains(localX, localY)) {
        triggerPromptSequenceModify(node);
        return;
    }

    // 5. Copy button
    QRectF copyBtn(nw - padX - 78.0f, nh - 40.0f, 78.0f, 32.0f);
    if (copyBtn.contains(localX, localY)) {
        std::string text = state.getCombinedSourcePrompts();
        QApplication::clipboard()->setText(QString::fromStdString(text));
        emit statusMessageChanged("Copied prompt sequence to clipboard");
        return;
    }

    // 6. Hit test text fields
    auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
    if (hitField) {
        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
    }
}

void CanvasWidget::triggerPromptSequenceModify(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_modifying", "false") == "true")
        return;
    auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
    if (state.sourcePrompts.empty())
        return;

    node->setProperty("is_modifying", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Modifying sequence prompts with Gemini...");

    QString basePrompt = QString::fromStdString(state.getCombinedSourcePrompts());
    QString instruction = QString::fromStdString(state.instruction);
    QString fullRequest =
        QString("Instructions: %1\n\nSequence Prompts to Modify:\n%2")
            .arg(instruction.isEmpty() ? "Refine and harmonize atmospheric continuity across scenes."
                                       : instruction)
            .arg(basePrompt);

    Services::GeminiClient::instance().enhancePrompt(
        fullRequest, false, [this, node](bool success, const QString &result) {
            node->setProperty("is_modifying", "false");
            if (success) {
                auto s = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
                QStringList lines = result.split('\n', Qt::SkipEmptyParts);
                s.modifiedPrompts.clear();
                int fNum = 1;
                for (const auto &line : lines) {
                    QString clean = line.trimmed();
                    if (clean.isEmpty())
                        continue;
                    Core::Sequence::PromptSequenceItem item;
                    item.frameNumber = fNum++;
                    item.sceneNumber = item.frameNumber;
                    item.prompt = clean.toStdString();
                    s.modifiedPrompts.push_back(item);
                }
                if (s.modifiedPrompts.empty()) {
                    Core::Sequence::PromptSequenceItem item;
                    item.frameNumber = 1;
                    item.sceneNumber = 1;
                    item.prompt = result.toStdString();
                    s.modifiedPrompts.push_back(item);
                }
                s.saveToNode(*node);
                emit statusMessageChanged("Prompt sequence modified successfully!");
            } else {
                emit statusMessageChanged("Sequence modification failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
}

void CanvasWidget::handleImageSequenceGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                          float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float padX = 12.0f;
    float boxW = nw - 24.0f;

    // 1. Scrubber chips
    float scrubY = contentY + 4.0f + 150.0f + 6.0f;
    float chipW = 28.0f;
    float chipH = 24.0f;
    int maxChips = std::min(static_cast<int>(state.frames.size()), 8);
    for (int i = 0; i < maxChips; ++i) {
        QRectF chip(padX + 6.0f + i * (chipW + 5.0f), scrubY + 5.0f, chipW, chipH);
        if (chip.contains(localX, localY)) {
            state.selectedFrameIndex = i;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 2. Generate button
    QRectF genBtn(padX, nh - 40.0f, boxW - 84.0f, 32.0f);
    if (genBtn.contains(localX, localY)) {
        triggerImageSequenceGenerate(node);
        return;
    }

    // 3. Clear button
    QRectF clearBtn(nw - padX - 78.0f, nh - 40.0f, 78.0f, 32.0f);
    if (clearBtn.contains(localX, localY)) {
        state.clearImages();
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Cleared sequence images");
        return;
    }

    // 4. Hit test text fields
    auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
    if (hitField) {
        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
    }
}

void CanvasWidget::triggerImageSequenceGenerate(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_generating", "false") == "true")
        return;
    auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
    if (state.frames.empty())
        return;

    int idx = state.selectedFrameIndex;
    if (idx < 0 || idx >= static_cast<int>(state.frames.size()))
        return;

    node->setProperty("is_generating", "true");
    state.frames[idx].status = "generating";
    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(
        QString("Generating Frame %1 with %2...").arg(idx + 1).arg(QString::fromStdString(state.model)));

    Services::ImageRequest req;
    req.prompt = QString::fromStdString(state.frames[idx].prompt);
    req.model = QString::fromStdString(state.model);
    req.aspectRatio = QString::fromStdString(state.aspectRatio);
    req.resolution = QString::fromStdString(state.resolution);
    req.owner = QString("seq_%1").arg(node->getId());

    Services::ImageExecutionService::instance().submit(
        req, [this, node, idx](bool success, const QString &savedPath, const QString &error) {
            node->setProperty("is_generating", "false");
            auto s = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
            if (idx >= 0 && idx < static_cast<int>(s.frames.size())) {
                if (success) {
                    s.frames[idx].imagePath = savedPath.toStdString();
                    s.frames[idx].status = "completed";
                    s.frames[idx].errorMessage.clear();
                    emit statusMessageChanged(QString("Frame %1 generated successfully!").arg(idx + 1));
                } else {
                    s.frames[idx].status = "error";
                    s.frames[idx].errorMessage = error.toStdString();
                    emit statusMessageChanged(QString("Frame %1 failed: %2").arg(idx + 1).arg(error));
                }
            }
            s.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
}

} // namespace UI
