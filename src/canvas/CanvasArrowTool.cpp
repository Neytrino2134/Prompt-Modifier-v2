#include "CanvasWidgetSupport.h"
#include "../commands/ArrowCommands.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include <QSettings>

namespace UI {

namespace {

// Object an arrow end attaches to: any on-canvas text frame, image or node.
Canvas::EntityId arrowTargetAt(const Canvas::CanvasScene &scene, const Canvas::Point2D &p) {
    const auto entity = scene.hitTest(p.x, p.y);
    const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
    if (!entity || (node && node->isHosted()))
        return 0;
    return entity->getId();
}

const char *styleName(Canvas::ArrowStyle style) {
    switch (style) {
    case Canvas::ArrowStyle::Curved: return "Curved";
    case Canvas::ArrowStyle::Orthogonal: return "Orthogonal";
    default: return "Straight";
    }
}

// Line colours of the arrow panel, left to right.
constexpr int kSwatches = 9;
const QColor kPalette[kSwatches] = {QColor("#22d3ee"), QColor("#3b82f6"), QColor("#a855f7"),
                                    QColor("#ec4899"), QColor("#ef4444"), QColor("#f97316"),
                                    QColor("#facc15"), QColor("#22c55e"), QColor("#e2e8f0")};
constexpr float kBarButton = 26.f, kSwatch = 22.f, kBarGap = 2.f, kBarPad = 3.f, kBarSeparator = 9.f;

DirectX::XMFLOAT4 toColor(const QColor &c) {
    return {float(c.redF()), float(c.greenF()), float(c.blueF()), 1.f};
}

// Palette index shared by every selected arrow, or -1.
int commonSwatch(const std::vector<std::shared_ptr<Canvas::CanvasArrow>> &arrows) {
    int common = -2;
    for (const auto &arrow : arrows) {
        int match = -1;
        for (int i = 0; i < kSwatches; ++i) {
            const auto c = toColor(kPalette[i]);
            if (std::abs(c.x - arrow->color.x) < .004f && std::abs(c.y - arrow->color.y) < .004f &&
                std::abs(c.z - arrow->color.z) < .004f)
                match = i;
        }
        if (common == -2) common = match;
        else if (common != match) return -1;
    }
    return common < 0 ? -1 : common;
}

} // namespace

void CanvasWidget::refreshArrowOverlay() {
    std::vector<Canvas::Point2D> preview;
    if (m_isDrawingArrow) {
        Canvas::CanvasArrow arrow;
        arrow.fromId = m_arrowStartEntity;
        arrow.fromPoint = m_arrowStartPos;
        arrow.toPoint = m_arrowEndPos;
        const auto target = arrowTargetAt(m_scene, m_arrowEndPos);
        arrow.toId = target != m_arrowStartEntity ? target : 0;
        arrow.style = m_arrowStyle;
        preview = m_scene.arrowPath(arrow);
    }
    std::vector<Canvas::Point2D> frame;
    if (m_isDrawingTextFrame || m_isDrawingRectangle) {
        const float l = std::min(m_textFrameStart.x, m_textFrameEnd.x), r = std::max(m_textFrameStart.x, m_textFrameEnd.x);
        const float t = std::min(m_textFrameStart.y, m_textFrameEnd.y), b = std::max(m_textFrameStart.y, m_textFrameEnd.y);
        // Starts mid-edge so every corner gets a proper joint.
        frame = {{(l + r) * .5f, t}, {r, t}, {r, b}, {l, b}, {l, t}, {(l + r) * .5f, t}};
    }
    m_imageRenderer->setArrowOverlay(std::move(preview),
                                     m_isArrowCutting ? m_arrowScissors : std::vector<Canvas::Point2D>{},
                                     std::move(frame));
    update();
}

void CanvasWidget::cancelArrowGestures() {
    if (m_isDrawingArrow || m_isArrowCutting || m_isDrawingTextFrame || m_isDrawingRectangle) {
        m_isDrawingArrow = m_isArrowCutting = m_isDrawingTextFrame = m_isDrawingRectangle = false;
        m_arrowScissors.clear();
        for (const auto &[id, arrow] : m_scene.getAllArrows())
            arrow->cutTarget = false;
        refreshArrowOverlay();
    }
    if (m_arrowEndDrag) { // an interrupted end drag puts the arrow back
        auto &arrow = *m_arrowEndDrag->arrow;
        const auto &was = m_arrowEndDrag->before;
        arrow.fromId = was.fromId;
        arrow.toId = was.toId;
        arrow.fromPoint = was.fromPoint;
        arrow.toPoint = was.toPoint;
        m_arrowEndDrag.reset();
        update();
    }
    if (m_arrowLineDrag) { // put the arrow and the carried objects back
        const auto drag = *m_arrowLineDrag;
        m_arrowLineDrag.reset();
        drag.arrow->fromPoint = drag.before.fromPoint;
        drag.arrow->toPoint = drag.before.toPoint;
        for (const auto &[id, start] : drag.objects)
            if (const auto entity = m_scene.getEntity(id)) {
                auto b = entity->getBounds();
                b.x = start.x;
                b.y = start.y;
                m_scene.updateEntityBounds(id, b);
            }
        update();
    }
}

bool CanvasWidget::selectArrowAt(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const auto arrow = m_scene.hitTestArrow(worldPos.x, worldPos.y, 8.f / std::clamp(m_camera.getZoom(), .05f, 4.f));
    if (!arrow)
        return false;
    if (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))
        arrow->selected = !arrow->selected;
    else
        m_scene.selectArrow(arrow->id, true);
    update();
    return true;
}

