#include "CanvasWidgetSupport.h"
#include "app/Localization.h"
#include "app/ShortcutRegistry.h"
#include "app/ThemePalette.h"
#include <QFontMetricsF>
#include <unordered_set>

namespace UI {
namespace Groups = Canvas::NodeGroupLayout;

namespace {
constexpr float kPanelHeight = 36.f, kButton = 28.f, kGap = 4.f, kSeparator = 9.f;
constexpr Canvas::NodeAlignMode kAlignModes[6] = {
    Canvas::NodeAlignMode::Left, Canvas::NodeAlignMode::CenterHorizontal, Canvas::NodeAlignMode::Right,
    Canvas::NodeAlignMode::Top,  Canvas::NodeAlignMode::CenterVertical,   Canvas::NodeAlignMode::Bottom};
// Tooltip title and shortcut command of each toolbar button (undo, redo, align ×6).
const char *const kButtonTitles[8] = {"Undo", "Redo", "Align Left", "Align Center Horizontal", "Align Right",
                                      "Align Top", "Align Center Vertical", "Align Bottom"};
const char *const kButtonCommands[8] = {"canvas.undo", "canvas.redo", "canvas.align.left", "canvas.align.horizontal",
                                        "canvas.align.right", "canvas.align.top", "canvas.align.vertical",
                                        "canvas.align.bottom"};

void ensureTexture(Rendering::TextureManager *textures, const std::string &key, const std::function<QImage()> &paint) {
    if (textures->getTextureSRV(key))
        return;
    const auto image = paint().convertToFormat(QImage::Format_RGBA8888);
    textures->createTextureRGBA(key, image.constBits(), uint32_t(image.width()), uint32_t(image.height()), false, false);
}

QImage canvasImage(QSizeF size, float scale) {
    QImage image((size * scale).toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

QFont uiFont(float pixelSize, bool bold) {
    QFont font("Segoe UI");
    font.setPixelSize(std::max(1, qRound(pixelSize)));
    font.setBold(bold);
    return font;
}

QString createLabel(size_t count) { return I18n::text("Create Group (%1)").arg(count); }

bool isOnCanvas(const Canvas::CanvasEntity &entity) {
    const auto *node = dynamic_cast<const Canvas::NodeEntity *>(&entity);
    return !node || !node->isHosted();
}

std::vector<Canvas::EntityId> selectedCanvasIds(const Canvas::CanvasScene &scene) {
    std::vector<Canvas::EntityId> ids;
    for (const auto &entity : scene.getSelectedEntities())
        if (isOnCanvas(*entity))
            ids.push_back(entity->getId());
    std::sort(ids.begin(), ids.end());
    return ids;
}

void removeMembers(std::vector<Canvas::NodeGroup> &groups, const std::unordered_set<Canvas::EntityId> &ids) {
    for (auto &group : groups)
        std::erase_if(group.members, [&](auto id) { return ids.contains(id); });
    std::erase_if(groups, [](const auto &group) { return group.members.empty(); });
}

// 16×16 glyphs in the style of the Electron toolbar icons.
void paintAlignIcon(QPainter &p, int mode, QRectF box) {
    p.save();
    p.translate(box.center() - QPointF(8, 8));
    const QColor color = p.pen().color();
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    const bool vertical = mode < 3; // left/center/right share a vertical guide line
    const float line = (mode % 3 == 0) ? 2.f : (mode % 3 == 1) ? 8.f : 14.f;
    if (vertical)
        p.drawLine(QPointF(line, 1), QPointF(line, 15));
    else
        p.drawLine(QPointF(1, line), QPointF(15, line));
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const float longBar = 10.f, shortBar = 6.f;
    auto bar = [&](float offset, float length, float across) {
        // offset: position along the guide axis; length: bar length; across: bar start
        if (vertical)
            p.drawRoundedRect(QRectF(across, offset, length, 3.5), 1, 1);
        else
            p.drawRoundedRect(QRectF(offset, across, 3.5, length), 1, 1);
    };
    auto start = [&](float length) {
        return mode % 3 == 0 ? 4.f : mode % 3 == 1 ? 8.f - length * .5f : 12.f - length;
    };
    bar(3.f, longBar, start(longBar));
    bar(9.5f, shortBar, start(shortBar));
    p.restore();
}

void paintHistoryIcon(QPainter &p, bool redo, QRectF box) {
    p.save();
    p.translate(box.center() - QPointF(8, 8));
    if (redo) {
        p.translate(16, 0);
        p.scale(-1, 1);
    }
    QPainterPath arrow;
    arrow.moveTo(4, 6);
    arrow.lineTo(10, 6);
    arrow.cubicTo(13.5, 6, 14.5, 9, 14.5, 10);
    arrow.cubicTo(14.5, 12, 13, 14, 10, 14);
    arrow.lineTo(6, 14);
    p.setPen(QPen(p.pen().color(), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(arrow);
    p.drawPolyline(QPolygonF({QPointF(7, 3), QPointF(4, 6), QPointF(7, 9)}));
    p.restore();
}

void paintGroupIcon(QPainter &p, QRectF box, QColor color) {
    p.save();
    p.translate(box.center() - QPointF(8, 8));
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(1.5, 1.5, 6, 5), 1.5, 1.5);
    p.drawRoundedRect(QRectF(8.5, 9.5, 6, 5), 1.5, 1.5);
    p.drawLine(QPointF(4.5, 9.5), QPointF(4.5, 14.5));
    p.drawLine(QPointF(2, 12), QPointF(7, 12));
    p.restore();
}
} // namespace

// ---------------------------------------------------------------------------------------------
// Group edits

void CanvasWidget::groupSelectedNodes() {
    finishInNodeTextEdit();
    auto ids = selectedCanvasIds(m_scene);
    if (ids.size() < 2) {
        emit statusMessageChanged("Select at least 2 nodes to group");
        return;
    }
    auto before = m_scene.groups(), after = before;
    removeMembers(after, {ids.begin(), ids.end()}); // a node belongs to one group
    Canvas::NodeGroup group;
    group.id = m_scene.generateGroupId();
    group.title = I18n::text("Group %1").arg(group.id).toStdString();
    group.members = std::move(ids);
    after.push_back(std::move(group));
    m_commandHistory.executeCommand(
        std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after), "Create Group"));
    m_scene.clearSelection();
    emit statusMessageChanged("Grouped selected nodes");
    update();
}

void CanvasWidget::ungroup(uint64_t groupId) {
    auto before = m_scene.groups(), after = before;
    std::erase_if(after, [&](const auto &group) { return group.id == groupId; });
    if (after.size() == before.size())
        return;
    m_commandHistory.executeCommand(
        std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after), "Ungroup"));
    m_groupCloseHoverId = 0;
    emit statusMessageChanged("Ungrouped nodes");
    update();
}

