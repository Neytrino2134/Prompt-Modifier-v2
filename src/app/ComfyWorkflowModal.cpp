#include "ComfyWorkflowModal.h"
#include "ImageViewerModal.h"
#include "../services/ComfyWorkflow.h"
#include "../services/ImageExecutionService.h"
#include "../services/GenerationQueue.h"
#include <QFileInfo>
#include <QFileDialog>
#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPixmap>
#include <QImageReader>
#include <QUuid>
#include <QGroupBox>
#include <QFormLayout>
#include <QSplitter>
#include <QRegularExpression>

namespace UI {
namespace {
QJsonObject imageBindingsFromFields(QLineEdit* const* nodes,QLineEdit* const* inputs) {
    QJsonObject bindings;const QStringList roles{"a","b","mask"};
    for(int i=0;i<3;++i) {
        const auto ids=nodes[i]->text().split(QRegularExpression("[,;\\s]+"),Qt::SkipEmptyParts);
        const auto names=inputs[i]->text().split(QRegularExpression("[,;\\s]+"),Qt::SkipEmptyParts);
        QJsonArray list;
        for(int j=0;j<ids.size();++j)list.append(QJsonObject{{"nodeId",ids[j]},{"input",names.size()==1?names.first():names.value(j,"image")}});
        if(list.size()==1)bindings[roles[i]]=list.first();else if(!list.isEmpty())bindings[roles[i]]=list;
    }
    return bindings;
}
}

ComfyWorkflowModal::ComfyWorkflowModal(
    std::shared_ptr<Canvas::NodeEntity> node,
    QWidget* parent,
    const QString& owner
) : QDialog(parent), m_node(std::move(node)) {
    setWindowTitle("ComfyUI Workflow Inspector & Runner");
    resize(1000, 720);
    setMinimumSize(780, 560);
    setStyleSheet(
        "QDialog, QWidget { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QLineEdit, QPlainTextEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 4px; padding: 6px; font-size: 12px; }"
        "QLineEdit:focus, QPlainTextEdit:focus { border: 1px solid #38bdf8; }"
        "QGroupBox { font-weight: bold; border: 1px solid #334155; border-radius: 6px; margin-top: 12px; padding-top: 14px; font-size: 12px; color: #38bdf8; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 10px; padding: 0 4px; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 14px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton#runBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #059669, stop:1 #10b981); color: #ffffff; border: none; font-weight: bold; font-size: 13px; padding: 8px 18px; }"
        "QPushButton#runBtn:hover { background-color: #10b981; }"
        "QPushButton#runBtn:disabled { background-color: #334155; color: #64748b; }"
        "QPushButton#stopBtn { background-color: #dc2626; color: #ffffff; border: none; font-weight: bold; font-size: 13px; padding: 8px 18px; }"
        "QPushButton#stopBtn:hover { background-color: #ef4444; }"
        "QPushButton#stopBtn:disabled { background-color: #334155; color: #64748b; }"
        "QCheckBox { color: #cbd5e1; font-size: 12px; spacing: 8px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #475569; border-radius: 3px; background-color: #1e293b; }"
        "QCheckBox::indicator:checked { background-color: #0284c7; border-color: #38bdf8; }"
        "QLabel { color: #94a3b8; font-size: 12px; }"
        "QTabWidget::pane { border: 1px solid #334155; background-color: #1e293b; border-radius: 4px; }"
        "QTabBar::tab { background-color: #0f172a; color: #94a3b8; padding: 8px 16px; border-top-left-radius: 4px; border-top-right-radius: 4px; font-weight: 600; }"
        "QTabBar::tab:selected { background-color: #1e293b; color: #38bdf8; border-bottom: 2px solid #38bdf8; }"
    );

    m_owner=owner;
    if(m_owner.isEmpty() && m_node){
        auto identity=m_node->getProperty("comfy_origin_id","");
        if(identity.empty()){identity=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();m_node->setProperty("comfy_origin_id",identity);}
        m_owner="node:"+QString::fromStdString(identity);
    }
    setupUi();
    if(m_node && m_node->getKind()!=Canvas::NodeKind::ComfyWorkflow) {
        setWindowTitle("ComfyUI Provider Settings");
        m_runBtn->hide();m_stopBtn->hide();
        m_customPromptEdit->setReadOnly(true);
        m_customPromptEdit->setToolTip("Edit the prompt in the node. Run generation from the node after applying settings.");
        for(auto* field:m_imagePaths) {field->setReadOnly(true);field->setToolTip("Inputs are owned by the node and its connected ports.");}
    }
    loadFromNode();
    connect(&Services::GenerationQueue::instance(),&Services::GenerationQueue::changed,this,&ComfyWorkflowModal::syncTaskState);
    syncTaskState();
}

void ComfyWorkflowModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Top Header: Server Connection Bar
    auto* serverBox = new QGroupBox("ComfyUI Server Endpoint", this);
    auto* serverLayout = new QHBoxLayout(serverBox);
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
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    // Left Container
    auto* leftWidget = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(0, 0, 8, 0);
    leftLayout->setSpacing(10);