bool CanvasWidget::beginArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // Ctrl turns the arrow tool into scissors: the stroke cuts every arrow it crosses.
    if (event->modifiers() & Qt::ControlModifier) {
        m_isArrowCutting = true;
        m_arrowScissors = {worldPos};
        setProperty("cutterToolActive", true);
        setCursor(Qt::CrossCursor);
        refreshArrowOverlay();
        return true;
    }
    if (!arrowTargetAt(m_scene, worldPos) && selectArrowAt(event, worldPos))
        return true;
    m_scene.clearSelection();
    m_isDrawingArrow = true;
    m_arrowStartEntity = arrowTargetAt(m_scene, worldPos);
    m_arrowStartPos = m_arrowEndPos = worldPos;
    setCursor(Qt::CrossCursor);
    refreshArrowOverlay();
    return true;
}

std::shared_ptr<Canvas::CanvasArrow> CanvasWidget::arrowEndAt(const Canvas::Point2D &worldPos, bool &tip) const {
    const float radius = 9.f / std::clamp(m_camera.getZoom(), .05f, 4.f);
    std::shared_ptr<Canvas::CanvasArrow> best;
    float bestDist = radius;
    // Selected arrows first; an unselected arrow's end on a node edge stays with the node (its ports
    // live there), so select the arrow first to grab such an end.
    for (const bool selectedPass : {true, false}) {
        for (const auto &[id, arrow] : m_scene.getAllArrows()) {
            if (arrow->selected != selectedPass)
                continue;
            const auto path = m_scene.arrowPath(*arrow);
            if (path.size() < 2)
                continue;
            for (const bool end : {false, true}) {
                const auto &p = end ? path.back() : path.front();
                const float d = Canvas::ArrowGeometry::dist(p, worldPos);
                if (d > bestDist)
                    continue;
                if (!selectedPass) {
                    const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
                    if (node && m_currentTool != CanvasTool::Arrow)
                        continue;
                }
                best = arrow;
                bestDist = d;
                tip = end;
            }
        }
        if (best)
            return best;
    }
    return nullptr;
}

bool CanvasWidget::beginArrowEndDrag(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    bool tip = false;
    const auto arrow = arrowEndAt(worldPos, tip);
    if (!arrow)
        return false;
    m_arrowEndDrag = ArrowEndDrag{arrow, tip, *arrow};
    m_scene.selectArrow(arrow->id, true);
    setCursor(Qt::ClosedHandCursor);
    m_lastMousePos = event->pos();
    update();
    return true;
}

