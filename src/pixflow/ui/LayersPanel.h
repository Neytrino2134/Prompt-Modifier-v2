#pragma once

#include <QWidget>
#include <QListWidget>
#include <QComboBox>
#include <QSlider>
#include <QSpinBox>
#include <QPushButton>
#include <QLabel>
#include <memory>
#include "../document/Document.h"

namespace QuickCanvas {

class LayersPanel : public QWidget {
    Q_OBJECT

public:
    explicit LayersPanel(QWidget* parent = nullptr);
    ~LayersPanel() override = default;

    void setDocument(std::shared_ptr<Document> doc);

public slots:
    void refreshLayersList();

private:
    void setupUI();
    void updateControlsFromActiveLayer();

    std::shared_ptr<Document> m_doc;

    QComboBox* m_blendModeCombo;
    QSlider* m_opacitySlider;
    QSpinBox* m_opacitySpin;
    QSlider* m_fillSlider;
    QSpinBox* m_fillSpin;

    QPushButton* m_lockTransBtn;
    QPushButton* m_lockPixelsBtn;
    QPushButton* m_lockPosBtn;
    QPushButton* m_lockAllBtn;

    QListWidget* m_layersList;

    QPushButton* m_btnAddLayer;
    QPushButton* m_btnDuplicateLayer;
    QPushButton* m_btnMergeDown;
    QPushButton* m_btnDeleteLayer;

    bool m_updating{false};
};

} // namespace QuickCanvas
