#include "BottomNodeDock.h"

namespace UI {

BottomNodeDock::BottomNodeDock(QWidget* parent)
    : QWidget(parent) {
    setupUi();
}

void BottomNodeDock::setupUi() {
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        "UI--BottomNodeDock {"
        "  background-color: rgba(18, 22, 30, 0.90);"
        "  border: 1px solid rgba(55, 65, 85, 0.75);"
        "  border-radius: 12px;"
        "}"
        "QLabel {"
        "  color: #94a3b8;"
        "  font-size: 9px;"
        "  font-weight: bold;"
        "  letter-spacing: 0.5px;"
        "}"
        "QPushButton {"
        "  background-color: rgba(30, 36, 48, 0.85);"
        "  color: #e2e8f0;"
        "  border: 1px solid rgba(55, 65, 85, 0.5);"
        "  border-radius: 6px;"
        "  min-width: 32px;"
        "  max-width: 32px;"
        "  min-height: 32px;"
        "  max-height: 32px;"
        "  font-size: 13px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "  border: 1px solid #38bdf8;"
        "}"
        "QPushButton#actionBtn {"
        "  background-color: rgba(40, 48, 65, 0.85);"
        "  border: 1px solid rgba(70, 85, 110, 0.6);"
        "}"
        "QPushButton#actionBtn:hover {"
        "  background-color: #0369a1;"
        "}"
        "QPushButton#editorBtn {"
        "  background-color: rgba(210, 80, 40, 0.85);"
        "  border: 1px solid rgba(250, 120, 70, 0.8);"
        "  color: #ffffff;"
        "}"
        "QPushButton#editorBtn:hover {"
        "  background-color: #ea580c;"
        "  border: 1px solid #fdba74;"
        "}"
    );

    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(10, 6, 10, 6);
    mainLayout->setSpacing(10);

    // 1. Catalog Group
    auto* searchBtn = createActionBtn("🔍", "Quick Search / Add Node (Tab)", "Search & add any node");
    connect(searchBtn, &QPushButton::clicked, this, &BottomNodeDock::openSearchRequested);
    auto* catBtn = createActionBtn("📋", "Catalog View", "Open prompt & nodes catalog");
    connect(catBtn, &QPushButton::clicked, this, &BottomNodeDock::openCatalogRequested);
    auto* histBtn = createActionBtn("🕒", "Generation History (Ctrl+H)", "Open generation history");
    connect(histBtn, &QPushButton::clicked, this, &BottomNodeDock::openHistoryRequested);
    auto* queueBtn = createActionBtn("⏳", "Task Queue (Ctrl+T)", "Open active background tasks");
    connect(queueBtn, &QPushButton::clicked, this, &BottomNodeDock::openQueueRequested);

    mainLayout->addWidget(createGroup("CATALOG", {searchBtn, catBtn, histBtn, queueBtn}));

    auto addSep = [this, mainLayout]() {
        auto* sep = new QFrame(this);
        sep->setFrameShape(QFrame::VLine);
        sep->setStyleSheet("background-color: rgba(55, 65, 85, 0.4); max-width: 1px; margin: 4px 0;");
        mainLayout->addWidget(sep);
    };

    addSep();

    // 2. Input Group
    auto* textInBtn = createNodeBtn("📝", "Text Input", Canvas::NodeKind::TextInput, "Base text prompt input");
    auto* imgInBtn = createNodeBtn("🖼️", "Image Input", Canvas::NodeKind::ImageInput, "Image file input & dropzone");
    auto* mediaViewerBtn = createNodeBtn("🎬", "Media Viewer", Canvas::NodeKind::MediaViewer, "Media viewer & inspector");
    auto* promptSeqBtn = createNodeBtn("📜", "Prompt Sequence", Canvas::NodeKind::PromptSequenceEditor, "Sequential prompt animator");

    mainLayout->addWidget(createGroup("INPUT", {textInBtn, imgInBtn, mediaViewerBtn, promptSeqBtn}));

    addSep();

    // 3. Processing Group
    auto* promptProcBtn = createNodeBtn("⚡", "Prompt Processor", Canvas::NodeKind::PromptProcessor, "Combines base, modifiers & style");
    auto* imgAnalyzerBtn = createNodeBtn("🔍", "Image Analyzer", Canvas::NodeKind::ImageAnalyzer, "Gemini vision descriptor analyzer");
    auto* promptAnalyzerBtn = createNodeBtn("📊", "Prompt Analyzer", Canvas::NodeKind::PromptAnalyzer, "Token weights & quality analyzer");

    mainLayout->addWidget(createGroup("PROCESSING", {promptProcBtn, imgAnalyzerBtn, promptAnalyzerBtn}));

    addSep();

    // 4. Character Group
    auto* charCardBtn = createNodeBtn("👤", "Character Card", Canvas::NodeKind::CharacterCard, "Character card profile");
    auto* charGenBtn = createNodeBtn("🧙", "Character Generator", Canvas::NodeKind::CharacterGenerator, "Consistent character sheets");
    auto* charAnalyzerBtn = createNodeBtn("🔎", "Character Analyzer", Canvas::NodeKind::CharacterAnalyzer, "Extracts facial & outfit traits");
    auto* poseBtn = createNodeBtn("🧍", "Pose Creator", Canvas::NodeKind::PoseCreator, "OpenPose skeletal reference");