    // Workflow Selection Group
    auto* wfBox = new QGroupBox("Workflow Definition (API Format)", leftWidget);
    auto* wfLayout = new QVBoxLayout(wfBox);
    wfLayout->setSpacing(8);

    auto* wfFileRow = new QHBoxLayout();
    m_workflowNameEdit = new QLineEdit(wfBox);
    m_workflowNameEdit->setPlaceholderText("Import an API JSON workflow file...");
    wfFileRow->addWidget(m_workflowNameEdit, 1);

    m_importBtn = new QPushButton("📂 Import API JSON...", wfBox);
    connect(m_importBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onImportWorkflow);
    wfFileRow->addWidget(m_importBtn);
    wfLayout->addLayout(wfFileRow);

    m_workflowSummaryLabel = new QLabel("No workflow loaded. Click 'Import API JSON' to select a workflow.", wfBox);
    m_workflowSummaryLabel->setWordWrap(true);
    m_workflowSummaryLabel->setStyleSheet("color: #cbd5e1; font-size: 11px;");
    wfLayout->addWidget(m_workflowSummaryLabel);

    // Tab widget for JSON view & bindings
    auto* tabWidget = new QTabWidget(wfBox);

    // Tab 1: Parameter & Sockets Bindings
    auto* bindingsTab = new QWidget(tabWidget);
    auto* bindingsLayout = new QVBoxLayout(bindingsTab);
    bindingsLayout->setSpacing(8);

    // Output Nodes row
    auto* outRow = new QHBoxLayout();
    outRow->addWidget(new QLabel("Output Node(s) ID:", bindingsTab));
    m_outputNodesEdit = new QLineEdit(bindingsTab);
    m_outputNodesEdit->setPlaceholderText("e.g. 461, 9");
    outRow->addWidget(m_outputNodesEdit, 1);
    m_autoDetectBtn = new QPushButton("🔍 Auto-detect", bindingsTab);
    connect(m_autoDetectBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onAutoDetectOutputs);
    outRow->addWidget(m_autoDetectBtn);
    bindingsLayout->addLayout(outRow);

    // Prompt Binding Box
    auto* promptBox = new QGroupBox("Prompt Sockets & Binding", bindingsTab);
    auto* promptLayout = new QVBoxLayout(promptBox);
    promptLayout->setSpacing(6);

    m_useWorkflowPromptCheck = new QCheckBox("Use Workflow's own internal prompt (no external override)", promptBox);
    promptLayout->addWidget(m_useWorkflowPromptCheck);

    auto* promptForm = new QFormLayout();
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

    auto* imageBox=new QGroupBox("Original image / mask bindings",bindingsTab);auto* imageLayout=new QFormLayout(imageBox);
    const QStringList roles{"Image A","Image B","Mask"};
    for(int i=0;i<3;++i){
        auto* row=new QWidget(imageBox);auto* layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
        m_imagePaths[i]=new QLineEdit(row);m_imagePaths[i]->setPlaceholderText("Original local image (or connect node port)");
        auto* browse=new QPushButton("...",row);browse->setMaximumWidth(32);
        connect(browse,&QPushButton::clicked,this,[this,i]{const auto path=QFileDialog::getOpenFileName(this,"Select original image",{},"Images (*.png *.jpg *.jpeg *.webp *.gif)");if(!path.isEmpty())m_imagePaths[i]->setText(path);});
        m_imageNodes[i]=new QLineEdit(row);m_imageNodes[i]->setPlaceholderText("IDs: 12, 13");m_imageNodes[i]->setToolTip("One node ID per original image in collection order, separated by commas.");m_imageNodes[i]->setMaximumWidth(140);
        m_imageInputs[i]=new QLineEdit("image",row);m_imageInputs[i]->setMaximumWidth(90);
        layout->addWidget(m_imagePaths[i],1);layout->addWidget(browse);layout->addWidget(m_imageNodes[i]);layout->addWidget(m_imageInputs[i]);imageLayout->addRow(roles[i],row);
    }
    auto* maskHelp=new QLabel("Mask is uploaded unchanged to a dedicated filename input. Set the workflow mask loader/channel explicitly; no implicit alpha conversion.",imageBox);maskHelp->setWordWrap(true);imageLayout->addRow(maskHelp);
    bindingsLayout->addWidget(imageBox);
    bindingsLayout->addWidget(promptBox);
    tabWidget->addTab(bindingsTab, "Sockets & Bindings");

