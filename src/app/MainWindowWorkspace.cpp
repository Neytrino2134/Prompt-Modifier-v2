#include "MainWindow.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "TaskQueueModal.h"
#include "StatisticsModal.h"
#include "WelcomeScreenDialog.h"
#include "ImageViewerModal.h"
#include "HelpModal.h"
#include "../commands/EntityCommands.h"
#include "../services/GraphExecutionEngine.h"
#include "../services/ImageRecipeRestore.h"
#include "../services/BatchImageService.h"
#include "../serialization/SceneSerializer.h"
#include "../canvas/NodeFactory.h"

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QStyleFactory>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <QKeyEvent>
#include <QGraphicsDropShadowEffect>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace App {

void MainWindow::applyImageResult(const QString &document, quint64 id, int frame, const QString &path,
                                  const QString &token) {
    if (frame < 0 || frame > 1024 || path.isEmpty())
        return;
    if (!m_tabStates.contains(document))
        return;
    if (document == m_activeTabId) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(id));
        if (!node || node->getProperty("generation_token", "") != token.toStdString())
            return;
        auto outputs = node->getEditorOutputImages();
        if (frame >= int(outputs.size()))
            outputs.resize(frame + 1);
        outputs[frame] = path.toStdString();
        node->setEditorOutputImages(outputs);
        node->setOutputImagePath(path.toStdString());
        if (node->getKind() == Canvas::NodeKind::ImageOutput)
            node->setImagePathA(path.toStdString());
        node->markDirty();
        m_canvasWidget->update();
        return;
    }
    auto &state = m_tabStates[document];
    auto root = QJsonDocument::fromJson(state.data).object();
    auto entities = root["entities"].toArray();
    for (int i = 0; i < entities.size(); ++i) {
        auto entity = entities[i].toObject();
        if (quint64(entity["id"].toInteger()) != id)
            continue;
        auto props = entity["properties"].toObject();
        if (props["generation_token"].toString() != token)
            return;
        auto outputs = entity["editorOutputImages"].toArray();
        while (outputs.size() <= frame)
            outputs.append("");
        outputs[frame] = path;
        entity["editorOutputImages"] = outputs;
        entity["outputImagePath"] = path;
        if (entity["kind"].toInt() == int(Canvas::NodeKind::ImageOutput))
            entity["imagePathA"] = path;
        entities[i] = entity;
        root["entities"] = entities;
        state.data = QJsonDocument(root).toJson(QJsonDocument::Compact);
        state.isModified = true;
        return;
    }
}

QByteArray MainWindow::serializeWorkspace() const {
    QJsonArray tabs;
    for (const auto &tab : m_appHeader->getTabsBar()->tabs()) {
        auto it = m_tabStates.find(tab.id);
        if (it == m_tabStates.end())
            continue;
        QByteArray data = tab.id == m_activeTabId
                              ? Serialization::SceneSerializer::serializeToByteArray(
                                    m_canvasWidget->getScene(), m_canvasWidget->getCamera())
                              : it->second.data;
        if (data.isEmpty()) {
            Canvas::CanvasScene empty;
            Canvas::CanvasCamera camera;
            data = Serialization::SceneSerializer::serializeToByteArray(empty, camera);
        }
        tabs.append(QJsonObject{
            {"id", tab.id}, {"name", it->second.name}, {"canvas", QJsonDocument::fromJson(data).object()}});
    }
    return QJsonDocument(QJsonObject{{"format", "PromptModifier2.Project"},
                                     {"version", 1},
                                     {"activeTabId", m_activeTabId},
                                     {"tabs", tabs}})
        .toJson(QJsonDocument::Indented);
}

void MainWindow::restoreBatchResults() {
    for (const auto &job : Services::BatchImageService::instance().jobs())
        for (const auto &item : job.items)
            if (!item.output.isEmpty())
                applyImageResult(job.document, job.nodeId, item.frame, item.output, job.originToken);
}

