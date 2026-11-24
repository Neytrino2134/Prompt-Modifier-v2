#include "ToolPanelSurface.h"
#include "BottomNodeDock.h"
#include "NodeDockCatalog.h"
#include <QVariantAnimation>
#include <QGraphicsOpacityEffect>
#include "ShortcutRegistry.h"

namespace UI {

void BottomNodeDock::setCatalogVisible(bool visible) {
    if(!m_catalogButton)return;
    m_catalogButton->setChecked(visible);
    m_catalogButton->setToolTip(QString(visible?"Hide Catalog (Ctrl+Space)\nShow / hide the node catalog":"Open Catalog (Ctrl+Space)\nShow / hide the node catalog"));
}

BottomNodeDock::BottomNodeDock(QWidget* parent)
    : QObject(parent) {
    setupUi(parent);
}

bool BottomNodeDock::isGroupVisible(DockGroupType group, ToolbarViewMode mode) const {
    switch (mode) {
    case ToolbarViewMode::Simple:
        return (group == DockGroupType::Catalog ||
                group == DockGroupType::General ||
                group == DockGroupType::Input ||
                group == DockGroupType::Output ||
                group == DockGroupType::AiTools ||
                group == DockGroupType::ThreeD ||
                group == DockGroupType::Games ||
                group == DockGroupType::File);

    case ToolbarViewMode::Analysis:
        return (group == DockGroupType::Catalog ||
                group == DockGroupType::General ||
                group == DockGroupType::Input ||
                group == DockGroupType::Processing ||
                group == DockGroupType::Output ||
                group == DockGroupType::AiTools ||
                group == DockGroupType::Games ||
                group == DockGroupType::File);

    case ToolbarViewMode::Video:
        return (group == DockGroupType::Catalog ||
                group == DockGroupType::General ||
                group == DockGroupType::Input ||
                group == DockGroupType::Output ||
                group == DockGroupType::AiTools ||
                group == DockGroupType::Scripts ||
                group == DockGroupType::Video ||
                group == DockGroupType::Games ||
                group == DockGroupType::File);

    case ToolbarViewMode::Characters:
        return (group == DockGroupType::Catalog ||
                group == DockGroupType::General ||
                group == DockGroupType::Input ||
                group == DockGroupType::Character ||
                group == DockGroupType::Output ||
                group == DockGroupType::AiTools ||
                group == DockGroupType::Games ||
                group == DockGroupType::File);

    case ToolbarViewMode::Full:
    default:
        return true;
    }
}

void BottomNodeDock::setViewMode(ToolbarViewMode mode) {
    m_currentMode = mode;

    for (size_t i = 0; i < m_groups.size(); ++i) {
        bool visible = isGroupVisible(m_groups[i].type, mode);
        if (m_groups[i].container) {
            m_groups[i].container->setVisible(visible);
            if (m_groups[i].container->layout()) {
                m_groups[i].container->layout()->activate();
            }
        }
        if (m_groups[i].separator) {
            bool hasNextVisible = false;
            for (size_t j = i + 1; j < m_groups.size(); ++j) {
                if (isGroupVisible(m_groups[j].type, mode)) {
                    hasNextVisible = true;
                    break;
                }
            }
            m_groups[i].separator->setVisible(visible && hasNextVisible);
        }
    }

    m_lastRowOf.clear();
    reflowGroups(m_flowBudget);

    if (m_topModeGroup) {
        auto* btn = m_topModeGroup->button(static_cast<int>(mode));
        if (btn && !btn->isChecked()) {
            const QSignalBlocker blocker(m_topModeGroup);
            btn->setChecked(true);
        }
    }

    if (m_mainDockWidget) {
        if (m_mainDockWidget->layout()) {
            m_mainDockWidget->layout()->activate();
        }
        m_mainDockWidget->adjustSize();
    }
    emit dockToggled();
}

void BottomNodeDock::toggleCompactControls() {
    m_isControlsHidden = !m_isControlsHidden;

    for (auto* btn : m_modeButtons) {
        if (btn) btn->setVisible(!m_isControlsHidden);
    }
    if (m_miniSep) {
        m_miniSep->setVisible(!m_isControlsHidden);
    }

    if (m_eyeBtn) {
        m_eyeBtn->setIcon(VectorIcons::get(
            m_isControlsHidden ? IconType::PxEyeOff : IconType::PxEye,
            11,
            m_isControlsHidden ? "#0ea5e9" : "#94a3b8",
            "#ffffff",
            "#38bdf8"
        ));
        m_eyeBtn->setToolTip(m_isControlsHidden ? "Show View Modes" : "Hide View Modes");
    }

    // Toggle category text labels in main dock
    for (auto& g : m_groups) {
        if (g.titleLabel) {
            g.titleLabel->setVisible(!m_isControlsHidden);
        }
        if (g.container && g.container->layout()) {
            g.container->layout()->activate();
        }
    }

    m_lastRowOf.clear();
    reflowGroups(m_flowBudget);
    if (m_topPillWidget) {
        if (m_topPillWidget->layout()) m_topPillWidget->layout()->activate();
        m_topPillWidget->adjustSize();
    }
    if (m_mainDockWidget) {
        if (m_mainDockWidget->layout()) m_mainDockWidget->layout()->activate();
        m_mainDockWidget->adjustSize();
    }
    emit dockToggled();
}

void BottomNodeDock::reposition(int winW, int winH, int bottomMargin) {
    if (!m_topPillWidget || !m_mainDockWidget) return;

    // Modern style: both panels sit on the window's bottom edge (square bottom corners, no margin);
    // the pin button replaces the collapse button, auto-hide is driven by hover.
    const bool modern = ToolbarStyle::modern;
    auto* pillSurface = static_cast<ToolPanelSurface*>(m_topPillWidget);
    auto* dockSurface = static_cast<ToolPanelSurface*>(m_mainDockWidget);
    pillSurface->setAttachedEdges(modern ? Qt::BottomEdge : Qt::Edges());
    dockSurface->setAttachedEdges(modern ? Qt::BottomEdge : Qt::Edges());
    m_collapseBtn->setVisible(!modern);
    m_pinBtn->setVisible(modern);
    if (modern) bottomMargin = 0;
    const int dockExt = dockSurface->edgeExt(Qt::BottomEdge), pillExt = pillSurface->edgeExt(Qt::BottomEdge);
    const int pillGap = modern ? 0 : 4;
    reflowGroups(winW - 100); // keep ~50 px free on both sides; wrap the groups onto more rows when needed

    for (auto& g : m_groups) {
        if (g.container && g.container->layout()) {
            g.container->layout()->activate();
        }
    }
    if (m_topPillWidget->layout()) m_topPillWidget->layout()->activate();
    if (m_mainDockWidget->layout()) m_mainDockWidget->layout()->activate();

    m_topPillWidget->adjustSize();
    m_mainDockWidget->adjustSize();

    QSize pillSize = m_topPillWidget->layout() ? m_topPillWidget->layout()->sizeHint() : m_topPillWidget->sizeHint();
    QSize dockSize = m_mainDockWidget->layout() ? m_mainDockWidget->layout()->sizeHint() : m_mainDockWidget->sizeHint();

    int pillW = pillSize.width();
    int pillH = pillSize.height();
    int dockW = dockSize.width();
    int dockH = dockSize.height();

    m_mainDockWidget->resize(dockW, dockH);
    m_topPillWidget->resize(pillW, pillH);

    int dockX = (winW - dockW) / 2;
    int dockY = winH - dockH - bottomMargin + dockExt;

    const int openPillY = dockY - pillH + pillExt - pillGap;
    const int closedPillY = winH - pillH - bottomMargin + pillExt;
    m_slideGeo = {dockY, openPillY, closedPillY, true};
    dockSurface->place({dockX, dockY});
    pillSurface->place({(winW - pillW) / 2, paletteHeadingHidden() ? closedPillY : openPillY});
    dockSurface->raise();
    pillSurface->raise();
    // The pill's edge extension reaches under the palette in Modern mode.
    if (modern) dockSurface->raise();

    if (m_mainDockWidget->parentWidget()) {
        m_mainDockWidget->parentWidget()->update();
    }
}

bool BottomNodeDock::paletteHeadingHidden() const {
    return m_paletteHidden;
}

// The canvas draws both snapshots while the live Qt widgets are hidden.
void BottomNodeDock::setPaletteExpanded(bool show) {
    if (!m_mainDockWidget || !m_slideGeo.valid || show != paletteHeadingHidden()) return;
    auto* dock = static_cast<ToolPanelSurface*>(m_mainDockWidget);
    auto* pill = static_cast<ToolPanelSurface*>(m_topPillWidget);
    m_paletteHidden = !show;
    m_collapseBtn->setIcon(VectorIcons::get(show ? IconType::PxChevronDown : IconType::PxChevronUp, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setToolTip(show ? "Collapse Node Palette" : "Expand Node Palette");
    const bool appearing = show && dock->isHidden() && !dock->inMotion();
    dock->beginMotion(true);
    pill->beginMotion(true);
    const QPoint dockHome(dock->placedPos().x(), m_slideGeo.dockY);
    // Palette and pill travel the same distance with the same easing, so they move as one body
    // and never overlap. The palette fades only when it would stay partly visible at the edge.
    const int travel = m_slideGeo.closedPillY - m_slideGeo.openPillY;
    const int parentH = dock->parentWidget() ? dock->parentWidget()->height() : 0;
    const bool leavesView = dockHome.y() + travel >= parentH;
    const double outOpacity = leavesView ? 1.0 : 0.0;
    const QRect dockIn(dockHome, dock->size()), dockOut(dockHome + QPoint(0, travel), dock->size());
    const QPoint pillAt(pill->placedPos().x(), show ? m_slideGeo.openPillY : m_slideGeo.closedPillY);
    if (appearing) dock->setMotionStart(dockOut, outOpacity);
    dock->place(dockHome);
    pill->place(pillAt);
    QElapsedTimer clock;
    clock.start();
    dock->runMotion(show ? dockIn : dockOut, show ? 1.0 : outOpacity, [dock, pill, show] {
        dock->endMotion();
        pill->endMotion();
        dock->setVisible(show);
        pill->show();
    }, clock);
    // The palette's completion callback restores both live widgets together.
    pill->runMotion(QRect(pillAt, pill->size()), 1.0, [] {}, clock);
}

void BottomNodeDock::tickAutoHide() {
    if (!ToolbarStyle::modern || !m_topPillWidget || !m_mainDockWidget) return;
    const auto* pill = static_cast<ToolPanelSurface*>(m_topPillWidget);
    if (!pill->isVisible() && !pill->paintsMotion()) return;
    if (!ToolbarStyle::autoHide) { setPaletteExpanded(true); return; }
    QWidget* parent = m_topPillWidget->parentWidget();
    if (!parent) return;
    const QPoint cursor = parent->mapFromGlobal(QCursor::pos());
    bool hovered = false;
    for (auto* widget : {m_topPillWidget, m_mainDockWidget}) {
        const auto* panel = static_cast<ToolPanelSurface*>(widget);
        const auto visible = panel->placedGeometry().intersected(parent->rect());
        if ((panel->isVisible() || panel->paintsMotion()) && !visible.isEmpty() &&
            visible.adjusted(-2, -2, 2, 2).contains(cursor))
            hovered = true;
    }
    if (hovered || m_pinned || ToolPanelSurface::popupOwned(m_topPillWidget) || ToolPanelSurface::popupOwned(m_mainDockWidget)) {
        m_leave.invalidate();
        setPaletteExpanded(true);
        return;
    }
    if (!m_leave.isValid()) m_leave.start();
    if (m_leave.elapsed() > 450) setPaletteExpanded(false);
}

void BottomNodeDock::setVisible(bool visible) {
    for (auto* widget : {m_topPillWidget, m_mainDockWidget})
        if (widget) static_cast<ToolPanelSurface*>(widget)->endMotion();
    if (m_topPillWidget) m_topPillWidget->setVisible(visible);
    if (m_mainDockWidget) m_mainDockWidget->setVisible(visible && !m_paletteHidden);
}

void BottomNodeDock::setupUi(QWidget* parent) {
    // 1. Top Mini Pill Switcher
    m_topPillWidget = new ToolPanelSurface(parent,10);
    m_topPillWidget->setObjectName("TopPillWidget");
    m_topPillWidget->setProperty("tooltipPlacement", "Top");
    m_topPillWidget->setAttribute(Qt::WA_StyledBackground, false);
    m_topPillWidget->setStyleSheet(
        "QWidget#TopPillWidget {"
        "  background: transparent;"
        "  border: none;"
        "  border-radius: 7px;"
        "}"
        "QPushButton {"
        "  background-color: transparent;"
        "  border: 1px solid transparent;"
        "  border-radius: 4px;"
        "  min-width: 22px;"
        "  max-width: 22px;"
        "  min-height: 20px;"
        "  max-height: 20px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QPushButton:checked {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
    );


    auto* topLayout = new QHBoxLayout(m_topPillWidget);
    topLayout->setContentsMargins(4, 2, 4, 2);
    topLayout->setSpacing(2);

    m_topModeGroup = new QButtonGroup(m_topPillWidget);
    m_topModeGroup->setExclusive(true);

    // Button 1: Full View (All Tools)
    auto* fullViewBtn = new QPushButton(m_topPillWidget);
    fullViewBtn->setIcon(VectorIcons::get(IconType::PxGrid, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    fullViewBtn->setIconSize(QSize(11, 11));
    fullViewBtn->setToolTip("Full View (All Tools)");
    fullViewBtn->setCheckable(true);
    fullViewBtn->setCursor(Qt::PointingHandCursor);
    m_topModeGroup->addButton(fullViewBtn, static_cast<int>(ToolbarViewMode::Full));
    connect(fullViewBtn, &QPushButton::clicked, this, [this]() {
        setViewMode(ToolbarViewMode::Full);
    });
    topLayout->addWidget(fullViewBtn);
    m_modeButtons.push_back(fullViewBtn);

    // Button 2: Simple View
    auto* simpleViewBtn = new QPushButton(m_topPillWidget);
    simpleViewBtn->setIcon(VectorIcons::get(IconType::PxCapsules, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    simpleViewBtn->setIconSize(QSize(11, 11));
    simpleViewBtn->setToolTip("Simple View (Catalog, General, Input, Output, AI Tools, 3D, File)");
    simpleViewBtn->setCheckable(true);
    simpleViewBtn->setChecked(true);
    simpleViewBtn->setCursor(Qt::PointingHandCursor);
    m_topModeGroup->addButton(simpleViewBtn, static_cast<int>(ToolbarViewMode::Simple));
    connect(simpleViewBtn, &QPushButton::clicked, this, [this]() {
        setViewMode(ToolbarViewMode::Simple);
    });
    topLayout->addWidget(simpleViewBtn);
    m_modeButtons.push_back(simpleViewBtn);

    // Button 3: Analysis View
    auto* analysisViewBtn = new QPushButton(m_topPillWidget);
    analysisViewBtn->setIcon(VectorIcons::get(IconType::PxSearch, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    analysisViewBtn->setIconSize(QSize(11, 11));
    analysisViewBtn->setToolTip("Analysis View (Simple + Processing)");
    analysisViewBtn->setCheckable(true);
    analysisViewBtn->setCursor(Qt::PointingHandCursor);
    m_topModeGroup->addButton(analysisViewBtn, static_cast<int>(ToolbarViewMode::Analysis));
    connect(analysisViewBtn, &QPushButton::clicked, this, [this]() {
        setViewMode(ToolbarViewMode::Analysis);
    });
    topLayout->addWidget(analysisViewBtn);
    m_modeButtons.push_back(analysisViewBtn);

    // Button 4: Video View
    auto* videoViewBtn = new QPushButton(m_topPillWidget);
    videoViewBtn->setIcon(VectorIcons::get(IconType::PxVideo, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    videoViewBtn->setIconSize(QSize(11, 11));
    videoViewBtn->setToolTip("Video View (Simple + Scripts & Video)");
    videoViewBtn->setCheckable(true);
    videoViewBtn->setCursor(Qt::PointingHandCursor);
    m_topModeGroup->addButton(videoViewBtn, static_cast<int>(ToolbarViewMode::Video));
    connect(videoViewBtn, &QPushButton::clicked, this, [this]() {
        setViewMode(ToolbarViewMode::Video);
    });
    topLayout->addWidget(videoViewBtn);
    m_modeButtons.push_back(videoViewBtn);

    // Button 5: Characters View
    auto* charViewBtn = new QPushButton(m_topPillWidget);
    charViewBtn->setIcon(VectorIcons::get(IconType::PxUser, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    charViewBtn->setIconSize(QSize(11, 11));
    charViewBtn->setToolTip("Characters View (Simple + Characters)");
    charViewBtn->setCheckable(true);
    charViewBtn->setCursor(Qt::PointingHandCursor);
    m_topModeGroup->addButton(charViewBtn, static_cast<int>(ToolbarViewMode::Characters));
    connect(charViewBtn, &QPushButton::clicked, this, [this]() {
        setViewMode(ToolbarViewMode::Characters);
    });
    topLayout->addWidget(charViewBtn);
    m_modeButtons.push_back(charViewBtn);

    m_miniSep = new QFrame(m_topPillWidget);
    m_miniSep->setFrameShape(QFrame::NoFrame);
    m_miniSep->setStyleSheet("background-color: #26354a; max-width: 1px; min-width: 1px; margin: 2px 1px; border: none;");
    topLayout->addWidget(m_miniSep);

    // Eye button: Toggle show/hide view modes
    m_eyeBtn = new QPushButton(m_topPillWidget);
    m_eyeBtn->setIcon(VectorIcons::get(IconType::PxEye, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_eyeBtn->setIconSize(QSize(11, 11));
    m_eyeBtn->setToolTip("Hide View Modes");
    m_eyeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_eyeBtn, &QPushButton::clicked, this, &BottomNodeDock::toggleCompactControls);
    topLayout->addWidget(m_eyeBtn);

    auto* collapseSep = new QFrame(m_topPillWidget);
    collapseSep->setFrameShape(QFrame::NoFrame);
    collapseSep->setStyleSheet("background-color: #26354a; max-width: 1px; min-width: 1px; margin: 2px 1px; border: none;");
    topLayout->addWidget(collapseSep);

    // Collapse toggle button
    m_collapseBtn = new QPushButton(m_topPillWidget);
    m_collapseBtn->setIcon(VectorIcons::get(IconType::PxChevronDown, 11, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setIconSize(QSize(11, 11));
    m_collapseBtn->setToolTip("Collapse Node Palette");
    m_collapseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_collapseBtn, &QPushButton::clicked, this, [this]() {
        if (m_mainDockWidget) setPaletteExpanded(paletteHeadingHidden());
    });
    topLayout->addWidget(m_collapseBtn);

    // Modern style: pin keeps the palette open while auto-hide is on.
    m_pinBtn = new QPushButton(m_topPillWidget);
    // Pinned state tints only the icon (theme accent), never the button background.
    m_pinBtn->setIconSize(QSize(11, 11));
    m_pinBtn->setCursor(Qt::PointingHandCursor);
    const auto refreshPin = [this] {
        m_pinBtn->setIcon(VectorIcons::get(IconType::PushPin, 12, m_pinned ? "#38bdf8" : "#94a3b8", "#ffffff", m_pinned ? "#38bdf8" : "#f1f5f9"));
        m_pinBtn->setToolTip(m_pinned ? "Unpin Panel\nLet the panel hide again" : "Pin Panel\nKeep the panel open while auto-hide is on");
    };
    refreshPin();
    connect(m_pinBtn, &QPushButton::clicked, this, [this, refreshPin] {
        m_pinned = !m_pinned;
        refreshPin();
    });
    m_pinBtn->setVisible(false);
    topLayout->addWidget(m_pinBtn);

    m_hoverTimer = new QTimer(this);
    m_hoverTimer->setInterval(60);
    connect(m_hoverTimer, &QTimer::timeout, this, [this]() { tickAutoHide(); });
    m_hoverTimer->start();

    // 2. Main Dock Widget
    m_mainDockWidget = new ToolPanelSurface(parent,10);
    m_mainDockWidget->setObjectName("MainDockWidget");
    m_mainDockWidget->setProperty("tooltipPlacement", "Top");
    m_mainDockWidget->setAttribute(Qt::WA_StyledBackground, false);
    m_mainDockWidget->setStyleSheet(
        "QWidget#MainDockWidget {"
        "  background: transparent;"
        "  border: none;"
        "  border-radius: 10px;"
        "}"
        "QLabel {"
        "  color: #8395ad;"
        "  font-size: 8px;"
        "  font-weight: 700;"
        "  letter-spacing: 0.8px;"
        "  text-transform: uppercase;"
        "}"
        "QPushButton {"
        "  background: #142438;"
        "  border: 1px solid transparent;"
        "  border-radius: 6px;"
        "  min-width: 28px;"
        "  max-width: 28px;"
        "  min-height: 28px;"
        "  max-height: 28px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
        "QPushButton:checked {"
        "  background: #007dbd;"
        "  border: 1px solid transparent;"
        "  color: #ffffff;"
        "}"
    );


    // Rows of groups (reflowGroups) stack here, so a narrow window wraps the groups onto new lines.
    auto* mainLayout = new QVBoxLayout(m_mainDockWidget);
    mainLayout->setContentsMargins(6, 3, 6, 4);
    mainLayout->setSpacing(2);

    // 1. CATALOG Group
    auto* searchBtn = createActionBtn(IconType::Search, "Quick Search", "Find and add a node at the cursor", "Tab");
    auto* catBtn = createActionBtn(IconType::Lines, "Open Catalog", "Show / hide the node catalog", "Ctrl+Space");
    m_catalogButton=catBtn;catBtn->setObjectName("catalogToggle");catBtn->setCheckable(true);
    ShortcutRegistry::instance().bindWidget(catBtn,"app.catalog");
    auto* histBtn = createActionBtn(IconType::Clock, "Generation History", "Open previous prompt and image generations", "Ctrl+H");
    auto* queueBtn = createActionBtn(IconType::ArchiveBox, "Task Queue", "Open active and pending generation tasks", "Ctrl+T");
    ShortcutRegistry::instance().bindWidget(histBtn,"app.history_panel");
    ShortcutRegistry::instance().bindWidget(queueBtn,"app.task_panel");
    connect(searchBtn, &QPushButton::clicked, this, &BottomNodeDock::openSearchRequested);
    connect(catBtn, &QPushButton::clicked, this, &BottomNodeDock::openCatalogRequested);
    connect(histBtn, &QPushButton::clicked, this, &BottomNodeDock::openHistoryRequested);
    connect(queueBtn, &QPushButton::clicked, this, &BottomNodeDock::openQueueRequested);
    addGroupWithSeparator(DockGroupType::Catalog, "Catalog", {searchBtn, catBtn, histBtn, queueBtn}, mainLayout);
    // 2-11. Node groups: one shared list (NodeDockCatalog) feeds the dock and the Tab pie menu.
    for (const auto& group : dockNodeGroups()) {
        QList<QWidget*> buttons;
        for (const auto& node : group.nodes)
            buttons << createNodeBtn(node.icon, QString::fromUtf8(node.title), node.kind,
                                     QString::fromUtf8(node.description), QString::fromUtf8(node.shortcut));
        addGroupWithSeparator(group.type, QString::fromUtf8(group.title), buttons, mainLayout);
    }

    // 12. FILE Group
    auto* saveBtn = createActionBtn(IconType::Save, "Save Project As", "Save the whole project (all canvases) to a file", "Ctrl+Shift+S");
    auto* saveCanvasBtn = createActionBtn(IconType::Save, "Save Canvas As", "Save only the active canvas and its content", "Ctrl+Alt+Shift+S");
    auto* openBtn = createActionBtn(IconType::Folder, "Open Project / Canvas", "A project replaces the current one; a canvas is added as a new tab", "Ctrl+O");
    connect(saveBtn, &QPushButton::clicked, this, &BottomNodeDock::saveRequested);
    connect(saveCanvasBtn, &QPushButton::clicked, this, &BottomNodeDock::saveCanvasRequested);
    connect(openBtn, &QPushButton::clicked, this, &BottomNodeDock::loadRequested);
    addGroupWithSeparator(DockGroupType::File, "File", {saveBtn, saveCanvasBtn, openBtn}, mainLayout);

    // Initialize default view mode
    m_mainDockWidget->show();
    m_topPillWidget->show();
    setViewMode(ToolbarViewMode::Simple);
}

// Groups are placed into rows that fit the available width; a group never splits, a full row
// pushes the next group (and the ones after it) onto a new line.
void BottomNodeDock::reflowGroups(int availableWidth) {
    auto* root = qobject_cast<QVBoxLayout*>(m_mainDockWidget ? m_mainDockWidget->layout() : nullptr);
    if (!root) return;
    m_flowBudget = availableWidth;
    const int budget = qMax(120, availableWidth - 12);
    std::vector<int> rowOf(m_groups.size(), -1);
    int row = 0, used = 0;
    for (size_t i = 0; i < m_groups.size(); ++i) {
        if (!m_groups[i].container || !isGroupVisible(m_groups[i].type, m_currentMode)) continue;
        const int w = m_groups[i].container->sizeHint().width() + 6; // + separator and spacing
        if (used > 0 && used + w > budget) { ++row; used = 0; }
        used += w;
        rowOf[i] = row;
    }
    if (rowOf == m_lastRowOf) return;
    m_lastRowOf = rowOf;

    while (QLayoutItem* item = root->takeAt(0)) {
        if (QLayout* rowLayout = item->layout())
            while (QLayoutItem* child = rowLayout->takeAt(0)) delete child;
        delete item;
    }
    QHBoxLayout* current = nullptr;
    int currentRow = -1;
    for (size_t i = 0; i < m_groups.size(); ++i) {
        if (rowOf[i] < 0) continue;
        if (rowOf[i] != currentRow) {
            if (current) current->addStretch(1); // rows are centred, their groups packed together
            current = new QHBoxLayout();
            current->setContentsMargins(0, 0, 0, 0);
            current->setSpacing(2);
            current->addStretch(1);
            root->addLayout(current);
            currentRow = rowOf[i];
        }
        current->addWidget(m_groups[i].container);
        current->addWidget(m_groups[i].separator);
    }
    if (current) current->addStretch(1);
    // A separator only sits between two groups of the same row.
    for (size_t i = 0; i < m_groups.size(); ++i) {
        bool next = false;
        for (size_t j = i + 1; j < m_groups.size(); ++j)
            if (rowOf[j] >= 0) { next = rowOf[j] == rowOf[i]; break; }
        if (m_groups[i].separator) m_groups[i].separator->setVisible(rowOf[i] >= 0 && next);
    }
    root->activate();
    m_mainDockWidget->adjustSize();
}

void BottomNodeDock::addGroupWithSeparator(DockGroupType groupType, const QString& title, const QList<QWidget*>& buttons, QLayout*) {
    QLabel* label = nullptr;
    auto* groupContainer = createGroup(title, buttons, &label);

    auto* sep = new QFrame(m_mainDockWidget);
    sep->setFrameShape(QFrame::NoFrame);
    sep->setStyleSheet("background-color: #243044; border: none; max-width: 1px; min-width: 1px; margin: 4px 2px;");

    m_groups.push_back({groupType, groupContainer, label, sep});
}

QWidget* BottomNodeDock::createGroup(const QString& title, const QList<QWidget*>& buttons, QLabel** outLabel) {
    auto* container = new QWidget(m_mainDockWidget);
    container->setObjectName("GroupContainer");

    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->setAlignment(Qt::AlignBottom | Qt::AlignHCenter);

    auto* label = new QLabel(title, container);
    label->setAlignment(Qt::AlignCenter);
    layout->addWidget(label);
    if (outLabel) *outLabel = label;

    auto* btnRow = new QWidget(container);
    btnRow->setObjectName("BtnRow");
    auto* btnLayout = new QHBoxLayout(btnRow);
    btnLayout->setContentsMargins(0, 0, 0, 0);
    btnLayout->setSpacing(2);

    for (auto* btn : buttons) {
        btnLayout->addWidget(btn);
    }
    layout->addWidget(btnRow);

    return container;
}

QPushButton* BottomNodeDock::createNodeBtn(IconType iconType, const QString& title, Canvas::NodeKind kind, const QString& tooltip, const QString& shortcut) {
    auto* btn = new QPushButton(m_mainDockWidget);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#38bdf8"));
    btn->setIconSize(QSize(14, 14));
    QString formattedTip = title;
    if (!shortcut.isEmpty()) {
        formattedTip += " (" + shortcut + ")";
    }
    if (!tooltip.isEmpty() && tooltip != title) {
        formattedTip += "\n" + tooltip;
    }
    btn->setToolTip(formattedTip);
    btn->setCursor(Qt::PointingHandCursor);

    connect(btn, &QPushButton::clicked, this, [this, kind]() {
        emit spawnNodeRequested(kind);
    });

    return btn;
}

QPushButton* BottomNodeDock::createActionBtn(IconType iconType, const QString& title, const QString& tooltip, const QString& shortcut) {
    auto* btn = new QPushButton(m_mainDockWidget);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#38bdf8"));
    btn->setIconSize(QSize(14, 14));
    QString formattedTip = title;
    if (!shortcut.isEmpty()) {
        formattedTip += " (" + shortcut + ")";
    }
    if (!tooltip.isEmpty() && tooltip != title) {
        formattedTip += "\n" + tooltip;
    }
    btn->setToolTip(formattedTip);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

} // namespace UI

namespace UI {

const std::vector<DockNodeGroup>& dockNodeGroups() {
    using K = Canvas::NodeKind;
    using I = IconType;
    static const std::vector<DockNodeGroup> groups = {
        {DockGroupType::General, "General", I::PromptDoc, {
            {I::PromptDoc, "Note", K::Note, "Sticky Note / Comment", "N"},
            {I::Eye, "Data Reader", K::DataReader, "Display incoming text, images, or image batches", "Shift+R"}}},
        {DockGroupType::Input, "Input", I::LetterT, {
            {I::LetterT, "Text Input", K::TextInput, "Text Input / Base Prompt", "T"},
            {I::Eye, "Image Viewer", K::ImageViewer, "Image Viewer (Output Source)", "Shift+V"},
            {I::Image, "Image Input", K::ImageInput, "Image Input Loader", "I"},
            {I::VideoPlay, "Media Viewer", K::MediaViewer, "Pan & zoom media with comparison slider", "M"},
            {I::Stack, "Prompt Sequence", K::PromptSequenceEditor, "Multi-step Prompt Sequencer", "Shift+Q"}}},
        {DockGroupType::Processing, "Processing", I::CropPen, {
            {I::Camera, "Image Editor", K::ImageEditor, "Image Inpainting & Brush Editor", "Shift+I"},
            {I::CropPen, "Image Analyzer", K::ImageAnalyzer, "Deep image analysis & prompt extraction", ""},
            {I::Stack, "Prompt Processor", K::PromptProcessor, "Enhance & process prompt", "P"},
            {I::LetterA, "Prompt Analyzer", K::PromptAnalyzer, "Token & sentiment analysis", ""},
            {I::LetterA, "Prompt Sanitizer", K::PromptSanitizer, "Policy & safety prompt sanitizer", "Ctrl+Alt+S"},
            {I::MoreDots, "Translator", K::Translator, "Multi-language translator", "L"},
            {I::Image, "Icon Converter", K::IconConverter, "Build a multi-size .ico: own image per size or generated from one", "Shift+C"}}},
        {DockGroupType::Character, "Character", I::User, {
            {I::LetterA, "Character Card", K::CharacterCard, "Define character traits & appearance", "Ctrl+Shift+C"},
            {I::MoreDots, "Character Analyzer", K::CharacterAnalyzer, "Extract traits & consistency features", "Ctrl+Shift+A"},
            {I::User, "Character Generator", K::CharacterGenerator, "Generate consistent characters", ""},
            {I::Camera, "Pose Creator", K::PoseCreator, "Pose and skeleton generator", "Shift+K"}}},
        {DockGroupType::Output, "Output", I::Image, {
            {I::LetterT, "AI Chat", K::GeminiChat, "Conversational AI assistant (Google and OpenAI)", "G"},
            {I::Image, "Image Output", K::ImageOutput, "Image Result Preview & Save", "O"},
            {I::VideoPlay, "Video Output", K::VideoOutput, "Video Result Renderer", "Shift+O"}}},
        {DockGroupType::AiTools, "AI Tools", I::SparkleLogo, {
            {I::LetterA, "AI Chat", K::GeminiChat, "Conversational AI assistant (Google and OpenAI)", "G"},
            {I::Camera, "Image Analyzer", K::ImageAnalyzer, "Vision AI & OCR Analysis", ""},
            {I::MoreDots, "Translator", K::Translator, "Translate & localize prompts", "L"},
            {I::Stack, "ComfyUI", K::ComfyWorkflow, "ComfyUI Workflow Runner & Inspector", "Shift+U"}}},
        {DockGroupType::ThreeD, "3D Models", I::Cube3D, {
            {I::Cube3D, "3D Generator", K::ThreeDGenerator, "3D Mesh & Model Generator", "Shift+T"},
            {I::Cube3D, "3D Viewer", K::ThreeDViewer, "Interactive 3D GLB/glTF Viewport", "Shift+D"},
            {I::Stack, "Batch Prepare", K::BatchPrepare, "Batch 3D View Preparation & Slicing", "Shift+B"}}},
        {DockGroupType::Scripts, "Scripts", I::Document, {
            {I::Stack, "Script Generator", K::ScriptGenerator, "Script generator & runner", "Shift+G"},
            {I::Document, "Script Viewer", K::ScriptViewer, "View & edit script outputs", ""}}},
        {DockGroupType::Video, "Video", I::FilmReel, {
            {I::FilmReel, "Video Processor", K::VideoPromptProcessor, "Video timeline & processing", "Shift+P"},
            {I::VideoPlay, "Video Editor", K::VideoEditor, "Video editor & clip merger", "E"}}},
        {DockGroupType::Games, "Games", I::Gamepad, {
            {I::Gamepad, "Mini Games", K::DataProtection, "Mini Games / Lounge", "Shift+M"}}},
    };
    return groups;
}

} // namespace UI