    // Tab 2: Raw API JSON Editor
    auto* jsonTab = new QWidget(tabWidget);
    auto* jsonLayout = new QVBoxLayout(jsonTab);
    m_workflowJsonEdit = new QPlainTextEdit(jsonTab);
    m_workflowJsonEdit->setFont(QFont("Consolas", 10));
    m_workflowJsonEdit->setPlaceholderText("{\n  \"node_id\": {\n    \"class_type\": ...\n  }\n}");
    jsonLayout->addWidget(m_workflowJsonEdit);

    auto* validateBtn = new QPushButton("✓ Validate JSON Graph", jsonTab);
    connect(validateBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onValidateWorkflow);
    jsonLayout->addWidget(validateBtn);
    tabWidget->addTab(jsonTab, "Raw API JSON");

    wfLayout->addWidget(tabWidget);
    leftLayout->addWidget(wfBox);
    splitter->addWidget(leftWidget);

    // Right Container: Preview & Execution
    auto* rightWidget = new QWidget(splitter);
    auto* rightLayout = new QVBoxLayout(rightWidget);
    rightLayout->setContentsMargins(8, 0, 0, 0);
    rightLayout->setSpacing(10);

    // Execution Controls Box
    auto* execBox = new QGroupBox("Execution Controls", rightWidget);
    auto* execLayout = new QVBoxLayout(execBox);
    execLayout->setSpacing(10);

    auto* execBtnRow = new QHBoxLayout();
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
    auto* statusRow = new QHBoxLayout();
    statusRow->addWidget(new QLabel("Status:", execBox));
    m_statusBadgeLabel = new QLabel("Idle", execBox);
    m_statusBadgeLabel->setStyleSheet("background-color: #1e293b; color: #38bdf8; padding: 4px 10px; border-radius: 4px; font-weight: bold;");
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
    auto* previewBox = new QGroupBox("Generated Output Preview", rightWidget);
    auto* previewLayout = new QVBoxLayout(previewBox);
    previewLayout->setSpacing(8);

    m_imagePreviewLabel = new QLabel(previewBox);
    m_imagePreviewLabel->setAlignment(Qt::AlignCenter);
    m_imagePreviewLabel->setStyleSheet("background-color: #0b0f19; border: 1px dashed #334155; border-radius: 6px;");
    m_imagePreviewLabel->setMinimumSize(280, 240);
    m_imagePreviewLabel->setText("No output generated yet");
    previewLayout->addWidget(m_imagePreviewLabel, 1);
    m_outputSelect=new QComboBox(previewBox);previewLayout->addWidget(m_outputSelect);
    connect(m_outputSelect,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int index){if(index>=0 && index<m_outputPaths.size())updatePreviewImage(m_outputPaths[index]);});

    m_imageInfoLabel = new QLabel(previewBox);
    m_imageInfoLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    m_imageInfoLabel->setAlignment(Qt::AlignCenter);
    previewLayout->addWidget(m_imageInfoLabel);

    auto* previewActionRow = new QHBoxLayout();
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
    auto* bottomRow = new QHBoxLayout();
    bottomRow->addStretch();

    auto* cancelBtn = new QPushButton("Cancel", this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(cancelBtn);

    auto* applyBtn = new QPushButton("Apply & Save", this);
    applyBtn->setStyleSheet("background-color: #0284c7; color: #ffffff; font-weight: bold; padding: 8px 20px;");
    connect(applyBtn, &QPushButton::clicked, this, &ComfyWorkflowModal::onApplyAndClose);
    bottomRow->addWidget(applyBtn);

    mainLayout->addLayout(bottomRow);
}

