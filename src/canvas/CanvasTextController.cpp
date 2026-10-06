#include "CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QApplication>
#include <QClipboard>
#include <QTextBlock>
#include <algorithm>

namespace Canvas {

const std::string CanvasTextController::s_emptyString = "";

CanvasTextController::CanvasTextController(QObject* parent)
    : QObject(parent)
{
    connect(&m_blinkTimer, &QTimer::timeout, this, &CanvasTextController::onBlinkTimeout);
}

CanvasTextController::~CanvasTextController() {
    m_blinkTimer.stop();
}

bool CanvasTextController::startEditing(
    CanvasScene& scene,
    EntityId nodeId,
    const std::string& fieldKey,
    const QPointF& clickPosInNode
) {
    auto entity = scene.getEntity(nodeId);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (!node || node->isCollapsed()) return false;

    auto fieldOpt = NodeLayout::findTextField(*node, fieldKey);
    if (!fieldOpt) return false;

    if (m_session && (m_session->nodeId != nodeId || m_session->fieldKey != fieldKey)) {
        finishEditing(scene);
    }

    ActiveTextSession s;
    s.sceneLifetime=scene.lifetime();s.node=node;
    s.nodeId = nodeId;
    s.fieldKey = fieldKey;
    s.spec = *fieldOpt;

    QString initialText;
    if (fieldKey == "instructions") {
        if (node->getKind() == NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.prompt);
        } else if (node->getKind() == NodeKind::PromptSequenceEditor) {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.instruction);
        } else {
            initialText = QString::fromStdString(node->getProperty("instructions", ""));
        }
    } else if (fieldKey == "chat_input") {
        auto state = Core::Chat::ChatNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.currentInput);
    } else if (fieldKey == "translated_text") {
        auto state = Core::Text::TranslatorNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.translatedText);
    } else if (fieldKey == "environment") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.environment);
    } else if (fieldKey == "characters") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.characters.empty() ? "" : state.characters[0]);
    } else if (fieldKey == "action") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.action);
    } else if (fieldKey == "emotion") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.emotion);
    } else if (fieldKey == "style") {
        auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
        initialText = QString::fromStdString(state.style);
    } else if (fieldKey == "content") {
        if (node->getKind() == NodeKind::PromptProcessor) {
            auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.inputPrompt);
        } else if (node->getKind() == NodeKind::Translator) {
            auto state = Core::Text::TranslatorNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.inputText);
        } else if (node->getKind() == NodeKind::PromptSanitizer) {
            auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.sanitizedPrompt);
        } else if (node->getKind() == NodeKind::ImageAnalyzer) {
            auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.description);
        } else if (node->getKind() == NodeKind::DataReader) {
            auto state = Core::Text::DataReaderNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.text);
        } else if (node->getKind() == NodeKind::Note) {
            auto state = Core::Text::NoteNodeState::fromNode(*node);
            initialText = QString::fromStdString(state.text);
        } else if (node->getKind() == NodeKind::PromptSequenceEditor) {
            auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
            int idx = state.selectedFrameIndex;
            if (idx >= 0 && idx < static_cast<int>(state.sourcePrompts.size())) {
                initialText = QString::fromStdString(state.sourcePrompts[idx].prompt);
            }
        } else if (node->getKind() == NodeKind::ImageSequenceGenerator) {
            auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
            int idx = state.selectedFrameIndex;
            if (idx >= 0 && idx < static_cast<int>(state.frames.size())) {
                initialText = QString::fromStdString(state.frames[idx].prompt);
            }
        } else {
            initialText = QString::fromStdString(node->getContentText());
        }
    } else {
        initialText = QString::fromStdString(node->getContentText());
    }

    s.doc.setup(s.spec, initialText);

    if (clickPosInNode.x() >= 0 && clickPosInNode.y() >= 0) {
        QPointF innerPoint = clickPosInNode - s.spec.innerRect().topLeft() + QPointF(0, s.scrollY);
        int pos = s.doc.hitTest(innerPoint);
        s.cursorPosition = pos;
        s.anchorPosition = pos;
        s.isSelecting = true;
    } else {
        int len = s.doc.toPlainText().length();
        s.cursorPosition = len;
        s.anchorPosition = len;
        s.isSelecting = false;
    }

    s.caretVisible = true;
    m_session = std::move(s);
    m_blinkTimer.start(500);

    node->setTextEditing(true);
    node->markDirty();

    emit editingStarted(nodeId, fieldKey);
    emit redrawNeeded();
    return true;
}

