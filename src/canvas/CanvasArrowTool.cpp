#include "CanvasWidgetSupport.h"
#include "../commands/ArrowCommands.h"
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
    m_imageRenderer->setArrowOverlay(std::move(preview), m_isArrowCutting ? m_arrowScissors
                                                                         : std::vector<Canvas::Point2D>{});
    update();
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

bool CanvasWidget::updateArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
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
        setCursor(Qt::CrossCursor);
        m_lastMousePos = event->pos();
        return true;
    }
    return false;
}

bool CanvasWidget::finishArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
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

} // namespace UI
