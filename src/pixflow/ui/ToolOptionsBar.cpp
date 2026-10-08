#include "ToolOptionsBar.h"
#include "../hotkeys/HotkeyManager.h"
#include <QFrame>

namespace QuickCanvas {

ToolOptionsBar::ToolOptionsBar(ToolManager* toolManager, QWidget* parent)
    : QWidget(parent), m_toolManager(toolManager) {
    setFixedHeight(36);
    setStyleSheet(
        "QWidget#toolOptionsBar {"
        "  background-color: #0B0E14;"
        "  border-bottom: 1px solid #1E2738;"
        "}"
        "QLabel {"
        "  color: #94A3B8;"
        "  font-size: 11px;"
        "  font-weight: 500;"
        "  background: transparent;"
        "}"
        "QSpinBox, QComboBox, QFontComboBox {"
        "  background-color: #121824;"
        "  border: 1px solid #232E42;"
        "  border-radius: 4px;"
        "  padding: 1px 6px;"
        "  color: #F1F5F9;"
        "  font-size: 11px;"
        "  min-height: 22px;"
        "  max-height: 22px;"
        "}"
        "QSpinBox:focus, QComboBox:focus, QFontComboBox:focus {"
        "  border: 1px solid #38BDF8;"
        "}"
        "QSpinBox::up-button, QSpinBox::down-button {"
        "  width: 14px;"
        "  background: #182232;"
        "  border: 1px solid #232E42;"
        "  border-radius: 2px;"
        "  margin: 1px;"
        "}"
        "QSpinBox::up-button:hover, QSpinBox::down-button:hover {"
        "  background: #1E2D4A;"
        "  border-color: #38BDF8;"
        "}"
        "QComboBox::drop-down, QFontComboBox::drop-down {"
        "  width: 16px;"
        "  border: none;"
        "}"
        "QComboBox QAbstractItemView, QFontComboBox QAbstractItemView {"
        "  background-color: #121824;"
        "  color: #F1F5F9;"
        "  selection-background-color: #1E2D4A;"
        "  selection-color: #38BDF8;"
        "  border: 1px solid #1E2738;"
        "  outline: none;"
        "}"
        "QCheckBox {"
        "  color: #CBD5E1;"
        "  font-size: 11px;"
        "  spacing: 6px;"
        "  background: transparent;"
        "}"
        "QCheckBox::indicator {"
        "  width: 14px;"
        "  height: 14px;"
        "  border-radius: 3px;"
        "  border: 1px solid #2A364F;"
        "  background: #121824;"
        "}"
        "QCheckBox::indicator:checked {"
        "  background-color: #38BDF8;"
        "  border-color: #38BDF8;"
        "}"
        "QPushButton {"
        "  background-color: #141C2B;"
        "  border: 1px solid #233148;"
        "  border-radius: 4px;"
        "  padding: 2px 8px;"
        "  color: #CBD5E1;"
        "  font-size: 11px;"
        "  font-weight: 500;"
        "  min-height: 22px;"
        "  max-height: 22px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #1E2D4A;"
        "  color: #38BDF8;"
        "  border-color: #38BDF8;"
        "}"
        "QPushButton:checked {"
        "  background-color: #0284C7;"
        "  color: #FFFFFF;"
        "  font-weight: bold;"
        "  border-color: #38BDF8;"
        "}"
    );
    setObjectName("toolOptionsBar");

    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(12, 2, 12, 2);
    m_layout->setSpacing(8);

    setupUI();
    for (auto* option : findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) option->hide();

    if (m_toolManager) {
        connect(m_toolManager, &ToolManager::activeToolChanged, this, &ToolOptionsBar::updateForTool);
        updateForTool(m_toolManager->getActiveTool());
    }
}

QWidget* ToolOptionsBar::createDivider() {
    auto* line = new QFrame(this);
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Sunken);
    line->setStyleSheet("color: #1E2738; margin: 4px 2px;");
    return line;
}

QLabel* ToolOptionsBar::createOptionLabel(const QString& text) {
    auto* lbl = new QLabel(text, this);
    lbl->setStyleSheet("color: #94A3B8; font-size: 11px; font-weight: 500;");
    return lbl;
}

