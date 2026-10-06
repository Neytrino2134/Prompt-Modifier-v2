#include "BottomNodeDock.h"
#include <QGraphicsDropShadowEffect>

namespace UI {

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
    int dockY = winH - dockH - bottomMargin;

    if (m_mainDockWidget->isVisible()) {
        m_mainDockWidget->move(dockX, dockY);
        m_mainDockWidget->show();
        m_mainDockWidget->raise();

        int pillX = (winW - pillW) / 2;
        int pillY = dockY - pillH - 4;
        m_topPillWidget->move(pillX, pillY);
        m_topPillWidget->show();
        m_topPillWidget->raise();
    } else {
        int pillX = (winW - pillW) / 2;
        int pillY = winH - pillH - bottomMargin;
        m_topPillWidget->move(pillX, pillY);
        m_topPillWidget->show();
        m_topPillWidget->raise();
    }

    if (m_mainDockWidget->parentWidget()) {
        m_mainDockWidget->parentWidget()->update();
    }
}

void BottomNodeDock::setVisible(bool visible) {
    if (m_topPillWidget) m_topPillWidget->setVisible(visible);
    if (m_mainDockWidget) m_mainDockWidget->setVisible(visible);
}

void BottomNodeDock::setupUi(QWidget* parent) {
    // 1. Top Mini Pill Switcher
    m_topPillWidget = new QWidget(parent);
    m_topPillWidget->setObjectName("TopPillWidget");
    m_topPillWidget->setProperty("tooltipPlacement", "Top");
    m_topPillWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_topPillWidget->setStyleSheet(
        "QWidget#TopPillWidget {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #182232, stop:1 #101724);"
        "  border: 1px solid #28364c;"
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
        "  background-color: #0096c7;"
        "  border: 1px solid #38bdf8;"
        "  color: #ffffff;"
        "}"
        "QPushButton:checked {"
        "  background: #0096c7;"
        "  border: 1px solid #38bdf8;"
        "  color: #ffffff;"
        "}"
    );

    auto* pillShadow = new QGraphicsDropShadowEffect(m_topPillWidget);
    pillShadow->setBlurRadius(20);
    pillShadow->setColor(QColor(0, 0, 0, 160));
    pillShadow->setOffset(0, 4);
    m_topPillWidget->setGraphicsEffect(pillShadow);

    auto* topLayout = new QHBoxLayout(m_topPillWidget);
    topLayout->setContentsMargins(4, 2, 4, 2);
    topLayout->setSpacing(3);

    m_topModeGroup = new QButtonGroup(m_topPillWidget);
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
    m_miniSep->setFrameShape(QFrame::NoFrame);
    m_miniSep->setStyleSheet("background-color: #26354a; max-width: 1px; min-width: 1px; margin: 2px 1px; border: none;");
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
    collapseSep->setFrameShape(QFrame::NoFrame);
    collapseSep->setStyleSheet("background-color: #26354a; max-width: 1px; min-width: 1px; margin: 2px 1px; border: none;");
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
            emit dockToggled();
        }
    });
    topLayout->addWidget(m_collapseBtn);

    // 2. Main Dock Widget
    m_mainDockWidget = new QWidget(parent);
    m_mainDockWidget->setObjectName("MainDockWidget");
    m_mainDockWidget->setProperty("tooltipPlacement", "Top");
    m_mainDockWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_mainDockWidget->setStyleSheet(
        "QWidget#MainDockWidget {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #151e2d, stop:0.5 #101723, stop:1 #0c121c);"
        "  border: 1px solid #263348;"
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
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1e2a3c, stop:1 #141c29);"
        "  border: 1px solid #28374d;"
        "  border-radius: 6px;"
        "  min-width: 28px;"
        "  max-width: 28px;"
        "  min-height: 28px;"
        "  max-height: 28px;"
        "  padding: 0px;"
        "}"
        "QPushButton:hover {"
        "  background: #0096c7;"
        "  border: 1px solid #38bdf8;"
        "  color: #ffffff;"
        "}"
        "QPushButton:checked {"
        "  background: #0096c7;"
        "  border: 1px solid #38bdf8;"
        "  color: #ffffff;"
        "}"
    );

    auto* dockShadow = new QGraphicsDropShadowEffect(m_mainDockWidget);
    dockShadow->setBlurRadius(32);
    dockShadow->setColor(QColor(0, 0, 0, 180));
    dockShadow->setOffset(0, 8);
    m_mainDockWidget->setGraphicsEffect(dockShadow);

    auto* mainLayout = new QHBoxLayout(m_mainDockWidget);
    mainLayout->setContentsMargins(6, 3, 6, 4);
    mainLayout->setSpacing(5);

    // 1. CATALOG Group
    auto* searchBtn = createActionBtn(IconType::Search, "Quick Search (Tab)", "Search & add any node");
    auto* catBtn = createActionBtn(IconType::Lines, "Node Catalog", "Browse node template catalog");
    auto* histBtn = createActionBtn(IconType::Clock, "Generation History", "View past prompt & image generations");
    auto* docsBtn = createActionBtn(IconType::Document, "Documentation", "Open documentation & guides");
    connect(searchBtn, &QPushButton::clicked, this, &BottomNodeDock::openSearchRequested);
    connect(catBtn, &QPushButton::clicked, this, &BottomNodeDock::openCatalogRequested);
    connect(histBtn, &QPushButton::clicked, this, &BottomNodeDock::openHistoryRequested);
    addGroupWithSeparator(DockGroupType::Catalog, "Catalog", {searchBtn, catBtn, histBtn, docsBtn}, mainLayout);

    // 2. GENERAL Group
    auto* promptDocBtn = createNodeBtn(IconType::PromptDoc, "Note", Canvas::NodeKind::Note, "Sticky Note / Comment");
    auto* viewerBtn = createNodeBtn(IconType::Eye, "Media Viewer", Canvas::NodeKind::MediaViewer, "Image & Video Viewer");
    addGroupWithSeparator(DockGroupType::General, "General", {promptDocBtn, viewerBtn}, mainLayout);

    // 3. INPUT Group
    auto* textInBtn = createNodeBtn(IconType::LetterT, "Text Input", Canvas::NodeKind::TextInput, "Text Input / Base Prompt");
    auto* imgViewerBtn = createNodeBtn(IconType::Eye, "Image Viewer", Canvas::NodeKind::ImageViewer, "Image Viewer (Output Source)");
    auto* imgInBtn = createNodeBtn(IconType::Image, "Image Input", Canvas::NodeKind::ImageInput, "Image Input Loader");
    auto* vidInBtn = createNodeBtn(IconType::VideoPlay, "Image Sequence Generator", Canvas::NodeKind::ImageSequenceGenerator, "Image Sequence Generator (not migrated)");
    auto* promptInBtn = createNodeBtn(IconType::Stack, "Prompt Sequence", Canvas::NodeKind::PromptSequenceEditor, "Multi-step Prompt Sequencer");
    addGroupWithSeparator(DockGroupType::Input, "Input", {textInBtn, imgViewerBtn, imgInBtn, vidInBtn, promptInBtn}, mainLayout);

    // 4. PROCESSING Group
    auto* imgEdBtn = createNodeBtn(IconType::Camera, "Image Editor", Canvas::NodeKind::ImageEditor, "Image Inpainting & Brush Editor");
    auto* cropBtn = createNodeBtn(IconType::CropPen, "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Image Analyzer (basic execution; node UI pending)");
    auto* promptProcBtn = createNodeBtn(IconType::Stack, "Prompt Processor", Canvas::NodeKind::PromptProcessor, "Enhance & process prompt");
    auto* promptAnaBtn = createNodeBtn(IconType::LetterA, "Prompt Analyzer", Canvas::NodeKind::PromptAnalyzer, "Token & sentiment analysis");
    auto* promptSanBtn = createNodeBtn(IconType::LetterA, "Prompt Sanitizer", Canvas::NodeKind::PromptSanitizer, "Policy & safety prompt sanitizer");
    auto* moreProcBtn = createNodeBtn(IconType::MoreDots, "Translator", Canvas::NodeKind::Translator, "Multi-language translator");
    addGroupWithSeparator(DockGroupType::Processing, "Processing", {imgEdBtn, cropBtn, promptProcBtn, promptAnaBtn, promptSanBtn, moreProcBtn}, mainLayout);

    // 5. CHARACTER Group
    auto* charCardBtn = createNodeBtn(IconType::LetterA, "Character Card", Canvas::NodeKind::CharacterCard, "Define character traits & appearance");
    auto* charAnaBtn = createNodeBtn(IconType::MoreDots, "Character Analyzer", Canvas::NodeKind::CharacterAnalyzer, "Extract traits & consistency features");
    auto* charGenBtn = createNodeBtn(IconType::User, "Character Generator", Canvas::NodeKind::CharacterGenerator, "Generate consistent characters");
    auto* poseBtn = createNodeBtn(IconType::Camera, "Pose Creator", Canvas::NodeKind::PoseCreator, "Pose and skeleton generator");
    addGroupWithSeparator(DockGroupType::Character, "Character", {charCardBtn, charAnaBtn, charGenBtn, poseBtn}, mainLayout);

    // 6. OUTPUT Group
    auto* textOutBtn = createNodeBtn(IconType::LetterT, "Gemini Chat", Canvas::NodeKind::GeminiChat, "Gemini Chat (conversation UI not migrated)");
    auto* imgOutBtn = createNodeBtn(IconType::Image, "Image Output", Canvas::NodeKind::ImageOutput, "Image Result Preview & Save");
    auto* vidOutBtn = createNodeBtn(IconType::VideoPlay, "Video Output", Canvas::NodeKind::VideoOutput, "Video Result Renderer");
    addGroupWithSeparator(DockGroupType::Output, "Output", {textOutBtn, imgOutBtn, vidOutBtn}, mainLayout);

    // 7. AI TOOLS Group
    auto* geminiBtn = createNodeBtn(IconType::LetterA, "Gemini Chat", Canvas::NodeKind::GeminiChat, "Gemini Chat (conversation UI not migrated)");
    auto* imgAnaBtn = createNodeBtn(IconType::Camera, "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Vision AI & OCR Analysis");
    auto* transBtn = createNodeBtn(IconType::MoreDots, "Translator", Canvas::NodeKind::Translator, "Translate & localize prompts");
    auto* comfyBtn = createNodeBtn(IconType::Stack, "ComfyUI", Canvas::NodeKind::ComfyWorkflow, "ComfyUI Workflow Runner & Inspector");
    addGroupWithSeparator(DockGroupType::AiTools, "AI Tools", {geminiBtn, imgAnaBtn, transBtn, comfyBtn}, mainLayout);

    // 8. 3D MODELS Group
    auto* model3dBtn = createNodeBtn(IconType::Cube3D, "3D Generator", Canvas::NodeKind::ThreeDGenerator, "3D Mesh & Model Generator");
    auto* viewer3dBtn = createNodeBtn(IconType::Cube3D, "3D Viewer", Canvas::NodeKind::ThreeDViewer, "Interactive 3D GLB/glTF Viewport");
    auto* batchPrepBtn = createNodeBtn(IconType::Stack, "Batch Prepare", Canvas::NodeKind::BatchPrepare, "Batch 3D View Preparation & Slicing");
    addGroupWithSeparator(DockGroupType::ThreeD, "3D Models", {model3dBtn, viewer3dBtn, batchPrepBtn}, mainLayout);

    // 9. SCRIPTS Group
    auto* scriptGenBtn = createNodeBtn(IconType::Stack, "Script Generator", Canvas::NodeKind::ScriptGenerator, "Script generator & runner");
    auto* scriptViewBtn = createNodeBtn(IconType::Document, "Script Viewer", Canvas::NodeKind::ScriptViewer, "View & edit script outputs");
    addGroupWithSeparator(DockGroupType::Scripts, "Scripts", {scriptGenBtn, scriptViewBtn}, mainLayout);

    // 10. VIDEO Group
    auto* vidProcBtn = createNodeBtn(IconType::FilmReel, "Video Processor", Canvas::NodeKind::VideoPromptProcessor, "Video timeline & processing");
    auto* vidEditBtn = createNodeBtn(IconType::VideoPlay, "Video Editor", Canvas::NodeKind::VideoEditor, "Video editor & clip merger");
    addGroupWithSeparator(DockGroupType::Video, "Video", {vidProcBtn, vidEditBtn}, mainLayout);

    // 11. GAMES Group
    auto* gameGenBtn = createNodeBtn(IconType::Gamepad, "Mini Games", Canvas::NodeKind::DataProtection, "Mini Games / Lounge (deferred; not migrated)");
    addGroupWithSeparator(DockGroupType::Games, "Games", {gameGenBtn}, mainLayout);

    // 12. FILE Group
    auto* queueBtn = createActionBtn(IconType::ArchiveBox, "Task Queue", "View active render task queue");
    auto* saveBtn = createActionBtn(IconType::Save, "Save Graph", "Save current graph project");
    auto* openBtn = createActionBtn(IconType::Folder, "Open Graph", "Open existing project file");
    connect(queueBtn, &QPushButton::clicked, this, &BottomNodeDock::openQueueRequested);
    connect(saveBtn, &QPushButton::clicked, this, &BottomNodeDock::saveRequested);
    connect(openBtn, &QPushButton::clicked, this, &BottomNodeDock::loadRequested);
    addGroupWithSeparator(DockGroupType::File, "File", {queueBtn, saveBtn, openBtn}, mainLayout);

    // Initialize default view mode
    setViewMode(ToolbarViewMode::Simple);
}

