#include "ColorPickerTool.h"
#include "ToolManager.h"
#include "../document/Document.h"

namespace QuickCanvas {

ColorPickerTool::ColorPickerTool(ToolManager* toolManager) : m_toolManager(toolManager) {}

void ColorPickerTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        sampleColor(doc, docPos);
    }
}

void ColorPickerTool::mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton) {
        sampleColor(doc, docPos);
    }
}

void ColorPickerTool::sampleColor(Document* doc, const QPointF& docPos) {
    if (!doc || !m_toolManager) return;

    QPoint pt = docPos.toPoint();
    if (pt.x() < 0 || pt.x() >= doc->getWidth() || pt.y() < 0 || pt.y() >= doc->getHeight()) {
        return;
    }

    QImage composite = doc->renderComposite();
    if (!composite.isNull() && composite.rect().contains(pt)) {
        QColor sampled(composite.pixel(pt));
        m_toolManager->setForegroundColor(sampled);
    }
}

} // namespace QuickCanvas
