#include "NoteLayout.h"
#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"
#include "DataReaderLayout.h"
#include "ImageEditorLayout.h"
#include <QElapsedTimer>
#include <QSettings>
#include <QTimer>
#include <cmath>

namespace UI {

void CanvasWidget::selectTool(CanvasTool tool) {
    m_baseTool = tool;
    setActiveTool(tool);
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
    setProperty("cutterToolActive", tool == CanvasTool::Cutter);

    if (tool == CanvasTool::Cutter) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Selection || tool == CanvasTool::Arrow || tool == CanvasTool::Rectangle) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Text) {
        setCursor(Qt::IBeamCursor);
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
    if (hostedWheel(event))
        return;
    StyledTooltip::hideTooltip();
    float delta = event->angleDelta().y();

    // Smooth exponential zoom factor
    float zoomFactor = (delta > 0) ? 1.15f : (1.0f / 1.15f);

    float screenX = static_cast<float>(event->position().x());
    float screenY = static_cast<float>(event->position().y());
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());

    // Ctrl lifts the lock of text fields and image windows: the wheel passes through the node and zooms the canvas.
    if (event->modifiers() & Qt::ControlModifier) {
        if (std::abs(delta) < 1.f)
            return;
        wheelZoom(screenX, screenY, zoomFactor);
        event->accept();
        return;
    }
    // Wheel over source/result strips scrolls their references, including at list boundaries.
    // Keep high-resolution wheel/trackpad fractions outside persisted node state.
    const auto inputWorld = m_camera.screenToWorld(screenX, screenY, w, h);
    const auto inputNode =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(inputWorld.x, inputWorld.y));
    if(inputNode&&!inputNode->isCollapsed()&&(inputNode->getKind()==Canvas::NodeKind::TextInput||inputNode->getKind()==Canvas::NodeKind::PromptProcessor||inputNode->getKind()==Canvas::NodeKind::ImageEditor||inputNode->getKind()==Canvas::NodeKind::ImageViewer)) {
        const QPointF local(inputWorld.x-inputNode->getBounds().x,inputWorld.y-inputNode->getBounds().y);
        if(const auto field=Canvas::NodeLayout::hitTestTextField(*inputNode,local)) {
            QPointF movement=event->pixelDelta().isNull()?QPointF(event->angleDelta())*.5:QPointF(event->pixelDelta());
            movement.setX(0);
            m_textController.scrollField(*inputNode,*field,movement);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(inputNode->getId());
            update();event->accept();return;
        }
    }
    if(inputNode&&inputNode->getKind()==Canvas::NodeKind::ImageEditor&&!inputNode->isCollapsed()&&!Canvas::NodePresentation::simple()) {
        const Canvas::ImageEditorLayout layout(*inputNode);const QPointF local(inputWorld.x-inputNode->getBounds().x,inputWorld.y-inputNode->getBounds().y);
        if(layout.historyCapacity()>0&&layout.historyViewport().contains(local)) {
            const int rows=delta>0?-1:1;
            const int offset=std::clamp(std::atoi(inputNode->getProperty("editor_history_scroll","0").c_str())+rows,0,layout.historyMaxOffset());
            inputNode->setProperty("editor_history_scroll",std::to_string(offset));inputNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(inputNode->getId());update();event->accept();return;
        }
        const bool output=layout.outputViewport().contains(local);
        if(output||layout.inputViewport().contains(local)) {
            const auto context=m_documentId+":"+QString::number(inputNode->getId())+(output?":editor-output":":editor-input");
            if(property("editorWheelContext").toString()!=context){setProperty("editorWheelContext",context);setProperty("editorWheelPending",0.);}
            double pending=property("editorWheelPending").toDouble()+delta;const int rows=int(pending/120.);pending-=rows*120.;setProperty("editorWheelPending",pending);
            if(rows){Canvas::EditorCanvasPaging::turn(*inputNode,output,-rows);update();}
            event->accept();return;
        }
    }
    if(inputNode&&inputNode->getKind()==Canvas::NodeKind::Note&&!inputNode->isCollapsed()&&!Canvas::NodePresentation::simple()&&!(event->modifiers()&Qt::ControlModifier)) {
        const Canvas::NoteLayout l(*inputNode);
        if(l.reference&&l.gallery().contains(QPointF(inputWorld.x-inputNode->getBounds().x,inputWorld.y-inputNode->getBounds().y))) {
            finishInNodeTextEdit();
            inputNode->setProperty("note_page",std::to_string(std::clamp(l.offset+(delta>0?-l.columns:l.columns),0,l.maxOffset())));
            inputNode->markDirty();update();event->accept();return;
        }
    }
    if(inputNode&&inputNode->getKind()==Canvas::NodeKind::DataReader&&!inputNode->isCollapsed()) {
        const Canvas::DataReaderLayout layout(*inputNode);
        const QPointF point(inputWorld.x-inputNode->getBounds().x,inputWorld.y-inputNode->getBounds().y);
        if(layout.showImages&&layout.media().contains(point)) {
            auto state=Core::Text::DataReaderNodeState::fromNode(*inputNode);
            const auto angles=event->angleDelta();const auto pixels=event->pixelDelta();
            const QString key=m_documentId+":"+QString::number(inputNode->getId());
            if(property("readerWheelContext").toString()!=key) {setProperty("readerWheelContext",key);setProperty("readerWheelPending",0.);}
            const double movement=!pixels.isNull()?-(pixels.y()?pixels.y():pixels.x())/40.:
                -(angles.y()?angles.y():angles.x())/120.;
            const auto pending=property("readerWheelPending").toDouble()+movement;
            const int steps=int(pending);setProperty("readerWheelPending",pending-steps);
            const int selected=std::clamp(layout.selected+steps,0,std::max(0,layout.count-1));
            if(selected!=state.selectedImageIndex) {state.selectedImageIndex=selected;state.saveToNode(*inputNode);m_imageRenderer->getNodeUiRenderer().invalidateNode(inputNode->getId());update();}
            event->accept();return;
        }
    }
    if (inputNode && inputNode->getKind() == Canvas::NodeKind::ImageInput && !inputNode->isCollapsed()) {
        const Canvas::ImageInputLayout layout(*inputNode);
        const QPointF point(inputWorld.x - inputNode->getBounds().x, inputWorld.y - inputNode->getBounds().y);
        const bool sources = layout.sourcePanel().contains(point);
        const bool results = layout.mode != 0 && layout.resultPanel().contains(point);
        const bool preview = layout.dropZone().contains(point);
        if (preview || sources || results) {
            const QString context = m_documentId + ":" +
                                    QString::number(inputNode->getId()) + (preview ? ":preview" : sources ? ":sources" : ":results");
            if (property("inputWheelContext").toString() != context) {
                setProperty("inputWheelContext", context);
                setProperty("inputWheelPending", 0.);
            }
            const auto pixels = event->pixelDelta();
            const auto angles = event->angleDelta();
            const double movement = !pixels.isNull() ? -(pixels.y() ? pixels.y() : pixels.x()) / 40.
                                                     : -(angles.y() ? angles.y() : angles.x()) / 120.;
            const double pending = property("inputWheelPending").toDouble() + movement;
            const int steps = int(pending);
            setProperty("inputWheelPending", pending - steps);
            if (preview || sources) {
                const int count = int(inputNode->getBatchFiles().size());
                if (steps && count > 1)
                    navigateImageInput(inputNode, -(steps % count));
                event->accept();
                return;
            }
            const int current = layout.resultOffset;
            const int next = std::clamp(current + steps * layout.columns(true), 0, layout.maxOffset(true));
            if (next != current) {
                inputNode->setProperty("input_result_page", std::to_string(next));
                inputNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(inputNode->getId());
                update();
            }
            event->accept();
            return;
        }
    }
    if (std::abs(delta) < 1.f)
        return;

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

    wheelZoom(screenX, screenY, zoomFactor);
}