// ---------------------------------------------------------------------------------------------
// Selection panel

std::optional<CanvasWidget::SelectionPanel> CanvasWidget::selectionPanel() const {
    if (m_scene.getSelectedCount() < 2)
        return std::nullopt;
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f;
    size_t count = 0;
    for (const auto &entity : m_scene.getSelectedEntities()) {
        if (!isOnCanvas(*entity))
            continue;
        const auto &b = entity->getBounds();
        minX = std::min(minX, b.left());
        minY = std::min(minY, b.top());
        maxX = std::max(maxX, b.right());
        ++count;
    }
    if (count < 2)
        return std::nullopt;
    const float w = float(width()), h = float(height());
    const auto top = m_camera.worldToScreen((minX + maxX) * .5f, minY, w, h);

    SelectionPanel panel;
    const QFontMetricsF metrics(uiFont(13.f, true));
    const float createWidth = std::ceil(float(metrics.horizontalAdvance(createLabel(count)))) + 16.f + 8.f + 32.f;
    float x = kGap;
    for (int i = 0; i < 8; ++i) {
        if (i == 2 || i == 5)
            x += kSeparator;
        panel.buttons[i] = {x, (kPanelHeight - kButton) * .5f, kButton, kButton};
        x += kButton + kGap;
    }
    const float toolbarWidth = x;
    const float total = createWidth + 8.f + toolbarWidth;
    const float left = std::clamp(top.x - total * .5f, 8.f, std::max(8.f, w - 8.f - total));
    const float y = std::clamp(top.y - 14.f - kPanelHeight, 8.f, std::max(8.f, h - 8.f - kPanelHeight));
    panel.create = {left, y, createWidth, kPanelHeight};
    panel.toolbar = {left + createWidth + 8.f, y, toolbarWidth, kPanelHeight};
    for (auto &button : panel.buttons) {
        button.x += panel.toolbar.x;
        button.y += panel.toolbar.y;
    }
    return panel;
}

