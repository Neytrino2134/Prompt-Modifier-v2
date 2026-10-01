#include "BottomNodeDock.h"
#include <QButtonGroup>

namespace UI {

BottomNodeDock::BottomNodeDock(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void BottomNodeDock::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet("background: transparent;");

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(4);
    rootLayout->setAlignment(Qt::AlignHCenter | Qt::AlignBottom);

    // 1. Top Mini Pill Switcher (Matching reference image)
    m_topPillWidget = new QWidget(this);
    m_topPillWidget->setAttribute(Qt::WA_StyledBackground, true);
    m_topPillWidget->setStyleSheet(
        "QWidget {"
        "  background-color: rgba(18, 24, 36, 0.95);"
        "  border: 1px solid rgba(45, 55, 75, 0.8);"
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

    auto* topGroup = new QButtonGroup(this);
    topGroup->setExclusive(true);

    auto* topCatBtn = new QPushButton(this);
    topCatBtn->setIcon(VectorIcons::get(IconType::Grid2x2, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    topCatBtn->setIconSize(QSize(14, 14));
    topCatBtn->setToolTip("Catalog / Grid View");
    topCatBtn->setCheckable(true);
    topCatBtn->setCursor(Qt::PointingHandCursor);
    connect(topCatBtn, &QPushButton::clicked, this, &BottomNodeDock::openCatalogRequested);
    topGroup->addButton(topCatBtn);
    topLayout->addWidget(topCatBtn);

    auto* topNodesBtn = new QPushButton(this);
    topNodesBtn->setIcon(VectorIcons::get(IconType::TwoCapsules, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    topNodesBtn->setIconSize(QSize(14, 14));
    topNodesBtn->setToolTip("Node Palette");
    topNodesBtn->setCheckable(true);
    topNodesBtn->setChecked(true);
    topNodesBtn->setCursor(Qt::PointingHandCursor);
    topGroup->addButton(topNodesBtn);
    topLayout->addWidget(topNodesBtn);

    auto* topSearchBtn = new QPushButton(this);
    topSearchBtn->setIcon(VectorIcons::get(IconType::Search, 13, "#94a3b8", "#ffffff", "#f1f5f9"));
    topSearchBtn->setIconSize(QSize(13, 13));
    topSearchBtn->setToolTip("Quick Search / Add Node (Tab)");
    topSearchBtn->setCursor(Qt::PointingHandCursor);
    connect(topSearchBtn, &QPushButton::clicked, this, &BottomNodeDock::openSearchRequested);
    topLayout->addWidget(topSearchBtn);

    auto* topVidBtn = new QPushButton(this);
    topVidBtn->setIcon(VectorIcons::get(IconType::VideoCamera, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    topVidBtn->setIconSize(QSize(14, 14));
    topVidBtn->setToolTip("Video Nodes");
    topVidBtn->setCursor(Qt::PointingHandCursor);
    connect(topVidBtn, &QPushButton::clicked, this, [this]() {
        emit spawnNodeRequested(Canvas::NodeKind::VideoOutput);
    });
    topLayout->addWidget(topVidBtn);

    auto* topUserBtn = new QPushButton(this);
    topUserBtn->setIcon(VectorIcons::get(IconType::User, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    topUserBtn->setIconSize(QSize(14, 14));
    topUserBtn->setToolTip("Character Nodes");
    topUserBtn->setCursor(Qt::PointingHandCursor);
    connect(topUserBtn, &QPushButton::clicked, this, [this]() {
        emit spawnNodeRequested(Canvas::NodeKind::CharacterCard);
    });
    topLayout->addWidget(topUserBtn);

    auto* topEyeBtn = new QPushButton(this);
    topEyeBtn->setIcon(VectorIcons::get(IconType::Eye, 14, "#94a3b8", "#ffffff", "#f1f5f9"));
    topEyeBtn->setIconSize(QSize(14, 14));
    topEyeBtn->setToolTip("Media Preview");
    topEyeBtn->setCursor(Qt::PointingHandCursor);
    connect(topEyeBtn, &QPushButton::clicked, this, [this]() {
        emit spawnNodeRequested(Canvas::NodeKind::MediaViewer);
    });
    topLayout->addWidget(topEyeBtn);

    auto* miniSep = new QFrame(this);
    miniSep->setFrameShape(QFrame::VLine);
    miniSep->setStyleSheet("background-color: rgba(55, 68, 92, 0.6); max-width: 1px; margin: 2px 1px;");
    topLayout->addWidget(miniSep);

    auto* topCollapseBtn = new QPushButton(this);
    topCollapseBtn->setIcon(VectorIcons::get(IconType::ChevronDown, 12, "#94a3b8", "#ffffff", "#f1f5f9"));
    topCollapseBtn->setIconSize(QSize(12, 12));
    topCollapseBtn->setToolTip("Collapse Node Palette");
    topCollapseBtn->setCursor(Qt::PointingHandCursor);
    connect(topCollapseBtn, &QPushButton::clicked, this, [this, topCollapseBtn]() {
        if (m_mainDockWidget) {
            bool willShow = !m_mainDockWidget->isVisible();
            m_mainDockWidget->setVisible(willShow);
            topCollapseBtn->setIcon(VectorIcons::get(willShow ? IconType::ChevronDown : IconType::ChevronUp, 12, "#94a3b8", "#ffffff", "#f1f5f9"));
            topCollapseBtn->setToolTip(willShow ? "Collapse Node Palette" : "Expand Node Palette");
            adjustSize();
            emit dockToggled();
        }
    });
    topLayout->addWidget(topCollapseBtn);

    rootLayout->addWidget(m_topPillWidget, 0, Qt::AlignCenter);

    // 2. Main Dock Widget (Matching reference image)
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

    // Group 1: CATALOG
    auto* searchBtn = createActionBtn(IconType::Search, "Quick Search (Tab)", "Search & add any node");
    connect(searchBtn, &QPushButton::clicked, this, &BottomNodeDock::openSearchRequested);
    auto* catBtn = createActionBtn(IconType::Lines, "Catalog View", "Open prompt & nodes catalog");
    connect(catBtn, &QPushButton::clicked, this, &BottomNodeDock::openCatalogRequested);
    auto* histBtn = createActionBtn(IconType::Clock, "Generation History (Ctrl+H)", "Open generation history");
    connect(histBtn, &QPushButton::clicked, this, &BottomNodeDock::openHistoryRequested);
    auto* noteBtn = createNodeBtn(IconType::Document, "Sticky Note", Canvas::NodeKind::Note, "Sticky workflow note");
    mainLayout->addWidget(createGroup("CATALOG", {searchBtn, catBtn, histBtn, noteBtn}));

    auto addSep = [this, mainLayout]() {
        auto* sep = new QFrame(this);
        sep->setFrameShape(QFrame::VLine);
        sep->setStyleSheet("background-color: rgba(45, 55, 75, 0.6); max-width: 1px; margin: 4px 1px;");
        mainLayout->addWidget(sep);
    };

    addSep();

    // Group 2: GENERAL
    auto* promptProcBtn = createNodeBtn(IconType::PromptDoc, "Prompt Processor", Canvas::NodeKind::PromptProcessor, "Combines base, modifiers & style");
    auto* imgAnalyzerBtn = createNodeBtn(IconType::Eye, "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Gemini vision descriptor analyzer");
    mainLayout->addWidget(createGroup("GENERAL", {promptProcBtn, imgAnalyzerBtn}));

    addSep();

    // Group 3: INPUT
    auto* textInBtn = createNodeBtn(IconType::LetterT, "Text Input", Canvas::NodeKind::TextInput, "Base text prompt input");
    auto* imgInBtn = createNodeBtn(IconType::Image, "Image Input", Canvas::NodeKind::ImageInput, "Image file input & dropzone");
    auto* mediaViewerBtn = createNodeBtn(IconType::VideoPlay, "Media Viewer", Canvas::NodeKind::MediaViewer, "Media viewer & inspector");
    auto* promptSeqBtn = createNodeBtn(IconType::Stack, "Prompt Sequence", Canvas::NodeKind::PromptSequenceEditor, "Sequential prompt animator");
    mainLayout->addWidget(createGroup("INPUT", {textInBtn, imgInBtn, mediaViewerBtn, promptSeqBtn}));

    addSep();

    // Group 4: OUTPUT
    auto* imgOutBtn = createNodeBtn(IconType::Camera, "Image Output", Canvas::NodeKind::ImageOutput, "Imagen 3 generation output");
    auto* imgEditorBtn = createNodeBtn(IconType::CropPen, "AI Image Editor", Canvas::NodeKind::ImageEditor, "Dual-slot inpainting, blend & outpainting");
    auto* imgSeqBtn = createNodeBtn(IconType::FilmReel, "Image Sequence", Canvas::NodeKind::ImageSequenceGenerator, "Frame sequence generator");
    auto* charAnalyzerBtn = createNodeBtn(IconType::LetterA, "Character Analyzer", Canvas::NodeKind::CharacterAnalyzer, "Extracts facial & outfit traits");
    auto* transBtn = createNodeBtn(IconType::MoreDots, "AI Translator & Tools", Canvas::NodeKind::Translator, "Auto prompt translation & tools");
    mainLayout->addWidget(createGroup("OUTPUT", {imgOutBtn, imgEditorBtn, imgSeqBtn, charAnalyzerBtn, transBtn}));

    addSep();

    // Group 5: 3D MODELS
    auto* threeDBtn = createNodeBtn(IconType::Cube3D, "3D Generator", Canvas::NodeKind::ThreeDGenerator, "3D model generator (Tripo/Meshy)");
    mainLayout->addWidget(createGroup("3D MODELS", {threeDBtn}));

    addSep();

    // Group 6: GAMES
    auto* poseBtn = createNodeBtn(IconType::Gamepad, "Pose & Game Controller", Canvas::NodeKind::PoseCreator, "OpenPose skeletal & gaming reference");
    mainLayout->addWidget(createGroup("GAMES", {poseBtn}));

    addSep();

    // Group 7: FILE
    auto* queueBtn = createActionBtn(IconType::ArchiveBox, "Task Queue (Ctrl+T)", "Active tasks & generation queue");
    connect(queueBtn, &QPushButton::clicked, this, &BottomNodeDock::openQueueRequested);
    auto* saveBtn = createActionBtn(IconType::Save, "Save Project (Ctrl+S)", "Save canvas project");
    connect(saveBtn, &QPushButton::clicked, this, &BottomNodeDock::saveRequested);
    auto* openBtn = createActionBtn(IconType::Folder, "Open Project (Ctrl+O)", "Open canvas project");
    connect(openBtn, &QPushButton::clicked, this, &BottomNodeDock::loadRequested);
    mainLayout->addWidget(createGroup("FILE", {queueBtn, saveBtn, openBtn}));

    rootLayout->addWidget(m_mainDockWidget);
    adjustSize();
}

QWidget* BottomNodeDock::createGroup(const QString& title, const QList<QWidget*>& buttons) {
    auto* container = new QWidget(this);
    auto* col = new QVBoxLayout(container);
    col->setContentsMargins(1, 0, 1, 0);
    col->setSpacing(3);

    auto* lbl = new QLabel(title, container);
    lbl->setAlignment(Qt::AlignCenter);
    col->addWidget(lbl);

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
    auto* btn = new QPushButton(this);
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
    auto* btn = new QPushButton(this);
    btn->setIcon(VectorIcons::get(iconType, 16, "#cbd5e1", "#ffffff", "#f1f5f9"));
    btn->setIconSize(QSize(16, 16));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setToolTip(tooltip.isEmpty() ? title : QString("%1 — %2").arg(title, tooltip));
    return btn;
}

} // namespace UI
