#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"
#include "NodePresentation.h"
#include "ImageEditorLayout.h"
#include "EditorSelection.h"

namespace UI {

void CanvasWidget::keyPressEvent(QKeyEvent *event) {
    if (hostedKey(event))
        return;
    if(event->matches(QKeySequence::Paste)) {
        const auto selected=m_scene.getSelectedEntities();
        if(selected.size()==1 && pasteIntoImageEditor(std::dynamic_pointer_cast<Canvas::NodeEntity>(selected.front()))) {
            event->accept();return;
        }
    }
    if (m_textController.isActive()) {
        if (m_textController.handleKeyPress(m_scene, event)) {
            setProperty("shortcutTextEditing", m_textController.isActive());
            event->accept();
            return;
        }
    }

    // Space over an AI Image Editor image window toggles the check boxes of the highlighted frames.
    if (event->key() == Qt::Key_Space && event->modifiers() == Qt::NoModifier && m_scene.getSelectedCount() == 1) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getSelectedEntities().front());
        if (node && node->getKind() == Canvas::NodeKind::ImageEditor && !node->isCollapsed() && !Canvas::NodePresentation::simple()) {
            const auto world = m_camera.screenToWorld(float(m_lastMousePos.x()), float(m_lastMousePos.y()), float(width()), float(height()));
            const Canvas::ImageEditorLayout layout(*node);
            const QPointF local(world.x - node->getBounds().x, world.y - node->getBounds().y);
            int window = -1;
            if (layout.historyCapacity() > 0 && layout.historyViewport().contains(local)) window = 2;
            else if (layout.outputViewport().contains(local)) window = 1;
            else if (layout.inputViewport().contains(local)) window = Canvas::EditorSelection::inputWindow(*node);
            if (window >= 0) {
                if (!event->isAutoRepeat()) {
                    if (window == 2) Canvas::EditorSelection::toggleHistoryRange(*node);
                    else Canvas::EditorSelection::toggleRange(*node, window);
                    node->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                }
                event->accept();
                return;
            }
        }
    }
    if (m_focusNodeId && event->key() == Qt::Key_Escape && !event->isAutoRepeat() && !finishPendingPolygon(true)) {
        exitNodeFocus();
        event->accept();
        return;
    }
    if (!event->isAutoRepeat() && event->modifiers() == Qt::NoModifier &&
        (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
         event->key() == Qt::Key_Escape) &&
        finishPendingPolygon(event->key() == Qt::Key_Escape)) {
        event->accept();
        return;
    }
    // Esc drops any arrow / text-frame drag and returns to the Edit tool.
    if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier && !event->isAutoRepeat()) {
        cancelArrowGestures();
        selectTool(CanvasTool::Edit);
        event->accept();
        return;
    }
    bool blocked = false;
    const QStringList scopes =
        m_scene.getSelectedCount() >= 2 ? QStringList{"Холст: выделение", "Холст"} : QStringList{"Холст"};
    const auto input =
        QKeySequence(QKeyCombination(event->modifiers(), static_cast<Qt::Key>(getNormalizedKey(event))));
    const auto translated = property("shortcutBypass").toBool()
                                ? input
                                : ShortcutRegistry::instance().translate(scopes, input, &blocked);
    if (blocked) {
        event->accept();
        return;
    }
    QKeyEvent mapped(event->type(), translated[0].key(), translated[0].keyboardModifiers(), event->text(),
                     event->isAutoRepeat(), event->count());
    if (translated != input)
        event = &mapped;
    int key = getNormalizedKey(event);
    if((key==Qt::Key_Left||key==Qt::Key_Right)&&event->modifiers()==Qt::NoModifier&&m_scene.getSelectedCount()==1){
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getSelectedEntities().front());
        if(node&&node->getKind()==Canvas::NodeKind::ImageInput&&!node->isCollapsed()&&!Canvas::NodePresentation::simple()
           &&navigateImageInput(node,key==Qt::Key_Right?1:-1)){event->accept();return;}
    }
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D cursorWorld = m_camera.screenToWorld(static_cast<float>(m_lastMousePos.x()),
                                                         static_cast<float>(m_lastMousePos.y()), w, h);

    if (key == Qt::Key_Q && event->modifiers() == (Qt::ControlModifier | Qt::AltModifier)) {
        spawnNode(Canvas::NodeKind::PromptSequenceEditor, cursorWorld);
        return;
    }

    // 1. Temporary modifier tool switching ONLY when the modifier key itself is pressed
    if (!event->isAutoRepeat()) {
        bool ctrlDown = isPhysicalModifierDown(VK_CONTROL) || (event->modifiers() & Qt::ControlModifier);
        bool altDown = isPhysicalModifierDown(VK_MENU) || (event->modifiers() & Qt::AltModifier);
        bool shiftDown = isPhysicalModifierDown(VK_SHIFT) || (event->modifiers() & Qt::ShiftModifier);

        if (key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Shift || key == Qt::Key_Space) {
            if (m_baseTool == CanvasTool::Edit && ctrlDown && altDown) {
                setActiveTool(CanvasTool::Reroute);
                return;
            }
            if (m_baseTool == CanvasTool::Edit &&
                (key == Qt::Key_Shift || (shiftDown && !ctrlDown && !altDown))) {
                setActiveTool(CanvasTool::Selection);
                return;
            }
            if (m_baseTool == CanvasTool::Edit &&
                (key == Qt::Key_Control || (ctrlDown && !altDown && !shiftDown))) {
                setActiveTool(CanvasTool::Cutter);
                return;
            }
            if (key == Qt::Key_Alt || key == Qt::Key_Space) {
                m_isSpacePanning = true;
                setCursor(Qt::OpenHandCursor);
                return;
            }
        }
    }

    if (key == Qt::Key_H && event->modifiers() == Qt::NoModifier) {
        if (event->isAutoRepeat())
            return;
        finishNodeGeometryGesture();
        finishConnectionGesture();
        auto command = std::make_unique<Commands::CompositeCommand>("Hide / Show Node Panels");
        std::vector<std::shared_ptr<Canvas::NodeEntity>> nodes;
        bool hide = false;
        for (const auto &entity : m_scene.getSelectedEntities())
            if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
                node && node->getKind() != Canvas::NodeKind::RerouteDot) {
                nodes.push_back(node);
                hide = hide || !node->isHeaderHidden();
            }
        for (const auto &node : nodes)
            if (node->isHeaderHidden() != hide)
                command->add(std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene, node, hide));
        if (!nodes.empty())
            m_commandHistory.executeCommand(std::move(command));
        update();
        return;
    }

    // 2. Delete / Close Selection (Delete, Backspace, or X)
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace ||
        (key == Qt::Key_X && event->modifiers() == Qt::NoModifier)) {
        deleteSelected();
        return;
    }

    // 3. Tab: a short press opens Quick Search (on release), holding it opens the node pie menu.
    if (key == Qt::Key_Tab && event->modifiers() == Qt::NoModifier) {
        if (event->isAutoRepeat())
            return;
        if (!m_tabHoldTimer) {
            m_tabHoldTimer = new QTimer(this);
            m_tabHoldTimer->setSingleShot(true);
            m_tabHoldTimer->setInterval(180);
            connect(m_tabHoldTimer, &QTimer::timeout, this, [this] {
                // The release may have gone to another window; then it was a short press.
                if (isPhysicalModifierDown(VK_TAB))
                    emit nodePieMenuRequested(m_tabHoldScreenPos, m_tabHoldWorldPos);
                else
                    emit quickSearchRequested(m_tabHoldScreenPos, m_tabHoldWorldPos);
            });
        }
        m_tabHoldScreenPos = mapToGlobal(m_lastMousePos);
        m_tabHoldWorldPos = cursorWorld;
        m_tabHoldTimer->start();
        return;
    }
    // Quick Search Overlay (Shift+Tab or Ctrl+F)
    if (key == Qt::Key_Tab || (key == Qt::Key_F && event->modifiers() == Qt::ControlModifier)) {
        emit quickSearchRequested(mapToGlobal(m_lastMousePos), cursorWorld);
        return;
    }

    // 4. Toggle Performance HUD & Fullscreen Shortcuts
    if (key == Qt::Key_F3) {
        toggleDebugOverlay();
        return;
    }
    if (key == Qt::Key_F11) {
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
        return;
    }

    if (handleSelectionKeys(event, key))
        return;
    if (handleControlKeys(event, key, cursorWorld))
        return;
    if (handleCreationKeys(event, key, cursorWorld))
        return;
}

