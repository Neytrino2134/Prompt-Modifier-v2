#include <QScopeGuard>
#include <iostream>
#include "../serialization/SceneSerializer.h"
#include "CanvasWidgetSupport.h"
#include <QTemporaryDir>
#include "services/ImageDrop.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>

namespace UI {

void CanvasWidget::focusOutEvent(QFocusEvent *event) {
    finishNodeGeometryGesture();
    if(!property("connectionMenuActive").toBool())finishConnectionGesture();
    m_isSpacePanning = false;
    m_isPanning = false;
    m_isDollyZooming = false;
    m_isZPressed = false;
    m_isCutting = false;
    if (m_isDrawingArrow || m_isArrowCutting || m_isDrawingTextFrame) {
        m_isDrawingArrow = m_isArrowCutting = m_isDrawingTextFrame = false;
        m_arrowScissors.clear();
        for (const auto &[id, arrow] : m_scene.getAllArrows()) arrow->cutTarget = false;
        refreshArrowOverlay();
    }
    if (m_arrowEndDrag) { // an interrupted end drag puts the arrow back
        auto &arrow = *m_arrowEndDrag->arrow;
        const auto &was = m_arrowEndDrag->before;
        arrow.fromId = was.fromId;
        arrow.toId = was.toId;
        arrow.fromPoint = was.fromPoint;
        arrow.toPoint = was.toPoint;
        m_arrowEndDrag.reset();
        update();
    }
    m_isMarqueeSelecting = false;
    if(!property("connectionMenuActive").toBool())m_isConnecting = false;
    m_isDraggingEntities = false;
    for(const char *key:{"textScrollNode","editorScrollNode","inputScrollNode","mediaSliderNode","inputLowerResizeNode","editorInputPreviewPath"})
        setProperty(key,QVariant());
    m_dragImageCandidateNodeId = 0;
    m_clickCandidateImageBox = false;
    m_clickCandidateNodeId = 0;
    m_activeSmartGuides.clear();
    if (m_hoveredResizeNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
        if (prevNode) {
            prevNode->setResizeGripHovered(false);
        }
        m_hoveredResizeNodeId = 0;
        update();
    }
    if (m_hoveredImageNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
        if (prevNode) {
            prevNode->setImageAreaHovered(false);
            prevNode->setHoveredImageActionBtn(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredImageNodeId = 0;
        m_hoveredImageActionBtn = -1;
        update();
    }
    setActiveTool(m_baseTool);
    QWidget::focusOutEvent(event);
}

void CanvasWidget::leaveEvent(QEvent *event) {
    if (auto previous = m_scene.getEntity(property("appearanceHoverNode").toULongLong()))
        previous->setHovered(false);
    setProperty("appearanceHoverNode", QVariant::fromValue(qulonglong(0)));
    m_dragImageCandidateNodeId = 0;
    m_clickCandidateImageBox = false;
    m_clickCandidateNodeId = 0;
    if (m_hoveredResizeNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
        if (prevNode) {
            prevNode->setResizeGripHovered(false);
        }
        m_hoveredResizeNodeId = 0;
        update();
    }
    if (m_hoveredHeaderNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
        if (prevNode) {
            prevNode->setHoveredHeaderButton(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredHeaderNodeId = 0;
        m_hoveredHeaderButton = -1;
        update();
    }
    if (m_hoveredImageNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
        if (prevNode) {
            prevNode->setImageAreaHovered(false);
            prevNode->setHoveredImageActionBtn(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredImageNodeId = 0;
        m_hoveredImageActionBtn = -1;
        update();
    }
    if (m_hoveredNodeId != 0 || !m_hoveredPortId.empty()) {
        m_hoveredNodeId = 0;
        m_hoveredPortId.clear();
        update();
    }
    StyledTooltip::hideTooltip();
    QWidget::leaveEvent(event);
}

} // namespace UI
