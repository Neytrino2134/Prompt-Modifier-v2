#include "ShapeTool.h"
#include "ToolManager.h"
#include "../document/Document.h"
#include "../commands/CanvasCommands.h"

namespace QuickCanvas {

ShapeTool::ShapeTool(ToolManager* toolManager, ShapeType shapeType)
    : m_toolManager(toolManager), m_shapeType(shapeType) {}

ToolType ShapeTool::getType() const {
    switch (m_shapeType) {
        case ShapeType::Rectangle: return ToolType::ShapeRect;
        case ShapeType::Ellipse:   return ToolType::ShapeEllipse;
        case ShapeType::Line:      return ToolType::ShapeLine;
        case ShapeType::Arrow:     return ToolType::ShapeArrow;
    }
    return ToolType::ShapeRect;
}

QString ShapeTool::getName() const {
    switch (m_shapeType) {
        case ShapeType::Rectangle: return "Rectangle";
        case ShapeType::Ellipse:   return "Ellipse";
        case ShapeType::Line:      return "Line";
        case ShapeType::Arrow:     return "Arrow";
    }
    return "Shape";
}

QString ShapeTool::getLocalizedName() const {
    switch (m_shapeType) {
        case ShapeType::Rectangle: return "Прямоугольник";
        case ShapeType::Ellipse:   return "Эллипс";
        case ShapeType::Line:      return "Линия";
        case ShapeType::Arrow:     return "Стрелка";
    }
    return "Фигура";
}

QString ShapeTool::getShortcut() const {
    switch (m_shapeType) {
        case ShapeType::Rectangle: return "U";
        case ShapeType::Ellipse:   return "Shift+U";
        case ShapeType::Arrow:     return "A";
        default:                   return "";
    }
}

void ShapeTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;
    m_isDrawing = true;
    m_startPos = docPos;
    m_currentPos = docPos;
}

void ShapeTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(event);
    if (!doc || !m_isDrawing) return;
    m_currentPos = docPos;
    emit doc->contentChanged();
}

void ShapeTool::mouseRelease(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    Q_UNUSED(docPos);
    if (!doc || !m_isDrawing || event->button() != Qt::LeftButton) return;
    m_isDrawing = false;

    QRectF shapeRect = QRectF(m_startPos, m_currentPos).normalized();
    if (m_shapeType == ShapeType::Line || m_shapeType == ShapeType::Arrow) {
        shapeRect = QRectF(m_startPos, m_currentPos);
    }

    if (shapeRect.width() > 3 || shapeRect.height() > 3 || m_shapeType == ShapeType::Line || m_shapeType == ShapeType::Arrow) {
        auto shapeLayer = std::make_shared<ShapeLayer>(getLocalizedName(), m_shapeType, shapeRect);
        if (m_toolManager) {
            shapeLayer->setStrokeColor(m_toolManager->getForegroundColor());
            shapeLayer->setFillColor(QColor(m_toolManager->getForegroundColor().red(),
                                            m_toolManager->getForegroundColor().green(),
                                            m_toolManager->getForegroundColor().blue(), 40));
            shapeLayer->setStrokeWidth(m_toolManager->getStrokeWidth());
            shapeLayer->setCornerRadius(m_toolManager->getCornerRadius());
        }

        doc->getUndoStack().push(new AddLayerCommand(doc, shapeLayer));
        doc->setModified(true);
        emit doc->contentChanged();
    }
}

void ShapeTool::drawOverlay(const Document* doc, QPainter& painter, double zoom) const {
    Q_UNUSED(doc);
    if (!m_isDrawing) return;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(m_toolManager ? m_toolManager->getForegroundColor() : QColor(0, 120, 215),
             (m_toolManager ? m_toolManager->getStrokeWidth() : 3.0) / zoom);
    painter.setPen(pen);
    painter.setBrush(QColor(0, 120, 215, 30));

    if (m_shapeType == ShapeType::Rectangle) {
        double r = m_toolManager ? m_toolManager->getCornerRadius() : 8.0;
        painter.drawRoundedRect(QRectF(m_startPos, m_currentPos).normalized(), r, r);
    } else if (m_shapeType == ShapeType::Ellipse) {
        painter.drawEllipse(QRectF(m_startPos, m_currentPos).normalized());
    } else if (m_shapeType == ShapeType::Line || m_shapeType == ShapeType::Arrow) {
        painter.drawLine(m_startPos, m_currentPos);
    }

    painter.restore();
}

} // namespace QuickCanvas
