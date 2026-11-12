#include "CanvasWidgetSupport.h"
#include "app/Localization.h"
#include "app/ShortcutRegistry.h"
#include "app/TextPromptDialog.h"
#include "app/ThemePalette.h"
#include "services/PromptLibrary.h"
#include <QFontMetricsF>
#include <QRegularExpression>
#include <QStandardPaths>
#include <unordered_set>

namespace UI {
namespace Groups = Canvas::NodeGroupLayout;

namespace {
constexpr float kPanelHeight = 36.f, kButton = 28.f, kGap = 4.f, kSeparator = 9.f;
constexpr int kPanelButtons = 13;
constexpr Canvas::NodeAlignMode kAlignModes[11] = {
    Canvas::NodeAlignMode::Left, Canvas::NodeAlignMode::CenterHorizontal, Canvas::NodeAlignMode::Right,
    Canvas::NodeAlignMode::Top,  Canvas::NodeAlignMode::CenterVertical,   Canvas::NodeAlignMode::Bottom,
    Canvas::NodeAlignMode::DistributeHorizontally, Canvas::NodeAlignMode::PackHorizontally,
    Canvas::NodeAlignMode::DistributeVertically, Canvas::NodeAlignMode::PackVertically,
    Canvas::NodeAlignMode::Optimize};
// Tooltip title and shortcut command of each toolbar button (undo, redo, align ×6).
const char *const kButtonTitles[kPanelButtons] = {
    "Undo", "Redo", "Align Left", "Align Center Horizontal", "Align Right", "Align Top", "Align Center Vertical",
    "Align Bottom", "Distribute Horizontally", "Pack Horizontally", "Distribute Vertically", "Pack Vertically", "Optimize Layout"};
const char *const kGroupButtonTitles[Canvas::NodeGroupLayout::buttonCount] = {
    "Collapse Group", "Show Grouping", "Lock Group", "Group Color", "Rename Group", "Copy", "Duplicate group with content", "Save to Catalog",
    "Save to Disk", "Ungroup"};
const char *const kButtonCommands[kPanelButtons] = {
    "canvas.undo", "canvas.redo", "canvas.align.left", "canvas.align.horizontal", "canvas.align.right",
    "canvas.align.top", "canvas.align.vertical", "canvas.align.bottom", "canvas.align.distributeX", "",
    "canvas.align.distributeY", "", "canvas.align.optimize"};
// Tooltip descriptions of the spacing buttons.
const char *const kButtonHints[kPanelButtons] = {
    "", "", "", "", "", "", "", "",
    "Equal gaps from the first node to the last.", "Flush against each other, left to right.",
    "Equal gaps from the first node to the last.", "Flush against each other, top to bottom.",
    "Packs everything tightly: the outer ones align to the left and top edges, the rest slide up and left until they touch."};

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

// Spacing glyphs: index 0 equal gaps, 1 flush; vertical mirrors them across the diagonal.
// Optimize: blocks of different sizes packed into the top-left corner.
void paintOptimizeIcon(QPainter &p, QRectF box) {
    p.save();
    p.translate(box.center() - QPointF(8, 8));
    const QColor color = p.pen().color();
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(1.5, 1), QPointF(1.5, 15));
    p.drawLine(QPointF(1, 1.5), QPointF(15, 1.5));
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(3.5, 3.5, 5, 6), 1, 1);
    p.drawRoundedRect(QRectF(9.5, 3.5, 4.5, 3.2), 1, 1);
    p.drawRoundedRect(QRectF(3.5, 10.5, 3.2, 3.5), 1, 1);
    p.drawRoundedRect(QRectF(7.7, 10.5, 6.3, 3.5), 1, 1);
    p.restore();
}

void paintSpacingIcon(QPainter &p, bool pack, bool vertical, QRectF box) {
    p.save();
    p.translate(box.center() - QPointF(8, 8));
    if (vertical)
        p.setTransform(QTransform(0, 1, 1, 0, 0, 0), true);
    const QColor color = p.pen().color();
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    if (pack) {
        p.drawLine(QPointF(1.5, 1), QPointF(1.5, 15));
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(3.5, 3, 3.5, 10), 1, 1);
        p.drawRoundedRect(QRectF(7.2, 5, 3.5, 6), 1, 1);
        p.drawRoundedRect(QRectF(10.9, 4, 3.5, 8), 1, 1);
    } else {
        p.drawLine(QPointF(1.5, 1), QPointF(1.5, 15));
        p.drawLine(QPointF(14.5, 1), QPointF(14.5, 15));
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6.25, 4, 3.5, 8), 1, 1);
    }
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