void CanvasTextController::finishEditing(CanvasScene& scene) {
    if (!m_session) return;

    EntityId nid = m_session->nodeId;
    std::string fkey = m_session->fieldKey;

    const auto editedNode=m_session->node.lock();
    flushToNode(scene);
    if(!m_session)return;

    auto entity = scene.getEntity(nid);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (node && node==editedNode) {
        node->setTextEditing(false);
        node->markDirty();
    }

    m_blinkTimer.stop();
    m_session.reset();

    emit editingFinished(nid, fkey);
    emit redrawNeeded();
}

void CanvasTextController::cancelEditing() {
    if (!m_session) return;
    EntityId nid = m_session->nodeId;
    std::string fkey = m_session->fieldKey;
    if(auto node=m_session->node.lock())node->setTextEditing(false);
    m_blinkTimer.stop();
    m_session.reset();
    emit editingFinished(nid, fkey);
    emit redrawNeeded();
}

void CanvasTextController::flushToNode(CanvasScene& scene) {
    if (!m_session) return;

    auto entity = scene.getEntity(m_session->nodeId);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (m_session->sceneLifetime.expired() || !node || node!=m_session->node.lock()) {cancelEditing();return;}
    if(m_session->spec.readOnly)return;

    QString currentText = m_session->doc.toPlainText();
    if (m_session->fieldKey == "instructions") {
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
        if (state.characters.empty()) state.characters.push_back(currentText.toStdString());
        else state.characters[0] = currentText.toStdString();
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

void CanvasTextController::refreshFieldLayout(CanvasScene& scene) {
    if(!m_session)return;
    auto node=m_session->node.lock();
    if(!node || m_session->sceneLifetime.expired() || scene.getEntity(m_session->nodeId)!=node){cancelEditing();return;}
    auto spec=NodeLayout::findTextField(*node,m_session->fieldKey);
    if(!spec){finishEditing(scene);return;}
    m_session->spec=*spec;m_session->doc.setDocumentWidth(float(spec->innerRect().width()));ensureCursorVisible();
}

void CanvasTextController::onBlinkTimeout() {
    if (m_session) {
        m_session->caretVisible = !m_session->caretVisible;
        emit redrawNeeded();
    }
}

void CanvasTextController::ensureCursorVisible() {
    if (!m_session) return;
    QRectF cr = m_session->doc.cursorRect(m_session->cursorPosition);
    float viewH = static_cast<float>(m_session->spec.innerRect().height());
    if (cr.bottom() > m_session->scrollY + viewH) {
        m_session->scrollY = static_cast<float>(cr.bottom() - viewH + 4.0);
    } else if (cr.top() < m_session->scrollY) {
        m_session->scrollY = std::max(0.0f, static_cast<float>(cr.top() - 4.0));
    }
}

void CanvasTextController::applyTextModification(
    CanvasScene& scene,
    const std::function<void(QTextCursor&)>& editAction
) {
    if (!m_session || m_session->spec.readOnly) return;
    if(m_session->sceneLifetime.expired() || scene.getEntity(m_session->nodeId)!=m_session->node.lock()){cancelEditing();return;}

    QTextDocument* doc = m_session->doc.getDocument();
    if (!doc) return;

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

bool CanvasTextController::handleMousePress(
    CanvasScene& scene,
    EntityId clickedNodeId,
    const QPointF& nodeLocalPos,
    Qt::MouseButton button,
    Qt::KeyboardModifiers modifiers
) {
    if (button != Qt::LeftButton) return false;

    auto entity = scene.getEntity(clickedNodeId);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (!node) {
        if (m_session) finishEditing(scene);
        return false;
    }

    auto hitField = NodeLayout::hitTestTextField(*node, nodeLocalPos);
    if (!hitField) {
        if (m_session) finishEditing(scene);
        return false;
    }

    // Click inside a field
    if (!m_session || m_session->nodeId != clickedNodeId || m_session->fieldKey != hitField->fieldKey) {
        startEditing(scene, clickedNodeId, hitField->fieldKey, nodeLocalPos);
        m_session->isSelecting = true;
        return true;
    }

    // Already editing this field -> move cursor and setup selection
    QPointF innerPoint = nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(0, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    if (modifiers & Qt::ShiftModifier) {
        m_session->cursorPosition = pos;
    } else {
        m_session->cursorPosition = pos;
        m_session->anchorPosition = pos;
    }

    m_session->isSelecting = true;
    m_session->caretVisible = true;
    m_blinkTimer.start(500);
    ensureCursorVisible();
    emit redrawNeeded();
    return true;
}

bool CanvasTextController::handleMouseMove(const QPointF& nodeLocalPos, Qt::MouseButtons buttons) {
    if (!m_session || !m_session->isSelecting || !(buttons & Qt::LeftButton)) return false;

    QPointF innerPoint = nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(0, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    if (pos != m_session->cursorPosition) {
        m_session->cursorPosition = pos;
        m_session->caretVisible = true;
        ensureCursorVisible();
        emit redrawNeeded();
    }
    return true;
}

bool CanvasTextController::handleMouseRelease(const QPointF& /*nodeLocalPos*/, Qt::MouseButton button) {
    if (m_session && button == Qt::LeftButton && m_session->isSelecting) {
        m_session->isSelecting = false;
        return true;
    }
    return false;
}

bool CanvasTextController::handleMouseDoubleClick(const QPointF& nodeLocalPos) {
    if (!m_session) return false;

    QPointF innerPoint = nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(0, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    QTextDocument* doc = m_session->doc.getDocument();
    if (!doc) return false;

    QTextCursor cur(doc);
    cur.setPosition(pos);
    cur.select(QTextCursor::WordUnderCursor);

    m_session->anchorPosition = cur.anchor();
    m_session->cursorPosition = cur.position();
    m_session->caretVisible = true;
    emit redrawNeeded();
    return true;
}

bool CanvasTextController::handleMouseTripleClick(const QPointF& nodeLocalPos) {
    if (!m_session) return false;

    QPointF innerPoint = nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(0, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    QTextDocument* doc = m_session->doc.getDocument();
    if (!doc) return false;

    QTextCursor cur(doc);
    cur.setPosition(pos);
    cur.select(QTextCursor::BlockUnderCursor);

    m_session->anchorPosition = cur.anchor();
    m_session->cursorPosition = cur.position();
    m_session->caretVisible = true;
    emit redrawNeeded();
    return true;
}

bool CanvasTextController::handleWheel(EntityId nodeId, const QPointF& nodeLocalPos, float deltaY) {
    if (!m_session || m_session->nodeId != nodeId) return false;

    if (m_session->spec.bounds.contains(nodeLocalPos)) {
        float maxScroll = std::max(0.0f, m_session->doc.documentHeight() - static_cast<float>(m_session->spec.innerRect().height()));
        float newScroll = std::clamp(m_session->scrollY - (deltaY * 0.5f), 0.0f, maxScroll);
        if (std::abs(newScroll - m_session->scrollY) > 0.5f) {
            m_session->scrollY = newScroll;
            emit redrawNeeded();
            return true;
        }
    }
    return false;
}

bool CanvasTextController::handleKeyPress(CanvasScene& scene, QKeyEvent* event) {
    if (!m_session) return false;
    if(m_session->sceneLifetime.expired() || scene.getEntity(m_session->nodeId)!=m_session->node.lock()){cancelEditing();return true;}

    int key = event->key();
    Qt::KeyboardModifiers mods = event->modifiers();

    // 1. Select All (Ctrl+A)
    if (key == Qt::Key_A && (mods & Qt::ControlModifier)) {
        selectAll();
        return true;
    }

    // 2. Copy (Ctrl+C)
    if (key == Qt::Key_C && (mods & Qt::ControlModifier)) {
        copySelection();
        return true;
    }

    // 3. Cut (Ctrl+X)
    if (key == Qt::Key_X && (mods & Qt::ControlModifier)) {
        cutSelection(scene);
        return true;
    }

    // 4. Paste (Ctrl+V)
    if (key == Qt::Key_V && (mods & Qt::ControlModifier)) {
        pasteFromClipboard(scene);
        return true;
    }

    // 5. Undo (Ctrl+Z)
    if (key == Qt::Key_Z && (mods & Qt::ControlModifier) && !(mods & Qt::ShiftModifier)) {
        if (!m_session->spec.readOnly && m_session->doc.getDocument()) {
            m_session->doc.getDocument()->undo();
            int len = m_session->doc.toPlainText().length();
            m_session->cursorPosition = std::min(m_session->cursorPosition, len);
            m_session->anchorPosition = m_session->cursorPosition;
            flushToNode(scene);
            emit redrawNeeded();
        }
        return true;
    }

    // 6. Redo (Ctrl+Y or Ctrl+Shift+Z)
    if ((key == Qt::Key_Y && (mods & Qt::ControlModifier)) || (key == Qt::Key_Z && (mods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier))) {
        if (!m_session->spec.readOnly && m_session->doc.getDocument()) {
            m_session->doc.getDocument()->redo();
            int len = m_session->doc.toPlainText().length();
            m_session->cursorPosition = std::min(m_session->cursorPosition, len);
            m_session->anchorPosition = m_session->cursorPosition;
            flushToNode(scene);
            emit redrawNeeded();
        }
        return true;
    }

    // 7. Escape -> Finish editing
    if (key == Qt::Key_Escape) {
        finishEditing(scene);
        return true;
    }

    // 8. Backspace
    if (key == Qt::Key_Backspace) {
        applyTextModification(scene, [&](QTextCursor& cur) {
            if (m_session->cursorPosition != m_session->anchorPosition) {
                cur.removeSelectedText();
            } else {
                cur.deletePreviousChar();
            }
        });
        return true;
    }

    // 9. Delete
    if (key == Qt::Key_Delete) {
        applyTextModification(scene, [&](QTextCursor& cur) {
            if (m_session->cursorPosition != m_session->anchorPosition) {
                cur.removeSelectedText();
            } else {
                cur.deleteChar();
            }
        });
        return true;
    }

    // 10. Enter / Return
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (m_session->fieldKey == "chat_input" && !(mods & Qt::ShiftModifier)) {
            EntityId nid = m_session->nodeId;
            std::string fkey = m_session->fieldKey;
            finishEditing(scene);
            emit submitRequested(nid, fkey);
            return true;
        }
        if (m_session->spec.multiline && !(mods & Qt::ControlModifier)) {
            applyTextModification(scene, [](QTextCursor& cur) {
                cur.insertText("\n");
            });
        } else {
            finishEditing(scene);
        }
        return true;
    }

    // 11. Tab
    if (key == Qt::Key_Tab) {
        if (m_session->spec.multiline) {
            applyTextModification(scene, [](QTextCursor& cur) {
                cur.insertText("    ");
            });
            return true;
        } else {
            finishEditing(scene);
            return true;
        }
    }

    // 12. Arrow Navigation (Left, Right, Up, Down, Home, End)
    QTextDocument* doc = m_session->doc.getDocument();
    if (doc) {
        QTextCursor cur(doc);
        cur.setPosition(m_session->cursorPosition);
        QTextCursor::MoveMode mode = (mods & Qt::ShiftModifier) ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;

        bool handled = false;
        if (key == Qt::Key_Left) {
            if (mods & Qt::ControlModifier) cur.movePosition(QTextCursor::PreviousWord, mode);
            else cur.movePosition(QTextCursor::Left, mode);
            handled = true;
        } else if (key == Qt::Key_Right) {
            if (mods & Qt::ControlModifier) cur.movePosition(QTextCursor::NextWord, mode);
            else cur.movePosition(QTextCursor::Right, mode);
            handled = true;
        } else if (key == Qt::Key_Up) {
            cur.movePosition(QTextCursor::Up, mode);
            handled = true;
        } else if (key == Qt::Key_Down) {
            cur.movePosition(QTextCursor::Down, mode);
            handled = true;
        } else if (key == Qt::Key_Home) {
            if (mods & Qt::ControlModifier) cur.movePosition(QTextCursor::Start, mode);
            else cur.movePosition(QTextCursor::StartOfLine, mode);
            handled = true;
        } else if (key == Qt::Key_End) {
            if (mods & Qt::ControlModifier) cur.movePosition(QTextCursor::End, mode);
            else cur.movePosition(QTextCursor::EndOfLine, mode);
            handled = true;
        }

        if (handled) {
            m_session->cursorPosition = cur.position();
            if (!(mods & Qt::ShiftModifier)) {
                m_session->anchorPosition = cur.position();
            }
            m_session->caretVisible = true;
            m_blinkTimer.start(500);
            ensureCursorVisible();
            emit redrawNeeded();
            return true;
        }
    }

    // 13. Printable Text input
    QString txt = event->text();
    if (!(mods & (Qt::ControlModifier | Qt::AltModifier)) && !txt.isEmpty() && txt.at(0).isPrint()) {
        applyTextModification(scene, [&txt](QTextCursor& cur) {
            cur.insertText(txt);
        });
        return true;
    }

    return true; // Editing owns keyboard focus; shortcuts must not reach the canvas.
}

bool CanvasTextController::handleInputMethod(CanvasScene& scene, QInputMethodEvent* event) {
    if (!m_session) return false;

    if(m_session->spec.readOnly)return true;
    const auto commit=event->commitString();
    if(!commit.isEmpty() || event->replacementLength()>0) {
        const int cursor=m_session->cursorPosition;
        const int start=std::clamp(cursor+event->replacementStart(),0,int(m_session->doc.toPlainText().size()));
        const int end=std::clamp(start+event->replacementLength(),0,int(m_session->doc.toPlainText().size()));
        applyTextModification(scene,[&](QTextCursor& cur){
            if(event->replacementStart()!=0 || event->replacementLength()>0){cur.setPosition(start);cur.setPosition(end,QTextCursor::KeepAnchor);}
            cur.insertText(commit);
        });
        if(!m_session)return true;
    }
    m_session->preeditText=event->preeditString();
    emit redrawNeeded();
    return true;
}

void CanvasTextController::copySelection() const {
    if (!m_session) return;
    int p1 = std::min(m_session->cursorPosition, m_session->anchorPosition);
    int p2 = std::max(m_session->cursorPosition, m_session->anchorPosition);
    QString full = m_session->doc.toPlainText();
    if (p1 == p2) {
        if (!full.isEmpty()) {
            QApplication::clipboard()->setText(full);
        }
        return;
    }

    QString sel = full.mid(p1, p2 - p1);
    QApplication::clipboard()->setText(sel);
}

void CanvasTextController::cutSelection(CanvasScene& scene) {
    if (!m_session) return;
    copySelection();
    applyTextModification(scene, [](QTextCursor& cur) {
        cur.removeSelectedText();
    });
}

void CanvasTextController::pasteFromClipboard(CanvasScene& scene) {
    if (!m_session) return;
    QString txt = QApplication::clipboard()->text();
    if (txt.isEmpty()) return;

    applyTextModification(scene, [&txt](QTextCursor& cur) {
        cur.insertText(txt);
    });
}

void CanvasTextController::selectAll() {
    if (!m_session) return;
    m_session->anchorPosition = 0;
    m_session->cursorPosition = m_session->doc.toPlainText().length();
    m_session->caretVisible = true;
    emit redrawNeeded();
}

} // namespace Canvas
