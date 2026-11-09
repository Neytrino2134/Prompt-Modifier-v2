#include "CanvasWidgetSupport.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"

namespace UI {

namespace {
// Same line colours as the arrow panel.
constexpr int kSwatches = 9;
const QColor kPalette[kSwatches] = {QColor("#22d3ee"), QColor("#3b82f6"), QColor("#a855f7"),
                                    QColor("#ec4899"), QColor("#ef4444"), QColor("#f97316"),
                                    QColor("#facc15"), QColor("#22c55e"), QColor("#e2e8f0")};
constexpr float kBarButton = 26.f, kSwatch = 22.f, kBarGap = 2.f, kBarPad = 3.f, kBarSeparator = 9.f;

DirectX::XMFLOAT4 toColor(const QColor &c) {
    return {float(c.redF()), float(c.greenF()), float(c.blueF()), 1.f};
}

// Palette index shared by every given mark, or -1.
int commonSwatch(const std::vector<std::shared_ptr<Canvas::RectangleEntity>> &marks) {
    int common = -2;
    for (const auto &mark : marks) {
        int match = -1;
        for (int i = 0; i < kSwatches; ++i) {
            const auto c = toColor(kPalette[i]);
            if (std::abs(c.x - mark->color.x) < .004f && std::abs(c.y - mark->color.y) < .004f &&
                std::abs(c.z - mark->color.z) < .004f)
                match = i;
        }
        if (common == -2) common = match;
        else if (common != match) return -1;
    }
    return common < 0 ? -1 : common;
}
} // namespace

std::vector<std::shared_ptr<Canvas::RectangleEntity>> CanvasWidget::selectedRectangles() const {
    std::vector<std::shared_ptr<Canvas::RectangleEntity>> marks;
    for (const auto &entity : m_scene.getSelectedEntities())
        if (entity->getType() == Canvas::EntityType::Rectangle)
            marks.push_back(std::static_pointer_cast<Canvas::RectangleEntity>(entity));
    return marks;
}

bool CanvasWidget::beginRectangleGesture(QMouseEvent *, const Canvas::Point2D &worldPos) {
    // A mark's border (or a selected mark's body) keeps the normal select / move / resize interaction.
    Canvas::EntityId gripId = 0;
    if (imageResizeHandleAt(worldPos, &gripId)) {
        const auto grip = m_scene.getEntity(gripId);
        if (grip && grip->getType() == Canvas::EntityType::Rectangle)
            return false;
    }
    if (const auto hit = m_scene.hitTest(worldPos.x, worldPos.y); hit && hit->getType() == Canvas::EntityType::Rectangle)
        return false;
    m_scene.clearSelection();
    m_isDrawingRectangle = true;
    m_textFrameStart = m_textFrameEnd = worldPos;
    setCursor(Qt::CrossCursor);
    refreshArrowOverlay();
    return true;
}

bool CanvasWidget::finishRectangleGesture(const Canvas::Point2D &worldPos) {
    m_isDrawingRectangle = false;
    refreshArrowOverlay();
    const float zoom = std::clamp(m_camera.getZoom(), .05f, 4.f);
    const auto a = m_textFrameStart;
    const Canvas::Rect bounds{std::min(a.x, worldPos.x), std::min(a.y, worldPos.y), std::abs(worldPos.x - a.x),
                              std::abs(worldPos.y - a.y)};
    // A click, or a stroke thinner than a few pixels, draws nothing.
    if (bounds.width * zoom < 8.f || bounds.height * zoom < 8.f)
        return true;
    auto mark = std::make_shared<Canvas::RectangleEntity>(m_scene.generateId(), bounds);
    mark->setTitle("Rectangle");
    // Over an image or a text frame the mark sticks to it.
    const auto under = m_scene.hitTest(bounds.x + bounds.width * .5f, bounds.y + bounds.height * .5f);
    if (under && under->getType() == Canvas::EntityType::Image)
        mark->attachedId = under->getId();
    m_scene.clearSelection();
    mark->setSelected(true);
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(
        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{mark}));
    emit statusMessageChanged(mark->attachedId ? "Rectangle attached to the object under it" : "Rectangle added");
    requestFrame();
    update();
    return true;
}

std::optional<CanvasWidget::RectangleBar> CanvasWidget::rectangleBar() const {
    if (m_isDrawingRectangle || m_isDrawingArrow || m_isDraggingEntities || m_isResizingNode || m_isMarqueeSelecting)
        return std::nullopt;
    const auto marks = selectedRectangles();
    if (marks.empty())
        return std::nullopt;
    const float w = float(width()), h = float(height());
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    for (const auto &mark : marks) {
        const auto b = mark->getBounds();
        const auto a0 = m_camera.worldToScreen(b.x, b.y, w, h), a1 = m_camera.worldToScreen(b.right(), b.bottom(), w, h);
        left = std::min(left, a0.x), right = std::max(right, a1.x);
        top = std::min(top, a0.y), bottom = std::max(bottom, a1.y);
    }
    const float barW = kBarPad * 2 + kSwatches * kSwatch + (kSwatches - 1) * kBarGap + kBarSeparator + kBarButton;
    const float barH = kBarButton + kBarPad * 2;
    float y = top - barH - 14.f;
    if (y < 8.f)
        y = bottom + 14.f;
    y = std::clamp(y, 8.f, std::max(8.f, h - 8.f - barH));
    const float x = std::clamp((left + right) * .5f - barW * .5f, 8.f, std::max(8.f, w - 8.f - barW));
    RectangleBar bar;
    bar.pill = {x, y, barW, barH};
    bar.buttons.push_back({x + barW - kBarPad - kBarButton, y + kBarPad, kBarButton, kBarButton}); // close
    const float sy = y + kBarPad + (kBarButton - kSwatch) * .5f;
    for (int i = 0; i < kSwatches; ++i)
        bar.buttons.push_back({x + kBarPad + i * (kSwatch + kBarGap), sy, kSwatch, kSwatch});
    return bar;
}

