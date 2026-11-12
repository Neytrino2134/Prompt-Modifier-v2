#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

bool CanvasWidget::handleSelectionKeys(QKeyEvent *event, int key) {
    // 5. Multi-Selection (>= 2 entities selected) Alignment & Distribution Shortcuts
    if (m_scene.getSelectedCount() >= 2) {
        if (event->modifiers() == Qt::NoModifier) {
            if (key == Qt::Key_F) {
                alignSelectedNodes(NodeAlignMode::Left);
                return true;
            }
            if (key == Qt::Key_E) {
                alignSelectedNodes(NodeAlignMode::CenterHorizontal);
                return true;
            }
            if (key == Qt::Key_R) {
                alignSelectedNodes(NodeAlignMode::Right);
                return true;
            }
            if (key == Qt::Key_T) {
                alignSelectedNodes(NodeAlignMode::Top);
                return true;
            }
            if (key == Qt::Key_D) {
                alignSelectedNodes(NodeAlignMode::CenterVertical);
                return true;
            }
            if (key == Qt::Key_B) {
                alignSelectedNodes(NodeAlignMode::Bottom);
                return true;
            }
            if (key == Qt::Key_P) { // with fewer than 2 selected, P creates a Prompt Processor node
                alignSelectedNodes(NodeAlignMode::Optimize);
                return true;
            }
            if (key == Qt::Key_G) { // with fewer than 2 selected, G creates a Gemini Chat node
                if (!event->isAutoRepeat())
                    groupSelectedNodes();
                return true;
            }
        } else if (event->modifiers() & Qt::ControlModifier || isPhysicalModifierDown(VK_CONTROL)) {
            if (key == Qt::Key_D) {
                alignSelectedNodes(NodeAlignMode::DistributeHorizontally);
                return true;
            }
            if (key == Qt::Key_E) {
                alignSelectedNodes(NodeAlignMode::DistributeVertically);
                return true;
            }
        }
    }

    return false;
}

} // namespace UI
