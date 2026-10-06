#include "ImageEditorModal.h"
#include "../services/GeminiClient.h"
#include <QPainterPath>
#include <QColor>
#include <QMessageBox>
#include <QBuffer>
#include <QDir>
#include <QPointer>
#include <QUuid>
#include <QStandardPaths>
#include <QTimer>
#include <QGroupBox>
#include <QScrollArea>
#include <cmath>

namespace UI {

ImageEditorModal::ImageEditorModal(const QString& sourceImagePath, QWidget* parent)
    : QDialog(parent), m_sourcePath(sourceImagePath) {
    setWindowTitle("Inpainting Mask & AI Image Editor — Precision Canvas");
    resize(1280, 820);
    setMinimumSize(960, 640);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 12px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton:disabled { color: #64748b; background-color: #172033; border-color: #263449; }"
        "QComboBox { background-color: #1e293b; color: #e2e8f0; border: 1px solid #334155; border-radius: 6px; padding: 5px; min-width: 120px; font-size: 11px; }"
        "QComboBox::drop-down { border: none; }"
        "QComboBox QAbstractItemView { background-color: #1e293b; color: #f8fafc; selection-background-color: #0284c7; }"
        "QPushButton#primaryBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #06b6d4); color: #ffffff; border: none; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background-color: #0ea5e9; }"
        "QPushButton#dangerBtn { background-color: #dc2626; color: #ffffff; border: 1px solid #ef4444; }"
        "QPushButton#dangerBtn:hover { background-color: #b91c1c; }"
        "QPushButton#tealBtn { background-color: #0d9488; color: #ffffff; border: 1px solid #14b8a6; }"
        "QPushButton#tealBtn:hover { background-color: #0f766e; }"
        "QLineEdit, QTextEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px; font-size: 12px; }"
        "QLineEdit:focus, QTextEdit:focus { border-color: #00d2ff; }"
        "QLabel { color: #94a3b8; font-size: 11px; }"
        "QCheckBox { color: #cbd5e1; font-size: 11px; spacing: 6px; }"
        "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 14px; margin: -4px 0; border-radius: 7px; }"
    );

    m_sourceImage.load(m_sourcePath);
    setupUi();
}

ImageEditorModal::~ImageEditorModal() {
    if (!m_taskId.isEmpty()) {
        Services::GenerationQueue::instance().cancel(m_taskId);
    }
}

void ImageEditorModal::setInitialMask(const QString& path) {
    if (m_paintCanvas) m_paintCanvas->setMask(QImage(path));
}

void ImageEditorModal::setInitialPrompt(const QString& prompt) {
    if (m_promptEdit) m_promptEdit->setText(prompt);
}

void ImageEditorModal::setGenerationSettings(const QString& model, const QString& ratio, const QString& resolution) {
    m_model = model;
    m_ratio = ratio;
    m_resolution = resolution;
}

void ImageEditorModal::setupUi() {
    m_promptEdit = new QLineEdit(this);
    m_promptEdit->setObjectName("promptEdit");
    m_promptEdit->setPlaceholderText("Inpaint / modification prompt (e.g. 'cybernetic arm')...");

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(8);

    // ========================================================================
    // Center Row: Left Sidebar (260px) + Viewport (Flex 1) + Right Panel (230px)
    // ========================================================================
    auto* centerRow = new QHBoxLayout();
    centerRow->setSpacing(8);

    // ------------------------------------------------------------------------
    // LEFT SIDEBAR: Canvas Resolution, Aspect, Background, Transforms & AI
    // ------------------------------------------------------------------------
    auto* leftSidebar = new QWidget(this);
    leftSidebar->setFixedWidth(260);
    leftSidebar->setStyleSheet("background-color: #1e293b; border: 1px solid #334155; border-radius: 8px;");
    auto* sideScroll = new QScrollArea(this);
    sideScroll->setWidgetResizable(true);
    sideScroll->setFrameShape(QFrame::NoFrame);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->setFixedWidth(260);
    sideScroll->setStyleSheet("background: transparent; border: none;");

    auto* leftLayout = new QVBoxLayout(leftSidebar);
    leftLayout->setContentsMargins(12, 12, 12, 12);
    leftLayout->setSpacing(10);

    // 1. Canvas Resolution
    leftLayout->addWidget(new QLabel("CANVAS RESOLUTION", leftSidebar));
    m_resCombo = new QComboBox(leftSidebar);
    m_resCombo->addItems({"Auto (Fit Image)", "1920x1080", "1080x1920", "512x512", "1024x1024", "2048x2048", "4096x4096"});
    connect(m_resCombo, &QComboBox::currentIndexChanged, this, &ImageEditorModal::onResolutionChanged);
    leftLayout->addWidget(m_resCombo);

    m_canvasDimLabel = new QLabel(QString("%1 x %2 px").arg(m_sourceImage.width()).arg(m_sourceImage.height()), leftSidebar);
    m_canvasDimLabel->setAlignment(Qt::AlignRight);
    m_canvasDimLabel->setStyleSheet("color: #64748b; font-size: 10px; font-family: monospace;");
    leftLayout->addWidget(m_canvasDimLabel);

    // 2. Aspect Ratio
    leftLayout->addWidget(new QLabel("ASPECT RATIO", leftSidebar));
    m_ratioCombo = new QComboBox(leftSidebar);
    m_ratioCombo->addItems({"Free", "16:9", "9:16", "4:3", "3:4", "1:1"});
    connect(m_ratioCombo, &QComboBox::currentIndexChanged, this, &ImageEditorModal::onAspectRatioChanged);
    leftLayout->addWidget(m_ratioCombo);

    // 3. Canvas Background
    leftLayout->addWidget(new QLabel("BACKGROUND", leftSidebar));
    auto* bgRow = new QHBoxLayout();
    bgRow->setSpacing(5);

    auto addBgBtn = [this, bgRow, leftSidebar](const QString& title, const QString& val, const QString& style) {
        auto* btn = new QPushButton(title, leftSidebar);
        btn->setFixedSize(26, 26);
        btn->setToolTip(val);
        btn->setStyleSheet(style);
        connect(btn, &QPushButton::clicked, this, [this, val]() { onBackgroundButtonClicked(val); });
        bgRow->addWidget(btn);
        m_bgButtons.push_back(btn);
    };

    addBgBtn("🏁", "checkerboard", "background: #334155; border: 1px solid #475569; border-radius: 4px; font-size: 11px;");
    addBgBtn("", "#ffffff", "background-color: #ffffff; border: 1px solid #475569; border-radius: 13px;");
    addBgBtn("", "#808080", "background-color: #808080; border: 1px solid #475569; border-radius: 13px;");
    addBgBtn("", "#000000", "background-color: #000000; border: 1px solid #475569; border-radius: 13px;");
    addBgBtn("", "#1f2937", "background-color: #1f2937; border: 1px solid #475569; border-radius: 13px;");

    auto* customBgBtn = new QPushButton("🎨", leftSidebar);
    customBgBtn->setFixedSize(26, 26);
    customBgBtn->setToolTip("Custom Background Color");
    customBgBtn->setStyleSheet("background: #0f172a; border: 1px solid #475569; border-radius: 4px; font-size: 11px;");
    connect(customBgBtn, &QPushButton::clicked, this, &ImageEditorModal::onPickCustomBackground);
    bgRow->addWidget(customBgBtn);

    leftLayout->addLayout(bgRow);

    // 4. Transform Settings
    leftLayout->addWidget(new QLabel("TRANSFORM SETTINGS", leftSidebar));
    m_snapCheck = new QCheckBox("Snap to edges & center", leftSidebar);
    m_snapCheck->setChecked(true);
    connect(m_snapCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_paintCanvas) m_paintCanvas->setSnappingEnabled(val);
    });
    leftLayout->addWidget(m_snapCheck);

    m_freeAspectCheck = new QCheckBox("Free aspect ratio resize", leftSidebar);
    m_freeAspectCheck->setChecked(false);
    connect(m_freeAspectCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_paintCanvas) m_paintCanvas->setFreeAspect(val);
    });
    leftLayout->addWidget(m_freeAspectCheck);

    // 5. Brush Settings
    leftLayout->addWidget(new QLabel("BRUSH / PENCIL SETTINGS", leftSidebar));
    auto* brushSizeRow = new QHBoxLayout();
    brushSizeRow->addWidget(new QLabel("Size:", leftSidebar));
    m_brushSizeSlider = new QSlider(Qt::Horizontal, leftSidebar);
    m_brushSizeSlider->setRange(1, 500);
    m_brushSizeSlider->setValue(35);
    connect(m_brushSizeSlider, &QSlider::valueChanged, this, &ImageEditorModal::onBrushSizeChanged);
    brushSizeRow->addWidget(m_brushSizeSlider, 1);
    m_brushSizeLabel = new QLabel("35px", leftSidebar);
    m_brushSizeLabel->setFixedWidth(38);
    brushSizeRow->addWidget(m_brushSizeLabel);
    leftLayout->addLayout(brushSizeRow);

    auto* opacityRow = new QHBoxLayout();
    opacityRow->addWidget(new QLabel("Opacity:", leftSidebar));
    m_opacitySlider = new QSlider(Qt::Horizontal, leftSidebar);
    m_opacitySlider->setRange(10, 100);
    m_opacitySlider->setValue(80);
    connect(m_opacitySlider, &QSlider::valueChanged, this, &ImageEditorModal::onOpacityChanged);
    opacityRow->addWidget(m_opacitySlider, 1);
    m_opacityLabel = new QLabel("80%", leftSidebar);
    m_opacityLabel->setFixedWidth(38);
    opacityRow->addWidget(m_opacityLabel);
    leftLayout->addLayout(opacityRow);

    // 6. AI Actions Section
    leftLayout->addWidget(new QLabel("AI TOOLS & REQUESTS", leftSidebar));
    leftLayout->addWidget(m_promptEdit);

    m_sendModificationBtn = new QPushButton("Send AI Request", leftSidebar);
    connect(m_sendModificationBtn, &QPushButton::clicked, this, &ImageEditorModal::onRequestModification);
    leftLayout->addWidget(m_sendModificationBtn);

    auto* aiRow = new QHBoxLayout();
    aiRow->setSpacing(6);
    m_removeObjectBtn = new QPushButton("Remove Object", leftSidebar);
    m_removeObjectBtn->setObjectName("dangerBtn");
    m_removeObjectBtn->setToolTip("Remove areas painted in RED, preserve GREEN");
    connect(m_removeObjectBtn, &QPushButton::clicked, this, &ImageEditorModal::onRemoveObject);
    aiRow->addWidget(m_removeObjectBtn);

    m_removeBgBtn = new QPushButton("Remove BG", leftSidebar);
    m_removeBgBtn->setObjectName("tealBtn");
    m_removeBgBtn->setToolTip("Replace background with solid black, keeping subject");
    connect(m_removeBgBtn, &QPushButton::clicked, this, &ImageEditorModal::onRemoveBackground);
    aiRow->addWidget(m_removeBgBtn);
    leftLayout->addLayout(aiRow);

    m_runInpaintBtn = new QPushButton("⚡ RUN INPAINT (Gemini)", leftSidebar);
    m_runInpaintBtn->setObjectName("primaryBtn");
    connect(m_runInpaintBtn, &QPushButton::clicked, this, &ImageEditorModal::onRunInpaint);
    leftLayout->addWidget(m_runInpaintBtn);

    leftLayout->addStretch(1);
    sideScroll->setWidget(leftSidebar);
    centerRow->addWidget(sideScroll);

    // ------------------------------------------------------------------------
    // CENTER VIEWPORT: Canvas with Floating Toolbars
    // ------------------------------------------------------------------------
    auto* canvasContainer = new QWidget(this);
    canvasContainer->setStyleSheet("background-color: #030712; border: 1px solid #334155; border-radius: 8px;");
    auto* canvasContainerLayout = new QVBoxLayout(canvasContainer);
    canvasContainerLayout->setContentsMargins(0, 0, 0, 0);
    canvasContainerLayout->setSpacing(0);

    // Floating Toolbars Container (Top overlay bar)
    auto* floatingBar = new QWidget(canvasContainer);
    floatingBar->setStyleSheet("background-color: rgba(15, 23, 42, 0.85); border-bottom: 1px solid #334155; padding: 4px;");
    auto* floatingLayout = new QHBoxLayout(floatingBar);
    floatingLayout->setContentsMargins(8, 4, 8, 4);
    floatingLayout->setSpacing(6);

    auto addToolBtn = [this, floatingLayout, floatingBar](const QString& title, MaskPaintCanvas::Tool tool) -> QPushButton* {
        auto* btn = new QPushButton(title, floatingBar);
        btn->setCheckable(true);
        btn->setStyleSheet("QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; padding: 4px 8px; border-radius: 4px; font-size: 11px; } "
                           "QPushButton:checked { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; font-weight: bold; }");
        connect(btn, &QPushButton::clicked, this, [this, tool]() { onToolButtonClicked(tool); });
        floatingLayout->addWidget(btn);
        m_toolButtons.push_back(btn);
        return btn;
    };

    m_transformBtn = addToolBtn("📐 Transform", MaskPaintCanvas::Tool::Transform);
    m_handBtn = addToolBtn("✋ Hand", MaskPaintCanvas::Tool::Hand);
    m_zoomBtn = addToolBtn("🔍 Zoom", MaskPaintCanvas::Tool::Zoom);
    m_pencilBtn = addToolBtn("✏️ Pencil", MaskPaintCanvas::Tool::Pencil);
    m_colorRectBtn = addToolBtn("▢ Rectangle", MaskPaintCanvas::Tool::ColorRectangle);
    m_eyedropperBtn = addToolBtn("💉 Eyedropper", MaskPaintCanvas::Tool::Eyedropper);

    auto* sep1 = new QFrame(floatingBar);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setStyleSheet("color: #475569;");
    floatingLayout->addWidget(sep1);

    m_brushBtn = addToolBtn("🖌️ Mask Brush", MaskPaintCanvas::Tool::Brush);
    m_eraserBtn = new QPushButton("🧹 Mask Eraser", floatingBar);
    m_eraserBtn->setCheckable(true);
    m_eraserBtn->setStyleSheet("QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; padding: 4px 8px; border-radius: 4px; font-size: 11px; } "
                               "QPushButton:checked { background-color: #ef4444; border-color: #f87171; color: #ffffff; font-weight: bold; }");
    connect(m_eraserBtn, &QPushButton::toggled, this, &ImageEditorModal::onToggleEraser);
    floatingLayout->addWidget(m_eraserBtn);

    m_clearMaskBtn = new QPushButton("🗑️ Clear Mask", floatingBar);
    connect(m_clearMaskBtn, &QPushButton::clicked, this, &ImageEditorModal::onClearMask);
    floatingLayout->addWidget(m_clearMaskBtn);

    floatingLayout->addStretch(1);

    // Transform Fit/Fill/Flip buttons
    auto* fitImgBtn = new QPushButton("⛶ Fit", floatingBar);
    fitImgBtn->setToolTip("Fit Image to Canvas Bounds");
    connect(fitImgBtn, &QPushButton::clicked, this, &ImageEditorModal::onFitImage);
    floatingLayout->addWidget(fitImgBtn);

    auto* fillImgBtn = new QPushButton("⬛ Fill", floatingBar);
    fillImgBtn->setToolTip("Scale Image to Fill Canvas");
    connect(fillImgBtn, &QPushButton::clicked, this, &ImageEditorModal::onFillImage);
    floatingLayout->addWidget(fillImgBtn);

    auto* flipImgBtn = new QPushButton("↔ Flip", floatingBar);
    flipImgBtn->setToolTip("Flip Image Horizontally");
    connect(flipImgBtn, &QPushButton::clicked, this, &ImageEditorModal::onFlipImage);
    floatingLayout->addWidget(flipImgBtn);

    canvasContainerLayout->addWidget(floatingBar);

    // Actual Canvas Viewport
    m_paintCanvas = new MaskPaintCanvas(canvasContainer);
    m_paintCanvas->setMinimumSize(320, 240);
    m_paintCanvas->setImage(m_sourceImage);
    canvasContainerLayout->addWidget(m_paintCanvas, 1);

    centerRow->addWidget(canvasContainer, 1);

    // ------------------------------------------------------------------------
    // RIGHT PANEL: Palette & Color Swatches
    // ------------------------------------------------------------------------
    auto* rightPanel = new QWidget(this);
    rightPanel->setFixedWidth(230);
    rightPanel->setStyleSheet("background-color: #1e293b; border: 1px solid #334155; border-radius: 8px;");
    auto* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(12, 12, 12, 12);
    rightLayout->setSpacing(12);

    rightLayout->addWidget(new QLabel("PALETTE & COLOR", rightPanel));
    m_colorPicker = new ColorPickerWidget(rightPanel);
    connect(m_colorPicker, &ColorPickerWidget::colorChanged, this, &ImageEditorModal::onColorChanged);
    rightLayout->addWidget(m_colorPicker);

    // Tips box
    auto* tipsBox = new QFrame(rightPanel);
    tipsBox->setStyleSheet("background-color: #0f172a; border: 1px solid #334155; border-radius: 6px; padding: 8px;");
    auto* tipsLayout = new QVBoxLayout(tipsBox);
    tipsLayout->setContentsMargins(6, 6, 6, 6);
    tipsLayout->setSpacing(6);

    auto* tipsTitle = new QLabel("🎨 AI Marking Tips:", tipsBox);
    tipsTitle->setStyleSheet("color: #38bdf8; font-weight: bold; font-size: 11px;");
    tipsLayout->addWidget(tipsTitle);

    auto addTip = [tipsLayout, tipsBox](const QString& text) {
        auto* lbl = new QLabel(text, tipsBox);
        lbl->setWordWrap(true);
        lbl->setStyleSheet("color: #94a3b8; font-size: 10px;");
        tipsLayout->addWidget(lbl);
    };

    addTip("• Red markings (#ef4444): Remove object");
    addTip("• Green markings (#10b981): Preserve object");
    addTip("• Eyedropper: Pick color from canvas");
    addTip("• Wheel: Zoom · Space+drag: Pan");
    addTip("• [ and ]: Adjust brush size");
    addTip("• Ctrl+Z / Ctrl+Y: Undo / Redo");

    rightLayout->addWidget(tipsBox);
    rightLayout->addStretch(1);
    centerRow->addWidget(rightPanel);

    mainLayout->addLayout(centerRow, 1);

    // ========================================================================
    // Bottom Controls & Status Bar
    // ========================================================================
    auto* bottomControls = new QWidget(this);
    auto* bottomLayout = new QHBoxLayout(bottomControls);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(8);

    m_fitBtn = new QPushButton("Fit view", bottomControls);
    m_actualBtn = new QPushButton("100%", bottomControls);
    auto* zoomOut = new QPushButton("−", bottomControls);
    zoomOut->setFixedWidth(28);
    auto* zoomIn = new QPushButton("+", bottomControls);
    zoomIn->setFixedWidth(28);

    m_zoomSlider = new QSlider(Qt::Horizontal, bottomControls);
    m_zoomSlider->setRange(5, 500);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(100);

    m_zoomLabel = new QLabel("100%", bottomControls);
    m_zoomLabel->setFixedWidth(40);

    bottomLayout->addWidget(m_fitBtn);
    bottomLayout->addWidget(m_actualBtn);
    bottomLayout->addWidget(zoomOut);
    bottomLayout->addWidget(m_zoomSlider);
    bottomLayout->addWidget(zoomIn);
    bottomLayout->addWidget(m_zoomLabel);

    m_undoBtn = new QPushButton("Undo", bottomControls);
    m_undoBtn->setToolTip("Ctrl+Z");
    m_redoBtn = new QPushButton("Redo", bottomControls);
    m_redoBtn->setToolTip("Ctrl+Y");
    m_resetBtn = new QPushButton("Reset", bottomControls);
    m_resetBtn->setToolTip("Reset canvas transform and clear edits");

    bottomLayout->addWidget(m_undoBtn);
    bottomLayout->addWidget(m_redoBtn);
    bottomLayout->addWidget(m_resetBtn);

    bottomLayout->addSpacing(12);

    m_statusLabel = new QLabel("Ready. Paint mask or draw color annotations.", bottomControls);
    m_statusLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    bottomLayout->addWidget(m_statusLabel, 1);

    m_cancelBtn = new QPushButton("Cancel", bottomControls);
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomLayout->addWidget(m_cancelBtn);

    m_applyBtn = new QPushButton("Apply & Close", bottomControls);
    m_applyBtn->setObjectName("primaryBtn");
    connect(m_applyBtn, &QPushButton::clicked, this, &ImageEditorModal::onApplyAndClose);
    bottomLayout->addWidget(m_applyBtn);

    mainLayout->addWidget(bottomControls);

    // Connect Canvas signals
    connect(m_fitBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::fitView);
    connect(m_actualBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::actualSize);
    auto zoomFunc = [this](double factor) {
        m_paintCanvas->zoomAt(m_paintCanvas->zoom() * factor, QPointF(m_paintCanvas->width() / 2.0, m_paintCanvas->height() / 2.0));
    };
    connect(zoomOut, &QPushButton::clicked, this, [zoomFunc]() { zoomFunc(0.8); });
    connect(zoomIn, &QPushButton::clicked, this, [zoomFunc]() { zoomFunc(1.25); });

    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int val) {
        if (m_paintCanvas && std::abs(m_paintCanvas->zoom() * 100.0 - val) > 1.0) {
            m_paintCanvas->zoomAt(val / 100.0, QPointF(m_paintCanvas->width() / 2.0, m_paintCanvas->height() / 2.0));
        }
    });

    connect(m_undoBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::undo);
    connect(m_redoBtn, &QPushButton::clicked, m_paintCanvas, &MaskPaintCanvas::redo);
    connect(m_resetBtn, &QPushButton::clicked, this, &ImageEditorModal::onResetCanvas);

    connect(m_paintCanvas, &MaskPaintCanvas::viewChanged, this, [this](double val) {
        m_zoomLabel->setText(QString("%1%").arg(qRound(val * 100)));
        if (!m_zoomSlider->isSliderDown()) m_zoomSlider->setValue(qRound(val * 100));
    });

    connect(m_paintCanvas, &MaskPaintCanvas::historyChanged, this, [this](bool u, bool r) {
        m_undoBtn->setEnabled(u);
        m_redoBtn->setEnabled(r);
    });

    connect(m_paintCanvas, &MaskPaintCanvas::brushSizeChanged, m_brushSizeSlider, &QSlider::setValue);
    connect(m_paintCanvas, &MaskPaintCanvas::colorPicked, this, &ImageEditorModal::onColorPickedFromCanvas);
    connect(m_paintCanvas, &MaskPaintCanvas::canvasSizeChanged, this, [this](const QSize&) { updateCanvasSizeDisplay(); });

    m_undoBtn->setEnabled(false);
    m_redoBtn->setEnabled(false);

    // Initial tool selection: Transform
    onToolButtonClicked(MaskPaintCanvas::Tool::Transform);

    // Initial fit view
    QTimer::singleShot(0, m_paintCanvas, &MaskPaintCanvas::fitView);
}

