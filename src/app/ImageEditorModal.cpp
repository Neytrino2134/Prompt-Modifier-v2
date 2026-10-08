#include "DialogChrome.h"
#include "ImageEditorModal.h"
#include "../pixflow/ui/MainWindow.h"
#include "../pixflow/capture/CaptureOverlayWidget.h"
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
#include <QTabWidget>
#include <QGroupBox>
#include <QScrollArea>
#include <cmath>

namespace UI {

ImageEditorModal::ImageEditorModal(const QString &sourceImagePath, QWidget *parent)
    : QDialog(parent), m_sourcePath(sourceImagePath) {
    setWindowTitle("Image Editor — Prompt Modifier 2");
    resize(1280, 820);
    setMinimumSize(960, 640);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: "
        "6px; padding: 6px 12px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton:disabled { color: #64748b; background-color: #172033; border-color: #263449; }"
        "QComboBox { background-color: #1e293b; color: #e2e8f0; border: 1px solid #334155; border-radius: "
        "6px; padding: 5px; min-width: 120px; font-size: 11px; }"
        "QComboBox::drop-down { border: none; }"
        "QComboBox QAbstractItemView { background-color: #1e293b; color: #f8fafc; "
        "selection-background-color: #0284c7; }"
        "QPushButton#primaryBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, "
        "stop:1 #06b6d4); color: #ffffff; border: none; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background-color: #0ea5e9; }"
        "QPushButton#dangerBtn { background-color: #dc2626; color: #ffffff; border: 1px solid #ef4444; }"
        "QPushButton#dangerBtn:hover { background-color: #b91c1c; }"
        "QPushButton#tealBtn { background-color: #0d9488; color: #ffffff; border: 1px solid #14b8a6; }"
        "QPushButton#tealBtn:hover { background-color: #0f766e; }"
        "QLineEdit, QTextEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; "
        "border-radius: 6px; padding: 6px; font-size: 12px; }"
        "QLineEdit:focus, QTextEdit:focus { border-color: #00d2ff; }"
        "QLabel { color: #94a3b8; font-size: 11px; }"
        "QCheckBox { color: #cbd5e1; font-size: 11px; spacing: 6px; }"
        "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 14px; margin: "
        "-4px 0; border-radius: 7px; }");

    m_sourceImage.load(m_sourcePath);
    setupRasterEditor();
    installDialogChrome(this,static_cast<QVBoxLayout*>(layout()));
    Design::applyDialog(this);
}

ImageEditorModal::~ImageEditorModal() {
    for (const auto& window : m_captureWindows) if (window) window->show();
    if (!m_taskId.isEmpty()) {
        Services::GenerationQueue::instance().cancel(m_taskId);
    }
}

void ImageEditorModal::setInitialMask(const QString &path) {
    if (m_paintCanvas)
        m_paintCanvas->setMask(QImage(path));
    if (!path.isEmpty()) m_editorTabs->setCurrentIndex(1);
}

void ImageEditorModal::setInitialPrompt(const QString &prompt) {
    if (m_promptEdit)
        m_promptEdit->setText(prompt);
}

void ImageEditorModal::setGenerationSettings(const QString &model, const QString &ratio,
                                             const QString &resolution) {
    m_model = model;
    m_ratio = ratio;
    m_resolution = resolution;
}

void ImageEditorModal::updateCanvasSizeDisplay() {
    if (m_canvasDimLabel && m_paintCanvas) {
        const QSize sz = m_paintCanvas->canvasSize();
        m_canvasDimLabel->setText(QString("%1 x %2 px").arg(sz.width()).arg(sz.height()));
    }
}

void ImageEditorModal::updateToolButtonsState() {
    const MaskPaintCanvas::Tool curTool =
        m_paintCanvas ? m_paintCanvas->tool() : MaskPaintCanvas::Tool::Transform;
    if (m_transformBtn)
        m_transformBtn->setChecked(curTool == MaskPaintCanvas::Tool::Transform);
    if (m_handBtn)
        m_handBtn->setChecked(curTool == MaskPaintCanvas::Tool::Hand);
    if (m_zoomBtn)
        m_zoomBtn->setChecked(curTool == MaskPaintCanvas::Tool::Zoom);
    if (m_pencilBtn)
        m_pencilBtn->setChecked(curTool == MaskPaintCanvas::Tool::Pencil);
    if (m_colorRectBtn)
        m_colorRectBtn->setChecked(curTool == MaskPaintCanvas::Tool::ColorRectangle);
    if (m_eyedropperBtn)
        m_eyedropperBtn->setChecked(curTool == MaskPaintCanvas::Tool::Eyedropper);
    if (m_brushBtn)
        m_brushBtn->setChecked(curTool == MaskPaintCanvas::Tool::Brush && !m_paintCanvas->isEraser());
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
