#include "CanvasWidgetSupport.h"
#include "NodeHostWindow.h"
#include "app/MainWindow.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/GlassAppearance.h"
#include "app/ToolbarStyle.h"
#include <QCursor>
#include <QScopedValueRollback>
#include <QGuiApplication>
#include <QScreen>

namespace UI {
using Canvas::DockSlot;
namespace Hosting = Canvas::NodeHosting;

namespace {
constexpr float kLeftInset = 92.f, kRightInset = 24.f, kBottomInset = 100.f;

// Raster once per visual state; the "node_tex_" prefix puts the cards under the card cache budget.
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

// Miniature of the slot inside a screen frame, as on the original dock buttons.
void paintSlotIcon(QPainter &p, DockSlot slot, QRectF frame, QColor color) {
    p.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 120), 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(frame, 2.5, 2.5);
    const auto inner = frame.adjusted(2.5, 2.5, -2.5, -2.5);
    auto r = Hosting::slotRect(slot, {float(inner.x()), float(inner.y()), float(inner.width()), float(inner.height())});
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(r.x, r.y, r.width, r.height), 1.5, 1.5);
}
} // namespace

std::vector<std::shared_ptr<Canvas::NodeEntity>> CanvasWidget::hostedNodes() const {
    std::vector<std::shared_ptr<Canvas::NodeEntity>> nodes;
    for (const auto &[id, entity] : m_scene.getAllEntities())
        if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity); node && node->isHosted())
            nodes.push_back(node);
    std::sort(nodes.begin(), nodes.end(), [](const auto &a, const auto &b) { return a->getZOrder() < b->getZOrder(); });
    return nodes;
}

Canvas::Rect CanvasWidget::dockArea() const {
    const auto inset = property("dockTopInset");
    const float top = (inset.isValid() ? inset.toFloat() : 84.f) + 12.f;
    // Modern tool panels sit on the window edge and are narrow, so docked nodes start much closer to them.
    const float left = UI::ToolbarStyle::modern ? 44.f : kLeftInset;
    return {left, top, std::max(240.f, float(width()) - left - kRightInset),
            std::max(160.f, float(height()) - top - kBottomInset)};
}

namespace {
bool anchoredRight(DockSlot slot) {
    return slot == DockSlot::Right || slot == DockSlot::TopRight || slot == DockSlot::BottomRight || slot == DockSlot::Q4;
}
bool anchoredBottom(DockSlot slot) { return slot == DockSlot::BottomLeft || slot == DockSlot::BottomRight; }
} // namespace

Canvas::Rect CanvasWidget::dockTargetRect(const Canvas::NodeEntity &node) const {
    // The slot's rectangle, resized by the user from its free edges (dock_w/dock_h) and kept
    // against the canvas side it is docked to.
    // A focused node covers the whole window, over the (hidden) header and toolbars.
    const auto area = node.getId() == m_focusNodeId ? Canvas::Rect{0.f, 0.f, float(width()), float(height())} : dockArea();
    auto rect = Hosting::slotRect(node.dockSlot(), area);
    const auto width = QString::fromStdString(node.getProperty("dock_w")), height = QString::fromStdString(node.getProperty("dock_h"));
    if (!width.isEmpty()) {
        const float w = std::clamp(width.toFloat(), 240.f, area.width);
        if (anchoredRight(node.dockSlot()))
            rect.x = rect.right() - w;
        rect.width = w;
    }
    if (!height.isEmpty()) {
        const float h = std::clamp(height.toFloat(), 160.f, area.height);
        if (anchoredBottom(node.dockSlot()))
            rect.y = rect.bottom() - h;
        rect.height = h;
    }
    return rect;
}

Canvas::Rect CanvasWidget::dockedScreenRect(const Canvas::NodeEntity &node) const {
    const auto rect = dockTargetRect(node);
    return {rect.x, rect.y, node.getBounds().width, node.getBounds().height};
}

Qt::Edges CanvasWidget::dockResizeEdges(const Canvas::NodeEntity &node, QPointF pos) const {
    // Only the edges facing the canvas resize; the others stay against the dock area.
    constexpr float band = 6.f;
    const auto r = dockedScreenRect(node);
    const float x = float(pos.x()), y = float(pos.y());
    if (x < r.x - band || x > r.right() + band || y < r.y - band || y > r.bottom() + band)
        return {};
    const bool right = anchoredRight(node.dockSlot()), bottom = anchoredBottom(node.dockSlot());
    Qt::Edges edges;
    if (std::abs(x - (right ? r.x : r.right())) <= band)
        edges |= right ? Qt::LeftEdge : Qt::RightEdge;
    if (std::abs(y - (bottom ? r.y : r.bottom())) <= band)
        edges |= bottom ? Qt::TopEdge : Qt::BottomEdge;
    return edges;
}

