#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::startInNodeTextEdit(const std::shared_ptr<Canvas::NodeEntity> &node,
                                       const std::string &fieldKey, const QPointF &clickPosInNode) {
    if (!node || node->isCollapsed())
        return;
    m_textController.startEditing(m_scene, node->getId(), fieldKey, clickPosInNode);
    setProperty("shortcutTextEditing",m_textController.isActive());
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::finishInNodeTextEdit() {
    if (m_textController.isActive()) {
        auto nid = m_textController.getActiveNodeId();
        m_textController.finishEditing(m_scene);
        setProperty("shortcutTextEditing",false);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(nid);
        update();
    }
}

void CanvasWidget::startInlineTextEdit(const std::shared_ptr<Canvas::NodeEntity> &node) {
    startInNodeTextEdit(node, "content");
}

void CanvasWidget::finishInlineTextEdit() {
    finishInNodeTextEdit();
}

void CanvasWidget::inputMethodEvent(QInputMethodEvent *event) {
    if (m_textController.handleInputMethod(m_scene, event)) {
        event->accept();
        return;
    }
    QWidget::inputMethodEvent(event);
}

QVariant CanvasWidget::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (m_textController.isActive()) {
        const auto *session = m_textController.getSession();
        if (session) {
            if (query == Qt::ImCursorRectangle) {
                auto ent = m_scene.getEntity(session->nodeId);
                if (ent) {
                    QRectF cr = session->doc.cursorRect(session->cursorPosition);
                    float nodeWorldX = ent->getBounds().x + session->spec.innerRect().left() + cr.left();
                    float nodeWorldY =
                        ent->getBounds().y + session->spec.innerRect().top() + cr.top() - session->scrollY;
                    Canvas::Point2D screenPos =
                        m_camera.worldToScreen(nodeWorldX, nodeWorldY, width(), height());
                    float scaledW = std::max(2.0f, static_cast<float>(cr.width()) * m_camera.getZoom());
                    float scaledH = std::max(14.0f, static_cast<float>(cr.height()) * m_camera.getZoom());
                    return QRectF(screenPos.x, screenPos.y, scaledW, scaledH);
                }
            } else if (query == Qt::ImSurroundingText) {
                return session->doc.toPlainText();
            } else if (query == Qt::ImCursorPosition) {
                return session->cursorPosition;
            } else if (query == Qt::ImAnchorPosition) {
                return session->anchorPosition;
            }
        }
    }
    return QWidget::inputMethodQuery(query);
}

