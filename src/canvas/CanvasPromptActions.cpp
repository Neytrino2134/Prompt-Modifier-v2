#include "CanvasWidgetSupport.h"
#include "PromptProcessorLayout.h"
#include "services/DataReaderPayload.h"
#include <QCryptographicHash>
#include <QFileDialog>

namespace UI {

namespace {
using PromptLayout = Canvas::PromptProcessorLayout;

void appendCommaSeparated(std::string &target, const std::string &value) {
    target = target.empty() ? value : target + ", " + value;
}

// Projects imported from the React app keep their image inline as a data URL.
QString materializeDataImage(const QString &source) {
    const int comma = source.indexOf(',');
    if (!source.startsWith("data:image/") || comma < 0 || !source.left(comma).endsWith(";base64"))
        return {};
    const auto bytes = QByteArray::fromBase64(source.mid(comma + 1).toLatin1());
    const auto image = QImage::fromData(bytes);
    if (image.isNull())
        return {};
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/imported-assets";
    QDir().mkpath(folder);
    const auto path = folder + "/" + QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) + ".png";
    return QFile::exists(path) || image.save(path, "PNG") ? path : QString{};
}
} // namespace

void CanvasWidget::setPromptProcessorImage(const std::shared_ptr<Canvas::NodeEntity> &node, const std::string &path) {
    finishInNodeTextEdit();
    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    state.multiviewInputImage = path;
    state.saveToNode(*node);
    m_readerProjectionDirty = true;
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::pastePromptProcessorImage(const std::shared_ptr<Canvas::NodeEntity> &node) {
    const auto items = m_clipboardService.extractClipboardItems();
    if (items.empty()) {
        emit statusMessageChanged("No image found on clipboard");
        return;
    }
    std::string path;
    if (items[0].type == Services::ClipboardItem::Type::FilePath) {
        path = items[0].filePath;
    } else if (!items[0].image.isNull()) {
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/pasted";
        QDir().mkpath(folder);
        const auto file = QString("%1/pasted_%2_%3.png").arg(folder, QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss")).arg(node->getId());
        if (items[0].image.save(file, "PNG"))
            path = file.toStdString();
    }
    if (path.empty()) {
        emit statusMessageChanged("Could not read image from clipboard");
        return;
    }
    setPromptProcessorImage(node, path);
    emit statusMessageChanged("Pasted from clipboard");
}

// Mirrors what the connected ports deliver, so painting never has to walk the graph.
void CanvasWidget::refreshPromptProcessorSources() {
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node || node->getKind() != Canvas::NodeKind::PromptProcessor)
            continue;
        if (!node->findPort("in_image"))
            node->addInputPort("in_image", "Image Input", Canvas::PortDataType::Image);
        if (!node->findPort("out_image"))
            node->addOutputPort("out_image", "Image Output", Canvas::PortDataType::Image);

        auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
        bool changed = node->getProperty("prompt_processor_tab", "").empty();
        if (state.multiviewInputImage.starts_with("data:")) {
            state.multiviewInputImage = materializeDataImage(QString::fromStdString(state.multiviewInputImage)).toStdString();
            changed = true;
        }
        if (changed)
            state.saveToNode(*node);

        QStringList texts;
        std::string image;
        bool textConnected = false, imageConnected = false;
        for (const auto &link : Services::DataReaderPayload::inputs(m_scene, id)) {
            const auto value = Services::DataReaderPayload::snapshot(m_scene, link->getFromNodeId(), link->getFromPortId(), {id});
            if (link->getToPortId() == "in_image") {
                imageConnected = true;
                if (image.empty() && value.isImages())
                    image = value.imagePaths().value(0).toStdString();
                continue;
            }
            textConnected = true;
            if (const auto text = value.text(); !text.trimmed().isEmpty())
                texts << text;
        }
        const auto store = [&](const char *key, const std::string &text) {
            if (node->getProperty(key, "") != text) {
                node->setProperty(key, text);
                changed = true;
            }
        };
        store("prompt_processor_text_connected", textConnected ? "1" : "0");
        store("prompt_processor_image_connected", imageConnected ? "1" : "0");
        store("prompt_processor_upstream_text", texts.join(", ").toStdString());
        store("prompt_processor_upstream_image", image);
        if (changed)
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
    }
}

