#include "DialogChrome.h"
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
    setupUi();
    installDialogChrome(this,static_cast<QVBoxLayout*>(layout()));
    Design::applyDialog(this);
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