std::shared_ptr<Canvas::NodeEntity> CanvasWidget::dockResizeAt(QPointF pos, Qt::Edges *edges) const {
    const auto nodes = hostedNodes();
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
        if ((*it)->dockSlot() == DockSlot::None)
            continue;
        if (const auto found = dockResizeEdges(**it, pos)) {
            *edges = found;
            return *it;
        }
        // A panel above covers the edges of the panels below it.
        if (dockedScreenRect(**it).contains(float(pos.x()), float(pos.y())))
            return nullptr;
    }
    return nullptr;
}

void CanvasWidget::dockPanelCommand(const std::shared_ptr<Canvas::NodeEntity> &node, int command) {
    if (!node || node->dockSlot() == DockSlot::None)
        return;
    const auto slot = node->dockSlot();
    if (command == 0 || command == 1) {
        // Step through the quarter columns, as the React dock header did.
        const DockSlot quarters[] = {DockSlot::Q1, DockSlot::Q2, DockSlot::Q3, DockSlot::Q4};
        int index = int(std::find(std::begin(quarters), std::end(quarters), slot) - std::begin(quarters));
        if (index == 4)
            index = anchoredRight(slot) ? 3 : 0;
        const int next = std::clamp(index + (command == 0 ? -1 : 1), 0, 3);
        if (quarters[next] != slot)
            dockNode(node, quarters[next]);
    } else if (command == 2 || command == 3) {
        dockNode(node, command == 2 ? DockSlot::Left : DockSlot::Right);
    } else if (command == 5) {
        if (node->getId() == m_focusNodeId)
            exitNodeFocus();
        else
            enterNodeFocus(node);
    } else if (command == 4) {
        if (node->getId() == m_focusNodeId) { // leave the focus, keep the panel maximized in the window
            exitNodeFocus(false);
            return;
        }
        if (slot == DockSlot::Full) {
            const auto previous = Hosting::slotFromKey(QString::fromStdString(node->getProperty("dock_previous")));
            dockNode(node, previous == DockSlot::None || previous == DockSlot::Full ? DockSlot::Left : previous);
        } else {
            node->setProperty("dock_previous", Hosting::slotKey(slot).toStdString());
            dockNode(node, DockSlot::Full);
        }
    }
}

NodeHostWindow *CanvasWidget::hostWindowFor(Canvas::EntityId id) const {
    for (auto *window : m_hostWindows)
        if (window->nodeId() == id)
            return window;
    return nullptr;
}

QPointF CanvasWidget::hostOrigin(const Canvas::NodeEntity &node) const {
    if (node.isInWindow()) {
        if (auto *window = hostWindowFor(node.getId()))
            return mapFromGlobal(window->mapToGlobal(QPoint()));
        return {};
    }
    const auto rect = dockedScreenRect(node);
    return {rect.x, rect.y};
}

Canvas::CanvasCamera CanvasWidget::hostCamera(const Canvas::NodeEntity &node, QPointF origin) const {
    // 100% zoom with the node's top-left corner at `origin` in canvas pixels.
    Canvas::CanvasCamera camera;
    const auto &b = node.getBounds();
    camera.setPosition(b.x - float(origin.x()) + float(width()) * .5f, b.y - float(origin.y()) + float(height()) * .5f);
    return camera;
}

Canvas::CanvasCamera CanvasWidget::cameraForNode(const Canvas::NodeEntity &node) const {
    if (node.getId() == m_hostScopeId)
        return m_camera;
    if (node.isHosted())
        return hostCamera(node, hostOrigin(node));
    return m_hostScopeId ? m_hostCanvasCamera : m_camera;
}

std::shared_ptr<Canvas::NodeEntity> CanvasWidget::dockedNodeAt(QPointF canvasPos) const {
    const auto nodes = hostedNodes();
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)
        if ((*it)->dockSlot() != DockSlot::None &&
            dockedScreenRect(**it).contains(float(canvasPos.x()), float(canvasPos.y())))
            return *it;
    return nullptr;
}

std::shared_ptr<Canvas::NodeEntity> CanvasWidget::ghostAt(const Canvas::Point2D &world) const {
    const auto nodes = hostedNodes();
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)
        if ((*it)->ghostBounds().contains(world.x, world.y))
            return *it;
    return nullptr;
}

