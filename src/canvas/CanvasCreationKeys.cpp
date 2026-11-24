#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"
#include "app/GlassSurfaceEffect.h"
#include "app/Localization.h"
#include "app/VectorIcons.h"
#include <QCursor>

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
            setWireStyle((m_wireStyle+1)%3);
            emit statusMessageChanged(m_wireStyle==2 ? "Wire Style: Straight (Shift+E)" : m_orthogonalWires ? "Wire Style: Orthogonal (Shift+E)"
                                                        : "Wire Style: Spaghetti (Shift+E)");
            return true;
        }
        if (key == Qt::Key_F) {
            auto *mw = qobject_cast<App::MainWindow *>(window());
            if (mw) {
                mw->toggleFullScreenMode();
            } else if (window()) {
                if (window()->isFullScreen())
                    window()->showNormal();
                else
                    window()->showFullScreen();
            }
            return true;
        }
        if (key == Qt::Key_I) {
            spawnNode(Canvas::NodeKind::ImageEditor, cursorWorld);
            return true;
        }
        if (key == Qt::Key_A) { // Shift+A opens the node search (Image Analyzer stays in the dock and the search)
            emit quickSearchRequested(mapToGlobal(m_lastMousePos), cursorWorld);
            return true;
        }
        if (key == Qt::Key_C) { // Shift+C: Icon Converter (Character Generator stays in the dock and the search)
            spawnNode(Canvas::NodeKind::IconConverter, cursorWorld);
            return true;
        }
        if (key == Qt::Key_R) {
            spawnNode(Canvas::NodeKind::DataReader, cursorWorld);
            return true;
        }
        if (key == Qt::Key_V) {
            spawnNode(Canvas::NodeKind::ImageViewer, cursorWorld);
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
            selectTool(CanvasTool::Edit);
            return true;
        }
        if (key == Qt::Key_C) {
            selectTool(CanvasTool::Cutter);
            return true;
        }
        if (key == Qt::Key_S) {
            selectTool(CanvasTool::Selection);
            return true;
        }
        if (key == Qt::Key_R) {
            selectTool(CanvasTool::Reroute);
            return true;
        }
        if (key == Qt::Key_Z) {
            m_isZPressed = true;
            setActiveTool(CanvasTool::DollyZoom);
            setCursor(Qt::SizeHorCursor);
            return true;
        }

        // Direct Node Creation Single Keys (Russian and English keyboard layout independent!)
        if (key == Qt::Key_T) { // T: choose between the Text tool and a new Text Input node
            if (event->isAutoRepeat())
                return true;
            GlassMenu menu(this);
            menu.setTitle(I18n::text("Text"));
            auto *tool = menu.addAction(VectorIcons::get(IconType::LetterT), I18n::text("Select Text Tool"));
            auto *node = menu.addAction(VectorIcons::get(IconType::Document), I18n::text("Add Text Input Node"));
            menu.setDefaultAction(tool);
            menu.setActiveAction(tool);
            applyGlassSurface(&menu, 10);
            auto *selected = menu.exec(QCursor::pos());
            if (selected == tool)
                selectTool(CanvasTool::Text);
            else if (selected == node)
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
        if (key == Qt::Key_A) { // A selects every node (Prompt Analyzer keeps its dock button / search)
            m_scene.selectAll();
            update();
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