void MainWindow::restoreActiveGenerationState() {
    for (const auto &[id, entity] : m_canvasWidget->getScene().getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node)
            continue;
        const auto owner = m_activeTabId + ":" + QString::number(id);
        QStringList tasks;
        for (const auto &task : Services::GenerationQueue::instance().tasks())
            if (task.owner == owner) {
                if (!Services::GenerationQueue::terminal(task.state))
                    tasks << task.id;
                if (node->getKind() == Canvas::NodeKind::ImageEditor &&
                    task.generationToken ==
                        QString::fromStdString(node->getProperty("generation_token", "")) &&
                    task.frame >= 0 && task.frame < 64) {
                    const auto state = task.state == Services::TaskState::Completed
                                           ? QString("done")
                                           : Services::GenerationQueue::stateName(task.state).toLower();
                    node->setProperty("frame_status_" + std::to_string(task.frame), state.toStdString());
                    node->setProperty("frame_error_" + std::to_string(task.frame), task.error.toStdString());
                }
            }
        QString batch;
        for (const auto &job : Services::BatchImageService::instance().jobs())
            if (job.document == m_activeTabId && job.nodeId == id) {
                if (!Services::BatchImageService::terminal(job.state))
                    batch = job.id;
                if (job.originToken == QString::fromStdString(node->getProperty("generation_token", "")))
                    for (const auto &item : job.items) {
                        const bool terminal = Services::BatchImageService::terminal(job.state);
                        const std::string state =
                            !item.output.isEmpty()
                                ? "done"
                                : (!terminal ? "queued"
                                             : (job.state.contains("CANCEL") ? "cancelled" : "failed"));
                        node->setProperty("frame_status_" + std::to_string(item.frame), state);
                        node->setProperty("frame_error_" + std::to_string(item.frame),
                                          item.error.toStdString());
                    }
            }
        node->setProperty("active_task_ids", tasks.join(';').toStdString());
        node->setProperty("active_batch_id", batch.toStdString());
        node->setGenerating(!tasks.isEmpty() || !batch.isEmpty());
    }
}

bool MainWindow::verifyNativeWorkspace(QString *error) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!m_canvasWidget->rendererReady())
        return fail("Direct3D 11 initialization failed.");
    const QString original = m_activeTabId;
    auto node = Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(), 20, 30);
    node->setEditorOutputImages({"fixture-frame.png"});
    m_canvasWidget->getScene().addEntity(node);
    onTabAdded();
    onTabAdded();
    const auto bytes = serializeWorkspace();
    if (QJsonDocument::fromJson(bytes).object()["tabs"].toArray().size() != 3)
        return fail("Workspace dropped tabs.");
    if (!loadWorkspace(bytes) || m_tabStates.size() != 3)
        return fail("Workspace reload failed.");
    onTabSwitched(original);
    auto restored =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(node->getId()));
    if (!restored || restored->getEditorOutputImages().size() != 1)
        return fail("Editor frame lost in project reload.");
    const auto before = serializeWorkspace();
    if (loadWorkspace("{\"format\":\"PromptModifier2.Project\",\"version\":1,\"tabs\":[{}]}"))
        return fail("Invalid project accepted.");
    if (before != serializeWorkspace())
        return fail("Invalid project modified live workspace.");
    UI::TaskQueueModal queue(this);
    queue.refreshTasks();
    UI::HistoryModal history(this);
    UI::ImageEditorSettingsDialog editorSettings(restored, this);
    const auto previewRoot = QCoreApplication::applicationDirPath();
    QImage fixture(128, 96, QImage::Format_RGB32);
    fixture.fill(QColor(28, 120, 160));
    const auto fixturePath = previewRoot + "/editor-preview-fixture.png";
    if (!fixture.save(fixturePath))
        return fail("Preview fixture write failed.");
    restored->setEditorInputImages(std::vector<std::string>(25, fixturePath.toStdString()));
    restored->setEditorInputImagesB({fixturePath.toStdString()});
    restored->setSequenceMode(true);
    restored->setSequenceFrameCount(64);
    restored->setEditorRangeEnd(64);
    restored->setEditorOutputImages(std::vector<std::string>(64, fixturePath.toStdString()));
    Canvas::EditorCanvasPaging::turn(*restored, false, 1);
    Canvas::EditorCanvasPaging::turn(*restored, true, 1);
    Rendering::NodeUiRenderer preview;
    if (!preview.renderNodeImage(*restored).save(previewRoot + "/editor-canvas-page2.png"))
        return fail("Editor canvas rendering failed.");
    restored->setProperty("editor_source_bank", "B");
    if (!preview.renderNodeImage(*restored).save(previewRoot + "/editor-canvas-source-b.png"))
        return fail("Editor B rendering failed.");
    if (!m_trayManager)
        return fail("TrayManager not initialized.");
    QIcon iconCheck(":/icons/icon.png");
    if (iconCheck.isNull())
        return fail("Application icon resource :/icons/icon.png missing.");
    QIcon trayCheck(":/icons/tray-icon.png");
    if (trayCheck.isNull())
        return fail("Tray icon resource :/icons/tray-icon.png missing.");
    return true;
}