std::vector<std::shared_ptr<Canvas::CanvasEntity>> CanvasWidget::queryWithGhosts(const Canvas::Rect &rect) const {
    auto result = m_scene.queryInRect(rect);
    if (m_hostScopeId)
        return result;
    for (const auto &node : hostedNodes()) {
        auto ghost = node->ghostBounds();
        ghost = {ghost.x - 24.f, ghost.y, ghost.width + 48.f, ghost.height};
        if (ghost.intersects(rect))
            result.push_back(node);
    }
    return result;
}

void CanvasWidget::dockNode(const std::shared_ptr<Canvas::NodeEntity> &node, DockSlot slot) {
    if (!node || slot == DockSlot::None || node->getKind() == Canvas::NodeKind::RerouteDot)
        return;
    if (m_textController.isActive() && m_textController.getActiveNodeId() == node->getId())
        finishInNodeTextEdit();
    if (node->isCollapsed())
        node->setCollapsed(false);
    node->setHosting(slot, false, node->isHosted() ? node->restoreBounds() : node->getBounds());
    node->setProperty("dock_w", ""); // a new slot starts at its own size
    node->setProperty("dock_h", "");
    m_scene.select(node->getId(), true);
    m_scene.bringToFront(node->getId());
    layoutHostedNodes();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(I18n::text("Node docked") + ": " + I18n::text(Hosting::slotTitle(slot)));
    update();
}

void CanvasWidget::detachNodeToWindow(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->isInWindow() || node->getKind() == Canvas::NodeKind::RerouteDot)
        return;
    if (m_textController.isActive() && m_textController.getActiveNodeId() == node->getId())
        finishInNodeTextEdit();
    if (node->isCollapsed())
        node->setCollapsed(false);
    node->setHosting(DockSlot::None, true, node->isHosted() ? node->restoreBounds() : node->getBounds());
    layoutHostedNodes();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    if (auto *window = hostWindowFor(node->getId())) {
        window->raise();
        window->activateWindow();
    }
    emit statusMessageChanged(I18n::text("Node detached into a separate mini-app window"));
    update();
}

void CanvasWidget::enterNodeFocus(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getKind() == Canvas::NodeKind::RerouteDot)
        return;
    if (m_focusNodeId)
        exitNodeFocus(false);
    if (node->isInWindow())
        returnNodeToCanvas(node);
    m_focusFromSlot = node->dockSlot() == DockSlot::None ? QString() : Hosting::slotKey(node->dockSlot());
    m_focusNodeId = node->getId();
    node->setProperty("dock_focus", "1");
    dockNode(node, DockSlot::Full);
    if (auto *mw = qobject_cast<App::MainWindow *>(window()))
        mw->setNodeFocusMode(true);
    layoutHostedNodes();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::exitNodeFocus(bool restoreSlot) {
    if (!m_focusNodeId)
        return;
    const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_focusNodeId));
    m_focusNodeId = 0;
    if (auto *mw = qobject_cast<App::MainWindow *>(window()))
        mw->setNodeFocusMode(false);
    if (node) {
        node->setProperty("dock_focus", "");
        if (restoreSlot) {
            const auto previous = Hosting::slotFromKey(m_focusFromSlot);
            if (previous == DockSlot::None || previous == DockSlot::Full)
                returnNodeToCanvas(node);
            else
                dockNode(node, previous);
        }
        layoutHostedNodes();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    }
    update();
}

void CanvasWidget::returnNodeToCanvas(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || !node->isHosted())
        return;
    if (node->getId() == m_focusNodeId) { // the focus ends with the panel
        m_focusNodeId = 0;
        node->setProperty("dock_focus", "");
        if (auto *mw = qobject_cast<App::MainWindow *>(window()))
            mw->setNodeFocusMode(false);
    }
    if (m_textController.isActive() && m_textController.getActiveNodeId() == node->getId())
        finishInNodeTextEdit();
    const auto restore = node->restoreBounds();
    node->clearHosting();
    m_scene.updateEntityBounds(node->getId(), restore);
    m_scene.bringToFront(node->getId());
    layoutHostedNodes();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(I18n::text("Node returned to the canvas"));
    update();
}