bool CanvasWidget::beginArrowLineDrag(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // In the Edit tool objects keep their clicks; with the Arrow tool the arrows (drawn on top) come first.
    if (m_currentTool != CanvasTool::Arrow && m_scene.hitTest(worldPos.x, worldPos.y))
        return false;
    const auto arrow = m_scene.hitTestArrow(worldPos.x, worldPos.y, 8.f / std::clamp(m_camera.getZoom(), .05f, 4.f));
    if (!arrow)
        return false;
    if (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))
        return selectArrowAt(event, worldPos); // modifiers only toggle the selection
    if (!arrow->selected)
        m_scene.selectArrow(arrow->id, true);
    ArrowLineDrag drag{arrow, worldPos, *arrow, {}, {0, 0}};
    for (const auto id : {arrow->fromId, arrow->toId})
        if (id)
            if (const auto entity = m_scene.getEntity(id))
                drag.objects.push_back({id, {entity->getBounds().x, entity->getBounds().y}});
    m_arrowLineDrag = std::move(drag);
    setCursor(Qt::SizeAllCursor);
    m_lastMousePos = event->pos();
    update();
    return true;
}

bool CanvasWidget::updateArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if (m_arrowLineDrag) {
        auto &drag = *m_arrowLineDrag;
        drag.delta = {worldPos.x - drag.grab.x, worldPos.y - drag.grab.y};
        auto &arrow = *drag.arrow;
        arrow.fromPoint = {drag.before.fromPoint.x + drag.delta.x, drag.before.fromPoint.y + drag.delta.y};
        arrow.toPoint = {drag.before.toPoint.x + drag.delta.x, drag.before.toPoint.y + drag.delta.y};
        for (const auto &[id, start] : drag.objects)
            if (const auto entity = m_scene.getEntity(id)) {
                auto b = entity->getBounds();
                b.x = start.x + drag.delta.x;
                b.y = start.y + drag.delta.y;
                m_scene.updateEntityBounds(id, b);
            }
        m_lastMousePos = event->pos();
        requestFrame();
        update();
        return true;
    }
    if (m_isDrawingTextFrame || m_isDrawingRectangle) {
        m_textFrameEnd = worldPos;
        refreshArrowOverlay();
        m_lastMousePos = event->pos();
        return true;
    }
    if (m_arrowEndDrag) {
        // The dragged end follows the cursor and snaps to the side of the object under it.
        auto &arrow = *m_arrowEndDrag->arrow;
        const auto other = m_arrowEndDrag->tip ? arrow.fromId : arrow.toId;
        auto target = arrowTargetAt(m_scene, worldPos);
        if (target == other)
            target = 0;
        if (m_arrowEndDrag->tip) {
            arrow.toId = target;
            arrow.toPoint = worldPos;
        } else {
            arrow.fromId = target;
            arrow.fromPoint = worldPos;
        }
        m_lastMousePos = event->pos();
        update();
        return true;
    }
    if (m_isDrawingArrow) {
        m_arrowEndPos = worldPos;
        refreshArrowOverlay();
        m_lastMousePos = event->pos();
        return true;
    }
    if (m_isArrowCutting) {
        const float step = 3.f / std::clamp(m_camera.getZoom(), .05f, 4.f);
        if (Canvas::ArrowGeometry::dist(m_arrowScissors.back(), worldPos) >= step)
            m_arrowScissors.push_back(worldPos);
        for (const auto &[id, arrow] : m_scene.getAllArrows()) {
            const auto path = m_scene.arrowPath(*arrow);
            arrow->cutTarget = path.size() >= 2 && Canvas::ArrowGeometry::pathsCross(m_arrowScissors, path);
        }
        refreshArrowOverlay();
        m_lastMousePos = event->pos();
        return true;
    }
    if (m_currentTool == CanvasTool::Arrow && event->buttons() == Qt::NoButton) {
        const bool scissors = event->modifiers() & Qt::ControlModifier;
        if (property("cutterToolActive").toBool() != scissors) {
            setProperty("cutterToolActive", scissors);
            setCursor(Qt::ArrowCursor); // re-applies the cursor skin for the new mode
        }
        bool tip = false;
        if (scissors)
            setCursor(Qt::CrossCursor);
        else if (arrowEndAt(worldPos, tip))
            setCursor(Qt::OpenHandCursor); // an end can be moved
        else if (m_scene.hitTestArrow(worldPos.x, worldPos.y, 8.f / std::clamp(m_camera.getZoom(), .05f, 4.f)))
            setCursor(Qt::SizeAllCursor); // the whole arrow can be moved
        else
            setCursor(Qt::CrossCursor);
        m_lastMousePos = event->pos();
        return true;
    }
    return false;
}