int CanvasWidget::rectangleBarHit(QPointF pos) const {
    const auto bar = rectangleBar();
    if (!bar)
        return -1;
    for (size_t i = 0; i < bar->buttons.size(); ++i)
        if (bar->buttons[i].contains(float(pos.x()), float(pos.y())))
            return int(i);
    return bar->pill.contains(float(pos.x()), float(pos.y())) ? int(bar->buttons.size()) : -1;
}

bool CanvasWidget::rectangleBarPointerHover(QMouseEvent *event) {
    const int hit = rectangleBarHit(event->position());
    const int button = hit >= 0 && hit < 1 + kSwatches ? hit : -1;
    if (button != m_rectangleBarHover) {
        StyledTooltip::hideTooltip();
        if (button == 0) {
            const auto &r = rectangleBar()->buttons[0];
            StyledTooltip::showTooltip(I18n::text("Delete Rectangle"),
                                       mapToGlobal(QPoint(qRound(r.x + r.width * .5f), qRound(r.y))), TooltipPlacement::Top);
        }
        m_rectangleBarHover = button;
        requestFrame();
    }
    if (hit < 0)
        return false;
    setCursor(Qt::PointingHandCursor);
    event->accept();
    return true;
}

bool CanvasWidget::rectangleBarPress(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return false;
    const int hit = rectangleBarHit(event->position());
    if (hit < 0)
        return false;
    event->accept();
    StyledTooltip::hideTooltip();
    const auto marks = selectedRectangles();
    if (hit == 0) {
        m_rectangleBarHover = -1;
        std::vector<std::shared_ptr<Canvas::CanvasEntity>> doomed(marks.begin(), marks.end());
        m_scene.clearSelection();
        m_commandHistory.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(&m_scene, std::move(doomed)));
        emit statusMessageChanged("Rectangle removed");
    } else if (hit < 1 + kSwatches) {
        for (const auto &mark : marks)
            mark->color = toColor(kPalette[hit - 1]);
    }
    requestFrame();
    update();
    return true;
}

void CanvasWidget::addRectangleBarVisuals(Rendering::HostedNodeFrame &frame) {
    // Per frame housekeeping of the marks: attached ones follow their object; the clickable border band keeps
    // about 8 screen pixels whatever the zoom.
    m_scene.syncRectangles();
    Canvas::RectangleEntity::hitTolerance = 8.f / std::clamp(m_camera.getZoom(), .05f, 4.f);

    const auto bar = rectangleBar();
    if (!bar)
        return;
    const float dpr = float(devicePixelRatioF());
    const int current = commonSwatch(selectedRectangles());
    const int hover = m_rectangleBarHover;
    const auto key = "node_tex_rectbar_" + std::to_string(hover) + "_" + std::to_string(current) + "_" +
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
            const QPointF c = local(bar->buttons[1 + i]).center();
            if (i == current || i == hover - 1) {
                p.setPen(QPen(i == current ? UI::Theme::color(255, 255, 255) : UI::Theme::color(148, 163, 184), 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, 9.5, 9.5);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(kPalette[i]);
            p.drawEllipse(c, 7.0, 7.0);
        }
        const auto close = local(bar->buttons[0]);
        const auto sepX = close.left() - kBarSeparator * .5f - kBarGap * .5f;
        p.setPen(QPen(UI::Theme::color(71, 85, 105, 200), 1.0));
        p.drawLine(QPointF(sepX, kBarPad + 5), QPointF(sepX, r.height - kBarPad - 5));
        const bool active = hover == 0;
        if (active) {
            p.setPen(Qt::NoPen);
            p.setBrush(UI::Theme::color(239, 68, 68, 80));
            p.drawRoundedRect(close, 5, 5);
        }
        p.setPen(QPen(active ? UI::Theme::color(248, 113, 113) : UI::Theme::color(148, 163, 184), 1.4, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        const QPointF c = close.center();
        p.drawLine(QPointF(c.x() - 3.5, c.y() - 3.5), QPointF(c.x() + 3.5, c.y() + 3.5));
        p.drawLine(QPointF(c.x() + 3.5, c.y() - 3.5), QPointF(c.x() - 3.5, c.y() + 3.5));
        p.end();
        const auto rgba = image.convertToFormat(QImage::Format_RGBA8888);
        m_textureManager->createTextureRGBA(key, rgba.constBits(), uint32_t(rgba.width()), uint32_t(rgba.height()), false,
                                            false);
    }
    frame.overlays.push_back({bar->pill, key, 1.f});
}

} // namespace UI