void CanvasWidget::hostWindowCommand(const std::shared_ptr<Canvas::NodeEntity> &node, int command) {
    auto *window = node ? hostWindowFor(node->getId()) : nullptr;
    if (!window)
        return;
    auto *display = window->screen();
    if (command == 0) {
        // The same three presets as the main window, kept on the window's screen.
        const QSize sizes[] = {QSize(1024, 768), QSize(1920, 1080), QSize(960, 1080)};
        const int index = window->property("windowSizePreset").toInt() % 3;
        window->setProperty("windowSizePreset", (index + 1) % 3);
        const auto area = display ? display->availableGeometry() : QRect(0, 0, 1920, 1080);
        const QSize size = sizes[index].boundedTo(area.size());
        window->setGeometry(area.x() + (area.width() - size.width()) / 2, area.y() + (area.height() - size.height()) / 2,
                            size.width(), size.height());
    } else {
        // Step through the halves of all screens, left to right, like the main window.
        const int direction = command == 1 ? -1 : 1;
        auto screens = QGuiApplication::screens();
        std::sort(screens.begin(), screens.end(), [](QScreen *a, QScreen *b) {
            const auto ga = a->geometry(), gb = b->geometry();
            return ga.x() != gb.x() ? ga.x() < gb.x() : ga.y() < gb.y();
        });
        QList<QRect> halves;
        int currentScreen = 0;
        for (auto *candidate : screens) {
            if (candidate == display)
                currentScreen = int(halves.size()) / 2;
            const auto area = candidate->availableGeometry();
            halves.append(QRect(area.x(), area.y(), area.width() / 2, area.height()));
            halves.append(QRect(area.x() + area.width() / 2, area.y(), area.width() - area.width() / 2, area.height()));
        }
        if (halves.isEmpty())
            return;
        int index = int(halves.indexOf(window->geometry()));
        index = index < 0 ? currentScreen * 2 + (direction > 0 ? 1 : 0)
                          : (index + direction + int(halves.size())) % int(halves.size());
        window->setGeometry(halves[index]);
    }
    layoutHostedNodes();
    update();
}

void CanvasWidget::layoutHostedNodes() {
    const auto nodes = hostedNodes();
    std::erase_if(m_hostSlots, [&](const auto &entry) {
        return std::none_of(nodes.begin(), nodes.end(), [&](const auto &node) { return node->getId() == entry.first; });
    });
    for (const auto &node : nodes) {
        if (node->getKind() == Canvas::NodeKind::RerouteDot) {
            node->clearHosting();
            continue;
        }
        if (node->isCollapsed())
            node->setCollapsed(false);
        // Each hosted node keeps its own empty column of the world for as long as it is hosted.
        if (!m_hostSlots.contains(node->getId())) {
            int slot = 0;
            while (std::any_of(m_hostSlots.begin(), m_hostSlots.end(), [&](const auto &e) { return e.second == slot; }))
                ++slot;
            m_hostSlots[node->getId()] = slot;
        }
        QSizeF size(node->restoreBounds().width, node->restoreBounds().height);
        if (node->dockSlot() != DockSlot::None) {
            const auto rect = dockTargetRect(*node);
            size = {rect.width, rect.height};
        } else if (auto *window = hostWindowFor(node->getId())) {
            size = window->size();
        }
        const Canvas::Rect target{Hosting::hostOrigin + Hosting::hostStride * float(m_hostSlots[node->getId()]),
                                  Hosting::hostOrigin, std::max(240.f, float(size.width())),
                                  std::max(160.f, float(size.height()))};
        const auto &b = node->getBounds();
        if (std::abs(b.x - target.x) > .5f || std::abs(b.y - target.y) > .5f ||
            std::abs(b.width - target.width) > .5f || std::abs(b.height - target.height) > .5f)
            m_scene.updateEntityBounds(node->getId(), target);
    }

    // Windows follow the scene: removed, returned or docked nodes close theirs silently.
    for (auto it = m_hostWindows.begin(); it != m_hostWindows.end();) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity((*it)->nodeId()));
        if (node && node->isInWindow()) {
            const auto title = QString::fromStdString(node->getTitle());
            if ((*it)->windowTitle() != title)
                (*it)->setWindowTitle(title);
            // The window cannot get smaller than the node can on the canvas (nor than its screen).
            const auto minimum = node->minimumSize();
            const auto screenSize = (*it)->screen() ? (*it)->screen()->availableGeometry().size() : QSize(16384, 16384);
            const QSize minimumSize = QSize(int(std::ceil(minimum.x)), int(std::ceil(minimum.y))).boundedTo(screenSize);
            if ((*it)->minimumSize() != minimumSize)
                (*it)->setMinimumSize(minimumSize);
            // The header pin keeps the window on top; SetWindowPos avoids re-creating the native window.
            const bool onTop = node->getProperty("window_on_top") == "1";
            if ((*it)->property("onTop").toBool() != onTop && (*it)->isVisible()) {
                (*it)->setProperty("onTop", onTop);
                SetWindowPos(reinterpret_cast<HWND>((*it)->winId()), onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            ++it;
            continue;
        }
        auto *window = *it;
        it = m_hostWindows.erase(it);
        window->closeSilently();
        window->deleteLater();
    }
    for (const auto &node : nodes) {
        if (!node->isInWindow() || hostWindowFor(node->getId()))
            continue;
        auto *window = new NodeHostWindow(this, node->getId());
        window->setWindowTitle(QString::fromStdString(node->getTitle()));
        const auto *screen = QGuiApplication::screenAt(QCursor::pos());
        const auto available = screen ? screen->availableGeometry() : QRect(0, 0, 1600, 900);
        const auto minimum = node->minimumSize();
        const QSize size(std::min(std::max(int(std::ceil(minimum.x)), int(node->restoreBounds().width)), available.width()),
                         std::min(std::max(int(std::ceil(minimum.y)), int(node->restoreBounds().height)), available.height()));
        QPoint position = QCursor::pos() - QPoint(size.width() / 2, 24);
        position.setX(std::clamp(position.x(), available.left(), available.right() - size.width()));
        position.setY(std::clamp(position.y(), available.top(), available.bottom() - size.height()));
        window->resize(size);
        window->move(position);
        m_hostWindows.push_back(window);
        window->show();
        // The node takes the window's size on this pass, before its first frame.
        const Canvas::Rect target{node->getBounds().x, node->getBounds().y, float(size.width()), float(size.height())};
        m_scene.updateEntityBounds(node->getId(), target);
    }
}

