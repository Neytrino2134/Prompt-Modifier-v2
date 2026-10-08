#pragma once

#include <QWidget>
#include <QHBoxLayout>
#include <QSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QFontComboBox>
#include <QButtonGroup>
#include <QSlider>
#include "../tools/ToolManager.h"

namespace QuickCanvas {

class ToolOptionsBar : public QWidget {
    Q_OBJECT

public:
    explicit ToolOptionsBar(ToolManager* toolManager, QWidget* parent = nullptr);
    ~ToolOptionsBar() override = default;

public slots:
    void updateForTool(ITool* tool);

private:
    void setupUI();
    void clearLayout();
    QWidget* createDivider();
    QLabel* createOptionLabel(const QString& text);

    ToolManager* m_toolManager;
    QHBoxLayout* m_layout;

    // Selection tools widgets
    QButtonGroup* m_selModeGroup{nullptr};
    QPushButton* m_btnSelNew{nullptr};
    QPushButton* m_btnSelAdd{nullptr};
    QPushButton* m_btnSelSubtract{nullptr};
    QPushButton* m_btnSelIntersect{nullptr};
    QSpinBox* m_featherSpin{nullptr};
    QCheckBox* m_antialiasCheck{nullptr};
    QComboBox* m_selectionStyleCombo{nullptr};
    QPushButton* m_btnDeselect{nullptr};
    QPushButton* m_btnInvertSelection{nullptr};

    // Brush & Eraser widgets
    QSpinBox* m_brushSizeSpin{nullptr};
    QSpinBox* m_brushOpacitySpin{nullptr};
    QSpinBox* m_brushHardnessSpin{nullptr};

    // Magic Wand widgets
    QSpinBox* m_toleranceSpin{nullptr};
    QCheckBox* m_contiguousCheck{nullptr};
    QCheckBox* m_wandAaCheck{nullptr};

    // Fill Bucket widgets
    QSpinBox* m_fillToleranceSpin{nullptr};
    QSpinBox* m_fillOpacitySpin{nullptr};
    QCheckBox* m_fillContiguousCheck{nullptr};

    // Shapes widgets
    QComboBox* m_shapeStyleCombo{nullptr};
    QSpinBox* m_strokeWidthSpin{nullptr};
    QSpinBox* m_cornerRadiusSpin{nullptr};

    // Text widgets
    QFontComboBox* m_fontCombo{nullptr};
    QSpinBox* m_fontSizeSpin{nullptr};
    QPushButton* m_boldBtn{nullptr};
    QPushButton* m_italicBtn{nullptr};
    QPushButton* m_underlineBtn{nullptr};

    // Crop widgets
    QComboBox* m_cropAspectCombo{nullptr};
    QPushButton* m_btnCropApply{nullptr};
    QPushButton* m_btnCropCancel{nullptr};

    // Blur / Pixelate widgets
    QSpinBox* m_censorRadiusSpin{nullptr};
    QComboBox* m_censorTypeCombo{nullptr};

    // Color Picker widgets
    QComboBox* m_sampleSizeCombo{nullptr};
    QComboBox* m_colorSourceCombo{nullptr};
};

} // namespace QuickCanvas