// Group header icons, traced from the Electron GroupView SVGs (24×24 viewBox, drawn at 16px).
void paintGroupButtonIcon(QPainter &p, Canvas::NodeGroupLayout::Button button, QRectF box, bool state = false) {
    using Button = Canvas::NodeGroupLayout::Button;
    p.save();
    p.translate(box.center() - QPointF(8, 8));
    p.scale(16. / 24., 16. / 24.);
    auto pen = p.pen();
    pen.setWidthF(2.2);
    p.setPen(pen);
    QPainterPath path;
    switch (button) {
    case Button::Collapse: // chevron up while expanded (collapse), down while collapsed (expand)
        path.moveTo(6, state ? 9 : 15);
        path.lineTo(12, state ? 15 : 9);
        path.lineTo(18, state ? 9 : 15);
        break;
    case Button::Grouping:
        path.moveTo(4, 3);
        path.lineTo(4, 21);
        path.addRoundedRect(QRectF(8, 5, 12, 5), 1.5, 1.5);
        path.addRoundedRect(QRectF(8, 14, 7, 5), 1.5, 1.5);
        break;
    case Button::Lock: // padlock: closed while locked, shackle lifted while free
        path.addRoundedRect(QRectF(5, 11, 14, 10), 2, 2);
        path.moveTo(8, 11);
        path.lineTo(8, 8);
        if (state)
            path.cubicTo(8, 3.5, 16, 3.5, 16, 8), path.lineTo(16, 11);
        else
            path.cubicTo(8, 3.5, 15.5, 2.5, 16.5, 6.5);
        break;
    case Button::Palette: // a round palette with four colour dots
        path.addEllipse(QRectF(3.5, 3.5, 17, 17));
        for (const QPointF dot : {QPointF(8.5, 10), QPointF(12, 7.5), QPointF(15.5, 10), QPointF(9.5, 14.5)}) {
            path.moveTo(dot);
            path.lineTo(dot + QPointF(.01, 0));
        }
        break;
    case Button::Rename:
        path.moveTo(16.7, 3.7);
        path.lineTo(20.3, 7.3);
        path.lineTo(6.5, 21);
        path.lineTo(3, 21);
        path.lineTo(3, 17.5);
        path.closeSubpath();
        path.moveTo(15.2, 5.2);
        path.lineTo(18.8, 8.8);
        break;
    case Button::Copy:
        path.moveTo(8, 16);
        path.lineTo(6, 16);
        path.quadTo(4, 16, 4, 14);
        path.lineTo(4, 6);
        path.quadTo(4, 4, 6, 4);
        path.lineTo(14, 4);
        path.quadTo(16, 4, 16, 6);
        path.lineTo(16, 8);
        path.addRoundedRect(QRectF(8, 8, 12, 12), 2, 2);
        break;
    case Button::Duplicate:
        path.addRoundedRect(QRectF(5, 5, 14, 14), 2, 2);
        path.moveTo(12, 9);
        path.lineTo(12, 15);
        path.moveTo(9, 12);
        path.lineTo(15, 12);
        break;
    case Button::SaveToCatalog:
        path.moveTo(8, 7);
        path.lineTo(5, 7);
        path.quadTo(3, 7, 3, 9);
        path.lineTo(3, 18);
        path.quadTo(3, 20, 5, 20);
        path.lineTo(19, 20);
        path.quadTo(21, 20, 21, 18);
        path.lineTo(21, 9);
        path.quadTo(21, 7, 19, 7);
        path.lineTo(16, 7);
        path.moveTo(15, 3);
        path.lineTo(12, 6);
        path.lineTo(9, 3);
        path.moveTo(12, 6);
        path.lineTo(12, 3);
        break;
    case Button::SaveToDisk:
        path.moveTo(4, 16);
        path.lineTo(4, 17);
        path.quadTo(4, 20, 7, 20);
        path.lineTo(17, 20);
        path.quadTo(20, 20, 20, 17);
        path.lineTo(20, 16);
        path.moveTo(16, 12);
        path.lineTo(12, 16);
        path.lineTo(8, 12);
        path.moveTo(12, 16);
        path.lineTo(12, 4);
        break;
    default:
        path.moveTo(6, 6);
        path.lineTo(18, 18);
        path.moveTo(18, 6);
        path.lineTo(6, 18);
        break;
    }
    p.drawPath(path);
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

void CanvasWidget::toggleGroupCollapse(uint64_t groupId) {
    auto before = m_scene.groups(), after = before;
    bool collapsed = false;
    for (auto &group : after)
        if (group.id == groupId) {
            group.collapsed = !group.collapsed;
            collapsed = group.collapsed;
        }
    if (after == before)
        return;
    m_commandHistory.executeCommand(std::make_unique<Commands::SetGroupsCommand>(
        &m_scene, std::move(before), std::move(after), collapsed ? "Collapse Group" : "Expand Group"));
    StyledTooltip::hideTooltip();
    m_groupHoverId = 0;
    m_groupHoverButton = -1;
    emit statusMessageChanged(collapsed ? "Group collapsed" : "Group expanded");
    update();
}

void CanvasWidget::toggleGroupLock(uint64_t groupId) {
    auto before = m_scene.groups(), after = before;
    bool locked = false;
    for (auto &group : after)
        if (group.id == groupId) {
            group.locked = !group.locked;
            locked = group.locked;
        }
    if (after == before)
        return;
    m_commandHistory.executeCommand(std::make_unique<Commands::SetGroupsCommand>(
        &m_scene, std::move(before), std::move(after), locked ? "Lock Group" : "Unlock Group"));
    StyledTooltip::hideTooltip();
    m_groupHoverButton = -1;
    emit statusMessageChanged(locked ? "Group locked" : "Group unlocked");
    update();
}

void CanvasWidget::toggleGroupPalette(uint64_t groupId) {
    auto groups = m_scene.groups();
    for (auto &group : groups)
        if (group.id == groupId)
            group.palette = !group.palette;
    m_scene.setGroups(std::move(groups));
    m_groupHoverButton = -1;
    update();
}

// Index 0 of the colour panel goes back to the theme colour.
void CanvasWidget::setGroupColor(uint64_t groupId, int paletteIndex) {
    if (paletteIndex < 0 || paletteIndex >= Groups::paletteCount)
        return;
    auto before = m_scene.groups(), after = before;
    for (auto &group : after)
        if (group.id == groupId)
            group.color = Groups::paletteColor(paletteIndex);
    if (after == before)
        return;
    m_commandHistory.executeCommand(std::make_unique<Commands::SetGroupsCommand>(
        &m_scene, std::move(before), std::move(after), "Group Color"));
    StyledTooltip::hideTooltip();
    emit statusMessageChanged("Group color changed");
    requestFrame();
    update();
}

int CanvasWidget::groupPaletteAt(const Canvas::Point2D &worldPos, uint64_t *groupId) const {
    if (m_scene.hitTest(worldPos.x, worldPos.y))
        return -1;
    const auto &groups = m_scene.groups();
    for (auto it = groups.rbegin(); it != groups.rend(); ++it) {
        if (!it->palette || it->collapsed)
            continue;
        if (const auto frame = m_scene.groupFrame(*it)) {
            if (const int index = Groups::paletteAt(*frame, it->grouping, worldPos.x, worldPos.y); index >= 0) {
                *groupId = it->id;
                return index;
            }
        }
    }
    return -1;
}

void CanvasWidget::toggleGroupGrouping(uint64_t groupId) {
    auto groups = m_scene.groups();
    for (auto &group : groups)
        if (group.id == groupId)
            group.grouping = !group.grouping;
    m_scene.setGroups(std::move(groups));
    m_groupHoverButton = -1;
    update();
}

// Aligns the members of one group by borrowing the selection tools; the old selection comes back after.
void CanvasWidget::alignGroupMembers(uint64_t groupId, int tool) {
    const auto it = std::find_if(m_scene.groups().begin(), m_scene.groups().end(),
                                 [&](const auto &g) { return g.id == groupId; });
    if (it == m_scene.groups().end() || tool < 0 || tool >= Groups::toolCount)
        return;
    if (tool < 2) { // step back / forward
        tool == 0 ? undoAction() : redoAction();
        return;
    }
    std::vector<Canvas::EntityId> members, previous;
    for (auto id : it->members)
        if (auto entity = m_scene.getEntity(id); entity && isOnCanvas(*entity))
            members.push_back(id);
    if (members.size() < 2)
        return;
    for (const auto &entity : m_scene.getSelectedEntities())
        previous.push_back(entity->getId());
    m_scene.clearSelection();
    for (auto id : members)
        m_scene.select(id, false);
    alignSelectedNodes(kAlignModes[tool - 2]);
    m_scene.clearSelection();
    for (auto id : previous)
        m_scene.select(id, false);
    update();
}

void CanvasWidget::ungroup(uint64_t groupId, bool withContent) {
    auto before = m_scene.groups(), after = before;
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> doomed;
    for (const auto &group : before)
        if (group.id == groupId && withContent)
            for (auto id : group.members)
                if (auto entity = m_scene.getEntity(id))
                    doomed.push_back(entity);
    std::erase_if(after, [&](const auto &group) { return group.id == groupId; });
    if (after.size() == before.size())
        return;
    auto setGroups = std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after),
                                                                  withContent ? "Delete Group" : "Ungroup");
    if (withContent && !doomed.empty()) {
        auto batch = std::make_unique<Commands::CompositeCommand>("Delete Group");
        batch->add(std::move(setGroups));
        batch->add(std::make_unique<Commands::DeleteEntitiesCommand>(&m_scene, std::move(doomed)));
        m_scene.clearSelection();
        m_commandHistory.executeCommand(std::move(batch));
    } else {
        m_commandHistory.executeCommand(std::move(setGroups));
    }
    m_groupHoverId = 0;
    m_groupHoverButton = -1;
    emit statusMessageChanged(withContent ? "Group deleted with its content" : "Ungrouped nodes");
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
    for (int i = 0; i < kPanelButtons; ++i) {
        if (i == 2 || i == 5 || i == 8 || i == 10 || i == 12)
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
    for (int i = 0; i < kPanelButtons; ++i)
        if (panel->buttons[i].contains(x, y))
            return i + 1;
    // The toolbar background swallows clicks so they do not reach the canvas below.
    return panel->toolbar.contains(x, y) ? kPanelButtons + 1 : -1;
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
    else if (hit <= kPanelButtons)
        alignSelectedNodes(kAlignModes[hit - 3]);
    m_selectionPanelHover = selectionPanelHit(event->position());
    update();
    event->accept();
    return true;
}