void CanvasWidget::closeHostWindows() {
    for (auto *window : m_hostWindows) {
        window->closeSilently();
        delete window;
    }
    m_hostWindows.clear();
}

void CanvasWidget::hostWindowResized(NodeHostWindow *window, bool settled) {
    if (!window)
        return;
    auto &renderer = m_imageRenderer->getNodeUiRenderer();
    if (settled) {
        renderer.setInteractiveResize(0);
        renderer.invalidateNode(window->nodeId());
        update();
        return;
    }
    // A 4x card with mipmaps per resize step is what made live resizing slow.
    renderer.setInteractiveResize(window->nodeId(), float(window->devicePixelRatioF()));
    if (m_rendering || !m_d3dInitialized)
        return;
    QScopedValueRollback<bool> rendering(m_rendering, true);
    layoutHostedNodes();
    renderer.beginFrame(m_camera.getZoom(), float(devicePixelRatioF()));
    renderHostWindows();
    if (renderer.hasDeferredWork())
        requestFrame();
}

void CanvasWidget::renderHostWindows() {
    if (!m_d3dInitialized || m_hostWindows.empty())
        return;
    const auto bg = UI::Theme::color(QColor::fromRgbF(0.045f, 0.060f, 0.098f));
    const float clear[4] = {float(bg.redF()), float(bg.greenF()), float(bg.blueF()), 1.f};
    for (auto *window : m_hostWindows) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(window->nodeId()));
        if (!node || !window->isVisible() || window->isMinimized())
            continue;
        const auto size = window->size();
        if (!window->swapChain().ensure(*m_d3dDevice, reinterpret_cast<HWND>(window->winId()), uint32_t(size.width()),
                                        uint32_t(size.height())))
            continue;
        window->swapChain().begin(*m_d3dDevice, clear);
        // The card outline is the window's frame: always drawn, a little heavier than on the canvas.
        Rendering::HostedNodeView view{node, {}, {0, 0, float(size.width()), float(size.height())}, 2.6f};
        const auto &b = node->getBounds();
        view.camera.setPosition(b.x + float(size.width()) * .5f, b.y + float(size.height()) * .5f);
        m_imageRenderer->renderHostedNode(view, float(size.width()), float(size.height()), &m_textController);
        window->swapChain().present();
    }
}