    mainLayout->addWidget(createGroup("CHARACTER", {charCardBtn, charGenBtn, charAnalyzerBtn, poseBtn}));

    addSep();

    // 5. Output & Flagship AI Image Editor Group
    auto* imgOutBtn = createNodeBtn("🎨", "Image Output", Canvas::NodeKind::ImageOutput, "Imagen 3 generation output");
    auto* imgEditorBtn = createNodeBtn("⚡", "AI Image Editor", Canvas::NodeKind::ImageEditor, "Dual-slot inpainting, blend & outpainting");
    imgEditorBtn->setObjectName("editorBtn");
    auto* imgSeqBtn = createNodeBtn("🎞️", "Image Sequence", Canvas::NodeKind::ImageSequenceGenerator, "Frame sequence generator");

    mainLayout->addWidget(createGroup("OUTPUT & EDIT", {imgOutBtn, imgEditorBtn, imgSeqBtn}));

    addSep();

    // 6. AI Tools & Video Group
    auto* transBtn = createNodeBtn("🌐", "Translator", Canvas::NodeKind::Translator, "Auto prompt translation to English");
    auto* chatBtn = createNodeBtn("💬", "Gemini Chat", Canvas::NodeKind::GeminiChat, "Gemini 2.0 AI Assistant");
    auto* vidProcBtn = createNodeBtn("📽️", "Video Prompt", Canvas::NodeKind::VideoPromptProcessor, "Video prompt & camera motion");
    auto* vidOutBtn = createNodeBtn("🎥", "Video Output", Canvas::NodeKind::VideoOutput, "Video generation pipeline");
    auto* vidEditBtn = createNodeBtn("✂️", "Video Editor", Canvas::NodeKind::VideoEditor, "Video transition & clip editor");

    mainLayout->addWidget(createGroup("AI & VIDEO", {transBtn, chatBtn, vidProcBtn, vidOutBtn, vidEditBtn}));

    addSep();

    // 7. 3D & Utility Group
    auto* threeDBtn = createNodeBtn("🧊", "3D Generation", Canvas::NodeKind::ThreeDGenerator, "3D model generator (Tripo/Meshy)");
    auto* noteBtn = createNodeBtn("📌", "Note", Canvas::NodeKind::Note, "Sticky workflow note");
    auto* dataReaderBtn = createNodeBtn("👁️", "Data Reader", Canvas::NodeKind::DataReader, "JSON / CSV data reader");
    auto* rerouteBtn = createNodeBtn("•", "Reroute Dot", Canvas::NodeKind::RerouteDot, "Junction dot for wire routing");

    mainLayout->addWidget(createGroup("3D & UTILS", {threeDBtn, noteBtn, dataReaderBtn, rerouteBtn}));

    addSep();

    // 8. Pipeline Execution Group
    auto* runPipelineBtn = new QPushButton("⚡ RUN GRAPH", this);
    runPipelineBtn->setCursor(Qt::PointingHandCursor);
    runPipelineBtn->setStyleSheet(
        "QPushButton { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #ea580c, stop:1 #f97316); color: #ffffff; font-weight: bold; font-size: 11px; padding: 4px 12px; border-radius: 6px; border: 1px solid #fdba74; }"
        "QPushButton:hover { background: #ea580c; border-color: #ffffff; }"
    );
    runPipelineBtn->setToolTip("Queue Prompt / Run Entire Canvas Graph Pipeline");
    connect(runPipelineBtn, &QPushButton::clicked, this, &BottomNodeDock::runPipelineRequested);

    auto* runContainer = new QWidget(this);
    auto* runLayout = new QVBoxLayout(runContainer);
    runLayout->setContentsMargins(2, 0, 2, 0);
    runLayout->setSpacing(3);
    auto* runLbl = new QLabel("PIPELINE", runContainer);
    runLbl->setAlignment(Qt::AlignCenter);
    runLayout->addWidget(runLbl);
    runLayout->addWidget(runPipelineBtn);

    mainLayout->addWidget(runContainer);

    adjustSize();
}

QWidget* BottomNodeDock::createGroup(const QString& title, const QList<QWidget*>& buttons) {
    auto* container = new QWidget(this);
    auto* col = new QVBoxLayout(container);
    col->setContentsMargins(2, 0, 2, 0);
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

QPushButton* BottomNodeDock::createNodeBtn(const QString& icon, const QString& title, Canvas::NodeKind kind, const QString& tooltip) {
    auto* btn = new QPushButton(icon, this);
    btn->setToolTip(tooltip.isEmpty() ? title : QString("%1 — %2").arg(title, tooltip));
    connect(btn, &QPushButton::clicked, this, [this, kind]() {
        emit spawnNodeRequested(kind);
    });
    return btn;
}

QPushButton* BottomNodeDock::createActionBtn(const QString& icon, const QString& title, const QString& tooltip) {
    auto* btn = new QPushButton(icon, this);
    btn->setObjectName("actionBtn");
    btn->setToolTip(tooltip.isEmpty() ? title : QString("%1 — %2").arg(title, tooltip));
    return btn;
}

} // namespace UI
