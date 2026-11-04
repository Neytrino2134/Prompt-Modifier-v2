#include "GenerationPanels.h"
#include "PromptLibraryPanel.h"
#include "DictationDialog.h"
#include "canvas/TextInputLayout.h"
#include <QTemporaryDir>
#include "ClipboardHub.h"
#include "GenerationOptionPanel.h"
#include "services/ModelCatalog.h"
#include <QTreeWidget>
#include <QKeySequenceEdit>
#include <QElapsedTimer>
#include <iostream>
#include "../services/ClipboardHistory.h"
#include <QListWidget>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "HeaderActionRow.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
#include "NotificationCenter.h"
#include "ConfirmDialog.h"
#include "Localization.h"
#include "ImageEditorModal.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "../canvas/ImageEditorLayout.h"
#include "../canvas/ImageOutputLayout.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "PromptLibraryDialog.h"
#include <QEventLoop>
#include <QTimer>
#include <QScrollBar>
#include <QSettings>
#include <QStyleOptionButton>
#include "rendering/NodeAppearance.h"
#include <QSlider>
#include <cmath>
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
#include <QClipboard>
#include <QMimeData>
#include <QScopeGuard>
#include "../pixflow/capture/CaptureOverlayWidget.h"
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

void MainWindow::onOpenProject() {
    const auto path = QFileDialog::getOpenFileName(
        this, UI::I18n::text("Open Project / Canvas"),
        Services::StoragePaths::directory(Services::StoragePaths::Category::Projects),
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
    const bool project = root["format"].toString() == "PromptModifier2.Project" ||
                         root["type"].toString() == "prompt-modifier-project" ||
                         (root.contains("tabs") && root["tabs"].isArray() && !root.contains("format"));
    bool ok = false;
    if (project) {
        // A project replaces everything that is open now.
        if (!UI::confirmAction(this, UI::I18n::text("Open project"),
                               UI::I18n::text("Opening a project deletes the current project without a way back. "
                                              "Every canvas that is open now will be replaced."),
                               UI::I18n::text("Continue")))
            return;
        if (root["format"].toString() == "PromptModifier2.Project")
            ok = loadWorkspace(data);
        else
            ok = loadReactProject(data);
        if (ok)
            m_projectPath = path;
    } else {
        // A canvas is added to the open project as a new tab.
        const bool reactCanvas = root["type"].toString() == "prompt-modifier-canvas" ||
                                 (!root.contains("format") && root["nodes"].isArray());
        Canvas::CanvasScene scene;
        Canvas::CanvasCamera camera;
        ok = reactCanvas ? Serialization::SceneSerializer::importReactCanvas(root, scene, camera, m_canvasWidget->size())
                         : Serialization::SceneSerializer::deserializeFromByteArray(data, scene, camera);
        if (ok) {
            const QString tid = "tab_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
            const QString name = QFileInfo(path).completeBaseName();
            m_tabStates[tid] = TabState{tid, name, path, Serialization::SceneSerializer::serializeToByteArray(scene, camera), false};
            m_appHeader->getTabsBar()->addTab(tid, name);
            onTabSwitched(tid);
        }
    }
    if (!ok)
        QMessageBox::warning(this, "Open failed", "Unsupported or damaged document.");
    else {
        onAutosaveTick();
        m_appHeader->showToast(project ? "Project loaded" : "Canvas added to the project", "success");
    }
}

// Project = every canvas of the workspace (format "PromptModifier2.Project");
// canvas = the active canvas only (format "PromptModifier2.Canvas").
void MainWindow::saveDocumentAs(bool canvas) {
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    const auto directory = Services::StoragePaths::directory(canvas ? Services::StoragePaths::Category::Canvas
                                                                    : Services::StoragePaths::Category::Projects);
    if (directory.isEmpty()) {
        QMessageBox::warning(this, "Save failed", "Cannot create project/canvas storage folders.");
        return;
    }
    const QString suggested = canvas ? QDir(directory).filePath(m_tabStates[m_activeTabId].name + ".pmcx")
                                     : (m_projectPath.isEmpty() ? QDir(directory).filePath("project.pmpx") : m_projectPath);
    QString path = QFileDialog::getSaveFileName(
        this, UI::I18n::text(canvas ? "Save Canvas As" : "Save Project As"), suggested,
        canvas ? "Native canvas (*.pmcx)" : "Native project (*.pmpx)");
    if (path.isEmpty())
        return;
    const QString suffix = canvas ? "pmcx" : "pmpx";
    if (QFileInfo(path).suffix().compare(suffix, Qt::CaseInsensitive) != 0)
        path += "." + suffix;
    const auto bytes = canvas ? Serialization::SceneSerializer::serializeToByteArray(m_canvasWidget->getScene(),
                                                                                     m_canvasWidget->getCamera())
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
    onAutosaveTick();
    Services::Notifications::fileSaved(path, canvas ? "Холст сохранён" : "Проект сохранён");
}

void MainWindow::onSaveProject() { saveDocumentAs(false); }
void MainWindow::onSaveCanvas() { saveDocumentAs(true); }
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

} // namespace App