std::vector<CanvasWidget::DockTargetPanel> CanvasWidget::dockTargetPanels() const {
    std::vector<DockTargetPanel> panels;
    if (!m_dockDragNodeId)
        return panels;
    const auto area = dockArea();
    const auto progress = [this](int side) {
        const float t = std::clamp(float(m_dockPanelClock[side].elapsed()) / 160.f, 0.f, 1.f);
        return 1.f - (1.f - t) * (1.f - t) * (1.f - t);
    };
    if (m_dockPanelShown[0]) {
        DockTargetPanel panel{0, {}, progress(0), {}};
        float x = 6.f;
        const auto add = [&](DockSlot slot, float w, float y = 6.f, float h = 64.f) {
            panel.buttons.push_back({slot, {x, y, w, h}});
        };
        add(DockSlot::Q1, 32); x += 36;
        add(DockSlot::Q2, 32); x += 36;
        add(DockSlot::TopLeft, 48, 6, 30); add(DockSlot::BottomLeft, 48, 40, 30); x += 52;
        add(DockSlot::Left, 48); x += 52;
        add(DockSlot::Full, 64); x += 68;
        add(DockSlot::Right, 48); x += 52;
        add(DockSlot::TopRight, 48, 6, 30); add(DockSlot::BottomRight, 48, 40, 30); x += 52;
        add(DockSlot::Q3, 32); x += 36;
        add(DockSlot::Q4, 32); x += 36;
        const float w = x + 2.f;
        panel.rect = {std::round((float(width()) - w) * .5f), area.y - 4.f - (1.f - panel.opacity) * 16.f, w, 76.f};
        panels.push_back(panel);
    }
    for (int side : {1, 2}) {
        if (!m_dockPanelShown[side])
            continue;
        DockTargetPanel panel{side, {}, progress(side), {}};
        const bool left = side == 1;
        panel.buttons = {{left ? DockSlot::TopLeft : DockSlot::TopRight, {6, 6, 48, 56}},
                         {left ? DockSlot::Q1 : DockSlot::Q4, {6, 66, 48, 72}},
                         {left ? DockSlot::BottomLeft : DockSlot::BottomRight, {6, 142, 48, 56}}};
        // Modern panels hide the tools panel at the edge, so the left target sits as close as the right one.
        const float leftX = UI::ToolbarStyle::modern ? kRightInset : area.x - 8.f;
        const float x = left ? leftX - (1.f - panel.opacity) * 40.f
                             : float(width()) - kRightInset - 60.f + (1.f - panel.opacity) * 40.f;
        panel.rect = {x, std::round(area.y + (area.height - 204.f) * .5f), 60.f, 204.f};
        panels.push_back(panel);
    }
    return panels;
}

void CanvasWidget::updateDockTargets(QPoint pos) {
    const auto area = dockArea();
    const auto panels = dockTargetPanels();
    const auto overPanel = [&](int side) {
        for (const auto &panel : panels)
            if (panel.side == side &&
                Canvas::Rect{panel.rect.x - 12, panel.rect.y - 12, panel.rect.width + 24, panel.rect.height + 24}
                    .contains(float(pos.x()), float(pos.y())))
                return true;
        return false;
    };
    const bool show[3] = {pos.y() < area.y + 120.f || overPanel(0), pos.x() < (UI::ToolbarStyle::modern ? kRightInset + 80.f : area.x + 40.f) || overPanel(1),
                          pos.x() > float(width()) - kRightInset - 80.f || overPanel(2)};
    for (int side = 0; side < 3; ++side)
        if (show[side] != m_dockPanelShown[side]) {
            m_dockPanelShown[side] = show[side];
            if (show[side])
                m_dockPanelClock[side].start();
        }
    DockSlot hovered = DockSlot::None;
    for (const auto &panel : dockTargetPanels())
        for (const auto &[slot, r] : panel.buttons)
            if (Canvas::Rect{panel.rect.x + r.x, panel.rect.y + r.y, r.width, r.height}.contains(float(pos.x()), float(pos.y())))
                hovered = slot;
    m_dockHoverSlot = hovered;
    requestFrame();
}

void CanvasWidget::clearDockTargets() {
    if (!m_dockDragNodeId && m_dockHoverSlot == DockSlot::None)
        return;
    m_dockDragNodeId = 0;
    m_dockHoverSlot = DockSlot::None;
    for (auto &shown : m_dockPanelShown)
        shown = false;
    requestFrame();
}

