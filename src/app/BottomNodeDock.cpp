#include "ToolPanelSurface.h"
#include "BottomNodeDock.h"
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
            m_isControlsHidden ? IconType::EyeOff : IconType::Eye,
            14,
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

    if (m_mainDockWidget->isVisible()) {
        // m_slide moves the palette below the canvas edge and the pill down to its collapsed spot.
        m_slideGeo = {dockY, dockH, bottomMargin, 0, 0, true};
        const int slidDockY = dockY + int(slideEased() * (dockH + bottomMargin + 8));
        dockSurface->place({dockX, slidDockY});
        m_mainDockWidget->show();
        m_mainDockWidget->raise();

        int pillX = (winW - pillW) / 2;
        const int openPillY = dockY - pillH + pillExt - pillGap, closedPillY = winH - pillH - bottomMargin + pillExt;
        m_slideGeo.openPillY = openPillY;m_slideGeo.closedPillY = closedPillY;
        int pillY = openPillY + int(slideEased() * (closedPillY - openPillY));
        pillSurface->place({pillX, pillY});
        m_topPillWidget->show();
        m_topPillWidget->raise();
        // The pill's docked-edge extension reaches under the palette, which must stay on top of it.
        if (modern) m_mainDockWidget->raise();
    } else {
        int pillX = (winW - pillW) / 2;
        int pillY = winH - pillH - bottomMargin + pillExt;
        pillSurface->place({pillX, pillY});
        m_topPillWidget->show();
        m_topPillWidget->raise();
    }

    if (m_mainDockWidget->parentWidget()) {
        m_mainDockWidget->parentWidget()->update();
    }
}

// Moves the palette and pill along the slide using the geometry of the last layout pass. Both are
// parked while it runs; the canvas draws them at their motion rects, like the node docking panels.
void BottomNodeDock::applySlide() {
    if (!m_slideGeo.valid || !m_mainDockWidget || !m_topPillWidget) return;
    auto* dock = static_cast<ToolPanelSurface*>(m_mainDockWidget);
    auto* pill = static_cast<ToolPanelSurface*>(m_topPillWidget);
    const QPoint dockAt(dock->placedPos().x(), m_slideGeo.dockY + int(m_slide * (m_slideGeo.dockH + m_slideGeo.bottomMargin + 8)));
    const QPoint pillAt(pill->placedPos().x(), m_slideGeo.openPillY + int(m_slide * (m_slideGeo.closedPillY - m_slideGeo.openPillY)));
    dock->place(dockAt);pill->place(pillAt);
    // The pill presents the canvas frame for both (one frame per step).
    dock->setMotionFrame(QRect(dockAt, dock->size()), 0.0, false);
    pill->setMotionFrame(QRect(pillAt, pill->size()), 0.0, false);
    pill->presentMotion();
}

void BottomNodeDock::setContentOpacity(double opacity) {
    for (auto& g : m_groups)
        for (QWidget* w : {g.container, g.separator}) {
            if (!w) continue;
            auto* fx = qobject_cast<QGraphicsOpacityEffect*>(w->graphicsEffect());
            if (opacity >= 0.999) { if (fx) w->setGraphicsEffect(nullptr); continue; }
            if (!fx) { fx = new QGraphicsOpacityEffect(w); w->setGraphicsEffect(fx); }
            fx->setOpacity(opacity);
        }
}

bool BottomNodeDock::paletteHeadingHidden() const {
    if (!m_mainDockWidget) return false;
    return m_slideAnim->state() == QAbstractAnimation::Running ? m_slideAnim->endValue().toDouble() >= 1.0
                                                               : !m_mainDockWidget->isVisible();
}

