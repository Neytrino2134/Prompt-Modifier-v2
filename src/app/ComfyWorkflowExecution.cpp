#include "ComfyWorkflowModalSupport.h"

namespace UI {

void ComfyWorkflowModal::setRunningState(bool running) {
    m_runBtn->setEnabled(!running);
    m_stopBtn->setEnabled(running);
    m_importBtn->setEnabled(!running);

    if (running) {
        m_statusBadgeLabel->setText("Running...");
        m_statusBadgeLabel->setStyleSheet("background-color: #0369a1; color: #ffffff; padding: 4px 10px; "
                                          "border-radius: 4px; font-weight: bold;");
    } else {
        m_statusBadgeLabel->setText("Ready");
        m_statusBadgeLabel->setStyleSheet("background-color: #1e293b; color: #38bdf8; padding: 4px 10px; "
                                          "border-radius: 4px; font-weight: bold;");
    }
}

void ComfyWorkflowModal::syncTaskState() {
    const auto &tasks = Services::GenerationQueue::instance().tasks();
    for (const auto &task : tasks) {
        if (m_activeTaskId.isEmpty()) {
            if (task.owner != m_owner || Services::GenerationQueue::terminal(task.state))
                continue;
            m_activeTaskId = task.id;
        }
        if (task.id != m_activeTaskId)
            continue;
        const bool terminal = Services::GenerationQueue::terminal(task.state);
        setRunningState(!terminal);
        m_statusBadgeLabel->setText(Services::GenerationQueue::stateName(task.state));
        m_stopBtn->setEnabled(!terminal && task.state != Services::TaskState::Cancelling);
        if (terminal) {
            m_activeTaskId.clear();
            if (task.state == Services::TaskState::Completed)
                showOutputs(task.outputs.isEmpty() ? QStringList{task.output} : task.outputs);
            if (!task.error.isEmpty()) {
                m_errorLabel->setText(task.error);
                m_errorLabel->show();
            }
        }
        return;
    }
}

void ComfyWorkflowModal::onRunWorkflow() {
    if (m_node && m_node->getKind() != Canvas::NodeKind::ComfyWorkflow)
        return;
    syncTaskState();
    if (!m_activeTaskId.isEmpty())
        return;
    QByteArray bytes = m_workflowJsonEdit->toPlainText().toUtf8();
    QJsonObject graph;
    QString error;

    if (!Services::ComfyWorkflow::parseApi(bytes, &graph, &error)) {
        m_errorLabel->setText("Cannot run: " + error);
        m_errorLabel->show();
        return;
    }

    QStringList outNodes =
        m_outputNodesEdit->text().split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
    Services::ImageRequest request;
    request.prompt = m_customPromptEdit->toPlainText();
    request.nodeTitle = m_node ? QString::fromStdString(m_node->getTitle()) : "ComfyUI Workflow";
    request.owner = m_owner;
    request.generationToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const Services::ComfyBinding binding{m_promptNodeEdit->text().trimmed(),
                                         m_promptInputEdit->text().trimmed()};
    if (!Services::ComfyWorkflow::prepare(&request, graph, outNodes, m_serverUrlEdit->text(),
                                          m_useWorkflowPromptCheck->isChecked(), binding, &error)) {
        m_errorLabel->setText(error);
        m_errorLabel->show();
        return;
    }
    const auto imageBindings = imageBindingsFromFields(m_imageNodes, m_imageInputs);
    for (int i = 0; i < 3; ++i) {
        const auto path = m_imagePaths[i]->text().trimmed();
        if (!path.isEmpty()) {
            if (i == 2)
                request.maskPath = path;
            else {
                request.imageRoles[i == 0 ? "a" : "b"] = {path};
                request.images << path;
            }
        }
    }
    request.providerOptions["imageBindings"] = imageBindings;
    if (m_node) {
        m_node->setProperty("generation_token", request.generationToken.toStdString());
        m_node->setProperty("comfy_status", "running");
        m_node->setProperty("comfy_error", "");
    }
    m_errorLabel->hide();
    setRunningState(true);
    const auto weak = std::weak_ptr<Canvas::NodeEntity>(m_node);
    const auto token = request.generationToken;
    QPointer<ComfyWorkflowModal> guard(this);
    m_activeTaskId = Services::ImageExecutionService::instance().submitResult(
        request, [guard, weak, token](bool ok, const Services::ImageResult &result, const QString &err) {
            const auto savedPath = result.primary();
            auto origin = weak.lock();
            if (origin && QString::fromStdString(origin->getProperty("generation_token", "")) == token) {
                origin->setProperty("comfy_status", ok                   ? "done"
                                                    : err == "Cancelled" ? "cancelled"
                                                                         : "failed");
                origin->setProperty("comfy_error", err.toStdString());
                if (ok) {
                    origin->setOutputImagePath(savedPath.toStdString());
                    for (const auto &path : result.paths)
                        origin->addHistoryOutput(path.toStdString());
                    origin->setProperty("comfy_outputs",
                                        QJsonDocument(QJsonArray::fromStringList(result.paths))
                                            .toJson(QJsonDocument::Compact)
                                            .toStdString());
                    origin->setProperty(
                        "comfy_artifacts",
                        QJsonDocument(result.artifacts).toJson(QJsonDocument::Compact).toStdString());
                }
            }
            if (!guard)
                return;
            guard->m_activeTaskId.clear();
            guard->setRunningState(false);
            if (ok) {
                guard->m_statusBadgeLabel->setText("Completed");
                guard->m_statusBadgeLabel->setStyleSheet(
                    "background-color: #065f46; color: #34d399; padding: 4px 10px; border-radius: 4px; "
                    "font-weight: bold;");
                guard->showOutputs(result.paths);
            } else {
                guard->m_statusBadgeLabel->setText(err == "Cancelled" ? "Cancelled" : "Failed");
                guard->m_statusBadgeLabel->setStyleSheet(
                    "background-color: #7f1d1d; color: #f87171; padding: 4px 10px; border-radius: 4px; "
                    "font-weight: bold;");
                guard->m_errorLabel->setText(err);
                guard->m_errorLabel->show();
            }
        });
}

void ComfyWorkflowModal::onStopWorkflow() {
    if (m_activeTaskId.isEmpty())
        return;
    const auto task = m_activeTaskId;
    if (!Services::GenerationQueue::instance().cancel(task))
        return;
    // Queued cancellation can complete synchronously. Do not overwrite its terminal badge.
    if (m_activeTaskId.isEmpty())
        return;
    setRunningState(true);
    m_stopBtn->setEnabled(false);
    if (m_node)
        m_node->setProperty("comfy_status", "cancelling");
    m_statusBadgeLabel->setText("Stopping...");
    m_statusBadgeLabel->setStyleSheet("background-color: #7f1d1d; color: #f87171; padding: 4px 10px; "
                                      "border-radius: 4px; font-weight: bold;");
}

} // namespace UI