Rendering::HostedNodeFrame CanvasWidget::buildHostedFrame() {
    Rendering::HostedNodeFrame frame;
    auto *textures = m_textureManager.get();
    const float dpr = float(devicePixelRatioF());
    const auto accent = UI::Theme::primary();
    const auto theme = std::to_string(accent.rgba()) + "_" + I18n::Controller::instance().language().toStdString();
    const auto hosted = hostedNodes();
    const float ghostScale = std::clamp(std::ceil(m_camera.getZoom() * dpr * 2.f) / 2.f, 1.f, 4.f);
    for (const auto &node : hosted) {
        const auto ghost = node->ghostBounds();
        const bool selected = node->isSelected(), hovered = node->getId() == m_ghostHoverId;
        const auto title = QString::fromStdString(node->getTitle());
        const auto badge = node->isInWindow() ? I18n::text("Mini App")
                                              : I18n::text("Docked") + " · " + I18n::text(Hosting::slotTitle(node->dockSlot()));
        const auto key = "node_tex_host_ghost_" + std::to_string(node->getId()) + "_" +
                         std::to_string(qHash(title + badge)) + "_" + std::to_string(int(ghost.height)) + "_" +
                         std::to_string(selected) + std::to_string(hovered) + "_" + std::to_string(ghostScale) + "_" + theme;
        ensureTexture(textures, key, [&] {
            auto image = canvasImage({ghost.width, ghost.height}, ghostScale);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.scale(ghostScale, ghostScale);
            const QColor tone = node->isInWindow() ? UI::Theme::color(6, 182, 212) : accent;
            const QRectF card(1, 1, ghost.width - 2, ghost.height - 2);
            p.setBrush(UI::Theme::color(11, 16, 26, 236));
            QPen border(QColor(tone.red(), tone.green(), tone.blue(), selected ? 255 : hovered ? 225 : 150),
                        selected ? 2.2 : 1.6, Qt::DashLine);
            border.setDashPattern({4, 3});
            p.setPen(border);
            p.drawRoundedRect(card, 12, 12);
            const float cy = ghost.height * .5f;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(tone.red(), tone.green(), tone.blue(), 70));
            p.drawEllipse(QPointF(18, cy), 7, 7);
            p.setBrush(tone);
            p.drawEllipse(QPointF(18, cy), 3.5, 3.5);
            const auto r = Hosting::ghostReturnButton(ghost);
            const QRectF button(r.x, r.y, r.width, r.height);
            const float textWidth = float(button.left()) - 38.f;
            p.setFont(uiFont(12.5f, true));
            p.setPen(UI::Theme::color(236, 240, 246));
            p.drawText(QRectF(32, cy - 17, textWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(title, Qt::ElideRight, int(textWidth)));
            p.setFont(uiFont(9.5f, true));
            p.setPen(tone);
            p.drawText(QRectF(32, cy + 1, textWidth, 14), Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(badge.toUpper(), Qt::ElideRight, int(textWidth)));
            p.setBrush(QColor(tone.red(), tone.green(), tone.blue(), hovered ? 60 : 36));
            p.setPen(QPen(QColor(tone.red(), tone.green(), tone.blue(), 150), 1));
            p.drawRoundedRect(button, 6, 6);
            p.setFont(uiFont(10.f, true));
            p.setPen(UI::Theme::color(220, 236, 244));
            p.drawText(button, Qt::AlignCenter, QStringLiteral("↩ ") + I18n::text("Return"));
            return image;
        });
        frame.ghosts.push_back({ghost, key, 1.f});
        frame.ghostNodes.push_back(node);
        if (node->dockSlot() != DockSlot::None)
            frame.docked.push_back({node, hostCamera(*node, hostOrigin(*node)), dockedScreenRect(*node)});
    }

    if (!m_dockDragNodeId)
        return frame;
    if (m_dockHoverSlot != DockSlot::None) {
        // Preview of the space the node will take.
        const auto target = Hosting::slotRect(m_dockHoverSlot, dockArea());
        const auto key = "node_tex_host_preview_" + std::to_string(int(target.width)) + "x" +
                         std::to_string(int(target.height)) + "_" + theme;
        ensureTexture(textures, key, [&] {
            auto image = canvasImage({target.width, target.height}, 1.f);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(QColor(accent.red(), accent.green(), accent.blue(), 38));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(1, 1, target.width - 2, target.height - 2), 14, 14);
            return image;
        });
        frame.backdrops.push_back({target, key, 1.f});
    }
    bool animating = false;
    for (const auto &panel : dockTargetPanels()) {
        animating |= panel.opacity < 1.f;
        DockSlot hovered = DockSlot::None;
        for (const auto &button : panel.buttons)
            if (button.first == m_dockHoverSlot)
                hovered = m_dockHoverSlot;
        const auto key = "node_tex_host_dock_" + std::to_string(panel.side) + "_" +
                         Hosting::slotKey(hovered).toStdString() + "_" + std::to_string(dpr) + "_" + theme +
                         (UI::GlassAppearance::flatPanels ? "_flat" : "");
        ensureTexture(textures, key, [&] {
            // Only the buttons: the panel itself is a glass/flat panel (glassPanels below).
            auto image = canvasImage({panel.rect.width, panel.rect.height}, dpr);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.scale(dpr, dpr);
            for (const auto &[slot, r] : panel.buttons) {
                const bool active = slot == hovered;
                const QRectF button = QRectF(r.x, r.y, r.width, r.height).adjusted(1, 1, -1, -1);
                // Same dark blue as the app header buttons (#142438, hover #163e60).
                p.setBrush(UI::Theme::button(active ? QColor(22, 62, 96) : QColor(20, 36, 56)));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(button, 7, 7);
                const float icon = std::min(r.width, r.height) * (slot == DockSlot::Full ? .5f : .44f);
                const QRectF frameRect(button.center().x() - icon * .5, button.center().y() - icon * .5, icon, icon);
                paintSlotIcon(p, slot, frameRect,
                              UI::Theme::icon(active ? accent.lighter(135) : UI::Theme::color(176, 186, 200)));
            }
            return image;
        });
        frame.glassPanels.push_back({panel.rect, 12.f, panel.opacity});
        frame.overlays.push_back({panel.rect, key, panel.opacity});
        if (hovered == DockSlot::None)
            continue;
        // Slot name under the hovered button (beside it on the side panels), like the original tooltip.
        const auto text = I18n::text(Hosting::slotTitle(hovered));
        const auto metrics = QFontMetricsF(uiFont(11.f, false));
        const QSizeF size(metrics.horizontalAdvance(text) + 18., 22.);
        Canvas::Rect button;
        for (const auto &[slot, r] : panel.buttons)
            if (slot == hovered)
                button = {panel.rect.x + r.x, panel.rect.y + r.y, r.width, r.height};
        Canvas::Rect label{float(button.x + button.width * .5f - size.width() * .5), panel.rect.bottom() + 6.f,
                           float(size.width()), float(size.height())};
        if (panel.side == 1)
            label = {panel.rect.right() + 8.f, button.y + button.height * .5f - 11.f, label.width, label.height};
        if (panel.side == 2)
            label = {panel.rect.x - 8.f - label.width, button.y + button.height * .5f - 11.f, label.width, label.height};
        const auto labelKey = "node_tex_host_label_" + Hosting::slotKey(hovered).toStdString() + "_" +
                              std::to_string(dpr) + "_" + theme;
        ensureTexture(textures, labelKey, [&] {
            auto image = canvasImage(size, dpr);
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            p.scale(dpr, dpr);
            p.setFont(uiFont(11.f, false));
            p.setPen(UI::Theme::color(243, 244, 246));
            p.drawText(QRectF(0, 0, size.width(), size.height()), Qt::AlignCenter, text);
            return image;
        });
        frame.glassPanels.push_back({label, 7.f, panel.opacity});
        frame.overlays.push_back({label, labelKey, panel.opacity});
    }
    if (animating)
        requestFrame();
    return frame;
}

