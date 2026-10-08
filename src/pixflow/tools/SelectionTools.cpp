#include "SelectionTools.h"
#include "../document/Document.h"
#include "../selection/SelectionOps.h"
#include "../layers/BitmapLayer.h"
#include <algorithm>
#include <cmath>

namespace QuickCanvas {

static SelectionMode getSelectionModeFromModifiers(Qt::KeyboardModifiers modifiers) {
    if ((modifiers & Qt::ShiftModifier) && (modifiers & Qt::AltModifier)) {
        return SelectionMode::Intersect;
    }
    if (modifiers & Qt::ShiftModifier) {
        return SelectionMode::Add;
    }
    if (modifiers & Qt::AltModifier) {
        return SelectionMode::Subtract;
    }
    return SelectionMode::New;
}

// ============================================================================
// SelectionToolBase
// ============================================================================
bool SelectionToolBase::handleSelectionPress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return false;

    m_pressDocPos = docPos;
    m_hasMoved = false;

    bool insideSelection = !doc->getSelectionMask().isEmpty() && doc->getSelectionMask().contains(docPos);

    // If user has modifier keys for add/subtract/intersect (Shift / Alt without Ctrl), force selection creation
    bool isCombineMode = (event->modifiers() & Qt::ShiftModifier) && !(event->modifiers() & Qt::ControlModifier);

    if (insideSelection && !isCombineMode) {
        if ((event->modifiers() & Qt::ControlModifier) && (event->modifiers() & Qt::AltModifier)) {
            // Ctrl + Alt: Copy content & move together with selection
            m_dragAction = SelectionDragAction::CopyingContent;
            m_floatingLayer = SelectionOps::extractToLayer(*doc);
            m_initialLayerPos = m_floatingLayer ? m_floatingLayer->getPosition() : QPointF();
            m_initialMask = doc->getSelectionMask();
        } else if (event->modifiers() & Qt::ControlModifier) {
            // Ctrl: Cut content & move together with selection
            m_dragAction = SelectionDragAction::MovingContent;
            m_floatingLayer = SelectionOps::cutToLayer(*doc);
            m_initialLayerPos = m_floatingLayer ? m_floatingLayer->getPosition() : QPointF();
            m_initialMask = doc->getSelectionMask();
        } else {
            // Normal Click & Drag inside selection: Move Selection Boundary ONLY
            m_dragAction = SelectionDragAction::MovingBoundary;
            m_initialMask = doc->getSelectionMask();
        }
        return true;
    } else {
        m_dragAction = SelectionDragAction::Creating;
        m_startPos = docPos;
        m_currentPos = docPos;
        return false;
    }
}

bool SelectionToolBase::handleSelectionMove(Document* doc, const QPointF& docPos, QMouseEvent* /*event*/) {
    if (!doc || m_dragAction == SelectionDragAction::None) return false;

    QPointF delta = docPos - m_pressDocPos;
    if (std::hypot(delta.x(), delta.y()) > 2.0) {
        m_hasMoved = true;
    }

    if (m_dragAction == SelectionDragAction::MovingBoundary) {
        int dx = static_cast<int>(std::round(delta.x()));
        int dy = static_cast<int>(std::round(delta.y()));
        doc->getSelectionMask() = m_initialMask.translated(dx, dy);
        emit doc->contentChanged();
        return true;
    } else if (m_dragAction == SelectionDragAction::MovingContent ||
               m_dragAction == SelectionDragAction::CopyingContent) {
        if (m_floatingLayer) {
            m_floatingLayer->setPosition(m_initialLayerPos + delta);
        }
        int dx = static_cast<int>(std::round(delta.x()));
        int dy = static_cast<int>(std::round(delta.y()));
        doc->getSelectionMask() = m_initialMask.translated(dx, dy);
        emit doc->contentChanged();
        return true;
    }

    return false;
}

bool SelectionToolBase::handleSelectionRelease(Document* doc, const QPointF& /*docPos*/, QMouseEvent* event) {
    if (!doc) return false;

    if (m_dragAction == SelectionDragAction::Creating) {
        // If user clicked outside without dragging and without modifiers -> Clear selection!
        if (!m_hasMoved && !doc->getSelectionMask().isEmpty() &&
            !(event->modifiers() & (Qt::ShiftModifier | Qt::AltModifier | Qt::ControlModifier))) {
            doc->getSelectionMask().clear();
            emit doc->contentChanged();
            m_dragAction = SelectionDragAction::None;
            return true;
        }
    }

    m_dragAction = SelectionDragAction::None;
    m_floatingLayer.reset();
    return false;
}

// ============================================================================
// Rectangular Selection
// ============================================================================
void RectangularSelectTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    handleSelectionPress(doc, docPos, event);
}

void RectangularSelectTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!handleSelectionMove(doc, docPos, event)) {
        if (m_dragAction == SelectionDragAction::Creating) {
            m_currentPos = docPos;
            emit doc->contentChanged();
        }
    }
}

void RectangularSelectTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (handleSelectionRelease(doc, docPos, event)) {
        return;
    }

    if (m_hasMoved) {
        m_currentPos = docPos;
        QRect rect = QRectF(m_startPos, m_currentPos).normalized().toRect();
        if (rect.width() > 1 && rect.height() > 1) {
            SelectionMode mode = getSelectionModeFromModifiers(event->modifiers());
            doc->getSelectionMask().selectRect(rect, mode);
            emit doc->contentChanged();
        }
    }
}

void RectangularSelectTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    if (m_dragAction != SelectionDragAction::Creating || !m_hasMoved) return;

    QRectF rect = QRectF(m_startPos, m_currentPos).normalized();
    painter.save();
    painter.setPen(QPen(QColor(56, 189, 248), 1.0 / zoom, Qt::DashLine));
    painter.setBrush(QColor(56, 189, 248, 40));
    painter.drawRect(rect);
    painter.restore();
}

// ============================================================================
// Elliptical Selection
// ============================================================================
void EllipticalSelectTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    handleSelectionPress(doc, docPos, event);
}

void EllipticalSelectTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!handleSelectionMove(doc, docPos, event)) {
        if (m_dragAction == SelectionDragAction::Creating) {
            m_currentPos = docPos;
            emit doc->contentChanged();
        }
    }
}

void EllipticalSelectTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (handleSelectionRelease(doc, docPos, event)) {
        return;
    }

    if (m_hasMoved) {
        m_currentPos = docPos;
        QRect rect = QRectF(m_startPos, m_currentPos).normalized().toRect();
        if (rect.width() > 1 && rect.height() > 1) {
            SelectionMode mode = getSelectionModeFromModifiers(event->modifiers());
            doc->getSelectionMask().selectEllipse(rect, mode);
            emit doc->contentChanged();
        }
    }
}

void EllipticalSelectTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    if (m_dragAction != SelectionDragAction::Creating || !m_hasMoved) return;

    QRectF rect = QRectF(m_startPos, m_currentPos).normalized();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(56, 189, 248), 1.0 / zoom, Qt::DashLine));
    painter.setBrush(QColor(56, 189, 248, 40));
    painter.drawEllipse(rect);
    painter.restore();
}

// ============================================================================
// Lasso Tool
// ============================================================================
void LassoTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!handleSelectionPress(doc, docPos, event)) {
        m_polygon.clear();
        m_polygon << docPos;
    }
}

void LassoTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!handleSelectionMove(doc, docPos, event)) {
        if (m_dragAction == SelectionDragAction::Creating) {
            m_polygon << docPos;
            emit doc->contentChanged();
        }
    }
}

void LassoTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (handleSelectionRelease(doc, docPos, event)) {
        m_polygon.clear();
        return;
    }

    if (m_hasMoved && m_polygon.size() > 2) {
        SelectionMode mode = getSelectionModeFromModifiers(event->modifiers());
        doc->getSelectionMask().selectPolygon(m_polygon.toPolygon(), mode);
        emit doc->contentChanged();
    }
    m_polygon.clear();
}

void LassoTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    if (m_dragAction != SelectionDragAction::Creating || m_polygon.size() < 2) return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(56, 189, 248), 1.0 / zoom, Qt::DashLine));
    painter.setBrush(QColor(56, 189, 248, 40));
    painter.drawPolygon(m_polygon);
    painter.restore();
}

// ============================================================================
// Polygonal Lasso Tool
// ============================================================================
void PolygonalLassoTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    if (!m_isActive) {
        if (!handleSelectionPress(doc, docPos, event)) {
            m_isActive = true;
            m_points.clear();
            m_points << docPos;
            m_currentHoverPos = docPos;
        }
    } else {
        m_points << docPos;
        m_currentHoverPos = docPos;
        emit doc->contentChanged();
    }
}

void PolygonalLassoTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!handleSelectionMove(doc, docPos, event)) {
        if (m_isActive) {
            m_currentHoverPos = docPos;
            emit doc->contentChanged();
        }
    }
}

void PolygonalLassoTool::mouseDoubleClick(Document* doc, const QPointF& docPos, QMouseEvent* /*event*/) {
    Q_UNUSED(docPos);
    if (!doc || !m_isActive) return;
    finishPolygon(doc);
}

void PolygonalLassoTool::keyPress(Document* doc, QKeyEvent* event) {
    if (!doc || !m_isActive) return;
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        finishPolygon(doc);
    } else if (event->key() == Qt::Key_Escape) {
        m_isActive = false;
        m_points.clear();
        emit doc->contentChanged();
    }
}

void PolygonalLassoTool::finishPolygon(Document* doc) {
    if (m_points.size() > 2) {
        doc->getSelectionMask().selectPolygon(m_points.toPolygon(), SelectionMode::New);
        emit doc->contentChanged();
    }
    m_isActive = false;
    m_points.clear();
}

void PolygonalLassoTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    if (!m_isActive || m_points.isEmpty()) return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(56, 189, 248), 1.0 / zoom, Qt::SolidLine));

    for (int i = 0; i < m_points.size() - 1; ++i) {
        painter.drawLine(m_points[i], m_points[i + 1]);
    }
    painter.setPen(QPen(QColor(56, 189, 248), 1.0 / zoom, Qt::DashLine));
    painter.drawLine(m_points.last(), m_currentHoverPos);

    painter.restore();
}

} // namespace QuickCanvas