bool CanvasWidget::finishArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if (m_arrowLineDrag) {
        updateArrowGesture(event, worldPos);
        const auto drag = *m_arrowLineDrag;
        m_arrowLineDrag.reset();
        if (std::hypot(drag.delta.x, drag.delta.y) * std::clamp(m_camera.getZoom(), .05f, 4.f) >= 1.f) {
            // One undo step: the carried objects and the arrow's free ends (re-applying is harmless).
            auto batch = std::make_unique<Commands::CompositeCommand>("Move Arrow");
            std::vector<Commands::EntityMoveDelta> moves;
            for (const auto &[id, start] : drag.objects)
                moves.push_back({id, start, {start.x + drag.delta.x, start.y + drag.delta.y}});
            if (!moves.empty())
                batch->add(std::make_unique<Commands::MoveEntitiesCommand>(&m_scene, std::move(moves)));
            const Canvas::CanvasArrow after = *drag.arrow;
            batch->add(std::make_unique<Commands::SetArrowEndsCommand>(drag.arrow, drag.before, after));
            m_commandHistory.executeCommand(std::move(batch));
            emit statusMessageChanged(drag.objects.empty() ? "Arrow moved" : "Arrow moved with its objects");
        }
        setCursor(Qt::ArrowCursor);
        update();
        return true;
    }
    if (m_isDrawingRectangle)
        return finishRectangleGesture(worldPos);
    if (m_isDrawingTextFrame) {
        m_isDrawingTextFrame = false;
        refreshArrowOverlay();
        const float zoom = std::clamp(m_camera.getZoom(), .05f, 4.f);
        const auto a = m_textFrameStart;
        Canvas::Rect bounds{std::min(a.x, worldPos.x), std::min(a.y, worldPos.y), std::abs(worldPos.x - a.x),
                            std::abs(worldPos.y - a.y)};
        if (bounds.width * zoom < 12.f && bounds.height * zoom < 12.f)
            bounds = {a.x, a.y - 20.f, 280.f, 140.f}; // plain click: default size
        bounds.width = std::max(bounds.width, 60.f);
        bounds.height = std::max(bounds.height, 40.f);
        const std::weak_ptr<Canvas::ImageEntity> weak = createTextFrame(QString(), bounds);
        // The editor opens after the release is handled, so the canvas does not take its focus back.
        QTimer::singleShot(0, this, [this, weak] {
            if (const auto target = weak.lock())
                editTextFrame(target);
        });
        return true;
    }
    if (m_arrowEndDrag) {
        updateArrowGesture(event, worldPos);
        const auto drag = *m_arrowEndDrag;
        m_arrowEndDrag.reset();
        const auto &now = *drag.arrow;
        const auto &was = drag.before;
        const bool changed = now.fromId != was.fromId || now.toId != was.toId ||
                             Canvas::ArrowGeometry::dist(now.fromPoint, was.fromPoint) > 0.5f ||
                             Canvas::ArrowGeometry::dist(now.toPoint, was.toPoint) > 0.5f;
        if (changed) {
            const Canvas::CanvasArrow after = now;
            m_commandHistory.executeCommand(
                std::make_unique<Commands::SetArrowEndsCommand>(drag.arrow, was, after));
            const bool attached = drag.tip ? after.toId : after.fromId;
            emit statusMessageChanged(attached ? "Arrow end attached" : "Arrow end detached");
        }
        setCursor(Qt::ArrowCursor);
        update();
        return true;
    }
    if (m_isDrawingArrow) {
        m_isDrawingArrow = false;
        const float zoom = std::clamp(m_camera.getZoom(), .05f, 4.f);
        auto arrow = std::make_shared<Canvas::CanvasArrow>();
        arrow->fromId = m_arrowStartEntity;
        arrow->fromPoint = m_arrowStartPos;
        arrow->toPoint = worldPos;
        const auto target = arrowTargetAt(m_scene, worldPos);
        arrow->toId = target != m_arrowStartEntity ? target : 0;
        arrow->style = m_arrowStyle;
        // A click without a drag, or a drag that ends on the object it started from, draws nothing.
        const bool tooShort = Canvas::ArrowGeometry::dist(m_arrowStartPos, worldPos) * zoom < 8.f;
        const bool selfLoop = m_arrowStartEntity && target == m_arrowStartEntity;
        if (!tooShort && !selfLoop) {
            arrow->id = m_scene.generateArrowId();
            m_commandHistory.executeCommand(std::make_unique<Commands::ChangeArrowsCommand>(
                &m_scene, Commands::ChangeArrowsCommand::Arrows{}, Commands::ChangeArrowsCommand::Arrows{arrow},
                "Draw Arrow"));
            emit statusMessageChanged("Arrow added");
        }
        refreshArrowOverlay();
        return true;
    }
    if (m_isArrowCutting) {
        m_isArrowCutting = false;
        Commands::ChangeArrowsCommand::Arrows cut;
        for (const auto &[id, arrow] : m_scene.getAllArrows())
            if (arrow->cutTarget)
                cut.push_back(arrow);
        for (const auto &arrow : cut)
            arrow->cutTarget = false;
        if (!cut.empty()) {
            const auto count = cut.size();
            m_commandHistory.executeCommand(std::make_unique<Commands::ChangeArrowsCommand>(
                &m_scene, std::move(cut), Commands::ChangeArrowsCommand::Arrows{}, "Cut Arrows"));
            Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
            emit statusMessageChanged(QString("Cut %1 arrow(s)").arg(count));
        }
        m_arrowScissors.clear();
        setProperty("cutterToolActive", bool(event->modifiers() & Qt::ControlModifier));
        refreshArrowOverlay();
        return true;
    }
    return false;
}