int CanvasWidget::selectionPanelHit(QPointF pos) const {
    const auto panel = selectionPanel();
    if (!panel)
        return -1;
    const float x = float(pos.x()), y = float(pos.y());
    if (panel->create.contains(x, y))
        return 0;
    for (int i = 0; i < 8; ++i)
        if (panel->buttons[i].contains(x, y))
            return i + 1;
    // The toolbar background swallows clicks so they do not reach the canvas below.
    return panel->toolbar.contains(x, y) ? 9 : -1;
}

bool CanvasWidget::selectionPanelPress(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return false;
    const int hit = selectionPanelHit(event->position());
    if (hit < 0)
        return false;
    StyledTooltip::hideTooltip();
    if (hit == 0)
        groupSelectedNodes();
    else if (hit == 1)
        undoAction();
    else if (hit == 2)
        redoAction();
    else if (hit <= 8)
        alignSelectedNodes(kAlignModes[hit - 3]);
    m_selectionPanelHover = selectionPanelHit(event->position());
    update();
    event->accept();
    return true;
}

bool CanvasWidget::groupPointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const int hover = selectionPanelHit(event->position());
    const auto *header = hover < 0 ? groupHeaderAt(worldPos) : nullptr;
    const uint64_t closeHover = header && Groups::closeButton(*m_scene.groupFrame(*header)).contains(worldPos.x, worldPos.y)
                                    ? header->id
                                    : 0;
    if (hover != m_selectionPanelHover) {
        StyledTooltip::hideTooltip();
        if (hover == 0)
            StyledTooltip::showTooltip(I18n::text("Group selected nodes"), event->globalPosition().toPoint(),
                                       TooltipPlacement::AboveCursor,
                                       ShortcutRegistry::instance().badge("canvas.align.group"));
        else if (hover >= 1 && hover <= 8)
            StyledTooltip::showTooltip(I18n::text(kButtonTitles[hover - 1]), event->globalPosition().toPoint(),
                                       TooltipPlacement::AboveCursor,
                                       ShortcutRegistry::instance().badge(kButtonCommands[hover - 1]));
        m_selectionPanelHover = hover;
        requestFrame();
    }
    if (closeHover != m_groupCloseHoverId) {
        m_groupCloseHoverId = closeHover;
        requestFrame();
    }
    if (hover >= 0 || closeHover) {
        setCursor(hover == 9 ? Qt::ArrowCursor : Qt::PointingHandCursor);
        event->accept();
        return true;
    }
    if (header) {
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// Group frames: header drag, rename, Ctrl+Alt pull-out and drop-in

const Canvas::NodeGroup *CanvasWidget::groupHeaderAt(const Canvas::Point2D &worldPos) const {
    // Nodes overlapping a header keep their clicks.
    if (m_scene.hitTest(worldPos.x, worldPos.y))
        return nullptr;
    const auto &groups = m_scene.groups();
    for (auto it = groups.rbegin(); it != groups.rend(); ++it)
        if (const auto frame = m_scene.groupFrame(*it); frame && Groups::header(*frame).contains(worldPos.x, worldPos.y))
            return &*it;
    return nullptr;
}

bool CanvasWidget::groupHeaderPress(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const auto *group = groupHeaderAt(worldPos);
    if (!group)
        return false;
    if (Groups::closeButton(*m_scene.groupFrame(*group)).contains(worldPos.x, worldPos.y)) {
        ungroup(group->id);
        event->accept();
        return true;
    }
    // Dragging the header moves every member; the move is undone as one step.
    m_scene.clearSelection();
    m_isDraggingEntities = true;
    m_dragStartWorldPos = worldPos;
    m_draggingInitialPositions.clear();
    for (auto id : group->members)
        if (auto entity = m_scene.getEntity(id); entity && isOnCanvas(*entity))
            m_draggingInitialPositions.push_back({id, {entity->getBounds().x, entity->getBounds().y}});
    m_groupDragId = group->id;
    setCursor(Qt::ClosedHandCursor);
    event->accept();
    return true;
}

bool CanvasWidget::groupHeaderDoubleClick(const Canvas::Point2D &worldPos) {
    const auto *group = groupHeaderAt(worldPos);
    if (!group)
        return false;
    if (Groups::closeButton(*m_scene.groupFrame(*group)).contains(worldPos.x, worldPos.y))
        return true;
    const auto id = group->id;
    bool ok = false;
    const auto title = QInputDialog::getText(this, I18n::text("Rename Group"), I18n::text("Group name:"),
                                             QLineEdit::Normal, QString::fromStdString(group->title), &ok);
    if (!ok || title.trimmed().isEmpty())
        return true;
    auto before = m_scene.groups(), after = before;
    for (auto &g : after)
        if (g.id == id)
            g.title = title.trimmed().toStdString();
    if (after != before)
        m_commandHistory.executeCommand(
            std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after), "Rename Group"));
    update();
    return true;
}