void ImageEditorModal::updateCanvasSizeDisplay() {
    if (m_canvasDimLabel && m_paintCanvas) {
        const QSize sz = m_paintCanvas->canvasSize();
        m_canvasDimLabel->setText(QString("%1 x %2 px").arg(sz.width()).arg(sz.height()));
    }
}

void ImageEditorModal::updateToolButtonsState() {
    const MaskPaintCanvas::Tool curTool = m_paintCanvas ? m_paintCanvas->tool() : MaskPaintCanvas::Tool::Transform;
    if (m_transformBtn) m_transformBtn->setChecked(curTool == MaskPaintCanvas::Tool::Transform);
    if (m_handBtn) m_handBtn->setChecked(curTool == MaskPaintCanvas::Tool::Hand);
    if (m_zoomBtn) m_zoomBtn->setChecked(curTool == MaskPaintCanvas::Tool::Zoom);
    if (m_pencilBtn) m_pencilBtn->setChecked(curTool == MaskPaintCanvas::Tool::Pencil);
    if (m_colorRectBtn) m_colorRectBtn->setChecked(curTool == MaskPaintCanvas::Tool::ColorRectangle);
    if (m_eyedropperBtn) m_eyedropperBtn->setChecked(curTool == MaskPaintCanvas::Tool::Eyedropper);
    if (m_brushBtn) m_brushBtn->setChecked(curTool == MaskPaintCanvas::Tool::Brush && !m_paintCanvas->isEraser());
}

