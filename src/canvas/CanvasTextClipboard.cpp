#include "CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QApplication>
#include <QClipboard>
#include <QTextBlock>
#include <algorithm>

namespace Canvas {

void CanvasTextController::copySelection() const {
    if (!m_session)
        return;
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

void CanvasTextController::cutSelection(CanvasScene &scene) {
    if (!m_session)
        return;
    copySelection();
    applyTextModification(scene, [](QTextCursor &cur) { cur.removeSelectedText(); });
}

void CanvasTextController::pasteFromClipboard(CanvasScene &scene) {
    if (!m_session)
        return;
    QString txt = QApplication::clipboard()->text();
    if (txt.isEmpty())
        return;

    applyTextModification(scene, [&txt](QTextCursor &cur) { cur.insertText(txt); });
}

void CanvasTextController::selectAll() {
    if (!m_session)
        return;
    m_session->anchorPosition = 0;
    m_session->cursorPosition = m_session->doc.toPlainText().length();
    m_session->caretVisible = true;
    emit redrawNeeded();
}

} // namespace Canvas