void ComfyWorkflowModal::loadFromNode() {
    if (!m_node) return;

    QString serverUrl = QString::fromStdString(m_node->getProperty("comfy_server_url", "http://127.0.0.1:8188"));
    if (serverUrl.isEmpty()) serverUrl = "http://127.0.0.1:8188";
    m_serverUrlEdit->setText(serverUrl);

    m_workflowNameEdit->setText(QString::fromStdString(m_node->getProperty("comfy_workflow_name", "")));
    m_workflowJsonEdit->setPlainText(QString::fromStdString(m_node->getProperty("comfy_workflow_json", "")));
    m_outputNodesEdit->setText(QString::fromStdString(m_node->getProperty("comfy_output_nodes", "")));

    m_promptNodeEdit->setText(QString::fromStdString(m_node->getProperty("comfy_prompt_binding_node", "")));
    m_promptInputEdit->setText(QString::fromStdString(m_node->getProperty("comfy_prompt_binding_input", "")));
    m_useWorkflowPromptCheck->setChecked(m_node->getProperty("comfy_use_workflow_prompt", "false") == "true");

    QString prompt = QString::fromStdString(m_node->getContentText());
    m_customPromptEdit->setPlainText(prompt);

    const auto imageBindings=QJsonDocument::fromJson(QByteArray::fromStdString(m_node->getProperty("comfy_image_bindings","{}"))).object();
    const QStringList roles{"a","b","mask"};
    m_imagePaths[0]->setText(QString::fromStdString(m_node->getImagePathA()));m_imagePaths[1]->setText(QString::fromStdString(m_node->getImagePathB()));m_imagePaths[2]->setText(QString::fromStdString(m_node->getProperty("comfy_mask_path","")));
    for(int i=0;i<3;++i){
        const auto raw=imageBindings[roles[i]];const auto list=raw.isArray()?raw.toArray():QJsonArray{raw};QStringList ids,names;
        for(const auto& entry:list){const auto binding=entry.toObject();if(!binding.isEmpty()){ids<<binding["nodeId"].toString();names<<binding["input"].toString("image");}}
        m_imageNodes[i]->setText(ids.join(", "));m_imageInputs[i]->setText(names.isEmpty()?"image":names.join(", "));
    }
    QStringList savedOutputs;for(auto path:QJsonDocument::fromJson(QByteArray::fromStdString(m_node->getProperty("comfy_outputs","[]"))).array())savedOutputs<<path.toString();
    if(!savedOutputs.isEmpty())showOutputs(savedOutputs);
    updateWorkflowSummary();

    QString outImg = QString::fromStdString(m_node->getOutputImagePath());
    if (!outImg.isEmpty() && QFile::exists(outImg)) {
        updatePreviewImage(outImg);
    }
}

void ComfyWorkflowModal::saveToNode() {
    if (!m_node) return;

    m_node->setProperty("comfy_server_url", m_serverUrlEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_workflow_name", m_workflowNameEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_workflow_json", m_workflowJsonEdit->toPlainText().toStdString());
    m_node->setProperty("comfy_output_nodes", m_outputNodesEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_prompt_binding_node", m_promptNodeEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_prompt_binding_input", m_promptInputEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_use_workflow_prompt", m_useWorkflowPromptCheck->isChecked() ? "true" : "false");

    const auto imageBindings=imageBindingsFromFields(m_imageNodes,m_imageInputs);
    m_node->setProperty("comfy_image_bindings",QJsonDocument(imageBindings).toJson(QJsonDocument::Compact).toStdString());
    if(m_node->getKind()==Canvas::NodeKind::ComfyWorkflow) {
        m_node->setContentText(m_customPromptEdit->toPlainText().toStdString());
        m_node->setImagePathA(m_imagePaths[0]->text().trimmed().toStdString());m_node->setImagePathB(m_imagePaths[1]->text().trimmed().toStdString());m_node->setProperty("comfy_mask_path",m_imagePaths[2]->text().trimmed().toStdString());
    }
    m_node->markDirty();
}

void ComfyWorkflowModal::onApplyAndClose() {
    saveToNode();
    accept();
}

void ComfyWorkflowModal::onTestConnection() {
    QUrl endpoint;QString validationError;
    if(!Services::ComfyWorkflow::endpoint(m_serverUrlEdit->text(),&endpoint,&validationError)){
        m_serverStatusLabel->setText(validationError);return;
    }
    const auto url=endpoint.resolved(QUrl("system_stats"));

    m_serverStatusLabel->setText("Testing connection...");
    m_serverStatusLabel->setStyleSheet("color: #38bdf8; font-weight: 600;");

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(30000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);

    QNetworkReply* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QByteArray data = reply->readAll();
            QJsonDocument doc = QJsonDocument::fromJson(data);
            QJsonObject obj = doc.object();
            QString version = obj["system"].toObject()["comfyui_version"].toString("active");
            m_serverStatusLabel->setText("✓ Connected (ComfyUI " + version + ")");
            m_serverStatusLabel->setStyleSheet("color: #4ade80; font-weight: 600;");
        } else {
            m_serverStatusLabel->setText("✗ Connection failed: " + reply->errorString());
            m_serverStatusLabel->setStyleSheet("color: #f87171; font-weight: 600;");
        }
    });
}

