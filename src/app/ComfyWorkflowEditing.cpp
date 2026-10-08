#include "services/StoragePaths.h"
#include "ComfyWorkflowModalSupport.h"

namespace UI {

void ComfyWorkflowModal::loadFromNode() {
    if (!m_node)
        return;

    QString serverUrl =
        QString::fromStdString(m_node->getProperty("comfy_server_url", "http://127.0.0.1:8188"));
    if (serverUrl.isEmpty())
        serverUrl = "http://127.0.0.1:8188";
    m_serverUrlEdit->setText(serverUrl);

    m_workflowNameEdit->setText(QString::fromStdString(m_node->getProperty("comfy_workflow_name", "")));
    m_workflowJsonEdit->setPlainText(QString::fromStdString(m_node->getProperty("comfy_workflow_json", "")));
    m_outputNodesEdit->setText(QString::fromStdString(m_node->getProperty("comfy_output_nodes", "")));

    m_promptNodeEdit->setText(QString::fromStdString(m_node->getProperty("comfy_prompt_binding_node", "")));
    m_promptInputEdit->setText(QString::fromStdString(m_node->getProperty("comfy_prompt_binding_input", "")));
    m_useWorkflowPromptCheck->setChecked(m_node->getProperty("comfy_use_workflow_prompt", "false") == "true");

    QString prompt = QString::fromStdString(m_node->getContentText());
    m_customPromptEdit->setPlainText(prompt);

    const auto imageBindings =
        QJsonDocument::fromJson(QByteArray::fromStdString(m_node->getProperty("comfy_image_bindings", "{}")))
            .object();
    const QStringList roles{"a", "b", "mask"};
    m_imagePaths[0]->setText(QString::fromStdString(m_node->getImagePathA()));
    m_imagePaths[1]->setText(QString::fromStdString(m_node->getImagePathB()));
    m_imagePaths[2]->setText(QString::fromStdString(m_node->getProperty("comfy_mask_path", "")));
    for (int i = 0; i < 3; ++i) {
        const auto raw = imageBindings[roles[i]];
        const auto list = raw.isArray() ? raw.toArray() : QJsonArray{raw};
        QStringList ids, names;
        for (const auto &entry : list) {
            const auto binding = entry.toObject();
            if (!binding.isEmpty()) {
                ids << binding["nodeId"].toString();
                names << binding["input"].toString("image");
            }
        }
        m_imageNodes[i]->setText(ids.join(", "));
        m_imageInputs[i]->setText(names.isEmpty() ? "image" : names.join(", "));
    }
    QStringList savedOutputs;
    for (auto path :
         QJsonDocument::fromJson(QByteArray::fromStdString(m_node->getProperty("comfy_outputs", "[]")))
             .array())
        savedOutputs << path.toString();
    if (!savedOutputs.isEmpty())
        showOutputs(savedOutputs);
    updateWorkflowSummary();

    QString outImg = QString::fromStdString(m_node->getOutputImagePath());
    if (!outImg.isEmpty() && QFile::exists(outImg)) {
        updatePreviewImage(outImg);
    }
}

void ComfyWorkflowModal::saveToNode() {
    if (!m_node)
        return;

    m_node->setProperty("comfy_server_url", m_serverUrlEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_workflow_name", m_workflowNameEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_workflow_json", m_workflowJsonEdit->toPlainText().toStdString());
    m_node->setProperty("comfy_output_nodes", m_outputNodesEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_prompt_binding_node", m_promptNodeEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_prompt_binding_input", m_promptInputEdit->text().trimmed().toStdString());
    m_node->setProperty("comfy_use_workflow_prompt",
                        m_useWorkflowPromptCheck->isChecked() ? "true" : "false");

    const auto imageBindings = imageBindingsFromFields(m_imageNodes, m_imageInputs);
    m_node->setProperty("comfy_image_bindings",
                        QJsonDocument(imageBindings).toJson(QJsonDocument::Compact).toStdString());
    if (m_node->getKind() == Canvas::NodeKind::ComfyWorkflow) {
        m_node->setContentText(m_customPromptEdit->toPlainText().toStdString());
        m_node->setImagePathA(m_imagePaths[0]->text().trimmed().toStdString());
        m_node->setImagePathB(m_imagePaths[1]->text().trimmed().toStdString());
        m_node->setProperty("comfy_mask_path", m_imagePaths[2]->text().trimmed().toStdString());
    }
    m_node->markDirty();
}

void ComfyWorkflowModal::onApplyAndClose() {
    saveToNode();
    accept();
}

void ComfyWorkflowModal::onTestConnection() {
    QUrl endpoint;
    QString validationError;
    if (!Services::ComfyWorkflow::endpoint(m_serverUrlEdit->text(), &endpoint, &validationError)) {
        m_serverStatusLabel->setText(validationError);
        return;
    }
    const auto url = endpoint.resolved(QUrl("system_stats"));

    m_serverStatusLabel->setText("Testing connection...");
    m_serverStatusLabel->setStyleSheet("color: #38bdf8; font-weight: 600;");

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(30000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);

    QNetworkReply *reply = m_network.get(request);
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
    QString filePath = QFileDialog::getOpenFileName(this, "Import ComfyUI API Workflow", Services::StoragePaths::directory(Services::StoragePaths::Category::Projects),
                                                    "JSON Files (*.json);;All Files (*)");
    if (filePath.isEmpty())
        return;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "File Error", "Could not open workflow file: " + filePath);
        return;
    }

    QByteArray bytes = file.readAll();
    QJsonObject graph;
    QString error;

    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) {
        QMessageBox::critical(this, "Invalid ComfyUI API JSON",
                              "The selected file is not a valid ComfyUI API JSON export.\n\n"
                              "Note: In ComfyUI, please enable 'Enable Dev mode Options' in settings, then "
                              "use 'Save (API Format)' to export the workflow.\n\n"
                              "Parser message: " +
                                  error);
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
    QMessageBox::information(this, "Validation Success",
                             QString("Workflow graph is valid!\nDetected %1 nodes.").arg(graph.size()));
}

void ComfyWorkflowModal::onAutoDetectOutputs() {
    QByteArray bytes = m_workflowJsonEdit->toPlainText().toUtf8();
    QJsonObject graph;
    QString error;
    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error))
        return;

    const auto outputNodeIds = Services::ComfyWorkflow::outputNodes(graph);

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
            .arg(classes.mid(0, 6).join(", ") + (classes.size() > 6 ? "..." : "")));
}

} // namespace UI
