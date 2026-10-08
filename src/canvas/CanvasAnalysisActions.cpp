#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handlePromptAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                  float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    const char *keys[] = {"environment", "characters", "action", "emotion", "style"};

    for (size_t i = 0; i < 5 && i < fields.size(); ++i) {
        const auto &f = fields[i];
        // Copy button: [📋]
        QRectF copyBtnRect(nw - 48.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        if (copyBtnRect.contains(localX, localY)) {
            std::string textToCopy;
            if (i == 0)
                textToCopy = state.environment;
            else if (i == 1)
                textToCopy = state.characters.empty() ? "" : state.characters[0];
            else if (i == 2)
                textToCopy = state.action;
            else if (i == 3)
                textToCopy = state.emotion;
            else if (i == 4)
                textToCopy = state.style;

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
            if (i == 0)
                textToSave = state.environment;
            else if (i == 1)
                textToSave = state.characters.empty() ? "" : state.characters[0];
            else if (i == 2)
                textToSave = state.action;
            else if (i == 3)
                textToSave = state.emotion;
            else if (i == 4)
                textToSave = state.style;

            if (!textToSave.empty()) {
                Services::PromptLibrary::instance().add(QString("Analyzer %1").arg(keys[i]),
                                                        QString::fromStdString(textToSave));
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

void CanvasWidget::triggerPromptAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_analyzing", "false") == "true")
        return;

    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.getCombinedPrompt());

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
        promptText, state.softPrompt, [this, nodeId](bool success, const QString &result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n)
                return;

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
        });
}

void CanvasWidget::handleImageAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                 float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF descRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            descRect = f.bounds;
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
        QString file = QFileDialog::getOpenFileName(this, "Select Image to Analyze", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                    "Image Files (*.png *.jpg *.jpeg *.webp *.bmp)");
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
            Services::PromptLibrary::instance().add("Image Analyzer Prompt",
                                                    QString::fromStdString(state.description));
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
        for (const auto &[connId, conn] : m_scene.getAllConnections()) {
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
                auto command=std::make_unique<Commands::CompositeCommand>("Add Connected Prompt Analyzer");
                command->add(std::make_unique<Commands::AddEntitiesCommand>(&m_scene,std::vector<std::shared_ptr<Canvas::CanvasEntity>>{targetPromptAnalyzer}));
                command->add(std::make_unique<Commands::AddConnectionCommand>(&m_scene,std::make_shared<Canvas::ConnectionEntity>(
                    m_scene.generateConnectionId(),node->getId(),"out_description",targetPromptAnalyzer->getId(),"in_prompt",Canvas::PortDataType::Text)));
                m_commandHistory.executeCommand(std::move(command));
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

void CanvasWidget::triggerImageAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity> &node,
                                           bool isImageToText) {
    if (!node || node->getProperty("is_analyzing", "false") == "true")
        return;

    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
    QString imgPath = QString::fromStdString(state.imagePath);

    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        for (const auto &[connId, conn] : m_scene.getAllConnections()) {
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
    emit statusMessageChanged(isImageToText ? "Extracting text from image..."
                                            : "Analyzing image with Gemini Vision...");
    update();

    QString instruction =
        isImageToText
            ? "Transcribe all text found in this image, followed by a concise 1-sentence caption of the "
              "visual content."
            : "Analyze this image in detail and produce a comprehensive generative prompt describing the "
              "subjects, clothing, environment, lighting, art style, and composition.";

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().analyzeImage(
        imgPath, instruction, [this, nodeId](bool success, const QString &result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n)
                return;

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
        });
}

void CanvasWidget::handleDataReaderMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                              float localY) {
    if (!node || node->isCollapsed())
        return;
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
    for (const auto &f : fields) {
        if (f.fieldKey == "content" && f.bounds.contains(localX, localY)) {
            startInNodeTextEdit(node, "content", QPointF(localX, localY));
            return;
        }
    }
}

void CanvasWidget::triggerDataReaderRun(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;

    auto state = Core::Text::DataReaderNodeState::fromNode(*node);
    state.images.clear();
    state.text.clear();

    for (const auto &[connId, conn] : m_scene.getAllConnections()) {
        if (conn && conn->getToNodeId() == node->getId()) {
            auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
            if (srcNode) {
                if (!srcNode->getImagePathA().empty()) {
                    state.images.push_back(srcNode->getImagePathA());
                }
                const auto &slices = srcNode->getGeneratedSlicePaths();
                for (const auto &sp : slices) {
                    state.images.push_back(sp);
                }
                if (!srcNode->getContentText().empty()) {
                    if (!state.text.empty())
                        state.text += "\n---\n";
                    state.text += srcNode->getContentText();
                }
            }
        }
    }

    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(
        QString("Read %1 images and %2 chars of data").arg(state.images.size()).arg(state.text.length()));
    update();
}

} // namespace UI
