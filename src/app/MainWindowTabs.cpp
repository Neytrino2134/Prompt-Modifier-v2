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

namespace UI {

void MainWindow::onAutosaveTick() {
    if (!m_canvasWidget) return;
    m_canvasWidget->getTextController().flushToNode(m_canvasWidget->getScene());
    QString autoDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/PromptModifier2/Autosave";
    QDir().mkpath(autoDir);
    QString autoPath = autoDir + "/session_autosave.pmpx";
    QSaveFile file(autoPath); const auto bytes=serializeWorkspace();
    if(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size()) file.commit();
}

void MainWindow::onTabSwitched(const QString& tid) {
    if (tid == m_activeTabId) return;
    if (m_canvasWidget) m_canvasWidget->finishInNodeTextEdit();
    Services::GraphExecutionEngine::instance().cancelExecution();

    // 1. Save current active tab state
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera()
        );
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
                it->second.data, m_canvasWidget->getScene(), m_canvasWidget->getCamera()
            );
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
    if (m_canvasWidget) m_canvasWidget->finishInNodeTextEdit();
    QString tid = "tab_"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString tname = QString("Canvas %1").arg(m_tabCounter++);

    // 1. Save current active tab state first
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera()
        );
    }

    // 2. Create empty state
    m_tabStates[tid] = TabState{
        tid,
        tname,
        "",
        QByteArray(),
        false
    };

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

void MainWindow::onTabClosed(const QString& tid) {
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

void MainWindow::onTabRenamed(const QString& tid, const QString& newName) {
    auto it = m_tabStates.find(tid);
    if (it != m_tabStates.end()) {
        it->second.name = newName;
        m_appHeader->showToast(QString("Renamed to %1").arg(newName), "info");
    }
}

} // namespace UI
