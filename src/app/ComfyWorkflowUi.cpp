#include "services/StoragePaths.h"
#include "ComfyWorkflowModalSupport.h"

namespace UI {

void ComfyWorkflowModal::setupUi() {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Top Header: Server Connection Bar
    auto *serverBox = new QGroupBox("ComfyUI Server Endpoint", this);
    auto *serverLayout = new QHBoxLayout(serverBox);
    serverLayout->setContentsMargins(10, 8, 10, 8);
    serverLayout->setSpacing(10);

    serverLayout->addWidget(new QLabel("Endpoint URL:", serverBox));
    m_serverUrlEdit = new QLineEdit("http://127.0.0.1:8188", serverBox);
    serverLayout->addWidget(m_serverUrlEdit, 2);

    m_testConnBtn = new QPushButton("🔗 Test Connection", serverBox);
    connect(m_testConnBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onTestConnection);
    serverLayout->addWidget(m_testConnBtn);

    m_browserBtn = new QPushButton("🌐 Open in Browser", serverBox);
    connect(m_browserBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onOpenInBrowser);
    serverLayout->addWidget(m_browserBtn);

    m_serverStatusLabel = new QLabel("Status: Not checked", serverBox);
    m_serverStatusLabel->setStyleSheet("color: #94a3b8; font-weight: 600;");
    serverLayout->addWidget(m_serverStatusLabel, 1);

    mainLayout->addWidget(serverBox);

    // Center Splitter: Left (Workflow & Bindings), Right (Preview & Execution)
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    // Left Container
    auto *leftWidget = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(0, 0, 8, 0);
    leftLayout->setSpacing(10);

    // Workflow Selection Group
    auto *wfBox = new QGroupBox("Workflow Definition (API Format)", leftWidget);
    auto *wfLayout = new QVBoxLayout(wfBox);
    wfLayout->setSpacing(8);

    auto *wfFileRow = new QHBoxLayout();
    m_workflowNameEdit = new QLineEdit(wfBox);
    m_workflowNameEdit->setPlaceholderText("Import an API JSON workflow file...");
    wfFileRow->addWidget(m_workflowNameEdit, 1);

    m_importBtn = new QPushButton("📂 Import API JSON...", wfBox);
    connect(m_importBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onImportWorkflow);
    wfFileRow->addWidget(m_importBtn);
    wfLayout->addLayout(wfFileRow);

    m_workflowSummaryLabel =
        new QLabel("No workflow loaded. Click 'Import API JSON' to select a workflow.", wfBox);
    m_workflowSummaryLabel->setWordWrap(true);
    m_workflowSummaryLabel->setStyleSheet("color: #cbd5e1; font-size: 11px;");
    wfLayout->addWidget(m_workflowSummaryLabel);

    // Tab widget for JSON view & bindings
    auto *tabWidget = new QTabWidget(wfBox);

    // Tab 1: Parameter & Sockets Bindings
    auto *bindingsTab = new QWidget(tabWidget);
    auto *bindingsLayout = new QVBoxLayout(bindingsTab);
    bindingsLayout->setSpacing(8);

    // Output Nodes row
    auto *outRow = new QHBoxLayout();
    outRow->addWidget(new QLabel("Output Node(s) ID:", bindingsTab));
    m_outputNodesEdit = new QLineEdit(bindingsTab);
    m_outputNodesEdit->setPlaceholderText("e.g. 461, 9");
    outRow->addWidget(m_outputNodesEdit, 1);
    m_autoDetectBtn = new QPushButton("🔍 Auto-detect", bindingsTab);
    connect(m_autoDetectBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onAutoDetectOutputs);
    outRow->addWidget(m_autoDetectBtn);
    bindingsLayout->addLayout(outRow);

    // Prompt Binding Box
    auto *promptBox = new QGroupBox("Prompt Sockets & Binding", bindingsTab);
    auto *promptLayout = new QVBoxLayout(promptBox);
    promptLayout->setSpacing(6);

    m_useWorkflowPromptCheck =
        new QCheckBox("Use Workflow's own internal prompt (no external override)", promptBox);
    promptLayout->addWidget(m_useWorkflowPromptCheck);

    auto *promptForm = new QFormLayout();
    m_promptNodeEdit = new QLineEdit(promptBox);
    m_promptNodeEdit->setPlaceholderText("e.g. 459:484 or 6");
    promptForm->addRow("Target Node ID:", m_promptNodeEdit);

    m_promptInputEdit = new QLineEdit(promptBox);
    m_promptInputEdit->setPlaceholderText("e.g. on_false or text");
    promptForm->addRow("Target Input Name:", m_promptInputEdit);
    promptLayout->addLayout(promptForm);

    promptLayout->addWidget(new QLabel("Optional Prompt Override / Text:", promptBox));
    m_customPromptEdit = new QPlainTextEdit(promptBox);
    m_customPromptEdit->setPlaceholderText("Enter prompt to inject into the workflow if bound...");
    m_customPromptEdit->setMaximumHeight(70);
    promptLayout->addWidget(m_customPromptEdit);

    auto *imageBox = new QGroupBox("Original image / mask bindings", bindingsTab);
    auto *imageLayout = new QFormLayout(imageBox);
    const QStringList roles{"Image A", "Image B", "Mask"};
    for (int i = 0; i < 3; ++i) {
        auto *row = new QWidget(imageBox);
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        m_imagePaths[i] = new QLineEdit(row);
        m_imagePaths[i]->setPlaceholderText("Original local image (or connect node port)");
        auto *browse = new QPushButton("...", row);
        browse->setMaximumWidth(32);
        connect(browse, &QPushButton::clicked, this, [this, i] {
            const auto path = QFileDialog::getOpenFileName(this, "Select original image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                           "Images (*.png *.jpg *.jpeg *.webp *.gif)");
            if (!path.isEmpty())
                m_imagePaths[i]->setText(path);
        });
        m_imageNodes[i] = new QLineEdit(row);
        m_imageNodes[i]->setPlaceholderText("IDs: 12, 13");
        m_imageNodes[i]->setToolTip(
            "One node ID per original image in collection order, separated by commas.");
        m_imageNodes[i]->setMaximumWidth(140);
        m_imageInputs[i] = new QLineEdit("image", row);
        m_imageInputs[i]->setMaximumWidth(90);
        layout->addWidget(m_imagePaths[i], 1);
        layout->addWidget(browse);
        layout->addWidget(m_imageNodes[i]);
        layout->addWidget(m_imageInputs[i]);
        imageLayout->addRow(roles[i], row);
    }
    auto *maskHelp = new QLabel("Mask is uploaded unchanged to a dedicated filename input. Set the workflow "
                                "mask loader/channel explicitly; no implicit alpha conversion.",
                                imageBox);
    maskHelp->setWordWrap(true);
    imageLayout->addRow(maskHelp);
    bindingsLayout->addWidget(imageBox);
    bindingsLayout->addWidget(promptBox);
    tabWidget->addTab(bindingsTab, "Sockets & Bindings");

    // Tab 2: Raw API JSON Editor
    auto *jsonTab = new QWidget(tabWidget);
    auto *jsonLayout = new QVBoxLayout(jsonTab);
    m_workflowJsonEdit = new QPlainTextEdit(jsonTab);
    m_workflowJsonEdit->setFont(QFont("Consolas", 10));
    m_workflowJsonEdit->setPlaceholderText("{\n  \"node_id\": {\n    \"class_type\": ...\n  }\n}");
    jsonLayout->addWidget(m_workflowJsonEdit);

    auto *validateBtn = new QPushButton("✓ Validate JSON Graph", jsonTab);
    connect(validateBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onValidateWorkflow);
    jsonLayout->addWidget(validateBtn);
    tabWidget->addTab(jsonTab, "Raw API JSON");

    wfLayout->addWidget(tabWidget);
    leftLayout->addWidget(wfBox);
    splitter->addWidget(leftWidget);

    // Right Container: Preview & Execution
    auto *rightWidget = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(rightWidget);
    rightLayout->setContentsMargins(8, 0, 0, 0);
    rightLayout->setSpacing(10);

    // Execution Controls Box
    auto *execBox = new QGroupBox("Execution Controls", rightWidget);
    auto *execLayout = new QVBoxLayout(execBox);
    execLayout->setSpacing(10);

    auto *execBtnRow = new QHBoxLayout();
    m_runBtn = new QPushButton("⚡ Run Workflow", execBox);
    m_runBtn->setObjectName("runBtn");
    m_runBtn->setCursor(Qt::PointingHandCursor);
    connect(m_runBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onRunWorkflow);
    execBtnRow->addWidget(m_runBtn, 2);

    m_stopBtn = new QPushButton("⏹ Stop", execBox);
    m_stopBtn->setObjectName("stopBtn");
    m_stopBtn->setEnabled(false);
    m_stopBtn->setCursor(Qt::PointingHandCursor);
    connect(m_stopBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onStopWorkflow);
    execBtnRow->addWidget(m_stopBtn, 1);
    execLayout->addLayout(execBtnRow);

    // Status & Error
    auto *statusRow = new QHBoxLayout();
    statusRow->addWidget(new QLabel("Status:", execBox));
    m_statusBadgeLabel = new QLabel("Idle", execBox);
    m_statusBadgeLabel->setStyleSheet("background-color: #1e293b; color: #38bdf8; padding: 4px 10px; "
                                      "border-radius: 4px; font-weight: bold;");
    statusRow->addWidget(m_statusBadgeLabel);
    statusRow->addStretch();
    execLayout->addLayout(statusRow);

    m_errorLabel = new QLabel(execBox);
    m_errorLabel->setStyleSheet("color: #f87171; font-size: 11px;");
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();
    execLayout->addWidget(m_errorLabel);

    rightLayout->addWidget(execBox);

    // Preview Box
    auto *previewBox = new QGroupBox("Generated Output Preview", rightWidget);
    auto *previewLayout = new QVBoxLayout(previewBox);
    previewLayout->setSpacing(8);

    m_imagePreviewLabel = new QLabel(previewBox);
    m_imagePreviewLabel->setAlignment(Qt::AlignCenter);
    m_imagePreviewLabel->setStyleSheet(
        "background-color: #0b0f19; border: 1px dashed #334155; border-radius: 6px;");
    m_imagePreviewLabel->setMinimumSize(280, 240);
    m_imagePreviewLabel->setText("No output generated yet");
    previewLayout->addWidget(m_imagePreviewLabel, 1);
    m_outputSelect = new QComboBox(previewBox);
    previewLayout->addWidget(m_outputSelect);
    connect(m_outputSelect, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index >= 0 && index < m_outputPaths.size())
            updatePreviewImage(m_outputPaths[index]);
    });