// Slides the palette in or out (the pill stays); shared by the collapse button and auto-hide.
void BottomNodeDock::setPaletteExpanded(bool show) {
    if (!m_mainDockWidget || show != paletteHeadingHidden()) return;
    m_slideAnim->stop();
    if (show) {
        if (!m_mainDockWidget->isVisible()) { m_slide = 1.0; m_mainDockWidget->setVisible(true); emit dockToggled(); } // one layout pass while it is still below the edge
        m_slideAnim->setStartValue(m_slide);
        m_slideAnim->setEndValue(0.0);
    } else {
        m_slideAnim->setStartValue(m_slide);
        m_slideAnim->setEndValue(1.0);
    }
    m_collapseBtn->setIcon(VectorIcons::get(show ? IconType::ChevronDown : IconType::ChevronUp, 12, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setToolTip(show ? "Collapse Node Palette" : "Expand Node Palette");
    // Snapshot both panels (the new chevron included) and park them for the slide.
    static_cast<ToolPanelSurface*>(m_mainDockWidget)->beginMotion();
    static_cast<ToolPanelSurface*>(m_topPillWidget)->beginMotion();
    m_slideAnim->start();
}

void BottomNodeDock::tickAutoHide() {
    if (!ToolbarStyle::modern || !m_topPillWidget || !m_mainDockWidget || !m_topPillWidget->isVisible()) return;
    if (!ToolbarStyle::autoHide) { setPaletteExpanded(true); return; }
    QWidget* parent = m_topPillWidget->parentWidget();
    if (!parent) return;
    const QPoint cursor = parent->mapFromGlobal(QCursor::pos());
    bool hovered = false;
    for (QWidget* panel : {m_topPillWidget, m_mainDockWidget})
        if (panel->isVisible() && (static_cast<ToolPanelSurface*>(panel)->placedGeometry() & parent->rect()).adjusted(-2, -2, 2, 2).contains(cursor))
            hovered = true;
    if (hovered || m_pinned || ToolPanelSurface::popupOwned(m_topPillWidget) || ToolPanelSurface::popupOwned(m_mainDockWidget)) {
        m_leave.invalidate();
        setPaletteExpanded(true);
        return;
    }
    if (!m_leave.isValid()) m_leave.start();
    if (m_leave.elapsed() > 450) setPaletteExpanded(false);
}

void BottomNodeDock::setVisible(bool visible) {
    if (m_topPillWidget) m_topPillWidget->setVisible(visible);
    if (m_mainDockWidget) m_mainDockWidget->setVisible(visible);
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
    fullViewBtn->setIcon(VectorIcons::get(IconType::Grid2x2, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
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
    simpleViewBtn->setIcon(VectorIcons::get(IconType::TwoCapsules, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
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
    analysisViewBtn->setIcon(VectorIcons::get(IconType::Search, 13, "#94a3b8", "#ffffff", "#f1f5f9"));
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
    videoViewBtn->setIcon(VectorIcons::get(IconType::VideoCamera, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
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
    charViewBtn->setIcon(VectorIcons::get(IconType::User, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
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
    m_eyeBtn->setIcon(VectorIcons::get(IconType::Eye, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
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
    m_collapseBtn->setIcon(VectorIcons::get(IconType::ChevronDown, 12, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setIconSize(QSize(11, 11));
    m_collapseBtn->setToolTip("Collapse Node Palette");
    m_collapseBtn->setCursor(Qt::PointingHandCursor);
    m_slideAnim = new QVariantAnimation(this);
    // A plain slide: only the two widgets move (applySlide); nothing is re-laid out while it runs.
    m_slideAnim->setDuration(220);
    m_slideAnim->setEasingCurve(QEasingCurve::InOutCubic);
    connect(m_slideAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_slide = value.toDouble();
        applySlide();
    });
    // Nothing is re-laid out at the end: the parked panels just land where the slide left them.
    connect(m_slideAnim, &QVariantAnimation::finished, this, [this]() {
        const bool hidden = m_slide >= 1.0;
        if (hidden) m_mainDockWidget->setVisible(false); // still parked: hiding exposes nothing
        static_cast<ToolPanelSurface*>(m_mainDockWidget)->endMotion();
        m_slide = 0.0;
        static_cast<ToolPanelSurface*>(m_topPillWidget)->endMotion();
    });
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

    // 2. GENERAL Group
    auto* promptDocBtn = createNodeBtn(IconType::PromptDoc, "Note", Canvas::NodeKind::Note, "Sticky Note / Comment", "N");
    auto* dataReaderBtn = createNodeBtn(IconType::Eye, "Data Reader", Canvas::NodeKind::DataReader,
                                        "Display incoming text, images, or image batches", "Shift+R");
    addGroupWithSeparator(DockGroupType::General, "General", {promptDocBtn, dataReaderBtn}, mainLayout);

    // 3. INPUT Group
    auto* textInBtn = createNodeBtn(IconType::LetterT, "Text Input", Canvas::NodeKind::TextInput, "Text Input / Base Prompt", "T");
    auto* imgViewerBtn = createNodeBtn(IconType::Eye, "Image Viewer", Canvas::NodeKind::ImageViewer, "Image Viewer (Output Source)", "Shift+V");
    auto* imgInBtn = createNodeBtn(IconType::Image, "Image Input", Canvas::NodeKind::ImageInput, "Image Input Loader", "I");
    auto* vidInBtn = createNodeBtn(IconType::VideoPlay, "Media Viewer", Canvas::NodeKind::MediaViewer, "Pan & zoom media with comparison slider", "M");
    auto* promptInBtn = createNodeBtn(IconType::Stack, "Prompt Sequence", Canvas::NodeKind::PromptSequenceEditor, "Multi-step Prompt Sequencer", "Shift+Q");
    addGroupWithSeparator(DockGroupType::Input, "Input", {textInBtn, imgViewerBtn, imgInBtn, vidInBtn, promptInBtn}, mainLayout);

    // 4. PROCESSING Group
    auto* imgEdBtn = createNodeBtn(IconType::Camera, "Image Editor", Canvas::NodeKind::ImageEditor, "Image Inpainting & Brush Editor", "Shift+I");
    auto* cropBtn = createNodeBtn(IconType::CropPen, "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Deep image analysis & prompt extraction", "Shift+A");
    auto* promptProcBtn = createNodeBtn(IconType::Stack, "Prompt Processor", Canvas::NodeKind::PromptProcessor, "Enhance & process prompt", "P");
    auto* promptAnaBtn = createNodeBtn(IconType::LetterA, "Prompt Analyzer", Canvas::NodeKind::PromptAnalyzer, "Token & sentiment analysis", "");
    auto* promptSanBtn = createNodeBtn(IconType::LetterA, "Prompt Sanitizer", Canvas::NodeKind::PromptSanitizer, "Policy & safety prompt sanitizer", "Ctrl+Alt+S");
    auto* moreProcBtn = createNodeBtn(IconType::MoreDots, "Translator", Canvas::NodeKind::Translator, "Multi-language translator", "L");
    addGroupWithSeparator(DockGroupType::Processing, "Processing", {imgEdBtn, cropBtn, promptProcBtn, promptAnaBtn, promptSanBtn, moreProcBtn}, mainLayout);

    // 5. CHARACTER Group
    auto* charCardBtn = createNodeBtn(IconType::LetterA, "Character Card", Canvas::NodeKind::CharacterCard, "Define character traits & appearance", "Ctrl+Shift+C");
    auto* charAnaBtn = createNodeBtn(IconType::MoreDots, "Character Analyzer", Canvas::NodeKind::CharacterAnalyzer, "Extract traits & consistency features", "Ctrl+Shift+A");
    auto* charGenBtn = createNodeBtn(IconType::User, "Character Generator", Canvas::NodeKind::CharacterGenerator, "Generate consistent characters", "Shift+C");
    auto* poseBtn = createNodeBtn(IconType::Camera, "Pose Creator", Canvas::NodeKind::PoseCreator, "Pose and skeleton generator", "Shift+K");
    addGroupWithSeparator(DockGroupType::Character, "Character", {charCardBtn, charAnaBtn, charGenBtn, poseBtn}, mainLayout);

    // 6. OUTPUT Group
    auto* textOutBtn = createNodeBtn(IconType::LetterT, "Gemini Chat", Canvas::NodeKind::GeminiChat, "Conversational Gemini AI assistant", "G");
    auto* imgOutBtn = createNodeBtn(IconType::Image, "Image Output", Canvas::NodeKind::ImageOutput, "Image Result Preview & Save", "O");
    auto* vidOutBtn = createNodeBtn(IconType::VideoPlay, "Video Output", Canvas::NodeKind::VideoOutput, "Video Result Renderer", "Shift+O");
    addGroupWithSeparator(DockGroupType::Output, "Output", {textOutBtn, imgOutBtn, vidOutBtn}, mainLayout);

    // 7. AI TOOLS Group
    auto* geminiBtn = createNodeBtn(IconType::LetterA, "Gemini Chat", Canvas::NodeKind::GeminiChat, "Conversational Gemini AI assistant", "G");
    auto* imgAnaBtn = createNodeBtn(IconType::Camera, "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Vision AI & OCR Analysis", "Shift+A");
    auto* transBtn = createNodeBtn(IconType::MoreDots, "Translator", Canvas::NodeKind::Translator, "Translate & localize prompts", "L");
    auto* comfyBtn = createNodeBtn(IconType::Stack, "ComfyUI", Canvas::NodeKind::ComfyWorkflow, "ComfyUI Workflow Runner & Inspector", "Shift+U");
    addGroupWithSeparator(DockGroupType::AiTools, "AI Tools", {geminiBtn, imgAnaBtn, transBtn, comfyBtn}, mainLayout);

    // 8. 3D MODELS Group
    auto* model3dBtn = createNodeBtn(IconType::Cube3D, "3D Generator", Canvas::NodeKind::ThreeDGenerator, "3D Mesh & Model Generator", "Shift+T");
    auto* viewer3dBtn = createNodeBtn(IconType::Cube3D, "3D Viewer", Canvas::NodeKind::ThreeDViewer, "Interactive 3D GLB/glTF Viewport", "Shift+D");
    auto* batchPrepBtn = createNodeBtn(IconType::Stack, "Batch Prepare", Canvas::NodeKind::BatchPrepare, "Batch 3D View Preparation & Slicing", "Shift+B");
    addGroupWithSeparator(DockGroupType::ThreeD, "3D Models", {model3dBtn, viewer3dBtn, batchPrepBtn}, mainLayout);

    // 9. SCRIPTS Group
    auto* scriptGenBtn = createNodeBtn(IconType::Stack, "Script Generator", Canvas::NodeKind::ScriptGenerator, "Script generator & runner", "Shift+G");
    auto* scriptViewBtn = createNodeBtn(IconType::Document, "Script Viewer", Canvas::NodeKind::ScriptViewer, "View & edit script outputs", "");
    addGroupWithSeparator(DockGroupType::Scripts, "Scripts", {scriptGenBtn, scriptViewBtn}, mainLayout);

    // 10. VIDEO Group
    auto* vidProcBtn = createNodeBtn(IconType::FilmReel, "Video Processor", Canvas::NodeKind::VideoPromptProcessor, "Video timeline & processing", "Shift+P");
    auto* vidEditBtn = createNodeBtn(IconType::VideoPlay, "Video Editor", Canvas::NodeKind::VideoEditor, "Video editor & clip merger", "E");
    addGroupWithSeparator(DockGroupType::Video, "Video", {vidProcBtn, vidEditBtn}, mainLayout);

    // 11. GAMES Group
    auto* gameGenBtn = createNodeBtn(IconType::Gamepad, "Mini Games", Canvas::NodeKind::DataProtection, "Mini Games / Lounge", "Shift+M");
    addGroupWithSeparator(DockGroupType::Games, "Games", {gameGenBtn}, mainLayout);

    // 12. FILE Group
    auto* saveBtn = createActionBtn(IconType::Save, "Save Graph", "Save current graph project", "Ctrl+S");
    auto* openBtn = createActionBtn(IconType::Folder, "Open Graph", "Open existing project file", "Ctrl+O");
    connect(saveBtn, &QPushButton::clicked, this, &BottomNodeDock::saveRequested);
    connect(openBtn, &QPushButton::clicked, this, &BottomNodeDock::loadRequested);
    addGroupWithSeparator(DockGroupType::File, "File", {saveBtn, openBtn}, mainLayout);

    // Initialize default view mode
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