void CanvasWidget::handlePromptProcessorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                   float localX, float localY) {
    if (!node || node->isCollapsed())
        return;
    const PromptLayout layout(*node);
    const QPointF point(localX, localY);
    const int control = layout.hit(point);
    if (control < 0) {
        if (const auto field = Canvas::NodeLayout::hitTestTextField(*node, point))
            startInNodeTextEdit(node, field->fieldKey, point);
        return;
    }
    finishInNodeTextEdit();
    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    const bool busy = node->getProperty("is_enhancing", "false") == "true" || Services::GraphExecutionEngine::instance().isRunning();
    const auto commit = [&] {
        state.saveToNode(*node);
        m_readerProjectionDirty = true;
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    };
    const auto copyText = [&](const std::string &text) {
        if (text.empty())
            return;
        QApplication::clipboard()->setText(QString::fromStdString(text));
        emit statusMessageChanged("Copied to clipboard");
    };
    const auto saveToLibrary = [&](const std::string &text) {
        if (text.empty())
            return;
        Services::PromptLibrary::instance().add(state.isMultiview() ? "Multiview Prompt" : "Enhanced Prompt", QString::fromStdString(text));
        emit statusMessageChanged("Saved prompt to library");
    };
    const auto pasteText = [&](std::string &target, bool append) {
        const auto text = QApplication::clipboard()->text().toStdString();
        if (text.empty())
            return;
        if (append)
            appendCommaSeparated(target, text);
        else
            target = text;
        commit();
        emit statusMessageChanged("Pasted from clipboard");
    };
    const auto browseImage = [&] {
        const auto file = QFileDialog::getOpenFileName(this, "Select image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                       "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
        if (file.isEmpty())
            return;
        setPromptProcessorImage(node, file.toStdString());
        emit statusMessageChanged("Image loaded successfully");
    };

    switch (control) {
    case PromptLayout::TabStandard:
    case PromptLayout::TabMultiview:
        state.activeTab = control == PromptLayout::TabMultiview ? "multiview" : "standard";
        commit();
        return;
    case PromptLayout::RandomWord: {
        const bool ru = I18n::Controller::instance().language() == "RU";
        appendCommaSeparated(state.inputPrompt, Core::Text::PromptProcessorNodeState::getRandomWord(ru ? "ru" : "en"));
        commit();
        return;
    }
    case PromptLayout::PasteInput: pasteText(state.inputPrompt, true); return;
    case PromptLayout::PastePrompt: pasteText(state.multiviewPrompt, false); return;
    case PromptLayout::CopyOutput: copyText(state.prompt); return;
    case PromptLayout::CopyPrompt: copyText(state.multiviewPrompt); return;
    case PromptLayout::CopyResult: copyText(state.multiviewOutput); return;
    case PromptLayout::SaveOutput: saveToLibrary(state.prompt); return;
    case PromptLayout::SaveResult: saveToLibrary(state.multiviewOutput); return;
    case PromptLayout::ResetPrompt:
        state.multiviewPrompt = Core::Text::PromptProcessorNodeState::defaultMultiviewPrompt();
        commit();
        emit statusMessageChanged("Reset prompt to default 3D Turnaround Architect specification");
        return;
    case PromptLayout::ImagePaste: pastePromptProcessorImage(node); return;
    case PromptLayout::ImageUpload: browseImage(); return;
    case PromptLayout::ImageBrowse:
        if (layout.image.empty())
            browseImage();
        return;
    case PromptLayout::ImageClear:
        state.multiviewInputImage.clear();
        commit();
        return;
    case PromptLayout::ImageCopy: {
        const QImage image(QString::fromStdString(layout.image));
        if (image.isNull()) {
            emit statusMessageChanged("Failed to copy image");
            return;
        }
        QApplication::clipboard()->setImage(image);
        emit statusMessageChanged("Copied to clipboard");
        return;
    }
    default: break;
    }

    // Options and launch controls stay locked while a request is running.
    if (busy)
        return;
    switch (control) {
    case PromptLayout::SafePrompt:
        state.safePrompt = !state.safePrompt;
        commit();
        break;
    case PromptLayout::TechnicalPrompt:
        state.technicalPrompt = !state.technicalPrompt;
        commit();
        break;
    case PromptLayout::ModelFlash:
    case PromptLayout::ModelPro:
        (state.isMultiview() ? state.multiviewModel : state.model) = control == PromptLayout::ModelPro ? "pro" : "flash";
        commit();
        break;
    case PromptLayout::Enhance: triggerPromptProcessorEnhance(node); break;
    case PromptLayout::Chain: executeChainForNode(node); break;
    default: break;
    }
}

void CanvasWidget::triggerPromptProcessorEnhance(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getProperty("is_enhancing", "false") == "true")
        return;
    finishInNodeTextEdit();
    refreshPromptProcessorSources();

    const auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    const bool multiview = state.isMultiview();
    const QString image = QString::fromStdString(PromptLayout::effectiveImage(*node));
    if (multiview && image.isEmpty()) {
        emit statusMessageChanged("Please connect or paste an input image to generate a multiview turnaround prompt.");
        return;
    }

    node->setProperty("is_enhancing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(multiview ? "Generating multiview prompt..." : "Enhancing prompt with Gemini AI...");
    update();

    const auto finished = [this, nodeId = node->getId(), multiview](bool success, const QString &result) {
        auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
        if (!n)
            return;
        n->setProperty("is_enhancing", "false");
        if (success) {
            auto s = Core::Text::PromptProcessorNodeState::fromNode(*n);
            s.prompt = result.toStdString();
            if (multiview)
                s.multiviewOutput = s.prompt;
            s.saveToNode(*n);
            m_readerProjectionDirty = true;
            emit statusMessageChanged(multiview ? "Multiview prompt generated successfully" : "Enhanced prompt generated successfully");
        } else {
            emit statusMessageChanged("Enhancement failed: " + result);
        }
        m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
        update();
    };

    if (multiview) {
        const auto instruction = QString::fromStdString(state.multiviewPrompt).trimmed().isEmpty()
                                     ? Core::Text::PromptProcessorNodeState::defaultMultiviewPrompt()
                                     : state.multiviewPrompt;
        Services::GeminiClient::instance().analyzeImage(image, QString::fromStdString(instruction), finished,
                                                        state.multiviewModel == "pro");
        return;
    }
    // A connected input replaces the local one, exactly as the field shows it.
    const std::string concepts = node->getProperty("prompt_processor_text_connected", "0") == "1"
                                     ? node->getProperty("prompt_processor_upstream_text", "")
                                     : state.inputPrompt;
    Services::GeminiClient::instance().enhancePrompt(QString::fromStdString(concepts), state.safePrompt, state.technicalPrompt,
                                                     state.model == "pro", finished);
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