void ComfyWorkflowModal::onOpenInBrowser() {
    QString urlStr = m_serverUrlEdit->text().trimmed();
    if (!urlStr.isEmpty()) {
        QDesktopServices::openUrl(QUrl(urlStr));
    }
}

void ComfyWorkflowModal::onImportWorkflow() {
    QString filePath = QFileDialog::getOpenFileName(
        this,
        "Import ComfyUI API Workflow",
        "",
        "JSON Files (*.json);;All Files (*)"
    );
    if (filePath.isEmpty()) return;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "File Error", "Could not open workflow file: " + filePath);
        return;
    }

    QByteArray bytes = file.readAll();
    QJsonObject graph;
    QString error;

    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) {
        QMessageBox::critical(
            this,
            "Invalid ComfyUI API JSON",
            "The selected file is not a valid ComfyUI API JSON export.\n\n"
            "Note: In ComfyUI, please enable 'Enable Dev mode Options' in settings, then use 'Save (API Format)' to export the workflow.\n\n"
            "Parser message: " + error
        );
        return;
    }

    if (!Services::ComfyWorkflow::validate(graph, &error)) {
        QMessageBox::critical(this, "Graph Validation Error", "Validation failed:\n" + error);
        return;
    }

    m_workflowNameEdit->setText(QFileInfo(filePath).fileName());
    m_workflowJsonEdit->setPlainText(QString::fromUtf8(QJsonDocument(graph).toJson(QJsonDocument::Indented)));

    updateWorkflowSummary();
    onAutoDetectOutputs();
}

void ComfyWorkflowModal::onValidateWorkflow() {
    QByteArray bytes = m_workflowJsonEdit->toPlainText().toUtf8();
    QJsonObject graph;
    QString error;

    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) {
        m_errorLabel->setText("JSON Parse Error: " + error);
        m_errorLabel->show();
        return;
    }

    if (!Services::ComfyWorkflow::validate(graph, &error)) {
        m_errorLabel->setText("Graph Validation Error: " + error);
        m_errorLabel->show();
        return;
    }

    m_errorLabel->hide();
    updateWorkflowSummary();
    QMessageBox::information(this, "Validation Success", QString("Workflow graph is valid!\nDetected %1 nodes.").arg(graph.size()));
}

void ComfyWorkflowModal::onAutoDetectOutputs() {
    QByteArray bytes = m_workflowJsonEdit->toPlainText().toUtf8();
    QJsonObject graph;
    QString error;
    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) return;

    const auto outputNodeIds=Services::ComfyWorkflow::outputNodes(graph);

    if (!outputNodeIds.isEmpty()) {
        m_outputNodesEdit->setText(outputNodeIds.join(", "));
    }
}

void ComfyWorkflowModal::updateWorkflowSummary() {
    QByteArray bytes = m_workflowJsonEdit->toPlainText().toUtf8();
    QJsonObject graph;
    QString error;

    if (bytes.trimmed().isEmpty()) {
        m_workflowSummaryLabel->setText("No workflow loaded. Click 'Import API JSON' to select a workflow.");
        return;
    }

    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) {
        m_workflowSummaryLabel->setText("⚠️ Workflow JSON contains syntax or format errors.");
        return;
    }

    QStringList classes = Services::ComfyWorkflow::classes(graph);
    m_workflowSummaryLabel->setText(
        QString("✓ Valid API Workflow: %1 nodes loaded.\nClasses: %2")
            .arg(graph.size())
            .arg(classes.mid(0, 6).join(", ") + (classes.size() > 6 ? "..." : ""))
    );
}

