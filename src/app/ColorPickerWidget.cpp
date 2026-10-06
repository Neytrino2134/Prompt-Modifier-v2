#include "ColorPickerWidget.h"
#include <QFrame>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QColorDialog>

namespace UI {

ColorPickerWidget::ColorPickerWidget(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    // Current Color Swatch & Hex Input row
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);

    m_previewSwatch = new QFrame(this);
    m_previewSwatch->setFixedSize(30, 30);
    m_previewSwatch->setFrameShape(QFrame::Box);
    m_previewSwatch->setStyleSheet("border: 1px solid #475569; border-radius: 4px;");
    topRow->addWidget(m_previewSwatch);

    m_hexInput = new QLineEdit(this);
    m_hexInput->setPlaceholderText("#RRGGBB");
    m_hexInput->setMaxLength(7);
    m_hexInput->setStyleSheet("background: #0f172a; color: #f8fafc; border: 1px solid #334155; border-radius: 4px; padding: 4px 8px; font-family: monospace; font-size: 11px;");
    connect(m_hexInput, &QLineEdit::editingFinished, this, &ColorPickerWidget::onHexEdited);
    topRow->addWidget(m_hexInput, 1);

    auto* pickBtn = new QPushButton("Pick...", this);
    pickBtn->setStyleSheet("background: #1e293b; color: #e2e8f0; border: 1px solid #334155; border-radius: 4px; padding: 4px 8px; font-size: 11px;");
    connect(pickBtn, &QPushButton::clicked, this, &ColorPickerWidget::onPickCustom);
    topRow->addWidget(pickBtn);

    layout->addLayout(topRow);

    // Preset Swatches Grid (12 presets matching React ImageEditorModal)
    const QStringList presets = {
        "#ef4444", "#f97316", "#f59e0b", "#84cc16",
        "#10b981", "#06b6d4", "#3b82f6", "#8b5cf6",
        "#d946ef", "#f43f5e", "#ffffff", "#000000"
    };

    auto* gridLayout = new QGridLayout();
    gridLayout->setSpacing(5);
    gridLayout->setContentsMargins(0, 0, 0, 0);

    for (int i = 0; i < presets.size(); ++i) {
        const QString hex = presets[i];
        auto* btn = new QPushButton(this);
        btn->setFixedSize(22, 22);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(hex == "#ef4444" ? "Red (Remove Object)" : hex == "#10b981" ? "Green (Keep Object)" : hex);
        btn->setStyleSheet(QString("QPushButton { background-color: %1; border: 1px solid #475569; border-radius: 11px; } "
                                   "QPushButton:hover { border: 2px solid #ffffff; }").arg(hex));
        connect(btn, &QPushButton::clicked, this, [this, hex]() {
            setColor(QColor(hex));
            emit colorChanged(m_color);
        });
        m_presetBtns.push_back(btn);
        gridLayout->addWidget(btn, i / 6, i % 6);
    }
    layout->addLayout(gridLayout);

    // RGB label
    m_rgbLabel = new QLabel(this);
    m_rgbLabel->setStyleSheet("color: #64748b; font-size: 10px; font-family: monospace;");
    layout->addWidget(m_rgbLabel);

    updateUiFromColor();
}

void ColorPickerWidget::setColor(const QColor& c) {
    if (!c.isValid() || c == m_color) return;
    m_color = c;
    updateUiFromColor();
}

void ColorPickerWidget::updateUiFromColor() {
    if (m_previewSwatch) {
        m_previewSwatch->setStyleSheet(QString("background-color: %1; border: 1px solid #94a3b8; border-radius: 4px;").arg(m_color.name()));
    }
    if (m_hexInput && !m_hexInput->hasFocus()) {
        m_hexInput->setText(m_color.name().toUpper());
    }
    if (m_rgbLabel) {
        m_rgbLabel->setText(QString("R:%1  G:%2  B:%3").arg(m_color.red()).arg(m_color.green()).arg(m_color.blue()));
    }
}

void ColorPickerWidget::onHexEdited() {
    QString text = m_hexInput->text().trimmed();
    if (!text.startsWith('#')) text = "#" + text;
    QColor c(text);
    if (c.isValid()) {
        setColor(c);
        emit colorChanged(m_color);
    } else {
        updateUiFromColor();
    }
}

void ColorPickerWidget::onPickCustom() {
    QColor c = QColorDialog::getColor(m_color, this, "Choose Color");
    if (c.isValid()) {
        setColor(c);
        emit colorChanged(m_color);
    }
}

} // namespace UI
