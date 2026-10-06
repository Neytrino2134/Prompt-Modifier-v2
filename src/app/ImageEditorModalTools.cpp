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

void ImageEditorModal::onToolButtonClicked(MaskPaintCanvas::Tool tool) {
    if (!m_paintCanvas)
        return;
    if (tool == MaskPaintCanvas::Tool::Brush) {
        m_paintCanvas->setEraser(false);
        if (m_eraserBtn)
            m_eraserBtn->setChecked(false);
    }
    m_paintCanvas->setTool(tool);
    updateToolButtonsState();
}

void ImageEditorModal::onBrushSizeChanged(int val) {
    if (m_brushSizeLabel)
        m_brushSizeLabel->setText(QString("%1px").arg(val));
    if (m_paintCanvas)
        m_paintCanvas->setBrushSize(val);
}

void ImageEditorModal::onOpacityChanged(int val) {
    if (m_opacityLabel)
        m_opacityLabel->setText(QString("%1%").arg(val));
    if (m_paintCanvas)
        m_paintCanvas->setBrushOpacity(val / 100.0f);
}

void ImageEditorModal::onToggleEraser(bool checked) {
    if (!m_paintCanvas)
        return;
    m_paintCanvas->setEraser(checked);
    if (checked) {
        m_paintCanvas->setTool(MaskPaintCanvas::Tool::Brush);
    }
    updateToolButtonsState();
}

void ImageEditorModal::onClearMask() {
    if (m_paintCanvas)
        m_paintCanvas->clearMask();
}

void ImageEditorModal::onResolutionChanged(int index) {
    if (!m_paintCanvas || !m_resCombo)
        return;
    const QString val = m_resCombo->itemText(index);
    if (val.startsWith("Auto")) {
        m_paintCanvas->setResolution("auto");
        if (m_ratioCombo)
            m_ratioCombo->setEnabled(true);
    } else {
        m_paintCanvas->setResolution(val);
        if (m_ratioCombo)
            m_ratioCombo->setEnabled(false);
    }
}

void ImageEditorModal::onAspectRatioChanged(int index) {
    if (!m_paintCanvas || !m_ratioCombo)
        return;
    const QString val = m_ratioCombo->itemText(index).toLower();
    m_paintCanvas->setAspectRatio(val);
}

void ImageEditorModal::onBackgroundButtonClicked(const QString &bg) {
    if (m_paintCanvas)
        m_paintCanvas->setBackgroundType(bg);
}

void ImageEditorModal::onPickCustomBackground() {
    QColor c = QColorDialog::getColor(Qt::white, this, "Choose Background Color");
    if (c.isValid() && m_paintCanvas) {
        m_paintCanvas->setBackgroundType(c.name());
    }
}

void ImageEditorModal::onColorChanged(const QColor &c) {
    if (m_paintCanvas)
        m_paintCanvas->setDrawColor(c);
}

void ImageEditorModal::onColorPickedFromCanvas(const QColor &c) {
    if (m_colorPicker)
        m_colorPicker->setColor(c);
    if (m_paintCanvas)
        m_paintCanvas->setDrawColor(c);
    m_statusLabel->setText(QString("Picked color: %1").arg(c.name()));
}

void ImageEditorModal::onFitImage() {
    if (m_paintCanvas)
        m_paintCanvas->fitImageToCanvas();
}

void ImageEditorModal::onFillImage() {
    if (m_paintCanvas)
        m_paintCanvas->fillImageToCanvas();
}

void ImageEditorModal::onFlipImage() {
    if (m_paintCanvas)
        m_paintCanvas->toggleFlip();
}

void ImageEditorModal::onResetCanvas() {
    if (m_paintCanvas)
        m_paintCanvas->resetCanvas();
}

} // namespace UI