void BottomNodeDock::addGroupWithSeparator(DockGroupType groupType, const QString& title, const QList<QWidget*>& buttons, QHBoxLayout* mainLayout) {
    QLabel* label = nullptr;
    auto* groupContainer = createGroup(title, buttons, &label);
    mainLayout->addWidget(groupContainer);

    auto* sep = new QFrame(m_mainDockWidget);
    sep->setFrameShape(QFrame::NoFrame);
    sep->setStyleSheet("background-color: #243044; border: none; max-width: 1px; min-width: 1px; margin: 4px 2px;");
    mainLayout->addWidget(sep);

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
    btnLayout->setSpacing(3);

    for (auto* btn : buttons) {
        btnLayout->addWidget(btn);
    }
    layout->addWidget(btnRow);

    return container;
}

QPushButton* BottomNodeDock::createNodeBtn(IconType iconType, const QString& title, Canvas::NodeKind kind, const QString& tooltip) {
    auto* btn = new QPushButton(m_mainDockWidget);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#38bdf8"));
    btn->setIconSize(QSize(16, 16));
    btn->setToolTip(tooltip.isEmpty() ? title : tooltip);
    btn->setCursor(Qt::PointingHandCursor);

    connect(btn, &QPushButton::clicked, this, [this, kind]() {
        emit spawnNodeRequested(kind);
    });

    return btn;
}

QPushButton* BottomNodeDock::createActionBtn(IconType iconType, const QString& title, const QString& tooltip) {
    auto* btn = new QPushButton(m_mainDockWidget);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#38bdf8"));
    btn->setIconSize(QSize(16, 16));
    btn->setToolTip(tooltip.isEmpty() ? title : tooltip);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

} // namespace UI
