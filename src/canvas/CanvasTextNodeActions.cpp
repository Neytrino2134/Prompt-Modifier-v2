#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handlePromptProcessorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF inputRect, outputRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") inputRect = f.bounds;
        else if (f.fieldKey == "instructions") outputRect = f.bounds;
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

void CanvasWidget::triggerPromptProcessorEnhance(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_enhancing", "false") == "true") return;

    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.inputPrompt);

    if (promptText.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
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
        promptText,
        state.technicalPrompt,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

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
        }
    );
}

void CanvasWidget::handleTranslatorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::TranslatorNodeState::fromNode(*node);
    float nw = node->getBounds().width;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF inputRect, outputRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") inputRect = f.bounds;
        else if (f.fieldKey == "translated_text") outputRect = f.bounds;
    }

    // Top action bar (y = 40, h = 28)
    float barY = 40.0f;
    float barH = 28.0f;
    QRectF langRect(12.0f, barY, 82.0f, barH);
    if (langRect.contains(localX, localY)) {
        state.targetLanguage = Core::Text::TranslatorNodeState::getNextLanguageCode(state.targetLanguage);
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        const auto* l = Core::Text::TranslatorNodeState::findLanguage(state.targetLanguage);
        emit statusMessageChanged(QString("Target language: %1").arg(l ? QString::fromStdString(l->name) : QString::fromStdString(state.targetLanguage)));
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

void CanvasWidget::triggerTranslatorRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_translating", "false") == "true") return;

    auto state = Core::Text::TranslatorNodeState::fromNode(*node);
    QString textToTranslate = QString::fromStdString(state.inputText);

    if (textToTranslate.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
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
        textToTranslate,
        targetLang,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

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
        }
    );
}

void CanvasWidget::handlePromptSanitizerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF boxRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") boxRect = f.bounds;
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

void CanvasWidget::triggerPromptSanitizerRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_sanitizing", "false") == "true") return;

    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.sanitizedPrompt);

    if (promptText.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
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
        promptText,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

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
        }
    );
}

