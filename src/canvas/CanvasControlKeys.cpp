#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"
#include <QTimer>

namespace UI {

bool CanvasWidget::handleControlKeys(QKeyEvent *event, int key, const Canvas::Point2D &cursorWorld) {
    // Alt + A clears the selection.
    if (key == Qt::Key_A && event->modifiers() == Qt::AltModifier) {
        m_scene.clearSelection();
        update();
        return true;
    }
    // D duplicates the selected node (with several selected D aligns them, see handleSelectionKeys).
    if (key == Qt::Key_D && event->modifiers() == Qt::NoModifier && !isPhysicalModifierDown(VK_CONTROL) &&
        m_scene.getSelectedCount() >= 1) {
        duplicateSelectedNodes();
        return true;
    }
    // Ctrl + Up detaches into a mini-app window; Ctrl + Down returns a docked or detached node to the canvas.
    if ((key == Qt::Key_Up || key == Qt::Key_Down) && event->modifiers() == Qt::ControlModifier) {
        std::vector<std::shared_ptr<Canvas::NodeEntity>> nodes;
        if (m_hostScopeId) {
            if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hostScopeId)))
                nodes.push_back(node);
        } else {
            for (const auto &entity : m_scene.getSelectedEntities())
                if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity))
                    nodes.push_back(node);
        }
        const bool detach = key == Qt::Key_Up;
        // Deferred: a mini-app window may be the very widget delivering this key.
        QTimer::singleShot(0, this, [this, nodes, detach] {
            for (const auto &node : nodes) {
                if (detach && !node->isInWindow() && node->getKind() != Canvas::NodeKind::RerouteDot)
                    detachNodeToWindow(node);
                else if (!detach && node->isHosted())
                    returnNodeToCanvas(node);
            }
        });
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