void CanvasWidget::wheelZoom(float screenX, float screenY, float factor) {
    const float w = float(width()), h = float(height());
    auto *timer = findChild<QTimer *>("smoothZoomTimer", Qt::FindDirectChildrenOnly);
    if (!QSettings("PromptModifier2", "PromptModifierApp").value("interface/smooth_zoom", true).toBool()) {
        if (timer)
            timer->stop();
        m_camera.zoomAt(screenX, screenY, factor, w, h);
        emit zoomChanged(m_camera.getZoom());
        update();
        return;
    }
    // Ease-out glide towards the target zoom: fast start, soft landing in ~150 ms. Wheel notches during the glide
    // stack onto the target, so fast scrolling stays responsive; the point under the cursor stays put.
    if (!timer) {
        timer = new QTimer(this);
        timer->setObjectName("smoothZoomTimer");
        timer->setTimerType(Qt::PreciseTimer);
        timer->setInterval(8);
        connect(timer, &QTimer::timeout, this, [this, timer] {
            const float current = m_camera.getZoom();
            // Another zoom (frame all, dolly, zoom buttons) took over: stop gliding.
            if (std::abs(current - property("smoothZoomLast").toFloat()) > current * 1e-4f) {
                timer->stop();
                return;
            }
            auto *clock = static_cast<QElapsedTimer *>(timer->property("clock").value<void *>());
            const double dt = clock ? std::clamp(clock->restart() / 1000.0, 0.001, 0.05) : 0.016;
            const float target = property("smoothZoomTarget").toFloat();
            const float next = current + (target - current) * float(1.0 - std::exp(-dt / 0.045));
            const QPointF anchor = property("smoothZoomAnchor").toPointF();
            const bool done = std::abs(target - next) <= target * 0.002f;
            m_camera.zoomAt(float(anchor.x()), float(anchor.y()), (done ? target : next) / current, float(width()),
                            float(height()));
            setProperty("smoothZoomLast", m_camera.getZoom());
            if (done || std::abs(m_camera.getZoom() - current) < current * 1e-5f)
                timer->stop();
            emit zoomChanged(m_camera.getZoom());
            update();
        });
        auto *clock = new QElapsedTimer;
        timer->setProperty("clock", QVariant::fromValue<void *>(clock));
        connect(timer, &QObject::destroyed, this, [clock] { delete clock; });
    }
    const float current = m_camera.getZoom();
    const float base = timer->isActive() ? property("smoothZoomTarget").toFloat() : current;
    const float target = std::clamp(base * factor, Canvas::CanvasCamera::MIN_ZOOM, Canvas::CanvasCamera::MAX_ZOOM);
    setProperty("smoothZoomTarget", target);
    setProperty("smoothZoomAnchor", QPointF(screenX, screenY));
    setProperty("smoothZoomLast", current);
    if (!timer->isActive()) {
        static_cast<QElapsedTimer *>(timer->property("clock").value<void *>())->start();
        timer->start();
    }
}

} // namespace UI