void CanvasWidget::keyReleaseEvent(QKeyEvent *event) {
    if (hostedKey(event))
        return;
    bool blocked = false;
    const auto input =
        QKeySequence(QKeyCombination(event->modifiers(), static_cast<Qt::Key>(getNormalizedKey(event))));
    const auto translated = ShortcutRegistry::instance().translate({"Холст"}, input, &blocked);
    QKeyEvent mapped(event->type(), translated.isEmpty() ? event->key() : translated[0].key(),
                     translated.isEmpty() ? event->modifiers() : translated[0].keyboardModifiers());
    if (!blocked && translated != input)
        event = &mapped;

    if (event->isAutoRepeat()) {
        QWidget::keyReleaseEvent(event);
        return;
    }

    int key = getNormalizedKey(event);
    quint32 vk = event->nativeVirtualKey();

    if (key == Qt::Key_Tab && m_tabHoldTimer && m_tabHoldTimer->isActive()) {
        m_tabHoldTimer->stop();
        emit quickSearchRequested(m_tabHoldScreenPos, m_tabHoldWorldPos);
        return;
    }

    bool shiftDown = isPhysicalModifierDown(VK_SHIFT);
    bool ctrlDown = isPhysicalModifierDown(VK_CONTROL);
    bool altDown = isPhysicalModifierDown(VK_MENU);
    bool spaceDown = isPhysicalModifierDown(VK_SPACE);

    if (key == Qt::Key_Shift || vk == VK_SHIFT || vk == 0xA0 || vk == 0xA1)
        shiftDown = false;
    if (key == Qt::Key_Control || vk == VK_CONTROL || vk == 0xA2 || vk == 0xA3)
        ctrlDown = false;
    if (key == Qt::Key_Alt || vk == VK_MENU || vk == 0xA4 || vk == 0xA5)
        altDown = false;
    if (key == Qt::Key_Space || vk == VK_SPACE)
        spaceDown = false;

    if (!spaceDown && !altDown) {
        m_isSpacePanning = false;
    }

    if (key == Qt::Key_Z) {
        m_isZPressed = false;
        if (!m_isDollyZooming && m_baseTool != CanvasTool::DollyZoom) {
            setActiveTool(m_baseTool);
        }
    }

    if (m_baseTool != CanvasTool::Edit) {
        if (!m_isZPressed)
            setActiveTool(m_baseTool);
    } else if (ctrlDown && altDown) {
        setActiveTool(CanvasTool::Reroute);
    } else if (ctrlDown) {
        setActiveTool(CanvasTool::Cutter);
    } else if (shiftDown) {
        setActiveTool(CanvasTool::Selection);
    } else if (!m_isZPressed) {
        // All modifier keys released -> revert to base tool (Edit tool V)!
        setActiveTool(m_baseTool);
    }

    QWidget::keyReleaseEvent(event);
}

bool CanvasWidget::nativeEvent(const QByteArray &eventType, void *message, qintptr *result) {
#ifdef _WIN32
    if (eventType == "windows_generic_MSG") {
        MSG *msg = static_cast<MSG *>(message);
        if(msg->message==WM_WINDOWPOSCHANGING) {
            auto* position=reinterpret_cast<WINDOWPOS*>(msg->lParam);
            if(!(position->flags&SWP_NOSIZE))position->flags|=SWP_NOCOPYBITS;
        }
        if (msg->message == WM_NCHITTEST) {
            QWidget *topWin = window();
            if (topWin && !topWin->isMaximized() && !topWin->isFullScreen()) {
                int x = GET_X_LPARAM(msg->lParam);
                int y = GET_Y_LPARAM(msg->lParam);
                QPoint winLocal = topWin->mapFromGlobal(QPoint(x, y));
                const int border = 8;
                if (winLocal.x() <= border || winLocal.x() >= topWin->width() - border ||
                    winLocal.y() >= topWin->height() - border) {
                    *result = HTTRANSPARENT;
                    return true;
                }
            }
        }
    }
#endif
    return QWidget::nativeEvent(eventType, message, result);
}

} // namespace UI