void CanvasWidget::addHostingActions(QMenu &menu, const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node || node->getKind() == Canvas::NodeKind::RerouteDot)
        return;
    auto *dock = menu.addMenu(I18n::text("Dock Node"));
    for (auto slot : Hosting::allSlots()) {
        auto *action = dock->addAction(I18n::text(Hosting::slotTitle(slot)), [this, node, slot] { dockNode(node, slot); });
        action->setCheckable(true);
        action->setChecked(node->dockSlot() == slot);
    }
    if (!node->isInWindow())
        menu.addAction(I18n::text("Detach into separate mini-app window"), [this, node] { detachNodeToWindow(node); });
    if (node->isHosted())
        menu.addAction(I18n::text("Return to Canvas"), [this, node] { returnNodeToCanvas(node); });
}

void CanvasWidget::showGhostMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &globalPos) {
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; "
                       "font-size: 13px; padding: 4px; }"
                       "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
                       "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
                       "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }");
    addHostingActions(menu, node);
    menu.addSeparator();
    menu.addAction(I18n::text("Delete Node (Del)"), [this, node] {
        m_scene.select(node->getId(), true);
        deleteSelected();
    });
    QList<QMenu *> surfaces{&menu};
    surfaces += menu.findChildren<QMenu *>();
    for (auto *surface : surfaces) {
        surface->setStyleSheet(menu.styleSheet() + " QMenu { background: transparent; }");
        surface->setAttribute(Qt::WA_TranslucentBackground);
        applyGlassSurface(surface, 6.0f);
    }
    menu.exec(globalPos);
}

} // namespace UI