bool CanvasWidget::deleteSelectedArrows() {
    auto arrows = m_scene.getSelectedArrows();
    if (arrows.empty())
        return false;
    const auto count = arrows.size();
    m_commandHistory.executeCommand(std::make_unique<Commands::ChangeArrowsCommand>(
        &m_scene, std::move(arrows), Commands::ChangeArrowsCommand::Arrows{}, "Delete Arrows"));
    emit statusMessageChanged(QString("Deleted %1 arrow(s)").arg(count));
    update();
    return true;
}

bool CanvasWidget::showArrowMenu(const QPoint &globalPos, const Canvas::Point2D &worldPos) {
    if (arrowTargetAt(m_scene, worldPos))
        return false;
    const auto hit = m_scene.hitTestArrow(worldPos.x, worldPos.y, 8.f / std::clamp(m_camera.getZoom(), .05f, 4.f));
    if (!hit && m_currentTool != CanvasTool::Arrow)
        return false;
    if (hit && !hit->selected)
        m_scene.selectArrow(hit->id, true);
    update();

    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; "
                       "font-size: 13px; padding: 4px; }"
                       "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
                       "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
                       "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }");
    const Canvas::ArrowStyle styles[] = {Canvas::ArrowStyle::Straight, Canvas::ArrowStyle::Curved,
                                         Canvas::ArrowStyle::Orthogonal};
    auto setDefault = [this](Canvas::ArrowStyle style) {
        m_arrowStyle = style;
        QSettings("PromptModifier2", "PromptModifierApp").setValue("canvas/arrow_style", int(style));
        emit statusMessageChanged(QString("New arrows: %1 line").arg(styleName(style)));
    };
    QMenu *defaults = &menu;
    if (hit) {
        const auto arrows = m_scene.getSelectedArrows();
        for (auto style : styles) {
            auto *action = menu.addAction(QString("%1 Line").arg(styleName(style)), [this, arrows, style] {
                m_commandHistory.executeCommand(std::make_unique<Commands::SetArrowStyleCommand>(arrows, style));
                update();
            });
            action->setCheckable(true);
            action->setChecked(hit->style == style);
        }
        menu.addSeparator();
        defaults = menu.addMenu("Default for New Arrows");
        defaults->setStyleSheet(menu.styleSheet());
    } else {
        menu.addSection("Default Line for New Arrows");
    }
    for (auto style : styles) {
        auto *action = defaults->addAction(QString("%1 Line").arg(styleName(style)), [setDefault, style] { setDefault(style); });
        action->setCheckable(true);
        action->setChecked(m_arrowStyle == style);
    }
    if (hit) {
        menu.addSeparator();
        menu.addAction("Delete Arrow (Del)", [this] { deleteSelectedArrows(); });
    }
    const auto glassMenu = [this](QMenu *surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        glassMenu(child);
    menu.exec(globalPos);
    update();
    return true;
}

