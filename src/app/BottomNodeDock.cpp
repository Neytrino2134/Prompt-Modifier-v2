#include "BottomNodeDock.h"

namespace UI {

BottomNodeDock::BottomNodeDock(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void BottomNodeDock::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    // Never paint parent container background to keep surrounding canvas 100% transparent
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

    if (m_topModeGroup) {
        auto* btn = m_topModeGroup->button(static_cast<int>(mode));
        if (btn && !btn->isChecked()) {
            const QSignalBlocker blocker(m_topModeGroup);
            btn->setChecked(true);
        }
    }

    if (m_mainDockWidget) {
        m_mainDockWidget->adjustSize();
    }
    adjustSize();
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
    }

    if (m_topPillWidget) m_topPillWidget->adjustSize();
    if (m_mainDockWidget) m_mainDockWidget->adjustSize();
    adjustSize();
    emit dockToggled();
}

void BottomNodeDock::setupUi() {
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAutoFillBackground(false);
    setStyleSheet("background: transparent; border: none;");

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(3);
    rootLayout->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);

    // 1. Top Mini Pill Switcher
    m_topPillWidget = new QWidget(this);
    m_topPillWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_topPillWidget->setStyleSheet(
        "QWidget {"
        "  background-color: rgba(18, 24, 38, 0.94);"
        "  border: 1px solid rgba(45, 55, 75, 0.85);"
        "  border-radius: 6px;"
        "}"
        "QPushButton {"
        "  background-color: transparent;"
        "  border: none;"
        "  border-radius: 4px;"
        "  min-width: 22px;"
        "  max-width: 22px;"
        "  min-height: 20px;"
        "  max-height: 20px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background-color: rgba(55, 68, 92, 0.6);"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284c7;"
        "}"
    );

    auto* topLayout = new QHBoxLayout(m_topPillWidget);
    topLayout->setContentsMargins(4, 2, 4, 2);
    topLayout->setSpacing(3);

    m_topModeGroup = new QButtonGroup(this);
    m_topModeGroup->setExclusive(true);

    // Button 1: Full View (All Tools)
    auto* fullViewBtn = new QPushButton(m_topPillWidget);
    fullViewBtn->setIcon(VectorIcons::get(IconType::Grid2x2, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    fullViewBtn->setIconSize(QSize(14, 14));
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
    simpleViewBtn->setIconSize(QSize(14, 14));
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
    analysisViewBtn->setIconSize(QSize(13, 13));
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
    videoViewBtn->setIconSize(QSize(14, 14));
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
    charViewBtn->setIconSize(QSize(14, 14));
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
    m_miniSep->setFrameShape(QFrame::VLine);
    m_miniSep->setStyleSheet("background-color: rgba(55, 68, 92, 0.6); max-width: 1px; margin: 2px 1px;");
    topLayout->addWidget(m_miniSep);

    // Eye button: Toggle show/hide view modes
    m_eyeBtn = new QPushButton(m_topPillWidget);
    m_eyeBtn->setIcon(VectorIcons::get(IconType::Eye, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_eyeBtn->setIconSize(QSize(14, 14));
    m_eyeBtn->setToolTip("Hide View Modes");
    m_eyeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_eyeBtn, &QPushButton::clicked, this, &BottomNodeDock::toggleCompactControls);
    topLayout->addWidget(m_eyeBtn);

    auto* collapseSep = new QFrame(m_topPillWidget);
    collapseSep->setFrameShape(QFrame::VLine);
    collapseSep->setStyleSheet("background-color: rgba(55, 68, 92, 0.6); max-width: 1px; margin: 2px 1px;");
    topLayout->addWidget(collapseSep);

    // Collapse toggle button
    m_collapseBtn = new QPushButton(m_topPillWidget);
    m_collapseBtn->setIcon(VectorIcons::get(IconType::ChevronDown, 12, "#94a3b8", "#ffffff", "#f1f5f9"));
    m_collapseBtn->setIconSize(QSize(12, 12));
    m_collapseBtn->setToolTip("Collapse Node Palette");
    m_collapseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_collapseBtn, &QPushButton::clicked, this, [this]() {
        if (m_mainDockWidget) {
            bool willShow = !m_mainDockWidget->isVisible();
            m_mainDockWidget->setVisible(willShow);
            m_collapseBtn->setIcon(VectorIcons::get(willShow ? IconType::ChevronDown : IconType::ChevronUp, 12, "#94a3b8", "#ffffff", "#f1f5f9"));
            m_collapseBtn->setToolTip(willShow ? "Collapse Node Palette" : "Expand Node Palette");
            adjustSize();
            emit dockToggled();
        }
    });
    topLayout->addWidget(m_collapseBtn);

    rootLayout->addWidget(m_topPillWidget, 0, Qt::AlignCenter);

    // 2. Main Dock Widget
    m_mainDockWidget = new QWidget(this);
    m_mainDockWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_mainDockWidget->setStyleSheet(
        "QWidget#MainDockWidget {"
        "  background-color: rgba(15, 23, 42, 0.94);"
        "  border: 1px solid rgba(45, 55, 75, 0.85);"
        "  border-radius: 10px;"
        "}"
        "QLabel {"
        "  color: #64748b;"
        "  font-size: 8px;"
        "  font-weight: 700;"
        "  letter-spacing: 0.8px;"
        "  text-transform: uppercase;"
        "}"
        "QPushButton {"
        "  background-color: #21293a;"
        "  border: 1px solid rgba(55, 68, 92, 0.55);"
        "  border-radius: 6px;"
        "  min-width: 30px;"
        "  max-width: 30px;"
        "  min-height: 30px;"
        "  max-height: 30px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #2d384e;"
        "  border: 1px solid #38bdf8;"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284c7;"
        "  border: 1px solid #38bdf8;"
        "}"
    );
    m_mainDockWidget->setObjectName("MainDockWidget");

    auto* mainLayout = new QHBoxLayout(m_mainDockWidget);
    mainLayout->setContentsMargins(8, 4, 8, 5);
    mainLayout->setSpacing(6);

    // 1. CATALOG Group
    auto* searchBtn = createActionBtn(IconType::Search, "Quick Search (Tab)", "Search & add any node");
    connect(searchBtn, &QPushButton::clicked, this, &BottomNodeDock::openSearchRequested);
    auto* catBtn = createActionBtn(IconType::Lines, "Catalog View", "Open prompt & nodes catalog");
    connect(catBtn, &QPushButton::clicked, this, &BottomNodeDock::openCatalogRequested);
    auto* histBtn = createActionBtn(IconType::Clock, "Generation History (Ctrl+H)", "Open generation history");
    connect(histBtn, &QPushButton::clicked, this, &BottomNodeDock::openHistoryRequested);
    auto* noteBtn = createNodeBtn(IconType::Document, "Sticky Note", Canvas::NodeKind::Note, "Sticky workflow note");
    addGroupWithSeparator(DockGroupType::Catalog, "CATALOG", {searchBtn, catBtn, histBtn, noteBtn}, mainLayout);

    // 2. GENERAL Group
    auto* promptDocBtn = createNodeBtn(IconType::PromptDoc, "Note / Prompt Doc", Canvas::NodeKind::Note, "Text note & documentation");
    auto* dataReaderBtn = createNodeBtn(IconType::Eye, "Data Reader", Canvas::NodeKind::DataReader, "JSON / CSV data reader");
    addGroupWithSeparator(DockGroupType::General, "GENERAL", {promptDocBtn, dataReaderBtn}, mainLayout);

    // 3. INPUT Group
    auto* textInBtn = createNodeBtn(IconType::LetterT, "Text Input", Canvas::NodeKind::TextInput, "Base text prompt input");
    auto* imgInBtn = createNodeBtn(IconType::Image, "Image Input", Canvas::NodeKind::ImageInput, "Image file input & dropzone");
    auto* mediaViewerBtn = createNodeBtn(IconType::VideoPlay, "Media Viewer", Canvas::NodeKind::MediaViewer, "Media viewer & inspector");
    auto* promptSeqBtn = createNodeBtn(IconType::Stack, "Prompt Sequence", Canvas::NodeKind::PromptSequenceEditor, "Sequential prompt animator");
    addGroupWithSeparator(DockGroupType::Input, "INPUT", {textInBtn, imgInBtn, mediaViewerBtn, promptSeqBtn}, mainLayout);

    // 4. PROCESSING Group
    auto* imgAnalyzerBtn = createNodeBtn(IconType::Search, "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Gemini vision descriptor analyzer");
    auto* promptAnalyzerBtn = createNodeBtn(IconType::Lines, "Prompt Analyzer", Canvas::NodeKind::PromptAnalyzer, "Token weights & quality analyzer");
    auto* promptProcBtn = createNodeBtn(IconType::PromptDoc, "Prompt Processor", Canvas::NodeKind::PromptProcessor, "Combines base, modifiers & style");
    addGroupWithSeparator(DockGroupType::Processing, "PROCESSING", {imgAnalyzerBtn, promptAnalyzerBtn, promptProcBtn}, mainLayout);

    // 5. CHARACTER Group
    auto* charGenBtn = createNodeBtn(IconType::User, "Character Generator", Canvas::NodeKind::CharacterGenerator, "Consistent character sheets");
    auto* charAnalyzerBtn = createNodeBtn(IconType::User, "Character Analyzer", Canvas::NodeKind::CharacterAnalyzer, "Extracts facial & outfit traits");
    auto* charCardBtn = createNodeBtn(IconType::Document, "Character Card", Canvas::NodeKind::CharacterCard, "Character card profile");
    auto* poseBtn = createNodeBtn(IconType::Gamepad, "Pose Creator", Canvas::NodeKind::PoseCreator, "OpenPose skeletal reference");
    addGroupWithSeparator(DockGroupType::Character, "CHARACTER", {charGenBtn, charAnalyzerBtn, charCardBtn, poseBtn}, mainLayout);

    // 6. OUTPUT Group
    auto* imgOutBtn = createNodeBtn(IconType::Camera, "Image Output", Canvas::NodeKind::ImageOutput, "Imagen 3 generation output");
    auto* imgEditorBtn = createNodeBtn(IconType::CropPen, "AI Image Editor", Canvas::NodeKind::ImageEditor, "Dual-slot inpainting, blend & outpainting");
    auto* imgSeqBtn = createNodeBtn(IconType::FilmReel, "Image Sequence", Canvas::NodeKind::ImageSequenceGenerator, "Frame sequence generator");
    auto* outAnalyzerBtn = createNodeBtn(IconType::LetterA, "Output Analyzer", Canvas::NodeKind::CharacterAnalyzer, "Output inspector");
    auto* outToolsBtn = createNodeBtn(IconType::MoreDots, "AI Tools", Canvas::NodeKind::Translator, "Additional tool palette");
    addGroupWithSeparator(DockGroupType::Output, "OUTPUT", {imgOutBtn, imgEditorBtn, imgSeqBtn, outAnalyzerBtn, outToolsBtn}, mainLayout);

    // 7. AI TOOLS Group
    auto* transBtn = createNodeBtn(IconType::LetterA, "Translator", Canvas::NodeKind::Translator, "Auto prompt translation to English");
    auto* chatBtn = createNodeBtn(IconType::MoreDots, "Gemini Chat", Canvas::NodeKind::GeminiChat, "Gemini 2.0 AI Assistant");
    addGroupWithSeparator(DockGroupType::AiTools, "AI TOOLS", {transBtn, chatBtn}, mainLayout);

    // 8. SCRIPTS Group
    auto* scriptGenBtn = createNodeBtn(IconType::Document, "Script Generator", Canvas::NodeKind::PromptSequenceEditor, "Script generator");
    auto* scriptViewBtn = createNodeBtn(IconType::CropPen, "Script Viewer", Canvas::NodeKind::MediaViewer, "Script viewer");
    addGroupWithSeparator(DockGroupType::Scripts, "SCRIPTS", {scriptGenBtn, scriptViewBtn}, mainLayout);

    // 9. VIDEO Group
    auto* vidProcBtn = createNodeBtn(IconType::VideoCamera, "Video Prompt", Canvas::NodeKind::VideoPromptProcessor, "Video prompt & camera motion");
    auto* vidOutBtn = createNodeBtn(IconType::VideoPlay, "Video Output", Canvas::NodeKind::VideoOutput, "Video generation pipeline");
    auto* vidEditBtn = createNodeBtn(IconType::CropPen, "Video Editor", Canvas::NodeKind::VideoEditor, "Video transition & clip editor");
    addGroupWithSeparator(DockGroupType::Video, "VIDEO", {vidProcBtn, vidOutBtn, vidEditBtn}, mainLayout);

    // 10. 3D MODELS Group
    auto* threeDBtn = createNodeBtn(IconType::Cube3D, "3D Generator", Canvas::NodeKind::ThreeDGenerator, "3D model generator (Tripo/Meshy)");
    addGroupWithSeparator(DockGroupType::ThreeD, "3D MODELS", {threeDBtn}, mainLayout);

    // 11. GAMES Group
    auto* gameBtn = createNodeBtn(IconType::Gamepad, "Mini-Games & Lounge", Canvas::NodeKind::PoseCreator, "Mini-games & lounge");
    addGroupWithSeparator(DockGroupType::Games, "GAMES", {gameBtn}, mainLayout);

    // 12. FILE Group
    auto* queueBtn = createActionBtn(IconType::ArchiveBox, "Task Queue (Ctrl+T)", "Active tasks & generation queue");
    connect(queueBtn, &QPushButton::clicked, this, &BottomNodeDock::openQueueRequested);
    auto* saveBtn = createActionBtn(IconType::Save, "Save Project (Ctrl+S)", "Save canvas project");
    connect(saveBtn, &QPushButton::clicked, this, &BottomNodeDock::saveRequested);
    auto* openBtn = createActionBtn(IconType::Folder, "Open Project (Ctrl+O)", "Open canvas project");
    connect(openBtn, &QPushButton::clicked, this, &BottomNodeDock::loadRequested);
    addGroupWithSeparator(DockGroupType::File, "FILE", {queueBtn, saveBtn, openBtn}, mainLayout);

    rootLayout->addWidget(m_mainDockWidget);

    // Initialize to Simple View by default
    setViewMode(ToolbarViewMode::Simple);
}

void BottomNodeDock::addGroupWithSeparator(DockGroupType groupType, const QString& title, const QList<QWidget*>& buttons, QHBoxLayout* mainLayout) {
    QLabel* outLabel = nullptr;
    auto* container = createGroup(title, buttons, &outLabel);
    mainLayout->addWidget(container);

    auto* sep = new QFrame(m_mainDockWidget);
    sep->setFrameShape(QFrame::VLine);
    sep->setStyleSheet("background-color: rgba(45, 55, 75, 0.6); max-width: 1px; margin: 4px 1px;");
    mainLayout->addWidget(sep);

    m_groups.push_back({groupType, container, outLabel, sep});
}

QWidget* BottomNodeDock::createGroup(const QString& title, const QList<QWidget*>& buttons, QLabel** outLabel) {
    auto* container = new QWidget(m_mainDockWidget);
    auto* col = new QVBoxLayout(container);
    col->setContentsMargins(1, 0, 1, 0);
    col->setSpacing(3);

    auto* lbl = new QLabel(title, container);
    lbl->setAlignment(Qt::AlignCenter);
    col->addWidget(lbl);
    if (outLabel) *outLabel = lbl;

    auto* row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(3);

    for (auto* b : buttons) {
        row->addWidget(b);
    }

    col->addLayout(row);
    return container;
}

QPushButton* BottomNodeDock::createNodeBtn(IconType iconType, const QString& title, Canvas::NodeKind kind, const QString& tooltip) {
    auto* btn = new QPushButton(m_mainDockWidget);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    btn->setIconSize(QSize(16, 16));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setToolTip(tooltip.isEmpty() ? title : QString("%1 — %2").arg(title, tooltip));
    connect(btn, &QPushButton::clicked, this, [this, kind]() {
        emit spawnNodeRequested(kind);
    });
    return btn;
}

QPushButton* BottomNodeDock::createActionBtn(IconType iconType, const QString& title, const QString& tooltip) {
    auto* btn = new QPushButton(m_mainDockWidget);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    btn->setIconSize(QSize(16, 16));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setToolTip(tooltip.isEmpty() ? title : QString("%1 — %2").arg(title, tooltip));
    return btn;
}

} // namespace UI
