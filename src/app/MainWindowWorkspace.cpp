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

QByteArray MainWindow::serializeWorkspace() const {
    QJsonArray tabs;
    // The document owns tab contents; the tab bar supplies presentation order only.
    QStringList order;
    for(const auto& tab:m_appHeader->getTabsBar()->tabs())if(m_tabStates.contains(tab.id)&&!order.contains(tab.id))order<<tab.id;
    for(const auto& [id,state]:m_tabStates)if(!order.contains(id))order<<id;
    for (const auto &id : order) {
        auto it = m_tabStates.find(id);
        if (it == m_tabStates.end())
            continue;
        QByteArray data = id == m_activeTabId
                              ? Serialization::SceneSerializer::serializeToByteArray(
                                    m_canvasWidget->getScene(), m_canvasWidget->getCamera())
                              : it->second.data;
        if (data.isEmpty()) {
            Canvas::CanvasScene empty;
            Canvas::CanvasCamera camera;
            data = Serialization::SceneSerializer::serializeToByteArray(empty, camera);
        }
        tabs.append(QJsonObject{{"id", id},
                                {"name", it->second.name},
                                {"filePath", it->second.filePath},
                                {"canvas", QJsonDocument::fromJson(data).object()}});
    }
    return QJsonDocument(QJsonObject{{"format", "PromptModifier2.Project"},
                                     {"version", 1},
                                     {"activeTabId", m_activeTabId},
                                     {"tabs", tabs}})
        .toJson(QJsonDocument::Indented);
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
        states[id] = TabState{id, name, tab["filePath"].toString(), bytes, false};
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