bool CanvasWidget::groupPointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const int hover = selectionPanelHit(event->position());
    const auto *header = hover < 0 ? groupHeaderAt(worldPos) : nullptr;
    const int button = header ? Groups::buttonAt(*m_scene.groupFrame(*header), worldPos.x, worldPos.y) : -1;
    uint64_t buttonGroup = button >= 0 ? header->id : 0;
    int toolButton = button;
    if (hover < 0 && button < 0)
        if (const int tool = groupToolbarAt(worldPos, &buttonGroup); tool >= 0)
            toolButton = Groups::buttonCount + tool;
    if (hover < 0 && toolButton < 0)
        if (const int swatch = groupPaletteAt(worldPos, &buttonGroup); swatch >= 0)
            toolButton = Groups::buttonCount + Groups::toolCount + swatch;
    const int hoverButton = toolButton;
    if (buttonGroup != m_groupHoverId || hoverButton != m_groupHoverButton) {
        if (hover < 0)
            StyledTooltip::hideTooltip();
        const auto owner = std::find_if(m_scene.groups().begin(), m_scene.groups().end(),
                                        [&](const auto &g) { return g.id == buttonGroup; });
        if (hoverButton >= 0 && owner != m_scene.groups().end()) {
            const auto frame = *m_scene.groupFrame(*owner);
            const bool swatch = hoverButton >= Groups::buttonCount + Groups::toolCount;
            const bool tool = hoverButton >= Groups::buttonCount && !swatch;
            const auto b = swatch ? Groups::paletteButton(frame, hoverButton - Groups::buttonCount - Groups::toolCount, owner->grouping)
                           : tool ? Groups::toolbarButton(frame, hoverButton - Groups::buttonCount)
                                  : Groups::button(frame, hoverButton);
            const auto top = m_camera.worldToScreen(b.x + b.width * .5f, b.y, float(width()), float(height()));
            QString title, hint;
            if (swatch) {
                title = I18n::text(hoverButton - Groups::buttonCount - Groups::toolCount == 0 ? "Default color" : "Group color");
            } else if (tool) {
                const int t = hoverButton - Groups::buttonCount;
                title = I18n::text(kButtonTitles[t]);
                hint = kButtonHints[t][0] ? I18n::text(kButtonHints[t]) : QString();
            } else if (hoverButton == int(Groups::Button::Collapse)) {
                title = I18n::text(owner->collapsed ? "Expand Group" : "Collapse Group");
                hint = I18n::text("Also: double click the group title.");
            } else if (hoverButton == int(Groups::Button::Grouping)) {
                title = I18n::text(owner->grouping ? "Hide Grouping" : "Show Grouping");
                hint = I18n::text("Alignment tools for the nodes of this group.");
            } else if (hoverButton == int(Groups::Button::Lock)) {
                title = I18n::text(owner->locked ? "Unlock Group" : "Lock Group");
                hint = I18n::text("Locks the content: it cannot be selected, moved or resized. The frame still drags by its header.");
            } else if (hoverButton == int(Groups::Button::Palette)) {
                title = I18n::text("Group Color");
                hint = I18n::text("Tints the header, outline and background of this group.");
            } else {
                title = I18n::text(kGroupButtonTitles[hoverButton]);
                if (hoverButton == int(Groups::Button::Ungroup))
                    hint = I18n::text("Click: ungroup nodes. Shift+click: delete the group with its content.");
            }
            StyledTooltip::showTooltip(title, mapToGlobal(QPoint(qRound(top.x), qRound(top.y))), TooltipPlacement::Top, "", hint);
        }
        m_groupHoverId = buttonGroup;
        m_groupHoverButton = hoverButton;
        requestFrame();
    }
    if (hover != m_selectionPanelHover) {
        StyledTooltip::hideTooltip();
        const auto panel = selectionPanel();
        const auto anchor = [&](const Canvas::Rect &r) {
            return mapToGlobal(QPoint(qRound(r.x + r.width * .5f), qRound(r.y)));
        };
        if (hover == 0 && panel)
            StyledTooltip::showTooltip(I18n::text("Group selected nodes"), anchor(panel->create), TooltipPlacement::Top,
                                       ShortcutRegistry::instance().badge("canvas.align.group"));
        else if (hover >= 1 && hover <= kPanelButtons && panel)
            StyledTooltip::showTooltip(
                I18n::text(kButtonTitles[hover - 1]), anchor(panel->buttons[hover - 1]), TooltipPlacement::Top,
                kButtonCommands[hover - 1][0] ? ShortcutRegistry::instance().badge(kButtonCommands[hover - 1]) : QString(),
                kButtonHints[hover - 1][0] ? I18n::text(kButtonHints[hover - 1]) : QString());
        m_selectionPanelHover = hover;
        requestFrame();
    }
    if (hover >= 0 || buttonGroup) {
        setCursor(hover == kPanelButtons + 1 ? Qt::ArrowCursor : Qt::PointingHandCursor);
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

int CanvasWidget::groupToolbarAt(const Canvas::Point2D &worldPos, uint64_t *groupId) const {
    if (m_scene.hitTest(worldPos.x, worldPos.y))
        return -1;
    const auto &groups = m_scene.groups();
    for (auto it = groups.rbegin(); it != groups.rend(); ++it) {
        if (!it->grouping || it->collapsed)
            continue;
        if (const auto frame = m_scene.groupFrame(*it)) {
            if (const int tool = Groups::toolbarAt(*frame, worldPos.x, worldPos.y); tool >= 0) {
                *groupId = it->id;
                return tool;
            }
        }
    }
    return -1;
}

bool CanvasWidget::groupButtonPress(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    uint64_t paletteGroup = 0;
    if (const int swatch = groupPaletteAt(worldPos, &paletteGroup); swatch >= 0) {
        StyledTooltip::hideTooltip();
        setGroupColor(paletteGroup, swatch);
        event->accept();
        return true;
    }
    uint64_t toolGroup = 0;
    if (const int tool = groupToolbarAt(worldPos, &toolGroup); tool >= 0) {
        StyledTooltip::hideTooltip();
        alignGroupMembers(toolGroup, tool);
        event->accept();
        return true;
    }
    const auto *group = groupHeaderAt(worldPos);
    if (!group || Groups::buttonAt(*m_scene.groupFrame(*group), worldPos.x, worldPos.y) < 0)
        return false;
    return groupHeaderPress(event, worldPos);
}

bool CanvasWidget::groupHeaderPress(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const auto *group = groupHeaderAt(worldPos);
    if (!group)
        return false;
    if (const int button = Groups::buttonAt(*m_scene.groupFrame(*group), worldPos.x, worldPos.y); button >= 0) {
        StyledTooltip::hideTooltip();
        groupHeaderButton(group->id, button, event->modifiers().testFlag(Qt::ShiftModifier));
        event->accept();
        return true;
    }
    // Dragging the header moves every member (also of a locked group: only its contents are locked);
    // the move is undone as one step.
    m_scene.clearSelection();
    m_activeGroupId = group->id;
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
    // A fast second click on a header button is another click on it.
    if (const int button = Groups::buttonAt(*m_scene.groupFrame(*group), worldPos.x, worldPos.y); button >= 0) {
        if (button != int(Groups::Button::Ungroup))
            groupHeaderButton(group->id, button);
        return true;
    }
    toggleGroupCollapse(group->id); // double click the title: collapse / expand
    return true;
}

void CanvasWidget::groupHeaderButton(uint64_t groupId, int button, bool shift) {
    switch (Groups::Button(button)) {
    case Groups::Button::Collapse: toggleGroupCollapse(groupId); break;
    case Groups::Button::Grouping: toggleGroupGrouping(groupId); break;
    case Groups::Button::Lock: toggleGroupLock(groupId); break;
    case Groups::Button::Palette: toggleGroupPalette(groupId); break;
    case Groups::Button::Rename: renameGroup(groupId); break;
    case Groups::Button::Copy: copyGroup(groupId); break;
    case Groups::Button::Duplicate: duplicateGroup(groupId); break;
    case Groups::Button::SaveToCatalog: saveGroupToCatalog(groupId); break;
    case Groups::Button::SaveToDisk: saveGroupToDisk(groupId); break;
    case Groups::Button::Ungroup: ungroup(groupId, shift); break;
    default: break;
    }
}

void CanvasWidget::renameGroup(uint64_t groupId) {
    const auto it = std::find_if(m_scene.groups().begin(), m_scene.groups().end(),
                                 [&](const auto &g) { return g.id == groupId; });
    if (it == m_scene.groups().end())
        return;
    QString title = QString::fromStdString(it->title);
    if (!promptText(this, I18n::text("Rename Group"), I18n::text("Group name:"), title) || title.trimmed().isEmpty())
        return;
    auto before = m_scene.groups(), after = before;
    for (auto &g : after)
        if (g.id == groupId)
            g.title = title.trimmed().toStdString();
    if (after != before)
        m_commandHistory.executeCommand(
            std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after), "Rename Group"));
    update();
}

