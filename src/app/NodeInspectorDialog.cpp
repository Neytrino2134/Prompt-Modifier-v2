#include "NodeInspectorDialog.h"
#include "ApiKeyDialog.h"
#include "ImageEditorModal.h"
#include "../services/GeminiClient.h"
#include <QRandomGenerator>
#include <QMessageBox>
#include <QDir>
#include <QDateTime>
#include <QMimeData>
#include <QScrollArea>

namespace UI {

NodeInspectorDialog::NodeInspectorDialog(std::shared_ptr<Canvas::NodeEntity> node, QWidget *parent)
    : QDialog(parent), m_node(node) {
    setWindowTitle(
        QString("Node Inspector — %1").arg(QString::fromStdString(node ? node->getTitle() : "Node")));
    setMinimumWidth(540);
    setMinimumHeight(480);
    setStyleSheet("QDialog { background-color: #14171f; color: #d0d7de; font-family: 'Segoe UI', sans-serif; "
                  "font-size: 13px; }"
                  "QGroupBox { font-weight: bold; border: 1px solid #2b3245; border-radius: 6px; margin-top: "
                  "14px; padding-top: 10px; color: #60a5fa; }"
                  "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; }"
                  "QLineEdit, QTextEdit, QComboBox { background-color: #1e2433; color: #e2e8f0; border: 1px "
                  "solid #334155; border-radius: 4px; padding: 6px; }"
                  "QLineEdit:focus, QTextEdit:focus, QComboBox:focus { border: 1px solid #3b82f6; }"
                  "QPushButton { background-color: #2563eb; color: #ffffff; border: none; border-radius: "
                  "4px; padding: 7px 16px; font-weight: bold; }"
                  "QPushButton:hover { background-color: #1d4ed8; }"
                  "QPushButton:pressed { background-color: #1e40af; }"
                  "QPushButton#secondaryBtn { background-color: #334155; color: #cbd5e1; }"
                  "QPushButton#secondaryBtn:hover { background-color: #475569; }"
                  "QPushButton#tagBtn { background-color: #1e293b; color: #38bdf8; border: 1px solid "
                  "#334155; padding: 3px 8px; font-size: 11px; font-weight: normal; border-radius: 10px; }"
                  "QPushButton#tagBtn:hover { background-color: #0369a1; color: white; }"
                  "QLabel { color: #94a3b8; }"
                  "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
                  "QSlider::sub-page:horizontal { background: #3b82f6; border-radius: 3px; }"
                  "QSlider::handle:horizontal { background: #60a5fa; border: 1px solid #1d4ed8; width: 14px; "
                  "margin-top: -4px; margin-bottom: -4px; border-radius: 7px; }"
                  "QCheckBox { color: #e2e8f0; spacing: 8px; }"
                  "QCheckBox::indicator { width: 16px; height: 16px; background-color: #1e2433; border: 1px "
                  "solid #475569; border-radius: 3px; }"
                  "QCheckBox::indicator:checked { background-color: #2563eb; border: 1px solid #60a5fa; }");

    setupUi();
}

void NodeInspectorDialog::setupUi() {
    if (!m_node)
        return;

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 18, 18, 18);
    mainLayout->setSpacing(14);

    // 1. Header Information Group
    auto *infoGroup = new QGroupBox("Node Properties", this);
    auto *infoLayout = new QGridLayout(infoGroup);
    infoLayout->setSpacing(8);

    infoLayout->addWidget(new QLabel("Title:"), 0, 0);
    m_titleEdit = new QLineEdit(QString::fromStdString(m_node->getTitle()), this);
    infoLayout->addWidget(m_titleEdit, 0, 1);

    infoLayout->addWidget(new QLabel("Subtitle / Note:"), 1, 0);
    m_subtitleEdit = new QLineEdit(QString::fromStdString(m_node->getSubtitle()), this);
    infoLayout->addWidget(m_subtitleEdit, 1, 1);

    mainLayout->addWidget(infoGroup);

    auto *body = new QWidget(this);
    auto *bodyLayout = new QVBoxLayout(body);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setWidget(body);
    scroll->setFrameShape(QFrame::NoFrame);
    mainLayout->addWidget(scroll, 1);

    // 2. Kind-specific UI section
    switch (m_node->getKind()) {
    case Canvas::NodeKind::TextInput:
        setupTextInputUi(bodyLayout);
        break;
    case Canvas::NodeKind::ImageInput:
        setupImageInputUi(bodyLayout);
        break;
    case Canvas::NodeKind::PromptProcessor:
        setupPromptProcessorUi(bodyLayout);
        break;
    case Canvas::NodeKind::ImageOutput:
        setupImageOutputUi(bodyLayout);
        break;
    case Canvas::NodeKind::ImageEditor:
        setupImageEditorUi(bodyLayout);
        break;
    case Canvas::NodeKind::Note:
        setupNoteUi(bodyLayout);
        break;
    default:
        setupGenericUi(bodyLayout);
        break;
    }

    mainLayout->addStretch();

    // 3. Dialog Action Buttons
    auto *btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    auto *cancelBtn = new QPushButton("Cancel", this);
    cancelBtn->setObjectName("secondaryBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(cancelBtn);

    auto *applyBtn = new QPushButton("Apply Changes", this);
    connect(applyBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onApplyAndClose);
    btnLayout->addWidget(applyBtn);

    mainLayout->addLayout(btnLayout);
}

} // namespace UI
