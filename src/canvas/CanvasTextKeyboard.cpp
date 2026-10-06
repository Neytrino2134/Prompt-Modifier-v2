#include "CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QApplication>
#include <QClipboard>
#include <QTextBlock>
#include <algorithm>

namespace Canvas {

bool CanvasTextController::handleKeyPress(CanvasScene &scene, QKeyEvent *event) {
    if (!m_session)
        return false;
    if (m_session->sceneLifetime.expired() || scene.getEntity(m_session->nodeId) != m_session->node.lock()) {
        cancelEditing();
        return true;
    }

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
    if ((key == Qt::Key_Y && (mods & Qt::ControlModifier)) ||
        (key == Qt::Key_Z &&
         (mods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier))) {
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
        applyTextModification(scene, [&](QTextCursor &cur) {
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
        applyTextModification(scene, [&](QTextCursor &cur) {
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
            applyTextModification(scene, [](QTextCursor &cur) { cur.insertText("\n"); });
        } else {
            finishEditing(scene);
        }
        return true;
    }

    // 11. Tab
    if (key == Qt::Key_Tab) {
        if (m_session->spec.multiline) {
            applyTextModification(scene, [](QTextCursor &cur) { cur.insertText("    "); });
            return true;
        } else {
            finishEditing(scene);
            return true;
        }
    }

    // 12. Arrow Navigation (Left, Right, Up, Down, Home, End)
    QTextDocument *doc = m_session->doc.getDocument();
    if (doc) {
        QTextCursor cur(doc);
        cur.setPosition(m_session->cursorPosition);
        QTextCursor::MoveMode mode =
            (mods & Qt::ShiftModifier) ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;

        bool handled = false;
        if (key == Qt::Key_Left) {
            if (mods & Qt::ControlModifier)
                cur.movePosition(QTextCursor::PreviousWord, mode);
            else
                cur.movePosition(QTextCursor::Left, mode);
            handled = true;
        } else if (key == Qt::Key_Right) {
            if (mods & Qt::ControlModifier)
                cur.movePosition(QTextCursor::NextWord, mode);
            else
                cur.movePosition(QTextCursor::Right, mode);
            handled = true;
        } else if (key == Qt::Key_Up) {
            cur.movePosition(QTextCursor::Up, mode);
            handled = true;
        } else if (key == Qt::Key_Down) {
            cur.movePosition(QTextCursor::Down, mode);
            handled = true;
        } else if (key == Qt::Key_Home) {
            if (mods & Qt::ControlModifier)
                cur.movePosition(QTextCursor::Start, mode);
            else
                cur.movePosition(QTextCursor::StartOfLine, mode);
            handled = true;
        } else if (key == Qt::Key_End) {
            if (mods & Qt::ControlModifier)
                cur.movePosition(QTextCursor::End, mode);
            else
                cur.movePosition(QTextCursor::EndOfLine, mode);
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
        applyTextModification(scene, [&txt](QTextCursor &cur) { cur.insertText(txt); });
        return true;
    }

    return true; // Editing owns keyboard focus; shortcuts must not reach the canvas.
}

bool CanvasTextController::handleInputMethod(CanvasScene &scene, QInputMethodEvent *event) {
    if (!m_session)
        return false;

    if (m_session->spec.readOnly)
        return true;
    const auto commit = event->commitString();
    if (!commit.isEmpty() || event->replacementLength() > 0) {
        const int cursor = m_session->cursorPosition;
        const int start =
            std::clamp(cursor + event->replacementStart(), 0, int(m_session->doc.toPlainText().size()));
        const int end =
            std::clamp(start + event->replacementLength(), 0, int(m_session->doc.toPlainText().size()));
        applyTextModification(scene, [&](QTextCursor &cur) {
            if (event->replacementStart() != 0 || event->replacementLength() > 0) {
                cur.setPosition(start);
                cur.setPosition(end, QTextCursor::KeepAnchor);
            }
            cur.insertText(commit);
        });
        if (!m_session)
            return true;
    }
    m_session->preeditText = event->preeditString();
    emit redrawNeeded();
    return true;
}

} // namespace Canvas
