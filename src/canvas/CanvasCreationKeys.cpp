#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

bool CanvasWidget::handleCreationKeys(QKeyEvent *event, int key, const Canvas::Point2D &cursorWorld) {
    // 8. Shift + Key Node Creation and Toggle Shortcuts
    if (event->modifiers() == Qt::ShiftModifier) {
        if (key == Qt::Key_W) {
            setSnapToGrid(!m_snapToGrid);
            emit statusMessageChanged(m_snapToGrid ? "Snap to Grid: ON (20px) (Shift+W)"
                                                   : "Snap to Grid: OFF (Shift+W)");
            return true;
        }
        if (key == Qt::Key_L) {
            setSmartGuidesEnabled(!m_smartGuidesEnabled);
            emit statusMessageChanged(m_smartGuidesEnabled ? "Smart Guides (Magnet): ON (Shift+L)"
                                                           : "Smart Guides (Magnet): OFF (Shift+L)");
            return true;
        }
        if (key == Qt::Key_E) {
            setOrthogonalWires(!m_orthogonalWires);
            emit statusMessageChanged(m_orthogonalWires ? "Wire Style: Orthogonal (Shift+E)"
                                                        : "Wire Style: Spaghetti (Shift+E)");
            return true;
        }
        if (key == Qt::Key_I) {
            spawnNode(Canvas::NodeKind::ImageEditor, cursorWorld);
            return true;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::ImageAnalyzer, cursorWorld);
            return true;
        }
        if (key == Qt::Key_C) {
            spawnNode(Canvas::NodeKind::CharacterGenerator, cursorWorld);
            return true;
        }
        if (key == Qt::Key_R) {
            spawnNode(Canvas::NodeKind::DataReader, cursorWorld);
            return true;
        }
        if (key == Qt::Key_V) {
            spawnNode(Canvas::NodeKind::ScriptViewer, cursorWorld);
            return true;
        }
        if (key == Qt::Key_Q) {
            spawnNode(Canvas::NodeKind::PromptSequenceEditor, cursorWorld);
            return true;
        }
        if (key == Qt::Key_T) {
            spawnNode(Canvas::NodeKind::ThreeDGenerator, cursorWorld);
            return true;
        }
        if (key == Qt::Key_P) {
            spawnNode(Canvas::NodeKind::VideoPromptProcessor, cursorWorld);
            return true;
        }
        if (key == Qt::Key_O) {
            spawnNode(Canvas::NodeKind::VideoOutput, cursorWorld);
            return true;
        }
    }

    // 9. Single Key Actions & Tool Selection (when no modifiers pressed)
    if (event->modifiers() == Qt::NoModifier) {
        // Frame View
        if (key == Qt::Key_F) {
            frameSelectionOrAll();
            return true;
        }

        // Tools (Sets base tool)
        if (key == Qt::Key_V) {
            m_baseTool = CanvasTool::Edit;
            setActiveTool(CanvasTool::Edit);
            return true;
        }
        if (key == Qt::Key_C) {
            m_baseTool = CanvasTool::Cutter;
            setActiveTool(CanvasTool::Cutter);
            return true;
        }
        if (key == Qt::Key_S) {
            m_baseTool = CanvasTool::Selection;
            setActiveTool(CanvasTool::Selection);
            return true;
        }
        if (key == Qt::Key_R) {
            m_baseTool = CanvasTool::Reroute;
            setActiveTool(CanvasTool::Reroute);
            return true;
        }
        if (key == Qt::Key_Z) {
            m_isZPressed = true;
            setActiveTool(CanvasTool::DollyZoom);
            setCursor(Qt::SizeHorCursor);
            return true;
        }

        // Direct Node Creation Single Keys (Russian and English keyboard layout independent!)
        if (key == Qt::Key_T) {
            spawnNode(Canvas::NodeKind::TextInput, cursorWorld);
            return true;
        }
        if (key == Qt::Key_W) {
            spawnNode(Canvas::NodeKind::ImageViewer, cursorWorld);
            return true;
        }
        if (key == Qt::Key_I) {
            spawnNode(Canvas::NodeKind::ImageInput, cursorWorld);
            return true;
        }
        if (key == Qt::Key_P) {
            spawnNode(Canvas::NodeKind::PromptProcessor, cursorWorld);
            return true;
        }
        if (key == Qt::Key_O) {
            spawnNode(Canvas::NodeKind::ImageOutput, cursorWorld);
            return true;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::PromptAnalyzer, cursorWorld);
            return true;
        }
        if (key == Qt::Key_M) {
            spawnNode(Canvas::NodeKind::MediaViewer, cursorWorld);
            return true;
        }
        if (key == Qt::Key_L) {
            spawnNode(Canvas::NodeKind::Translator, cursorWorld);
            return true;
        }
        if (key == Qt::Key_N) {
            spawnNode(Canvas::NodeKind::Note, cursorWorld);
            return true;
        }
        if (key == Qt::Key_E) {
            spawnNode(Canvas::NodeKind::VideoEditor, cursorWorld);
            return true;
        }
        if (key == Qt::Key_G) {
            spawnNode(Canvas::NodeKind::GeminiChat, cursorWorld);
            return true;
        }
    }

    QWidget::keyPressEvent(event);

    return false;
}

} // namespace UI
