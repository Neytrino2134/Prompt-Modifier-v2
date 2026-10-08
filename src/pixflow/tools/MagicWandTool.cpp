#include "MagicWandTool.h"
#include "ToolManager.h"
#include "../document/Document.h"
#include "../selection/MagicWand.h"

namespace QuickCanvas {

MagicWandTool::MagicWandTool(ToolManager* toolManager) : m_toolManager(toolManager) {}

void MagicWandTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    QPoint pt = docPos.toPoint();
    if (pt.x() < 0 || pt.x() >= doc->getWidth() || pt.y() < 0 || pt.y() >= doc->getHeight()) {
        return;
    }

    QImage sampleImage;
    if (m_toolManager && m_toolManager->isContiguous()) {
        // Use composite or active layer
        auto activeLayer = doc->getLayerStack().getActiveLayer();
        if (activeLayer) {
            sampleImage = activeLayer->renderToImage();
            pt -= activeLayer->getPosition().toPoint();
        } else {
            sampleImage = doc->renderComposite();
        }
    } else {
        sampleImage = doc->renderComposite();
    }

    if (sampleImage.isNull() || !sampleImage.rect().contains(pt)) {
        return;
    }

    MagicWandOptions opts;
    if (m_toolManager) {
        opts.tolerance = m_toolManager->getTolerance();
        opts.contiguous = m_toolManager->isContiguous();
        opts.antialiasing = m_toolManager->isAntialiasing();
    }

    QImage mask = MagicWand::createSelection(sampleImage, pt, opts);
    if (!mask.isNull()) {
        SelectionMode mode = SelectionMode::New;
        if (event->modifiers() & Qt::ShiftModifier) mode = SelectionMode::Add;
        else if (event->modifiers() & Qt::AltModifier) mode = SelectionMode::Subtract;

        doc->getSelectionMask().combineMask(mask, mode);
        emit doc->contentChanged();
    }
}

} // namespace QuickCanvas