void CanvasWidget::setActiveTool(CanvasTool tool) {
    if (m_currentTool == tool)
        return;

    if (m_currentTool == CanvasTool::Cutter && tool != CanvasTool::Cutter) {
        if (m_hoveredConnectionId != 0) {
            for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(false);
            }
            m_hoveredConnectionId = 0;
        }
    }

    m_currentTool = tool;

    if (tool == CanvasTool::Cutter) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Selection) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Reroute) {
        setCursor(Qt::PointingHandCursor);
    } else if (tool == CanvasTool::DollyZoom) {
        setCursor(Qt::SizeHorCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    emit toolChanged(tool);
}

void CanvasWidget::wheelEvent(QWheelEvent *event) {
    StyledTooltip::hideTooltip();
    float delta = event->angleDelta().y();
    if (std::abs(delta) < 1.0f)
        return;

    // Smooth exponential zoom factor
    float zoomFactor = (delta > 0) ? 1.15f : (1.0f / 1.15f);

    float screenX = static_cast<float>(event->position().x());
    float screenY = static_cast<float>(event->position().y());
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());

    if (m_textController.isActive()) {
        Canvas::Point2D worldPos = m_camera.screenToWorld(screenX, screenY, w, h);
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            if (m_textController.handleWheel(m_textController.getActiveNodeId(), QPointF(localX, localY),
                                             delta)) {
                return;
            }
        }
    }

    Canvas::Point2D hoverWorldPos = m_camera.screenToWorld(screenX, screenY, w, h);
    auto hitEntity = m_scene.hitTest(hoverWorldPos.x, hoverWorldPos.y);
    auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
    if (hitNode && hitNode->getKind() == Canvas::NodeKind::BatchPrepare && !hitNode->isCollapsed()) {
        const auto state = Core::Batch::BatchPrepareNodeState::fromNode(*hitNode);
        const float x = hoverWorldPos.x - hitNode->getBounds().x;
        const int column = int(x / (hitNode->getBounds().width / 4));
        const auto key = column == 3   ? "batch_pack_scroll"
                         : column == 1 ? "batch_slice_scroll"
                                       : "batch_input_scroll";
        const int limit = std::max(0, column == 3   ? int(state.packs.size()) - 6
                                      : column == 1 ? int(state.slicedImages.size()) - 4
                                                    : int(state.inputImages.size()) - 4);
        int value = QString::fromStdString(hitNode->getProperty(key, "0")).toInt();
        value = std::clamp(value + (delta < 0 ? 1 : -1), 0, limit);
        hitNode->setProperty(key, std::to_string(value));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        return;
    }
    if (hitNode && hitNode->getKind() == Canvas::NodeKind::GeminiChat && !hitNode->isCollapsed()) {
        float localX = hoverWorldPos.x - hitNode->getBounds().x;
        float localY = hoverWorldPos.y - hitNode->getBounds().y;
        float hdrH = hitNode->getHeaderHeight();
        float subHeaderY = hdrH + 6.0f;
        float subHeaderH = 30.0f;
        float composerH = 92.0f;
        float composerY = hitNode->getBounds().height - composerH - 12.0f;
        float msgListY = subHeaderY + subHeaderH + 6.0f;
        float msgListH = composerY - msgListY - 6.0f;
        QRectF msgListRect(10.0f, msgListY, hitNode->getBounds().width - 20.0f, msgListH);
        if (msgListRect.contains(localX, localY)) {
            auto state = Core::Chat::ChatNodeState::fromNode(*hitNode);
            state.scrollOffsetY = std::max(0.0f, state.scrollOffsetY - delta * 0.5f);
            state.saveToNode(*hitNode);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return;
        }
    }

    if (hitNode &&
        (hitNode->getKind() == Canvas::NodeKind::ThreeDViewer ||
         hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) &&
        !hitNode->isCollapsed()) {
        float localX = hoverWorldPos.x - hitNode->getBounds().x;
        float localY = hoverWorldPos.y - hitNode->getBounds().y;
        float nw = hitNode->getBounds().width;
        float nh = hitNode->getBounds().height;
        float vpY = hitNode->getHeaderHeight() + 32.0f;
        float vpH = nh - vpY - 40.0f;
        QRectF vpRect(10, vpY, nw - 20.0f, vpH);
        if (vpRect.contains(localX, localY)) {
            float dist =
                static_cast<float>(std::atof(hitNode->getProperty("threed_distance", "2.5").c_str()));
            float step = delta > 0 ? -0.2f : 0.2f;
            dist = std::clamp(dist + step, 0.6f, 10.0f);
            hitNode->setProperty("threed_distance", std::to_string(dist));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return;
        }
    }

    m_camera.zoomAt(screenX, screenY, zoomFactor, w, h);
    emit zoomChanged(m_camera.getZoom());
}