bool CanvasWidget::groupDetachPress(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // Holding Ctrl+Alt switches the Edit tool to Reroute; a grouped node's header still wins.
    constexpr auto chord = Qt::ControlModifier | Qt::AltModifier;
    if (event->button() != Qt::LeftButton || (event->modifiers() & chord) != chord)
        return false;
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
    if (!node || node->isHosted() || !m_scene.groupOf(node->getId()) ||
        worldPos.y - node->getBounds().y > node->getHeaderHeight())
        return false;
    finishInNodeTextEdit();
    // The node leaves its group right away, so the frame lets go of it while it is dragged.
    m_groupsBeforeGesture = m_scene.groups();
    auto groups = m_scene.groups();
    removeMembers(groups, {node->getId()});
    m_scene.setGroups(std::move(groups));
    m_scene.select(node->getId(), true);
    m_scene.bringToFront(node->getId());
    m_isDraggingEntities = true;
    m_dragStartWorldPos = worldPos;
    m_draggingInitialPositions = {{node->getId(), {node->getBounds().x, node->getBounds().y}}};
    setCursor(Qt::ClosedHandCursor);
    emit statusMessageChanged("Removed node from group");
    update();
    event->accept();
    return true;
}

void CanvasWidget::updateGroupDropTarget(const Canvas::Point2D &worldPos) {
    uint64_t target = 0;
    if (!m_groupDragId && !m_groupsBeforeGesture) {
        std::unordered_set<Canvas::EntityId> dragged;
        for (const auto &item : m_draggingInitialPositions)
            dragged.insert(item.id);
        const auto &groups = m_scene.groups();
        for (auto it = groups.rbegin(); it != groups.rend() && !target; ++it) {
            const bool all = std::all_of(dragged.begin(), dragged.end(), [&](auto id) {
                return std::find(it->members.begin(), it->members.end(), id) != it->members.end();
            });
            // The frame without the dragged nodes, so a member's own group does not trap it.
            if (const auto frame = m_scene.groupFrame(*it, &dragged);
                !all && frame && frame->contains(worldPos.x, worldPos.y))
                target = it->id;
        }
    }
    if (target != m_groupDropTargetId) {
        m_groupDropTargetId = target;
        requestFrame();
    }
}