std::optional<CanvasWidget::ArrowBar> CanvasWidget::arrowBar() const {
    if (m_isDrawingArrow || m_isArrowCutting || m_arrowEndDrag || m_arrowLineDrag || m_isDraggingEntities ||
        m_isMarqueeSelecting)
        return std::nullopt;
    const float w = float(width()), h = float(height());
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (const auto &arrow : m_scene.getSelectedArrows())
        for (const auto &p : m_scene.arrowPath(*arrow)) {
            const auto s = m_camera.worldToScreen(p.x, p.y, w, h);
            left = std::min(left, s.x), right = std::max(right, s.x);
            top = std::min(top, s.y), bottom = std::max(bottom, s.y);
        }
    if (left > right)
        return std::nullopt;
    const float barW = kBarPad * 2 + kSwatches * kSwatch + (kSwatches - 1) * kBarGap + kBarSeparator + kBarButton * 2 + kBarGap;
    const float barH = kBarButton + kBarPad * 2;
    float y = top - barH - 14.f;
    if (y < 8.f)
        y = bottom + 14.f;
    y = std::clamp(y, 8.f, std::max(8.f, h - 8.f - barH));
    const float x = std::clamp((left + right) * .5f - barW * .5f, 8.f, std::max(8.f, w - 8.f - barW));
    ArrowBar bar;
    bar.pill = {x, y, barW, barH};
    const float by = y + kBarPad;
    const float closeX = x + barW - kBarPad - kBarButton;
    bar.buttons.push_back({closeX, by, kBarButton, kBarButton});
    bar.buttons.push_back({closeX - kBarGap - kBarButton, by, kBarButton, kBarButton});
    const float sy = by + (kBarButton - kSwatch) * .5f;
    for (int i = 0; i < kSwatches; ++i)
        bar.buttons.push_back({x + kBarPad + i * (kSwatch + kBarGap), sy, kSwatch, kSwatch});
    return bar;
}

int CanvasWidget::arrowBarHit(QPointF pos) const {
    const auto bar = arrowBar();
    if (!bar)
        return -1;
    for (size_t i = 0; i < bar->buttons.size(); ++i)
        if (bar->buttons[i].contains(float(pos.x()), float(pos.y())))
            return int(i);
    return bar->pill.contains(float(pos.x()), float(pos.y())) ? int(bar->buttons.size()) : -1;
}

bool CanvasWidget::arrowBarPointerHover(QMouseEvent *event) {
    const int hit = arrowBarHit(event->position());
    const int button = hit >= 0 && hit < 2 + kSwatches ? hit : -1;
    if (button != m_arrowBarHover) {
        StyledTooltip::hideTooltip();
        if (button >= 0 && button < 2) {
            const auto &r = arrowBar()->buttons[button];
            StyledTooltip::showTooltip(I18n::text(button == 0 ? "Delete Arrow" : "Reverse Direction"),
                                       mapToGlobal(QPoint(qRound(r.x + r.width * .5f), qRound(r.y))),
                                       TooltipPlacement::Top);
        }
        m_arrowBarHover = button;
        requestFrame();
    }
    if (hit < 0)
        return false;
    setCursor(Qt::PointingHandCursor);
    event->accept();
    return true;
}

bool CanvasWidget::arrowBarPress(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return false;
    const int hit = arrowBarHit(event->position());
    if (hit < 0)
        return false;
    event->accept();
    StyledTooltip::hideTooltip();
    auto arrows = m_scene.getSelectedArrows();
    if (hit == 0) {
        m_arrowBarHover = -1;
        deleteSelectedArrows();
    } else if (hit == 1) {
        m_commandHistory.executeCommand(std::make_unique<Commands::ReverseArrowsCommand>(std::move(arrows)));
        emit statusMessageChanged("Arrow direction reversed");
    } else if (hit < 2 + kSwatches) {
        m_commandHistory.executeCommand(
            std::make_unique<Commands::SetArrowColorCommand>(std::move(arrows), toColor(kPalette[hit - 2])));
    }
    requestFrame();
    update();
    return true;
}

