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
#include "StartupSplash.h"
#include "StartupWelcomeScreen.h"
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

bool MainWindow::verifyNativeDesign(QString *error, UI::SettingsDialog &preferences,
                                    UI::CatalogModal &catalog, UI::PromptLibraryDialog &library,
                                    const std::shared_ptr<Canvas::NodeEntity> &restored) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    auto settleFrames = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    UI::TaskQueueModal queue(this);
    queue.refreshTasks();
    UI::HistoryModal history(this);
    UI::ImageEditorSettingsDialog editorSettings(restored, this);
    UI::HelpModal help(this);
    const auto captureDirectory = qEnvironmentVariable("PM_UI_CAPTURE");
    if (!captureDirectory.isEmpty() && !QDir().mkpath(captureDirectory))
        return fail("Cannot create UI review directory.");
    if (UI::StartupSplash::progressForElapsed(120, false) != 9 ||
        UI::StartupSplash::progressForElapsed(250, false) != 9 ||
        UI::StartupSplash::progressForElapsed(2100, true) == 100 ||
        UI::StartupSplash::progressForElapsed(UI::StartupSplash::minimumDurationMs, true) != 100 ||
        UI::StartupSplash::phaseForProgress(42).isEmpty())
        return fail("Startup splash lost its stepped progress or minimum display duration.");
    qreal previousProgress = 0;
    for (int ms = 0; ms <= UI::StartupSplash::minimumDurationMs; ++ms) {
        const auto progress = UI::StartupSplash::progressForElapsed(ms, false);
        if (progress < previousProgress || (ms && progress - previousProgress > 0.3))
            return fail("Startup progress jumps instead of sliding smoothly between pauses.");
        previousProgress = progress;
    }
    preferences.openApiPage();
    auto *settingsTabs = preferences.findChild<QTabWidget *>();
    if (!settingsTabs || settingsTabs->currentIndex() != 0)
        return fail("Welcome API Settings cannot select the shared settings API page.");
    if (!captureDirectory.isEmpty()) {
        UI::StartupSplash startupSplash;
        startupSplash.show();
        settleFrames(720);
        if (!startupSplash.grab().save(captureDirectory + "/startup-splash.png"))
            return fail("Startup splash capture failed.");
        startupSplash.hide();
    }
    UI::StartupWelcomeScreen startupWelcome(true, this);
    startupWelcome.resize(1000, 700);
    startupWelcome.show();
    settleFrames(80);
    if (startupWelcome.isWindow() || startupWelcome.parentWidget() != this)
        return fail("Startup welcome must be a child overlay of the running canvas window.");
    auto *welcomeLogo = startupWelcome.findChild<QLabel *>("welcomeLogo");
    if (!welcomeLogo || welcomeLogo->pixmap().isNull())
        return fail("Startup welcome is missing the actual Prompt Modifier icon.");
    auto *resumeWorkspace = startupWelcome.findChild<QPushButton *>("welcomeResume");
    auto *startNewWorkspace = startupWelcome.findChild<QPushButton *>("welcomeStartNew");
    auto *apiSettings = startupWelcome.findChild<QPushButton *>("welcomeApiSettings");
    if (!resumeWorkspace || !resumeWorkspace->isEnabled() || !startNewWorkspace || !apiSettings ||
        resumeWorkspace->cursor().shape() != Qt::PointingHandCursor ||
        startNewWorkspace->cursor().shape() != Qt::PointingHandCursor)
        return fail("Startup welcome actions are missing or expose the wrong cursor/state.");
    QMouseEvent hoverNode(QEvent::MouseMove, QPointF(80, 145), QPointF(80, 145), Qt::NoButton,
                          Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&startupWelcome, &hoverNode);
    if (startupWelcome.hoveredNode() < 0 || startupWelcome.property("hoveredBackgroundNode").toInt() < 0)
        return fail("Startup welcome background nodes do not react to pointer hover.");
    const auto backgroundNodes = startupWelcome.backgroundNodes();
    const QPoint untouchedBackground(startupWelcome.width() / 2, startupWelcome.height() - 12);
    const auto backgroundColor = startupWelcome.grab().toImage().pixelColor(untouchedBackground);
    for (int i = 0; i < backgroundNodes.size(); ++i) {
        const auto point = backgroundNodes[i].intersected(startupWelcome.rect()).center();
        auto *hit = startupWelcome.childAt(point.toPoint());
        if (hit)
            return fail("Startup welcome decoration intercepts background node pointer events.");
        QMouseEvent move(QEvent::MouseMove, point, point, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&startupWelcome, &move);
        if (startupWelcome.hoveredNode() != i)
            return fail(QString("Startup background node %1 does not highlight independently.").arg(i));
        if (startupWelcome.grab().toImage().pixelColor(untouchedBackground) != backgroundColor)
            return fail("Hovering a background node changes the entire welcome background.");
    }
    if (!captureDirectory.isEmpty() &&
        !startupWelcome.grab().save(captureDirectory + "/startup-welcome.png"))
        return fail("Startup welcome capture failed.");
    startNewWorkspace->click();
    if (startupWelcome.selectedAction() != UI::StartupWelcomeScreen::Action::StartNew)
        return fail("Startup welcome did not report Start New Canvas.");
    int dialogNumber = 0;
    for (QDialog *dialog :
         {static_cast<QDialog *>(&help), static_cast<QDialog *>(&preferences),
          static_cast<QDialog *>(&history), static_cast<QDialog *>(&queue), static_cast<QDialog *>(&catalog),
          static_cast<QDialog *>(&library), static_cast<QDialog *>(&editorSettings)}) {
        if (!dialog->windowFlags().testFlag(Qt::FramelessWindowHint) ||
            !dialog->findChild<QWidget *>("DialogTitleBar") ||
            dialog->property("designSystem") != "midnight-cyan")
            return fail("Unified dialog design/chrome missing.");
        auto *close = dialog->findChild<QPushButton *>("dialogClose");
        if (!close || close->size() != QSize(UI::HeaderAppearance::size(), UI::HeaderAppearance::size()) ||
            close->icon().isNull() || close->cursor().shape() != Qt::PointingHandCursor ||
            close->property("role") != "danger")
            return fail("Dialog close action has inconsistent design.");
        dialog->show();
        settleFrames(20);
        const auto surface = dialog->grab();
        const auto background =
            surface.toImage().pixelColor(qRound(dialog->width() * .5 * surface.devicePixelRatio()),
                                         qRound((dialog->height() - 6) * surface.devicePixelRatio()));
        if (qAbs(background.red() - 13) > 3 || qAbs(background.green() - 23) > 3 ||
            qAbs(background.blue() - 37) > 3)
            return fail("Dialog background lost its opaque design surface: " + dialog->windowTitle());
        const auto titleSurface = dialog->findChild<QWidget *>("DialogTitleBar")->grab();
        const auto titleBackground = titleSurface.toImage().pixelColor(
            qRound(5 * titleSurface.devicePixelRatio()), qRound(30 * titleSurface.devicePixelRatio()));
        if (titleBackground != background)
            return fail("Dialog title background differs from its outer frame: " + dialog->windowTitle());
        if (!captureDirectory.isEmpty()) {
            dialog->show();
            settleFrames(80);
            if (!dialog->grab().save(captureDirectory + QString("/dialog-%1.png").arg(++dialogNumber)))
                return fail("Dialog capture failed.");
        }
        dialog->hide();
    }
    UI::AppHeader designHeader;
    designHeader.getTabsBar()->setTabs({{"one", "Default Canvas", false}, {"two", "New Canvas", false}},
                                       "one");
    designHeader.show();
    for (int width : {1440, 940, 1440}) {
        designHeader.resize(width, designHeader.sizeHint().height());
        settleFrames(30);
        if (designHeader.width() != width)
            return fail("Header layout prevented resizing to requested width.");
        auto *gear = designHeader.findChild<QPushButton *>("settingsButton");
        if (!gear || gear->width() != gear->height() ||
            gear->size() != QSize(UI::HeaderAppearance::size(), UI::HeaderAppearance::size()) ||
            gear->iconSize().width() != gear->iconSize().height())
            return fail("Settings gear/button is not square.");
        for (auto *widget : designHeader.findChildren<QWidget *>())
            if (auto *row = dynamic_cast<UI::HeaderActionRow *>(widget)) {
                const auto passes = row->layoutPasses();
                settleFrames(30);
                if (row->layoutPasses() - passes > 4)
                    return fail("Header overflow keeps relaying out while idle.");
                const auto buttons = row->findChildren<QPushButton *>(QString(), Qt::FindDirectChildrenOnly);
                for (auto *button : buttons)
                    if (!button->isHidden() &&
                        (button->x() < 0 || button->geometry().right() >= row->width()))
                        return fail(QString("Header control outside row at %1px: %2")
                                        .arg(width)
                                        .arg(button->toolTip()));
            }
        if (!captureDirectory.isEmpty() &&
            !designHeader.grab().save(captureDirectory + QString("/header-%1.png").arg(width)))
            return fail("Header capture failed.");
    }
    // Rebuild while visible: newly created scroll-area children used to stay hidden,
    // collapsing the entire tab strip after Ctrl+T.
    auto *liveTabs = designHeader.getTabsBar();
    auto verifyLiveTabs = [&](int count) {
        settleFrames(30);
        const auto items = liveTabs->findChildren<QWidget *>("TabItemWidget");
        auto *scroll = liveTabs->findChild<QScrollArea *>("canvasTabsScroll");
        if (items.size() != count || !scroll || scroll->viewport()->width() < 70)
            return false;
        for (auto *item : items)
            if (!item->isVisible() || item->width() < 40)
                return false;
        return liveTabs->width() >= 124;
    };
    liveTabs->addTab("three", "Third Canvas");
    if (!verifyLiveTabs(3))
        return fail("Adding a canvas hid the live tab strip.");
    liveTabs->renameTab("three", "Renamed Canvas With A Longer Title");
    if (!verifyLiveTabs(3))
        return fail("Renaming a canvas collapsed the live tab strip.");
    liveTabs->removeTab("two");
    if (!verifyLiveTabs(2))
        return fail("Closing a canvas hid remaining tabs.");
    liveTabs->removeTab("one");
    auto *lastTabClose = liveTabs->findChild<QPushButton *>("canvasTabCloseButton");
    if (!verifyLiveTabs(1) || !lastTabClose || !lastTabClose->isVisible() || lastTabClose->isEnabled())
        return fail("Last canvas tab must retain its disabled close icon.");
    liveTabs->addTab("one", "Default Canvas");
    if (!captureDirectory.isEmpty() && !designHeader.grab().save(captureDirectory + "/header-live-tabs.png"))
        return fail("Live tabs capture failed.");
    if (!captureDirectory.isEmpty() && !m_leftToolsPanel->grab().save(captureDirectory + "/left-tools.png"))
        return fail("Canvas tools capture failed.");
    for (auto *button : m_leftToolsPanel->findChildren<QPushButton *>())
        if (button->size() != QSize(28, 28) || button->iconSize() != QSize(14, 14) ||
            !m_leftToolsPanel->rect().contains(button->geometry()))
            return fail(QString("Compact tool geometry: panel %1x%2, button %3,%4 %5x%6, icon %7x%8.")
                            .arg(m_leftToolsPanel->width())
                            .arg(m_leftToolsPanel->height())
                            .arg(button->x())
                            .arg(button->y())
                            .arg(button->width())
                            .arg(button->height())
                            .arg(button->iconSize().width())
                            .arg(button->iconSize().height()));
    int queueOpens = 0;
    connect(&designHeader, &UI::AppHeader::taskQueueRequested, &designHeader, [&] { ++queueOpens; });
    auto *generation = designHeader.findChild<QPushButton *>("generationModule");
    auto *batch = designHeader.findChild<QPushButton *>("batchModule");
    if (!generation || !batch || generation->width() < 200 || batch->width() < 200)
        return fail("Generation cards were compressed.");
    generation->click();
    batch->click();
    if (queueOpens != 2)
        return fail("Generation/Batch cards do not open queue.");
    QPushButton *statusToggle = nullptr;
    for (auto *button : designHeader.findChildren<QPushButton *>())
        if (button->toolTip() == "Toggle Queue & Batch Status Line")
            statusToggle = button;
    if (!statusToggle || statusToggle->parentWidget() == generation->parentWidget())
        return fail("Hidden status row cannot be reopened.");
    statusToggle->click();
    statusToggle->click();
    designHeader.hide();
    if (!captureDirectory.isEmpty()) {
        const bool logsVisible = m_debugConsolePanel->isVisible();
        m_debugConsolePanel->show();
        repositionOverlayPanels();
        settleFrames(40);
        if (!m_debugConsolePanel->grab().save(captureDirectory + "/system-logs.png"))
            return fail("System logs capture failed.");
        m_debugConsolePanel->setVisible(logsVisible);
    }

    return true;
}

} // namespace App
