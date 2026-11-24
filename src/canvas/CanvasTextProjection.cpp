#include "CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QApplication>
#include <QClipboard>
#include <QTextBlock>
#include <algorithm>

namespace Canvas {

void CanvasTextController::flushToNode(CanvasScene &scene) {
    if (!m_session)
        return;

    auto entity = scene.getEntity(m_session->nodeId);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (m_session->sceneLifetime.expired() || !node || node != m_session->node.lock()) {
        cancelEditing();
        return;
    }
    if (m_session->spec.readOnly)
        return;

    QString currentText = m_session->doc.toPlainText();
    if (node->getKind() == NodeKind::PromptProcessor &&
        (m_session->fieldKey == "multiview_prompt" || m_session->fieldKey == "multiview_output")) {
        auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
        if (m_session->fieldKey == "multiview_prompt") {
            state.multiviewPrompt = currentText.toStdString();
        } else {
            state.multiviewOutput = currentText.toStdString();
            state.prompt = state.multiviewOutput;
        }
        state.saveToNode(*node);
    } else if(node->getKind()==NodeKind::Note && m_session->fieldKey.starts_with("note_caption_")) {
        auto state=Core::Text::NoteNodeState::fromNode(*node);
        for(auto& ref:state.references)if(m_session->fieldKey=="note_caption_"+ref.id)ref.caption=currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "instructions") {
        if (node->getKind() == NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
            state.prompt = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::PromptSequenceEditor) {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
            state.instruction = currentText.toStdString();
            state.saveToNode(*node);
        } else {
            node->setProperty("instructions", currentText.toStdString());
        }
    } else if (m_session->fieldKey == "chat_input") {
        auto state = Core::Chat::ChatNodeState::fromNode(*node);
        state.currentInput = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "translated_text") {
        auto state = Core::Text::TranslatorNodeState::fromNode(*node);
        state.translatedText = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "environment") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        state.environment = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "characters") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        if (state.characters.empty())
            state.characters.push_back(currentText.toStdString());
        else
            state.characters[0] = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "action") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        state.action = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "emotion") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        state.emotion = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "style") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        state.style = currentText.toStdString();
        state.saveToNode(*node);
    } else if (m_session->fieldKey == "asset_name") {
        node->setAssetName(currentText.toStdString());
    } else if (m_session->fieldKey == "icon_name") {
        node->setProperty("icon_name", currentText.toStdString());
    } else if (m_session->fieldKey == "content") {
        if (node->getKind() == NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
            state.inputPrompt = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::Translator) {
            auto state = Core::Text::TranslatorNodeState::fromNode(*node);
            state.inputText = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::PromptSanitizer) {
            auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
            state.sanitizedPrompt = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::ImageAnalyzer) {
            auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
            state.description = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::DataReader) {
            auto state = Core::Text::DataReaderNodeState::fromNode(*node);
            state.text = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::Note) {
            auto state = Core::Text::NoteNodeState::fromNode(*node);
            state.text = currentText.toStdString();
            state.saveToNode(*node);
        } else if (node->getKind() == NodeKind::PromptSequenceEditor) {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
            int idx = state.selectedFrameIndex;
            if (idx >= 0 && idx < static_cast<int>(state.sourcePrompts.size())) {
                state.sourcePrompts[idx].prompt = currentText.toStdString();
                state.saveToNode(*node);
            }
        } else if (node->getKind() == NodeKind::ImageSequenceGenerator) {
            auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
            int idx = state.selectedFrameIndex;
            if (idx >= 0 && idx < static_cast<int>(state.frames.size())) {
                state.frames[idx].prompt = currentText.toStdString();
                state.saveToNode(*node);
            }
        } else {
            node->setContentText(currentText.toStdString());
        }
    } else {
        node->setContentText(currentText.toStdString());
    }
    node->markDirty();
    emit textChanged(m_session->nodeId, m_session->fieldKey, currentText);
}

void CanvasTextController::refreshFieldLayout(CanvasScene &scene) {
    if (!m_session)
        return;
    auto node = m_session->node.lock();
    if (!node || m_session->sceneLifetime.expired() || scene.getEntity(m_session->nodeId) != node) {
        cancelEditing();
        return;
    }
    auto spec = NodeLayout::findTextField(*node, m_session->fieldKey);
    if (!spec) {
        finishEditing(scene);
        return;
    }
    m_session->spec = *spec;
    m_session->doc.updateLayout(*spec);
    // Layout refresh runs every frame. Only user input should reveal the caret;
    // otherwise a wheel/scrollbar movement would snap back on the next frame.
    m_session->scrollY=std::clamp(m_session->scrollY,0.f,std::max(0.f,m_session->doc.documentHeight()-float(spec->innerRect().height())));
    m_session->scrollX=std::clamp(m_session->scrollX,0.f,std::max(0.f,m_session->doc.documentWidth()-float(spec->innerRect().width())));
}

void CanvasTextController::onBlinkTimeout() {
    if (m_session) {
        m_session->caretVisible = !m_session->caretVisible;
        emit redrawNeeded();
    }
}

void CanvasTextController::ensureCursorVisible() {
    if (!m_session)
        return;
    QRectF cr = m_session->doc.cursorRect(m_session->cursorPosition);
    float viewH = static_cast<float>(m_session->spec.innerRect().height());
    if (cr.bottom() > m_session->scrollY + viewH) {
        m_session->scrollY = static_cast<float>(cr.bottom() - viewH + 4.0);
    } else if (cr.top() < m_session->scrollY) {
        m_session->scrollY = std::max(0.0f, static_cast<float>(cr.top() - 4.0));
    }
    const float viewW=float(m_session->spec.innerRect().width());
    if(cr.right()>m_session->scrollX+viewW)m_session->scrollX=float(cr.right())-viewW+4;
    else if(cr.left()<m_session->scrollX)m_session->scrollX=std::max(0.f,float(cr.left())-4);
    m_session->scrollX=std::clamp(m_session->scrollX,0.f,std::max(0.f,m_session->doc.documentWidth()-viewW));
    if(auto node=m_session->node.lock()) {
        node->setProperty("text_scroll_x_"+m_session->fieldKey,std::to_string(m_session->scrollX));
        node->setProperty("text_scroll_y_"+m_session->fieldKey,std::to_string(m_session->scrollY));
    }
}

void CanvasTextController::applyTextModification(CanvasScene &scene,
                                                 const std::function<void(QTextCursor &)> &editAction) {
    if (!m_session || m_session->spec.readOnly)
        return;
    if (m_session->sceneLifetime.expired() || scene.getEntity(m_session->nodeId) != m_session->node.lock()) {
        cancelEditing();
        return;
    }

    QTextDocument *doc = m_session->doc.getDocument();
    if (!doc)
        return;

    QTextCursor cur(doc);
    cur.setPosition(m_session->anchorPosition);
    cur.setPosition(m_session->cursorPosition, QTextCursor::KeepAnchor);

    editAction(cur);

    m_session->cursorPosition = cur.position();
    m_session->anchorPosition = cur.position();
    m_session->caretVisible = true;
    m_blinkTimer.start(500);

    ensureCursorVisible();
    flushToNode(scene);
    emit redrawNeeded();
}

} // namespace Canvas