    m_imageInfoLabel = new QLabel(previewBox);
    m_imageInfoLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    m_imageInfoLabel->setAlignment(Qt::AlignCenter);
    previewLayout->addWidget(m_imageInfoLabel);

    auto *previewActionRow = new QHBoxLayout();
    m_viewFullBtn = new QPushButton("🔍 Open in Viewer", previewBox);
    m_viewFullBtn->setEnabled(false);
    connect(m_viewFullBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onOpenPreviewInViewer);
    previewActionRow->addWidget(m_viewFullBtn);

    m_saveAsBtn = new QPushButton("💾 Save Image As...", previewBox);
    m_saveAsBtn->setEnabled(false);
    connect(m_saveAsBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onSaveImageAs);
    previewActionRow->addWidget(m_saveAsBtn);
    previewLayout->addLayout(previewActionRow);

    rightLayout->addWidget(previewBox, 1);
    splitter->addWidget(rightWidget);

    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    mainLayout->addWidget(splitter, 1);

    // Bottom Action Bar: Apply / Close
    auto *bottomRow = new QHBoxLayout();
    bottomRow->addStretch();

    auto *cancelBtn = new QPushButton("Cancel", this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(cancelBtn);

    auto *applyBtn = new QPushButton("Apply & Save", this);
    applyBtn->setStyleSheet(
        "background-color: #0284c7; color: #ffffff; font-weight: bold; padding: 8px 20px;");
    connect(applyBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onApplyAndClose);
    bottomRow->addWidget(applyBtn);

    mainLayout->addLayout(bottomRow);
}

} // namespace UI