bool MainWindow::loadWorkspace(const QByteArray &data) {
    const auto root = QJsonDocument::fromJson(data).object();
    if (root["format"].toString() != "PromptModifier2.Project" || root["version"].toInt() != 1 ||
        !root["tabs"].isArray())
        return false;
    const auto tabs = root["tabs"].toArray();
    if (tabs.isEmpty() || tabs.size() > 500)
        return false;
    std::unordered_map<QString, TabState> states;
    std::vector<UI::ProjectTab> ui;
    for (const auto &value : tabs) {
        const auto tab = value.toObject();
        const auto id = tab["id"].toString();
        const auto name = tab["name"].toString();
        if (id.isEmpty() || states.contains(id) || !tab["canvas"].isObject())
            return false;
        const auto bytes = QJsonDocument(tab["canvas"].toObject()).toJson(QJsonDocument::Compact);
        Canvas::CanvasScene validation;
        Canvas::CanvasCamera camera;
        if (!Serialization::SceneSerializer::deserializeFromByteArray(bytes, validation, camera))
            return false;
        states[id] = TabState{id, name, {}, bytes, false};
        ui.push_back({id, name, false});
    }
    QString active = root["activeTabId"].toString();
    if (!states.contains(active))
        active = ui.front().id;
    Services::GraphExecutionEngine::instance().cancelExecution();
    m_tabStates = std::move(states);
    m_activeTabId = active;
    m_canvasWidget->setDocumentId(active);
    m_appHeader->getTabsBar()->setTabs(ui, active);
    Serialization::SceneSerializer::deserializeFromByteArray(
        m_tabStates[active].data, m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    m_canvasWidget->getCommandHistory().clear();
    restoreBatchResults();
    restoreActiveGenerationState();
    m_canvasWidget->update();
    updateStatusInfo();
    return true;
}

bool MainWindow::loadReactProject(const QByteArray &data) {
    const auto root = QJsonDocument::fromJson(data).object();
    if (!root.contains("tabs") || !root["tabs"].isArray())
        return false;
    const auto tabs = root["tabs"].toArray();
    if (tabs.isEmpty() || tabs.size() > 500)
        return false;

    std::unordered_map<QString, TabState> states;
    std::vector<UI::ProjectTab> ui;
    for (const auto &value : tabs) {
        const auto tab = value.toObject();
        const auto id = tab["id"].toString();
        const auto name = tab["name"].toString();
        if (id.isEmpty() || states.contains(id))
            return false;

        QJsonObject stateObj = tab["state"].toObject();
        Canvas::CanvasScene tabScene;
        Canvas::CanvasCamera tabCamera;
        if (!Serialization::SceneSerializer::importReactCanvas(stateObj, tabScene, tabCamera,
                                                               m_canvasWidget->size()))
            return false;

        const auto bytes = Serialization::SceneSerializer::serializeToByteArray(tabScene, tabCamera);
        states[id] = TabState{id, name, {}, bytes, false};
        ui.push_back({id, name, false});
    }

    QString active = root["activeTabId"].toString();
    if (!states.contains(active))
        active = ui.front().id;

    Services::GraphExecutionEngine::instance().cancelExecution();
    m_tabStates = std::move(states);
    m_activeTabId = active;
    m_canvasWidget->setDocumentId(active);
    m_appHeader->getTabsBar()->setTabs(ui, active);
    Serialization::SceneSerializer::deserializeFromByteArray(
        m_tabStates[active].data, m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    m_canvasWidget->getCommandHistory().clear();
    restoreBatchResults();
    restoreActiveGenerationState();
    m_canvasWidget->update();
    updateStatusInfo();
    return true;
}

void MainWindow::onOpenProject() {
    const auto path = QFileDialog::getOpenFileName(
        this, "Open Project / Canvas", {},
        "Supported files (*.pmpx *.pmcx *.pmp *.pmc *.pmproj *.json);;Native project (*.pmpx);;Native canvas "
        "(*.pmcx);;React project (*.pmp);;React canvas (*.pmc);;All files (*.*)");
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Open failed", file.errorString());
        return;
    }
    const auto data = file.readAll();
    const auto root = QJsonDocument::fromJson(data).object();
    bool ok = false;
    if (root["format"].toString() == "PromptModifier2.Project") {
        ok = loadWorkspace(data);
        if (ok)
            m_projectPath = path;
    } else if (root["type"].toString() == "prompt-modifier-project" ||
               (root.contains("tabs") && root["tabs"].isArray() && !root.contains("format"))) {
        ok = loadReactProject(data);
        if (ok)
            m_projectPath = path;
    } else {
        const bool reactCanvas = root["type"].toString() == "prompt-modifier-canvas" ||
                                 (!root.contains("format") && root["nodes"].isArray());
        ok = reactCanvas
                 ? Serialization::SceneSerializer::importReactCanvas(
                       root, m_canvasWidget->getScene(), m_canvasWidget->getCamera(), m_canvasWidget->size())
                 : Serialization::SceneSerializer::deserializeFromByteArray(data, m_canvasWidget->getScene(),
                                                                            m_canvasWidget->getCamera());
        if (ok) {
            Services::GraphExecutionEngine::instance().cancelExecution();
            m_canvasWidget->getCommandHistory().clear();
            auto &state = m_tabStates[m_activeTabId];
            state.filePath = path;
            state.name = QFileInfo(path).completeBaseName();
            m_appHeader->getTabsBar()->renameTab(m_activeTabId, state.name);
            m_canvasWidget->update();
            updateStatusInfo();
        }
    }
    if (!ok)
        QMessageBox::warning(this, "Open failed", "Unsupported or damaged document.");
    else
        m_appHeader->showToast("Document loaded", "success");
}

void MainWindow::onSaveProject() {
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    QString selected;
    auto path = QFileDialog::getSaveFileName(this, "Save Project / Canvas",
                                             m_projectPath.isEmpty() ? "project.pmpx" : m_projectPath,
                                             "Native project (*.pmpx);;Native canvas (*.pmcx)", &selected);
    if (path.isEmpty())
        return;
    const bool canvas =
        selected.contains("pmcx") || QFileInfo(path).suffix().compare("pmcx", Qt::CaseInsensitive) == 0;
    if (QFileInfo(path).suffix().isEmpty())
        path += canvas ? ".pmcx" : ".pmpx";
    const auto bytes = canvas ? Serialization::SceneSerializer::serializeToByteArray(
                                    m_canvasWidget->getScene(), m_canvasWidget->getCamera())
                              : serializeWorkspace();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, "Save failed", file.errorString());
        return;
    }
    if (canvas)
        m_tabStates[m_activeTabId].filePath = path;
    else
        m_projectPath = path;
    m_appHeader->showToast(canvas ? "Canvas saved (.pmcx)" : "All tabs saved (.pmpx)", "success");
}

} // namespace App