std::unique_ptr<Commands::ICommand> CanvasWidget::takeGroupGestureCommand(bool moved) {
    auto before = m_groupsBeforeGesture ? std::move(*m_groupsBeforeGesture) : m_scene.groups();
    auto after = m_scene.groups();
    const auto target = moved ? m_groupDropTargetId : 0;
    resetGroupGesture();
    if (target) {
        std::unordered_set<Canvas::EntityId> dragged;
        for (const auto &item : m_draggingInitialPositions)
            dragged.insert(item.id);
        for (auto &group : after) {
            std::erase_if(group.members, [&](auto id) { return dragged.contains(id); });
            if (group.id == target)
                for (const auto &item : m_draggingInitialPositions)
                    group.members.push_back(item.id);
        }
        std::erase_if(after, [](const auto &group) { return group.members.empty(); });
    }
    if (after == before)
        return nullptr;
    m_scene.setGroups(after);
    return std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after),
                                                        target ? "Add to Group" : "Remove from Group");
}

void CanvasWidget::resetGroupGesture() {
    m_groupsBeforeGesture.reset();
    m_groupDragId = 0;
    m_groupDropTargetId = 0;
}

// ---------------------------------------------------------------------------------------------
// GPU visuals

void CanvasWidget::addGroupVisuals(Rendering::HostedNodeFrame &frame) {
    auto *textures = m_textureManager.get();
    const float dpr = float(devicePixelRatioF());
    const auto accent = UI::Theme::primary();
    const auto theme = std::to_string(accent.rgba()) + "_" + I18n::Controller::instance().language().toStdString();
    const float scale = std::clamp(std::ceil(m_camera.getZoom() * dpr * 2.f) / 2.f, 1.f, 4.f);

    for (const auto &group : m_scene.groups()) {
        const auto rect = m_scene.groupFrame(group);
        if (!rect)
            continue;
        frame.groupFrames.push_back({*rect, group.id == m_groupDropTargetId || group.id == m_groupDragId});
        const auto header = Groups::header(*rect);
        const auto title = QString::fromStdString(group.title);
        const Canvas::Rect titleRect{header.x + 12.f, header.y, std::clamp(header.width - 56.f, 24.f, 480.f),
                                     header.height};
        const auto titleKey = "node_tex_group_title_" + std::to_string(qHash(title)) + "_" +
                              std::to_string(int(titleRect.width)) + "_" + std::to_string(scale) + "_" + theme;
        ensureTexture(textures, titleKey, [&] {
            auto image = canvasImage({titleRect.width, titleRect.height}, scale);
            QPainter p(&image);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.scale(scale, scale);
            p.setFont(uiFont(16.f, true));
            p.setPen(UI::Theme::color(255, 255, 255));
            p.drawText(QRectF(0, 0, titleRect.width, titleRect.height), Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(title, Qt::ElideRight, int(titleRect.width)));
            return image;
        });
        frame.groupLabels.push_back({titleRect, titleKey, 1.f});
        if (header.width < 80.f)
            continue;
        const auto close = Groups::closeButton(*rect);
        const bool hovered = group.id == m_groupCloseHoverId;
        const auto closeKey = "node_tex_group_close_" + std::to_string(hovered) + "_" + std::to_string(scale) + "_" + theme;
        ensureTexture(textures, closeKey, [&] {
            auto image = canvasImage({close.width, close.height}, scale);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.scale(scale, scale);
            if (hovered) {
                p.setPen(Qt::NoPen);
                p.setBrush(UI::Theme::button(QColor(55, 65, 81)));
                p.drawRoundedRect(QRectF(1, 1, close.width - 2, close.height - 2), 6, 6);
            }
            p.setPen(QPen(UI::Theme::color(hovered ? 255 : 209, hovered ? 255 : 213, hovered ? 255 : 219), 2,
                          Qt::SolidLine, Qt::RoundCap));
            const QPointF c(close.width * .5, close.height * .5);
            p.drawLine(c + QPointF(-5, -5), c + QPointF(5, 5));
            p.drawLine(c + QPointF(5, -5), c + QPointF(-5, 5));
            return image;
        });
        frame.groupLabels.push_back({close, closeKey, 1.f});
    }

    const auto panel = selectionPanel();
    if (!panel)
        return;
    const auto count = selectedCanvasIds(m_scene).size();
    const int hover = m_selectionPanelHover;
    const auto createKey = "node_tex_selpanel_create_" + std::to_string(count) + "_" + std::to_string(hover == 0) +
                           "_" + std::to_string(int(panel->create.width)) + "_" + std::to_string(dpr) + "_" + theme;
    ensureTexture(textures, createKey, [&] {
        const auto r = panel->create;
        auto image = canvasImage({r.width, r.height}, dpr);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.scale(dpr, dpr);
        p.setPen(Qt::NoPen);
        p.setBrush(hover == 0 ? accent.lighter(115) : accent);
        p.drawRoundedRect(QRectF(0, 0, r.width, r.height), 6, 6);
        paintGroupIcon(p, QRectF(16, (r.height - 16) * .5, 16, 16), Qt::white);
        p.setFont(uiFont(13.f, true));
        p.setPen(Qt::white);
        p.drawText(QRectF(40, 0, r.width - 56, r.height), Qt::AlignLeft | Qt::AlignVCenter, createLabel(count));
        return image;
    });
    frame.overlays.push_back({panel->create, createKey, 1.f});

    const bool canUndo = m_commandHistory.canUndo(), canRedo = m_commandHistory.canRedo();
    const auto toolbarKey = "node_tex_selpanel_tools_" + std::to_string(hover) + "_" + std::to_string(canUndo) +
                            std::to_string(canRedo) + "_" + std::to_string(dpr) + "_" + theme;
    ensureTexture(textures, toolbarKey, [&] {
        const auto r = panel->toolbar;
        auto image = canvasImage({r.width, r.height}, dpr);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(dpr, dpr);
        for (int i = 0; i < 8; ++i) {
            const auto b = panel->buttons[i];
            const QRectF button(b.x - r.x, b.y - r.y, b.width, b.height);
            const bool enabled = i == 0 ? canUndo : i == 1 ? canRedo : true;
            const bool active = enabled && hover == i + 1;
            if (active) {
                p.setPen(Qt::NoPen);
                p.setBrush(i < 2 ? UI::Theme::button(QColor(55, 65, 81)) : accent);
                p.drawRoundedRect(button, 5, 5);
            }
            p.setPen(!enabled  ? UI::Theme::color(75, 85, 99)
                     : active ? QColor(Qt::white)
                              : UI::Theme::icon(UI::Theme::color(209, 213, 219)));
            if (i < 2)
                paintHistoryIcon(p, i == 1, button);
            else
                paintAlignIcon(p, i - 2, button);
            if (i == 1 || i == 4) { // separators after redo and after the horizontal alignments
                p.setPen(QPen(UI::Theme::color(75, 85, 99), 1));
                const float sx = float(button.right()) + kGap + kSeparator * .5f - 2.f;
                p.drawLine(QPointF(sx, 8), QPointF(sx, r.height - 8));
            }
        }
        return image;
    });
    frame.glassPanels.push_back({panel->toolbar, 8.f, 1.f});
    frame.overlays.push_back({panel->toolbar, toolbarKey, 1.f});
}

} // namespace UI