void ImageEditorModal::onToolButtonClicked(MaskPaintCanvas::Tool tool) {
    if (!m_paintCanvas) return;
    if (tool == MaskPaintCanvas::Tool::Brush) {
        m_paintCanvas->setEraser(false);
        if (m_eraserBtn) m_eraserBtn->setChecked(false);
    }
    m_paintCanvas->setTool(tool);
    updateToolButtonsState();
}

void ImageEditorModal::onBrushSizeChanged(int val) {
    if (m_brushSizeLabel) m_brushSizeLabel->setText(QString("%1px").arg(val));
    if (m_paintCanvas) m_paintCanvas->setBrushSize(val);
}

void ImageEditorModal::onOpacityChanged(int val) {
    if (m_opacityLabel) m_opacityLabel->setText(QString("%1%").arg(val));
    if (m_paintCanvas) m_paintCanvas->setBrushOpacity(val / 100.0f);
}

void ImageEditorModal::onToggleEraser(bool checked) {
    if (!m_paintCanvas) return;
    m_paintCanvas->setEraser(checked);
    if (checked) {
        m_paintCanvas->setTool(MaskPaintCanvas::Tool::Brush);
    }
    updateToolButtonsState();
}

void ImageEditorModal::onClearMask() {
    if (m_paintCanvas) m_paintCanvas->clearMask();
}

