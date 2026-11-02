#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

bool CanvasWidget::handleControlKeys(QKeyEvent *event, int key, const Canvas::Point2D &cursorWorld) {
    // D duplicates the selected node (with several selected D aligns them, see handleSelectionKeys).
    if (key == Qt::Key_D && event->modifiers() == Qt::NoModifier && !isPhysicalModifierDown(VK_CONTROL) &&
        m_scene.getSelectedCount() >= 1) {
        duplicateSelectedNodes();
        return true;
    }
    // Ctrl + Left / Right docks the selected node into the left / right half.
    if ((key == Qt::Key_Left || key == Qt::Key_Right) && event->modifiers() == Qt::ControlModifier) {
        dockSelectedNodes(key == Qt::Key_Left ? Canvas::DockSlot::Left : Canvas::DockSlot::Right);
        return true;
    }

    // 6. Ctrl + Shift + Key Shortcuts (Character studio nodes)
    if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) ==
            (Qt::ControlModifier | Qt::ShiftModifier) ||
        (isPhysicalModifierDown(VK_CONTROL) && isPhysicalModifierDown(VK_SHIFT))) {
        if (key == Qt::Key_C) {
            spawnNode(Canvas::NodeKind::CharacterCard, cursorWorld);
            return true;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::CharacterAnalyzer, cursorWorld);
            return true;
        }
        if (key == Qt::Key_Z) {
            finishNodeGeometryGesture();
            finishConnectionGesture();
            m_commandHistory.redo();
            return true;
        }
    }

    // 7. Ctrl + Key Standard Commands
    if (event->modifiers() & Qt::ControlModifier || isPhysicalModifierDown(VK_CONTROL)) {
        if (key == Qt::Key_F) {
            auto *mw = qobject_cast<App::MainWindow *>(window());
            if (mw) {
                mw->toggleFullScreenMode();
            } else if (window()) {
                if (window()->isFullScreen()) {
                    window()->showNormal();
                } else {
                    window()->showFullScreen();
                }
            }
            return true;
        }
        if (key == Qt::Key_Z) {
            finishNodeGeometryGesture();
            finishConnectionGesture();
            m_commandHistory.undo();
            return true;
        }
        if (key == Qt::Key_Y) {
            finishNodeGeometryGesture();
            finishConnectionGesture();
            m_commandHistory.redo();
            return true;
        }
        if (key == Qt::Key_X) {
            copySelectionToClipboard();
            deleteSelected();
            return true;
        }
        if (key == Qt::Key_C) {
            copySelectionToClipboard();
            return true;
        }
        if (key == Qt::Key_D) {
            duplicateSelected();
            return true;
        }
        if (key == Qt::Key_V) {
            pasteFromClipboard(cursorWorld);
            return true;
        }
        if (key == Qt::Key_A) {
            m_scene.selectAll();
            return true;
        }
        if (key == Qt::Key_B) {
            spawnBenchmarkGrid(500);
            return true;
        }
    }

    return false;
}

} // namespace UI