// ---------------------------------------------------------------------------------------------
// Group payloads: canvas JSON of the members and their internal wires plus a "group" object.
// The clipboard, the Workflow Groups catalog and .pmgroup.json files all use it.

namespace {
const Canvas::NodeGroup *findGroup(const Canvas::CanvasScene &scene, uint64_t id) {
    for (const auto &group : scene.groups())
        if (group.id == id)
            return &group;
    return nullptr;
}
} // namespace

bool CanvasWidget::isGroupPayload(const QByteArray &payload) {
    const auto root = QJsonDocument::fromJson(payload).object();
    return root["group"].isObject() && root["entities"].isArray() && !root["entities"].toArray().isEmpty();
}

QByteArray CanvasWidget::groupPayload(const Canvas::NodeGroup &group) const {
    std::unordered_set<Canvas::EntityId> ids;
    for (auto id : group.members)
        if (auto entity = m_scene.getEntity(id); entity && isOnCanvas(*entity))
            ids.insert(id);
    if (ids.empty())
        return {};
    auto root = QJsonDocument::fromJson(Serialization::SceneSerializer::serializeToByteArray(m_scene, {})).object();
    QJsonArray entities, connections;
    for (const auto &value : root["entities"].toArray())
        if (ids.contains(static_cast<Canvas::EntityId>(value.toObject()["id"].toInteger())))
            entities.append(value);
    for (const auto &value : root["connections"].toArray()) {
        const auto c = value.toObject();
        if (ids.contains(static_cast<Canvas::EntityId>(c["fromNodeId"].toInteger())) &&
            ids.contains(static_cast<Canvas::EntityId>(c["toNodeId"].toInteger())))
            connections.append(value);
    }
    root["entities"] = entities;
    root["connections"] = connections;
    root.remove("camera");
    root.remove("groups");
    root["group"] = QJsonObject{{"title", QString::fromStdString(group.title)}};
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool CanvasWidget::insertGroupPayload(const QByteArray &payload, std::optional<Canvas::Point2D> center) {
    if (!isGroupPayload(payload))
        return false;
    const auto root = QJsonDocument::fromJson(payload).object();
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const auto &value : root["entities"].toArray()) {
        const auto e = value.toObject();
        const float x = float(e["x"].toDouble()), y = float(e["y"].toDouble());
        minX = std::min(minX, x);
        minY = std::min(minY, y);
        maxX = std::max(maxX, x + float(e["width"].toDouble()));
        maxY = std::max(maxY, y + float(e["height"].toDouble()));
    }
    float dx = 50.f, dy = 50.f;
    if (center) {
        dx = center->x - (minX + maxX) * .5f;
        dy = center->y - (minY + maxY) * .5f;
    }
    finishInNodeTextEdit();
    auto created = Serialization::SceneSerializer::pasteFromByteArray(payload, m_scene, dx, dy);
    if (created.empty())
        return false;
    Canvas::NodeGroup group;
    group.id = m_scene.generateGroupId();
    group.title = root["group"].toObject()["title"].toString(I18n::text("Group %1").arg(group.id)).toStdString();
    for (const auto &entity : created)
        group.members.push_back(entity->getId());
    auto before = m_scene.groups(), after = before;
    after.push_back(std::move(group));
    auto command = std::make_unique<Commands::CompositeCommand>("Insert Group");
    command->add(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(created)));
    command->add(std::make_unique<Commands::SetGroupsCommand>(&m_scene, std::move(before), std::move(after), "Insert Group"));
    m_commandHistory.executeCommand(std::move(command));
    m_scene.clearSelection();
    update();
    return true;
}