void ToolOptionsBar::setupUI() {
    // ==========================================
    // Selection Tools Options
    // ==========================================
    m_btnSelNew = new QPushButton("Новое", this);
    m_btnSelNew->setCheckable(true);
    m_btnSelNew->setChecked(true);
    m_btnSelNew->setToolTip("Создать новое выделение");

    m_btnSelAdd = new QPushButton("+ Добавить", this);
    m_btnSelAdd->setCheckable(true);
    m_btnSelAdd->setToolTip("Добавить к текущему выделению (Shift)");

    m_btnSelSubtract = new QPushButton("- Вычесть", this);
    m_btnSelSubtract->setCheckable(true);
    m_btnSelSubtract->setToolTip("Вычесть из выделения (Alt)");

    m_btnSelIntersect = new QPushButton("✖ Пересечение", this);
    m_btnSelIntersect->setCheckable(true);
    m_btnSelIntersect->setToolTip("Пересечение с текущим выделением (Shift+Alt)");

    m_selModeGroup = new QButtonGroup(this);
    m_selModeGroup->addButton(m_btnSelNew, 0);
    m_selModeGroup->addButton(m_btnSelAdd, 1);
    m_selModeGroup->addButton(m_btnSelSubtract, 2);
    m_selModeGroup->addButton(m_btnSelIntersect, 3);
    m_selModeGroup->setExclusive(true);

    m_featherSpin = new QSpinBox(this);
    m_featherSpin->setRange(0, 100);
    m_featherSpin->setSuffix(" px");
    m_featherSpin->setFixedWidth(64);
    connect(m_featherSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setFeatherRadius(val);
    });

    m_antialiasCheck = new QCheckBox("Сглаживание", this);
    m_antialiasCheck->setChecked(true);
    connect(m_antialiasCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_toolManager) m_toolManager->setAntialiasing(val);
    });

    m_selectionStyleCombo = new QComboBox(this);
    m_selectionStyleCombo->addItems({"Обычный", "1:1 Квадрат", "16:9 Широкий", "Заданный размер"});
    m_selectionStyleCombo->setFixedWidth(120);

    m_btnDeselect = new QPushButton("Снять (Ctrl+D)", this);
    m_btnDeselect->setToolTip("Снять текущее выделение");
    connect(m_btnDeselect, &QPushButton::clicked, this, [this]() {
        HotkeyManager::instance(this).executeCommand("select.deselect");
    });

    m_btnInvertSelection = new QPushButton("Инвертировать", this);
    m_btnInvertSelection->setToolTip("Инвертировать область выделения");
    connect(m_btnInvertSelection, &QPushButton::clicked, this, [this]() {
        HotkeyManager::instance(this).executeCommand("select.invert");
    });

    // ==========================================
    // Brush / Eraser Options
    // ==========================================
    m_brushSizeSpin = new QSpinBox(this);
    m_brushSizeSpin->setRange(1, 500);
    m_brushSizeSpin->setValue(12);
    m_brushSizeSpin->setSuffix(" px");
    m_brushSizeSpin->setFixedWidth(68);
    connect(m_brushSizeSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setBrushSize(val);
    });

    m_brushOpacitySpin = new QSpinBox(this);
    m_brushOpacitySpin->setRange(1, 100);
    m_brushOpacitySpin->setValue(100);
    m_brushOpacitySpin->setSuffix(" %");
    m_brushOpacitySpin->setFixedWidth(60);
    connect(m_brushOpacitySpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setBrushOpacity(val / 100.0);
    });

    m_brushHardnessSpin = new QSpinBox(this);
    m_brushHardnessSpin->setRange(0, 100);
    m_brushHardnessSpin->setValue(90);
    m_brushHardnessSpin->setSuffix(" %");
    m_brushHardnessSpin->setFixedWidth(60);
    connect(m_brushHardnessSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setBrushHardness(val / 100.0);
    });

    // ==========================================
    // Magic Wand Options
    // ==========================================
    m_toleranceSpin = new QSpinBox(this);
    m_toleranceSpin->setRange(0, 255);
    m_toleranceSpin->setValue(32);
    m_toleranceSpin->setFixedWidth(54);
    connect(m_toleranceSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setTolerance(val);
    });

    m_contiguousCheck = new QCheckBox("Смежные пиксели", this);
    m_contiguousCheck->setChecked(true);
    connect(m_contiguousCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_toolManager) m_toolManager->setContiguous(val);
    });

    m_wandAaCheck = new QCheckBox("Сглаживание", this);
    m_wandAaCheck->setChecked(true);
    connect(m_wandAaCheck, &QCheckBox::toggled, this, [this](bool val) {
        if (m_toolManager) m_toolManager->setAntialiasing(val);
    });

    // ==========================================
    // Fill Bucket Options
    // ==========================================
    m_fillToleranceSpin = new QSpinBox(this);
    m_fillToleranceSpin->setRange(0, 255);
    m_fillToleranceSpin->setValue(32);
    m_fillToleranceSpin->setFixedWidth(54);

    m_fillOpacitySpin = new QSpinBox(this);
    m_fillOpacitySpin->setRange(1, 100);
    m_fillOpacitySpin->setValue(100);
    m_fillOpacitySpin->setSuffix(" %");
    m_fillOpacitySpin->setFixedWidth(60);

    m_fillContiguousCheck = new QCheckBox("Смежные", this);
    m_fillContiguousCheck->setChecked(true);

    // ==========================================
    // Shape Options
    // ==========================================
    m_shapeStyleCombo = new QComboBox(this);
    m_shapeStyleCombo->addItems({"Обводка + Заливка", "Только обводка", "Только заливка"});
    m_shapeStyleCombo->setFixedWidth(140);

    m_strokeWidthSpin = new QSpinBox(this);
    m_strokeWidthSpin->setRange(1, 100);
    m_strokeWidthSpin->setValue(3);
    m_strokeWidthSpin->setSuffix(" px");
    m_strokeWidthSpin->setFixedWidth(64);
    connect(m_strokeWidthSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setStrokeWidth(val);
    });

    m_cornerRadiusSpin = new QSpinBox(this);
    m_cornerRadiusSpin->setRange(0, 100);
    m_cornerRadiusSpin->setValue(8);
    m_cornerRadiusSpin->setSuffix(" px");
    m_cornerRadiusSpin->setFixedWidth(64);
    connect(m_cornerRadiusSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) m_toolManager->setCornerRadius(val);
    });

    // ==========================================
    // Text Options
    // ==========================================
    m_fontCombo = new QFontComboBox(this);
    m_fontCombo->setCurrentFont(QFont("Segoe UI"));
    m_fontCombo->setFixedWidth(150);
    connect(m_fontCombo, &QFontComboBox::currentFontChanged, this, [this](const QFont& f) {
        if (m_toolManager) {
            QFont cur = m_toolManager->getFont();
            cur.setFamily(f.family());
            m_toolManager->setFont(cur);
        }
    });

    m_fontSizeSpin = new QSpinBox(this);
    m_fontSizeSpin->setRange(6, 300);
    m_fontSizeSpin->setValue(24);
    m_fontSizeSpin->setSuffix(" pt");
    m_fontSizeSpin->setFixedWidth(64);
    connect(m_fontSizeSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_toolManager) {
            QFont cur = m_toolManager->getFont();
            cur.setPointSize(val);
            m_toolManager->setFont(cur);
        }
    });

    m_boldBtn = new QPushButton("Ж", this);
    m_boldBtn->setCheckable(true);
    m_boldBtn->setChecked(true);
    m_boldBtn->setFixedWidth(28);
    connect(m_boldBtn, &QPushButton::toggled, this, [this](bool b) {
        if (m_toolManager) {
            QFont cur = m_toolManager->getFont();
            cur.setBold(b);
            m_toolManager->setFont(cur);
        }
    });

    m_italicBtn = new QPushButton("К", this);
    m_italicBtn->setCheckable(true);
    m_italicBtn->setFixedWidth(28);
    connect(m_italicBtn, &QPushButton::toggled, this, [this](bool b) {
        if (m_toolManager) {
            QFont cur = m_toolManager->getFont();
            cur.setItalic(b);
            m_toolManager->setFont(cur);
        }
    });

    m_underlineBtn = new QPushButton("Ч", this);
    m_underlineBtn->setCheckable(true);
    m_underlineBtn->setFixedWidth(28);
    connect(m_underlineBtn, &QPushButton::toggled, this, [this](bool b) {
        if (m_toolManager) {
            QFont cur = m_toolManager->getFont();
            cur.setUnderline(b);
            m_toolManager->setFont(cur);
        }
    });

    // ==========================================
    // Crop Options
    // ==========================================
    m_cropAspectCombo = new QComboBox(this);
    m_cropAspectCombo->addItems({"Свободные пропорции", "1:1 (Квадрат)", "16:9 (Широкий)", "4:3 (Стандарт)", "3:2", "По экрану"});
    m_cropAspectCombo->setFixedWidth(140);

    m_btnCropApply = new QPushButton("✔ Обрезать по выделению", this);
    m_btnCropApply->setStyleSheet(
        "QPushButton { background: #0284C7; border: 1px solid #38BDF8; color: #FFFFFF; font-weight: bold; padding: 2px 10px; }"
        "QPushButton:hover { background: #0369A1; }"
    );
    connect(m_btnCropApply, &QPushButton::clicked, this, [this]() {
        HotkeyManager::instance(this).executeCommand("image.crop_to_selection");
    });

    m_btnCropCancel = new QPushButton("✖ Снять", this);
    connect(m_btnCropCancel, &QPushButton::clicked, this, [this]() {
        HotkeyManager::instance(this).executeCommand("select.deselect");
    });

    // ==========================================
    // Blur / Pixelate Options
    // ==========================================
    m_censorRadiusSpin = new QSpinBox(this);
    m_censorRadiusSpin->setRange(2, 100);
    m_censorRadiusSpin->setValue(10);
    m_censorRadiusSpin->setSuffix(" px");
    m_censorRadiusSpin->setFixedWidth(64);

    m_censorTypeCombo = new QComboBox(this);
    m_censorTypeCombo->addItems({"Размытие (Blur)", "Пикселизация (Pixelate)", "Скрытие"});
    m_censorTypeCombo->setFixedWidth(130);

    // ==========================================
    // Color Picker Options
    // ==========================================
    m_sampleSizeCombo = new QComboBox(this);
    m_sampleSizeCombo->addItems({"Точечный образец (1×1)", "Среднее 3×3 px", "Среднее 5×5 px"});
    m_sampleSizeCombo->setFixedWidth(150);

    m_colorSourceCombo = new QComboBox(this);
    m_colorSourceCombo->addItems({"Все слои (Merged)", "Активный слой"});
    m_colorSourceCombo->setFixedWidth(130);
}

