#include "LayersPanel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QInputDialog>
#include <QPainter>
#include <QPainterPath>

namespace QuickCanvas {

// ============================================================================
// LayerPanelIconBtn (Crisp Vector Painted Buttons)
// ============================================================================
class LayerPanelIconBtn : public QPushButton {
public:
    enum class BtnType {
        LockTrans, LockPixels, LockPos, LockAll,
        Add, Duplicate, MergeDown, Delete
    };

    LayerPanelIconBtn(BtnType type, QWidget* parent = nullptr)
        : QPushButton(parent), m_type(type) {
        setFixedSize(26, 26);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void enterEvent(QEnterEvent* event) override {
        QPushButton::enterEvent(event);
        m_isHovered = true;
        update();
    }

    void leaveEvent(QEvent* event) override {
        QPushButton::leaveEvent(event);
        m_isHovered = false;
        update();
    }

    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        QRect r = rect();
        bool checked = isChecked();

        QColor bg = checked ? QColor(30, 64, 175) : (m_isHovered ? QColor(26, 36, 54) : QColor(16, 22, 34));
        QColor border = checked ? QColor(56, 189, 248) : (m_isHovered ? QColor(43, 60, 90) : QColor(30, 41, 59));

        if (m_type == BtnType::Delete && m_isHovered) {
            bg = QColor(153, 27, 27);
            border = QColor(239, 68, 68);
        }

        p.setBrush(bg);
        p.setPen(QPen(border, 1));
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 5, 5);

        QColor iconColor = checked ? QColor(255, 255, 255) : (m_isHovered ? QColor(241, 245, 249) : QColor(148, 163, 184));
        p.setPen(QPen(iconColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        int cx = r.center().x();
        int cy = r.center().y();

        switch (m_type) {
            case BtnType::LockTrans: {
                // Checker / Half square
                p.drawRect(cx - 5, cy - 5, 10, 10);
                p.drawLine(cx - 5, cy + 5, cx + 5, cy - 5);
                break;
            }
            case BtnType::LockPixels: {
                // Brush stroke
                p.drawLine(cx - 4, cy + 4, cx + 2, cy - 2);
                p.drawEllipse(cx + 1, cy - 5, 4, 4);
                break;
            }
            case BtnType::LockPos: {
                // 4-way cross
                p.drawLine(cx - 5, cy, cx + 5, cy);
                p.drawLine(cx, cy - 5, cx, cy + 5);
                p.drawLine(cx - 5, cy, cx - 3, cy - 2);
                p.drawLine(cx - 5, cy, cx - 3, cy + 2);
                p.drawLine(cx + 5, cy, cx + 3, cy - 2);
                p.drawLine(cx + 5, cy, cx + 3, cy + 2);
                break;
            }
            case BtnType::LockAll: {
                // Padlock
                p.drawRoundedRect(cx - 4, cy - 1, 8, 7, 1, 1);
                p.drawArc(cx - 3, cy - 6, 6, 6, 0, 180 * 16);
                break;
            }
            case BtnType::Add: {
                // Plus
                p.drawLine(cx - 4, cy, cx + 4, cy);
                p.drawLine(cx, cy - 4, cx, cy + 4);
                break;
            }
            case BtnType::Duplicate: {
                // Two overlapping rectangles
                p.drawRoundedRect(cx - 2, cy - 2, 7, 7, 1, 1);
                p.drawPolyline(QPolygon({ QPoint(cx - 5, cy + 2), QPoint(cx - 5, cy - 5), QPoint(cx + 2, cy - 5) }));
                break;
            }
            case BtnType::MergeDown: {
                // Down arrow to baseline
                p.drawLine(cx, cy - 5, cx, cy + 2);
                p.drawLine(cx - 3, cy - 1, cx, cy + 2);
                p.drawLine(cx + 3, cy - 1, cx, cy + 2);
                p.drawLine(cx - 5, cy + 5, cx + 5, cy + 5);
                break;
            }
            case BtnType::Delete: {
                // Trash can
                p.drawLine(cx - 5, cy - 3, cx + 5, cy - 3);
                p.drawLine(cx - 2, cy - 5, cx + 2, cy - 5);
                p.drawPolyline(QPolygon({ QPoint(cx - 4, cy - 3), QPoint(cx - 3, cy + 5), QPoint(cx + 3, cy + 5), QPoint(cx + 4, cy - 3) }));
                break;
            }
        }
    }

private:
    BtnType m_type;
    bool m_isHovered{false};
};

// ============================================================================
// LayerListItemWidget
// ============================================================================
class LayerListItemWidget : public QWidget {
public:
    LayerListItemWidget(std::shared_ptr<Layer> layer, QWidget* parent = nullptr)
        : QWidget(parent), m_layer(layer) {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(4, 2, 4, 2);
        layout->setSpacing(8);

        // Eye visibility button
        m_eyeBtn = new QPushButton(this);
        m_eyeBtn->setFixedSize(22, 22);
        m_eyeBtn->setCursor(Qt::PointingHandCursor);
        m_eyeBtn->setStyleSheet(
            "QPushButton { background: transparent; border: none; color: #94A3B8; font-size: 11px; }"
            "QPushButton:hover { background: #1E2D4A; border-radius: 4px; color: #38BDF8; }"
        );
        updateEyeText();

        connect(m_eyeBtn, &QPushButton::clicked, this, [this]() {
            if (m_layer) {
                m_layer->setVisible(!m_layer->isVisible());
                updateEyeText();
            }
        });

        // Thumbnail
        m_thumbLabel = new QLabel(this);
        m_thumbLabel->setFixedSize(28, 28);
        m_thumbLabel->setStyleSheet("background-color: #121824; border: 1px solid #1F293D; border-radius: 4px;");
        m_thumbLabel->setAlignment(Qt::AlignCenter);

        QImage thumb = m_layer->getThumbnail(QSize(26, 26));
        if (!thumb.isNull()) {
            m_thumbLabel->setPixmap(QPixmap::fromImage(thumb));
        } else {
            m_thumbLabel->setText(m_layer->getType() == LayerType::Text ? "T" : "■");
            m_thumbLabel->setStyleSheet("background-color: #121824; border: 1px solid #1F293D; color: #38BDF8; font-weight: bold;");
        }

        // Layer Name
        m_nameLabel = new QLabel(m_layer->getName(), this);
        m_nameLabel->setStyleSheet("color: #E2E8F0; font-weight: 500; font-size: 12px;");

        // Lock indicator
        m_lockLabel = new QLabel(this);
        if (m_layer->isLocked()) {
            m_lockLabel->setText("🔒");
            m_lockLabel->setStyleSheet("font-size: 10px; color: #F59E0B;");
        }

        layout->addWidget(m_eyeBtn);
        layout->addWidget(m_thumbLabel);
        layout->addWidget(m_nameLabel, 1);
        layout->addWidget(m_lockLabel);
    }

private:
    void updateEyeText() {
        m_eyeBtn->setText(m_layer && m_layer->isVisible() ? "👁" : "•");
    }