void ImageEditorModal::onResolutionChanged(int index) {
    if (!m_paintCanvas || !m_resCombo) return;
    const QString val = m_resCombo->itemText(index);
    if (val.startsWith("Auto")) {
        m_paintCanvas->setResolution("auto");
        if (m_ratioCombo) m_ratioCombo->setEnabled(true);
    } else {
        m_paintCanvas->setResolution(val);
        if (m_ratioCombo) m_ratioCombo->setEnabled(false);
    }
}

void ImageEditorModal::onAspectRatioChanged(int index) {
    if (!m_paintCanvas || !m_ratioCombo) return;
    const QString val = m_ratioCombo->itemText(index).toLower();
    m_paintCanvas->setAspectRatio(val);
}

void ImageEditorModal::onBackgroundButtonClicked(const QString& bg) {
    if (m_paintCanvas) m_paintCanvas->setBackgroundType(bg);
}

void ImageEditorModal::onPickCustomBackground() {
    QColor c = QColorDialog::getColor(Qt::white, this, "Choose Background Color");
    if (c.isValid() && m_paintCanvas) {
        m_paintCanvas->setBackgroundType(c.name());
    }
}

void ImageEditorModal::onColorChanged(const QColor& c) {
    if (m_paintCanvas) m_paintCanvas->setDrawColor(c);
}