void CanvasWidget::copyGroup(uint64_t groupId) {
    const auto *group = findGroup(m_scene, groupId);
    const auto payload = group ? groupPayload(*group) : QByteArray{};
    if (payload.isEmpty())
        return;
    QApplication::clipboard()->setText(QString::fromUtf8(payload));
    emit statusMessageChanged("Copied group to clipboard");
}

void CanvasWidget::duplicateGroup(uint64_t groupId) {
    const auto *group = findGroup(m_scene, groupId);
    if (group && insertGroupPayload(groupPayload(*group)))
        emit statusMessageChanged("Duplicated group");
}

void CanvasWidget::saveGroupToCatalog(uint64_t groupId) {
    const auto *group = findGroup(m_scene, groupId);
    const auto payload = group ? groupPayload(*group) : QByteArray{};
    if (payload.isEmpty())
        return;
    const auto nodes = QJsonDocument::fromJson(payload).object()["entities"].toArray().size();
    auto &catalog = Services::PromptLibrary::workflowGroups();
    const auto id = catalog.add(QString::fromStdString(group->title), QString::fromUtf8(payload), {}, false,
                                QJsonObject{{"workflowGroup", true},
                                            {"icon", "🧩"},
                                            {"description", I18n::text("Workflow group · %1 nodes").arg(nodes)}});
    emit statusMessageChanged(id.isEmpty() ? catalog.error() : QString("Saved group to the Workflow Groups catalog"));
}