void ToolOptionsBar::clearLayout() {
    QLayoutItem* item;
    while ((item = m_layout->takeAt(0)) != nullptr) {
        if (item->widget()) {
            if (qobject_cast<QLabel*>(item->widget()) || qobject_cast<QFrame*>(item->widget()))
                delete item->widget();
            else item->widget()->hide();
        }
        delete item;
    }
}

void ToolOptionsBar::updateForTool(ITool* tool) {
    clearLayout();
    if (!tool) return;

    ToolType type = tool->getType();

    if (type == ToolType::SelectRect || type == ToolType::SelectEllipse ||
        type == ToolType::Lasso || type == ToolType::PolygonalLasso) {
        // Mode group
        m_layout->addWidget(createOptionLabel("Режим:"));
        m_btnSelNew->show(); m_layout->addWidget(m_btnSelNew);
        m_btnSelAdd->show(); m_layout->addWidget(m_btnSelAdd);
        m_btnSelSubtract->show(); m_layout->addWidget(m_btnSelSubtract);
        m_btnSelIntersect->show(); m_layout->addWidget(m_btnSelIntersect);

        m_layout->addWidget(createDivider());

        m_layout->addWidget(createOptionLabel("Растушевка:"));
        m_featherSpin->show(); m_layout->addWidget(m_featherSpin);

        m_antialiasCheck->show(); m_layout->addWidget(m_antialiasCheck);

        m_layout->addWidget(createOptionLabel("Стиль:"));
        m_selectionStyleCombo->show(); m_layout->addWidget(m_selectionStyleCombo);

        m_layout->addWidget(createDivider());
        m_btnDeselect->show(); m_layout->addWidget(m_btnDeselect);
        m_btnInvertSelection->show(); m_layout->addWidget(m_btnInvertSelection);

    } else if (type == ToolType::MagicWand) {
        m_layout->addWidget(createOptionLabel("Допуск:"));
        m_toleranceSpin->show(); m_layout->addWidget(m_toleranceSpin);

        m_contiguousCheck->show(); m_layout->addWidget(m_contiguousCheck);
        m_wandAaCheck->show(); m_layout->addWidget(m_wandAaCheck);

        m_layout->addWidget(createDivider());
        m_btnDeselect->show(); m_layout->addWidget(m_btnDeselect);
        m_btnInvertSelection->show(); m_layout->addWidget(m_btnInvertSelection);

    } else if (type == ToolType::Brush || type == ToolType::Eraser) {
        m_layout->addWidget(createOptionLabel("Размер:"));
        m_brushSizeSpin->show(); m_layout->addWidget(m_brushSizeSpin);

        m_layout->addWidget(createOptionLabel("Непрозрачность:"));
        m_brushOpacitySpin->show(); m_layout->addWidget(m_brushOpacitySpin);

        m_layout->addWidget(createOptionLabel("Жесткость:"));
        m_brushHardnessSpin->show(); m_layout->addWidget(m_brushHardnessSpin);

    } else if (type == ToolType::FillBucket) {
        m_layout->addWidget(createOptionLabel("Допуск:"));
        m_fillToleranceSpin->show(); m_layout->addWidget(m_fillToleranceSpin);

        m_layout->addWidget(createOptionLabel("Непрозрачность:"));
        m_fillOpacitySpin->show(); m_layout->addWidget(m_fillOpacitySpin);

        m_fillContiguousCheck->show(); m_layout->addWidget(m_fillContiguousCheck);

    } else if (type == ToolType::ShapeRect || type == ToolType::ShapeEllipse ||
               type == ToolType::ShapeLine || type == ToolType::ShapeArrow) {
        m_layout->addWidget(createOptionLabel("Стиль фигуры:"));
        m_shapeStyleCombo->show(); m_layout->addWidget(m_shapeStyleCombo);

        m_layout->addWidget(createOptionLabel("Толщина обводки:"));
        m_strokeWidthSpin->show(); m_layout->addWidget(m_strokeWidthSpin);

        if (type == ToolType::ShapeRect) {
            m_layout->addWidget(createOptionLabel("Скругление углов:"));
            m_cornerRadiusSpin->show(); m_layout->addWidget(m_cornerRadiusSpin);
        }

    } else if (type == ToolType::Text) {
        m_layout->addWidget(createOptionLabel("Шрифт:"));
        m_fontCombo->show(); m_layout->addWidget(m_fontCombo);

        m_layout->addWidget(createOptionLabel("Размер:"));
        m_fontSizeSpin->show(); m_layout->addWidget(m_fontSizeSpin);

        m_boldBtn->show(); m_layout->addWidget(m_boldBtn);
        m_italicBtn->show(); m_layout->addWidget(m_italicBtn);
        m_underlineBtn->show(); m_layout->addWidget(m_underlineBtn);

    } else if (type == ToolType::Crop) {
        m_layout->addWidget(createOptionLabel("Пропорции:"));
        m_cropAspectCombo->show(); m_layout->addWidget(m_cropAspectCombo);

        m_btnCropApply->show(); m_layout->addWidget(m_btnCropApply);
        m_btnCropCancel->show(); m_layout->addWidget(m_btnCropCancel);

    } else if (type == ToolType::Blur || type == ToolType::Pixelate) {
        m_layout->addWidget(createOptionLabel("Радиус:"));
        m_censorRadiusSpin->show(); m_layout->addWidget(m_censorRadiusSpin);

        m_layout->addWidget(createOptionLabel("Тип цензуры:"));
        m_censorTypeCombo->show(); m_layout->addWidget(m_censorTypeCombo);

    } else if (type == ToolType::ColorPicker) {
        m_layout->addWidget(createOptionLabel("Образец:"));
        m_sampleSizeCombo->show(); m_layout->addWidget(m_sampleSizeCombo);

        m_layout->addWidget(createOptionLabel("Источник:"));
        m_colorSourceCombo->show(); m_layout->addWidget(m_colorSourceCombo);

    } else if (type == ToolType::Move) {
        m_layout->addWidget(createOptionLabel("💡 Перемещение: перетаскивайте слой или зажмите Ctrl для перемещения выделения"));
    } else if (type == ToolType::Hand) {
        m_layout->addWidget(createOptionLabel("💡 Рука: перетаскивайте холст (или зажмите Пробел в любом инструменте)"));
    } else if (type == ToolType::Zoom) {
        m_layout->addWidget(createOptionLabel("💡 Долли-зум: тяните вправо — приближение, влево — отдаление"));
    }

    m_layout->addStretch();
}

} // namespace QuickCanvas