void ImageEditorModal::onColorPickedFromCanvas(const QColor& c) {
    if (m_colorPicker) m_colorPicker->setColor(c);
    if (m_paintCanvas) m_paintCanvas->setDrawColor(c);
    m_statusLabel->setText(QString("Picked color: %1").arg(c.name()));
}

void ImageEditorModal::onFitImage() {
    if (m_paintCanvas) m_paintCanvas->fitImageToCanvas();
}

void ImageEditorModal::onFillImage() {
    if (m_paintCanvas) m_paintCanvas->fillImageToCanvas();
}

void ImageEditorModal::onFlipImage() {
    if (m_paintCanvas) m_paintCanvas->toggleFlip();
}

void ImageEditorModal::onResetCanvas() {
    if (m_paintCanvas) m_paintCanvas->resetCanvas();
}

void ImageEditorModal::onRemoveObject() {
    if (!m_paintCanvas || m_isProcessing) return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending image + markings to REMOVE RED objects and KEEP GREEN objects...");

    m_paintCanvas->commitStroke();

    // Composite base image + raster colored markings
    QImage composite = m_paintCanvas->sourceImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&composite);
        if (!m_paintCanvas->getRasterEdits().isNull()) {
            p.drawImage(0, 0, m_paintCanvas->getRasterEdits());
        }
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    const QString tempMarked = dir + "/obj_remove_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    composite.save(tempMarked, "PNG");

    const QString prompt = "Modify the image based on the colored markings: 1. REMOVE objects covered in RED. 2. STRICTLY PRESERVE and do NOT change objects covered in GREEN. Fill the removed red areas naturally to match the surroundings.";

    Services::ImageRequest request;
    request.images << tempMarked;
    request.prompt = prompt;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Remove Object";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard, tempMarked](bool success, const QString& path, const QString& error) {
            QFile::remove(tempMarked);
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Object removal complete: " + path : "Removal failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRemoveBackground() {
    if (!m_paintCanvas || m_isProcessing) return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending image to replace background with solid pure black...");

    m_paintCanvas->commitStroke();

    const QString prompt = "Replace the background with solid pure black color (#000000). Keep the main subject exactly identical.";

    Services::ImageRequest request;
    request.images << m_sourcePath;
    request.prompt = prompt;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Remove Background";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard](bool success, const QString& path, const QString& error) {
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Background removal complete: " + path : "Removal failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRequestModification() {
    QString p = m_promptEdit ? m_promptEdit->text().trimmed() : "";
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter a modification description.");
        return;
    }

    if (!m_paintCanvas || m_isProcessing) return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Requesting image modifications from Gemini engine...");

    m_paintCanvas->commitStroke();

    QImage composite = m_paintCanvas->sourceImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter painter(&composite);
        if (!m_paintCanvas->getRasterEdits().isNull()) {
            painter.drawImage(0, 0, m_paintCanvas->getRasterEdits());
        }
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    const QString tempMarked = dir + "/mod_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    composite.save(tempMarked, "PNG");

    Services::ImageRequest request;
    request.images << tempMarked;
    request.prompt = p;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Modification";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard, tempMarked](bool success, const QString& path, const QString& error) {
            QFile::remove(tempMarked);
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Modification complete: " + path : "Modification failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRunInpaint() {
    QString p = m_promptEdit ? m_promptEdit->text().trimmed() : "";
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter an inpainting prompt.");
        return;
    }

    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending base image + painted mask to Gemini Image Inpainting engine...");
    m_runInpaintBtn->setEnabled(false);

    m_paintCanvas->commitStroke();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    m_maskPath = dir + "/mask_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    if (!m_paintCanvas->getMask().save(m_maskPath, "PNG")) {
        m_statusLabel->setText("Cannot save selection mask.");
        m_runInpaintBtn->setEnabled(true);
        return;
    }

    Services::ImageRequest request;
    request.images << m_sourcePath;
    request.maskPath = m_maskPath;
    request.prompt = p;
    request.model = m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Mask Editor";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(request,
        [guard](bool success, const QString& path, const QString& error) {
            if (!guard) return;
            guard->m_taskId.clear();
            guard->m_runInpaintBtn->setEnabled(true);
            guard->m_statusLabel->setText(success ? "Image edited: " + path : "Editing failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
                guard->m_maskPath.clear();
                guard->m_applied = true;
            }
        });
}

void ImageEditorModal::onApplyAndClose() {
    if (!m_taskId.isEmpty()) {
        m_statusLabel->setText("Wait for generation or cancel before applying.");
        return;
    }
    m_paintCanvas->commitStroke();

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);

    // Save mask if painted
    const QImage mask = getGeneratedMask();
    if (!mask.isNull()) {
        m_maskPath = dir + "/mask_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
        mask.save(m_maskPath, "PNG");
    }

    // Save composite if transformed or has raster edits
    const QImage composite = m_paintCanvas->renderComposite();
    if (!composite.isNull()) {
        m_outputPath = dir + "/composite_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
        composite.save(m_outputPath, "PNG");
        m_sourcePath = m_outputPath;
    }

    m_applied = true;
    accept();
}

QString ImageEditorModal::getPrompt() const {
    return m_promptEdit ? m_promptEdit->text().trimmed() : "";
}

QImage ImageEditorModal::getGeneratedMask() const {
    return m_paintCanvas ? m_paintCanvas->getMask() : QImage();
}

} // namespace UI