void CanvasWidget::saveGroupToDisk(uint64_t groupId) {
    const auto *group = findGroup(m_scene, groupId);
    const auto payload = group ? groupPayload(*group) : QByteArray{};
    if (payload.isEmpty())
        return;
    auto name = QString::fromStdString(group->title).trimmed();
    name.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
    const auto path = QFileDialog::getSaveFileName(
        this, I18n::text("Save Group"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/" + name + ".pmgroup.json",
        I18n::text("Prompt Modifier Group (*.pmgroup.json);;JSON (*.json)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        file.write(QJsonDocument::fromJson(payload).toJson(QJsonDocument::Indented)) < 0) {
        emit statusMessageChanged("Could not save group: " + file.errorString());
        return;
    }
    emit statusMessageChanged("Saved group to " + QFileInfo(path).fileName());
}

bool CanvasWidget::groupDetachPress(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    // Holding Ctrl+Alt switches the Edit tool to Reroute; a grouped node's header still wins.
    // Alt alone on a nodeless image or text frame pulls it out the same way (anywhere on it).
    constexpr auto chord = Qt::ControlModifier | Qt::AltModifier;
    if (event->button() != Qt::LeftButton)
        return false;
    const auto mods = event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
    const auto hit = m_scene.hitTest(worldPos.x, worldPos.y);
    std::shared_ptr<Canvas::CanvasEntity> entity;
    if (mods == chord) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hit);
        if (node && !node->isHosted() && worldPos.y - node->getBounds().y <= node->getHeaderHeight())
            entity = node;
    } else if (mods == Qt::AltModifier) {
        if (std::dynamic_pointer_cast<Canvas::ImageEntity>(hit) ||
            (hit && hit->getType() == Canvas::EntityType::Rectangle))
            entity = hit;
    }
    if (!entity)
        return false;
    // A rectangle mark that is not a member itself but sticks to a member image pulls that image out.
    if (entity->getType() == Canvas::EntityType::Rectangle && !m_scene.groupOf(entity->getId())) {
        const auto mark = std::static_pointer_cast<Canvas::RectangleEntity>(entity);
        entity = mark->attachedId ? m_scene.getEntity(mark->attachedId) : nullptr;
        if (!entity)
            return false;
    }
    if (!m_scene.groupOf(entity->getId()))
        return false;
    const bool isNode = bool(std::dynamic_pointer_cast<Canvas::NodeEntity>(entity));
    finishInNodeTextEdit();
    // An image leaves together with every rectangle mark attached to it.
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> pulled{entity};
    if (entity->getType() == Canvas::EntityType::Image)
        for (const auto markId : m_scene.rectangles())
            if (const auto mark = std::static_pointer_cast<Canvas::RectangleEntity>(m_scene.getEntity(markId));
                mark && mark->attachedId == entity->getId())
                pulled.push_back(mark);
    std::unordered_set<Canvas::EntityId> pulledIds;
    for (const auto &item : pulled)
        pulledIds.insert(item->getId());
    // They leave their group right away, so the frame lets go of them while they are dragged.
    m_groupsBeforeGesture = m_scene.groups();
    auto groups = m_scene.groups();
    removeMembers(groups, pulledIds);
    m_scene.setGroups(std::move(groups));
    m_scene.clearSelection();
    m_draggingInitialPositions.clear();
    for (const auto &item : pulled) {
        m_scene.select(item->getId(), false);
        m_scene.bringToFront(item->getId());
        m_draggingInitialPositions.push_back({item->getId(), {item->getBounds().x, item->getBounds().y}});
    }
    m_isDraggingEntities = true;
    m_dragStartWorldPos = worldPos;
    setCursor(Qt::ClosedHandCursor);
    emit statusMessageChanged(isNode ? "Removed node from group" : "Removed from group");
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
        Rendering::GroupFrameView view{*rect, group.id == m_groupDropTargetId || group.id == m_groupDragId};
        if (const QColor tone(QString::fromStdString(group.color)); !group.color.empty() && tone.isValid()) {
            view.tinted = true;
            view.r = float(tone.redF());
            view.g = float(tone.greenF());
            view.b = float(tone.blueF());
        }
        frame.groupFrames.push_back(view);
        const auto header = Groups::header(*rect);
        const auto title = QString::fromStdString(group.title);
        const auto strip = Groups::buttonStrip(*rect);
        const auto leftStrip = Groups::leftStrip(*rect);
        const float hs = Groups::headerScale();
        const int hsKey = int(hs * 16.f);
        const bool showButtons = !Groups::simpleMode() && strip.x > leftStrip.right() + 60.f;
        const float titleLeft = showButtons ? leftStrip.right() + 8.f * hs : header.x + 12.f;
        const float titleRoom = (showButtons ? strip.x : header.right()) - titleLeft - 8.f;
        const Canvas::Rect titleRect{titleLeft, header.y, std::clamp(titleRoom, 24.f, 480.f), header.height};
        const auto titleKey = "node_tex_group_title_" + std::to_string(qHash(title)) + "_" +
                              std::to_string(int(titleRect.width)) + "_" + std::to_string(int(titleRect.height)) + "_" +
                              std::to_string(hsKey) + "_" + std::to_string(scale) + "_" + theme;
        ensureTexture(textures, titleKey, [&] {
            auto image = canvasImage({titleRect.width, titleRect.height}, scale);
            QPainter p(&image);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.scale(scale, scale);
            p.setFont(uiFont(16.f * hs, true));
            p.setPen(UI::Theme::color(255, 255, 255));
            p.drawText(QRectF(0, 0, titleRect.width, titleRect.height), Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(title, Qt::ElideRight, int(titleRect.width)));
            return image;
        });
        frame.groupLabels.push_back({titleRect, titleKey, 1.f});
        if (group.grouping && !group.collapsed && Groups::toolbarVisible()) {
            const auto bar = Groups::toolbarRect(*rect);
            const int hoveredTool = group.id == m_groupHoverId && m_groupHoverButton >= Groups::buttonCount
                                        ? m_groupHoverButton - Groups::buttonCount : -1;
            const bool canUndo = m_commandHistory.canUndo(), canRedo = m_commandHistory.canRedo();
            const auto toolKey = "node_tex_group_tools_" + std::to_string(hoveredTool) + std::to_string(canUndo) + std::to_string(canRedo) + "_" + std::to_string(hsKey) + "_" + std::to_string(scale) + "_" + theme;
            ensureTexture(textures, toolKey, [&] {
                auto image = canvasImage({bar.width, bar.height}, scale);
                QPainter p(&image);
                p.setRenderHint(QPainter::Antialiasing);
                p.scale(scale * hs, scale * hs); // draw in unscaled layout units
                const Canvas::Rect bar1{bar.x / hs, bar.y / hs, bar.width / hs, bar.height / hs};
                p.setPen(QPen(UI::Theme::color(44, 64, 90, 220), 1.0));
                p.setBrush(UI::Theme::color(15, 23, 42, 200));
                p.drawRoundedRect(QRectF(.5, .5, bar1.width - 1, bar1.height - 1), 6, 6);
                for (int i = 0; i < Groups::toolCount; ++i) {
                    const auto b = Groups::toolbarButton(*rect, i);
                    const QRectF box((b.x - bar.x) / hs, (b.y - bar.y) / hs, b.width / hs, b.height / hs);
                    if (i == hoveredTool) {
                        p.setPen(Qt::NoPen);
                        p.setBrush(UI::Theme::button(QColor(22, 62, 96)));
                        p.drawRoundedRect(box, 4, 4);
                    }
                    const bool enabled = i == 0 ? canUndo : i == 1 ? canRedo : true;
                    p.setPen(!enabled ? UI::Theme::color(62, 82, 106)
                             : i == hoveredTool ? QColor(Qt::white) : UI::Theme::icon(UI::Theme::color(176, 198, 224)));
                    if (i < 2)
                        paintHistoryIcon(p, i == 1, box);
                    else if (i < 8)
                        paintAlignIcon(p, i - 2, box);
                    else
                        paintSpacingIcon(p, i % 2 == 1, i >= 10, box);
                }
                return image;
            });
            frame.groupLabels.push_back({bar, toolKey, 1.f});
        }
        if (group.palette && !group.collapsed && Groups::toolbarVisible()) {
            const bool raised = group.grouping;
            const auto bar = Groups::paletteRect(*rect, raised);
            const int hoveredSwatch = group.id == m_groupHoverId && m_groupHoverButton >= Groups::buttonCount + Groups::toolCount
                                          ? m_groupHoverButton - Groups::buttonCount - Groups::toolCount : -1;
            const auto paletteKey = "node_tex_group_palette_" + std::to_string(hoveredSwatch) + "_" + group.color + "_" + std::to_string(hsKey) + "_" + std::to_string(scale) + "_" + theme;
            ensureTexture(textures, paletteKey, [&] {
                auto image = canvasImage({bar.width, bar.height}, scale);
                QPainter p(&image);
                p.setRenderHint(QPainter::Antialiasing);
                p.scale(scale * hs, scale * hs);
                const Canvas::Rect bar1{bar.x / hs, bar.y / hs, bar.width / hs, bar.height / hs};
                p.setPen(QPen(UI::Theme::color(44, 64, 90, 220), 1.0));
                p.setBrush(UI::Theme::color(15, 23, 42, 200));
                p.drawRoundedRect(QRectF(.5, .5, bar1.width - 1, bar1.height - 1), 6, 6);
                for (int i = 0; i < Groups::paletteCount; ++i) {
                    const auto b = Groups::paletteButton(*rect, i, raised);
                    const QRectF box((b.x - bar.x) / hs, (b.y - bar.y) / hs, b.width / hs, b.height / hs);
                    const bool current = group.color == Groups::paletteColor(i);
                    if (current || i == hoveredSwatch) {
                        p.setPen(QPen(current ? QColor(Qt::white) : UI::Theme::color(148, 163, 184), 1.5));
                        p.setBrush(Qt::NoBrush);
                        p.drawEllipse(box.center(), 9.5, 9.5);
                    }
                    p.setPen(Qt::NoPen);
                    if (i == 0) { // theme default: the accent colour with a slash
                        p.setBrush(UI::Theme::primary());
                        p.drawEllipse(box.center(), 7.0, 7.0);
                        p.setPen(QPen(UI::Theme::color(15, 23, 42), 1.6, Qt::SolidLine, Qt::RoundCap));
                        p.drawLine(box.center() + QPointF(-4.5, 4.5), box.center() + QPointF(4.5, -4.5));
                    } else {
                        p.setBrush(QColor(Groups::paletteColor(i)));
                        p.drawEllipse(box.center(), 7.0, 7.0);
                    }
                }
                return image;
            });
            frame.groupLabels.push_back({bar, paletteKey, 1.f});
        }
        if (!showButtons)
            continue;
        const int hovered = group.id == m_groupHoverId ? m_groupHoverButton : -1;
        const auto addStrip = [&](const Canvas::Rect &stripRect, int first, int last) {
            const auto stripKey = "node_tex_group_actions_" + std::to_string(first) + "_" + std::to_string(hovered) + std::to_string(group.collapsed) + std::to_string(group.grouping) + std::to_string(group.locked) + std::to_string(group.palette) + "_" + std::to_string(hsKey) + "_" + std::to_string(scale) + "_" + theme;
            ensureTexture(textures, stripKey, [&] {
                auto image = canvasImage({stripRect.width, stripRect.height}, scale);
                QPainter p(&image);
                p.setRenderHint(QPainter::Antialiasing);
                p.scale(scale, scale);
                for (int i = first; i <= last; ++i) {
                    const auto b = Groups::button(*rect, i);
                    const QRectF box(b.x - stripRect.x, 0, b.width, b.height);
                    const bool lit = i == hovered || (i == int(Groups::Button::Grouping) && group.grouping) ||
                                     (i == int(Groups::Button::Lock) && group.locked) ||
                                     (i == int(Groups::Button::Palette) && group.palette);
                    if (lit) {
                        p.setPen(Qt::NoPen);
                        p.setBrush(UI::Theme::button(QColor(22, 62, 96)));
                        p.drawRoundedRect(box.adjusted(1, 1, -1, -1), 6, 6);
                    }
                    p.setPen(QPen(lit ? QColor(Qt::white) : UI::Theme::icon(UI::Theme::color(209, 213, 219)),
                                  1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                    p.save();
                    p.translate(box.center());
                    p.scale(hs, hs);
                    p.translate(-box.center());
                    paintGroupButtonIcon(p, Groups::Button(i), box, i == int(Groups::Button::Collapse) ? group.collapsed : i == int(Groups::Button::Lock) ? group.locked : false);
                    p.restore();
                }
                return image;
            });
            frame.groupLabels.push_back({stripRect, stripKey, 1.f});
        };
        addStrip(leftStrip, 0, Groups::leftButtonCount - 1);
        addStrip(strip, Groups::leftButtonCount, Groups::buttonCount - 1);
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
        // Muted dark blue like the app buttons; the active-tab blue on hover.
        p.setBrush(UI::Theme::button(hover == 0 ? QColor(0, 125, 165) : QColor(20, 36, 56)));
        p.drawRoundedRect(QRectF(0, 0, r.width, r.height), 6, 6);
        const QColor createInk = hover == 0 ? QColor(Qt::white) : UI::Theme::icon(UI::Theme::color(190, 210, 232));
        paintGroupIcon(p, QRectF(16, (r.height - 16) * .5, 16, 16), createInk);
        p.setFont(uiFont(13.f, true));
        p.setPen(createInk);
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
        for (int i = 0; i < kPanelButtons; ++i) {
            const auto b = panel->buttons[i];
            const QRectF button(b.x - r.x, b.y - r.y, b.width, b.height);
            const bool enabled = i == 0 ? canUndo : i == 1 ? canRedo : true;
            const bool active = enabled && hover == i + 1;
            if (active) {
                p.setPen(Qt::NoPen);
                p.setBrush(UI::Theme::button(QColor(22, 62, 96)));
                p.drawRoundedRect(button, 5, 5);
            }
            p.setPen(!enabled  ? UI::Theme::color(62, 82, 106)
                     : active ? QColor(Qt::white)
                              : UI::Theme::icon(UI::Theme::color(176, 198, 224)));
            if (i < 2)
                paintHistoryIcon(p, i == 1, button);
            else if (i < 8)
                paintAlignIcon(p, i - 2, button);
            else if (i < 12)
                paintSpacingIcon(p, i % 2 == 1, i >= 10, button);
            else
                paintOptimizeIcon(p, button);
            if (i == 1 || i == 4 || i == 7 || i == 9 || i == 11) { // separators between the button groups
                p.setPen(QPen(UI::Theme::color(44, 64, 90), 1));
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