void CanvasWidget::addArrowBarVisuals(Rendering::HostedNodeFrame &frame) {
    const auto bar = arrowBar();
    if (!bar)
        return;
    const float dpr = float(devicePixelRatioF());
    const int current = commonSwatch(m_scene.getSelectedArrows());
    const int hover = m_arrowBarHover;
    const auto key = "node_tex_arrowbar_" + std::to_string(hover) + "_" + std::to_string(current) + "_" +
                     std::to_string(dpr) + "_" + std::to_string(UI::Theme::primary().rgba());
    if (!m_textureManager->getTextureSRV(key)) {
        const auto r = bar->pill;
        QImage image((QSizeF(r.width, r.height) * dpr).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(dpr, dpr);
        p.setPen(QPen(UI::Theme::color(51, 65, 85, 200), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42, 235));
        p.drawRoundedRect(QRectF(.5, .5, r.width - 1, r.height - 1), 7, 7);
        auto local = [&](const Canvas::Rect &b) { return QRectF(b.x - r.x, b.y - r.y, b.width, b.height); };
        for (int i = 0; i < kSwatches; ++i) {
            const auto box = local(bar->buttons[2 + i]);
            const QPointF c = box.center();
            if (i == current || i == hover - 2) {
                p.setPen(QPen(i == current ? UI::Theme::color(255, 255, 255) : UI::Theme::color(148, 163, 184), 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, 9.5, 9.5);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(kPalette[i]);
            p.drawEllipse(c, 7.0, 7.0);
        }
        const auto sepX = local(bar->buttons[1]).left() - kBarSeparator * .5f - kBarGap * .5f;
        p.setPen(QPen(UI::Theme::color(71, 85, 105, 200), 1.0));
        p.drawLine(QPointF(sepX, kBarPad + 5), QPointF(sepX, r.height - kBarPad - 5));
        for (int i = 0; i < 2; ++i) {
            const auto box = local(bar->buttons[i]);
            const bool active = hover == i;
            if (active) {
                p.setPen(Qt::NoPen);
                p.setBrush(i == 0 ? UI::Theme::color(239, 68, 68, 80) : UI::Theme::color(56, 189, 248, 70));
                p.drawRoundedRect(box, 5, 5);
            }
            const QColor ink = active ? (i == 0 ? UI::Theme::color(248, 113, 113) : UI::Theme::color(255, 255, 255))
                                      : UI::Theme::color(148, 163, 184);
            p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            const float cx = float(box.center().x()), cy = float(box.center().y());
            if (i == 0) {
                p.drawLine(QPointF(cx - 3.5, cy - 3.5), QPointF(cx + 3.5, cy + 3.5));
                p.drawLine(QPointF(cx + 3.5, cy - 3.5), QPointF(cx - 3.5, cy + 3.5));
            } else { // reverse: two opposite arrows
                p.drawLine(QPointF(cx - 5, cy - 2.5), QPointF(cx + 5, cy - 2.5));
                p.drawPolyline(QPolygonF{QPointF(cx + 2.5, cy - 5), QPointF(cx + 5, cy - 2.5), QPointF(cx + 2.5, cy)});
                p.drawLine(QPointF(cx + 5, cy + 2.5), QPointF(cx - 5, cy + 2.5));
                p.drawPolyline(QPolygonF{QPointF(cx - 2.5, cy), QPointF(cx - 5, cy + 2.5), QPointF(cx - 2.5, cy + 5)});
            }
        }
        p.end();
        const auto rgba = image.convertToFormat(QImage::Format_RGBA8888);
        m_textureManager->createTextureRGBA(key, rgba.constBits(), uint32_t(rgba.width()), uint32_t(rgba.height()), false,
                                            false);
    }
    frame.overlays.push_back({bar->pill, key, 1.f});
}

} // namespace UI