    std::shared_ptr<Layer> m_layer;
    QPushButton* m_eyeBtn;
    QLabel* m_thumbLabel;
    QLabel* m_nameLabel;
    QLabel* m_lockLabel;
};

// ============================================================================
// LayersPanel implementation
// ============================================================================
LayersPanel::LayersPanel(QWidget* parent) : QWidget(parent) {
    setupUI();
}

void LayersPanel::setupUI() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(8);

    // 1. Blend mode & Opacity Header
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);

    m_blendModeCombo = new QComboBox(this);
    for (const auto& mode : BlendModes::getAllModes()) {
        m_blendModeCombo->addItem(mode.localizedName, static_cast<int>(mode.mode));
    }
    connect(m_blendModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            BlendMode mode = static_cast<BlendMode>(m_blendModeCombo->itemData(idx).toInt());
            layer->setBlendMode(mode);
            emit m_doc->contentChanged();
        }
    });

    auto* lblOpacity = new QLabel("Непрозрачность:", this);
    lblOpacity->setStyleSheet("color: #94A3B8; font-size: 11px;");
    m_opacitySpin = new QSpinBox(this);
    m_opacitySpin->setRange(0, 100);
    m_opacitySpin->setValue(100);
    m_opacitySpin->setSuffix(" %");
    m_opacitySpin->setFixedWidth(68);
    connect(m_opacitySpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setOpacity(val / 100.0);
            emit m_doc->contentChanged();
        }
    });

    topRow->addWidget(m_blendModeCombo, 1);
    topRow->addWidget(lblOpacity);
    topRow->addWidget(m_opacitySpin);
    mainLayout->addLayout(topRow);

    // 2. Lock icons & Fill row
    auto* lockRow = new QHBoxLayout();
    lockRow->setSpacing(4);

    auto* lblLock = new QLabel("Закрепить:", this);
    lblLock->setStyleSheet("color: #94A3B8; font-size: 11px; margin-right: 2px;");
    lockRow->addWidget(lblLock);

    m_lockTransBtn = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::LockTrans, this);
    m_lockTransBtn->setCheckable(true);
    m_lockTransBtn->setToolTip("Сохранять прозрачность пикселей");

    m_lockPixelsBtn = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::LockPixels, this);
    m_lockPixelsBtn->setCheckable(true);
    m_lockPixelsBtn->setToolTip("Блокировать пиксели");

    m_lockPosBtn = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::LockPos, this);
    m_lockPosBtn->setCheckable(true);
    m_lockPosBtn->setToolTip("Блокировать позицию");

    m_lockAllBtn = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::LockAll, this);
    m_lockAllBtn->setCheckable(true);
    m_lockAllBtn->setToolTip("Заблокировать полностью");

    lockRow->addWidget(m_lockTransBtn);
    lockRow->addWidget(m_lockPixelsBtn);
    lockRow->addWidget(m_lockPosBtn);
    lockRow->addWidget(m_lockAllBtn);

    auto onLockToggled = [this]() {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setTransparencyLocked(m_lockTransBtn->isChecked());
            layer->setPixelsLocked(m_lockPixelsBtn->isChecked());
            layer->setPositionLocked(m_lockPosBtn->isChecked());
            layer->setLocked(m_lockAllBtn->isChecked());
            refreshLayersList();
        }
    };
    connect(m_lockTransBtn, &QPushButton::toggled, this, onLockToggled);
    connect(m_lockPixelsBtn, &QPushButton::toggled, this, onLockToggled);
    connect(m_lockPosBtn, &QPushButton::toggled, this, onLockToggled);
    connect(m_lockAllBtn, &QPushButton::toggled, this, onLockToggled);

    lockRow->addStretch();
    auto* lblFill = new QLabel("Заливка:", this);
    lblFill->setStyleSheet("color: #94A3B8; font-size: 11px;");
    m_fillSpin = new QSpinBox(this);
    m_fillSpin->setRange(0, 100);
    m_fillSpin->setValue(100);
    m_fillSpin->setSuffix(" %");
    m_fillSpin->setFixedWidth(68);
    connect(m_fillSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int val) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setFillOpacity(val / 100.0);
            emit m_doc->contentChanged();
        }
    });

    lockRow->addWidget(lblFill);
    lockRow->addWidget(m_fillSpin);
    mainLayout->addLayout(lockRow);

    // 3. Layers List
    m_layersList = new QListWidget(this);
    m_layersList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_layersList->setDragDropMode(QAbstractItemView::InternalMove);
    m_layersList->setStyleSheet(
        "QListWidget {"
        "  background-color: #0E131F;"
        "  border: 1px solid #1E2738;"
        "  border-radius: 6px;"
        "}"
        "QListWidget::item:selected {"
        "  background-color: #1E2D4A;"
        "  border: 1px solid #38BDF8;"
        "  border-radius: 4px;"
        "}"
    );

    connect(m_layersList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_updating || !m_doc) return;
        int count = m_doc->getLayerStack().getLayerCount();
        if (row >= 0 && row < count) {
            int actualIdx = (count - 1) - row;
            m_doc->getLayerStack().setActiveIndex(actualIdx);
            updateControlsFromActiveLayer();
        }
    });

    connect(m_layersList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!m_doc) return;
        int row = m_layersList->row(item);
        int count = m_doc->getLayerStack().getLayerCount();
        int actualIdx = (count - 1) - row;
        auto layer = m_doc->getLayerStack().getLayer(actualIdx);
        if (layer) {
            bool ok = false;
            QString newName = QInputDialog::getText(this, "Переименовать слой", "Имя слоя:", QLineEdit::Normal, layer->getName(), &ok);
            if (ok && !newName.isEmpty()) {
                layer->setName(newName);
                refreshLayersList();
            }
        }
    });

    mainLayout->addWidget(m_layersList, 1);

    // 4. Bottom action buttons (Crisp Vector Icons)
    auto* bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(6);

    m_btnAddLayer = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::Add, this);
    m_btnAddLayer->setToolTip("Создать новый слой");

    m_btnDuplicateLayer = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::Duplicate, this);
    m_btnDuplicateLayer->setToolTip("Дублировать слой");

    m_btnMergeDown = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::MergeDown, this);
    m_btnMergeDown->setToolTip("Объединить с предыдущим");

    m_btnDeleteLayer = new LayerPanelIconBtn(LayerPanelIconBtn::BtnType::Delete, this);
    m_btnDeleteLayer->setToolTip("Удалить слой");

    bottomRow->addWidget(m_btnAddLayer);
    bottomRow->addWidget(m_btnDuplicateLayer);
    bottomRow->addWidget(m_btnMergeDown);
    bottomRow->addWidget(m_btnDeleteLayer);
    bottomRow->addStretch();
    mainLayout->addLayout(bottomRow);

    // Connect actions
    connect(m_btnAddLayer, &QPushButton::clicked, this, [this]() {
        if (!m_doc) return;
        QImage blank(m_doc->getSize(), QImage::Format_ARGB32_Premultiplied);
        blank.fill(Qt::transparent);
        auto newLayer = std::make_shared<BitmapLayer>("Новый слой", blank);
        m_doc->getLayerStack().addLayer(newLayer);
        refreshLayersList();
    });

    connect(m_btnDuplicateLayer, &QPushButton::clicked, this, [this]() {
        if (!m_doc) return;
        int activeIdx = m_doc->getLayerStack().getActiveIndex();
        if (activeIdx >= 0) {
            m_doc->getLayerStack().duplicateLayer(activeIdx);
            refreshLayersList();
        }
    });

    connect(m_btnMergeDown, &QPushButton::clicked, this, [this]() {
        if (!m_doc) return;
        int activeIdx = m_doc->getLayerStack().getActiveIndex();
        if (activeIdx > 0) {
            m_doc->getLayerStack().mergeDown(activeIdx, m_doc->getSize());
            refreshLayersList();
        }
    });

    connect(m_btnDeleteLayer, &QPushButton::clicked, this, [this]() {
        if (!m_doc) return;
        int activeIdx = m_doc->getLayerStack().getActiveIndex();
        if (activeIdx >= 0 && m_doc->getLayerStack().getLayerCount() > 1) {
            m_doc->getLayerStack().removeLayer(activeIdx);
            refreshLayersList();
        }
    });
}

