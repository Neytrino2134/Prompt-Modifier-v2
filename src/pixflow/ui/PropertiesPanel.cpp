#include "PropertiesPanel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>

namespace QuickCanvas {

PropertiesPanel::PropertiesPanel(QWidget* parent) : QWidget(parent) {
    setupUI();
}

void PropertiesPanel::setupUI() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(10);

    auto* titleLabel = new QLabel("Свойства слоя", this);
    titleLabel->setStyleSheet("color: #ffffff; font-weight: 600; font-size: 13px;");
    mainLayout->addWidget(titleLabel);

    // Layer header with thumb and name
    auto* headerLayout = new QHBoxLayout();
    m_thumbLabel = new QLabel(this);
    m_thumbLabel->setFixedSize(36, 36);
    m_thumbLabel->setStyleSheet("background-color: #22242a; border: 1px solid #3a3c44; border-radius: 4px;");
    m_thumbLabel->setAlignment(Qt::AlignCenter);

    m_nameLabel = new QLabel("Слой не выбран", this);
    m_nameLabel->setStyleSheet("color: #ffffff; font-weight: 500; font-size: 13px;");

    headerLayout->addWidget(m_thumbLabel);
    headerLayout->addWidget(m_nameLabel, 1);
    mainLayout->addLayout(headerLayout);

    // Grid of transforms (Position, Size, Rotation)
    auto* grid = new QGridLayout();
    grid->setSpacing(6);

    auto* lblPos = new QLabel("Позиция:", this);
    lblPos->setStyleSheet("color: #999999;");
    auto* lblX = new QLabel("X", this);
    lblX->setStyleSheet("color: #666666;");
    m_posXSpin = new QSpinBox(this);
    m_posXSpin->setRange(-10000, 10000);

    auto* lblY = new QLabel("Y", this);
    lblY->setStyleSheet("color: #666666;");
    m_posYSpin = new QSpinBox(this);
    m_posYSpin->setRange(-10000, 10000);

    grid->addWidget(lblPos, 0, 0);
    grid->addWidget(lblX, 0, 1);
    grid->addWidget(m_posXSpin, 0, 2);
    grid->addWidget(lblY, 0, 3);
    grid->addWidget(m_posYSpin, 0, 4);

    auto* lblSize = new QLabel("Размер:", this);
    lblSize->setStyleSheet("color: #999999;");
    auto* lblW = new QLabel("W", this);
    lblW->setStyleSheet("color: #666666;");
    m_widthSpin = new QSpinBox(this);
    m_widthSpin->setRange(1, 10000);

    auto* lblH = new QLabel("H", this);
    lblH->setStyleSheet("color: #666666;");
    m_heightSpin = new QSpinBox(this);
    m_heightSpin->setRange(1, 10000);

    grid->addWidget(lblSize, 1, 0);
    grid->addWidget(lblW, 1, 1);
    grid->addWidget(m_widthSpin, 1, 2);
    grid->addWidget(lblH, 1, 3);
    grid->addWidget(m_heightSpin, 1, 4);

    auto* lblRot = new QLabel("Поворот:", this);
    lblRot->setStyleSheet("color: #999999;");
    auto* lblC = new QLabel("C", this);
    lblC->setStyleSheet("color: #666666;");
    m_rotationSpin = new QSpinBox(this);
    m_rotationSpin->setRange(-360, 360);
    m_rotationSpin->setSuffix("°");

    grid->addWidget(lblRot, 2, 0);
    grid->addWidget(lblC, 2, 1);
    grid->addWidget(m_rotationSpin, 2, 2, 1, 3);

    mainLayout->addLayout(grid);

    // Opacity slider
    auto* opLayout = new QHBoxLayout();
    auto* lblOp = new QLabel("Непрозрачность:", this);
    lblOp->setStyleSheet("color: #999999;");
    m_opacitySlider = new QSlider(Qt::Horizontal, this);
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setValue(100);

