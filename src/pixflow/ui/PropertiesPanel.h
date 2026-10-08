#pragma once

#include <QWidget>
#include <QLabel>
#include <QSpinBox>
#include <QSlider>
#include <QComboBox>
#include <QPushButton>
#include <memory>
#include "../document/Document.h"

namespace QuickCanvas {

class PropertiesPanel : public QWidget {
    Q_OBJECT

public:
    explicit PropertiesPanel(QWidget* parent = nullptr);
    ~PropertiesPanel() override = default;

    void setDocument(std::shared_ptr<Document> doc);

public slots:
    void updateProperties();

private:
    void setupUI();

    std::shared_ptr<Document> m_doc;

    QLabel* m_thumbLabel;
    QLabel* m_nameLabel;

    QSpinBox* m_posXSpin;
    QSpinBox* m_posYSpin;
    QSpinBox* m_widthSpin;
    QSpinBox* m_heightSpin;
    QSpinBox* m_rotationSpin;

    QSlider* m_opacitySlider;
    QLabel* m_opacityValLabel;
    QComboBox* m_blendModeCombo;

    bool m_updating{false};
};

} // namespace QuickCanvas