void CanvasWidget::handlePromptAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    const char* keys[] = {"environment", "characters", "action", "emotion", "style"};

    for (size_t i = 0; i < 5 && i < fields.size(); ++i) {
        const auto& f = fields[i];
        // Copy button: [📋]
        QRectF copyBtnRect(nw - 48.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        if (copyBtnRect.contains(localX, localY)) {
            std::string textToCopy;
            if (i == 0) textToCopy = state.environment;
            else if (i == 1) textToCopy = state.characters.empty() ? "" : state.characters[0];
            else if (i == 2) textToCopy = state.action;
            else if (i == 3) textToCopy = state.emotion;
            else if (i == 4) textToCopy = state.style;

            if (!textToCopy.empty()) {
                QApplication::clipboard()->setText(QString::fromStdString(textToCopy));
                emit statusMessageChanged(QString("Copied %1 to clipboard").arg(keys[i]));
            }
            return;
        }

        // Save button: [💾]
        QRectF saveBtnRect(nw - 28.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        if (saveBtnRect.contains(localX, localY)) {
            std::string textToSave;
            if (i == 0) textToSave = state.environment;
            else if (i == 1) textToSave = state.characters.empty() ? "" : state.characters[0];
            else if (i == 2) textToSave = state.action;
            else if (i == 3) textToSave = state.emotion;
            else if (i == 4) textToSave = state.style;

            if (!textToSave.empty()) {
                Services::PromptLibrary::instance().add(QString("Analyzer %1").arg(keys[i]), QString::fromStdString(textToSave));
                emit statusMessageChanged(QString("Saved %1 to library").arg(keys[i]));
            }
            return;
        }

        // Field click
        if (f.bounds.contains(localX, localY)) {
            startInNodeTextEdit(node, f.fieldKey, QPointF(localX, localY));
            return;
        }
    }

    // Soft Prompt Checkbox
    float chkY = nh - 68.0f;
    QRectF softChkRect(12.0f, chkY, 180.0f, 16.0f);
    if (softChkRect.contains(localX, localY)) {
        state.softPrompt = !state.softPrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Analyze Button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF anzBtnRect(12.0f, btnY, nw - 24.0f, btnH);
    if (anzBtnRect.contains(localX, localY)) {
        triggerPromptAnalyzerRun(node);
        return;
    }
}

void CanvasWidget::triggerPromptAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_analyzing", "false") == "true") return;

    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.getCombinedPrompt());

    if (promptText.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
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
        promptText = QString::fromStdString(node->getContentText());
    }

    if (promptText.trimmed().isEmpty()) {
        emit statusMessageChanged("No prompt to analyze. Connect a node or enter prompt elements.");
        return;
    }

    node->setProperty("is_analyzing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Analyzing prompt structure with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().analyzePromptStructure(
        promptText,
        state.softPrompt,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_analyzing", "false");
            if (success) {
                auto s = Core::Text::PromptAnalyzerNodeState::fromJsonString(result.toStdString());
                s.saveToNode(*n);
                emit statusMessageChanged("Prompt analyzed successfully into structured components");
            } else {
                emit statusMessageChanged("Analysis failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handleImageAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF descRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") descRect = f.bounds;
    }

    float imgY = contentY;
    float imgH = 130.0f;
    QRectF imgBox(12.0f, imgY, nw - 24.0f, imgH);

    // Copy Image button: [📋]
    QRectF copyImgBtn(imgBox.right() - 44.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
    if (!state.imagePath.empty() && copyImgBtn.contains(localX, localY)) {
        if (QFile::exists(QString::fromStdString(state.imagePath))) {
            QImage img(QString::fromStdString(state.imagePath));
            if (!img.isNull()) {
                QApplication::clipboard()->setImage(img);
                emit statusMessageChanged("Copied image to clipboard");
            }
        }
        return;
    }

    // Clear Image button: [✖]
    QRectF clearImgBtn(imgBox.right() - 22.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
    if (!state.imagePath.empty() && clearImgBtn.contains(localX, localY)) {
        state.imagePath.clear();
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        emit statusMessageChanged("Cleared analyzer image");
        update();
        return;
    }

    // Click on image box (open file dialog if empty)
    if (imgBox.contains(localX, localY)) {
        QString file = QFileDialog::getOpenFileName(
            this,
            "Select Image to Analyze",
            QString(),
            "Image Files (*.png *.jpg *.jpeg *.webp *.bmp)"
        );
        if (!file.isEmpty()) {
            state.imagePath = file.toStdString();
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            emit statusMessageChanged("Loaded image: " + QFileInfo(file).fileName());
            update();
        }
        return;
    }

    // Action buttons
    float btnRowY = imgBox.bottom() + 6.0f;
    float btnRowH = 26.0f;
    float btnW = (nw - 30.0f) * 0.5f;

    QRectF anzBtnRect(12.0f, btnRowY, btnW, btnRowH);
    if (anzBtnRect.contains(localX, localY)) {
        triggerImageAnalyzerRun(node, false);
        return;
    }

    QRectF ocrBtnRect(anzBtnRect.right() + 6.0f, btnRowY, btnW, btnRowH);
    if (ocrBtnRect.contains(localX, localY)) {
        triggerImageAnalyzerRun(node, true);
        return;
    }

    // Copy text button [📋]
    QRectF copyBtnRect(nw - 48.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.description.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.description));
            emit statusMessageChanged("Copied prompt description to clipboard");
        }
        return;
    }

    // Save text button [💾]
    QRectF saveBtnRect(nw - 28.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
    if (saveBtnRect.contains(localX, localY)) {
        if (!state.description.empty()) {
            Services::PromptLibrary::instance().add("Image Analyzer Prompt", QString::fromStdString(state.description));
            emit statusMessageChanged("Saved prompt description to library");
        }
        return;
    }

    // Description textfield
    if (descRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }

    // Soft Prompt Checkbox
    float chkY = nh - 66.0f;
    QRectF softChkRect(12.0f, chkY, 180.0f, 16.0f);
    if (softChkRect.contains(localX, localY)) {
        state.softPrompt = !state.softPrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Chain button: "➔ Analyze Prompt (Chain)"
    float chainY = nh - 40.0f;
    float chainH = 30.0f;
    QRectF chainBtnRect(12.0f, chainY, nw - 24.0f, chainH);
    if (chainBtnRect.contains(localX, localY)) {
        if (state.description.empty()) {
            emit statusMessageChanged("Analyze an image first before chaining to Prompt Analyzer");
            return;
        }

        // Check if there is already a connected PromptAnalyzer
        std::shared_ptr<Canvas::NodeEntity> targetPromptAnalyzer;
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getFromNodeId() == node->getId()) {
                auto targetEnt = m_scene.getEntity(conn->getToNodeId());
                auto tNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(targetEnt);
                if (tNode && tNode->getKind() == Canvas::NodeKind::PromptAnalyzer) {
                    targetPromptAnalyzer = tNode;
                    break;
                }
            }
        }

        if (!targetPromptAnalyzer) {
            float spawnX = node->getBounds().x + node->getBounds().width + 60.0f;
            float spawnY = node->getBounds().y;
            Canvas::EntityId id = m_scene.generateId();
            targetPromptAnalyzer = Canvas::NodeFactory::createPromptAnalyzerNode(id, spawnX, spawnY);
            if (targetPromptAnalyzer) {
                std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { targetPromptAnalyzer };
                m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
                m_scene.addConnection(node->getId(), "out_description", targetPromptAnalyzer->getId(), "in_prompt");
            }
        }

        if (targetPromptAnalyzer) {
            targetPromptAnalyzer->setContentText(state.description);
            targetPromptAnalyzer->markDirty();
            triggerPromptAnalyzerRun(targetPromptAnalyzer);
            emit statusMessageChanged("Chained description to Prompt Analyzer");
        }
        return;
    }
}