    m_opacityValLabel = new QLabel("100%", this);
    m_opacityValLabel->setStyleSheet("color: #ffffff; min-width: 40px;");

    opLayout->addWidget(lblOp);
    opLayout->addWidget(m_opacitySlider, 1);
    opLayout->addWidget(m_opacityValLabel);
    mainLayout->addLayout(opLayout);

    // Blend mode
    auto* blendLayout = new QHBoxLayout();
    auto* lblBlend = new QLabel("Режим наложения:", this);
    lblBlend->setStyleSheet("color: #999999;");
    m_blendModeCombo = new QComboBox(this);
    for (const auto& mode : BlendModes::getAllModes()) {
        m_blendModeCombo->addItem(mode.localizedName, static_cast<int>(mode.mode));
    }

    blendLayout->addWidget(lblBlend);
    blendLayout->addWidget(m_blendModeCombo, 1);
    mainLayout->addLayout(blendLayout);

    mainLayout->addStretch();

    // Event hooks
    connect(m_posXSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int x) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setPosition(QPointF(x, layer->getPosition().y()));
            emit m_doc->contentChanged();
        }
    });

    connect(m_posYSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int y) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setPosition(QPointF(layer->getPosition().x(), y));
            emit m_doc->contentChanged();
        }
    });

    connect(m_rotationSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int deg) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setRotation(deg);
            emit m_doc->contentChanged();
        }
    });

    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int val) {
        m_opacityValLabel->setText(QString("%1%").arg(val));
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setOpacity(val / 100.0);
            emit m_doc->contentChanged();
        }
    });

    connect(m_blendModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (m_updating || !m_doc) return;
        auto layer = m_doc->getLayerStack().getActiveLayer();
        if (layer) {
            layer->setBlendMode(static_cast<BlendMode>(m_blendModeCombo->itemData(idx).toInt()));
            emit m_doc->contentChanged();
        }
    });
}

void PropertiesPanel::setDocument(std::shared_ptr<Document> doc) {
    if (m_doc != doc) {
        if (m_doc) {
            disconnect(m_doc.get(), nullptr, this, nullptr);
            disconnect(&m_doc->getLayerStack(), nullptr, this, nullptr);
        }
        m_doc = doc;
        if (m_doc) {
            connect(&m_doc->getLayerStack(), &LayerStack::activeLayerChanged, this, &PropertiesPanel::updateProperties);
            connect(m_doc.get(), &Document::contentChanged, this, &PropertiesPanel::updateProperties);
        }
        updateProperties();
    }
}

void PropertiesPanel::updateProperties() {
    if (!m_doc) return;
    auto layer = m_doc->getLayerStack().getActiveLayer();
    if (!layer) {
        m_nameLabel->setText("Слой не выбран");
        m_thumbLabel->clear();
        return;
    }

    m_updating = true;
    m_nameLabel->setText(layer->getName());

    QImage thumb = layer->getThumbnail(QSize(32, 32));
    if (!thumb.isNull()) {
        m_thumbLabel->setPixmap(QPixmap::fromImage(thumb));
    }

    m_posXSpin->setValue(static_cast<int>(layer->getPosition().x()));
    m_posYSpin->setValue(static_cast<int>(layer->getPosition().y()));

    QRectF bounds = layer->getBounds();
    m_widthSpin->setValue(static_cast<int>(bounds.width()));
    m_heightSpin->setValue(static_cast<int>(bounds.height()));
    m_rotationSpin->setValue(static_cast<int>(layer->getRotation()));

    int op = static_cast<int>(layer->getOpacity() * 100);
    m_opacitySlider->setValue(op);
    m_opacityValLabel->setText(QString("%1%").arg(op));

    m_blendModeCombo->setCurrentIndex(static_cast<int>(layer->getBlendMode()));
    m_updating = false;
}

} // namespace QuickCanvas