void LayersPanel::setDocument(std::shared_ptr<Document> doc) {
    if (m_doc) {
        disconnect(m_doc.get(), &Document::contentChanged, this, &LayersPanel::refreshLayersList);
    }
    m_doc = doc;
    if (m_doc) {
        connect(m_doc.get(), &Document::contentChanged, this, &LayersPanel::refreshLayersList, Qt::UniqueConnection);
    }
    refreshLayersList();
}

void LayersPanel::refreshLayersList() {
    m_updating = true;
    m_layersList->clear();

    if (!m_doc) {
        m_updating = false;
        return;
    }

    const auto& layers = m_doc->getLayerStack().getLayers();
    int activeIdx = m_doc->getLayerStack().getActiveIndex();

    for (int i = static_cast<int>(layers.size()) - 1; i >= 0; --i) {
        auto item = new QListWidgetItem(m_layersList);
        auto widget = new LayerListItemWidget(layers[i], m_layersList);
        item->setSizeHint(QSize(0, 36));
        m_layersList->addItem(item);
        m_layersList->setItemWidget(item, widget);

        if (i == activeIdx) {
            m_layersList->setCurrentItem(item);
        }
    }

    updateControlsFromActiveLayer();
    m_updating = false;
}

void LayersPanel::updateControlsFromActiveLayer() {
    if (!m_doc) return;
    auto layer = m_doc->getLayerStack().getActiveLayer();
    if (!layer) return;

    m_updating = true;
    int modeIdx = m_blendModeCombo->findData(static_cast<int>(layer->getBlendMode()));
    if (modeIdx >= 0) m_blendModeCombo->setCurrentIndex(modeIdx);

    m_opacitySpin->setValue(static_cast<int>(layer->getOpacity() * 100));
    m_fillSpin->setValue(static_cast<int>(layer->getFillOpacity() * 100));

    m_lockTransBtn->setChecked(layer->isTransparencyLocked());
    m_lockPixelsBtn->setChecked(layer->isPixelsLocked());
    m_lockPosBtn->setChecked(layer->isPositionLocked());
    m_lockAllBtn->setChecked(layer->isLocked());
    m_updating = false;
}

} // namespace QuickCanvas
