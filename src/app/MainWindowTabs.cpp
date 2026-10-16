#include "debug/IdleCpuProfiler.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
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
#include <QSettings>
#include <QFileInfo>
#include <algorithm>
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

void MainWindow::reloadAutosaveSettings() {
    if(qApp->arguments().contains("--image-zoom-profile")||qApp->arguments().contains("--idle-profile")) {
        m_autosaveTimer.start(60*60000);return;
    }
    QSettings settings("PromptModifier2", "PromptModifierApp");
    const int legacyMinutes = std::max(1, (settings.value("autosave_interval", 30).toInt() + 59) / 60);
    const int minutes = std::clamp(settings.value("autosave_interval_minutes", legacyMinutes).toInt(), 1, 60);
    m_autosaveTimer.start(minutes * 60000);
}

bool MainWindow::saveSession() {
    if (m_startupDecisionPending)
        return true;
    if (!m_canvasWidget || !m_sessionWritable)
        return false;
    m_canvasWidget->getTextController().flushToNode(m_canvasWidget->getScene());
    auto root = QJsonDocument::fromJson(serializeWorkspace()).object();
    root["session"] = QJsonObject{{"projectPath", m_projectPath},
                                  {"tabCounter", m_tabCounter},
                                  {"windowGeometry", QString::fromLatin1(saveGeometry().toBase64())}};
    const auto bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (!QDir().mkpath(QFileInfo(m_sessionPath).absolutePath())) {
        m_sessionError = "Cannot create autosave directory: " + QFileInfo(m_sessionPath).absolutePath();
        return false;
    }
    QSaveFile file(m_sessionPath);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        m_sessionError = file.errorString();
        return false;
    }
    m_sessionError.clear();
    return true;
}

void MainWindow::onAutosaveTick() {
    PM_CPU_SCOPE("MainWindow::onAutosaveTick");
    if (!saveSession()) {
        qWarning("Session autosave failed: %s", qPrintable(m_sessionError));
        if (m_appHeader)
            m_appHeader->showToast("Autosave failed: " + m_sessionError, "warning");
    } else if (sender() == &m_autosaveTimer) {
        m_appHeader->showToast("Автосохранение завершено", "success");
    }
}

bool MainWindow::restoreSession(bool restoreWindowGeometry) {
    QFile file(m_sessionPath);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly)) {
        m_sessionWritable = false;
        m_sessionError = "Cannot read existing session: " + file.errorString();
        return false;
    }
    const auto bytes = file.readAll();
    file.close();
    if (!loadWorkspace(bytes)) {
        // Keep the damaged snapshot before any timer can replace it with starter nodes.
        const QString backup =
            m_sessionPath + ".corrupt-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_sessionWritable = QFile::copy(m_sessionPath, backup);
        m_sessionError = m_sessionWritable ? "Damaged session preserved at " + backup
                                           : "Cannot preserve damaged session; autosave blocked.";
        qWarning("%s", qPrintable(m_sessionError));
        m_appHeader->showToast(m_sessionError, "warning");
        return false;
    }
    const auto session = QJsonDocument::fromJson(bytes).object()["session"].toObject();
    m_projectPath = session["projectPath"].toString();
    m_tabCounter = std::max(int(m_tabStates.size()) + 1, session["tabCounter"].toInt(2));
    const auto geometry = QByteArray::fromBase64(session["windowGeometry"].toString().toLatin1());
    if (restoreWindowGeometry && !geometry.isEmpty())
        restoreGeometry(geometry);
    m_appHeader->showToast("Previous workspace restored", "success");
    return true;
}

bool MainWindow::hasPreviousSession() const {
    const QFileInfo session(m_sessionPath);
    return session.exists() && session.isFile() && session.size() > 0;
}

bool MainWindow::resumePreviousSession() {
    m_startupDecisionPending = false;
    // The welcome screen already owns the user's chosen window size/state.
    return restoreSession(false);
}

void MainWindow::startNewWorkspace() {
    m_startupDecisionPending = false;
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    Services::GraphExecutionEngine::instance().cancelExecution();
    m_projectPath.clear();
    m_activeTabId = "tab_main";
    m_tabCounter = 2;
    m_tabStates.clear();
    m_canvasWidget->setDocumentId(m_activeTabId);
    m_canvasWidget->getScene().clear();
    m_canvasWidget->getCommandHistory().clear();
    m_canvasWidget->getCamera().setPosition(0, 0);
    m_canvasWidget->getCamera().setZoom(1);
    m_tabStates[m_activeTabId] = TabState{
        m_activeTabId, "Default Canvas", "",
        Serialization::SceneSerializer::serializeToByteArray(m_canvasWidget->getScene(),
                                                              m_canvasWidget->getCamera()),
        false};
    if (m_appHeader && m_appHeader->getTabsBar())
        m_appHeader->getTabsBar()->setTabs({{m_activeTabId, "Default Canvas", false}}, m_activeTabId);
    m_canvasWidget->update();
    updateStatusInfo();
    if (m_appHeader)
        m_appHeader->showToast("New workspace ready", "success");
}

void MainWindow::onTabSwitched(const QString &tid) {
    if (tid == m_activeTabId)
        return;
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    Services::GraphExecutionEngine::instance().cancelExecution();

    // 1. Save current active tab state
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    }

    // 2. Switch to target tab
    m_activeTabId = tid;
    m_canvasWidget->setDocumentId(tid);
    if (m_appHeader && m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->setActiveTab(tid);
    }

    auto it = m_tabStates.find(tid);
    if (it != m_tabStates.end()) {
        if (!it->second.data.isEmpty()) {
            Serialization::SceneSerializer::deserializeFromByteArray(
                it->second.data, m_canvasWidget->getScene(), m_canvasWidget->getCamera());
        } else {
            m_canvasWidget->getScene().clear();
        }
        m_canvasWidget->getCommandHistory().clear();
        restoreActiveGenerationState();
        updateStatusInfo();
        m_appHeader->showToast(QString("Switched to %1").arg(it->second.name), "info");
    }
}

void MainWindow::onTabAdded() {
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    QString tid = "tab_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString tname = QString("Canvas %1").arg(m_tabCounter++);

    // 1. Save current active tab state first
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    }

    // 2. Create empty state
    m_tabStates[tid] = TabState{tid, tname, "", QByteArray(), false};

    if (m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->addTab(tid, tname);
    }

    m_activeTabId = tid;
    m_canvasWidget->setDocumentId(tid);
    m_canvasWidget->getScene().clear();
    m_canvasWidget->getCommandHistory().clear();
    updateStatusInfo();
    m_appHeader->showToast(QString("Created %1").arg(tname), "success");
}

void MainWindow::onTabClosed(const QString &tid) {
    if (m_tabStates.size() <= 1) {
        m_appHeader->showToast("Cannot close the only canvas tab", "warning");
        return;
    }

    m_tabStates.erase(tid);
    if (m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->removeTab(tid);
    }

    if (m_activeTabId == tid) {
        QString firstId = m_tabStates.begin()->first;
        onTabSwitched(firstId);
        if (m_appHeader->getTabsBar()) {
            m_appHeader->getTabsBar()->setActiveTab(firstId);
        }
    }
    m_appHeader->showToast("Closed tab", "info");
}

void MainWindow::onTabRenamed(const QString &tid, const QString &newName) {
    auto it = m_tabStates.find(tid);
    if (it != m_tabStates.end()) {
        it->second.name = newName;
        m_appHeader->showToast(QString("Renamed to %1").arg(newName), "info");
    }
}

} // namespace App