void ComfyWorkflowModal::setRunningState(bool running) {
    m_runBtn->setEnabled(!running);
    m_stopBtn->setEnabled(running);
    m_importBtn->setEnabled(!running);

    if (running) {
        m_statusBadgeLabel->setText("Running...");
        m_statusBadgeLabel->setStyleSheet("background-color: #0369a1; color: #ffffff; padding: 4px 10px; border-radius: 4px; font-weight: bold;");
    } else {
        m_statusBadgeLabel->setText("Ready");
        m_statusBadgeLabel->setStyleSheet("background-color: #1e293b; color: #38bdf8; padding: 4px 10px; border-radius: 4px; font-weight: bold;");
    }
}

void ComfyWorkflowModal::syncTaskState() {
    const auto& tasks=Services::GenerationQueue::instance().tasks();
    for(const auto& task:tasks){
        if(m_activeTaskId.isEmpty()){
            if(task.owner!=m_owner || Services::GenerationQueue::terminal(task.state))continue;
            m_activeTaskId=task.id;
        }
        if(task.id!=m_activeTaskId)continue;
        const bool terminal=Services::GenerationQueue::terminal(task.state);
        setRunningState(!terminal);
        m_statusBadgeLabel->setText(Services::GenerationQueue::stateName(task.state));
        m_stopBtn->setEnabled(!terminal && task.state!=Services::TaskState::Cancelling);
        if(terminal){
            m_activeTaskId.clear();
            if(task.state==Services::TaskState::Completed)showOutputs(task.outputs.isEmpty()?QStringList{task.output}:task.outputs);
            if(!task.error.isEmpty()){m_errorLabel->setText(task.error);m_errorLabel->show();}
        }
        return;
    }
}

void ComfyWorkflowModal::onRunWorkflow() {
    if(m_node && m_node->getKind()!=Canvas::NodeKind::ComfyWorkflow)return;
    syncTaskState();
    if(!m_activeTaskId.isEmpty())return;
    QByteArray bytes = m_workflowJsonEdit->toPlainText().toUtf8();
    QJsonObject graph;
    QString error;

    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) {
        m_errorLabel->setText("Cannot run: " + error);
        m_errorLabel->show();
        return;
    }

    QStringList outNodes = m_outputNodesEdit->text().split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
    Services::ImageRequest request;
    request.prompt=m_customPromptEdit->toPlainText();request.nodeTitle=m_node?QString::fromStdString(m_node->getTitle()):"ComfyUI Workflow";
    request.owner=m_owner;request.generationToken=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const Services::ComfyBinding binding{m_promptNodeEdit->text().trimmed(),m_promptInputEdit->text().trimmed()};
    if(!Services::ComfyWorkflow::prepare(&request,graph,outNodes,m_serverUrlEdit->text(),m_useWorkflowPromptCheck->isChecked(),binding,&error)){
        m_errorLabel->setText(error);m_errorLabel->show();return;
    }
    const auto imageBindings=imageBindingsFromFields(m_imageNodes,m_imageInputs);
    for(int i=0;i<3;++i){
        const auto path=m_imagePaths[i]->text().trimmed();
        if(!path.isEmpty()){if(i==2)request.maskPath=path;else {request.imageRoles[i==0?"a":"b"]={path};request.images<<path;}}

    }
    request.providerOptions["imageBindings"]=imageBindings;
    if(m_node){
        m_node->setProperty("generation_token",request.generationToken.toStdString());
        m_node->setProperty("comfy_status","running");m_node->setProperty("comfy_error","");
    }
    m_errorLabel->hide();setRunningState(true);
    const auto weak=std::weak_ptr<Canvas::NodeEntity>(m_node);const auto token=request.generationToken;
    QPointer<ComfyWorkflowModal> guard(this);
    m_activeTaskId = Services::ImageExecutionService::instance().submitResult(
        request,
        [guard,weak,token](bool ok, const Services::ImageResult& result, const QString& err) {
            const auto savedPath=result.primary();
            auto origin=weak.lock();
            if(origin && QString::fromStdString(origin->getProperty("generation_token",""))==token){
                origin->setProperty("comfy_status",ok?"done":err=="Cancelled"?"cancelled":"failed");
                origin->setProperty("comfy_error",err.toStdString());
                if(ok){origin->setOutputImagePath(savedPath.toStdString());for(const auto& path:result.paths)origin->addHistoryOutput(path.toStdString());
                    origin->setProperty("comfy_outputs",QJsonDocument(QJsonArray::fromStringList(result.paths)).toJson(QJsonDocument::Compact).toStdString());
                    origin->setProperty("comfy_artifacts",QJsonDocument(result.artifacts).toJson(QJsonDocument::Compact).toStdString());}
            }
            if (!guard) return;
            guard->m_activeTaskId.clear();
            guard->setRunningState(false);
            if (ok) {
                guard->m_statusBadgeLabel->setText("Completed");
                guard->m_statusBadgeLabel->setStyleSheet("background-color: #065f46; color: #34d399; padding: 4px 10px; border-radius: 4px; font-weight: bold;");
                guard->showOutputs(result.paths);
            } else {
                guard->m_statusBadgeLabel->setText(err == "Cancelled" ? "Cancelled" : "Failed");
                guard->m_statusBadgeLabel->setStyleSheet("background-color: #7f1d1d; color: #f87171; padding: 4px 10px; border-radius: 4px; font-weight: bold;");
                guard->m_errorLabel->setText(err);
                guard->m_errorLabel->show();
            }
        }
    );
}

