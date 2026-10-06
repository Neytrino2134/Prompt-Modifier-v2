#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handlePromptProcessorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                   float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF inputRect, outputRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            inputRect = f.bounds;
        else if (f.fieldKey == "instructions")
            outputRect = f.bounds;
    }

    // 1. Input section buttons: Random Word (nw - 54) and Paste (nw - 32)
    QRectF randomBtnRect(nw - 54.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
    if (randomBtnRect.contains(localX, localY)) {
        std::string word = Core::Text::PromptProcessorNodeState::getRandomWord("en");
        if (!state.inputPrompt.empty()) {
            state.inputPrompt += ", " + word;
        } else {
            state.inputPrompt = word;
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        emit statusMessageChanged("Added random words to prompt");
        update();
        return;
    }

    QRectF pasteBtnRect(nw - 32.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
    if (pasteBtnRect.contains(localX, localY)) {
        QString text = QApplication::clipboard()->text();
        if (!text.isEmpty()) {
            if (!state.inputPrompt.empty()) {
                state.inputPrompt += ", " + text.toStdString();
            } else {
                state.inputPrompt = text.toStdString();
            }
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            emit statusMessageChanged("Pasted from clipboard");
            update();
        }
        return;
    }

    // 2. Input textfield
    if (inputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }

    // 3. Output section buttons: Copy (nw - 54) and Save (nw - 32)
    QRectF copyBtnRect(nw - 54.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.prompt.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.prompt));
            emit statusMessageChanged("Copied enhanced prompt to clipboard");
        }
        return;
    }

    QRectF saveBtnRect(nw - 32.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
    if (saveBtnRect.contains(localX, localY)) {
        if (!state.prompt.empty()) {
            Services::PromptLibrary::instance().add("Enhanced Prompt", QString::fromStdString(state.prompt));
            emit statusMessageChanged("Saved prompt to library");
        }
        return;
    }

    // 4. Output textfield
    if (outputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "instructions", QPointF(localX, localY));
        return;
    }

    // 5. Checkboxes row (Safe Prompt & Technical Details)
    float chkY = outputRect.bottom() + 6.0f;
    QRectF safeChkRect(12.0f, chkY, 100.0f, 16.0f);
    if (safeChkRect.contains(localX, localY)) {
        state.safePrompt = !state.safePrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    QRectF techChkRect(125.0f, chkY, 120.0f, 16.0f);
    if (techChkRect.contains(localX, localY)) {
        state.technicalPrompt = !state.technicalPrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // 6. Bottom action bar (Model toggle, Enhance button, Chain button)
    float barY = nh - 42.0f;
    float barH = 32.0f;
    QRectF modelRect(12.0f, barY, 80.0f, barH);
    if (modelRect.contains(localX, localY)) {
        if (localX < modelRect.left() + modelRect.width() * 0.5f) {
            state.model = "flash";
        } else {
            state.model = "pro";
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    float chainBtnW = 32.0f;
    float enhBtnX = modelRect.right() + 6.0f;
    float enhBtnW = nw - enhBtnX - chainBtnW - 18.0f;
    QRectF enhBtnRect(enhBtnX, barY, enhBtnW, barH);
    if (enhBtnRect.contains(localX, localY)) {
        triggerPromptProcessorEnhance(node);
        return;
    }

    QRectF chainBtnRect(nw - chainBtnW - 12.0f, barY, chainBtnW, barH);
    if (chainBtnRect.contains(localX, localY)) {
        executeChainForNode(node);
        return;
    }
}

void CanvasWidget::triggerPromptProcessorEnhance(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_enhancing", "false") == "true")
        return;

    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.inputPrompt);

    if (promptText.trimmed().isEmpty()) {
        for (const auto &[connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_prompt") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    promptText = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (promptText.trimmed().isEmpty()) {
        emit statusMessageChanged("Input prompt is empty. Type a prompt or connect a node.");
        return;
    }

    node->setProperty("is_enhancing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Enhancing prompt with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().enhancePrompt(
        promptText, state.technicalPrompt, [this, nodeId](bool success, const QString &result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n)
                return;

            n->setProperty("is_enhancing", "false");
            if (success) {
                auto s = Core::Text::PromptProcessorNodeState::fromNode(*n);
                s.prompt = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Enhanced prompt generated successfully");
            } else {
                emit statusMessageChanged("Enhancement failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        });
}

void CanvasWidget::handleTranslatorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                              float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Text::TranslatorNodeState::fromNode(*node);
    float nw = node->getBounds().width;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF inputRect, outputRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            inputRect = f.bounds;
        else if (f.fieldKey == "translated_text")
            outputRect = f.bounds;
    }

    // Top action bar (y = 40, h = 28)
    float barY = 40.0f;
    float barH = 28.0f;
    QRectF langRect(12.0f, barY, 82.0f, barH);
    if (langRect.contains(localX, localY)) {
        state.targetLanguage = Core::Text::TranslatorNodeState::getNextLanguageCode(state.targetLanguage);
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        const auto *l = Core::Text::TranslatorNodeState::findLanguage(state.targetLanguage);
        emit statusMessageChanged(
            QString("Target language: %1")
                .arg(l ? QString::fromStdString(l->name) : QString::fromStdString(state.targetLanguage)));
        update();
        return;
    }

    QRectF modelRect(langRect.right() + 6.0f, barY, 80.0f, barH);
    if (modelRect.contains(localX, localY)) {
        if (localX < modelRect.left() + modelRect.width() * 0.5f) {
            state.model = "flash";
        } else {
            state.model = "pro";
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    QRectF pasteBtnRect(modelRect.right() + 6.0f, barY, 28.0f, barH);
    if (pasteBtnRect.contains(localX, localY)) {
        QString text = QApplication::clipboard()->text();
        if (!text.isEmpty()) {
            state.inputText = text.toStdString();
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            emit statusMessageChanged("Pasted text into translator");
            update();
        }
        return;
    }

    float transBtnX = pasteBtnRect.right() + 6.0f;
    float transBtnW = nw - transBtnX - 12.0f;
    QRectF transBtnRect(transBtnX, barY, transBtnW, barH);
    if (transBtnRect.contains(localX, localY)) {
        triggerTranslatorRun(node);
        return;
    }

    // Clear input button [✖]
    QRectF clearBtnRect(nw - 30.0f, inputRect.top() - 18.0f, 18.0f, 18.0f);
    if (clearBtnRect.contains(localX, localY)) {
        state.inputText.clear();
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        emit statusMessageChanged("Cleared translator input");
        update();
        return;
    }

    if (inputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }

    // Copy translated button [📋]
    QRectF copyBtnRect(nw - 30.0f, outputRect.top() - 18.0f, 18.0f, 18.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.translatedText.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.translatedText));
            emit statusMessageChanged("Copied translation to clipboard");
        }
        return;
    }

    if (outputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "translated_text", QPointF(localX, localY));
        return;
    }
}

void CanvasWidget::triggerTranslatorRun(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_translating", "false") == "true")
        return;

    auto state = Core::Text::TranslatorNodeState::fromNode(*node);
    QString textToTranslate = QString::fromStdString(state.inputText);

    if (textToTranslate.trimmed().isEmpty()) {
        for (const auto &[connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_source") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    textToTranslate = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (textToTranslate.trimmed().isEmpty()) {
        emit statusMessageChanged("Translator input is empty. Type a prompt or connect a node.");
        return;
    }

    node->setProperty("is_translating", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Translating prompt with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    QString targetLang = QString::fromStdString(state.targetLanguage.empty() ? "ru" : state.targetLanguage);
    Services::GeminiClient::instance().translateToPrompt(
        textToTranslate, targetLang, [this, nodeId](bool success, const QString &result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n)
                return;

            n->setProperty("is_translating", "false");
            if (success) {
                auto s = Core::Text::TranslatorNodeState::fromNode(*n);
                s.translatedText = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Prompt translated successfully");
            } else {
                emit statusMessageChanged("Translation failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        });
}

void CanvasWidget::handlePromptSanitizerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                   float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF boxRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            boxRect = f.bounds;
    }

    // Copy button
    QRectF copyBtnRect(nw - 32.0f, boxRect.top() + 4.0f, 18.0f, 18.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.sanitizedPrompt.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.sanitizedPrompt));
            emit statusMessageChanged("Copied sanitized prompt to clipboard");
        }
        return;
    }

    // Sanitize button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF sanBtnRect(12.0f, btnY, nw - 24.0f, btnH);
    if (sanBtnRect.contains(localX, localY)) {
        triggerPromptSanitizerRun(node);
        return;
    }

    if (boxRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }
}

void CanvasWidget::triggerPromptSanitizerRun(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_sanitizing", "false") == "true")
        return;

    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.sanitizedPrompt);

    if (promptText.trimmed().isEmpty()) {
        for (const auto &[connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_prompt") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    promptText = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (promptText.trimmed().isEmpty()) {
        emit statusMessageChanged("No prompt to sanitize. Connect a node or enter text.");
        return;
    }

    node->setProperty("is_sanitizing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Sanitizing prompt with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().sanitizePrompt(
        promptText, [this, nodeId](bool success, const QString &result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n)
                return;

            n->setProperty("is_sanitizing", "false");
            if (success) {
                auto s = Core::Text::PromptSanitizerNodeState::fromNode(*n);
                s.sanitizedPrompt = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Prompt sanitized successfully");
            } else {
                emit statusMessageChanged("Sanitization failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        });
}

} // namespace UI