void CanvasWidget::registerShortcuts() {
    auto& registry=ShortcutRegistry::instance();
    registry.add("canvas.hide","Холст","Hide / Show Node Panels",{QKeySequence("H")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("H")[0].key(),QKeySequence("H")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.delete","Холст","Delete Selected",{QKeySequence("Delete"),QKeySequence("Backspace"),QKeySequence("X")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Delete")[0].key(),QKeySequence("Delete")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.search","Холст","Quick Search / Add Node",{QKeySequence("Tab"),QKeySequence("Shift+A")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Tab")[0].key(),QKeySequence("Tab")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.hud","Холст","Performance HUD",{QKeySequence("F3")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("F3")[0].key(),QKeySequence("F3")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.fullscreen","Холст","Fullscreen",{QKeySequence("Ctrl+F"),QKeySequence("F11")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+F")[0].key(),QKeySequence("Ctrl+F")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.undo","Холст","Undo",{QKeySequence("Ctrl+Z")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+Z")[0].key(),QKeySequence("Ctrl+Z")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.redo","Холст","Redo",{QKeySequence("Ctrl+Y"),QKeySequence("Ctrl+Shift+Z")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+Y")[0].key(),QKeySequence("Ctrl+Y")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.cut","Холст","Cut Selection",{QKeySequence("Ctrl+X")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+X")[0].key(),QKeySequence("Ctrl+X")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.copy","Холст","Copy Selection",{QKeySequence("Ctrl+C")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+C")[0].key(),QKeySequence("Ctrl+C")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.duplicate","Холст","Duplicate with Content",{QKeySequence("Ctrl+D")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+D")[0].key(),QKeySequence("Ctrl+D")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.paste","Холст","Paste",{QKeySequence("Ctrl+V")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+V")[0].key(),QKeySequence("Ctrl+V")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.all","Холст","Select All",{QKeySequence("Ctrl+A")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+A")[0].key(),QKeySequence("Ctrl+A")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.benchmark","Холст","Benchmark 500 Nodes",{QKeySequence("Ctrl+B")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+B")[0].key(),QKeySequence("Ctrl+B")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.snap","Холст","Snap to Grid",{QKeySequence("Shift+W")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+W")[0].key(),QKeySequence("Shift+W")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.guides","Холст","Smart Guides",{QKeySequence("Shift+L")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+L")[0].key(),QKeySequence("Shift+L")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.wires","Холст","Orthogonal Wires",{QKeySequence("Shift+E")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+E")[0].key(),QKeySequence("Shift+E")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.frame","Холст","Frame Selection / All",{QKeySequence("F")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("F")[0].key(),QKeySequence("F")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.edit","Холст","Edit Tool",{QKeySequence("V")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("V")[0].key(),QKeySequence("V")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.cutter","Холст","Cutter Tool",{QKeySequence("C")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("C")[0].key(),QKeySequence("C")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.marquee","Холст","Box Selection Tool",{QKeySequence("S")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("S")[0].key(),QKeySequence("S")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.reroute","Холст","Reroute Tool",{QKeySequence("R")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("R")[0].key(),QKeySequence("R")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.dolly","Холст","Dolly Zoom",{QKeySequence("Z")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Z")[0].key(),QKeySequence("Z")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.text","Холст","Text Input Node",{QKeySequence("T")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("T")[0].key(),QKeySequence("T")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.viewer","Холст","Image Viewer Node",{QKeySequence("W")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("W")[0].key(),QKeySequence("W")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.images","Холст","Image Input Node",{QKeySequence("I")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("I")[0].key(),QKeySequence("I")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.processor","Холст","Prompt Processor Node",{QKeySequence("P")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("P")[0].key(),QKeySequence("P")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.output","Холст","Image Output Node",{QKeySequence("O")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("O")[0].key(),QKeySequence("O")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.analyzer","Холст","Prompt Analyzer Node",{QKeySequence("A")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("A")[0].key(),QKeySequence("A")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.media","Холст","Media Viewer Node",{QKeySequence("M")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("M")[0].key(),QKeySequence("M")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.translator","Холст","Translator Node",{QKeySequence("L")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("L")[0].key(),QKeySequence("L")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.note","Холст","Note Node",{QKeySequence("N")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("N")[0].key(),QKeySequence("N")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.sequence","Холст","Prompt Sequence Editor",{QKeySequence("Ctrl+Alt+Q")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+Alt+Q")[0].key(),QKeySequence("Ctrl+Alt+Q")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.video","Холст","Video Editor Node",{QKeySequence("E")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("E")[0].key(),QKeySequence("E")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.chat","Холст","Gemini Chat Node",{QKeySequence("G")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("G")[0].key(),QKeySequence("G")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.imageEditor","Холст","AI Image Editor",{QKeySequence("Shift+I")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+I")[0].key(),QKeySequence("Shift+I")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.imageAnalyzer","Холст","Image Analyzer",{QKeySequence("Shift+A")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+A")[0].key(),QKeySequence("Shift+A")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.character","Холст","Character Generator",{QKeySequence("Shift+C")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+C")[0].key(),QKeySequence("Shift+C")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.data","Холст","Data Reader",{QKeySequence("Shift+R")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+R")[0].key(),QKeySequence("Shift+R")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.script","Холст","Script Viewer",{QKeySequence("Shift+V")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+V")[0].key(),QKeySequence("Shift+V")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.storyboard","Холст","Prompt Sequence Editor / Storyboard",{QKeySequence("Shift+Q")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+Q")[0].key(),QKeySequence("Shift+Q")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.threeD","Холст","3D Generator",{QKeySequence("Shift+T")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+T")[0].key(),QKeySequence("Shift+T")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.videoPrompt","Холст","Video Prompt Processor",{QKeySequence("Shift+P")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+P")[0].key(),QKeySequence("Shift+P")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.videoOutput","Холст","Video Output",{QKeySequence("Shift+O")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Shift+O")[0].key(),QKeySequence("Shift+O")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.characterCard","Холст","Character Card",{QKeySequence("Ctrl+Shift+C")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+Shift+C")[0].key(),QKeySequence("Ctrl+Shift+C")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.characterAnalyzer","Холст","Character Analyzer",{QKeySequence("Ctrl+Shift+A")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+Shift+A")[0].key(),QKeySequence("Ctrl+Shift+A")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.left","Холст: выделение","Align Left",{QKeySequence("F")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("F")[0].key(),QKeySequence("F")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.horizontal","Холст: выделение","Align Center Horizontal",{QKeySequence("E")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("E")[0].key(),QKeySequence("E")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.right","Холст: выделение","Align Right",{QKeySequence("R")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("R")[0].key(),QKeySequence("R")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.top","Холст: выделение","Align Top",{QKeySequence("T")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("T")[0].key(),QKeySequence("T")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.vertical","Холст: выделение","Align Center Vertical",{QKeySequence("D")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("D")[0].key(),QKeySequence("D")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.bottom","Холст: выделение","Align Bottom",{QKeySequence("B")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("B")[0].key(),QKeySequence("B")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.group","Холст: выделение","Group Selected",{QKeySequence("G")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("G")[0].key(),QKeySequence("G")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.distributeX","Холст: выделение","Distribute Horizontally",{QKeySequence("Ctrl+D")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+D")[0].key(),QKeySequence("Ctrl+D")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
    registry.add("canvas.align.distributeY","Холст: выделение","Distribute Vertically",{QKeySequence("Ctrl+E")},this,[this]{
        setProperty("shortcutBypass",true);QKeyEvent event(QEvent::KeyPress,QKeySequence("Ctrl+E")[0].key(),QKeySequence("Ctrl+E")[0].keyboardModifiers());keyPressEvent(&event);setProperty("shortcutBypass",false);
    });
}

void CanvasWidget::keyPressEvent(QKeyEvent *event) {
    if (m_textController.isActive()) {
        if (m_textController.handleKeyPress(m_scene, event)) {
            setProperty("shortcutTextEditing",m_textController.isActive());
            event->accept();
            return;
        }
    }

    bool blocked=false;
    const QStringList scopes=m_scene.getSelectedCount()>=2?QStringList{"Холст: выделение","Холст"}:QStringList{"Холст"};
    const auto input=QKeySequence(QKeyCombination(event->modifiers(),static_cast<Qt::Key>(getNormalizedKey(event))));
    const auto translated=property("shortcutBypass").toBool()?input:ShortcutRegistry::instance().translate(scopes,input,&blocked);
    if(blocked){event->accept();return;}
    QKeyEvent mapped(event->type(),translated[0].key(),translated[0].keyboardModifiers(),event->text(),event->isAutoRepeat(),event->count());
    if(translated!=input)event=&mapped;
    int key = getNormalizedKey(event);
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D cursorWorld = m_camera.screenToWorld(static_cast<float>(m_lastMousePos.x()),
                                                         static_cast<float>(m_lastMousePos.y()), w, h);

    if(key==Qt::Key_Q && event->modifiers()==(Qt::ControlModifier|Qt::AltModifier)){spawnNode(Canvas::NodeKind::PromptSequenceEditor,cursorWorld);return;}

    // 1. Temporary modifier tool switching ONLY when the modifier key itself is pressed
    if (!event->isAutoRepeat()) {
        bool ctrlDown = isPhysicalModifierDown(VK_CONTROL) || (event->modifiers() & Qt::ControlModifier);
        bool altDown = isPhysicalModifierDown(VK_MENU) || (event->modifiers() & Qt::AltModifier);
        bool shiftDown = isPhysicalModifierDown(VK_SHIFT) || (event->modifiers() & Qt::ShiftModifier);

        if (key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Shift || key == Qt::Key_Space) {
            if (ctrlDown && altDown) {
                setActiveTool(CanvasTool::Reroute);
                return;
            }
            if (key == Qt::Key_Shift || (shiftDown && !ctrlDown && !altDown)) {
                setActiveTool(CanvasTool::Selection);
                return;
            }
            if (key == Qt::Key_Control || (ctrlDown && !altDown && !shiftDown)) {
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

    if (key==Qt::Key_H && event->modifiers()==Qt::NoModifier) {
        if(event->isAutoRepeat()) return;
        finishNodeGeometryGesture();finishConnectionGesture();
        auto command=std::make_unique<Commands::CompositeCommand>("Hide / Show Node Panels");
        std::vector<std::shared_ptr<Canvas::NodeEntity>> nodes;
        bool hide=false;
        for(const auto& entity:m_scene.getSelectedEntities())
            if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);node && node->getKind()!=Canvas::NodeKind::RerouteDot) {nodes.push_back(node);hide=hide||!node->isHeaderHidden();}
        for(const auto& node:nodes) if(node->isHeaderHidden()!=hide)
            command->add(std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene,node,hide));
        if(!nodes.empty())m_commandHistory.executeCommand(std::move(command));
        update();return;
    }

    // 2. Delete / Close Selection (Delete, Backspace, or X)
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace ||
        (key == Qt::Key_X && event->modifiers() == Qt::NoModifier)) {
        deleteSelected();
        return;
    }

    // 3. Quick Search Overlay (Tab or Shift+A)
    if (key == Qt::Key_Tab || (key == Qt::Key_A && (event->modifiers() & Qt::ShiftModifier) &&
                               !(event->modifiers() & Qt::ControlModifier))) {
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

    // 5. Multi-Selection (>= 2 entities selected) Alignment & Distribution Shortcuts
    if (m_scene.getSelectedCount() >= 2) {
        if (event->modifiers() == Qt::NoModifier) {
            if (key == Qt::Key_F) {
                alignSelectedNodes(NodeAlignMode::Left);
                return;
            }
            if (key == Qt::Key_E) {
                alignSelectedNodes(NodeAlignMode::CenterHorizontal);
                return;
            }
            if (key == Qt::Key_R) {
                alignSelectedNodes(NodeAlignMode::Right);
                return;
            }
            if (key == Qt::Key_T) {
                alignSelectedNodes(NodeAlignMode::Top);
                return;
            }
            if (key == Qt::Key_D) {
                alignSelectedNodes(NodeAlignMode::CenterVertical);
                return;
            }
            if (key == Qt::Key_B) {
                alignSelectedNodes(NodeAlignMode::Bottom);
                return;
            }
            if (key == Qt::Key_G) {
                emit statusMessageChanged("Grouped selected entities");
                return;
            }
        } else if (event->modifiers() & Qt::ControlModifier || isPhysicalModifierDown(VK_CONTROL)) {
            if (key == Qt::Key_D) {
                alignSelectedNodes(NodeAlignMode::DistributeHorizontally);
                return;
            }
            if (key == Qt::Key_E) {
                alignSelectedNodes(NodeAlignMode::DistributeVertically);
                return;
            }
        }
    }

    // 6. Ctrl + Shift + Key Shortcuts (Character studio nodes)
    if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) ==
            (Qt::ControlModifier | Qt::ShiftModifier) ||
        (isPhysicalModifierDown(VK_CONTROL) && isPhysicalModifierDown(VK_SHIFT))) {
        if (key == Qt::Key_C) {
            spawnNode(Canvas::NodeKind::CharacterCard, cursorWorld);
            return;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::CharacterAnalyzer, cursorWorld);
            return;
        }
        if (key == Qt::Key_Z) {
            finishNodeGeometryGesture();
            finishConnectionGesture();
            m_commandHistory.redo();
            return;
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
            return;
        }
        if (key == Qt::Key_Z) {
            finishNodeGeometryGesture();
            finishConnectionGesture();
            m_commandHistory.undo();
            return;
        }
        if (key == Qt::Key_Y) {
            finishNodeGeometryGesture();
            finishConnectionGesture();
            m_commandHistory.redo();
            return;
        }
        if (key == Qt::Key_X) {
            copySelectionToClipboard();
            deleteSelected();
            return;
        }
        if (key == Qt::Key_C) {
            copySelectionToClipboard();
            return;
        }
        if (key == Qt::Key_D) {
            duplicateSelected();
            return;
        }
        if (key == Qt::Key_V) {
            pasteFromClipboard(cursorWorld);
            return;
        }
        if (key == Qt::Key_A) {
            m_scene.selectAll();
            return;
        }
        if (key == Qt::Key_B) {
            spawnBenchmarkGrid(500);
            return;
        }
    }

    // 8. Shift + Key Node Creation and Toggle Shortcuts
    if (event->modifiers() == Qt::ShiftModifier) {
        if (key == Qt::Key_W) {
            setSnapToGrid(!m_snapToGrid);
            emit statusMessageChanged(m_snapToGrid ? "Snap to Grid: ON (20px) (Shift+W)"
                                                   : "Snap to Grid: OFF (Shift+W)");
            return;
        }
        if (key == Qt::Key_L) {
            setSmartGuidesEnabled(!m_smartGuidesEnabled);
            emit statusMessageChanged(m_smartGuidesEnabled ? "Smart Guides (Magnet): ON (Shift+L)"
                                                           : "Smart Guides (Magnet): OFF (Shift+L)");
            return;
        }
        if (key == Qt::Key_E) {
            setOrthogonalWires(!m_orthogonalWires);
            emit statusMessageChanged(m_orthogonalWires ? "Wire Style: Orthogonal (Shift+E)"
                                                        : "Wire Style: Spaghetti (Shift+E)");
            return;
        }
        if (key == Qt::Key_I) {
            spawnNode(Canvas::NodeKind::ImageEditor, cursorWorld);
            return;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::ImageAnalyzer, cursorWorld);
            return;
        }
        if (key == Qt::Key_C) {
            spawnNode(Canvas::NodeKind::CharacterGenerator, cursorWorld);
            return;
        }
        if (key == Qt::Key_R) {
            spawnNode(Canvas::NodeKind::DataReader, cursorWorld);
            return;
        }
        if (key == Qt::Key_V) {
            spawnNode(Canvas::NodeKind::ScriptViewer, cursorWorld);
            return;
        }
        if (key == Qt::Key_Q) {spawnNode(Canvas::NodeKind::PromptSequenceEditor,cursorWorld);return;}
        if (key == Qt::Key_T) {
            spawnNode(Canvas::NodeKind::ThreeDGenerator, cursorWorld);
            return;
        }
        if (key == Qt::Key_P) {
            spawnNode(Canvas::NodeKind::VideoPromptProcessor, cursorWorld);
            return;
        }
        if (key == Qt::Key_O) {
            spawnNode(Canvas::NodeKind::VideoOutput, cursorWorld);
            return;
        }
    }

    // 9. Single Key Actions & Tool Selection (when no modifiers pressed)
    if (event->modifiers() == Qt::NoModifier) {
        // Frame View
        if (key == Qt::Key_F) {
            frameSelectionOrAll();
            return;
        }

        // Tools (Sets base tool)
        if (key == Qt::Key_V) {
            m_baseTool = CanvasTool::Edit;
            setActiveTool(CanvasTool::Edit);
            return;
        }
        if (key == Qt::Key_C) {
            m_baseTool = CanvasTool::Cutter;
            setActiveTool(CanvasTool::Cutter);
            return;
        }
        if (key == Qt::Key_S) {
            m_baseTool = CanvasTool::Selection;
            setActiveTool(CanvasTool::Selection);
            return;
        }
        if (key == Qt::Key_R) {
            m_baseTool = CanvasTool::Reroute;
            setActiveTool(CanvasTool::Reroute);
            return;
        }
        if (key == Qt::Key_Z) {
            m_isZPressed = true;
            setActiveTool(CanvasTool::DollyZoom);
            setCursor(Qt::SizeHorCursor);
            return;
        }

        // Direct Node Creation Single Keys (Russian and English keyboard layout independent!)
        if (key == Qt::Key_T) {
            spawnNode(Canvas::NodeKind::TextInput, cursorWorld);
            return;
        }
        if (key == Qt::Key_W) {
            spawnNode(Canvas::NodeKind::ImageViewer, cursorWorld);
            return;
        }
        if (key == Qt::Key_I) {
            spawnNode(Canvas::NodeKind::ImageInput, cursorWorld);
            return;
        }
        if (key == Qt::Key_P) {
            spawnNode(Canvas::NodeKind::PromptProcessor, cursorWorld);
            return;
        }
        if (key == Qt::Key_O) {
            spawnNode(Canvas::NodeKind::ImageOutput, cursorWorld);
            return;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::PromptAnalyzer, cursorWorld);
            return;
        }
        if (key == Qt::Key_M) {
            spawnNode(Canvas::NodeKind::MediaViewer, cursorWorld);
            return;
        }
        if (key == Qt::Key_L) {
            spawnNode(Canvas::NodeKind::Translator, cursorWorld);
            return;
        }
        if (key == Qt::Key_N) {
            spawnNode(Canvas::NodeKind::Note, cursorWorld);
            return;
        }
        if (key == Qt::Key_E) {
            spawnNode(Canvas::NodeKind::VideoEditor, cursorWorld);
            return;
        }
        if (key == Qt::Key_G) {
            spawnNode(Canvas::NodeKind::GeminiChat, cursorWorld);
            return;
        }
    }

    QWidget::keyPressEvent(event);
}

void CanvasWidget::keyReleaseEvent(QKeyEvent *event) {
    bool blocked=false;const auto input=QKeySequence(QKeyCombination(event->modifiers(),static_cast<Qt::Key>(getNormalizedKey(event))));const auto translated=ShortcutRegistry::instance().translate({"Холст"},input,&blocked);QKeyEvent mapped(event->type(),translated.isEmpty()?event->key():translated[0].key(),translated.isEmpty()?event->modifiers():translated[0].keyboardModifiers());if(!blocked&&translated!=input)event=&mapped;

    if (event->isAutoRepeat()) {
        QWidget::keyReleaseEvent(event);
        return;
    }

    int key = getNormalizedKey(event);
    quint32 vk = event->nativeVirtualKey();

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

    if (ctrlDown && altDown) {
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
