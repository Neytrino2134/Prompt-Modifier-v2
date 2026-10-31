#include "debug/IdleCpuProfiler.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "DialogChrome.h"
#include "Localization.h"
#include <QDialogButtonBox>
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
    if (m_appHeader)
        m_appHeader->markSaved();
    return true;
}

void MainWindow::onAutosaveTick() {
    PM_CPU_SCOPE("MainWindow::onAutosaveTick");
    if (!saveSession()) {
        qWarning("Session autosave failed: %s", qPrintable(m_sessionError));
        if (m_appHeader)
            m_appHeader->showToast("Autosave failed: " + m_sessionError, "warning",true);
    } else if (sender() == &m_autosaveTimer) {
        m_appHeader->showToast("Автосохранение завершено", "success",true);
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
    const QString targetId=tid;
    if (targetId == m_activeTabId || !m_tabStates.contains(targetId))
        return;
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    Services::GraphExecutionEngine::instance().cancelExecution();

    // 1. Save current active tab state
    if (m_tabStates.find(m_activeTabId) != m_tabStates.end()) {
        m_tabStates[m_activeTabId].data = Serialization::SceneSerializer::serializeToByteArray(
            m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    }

    auto& target=m_tabStates.at(targetId);
    if(target.data.isEmpty()) {
        Canvas::CanvasScene empty;Canvas::CanvasCamera camera;
        target.data=Serialization::SceneSerializer::serializeToByteArray(empty,camera);
    }
    // Commit the active identity only after the destination canvas was restored.
    if(!Serialization::SceneSerializer::deserializeFromByteArray(target.data,m_canvasWidget->getScene(),m_canvasWidget->getCamera())) {
        if(auto current=m_tabStates.find(m_activeTabId);current!=m_tabStates.end())
            Serialization::SceneSerializer::deserializeFromByteArray(current->second.data,m_canvasWidget->getScene(),m_canvasWidget->getCamera());
        m_appHeader->getTabsBar()->setActiveTab(m_activeTabId);
        m_appHeader->showToast("Cannot restore canvas tab; current canvas preserved", "warning");
        return;
    }
    m_activeTabId = targetId;
    m_canvasWidget->setDocumentId(targetId);
    if (m_appHeader && m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->setActiveTab(targetId);
    }
        m_canvasWidget->getCommandHistory().clear();
        restoreActiveGenerationState();
        m_canvasWidget->update();
        updateStatusInfo();
        m_appHeader->showToast(QString("Switched to %1").arg(target.name), "info");
}

void MainWindow::onTabAdded() {
    QString tid = "tab_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString tname;
    for (int n = 1;; ++n) {
        tname = QString("Canvas %1").arg(n, 2, 10, QChar('0'));
        const bool used = std::any_of(m_tabStates.begin(), m_tabStates.end(),
                                      [&](const auto &entry) { return entry.second.name == tname; });
        if (!used)
            break;
    }

    Canvas::CanvasScene empty;Canvas::CanvasCamera camera;
    m_tabStates[tid] = TabState{tid, tname, "", Serialization::SceneSerializer::serializeToByteArray(empty,camera), false};

    if (m_appHeader->getTabsBar()) {
        m_appHeader->getTabsBar()->addTab(tid, tname);
    }

    onTabSwitched(tid);
    m_appHeader->showToast(QString("Created %1").arg(tname), "success");
}

void MainWindow::onTabClosed(const QString &tid) {
    // The signal can reference a TabItemWidget member. Never retain that reference
    // across removal/rebuilding of the tab buttons.
    const QString closingId=tid;
    if(!m_tabStates.contains(closingId))return;
    if (m_tabStates.size() <= 1) {
        m_appHeader->showToast("Cannot close the only canvas tab", "warning");
        return;
    }
    if(!(QApplication::keyboardModifiers()&Qt::ShiftModifier)) {
        QDialog dialog(this);
        dialog.setWindowTitle(UI::I18n::text("Close canvas tab"));
        dialog.setMinimumWidth(440);
        auto* root=new QVBoxLayout(&dialog);root->setContentsMargins(0,0,0,0);
        auto* body=new QWidget(&dialog);auto* content=new QVBoxLayout(body);
        content->setContentsMargins(18,16,18,16);content->setSpacing(14);
        auto* message=new QLabel(UI::I18n::text("Close canvas \"%1\"? Its contents will be removed from the current workspace.").arg(m_tabStates.at(closingId).name),body);
        message->setTextFormat(Qt::PlainText);message->setWordWrap(true);content->addWidget(message);
        auto* buttons=new QDialogButtonBox(body);
        auto* close=buttons->addButton(UI::I18n::text("Close tab"),QDialogButtonBox::AcceptRole);
        auto* cancel=buttons->addButton(UI::I18n::text("Cancel"),QDialogButtonBox::RejectRole);
        UI::Design::role(close,"danger");close->setAutoDefault(false);cancel->setDefault(true);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        content->addWidget(buttons);root->addWidget(body);
        UI::installDialogChrome(&dialog,root);UI::Design::applyDialog(&dialog);
        // applyDialog styles "Cancel" as danger (red); here it is the safe choice: light blue hover.
        UI::Design::role(cancel,"");
        cancel->setStyleSheet(UI::Design::buttons()+"QPushButton:hover {background:#0284c7;color:white;}");
        // polishActions() grows the buttons after layout; resize so they are not clipped at the bottom.
        // A word-wrapped label makes the height depend on width, which a top-level
        // window ignores until it is next resized: size it from the final width.
        const auto fitHeight=[&dialog,root]{
            dialog.adjustSize();
            const int height=std::max(dialog.height(),root->totalHeightForWidth(dialog.width()));
            dialog.setMinimumHeight(height);dialog.resize(dialog.width(),height);
        };
        fitHeight();QTimer::singleShot(0,&dialog,fitHeight);cancel->setFocus();
        if(dialog.exec()!=QDialog::Accepted)return;
        if(!m_tabStates.contains(closingId)||m_tabStates.size()<=1)return;
    }

    if (m_activeTabId == closingId) {
        QString replacement;
        const auto& tabs=m_appHeader->getTabsBar()->tabs();
        for(size_t i=0;i<tabs.size();++i)if(tabs[i].id==closingId) {
            if(i>0)replacement=tabs[i-1].id;
            else if(i+1<tabs.size())replacement=tabs[i+1].id;
            break;
        }
        if(replacement.isEmpty()||!m_tabStates.contains(replacement))
            for(const auto& [id,state]:m_tabStates)if(id!=closingId){replacement=id;break;}
        onTabSwitched(replacement);
        if(m_activeTabId!=replacement)return;
    }
    m_tabStates.erase(closingId);
    if (m_appHeader->getTabsBar())m_appHeader->getTabsBar()->removeTab(closingId);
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