void ComfyWorkflowModal::onStopWorkflow() {
    if(m_activeTaskId.isEmpty())return;
    const auto task=m_activeTaskId;
    if(!Services::GenerationQueue::instance().cancel(task))return;
    // Queued cancellation can complete synchronously. Do not overwrite its terminal badge.
    if(m_activeTaskId.isEmpty())return;
    setRunningState(true);m_stopBtn->setEnabled(false);
    if(m_node)m_node->setProperty("comfy_status","cancelling");
    m_statusBadgeLabel->setText("Stopping...");
    m_statusBadgeLabel->setStyleSheet("background-color: #7f1d1d; color: #f87171; padding: 4px 10px; border-radius: 4px; font-weight: bold;");
}

void ComfyWorkflowModal::showOutputs(const QStringList& paths){
    m_outputPaths=paths;m_outputSelect->blockSignals(true);m_outputSelect->clear();
    for(int i=0;i<paths.size();++i)m_outputSelect->addItem(QString("Output %1 — %2").arg(i+1).arg(QFileInfo(paths[i]).fileName()));
    m_outputSelect->blockSignals(false);if(!paths.isEmpty())updatePreviewImage(paths.first());
}

void ComfyWorkflowModal::updatePreviewImage(const QString& path) {
    m_currentOutputPath = path;
    if (path.isEmpty() || !QFile::exists(path)) {
        m_imagePreviewLabel->setText("Image file not found on disk");
        m_viewFullBtn->setEnabled(false);
        m_saveAsBtn->setEnabled(false);
        return;
    }

    QImageReader reader(path);
    QSize origSize = reader.size();
    QImage img = reader.read();

    if (!img.isNull()) {
        QPixmap pix = QPixmap::fromImage(img).scaled(
            m_imagePreviewLabel->size(),
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation
        );
        m_imagePreviewLabel->setPixmap(pix);
        m_imageInfoLabel->setText(
            QString("%1 (%2×%3) — %4 KB")
                .arg(QFileInfo(path).fileName())
                .arg(origSize.width())
                .arg(origSize.height())
                .arg(QFileInfo(path).size() / 1024)
        );
        m_viewFullBtn->setEnabled(true);
        m_saveAsBtn->setEnabled(true);
    } else {
        m_imagePreviewLabel->setText("Failed to load image preview");
        m_viewFullBtn->setEnabled(false);
        m_saveAsBtn->setEnabled(false);
    }
}

void ComfyWorkflowModal::onOpenPreviewInViewer() {
    if (!m_currentOutputPath.isEmpty() && QFile::exists(m_currentOutputPath)) {
        auto* viewer = new ImageViewerModal(m_currentOutputPath, this);
        viewer->setAttribute(Qt::WA_DeleteOnClose);
        viewer->show();
    }
}

void ComfyWorkflowModal::onSaveImageAs() {
    if (m_currentOutputPath.isEmpty() || !QFile::exists(m_currentOutputPath)) return;

    QString savePath = QFileDialog::getSaveFileName(
        this,
        "Save Output Image",
        QFileInfo(m_currentOutputPath).fileName(),
        "PNG Image (*.png);;JPEG Image (*.jpg);;All Files (*)"
    );
    if (!savePath.isEmpty()) {
        QFile::copy(m_currentOutputPath, savePath);
    }
}

} // namespace UI
