#include "CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"
#include <QApplication>
#include <QClipboard>
#include <QTextBlock>
#include <algorithm>

namespace Canvas {

bool CanvasTextController::handleMousePress(CanvasScene &scene, EntityId clickedNodeId,
                                            const QPointF &nodeLocalPos, Qt::MouseButton button,
                                            Qt::KeyboardModifiers modifiers) {
    if (button != Qt::LeftButton)
        return false;

    auto entity = scene.getEntity(clickedNodeId);
    auto node = std::dynamic_pointer_cast<NodeEntity>(entity);
    if (!node) {
        if (m_session)
            finishEditing(scene);
        return false;
    }

    auto hitField = NodeLayout::hitTestTextField(*node, nodeLocalPos);
    if (!hitField) {
        if (m_session)
            finishEditing(scene);
        return false;
    }

    // Click inside a field
    if (!m_session || m_session->nodeId != clickedNodeId || m_session->fieldKey != hitField->fieldKey) {
        startEditing(scene, clickedNodeId, hitField->fieldKey, nodeLocalPos);
        m_session->isSelecting = true;
        return true;
    }

    // Already editing this field -> move cursor and setup selection
    m_session->selectionUnit=0;
    QPointF innerPoint =
        nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(m_session->scrollX, m_session->scrollY);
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

bool CanvasTextController::handleMouseMove(const QPointF &nodeLocalPos, Qt::MouseButtons buttons) {
    if (!m_session || !m_session->isSelecting || !(buttons & Qt::LeftButton))
        return false;

    QPointF innerPoint =
        nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(m_session->scrollX, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    int anchor=m_session->anchorPosition;
    if(m_session->selectionUnit) {
        QTextCursor cursor(m_session->doc.getDocument());cursor.setPosition(pos);
        cursor.select(m_session->selectionUnit==1?QTextCursor::WordUnderCursor:QTextCursor::BlockUnderCursor);
        if(pos<m_session->selectionStart){anchor=m_session->selectionEnd;pos=cursor.selectionStart();}
        else {anchor=m_session->selectionStart;pos=std::max(m_session->selectionEnd,cursor.selectionEnd());}
    }
    if (pos != m_session->cursorPosition || anchor!=m_session->anchorPosition) {
        m_session->cursorPosition = pos;m_session->anchorPosition=anchor;
        m_session->caretVisible = true;
        ensureCursorVisible();
        emit redrawNeeded();
    }
    return true;
}

bool CanvasTextController::handleMouseRelease(const QPointF & /*nodeLocalPos*/, Qt::MouseButton button) {
    if (m_session && button == Qt::LeftButton && m_session->isSelecting) {
        m_session->isSelecting = false;
        return true;
    }
    return false;
}

bool CanvasTextController::handleMouseDoubleClick(const QPointF &nodeLocalPos) {
    if (!m_session)
        return false;

    QPointF innerPoint =
        nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(m_session->scrollX, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    QTextDocument *doc = m_session->doc.getDocument();
    if (!doc)
        return false;

    QTextCursor cur(doc);
    cur.setPosition(pos);
    cur.select(QTextCursor::WordUnderCursor);
    m_session->selectionUnit=1;
    m_session->selectionStart=cur.selectionStart();m_session->selectionEnd=cur.selectionEnd();
    m_session->isSelecting=true;

    m_session->anchorPosition = cur.anchor();
    m_session->cursorPosition = cur.position();
    m_session->caretVisible = true;
    emit redrawNeeded();
    return true;
}

bool CanvasTextController::handleMouseTripleClick(const QPointF &nodeLocalPos) {
    if (!m_session)
        return false;

    QPointF innerPoint =
        nodeLocalPos - m_session->spec.innerRect().topLeft() + QPointF(m_session->scrollX, m_session->scrollY);
    int pos = m_session->doc.hitTest(innerPoint);

    QTextDocument *doc = m_session->doc.getDocument();
    if (!doc)
        return false;

    QTextCursor cur(doc);
    cur.setPosition(pos);
    cur.select(QTextCursor::BlockUnderCursor);
    m_session->selectionUnit=2;
    m_session->selectionStart=cur.selectionStart();m_session->selectionEnd=cur.selectionEnd();
    m_session->isSelecting=true;

    m_session->anchorPosition = cur.anchor();
    m_session->cursorPosition = cur.position();
    m_session->caretVisible = true;
    emit redrawNeeded();
    return true;
}

void CanvasTextController::scrollField(NodeEntity& node,const NodeTextFieldSpec& spec,QPointF delta) {
    const bool active=isFieldActive(node.getId(),spec.fieldKey);
    CanvasTextDocument inactive;
    if(!active)inactive.setup(spec,fieldText(node,spec.fieldKey));
    auto& doc=active?m_session->doc:inactive;
    if(active){m_session->spec=spec;doc.updateLayout(spec);}
    const float maxX=std::max(0.f,doc.documentWidth()-float(spec.innerRect().width()));
    const float maxY=std::max(0.f,doc.documentHeight()-float(spec.innerRect().height()));
    if(maxY==0 && delta.x()==0 && maxX>0){delta.setX(delta.y());delta.setY(0);}
    const auto keyX="text_scroll_x_"+spec.fieldKey,keyY="text_scroll_y_"+spec.fieldKey;
    const float x=active?m_session->scrollX:QString::fromStdString(node.getProperty(keyX,"0")).toFloat();
    const float y=active?m_session->scrollY:QString::fromStdString(node.getProperty(keyY,"0")).toFloat();
    const float nextX=std::clamp(x-float(delta.x()),0.f,maxX),nextY=std::clamp(y-float(delta.y()),0.f,maxY);
    if(active){m_session->scrollX=nextX;m_session->scrollY=nextY;}
    node.setProperty(keyX,std::to_string(nextX));node.setProperty(keyY,std::to_string(nextY));
    node.markDirty();emit redrawNeeded();
}

bool CanvasTextController::handleWheel(EntityId nodeId, const QPointF &nodeLocalPos, float deltaY) {
    if (!m_session || m_session->nodeId != nodeId)
        return false;

    if (m_session->spec.bounds.contains(nodeLocalPos)) {
        float maxScroll = std::max(0.0f, m_session->doc.documentHeight() -
                                             static_cast<float>(m_session->spec.innerRect().height()));
        float newScroll = std::clamp(m_session->scrollY - (deltaY * 0.5f), 0.0f, maxScroll);
        if (std::abs(newScroll - m_session->scrollY) > 0.5f) {
            m_session->scrollY = newScroll;
            emit redrawNeeded();
            return true;
        }
    }
    return false;
}

} // namespace Canvas