void CanvasWidget::triggerImageAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity>& node, bool isImageToText) {
    if (!node || node->getProperty("is_analyzing", "false") == "true") return;

    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
    QString imgPath = QString::fromStdString(state.imagePath);

    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_image") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode) {
                    if (!srcNode->getImagePathA().empty()) {
                        imgPath = QString::fromStdString(srcNode->getImagePathA());
                        break;
                    }
                }
            }
        }
    }

    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        emit statusMessageChanged("Please select or connect an image to analyze.");
        return;
    }

    node->setProperty("is_analyzing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(isImageToText ? "Extracting text from image..." : "Analyzing image with Gemini Vision...");
    update();

    QString instruction = isImageToText
        ? "Transcribe all text found in this image, followed by a concise 1-sentence caption of the visual content."
        : "Analyze this image in detail and produce a comprehensive generative prompt describing the subjects, clothing, environment, lighting, art style, and composition.";

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().analyzeImage(
        imgPath,
        instruction,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_analyzing", "false");
            if (success) {
                auto s = Core::Text::ImageAnalyzerNodeState::fromNode(*n);
                s.description = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Image analysis completed successfully");
            } else {
                emit statusMessageChanged("Image analysis failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handleDataReaderMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::DataReaderNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;

    QRectF mediaBox(12.0f, contentY, nw - 24.0f, 165.0f);

    // Check thumbnail carousel clicks
    float thumbY = mediaBox.bottom() - 44.0f;
    float thumbX = mediaBox.left() + 6.0f;
    for (size_t i = 0; i < state.images.size() && i < 6; ++i) {
        QRectF tr(thumbX, thumbY, 36.0f, 36.0f);
        if (tr.contains(localX, localY)) {
            state.selectedImageIndex = static_cast<int>(i);
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
        thumbX += 40.0f;
    }

    // Read Data Button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF readBtnRect(12.0f, btnY, nw - 24.0f, btnH);
    if (readBtnRect.contains(localX, localY)) {
        triggerDataReaderRun(node);
        return;
    }

    // Content text field
    auto fields = Canvas::NodeLayout::getTextFields(*node);
    for (const auto& f : fields) {
        if (f.fieldKey == "content" && f.bounds.contains(localX, localY)) {
            startInNodeTextEdit(node, "content", QPointF(localX, localY));
            return;
        }
    }
}

void CanvasWidget::triggerDataReaderRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;

    auto state = Core::Text::DataReaderNodeState::fromNode(*node);
    state.images.clear();
    state.text.clear();

    for (const auto& [connId, conn] : m_scene.getAllConnections()) {
        if (conn && conn->getToNodeId() == node->getId()) {
            auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
            if (srcNode) {
                if (!srcNode->getImagePathA().empty()) {
                    state.images.push_back(srcNode->getImagePathA());
                }
                const auto& slices = srcNode->getGeneratedSlicePaths();
                for (const auto& sp : slices) {
                    state.images.push_back(sp);
                }
                if (!srcNode->getContentText().empty()) {
                    if (!state.text.empty()) state.text += "\n---\n";
                    state.text += srcNode->getContentText();
                }
            }
        }
    }

    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(QString("Read %1 images and %2 chars of data").arg(state.images.size()).arg(state.text.length()));
    update();
}

void CanvasWidget::handleNoteMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::NoteNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float contentW = nw - 20.0f;
    float contentY = node->getHeaderHeight() + 6.0f;

    // 1. Top Tabs
    float tabY = contentY;
    float tabH = 26.0f;
    float tabW = (contentW - 6.0f) * 0.5f;
    QRectF noteTabRect(10.0f, tabY, tabW, tabH);
    QRectF refTabRect(noteTabRect.right() + 6.0f, tabY, tabW, tabH);

    if (noteTabRect.contains(localX, localY)) {
        state.activeTab = "note";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (refTabRect.contains(localX, localY)) {
        state.activeTab = "reference";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (state.activeTab != "reference") {
        // 2. Library Dropdown Button
        float libY = tabY + tabH + 4.0f;
        float libH = 24.0f;
        QRectF libRect(10.0f, libY, contentW, libH);
        if (libRect.contains(localX, localY)) {
            showLibraryDropdownMenu(node, mapFromGlobal(QCursor::pos()));
            return;
        }

        // 3. Formatting Toolbar
        float fmtY = libY + libH + 4.0f;
        float fmtH = 24.0f;
        QRectF fmtRect(10.0f, fmtY, contentW, fmtH);
        if (fmtRect.contains(localX, localY)) {
            // (a) Font Size: [- 14 +]
            float curFmtX = 14.0f;
            QRectF decBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
            curFmtX += 18.0f;
            QRectF szLbl(curFmtX, fmtY + 3.0f, 20.0f, 18.0f);
            curFmtX += 22.0f;
            QRectF incBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);

            if (decBtn.contains(localX, localY)) {
                state.style.fontSize = std::max(10, state.style.fontSize - 2);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            if (incBtn.contains(localX, localY)) {
                state.style.fontSize = std::min(72, state.style.fontSize + 2);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }

            // (b) Bold [B] & Italic [I]
            curFmtX += 25.0f;
            QRectF boldBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
            curFmtX += 21.0f;
            QRectF italicBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);

            if (boldBtn.contains(localX, localY)) {
                state.style.isBold = !state.style.isBold;
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            if (italicBtn.contains(localX, localY)) {
                state.style.isItalic = !state.style.isItalic;
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }

            // (c) Alignment: [L] [C] [R]
            curFmtX += 27.0f;
            const char* aligns[] = {"left", "center", "right"};
            for (int a = 0; a < 3; ++a) {
                QRectF alBtn(curFmtX, fmtY + 3.0f, 17.0f, 18.0f);
                if (alBtn.contains(localX, localY)) {
                    state.style.textAlign = aligns[a];
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
                curFmtX += 19.0f;
            }

            // (d) Color Swatches (9 dots)
            curFmtX += 8.0f;
            static const std::vector<const char*> noteColors = {
                "#ffffff", "#9ca3af", "#ef4444", "#f97316", "#facc15",
                "#22d3ee", "#3b82f6", "#a855f7", "#10b981"
            };
            for (size_t c = 0; c < noteColors.size() && curFmtX + 12.0f <= fmtRect.right() - 2.0f; ++c) {
                QRectF dotR(curFmtX, fmtY + 6.0f, 11.0f, 11.0f);
                if (dotR.contains(localX, localY)) {
                    state.style.color = noteColors[c];
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
                curFmtX += 14.0f;
            }
            return;
        }

        // 4. Hit test text field
        auto fields = Canvas::NodeLayout::getTextFields(*node);
        for (const auto& f : fields) {
            if (f.fieldKey == "content" && f.bounds.contains(localX, localY)) {
                startInNodeTextEdit(node, "content", QPointF(localX, localY));
                return;
            }
        }
    }
}

bool CanvasWidget::handleTextInputBodyPress(const std::shared_ptr<Canvas::NodeEntity>& hitNode, float localX, float localY, QMouseEvent* event, const Canvas::Point2D& worldPos) {
    const float nw = hitNode->getBounds().width;
    const float hdrH = hitNode->getHeaderHeight();
    float contentW = nw - 20.0f;
    float btnW = 24.0f;
    float btnGap = 4.0f;
    float rightButtonsW = 3 * btnW + 2 * btnGap;
    float libW = std::max(80.0f, contentW - rightButtonsW - 8.0f);
    float libH = 26.0f;

    if (localY >= hdrH + 6.0f && localY <= hdrH + 6.0f + libH) {
        // 1. Library Dropdown Button (left)
        if (localX >= 10.0f && localX <= 10.0f + libW) {
            showLibraryDropdownMenu(hitNode, event->pos());
            return true;
        }

        // 2. Right Action Buttons: [+] [🗘] [🎤]
        float btnStartX = 10.0f + contentW - rightButtonsW;
        // (1) [+] Add to Library
        if (localX >= btnStartX && localX <= btnStartX + btnW) {
            openPromptLibrary(hitNode);
            return true;
        }
        // (2) [🗘] Shuffle / Random Keyword
        float randX = btnStartX + btnW + btnGap;
        if (localX >= randX && localX <= randX + btnW) {
            static const std::vector<std::string> keywords = {
                "cyberpunk samurai", "neon city rain reflections", "8k resolution", "cinematic lighting",
                "octane render", "photorealistic", "volumetric fog", "dramatic lighting", "hyperdetailed",
                "unreal engine 5", "concept art", "matte painting", "masterpiece"
            };
            static size_t kwIdx = 0;
            std::string kw = keywords[kwIdx % keywords.size()];
            kwIdx++;

            std::string cur = hitNode->getContentText();
            if (!cur.empty()) cur += ", ";
            cur += kw;
            hitNode->setContentText(cur);
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Added creative keyword: " + QString::fromStdString(kw));
            return true;
        }
        // (3) [🎤] Dictate / Mic
        float micX = randX + btnW + btnGap;
        if (localX >= micX && localX <= micX + btnW) {
            emit statusMessageChanged("Dictation recording started...");
            return true;
        }
    } else {
        // Single click on Text Area -> Start in-node text editing!
        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
        return true;
    }
    return false;
}

} // namespace UI
