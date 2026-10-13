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

bool MainWindow::verifyNativeClipboard(QString *error) {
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
    // Test the capture completion path with synthetic pixels, leaving the user's
    // clipboard and desktop untouched by the smoke test.
    {
        auto backup = std::make_unique<QMimeData>();
        if (const auto *clipboardBefore = QApplication::clipboard()->mimeData())
            for (const auto &format : clipboardBefore->formats())
                backup->setData(format, clipboardBefore->data(format));
        const auto restoreClipboard =
            qScopeGuard([&] { QApplication::clipboard()->setMimeData(backup.release()); });
        QImage screenshot(80, 60, QImage::Format_ARGB32);
        screenshot.fill(QColor(20, 80, 150));
        auto &captureScene = m_canvasWidget->getScene();
        const auto count = captureScene.getAllEntities().size();
        hide();
        const bool copiedQuietly = addCapturedImage(screenshot, false);
        QCoreApplication::sendPostedEvents(QCoreApplication::instance(),
                                           Services::Notifications::eventType());
        const bool remainedHidden = !isVisible();
        show();
        if (!copiedQuietly || !remainedHidden || captureScene.getAllEntities().size() != count)
            return fail("Clipboard-only screenshot restored the app or inserted a node.");
        if (!addCapturedImage(screenshot) || captureScene.getAllEntities().size() != count + 1)
            return fail("Screenshot was not added to the canvas.");
        bool found = false;
        for (const auto &[id, entity] : captureScene.getAllEntities()) {
            auto viewer = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (viewer && viewer->getKind() == Canvas::NodeKind::ImageViewer &&
                viewer->getTitle() == "Скриншот области") {
                const QImage saved(QString::fromStdString(viewer->getImagePathA()));
                found = saved.size() == screenshot.size() &&
                        saved.pixelColor(0, 0) == screenshot.pixelColor(0, 0);
            }
        }
        if (!found || QApplication::clipboard()->image().size() != screenshot.size() || m_standaloneEditor)
            return fail("Screenshot viewer/original clipboard route failed or opened an editor.");
        m_canvasWidget->getCommandHistory().undo();
        if (captureScene.getAllEntities().size() != count)
            return fail("Screenshot insertion cannot be undone.");
        auto *settingsButton = m_appHeader->findChild<QPushButton *>("settingsButton");
        auto *editorButton = m_appHeader->findChild<QPushButton *>("openImageEditorButton");
        auto *captureButton = m_appHeader->findChild<QPushButton *>("screenCaptureButton");
        if (!settingsButton || !editorButton || !captureButton || editorButton->text().isEmpty() ||
            captureButton->text().isEmpty() || settingsButton->geometry().right() >= editorButton->x() ||
            editorButton->geometry().right() >= captureButton->x())
            return fail("Labeled capture/editor header buttons are not to the right of settings.");
#ifdef _WIN32
        class PinVisibilityProbe final : public QObject {
          public:
            int transitions = 0;
            bool eventFilter(QObject *, QEvent *event) override {
                if (event->type() == QEvent::Hide || event->type() == QEvent::Show)
                    ++transitions;
                return false;
            }
        };
        auto verifyPin = [&](QWidget *window, auto toggle, auto state) {
            PinVisibilityProbe probe;
            window->installEventFilter(&probe);
            const auto handle = window->winId();
            const auto rect = window->geometry();
            const auto visible = window->isVisible();
            const auto windowState = window->windowState();
            const auto foreground = GetForegroundWindow();
            bool valid = true;
            for (bool pinned : {true, false, true, false}) {
                toggle(pinned);
                settleFrames(10);
                const bool nativePinned =
                    (GetWindowLongPtr(reinterpret_cast<HWND>(window->winId()), GWL_EXSTYLE) &
                     WS_EX_TOPMOST) != 0;
                valid = valid && state() == pinned && nativePinned == pinned && window->winId() == handle &&
                        window->geometry() == rect && window->isVisible() == visible &&
                        window->windowState() == windowState && GetForegroundWindow() == foreground &&
                        probe.transitions == 0;
            }
            window->removeEventFilter(&probe);
            return valid;
        };
        auto *mainPin = m_appHeader->findChild<QPushButton *>("mainWindowPinButton");
        if (!mainPin || !verifyPin(
                            this,
                            [&](bool pinned) {
                                if (mainPin->isChecked() != pinned)
                                    mainPin->click();
                            },
                            [&] { return isAlwaysOnTop() && mainPin->isChecked(); }))
            return fail("Header PIN recreated, hid, moved or activated the main window.");
        if (auto *trayPin = m_trayManager->findChild<QAction *>("trayAlwaysOnTop")) {
            if (!verifyPin(
                    this, [&](bool pinned) { trayPin->setChecked(pinned); },
                    [&] { return isAlwaysOnTop() && mainPin->isChecked(); }))
                return fail("Tray PIN did not seamlessly synchronize main window/header.");
        }
        MSG hotkey{};
        hotkey.message = WM_HOTKEY;
        hotkey.wParam = CaptureHotkeyId;
        qintptr result = 0;
        if (!nativeEvent("windows_generic_MSG", &hotkey, &result))
            return fail("Global screenshot hotkey message not handled.");
        if (!isVisible())
            return fail("Region screenshot hid Prompt Modifier.");
        QApplication::processEvents();
        if (!m_regionCaptureInProgress || !m_regionCapture)
            return fail("Hotkey did not start header capture.");
        emit m_regionCapture->captureCancelled();
        if (m_regionCaptureInProgress || !isVisible())
            return fail("Cancelled capture did not restore app windows.");
        if (m_regionCapture->parentWidget())
            return fail("Screenshot overlay is owned by the main window.");
        auto *hubButton = m_appHeader->findChild<QPushButton *>("clipboardHubButton");
        if (!hubButton)
            return fail("Clipboard hub header button missing.");
        hide();
        hubButton->click();
        settleFrames(40);
        if (!m_clipboardHub || !m_clipboardHub->isVisible() || m_clipboardHub->parentWidget() ||
            m_clipboardHub->isModal() || isVisible())
            return fail("Clipboard HUB is not independent from canvas window.");
        auto *hubPin = m_clipboardHub->findChild<QPushButton *>("clipboardPinToggle");
        if (!hubPin)
            return fail("Clipboard PIN missing from title bar.");
        const bool savedHubPin = m_clipboardHub->isAlwaysOnTop();
        const auto restoreHubPin = qScopeGuard([&] { m_clipboardHub->setAlwaysOnTop(savedHubPin, false); });
        m_clipboardHub->setCompactMode(false, false);
        if (!verifyPin(
                m_clipboardHub, [&](bool pinned) { m_clipboardHub->setAlwaysOnTop(pinned, false); },
                [&] { return m_clipboardHub->isAlwaysOnTop() && hubPin->isChecked(); }))
            return fail("Full Clipboard HUB PIN blinked or changed focus/geometry.");
        QMimeData hubText;
        hubText.setText("Hub filtering fixture");
        m_clipboardHistory->ingest(&hubText);
        settleFrames(20);
        auto *hubList = m_clipboardHub->findChild<QTreeWidget *>("clipboardHistoryList");
        auto *hubType = m_clipboardHub->findChild<QComboBox *>("clipboardType");
        if (!hubList || !hubType || hubType->count() != 3 || hubList->topLevelItemCount() != 1)
            return fail("Clipboard HUB history and type filters missing.");
        auto *fullTextItem = hubList->topLevelItem(0)->child(0);
        if (!fullTextItem)
            return fail("Full Clipboard HUB entry missing.");
        const auto *groupHeading = hubList->topLevelItem(0);
        if (groupHeading->text(0).isEmpty() || !groupHeading->isFirstColumnSpanned() ||
            fullTextItem->text(1) != hubText.text() || hubList->columnWidth(1) < 150 ||
            hubList->columnWidth(2) > 130)
            return fail("Full HUB group/content collapsed or action column stretched.");
        const int beforeFullCopy = m_clipboardHistory->entries().size();
        emit hubList->itemClicked(fullTextItem, 0);
        settleFrames(10);
        if (QApplication::clipboard()->text() != hubText.text() ||
            m_clipboardHistory->entries().size() != beforeFullCopy)
            return fail("Full HUB item click did not copy without duplicate.");
        const auto textId = fullTextItem->data(0, Qt::UserRole).toString();
        auto rowButton = [&](const char *object, const QString &id) -> QPushButton * {
            for (auto *button : m_clipboardHub->findChildren<QPushButton *>(object))
                if (button->property("entryId") == id && button->isVisible())
                    return button;
            return nullptr;
        };
        auto *entryCopy = rowButton("clipboardEntryCopy", textId);
        auto *entryPin = rowButton("clipboardEntryPin", textId);
        if (!entryCopy || !entryPin || !rowButton("clipboardEntryDelete", textId))
            return fail("Full HUB per-record actions missing.");
        entryCopy->click();
        entryPin->click();
        settleFrames(10);
        entryPin = rowButton("clipboardEntryPin", textId);
        if (!entryPin || !entryPin->isChecked() ||
            !m_clipboardHistory->entries().first().toObject()["pinned"].toBool())
            return fail("HUB per-entry pin did not persist.");
        if (hubList->topLevelItem(0)->text(0) != "Закреплённые" ||
            !hubList->topLevelItem(0)->isFirstColumnSpanned())
            return fail("Pinned group heading missing.");
        if (!qEnvironmentVariable("PM_UI_CAPTURE").isEmpty()) {
            QDir().mkpath(qEnvironmentVariable("PM_UI_CAPTURE"));
            m_clipboardHub->grab().save(qEnvironmentVariable("PM_UI_CAPTURE") + "/clipboard-hub-pinned.png");
        }
        entryPin->click();
        settleFrames(10);
        if (m_clipboardHistory->entries().first().toObject()["pinned"].toBool())
            return fail("HUB per-entry unpin failed.");
        QMimeData removable;
        removable.setText("HUB delete action fixture");
        m_clipboardHistory->ingest(&removable);
        settleFrames(10);
        const auto removableId = m_clipboardHistory->entries().last().toObject()["id"].toString();
        auto *entryDelete = rowButton("clipboardEntryDelete", removableId);
        if (!entryDelete)
            return fail("HUB delete icon missing.");
        entryDelete->click();
        settleFrames(10);
        if (m_clipboardHistory->entries().size() != beforeFullCopy)
            return fail("HUB delete icon did not remove record.");
        auto *retentionCount = m_clipboardHub->findChild<QSlider *>("clipboardRetentionCount");
        auto *retentionDays = m_clipboardHub->findChild<QSlider *>("clipboardRetentionDays");
        if (!retentionCount || !retentionDays || retentionCount->minimum() != 50 ||
            retentionCount->maximum() != 500 || retentionDays->minimum() != 1 ||
            retentionDays->maximum() != 7 || !m_clipboardHub->findChild<QPushButton *>("clipboardClearAll"))
            return fail("HUB retention controls missing or ranges wrong.");
        auto *settingsToggle = m_clipboardHub->findChild<QPushButton *>("clipboardSettingsToggle");
        auto *retentionPanel = m_clipboardHub->findChild<QWidget *>("clipboardRetention");
        if (!settingsToggle || !retentionPanel || !settingsToggle->isVisible() || !retentionPanel->isHidden())
            return fail("HUB header settings toggle missing or panel not initially hidden.");
        settingsToggle->click();
        settleFrames(10);
        if (!retentionPanel->isVisible())
            return fail("HUB settings toggle did not reveal panel.");
        retentionCount->setValue(50);
        retentionDays->setValue(1);
        if (!m_clipboardHub->findChild<QLabel *>("clipboardRetentionCountValue")->text().contains("50") ||
            !m_clipboardHub->findChild<QLabel *>("clipboardRetentionDaysValue")->text().contains("1"))
            return fail("HUB retention slider value labels out of sync.");
        m_clipboardHub->findChild<QPushButton *>("clipboardRetentionApply")->click();
        if (m_clipboardHistory->maxEntries() != 50 || m_clipboardHistory->maxDays() != 1)
            return fail("HUB retention settings not applied.");
        settingsToggle->click();
        settleFrames(10);
        if (!retentionPanel->isHidden())
            return fail("HUB settings toggle did not hide panel.");
        const auto hubReview = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!hubReview.isEmpty()) {
            QDir().mkpath(hubReview);
            if (!m_clipboardHub->grab().save(hubReview + "/clipboard-hub.png"))
                return fail("Clipboard HUB capture failed.");
        }
        if (!hubReview.isEmpty()) {
            settingsToggle->click();
            settleFrames(10);
            m_clipboardHub->grab().save(hubReview + "/clipboard-hub-settings.png");
            settingsToggle->click();
        }
        {
            auto *detailTabs = m_clipboardHub->findChild<QTabWidget *>("clipboardDetailTabs");
            auto *promptTree = m_clipboardHub->findChild<QTreeWidget *>("clipboardPromptLibrary");
            auto *promptSearch = m_clipboardHub->findChild<QLineEdit *>("clipboardPromptSearch");
            auto *promptPreview = m_clipboardHub->findChild<QPlainTextEdit *>("clipboardPromptPreview");
            auto *promptCopy = m_clipboardHub->findChild<QPushButton *>("clipboardPromptCopy");
            if (!detailTabs || detailTabs->count() != 2 || !promptTree || !promptSearch || !promptPreview ||
                !promptCopy)
                return fail("HUB preview/library tabs missing.");
            auto &promptLibrary = Services::PromptLibrary::instance();
            const auto folder = promptLibrary.add("HUB folder fixture", {}, QString(), true);
            const auto prompt = promptLibrary.add("HUB prompt fixture", "Shared catalog prompt", folder);
            const auto cleanup = qScopeGuard([&] {
                promptSearch->clear();
                detailTabs->setCurrentIndex(0);
                promptLibrary.remove(folder);
            });
            if (folder.isEmpty() || prompt.isEmpty())
                return fail("Cannot create HUB library fixture.");
            detailTabs->setCurrentIndex(1);
            promptSearch->setText("Shared catalog prompt");
            settleFrames(10);
            QTreeWidgetItem *promptRow = nullptr;
            for (QTreeWidgetItemIterator it(promptTree); *it; ++it)
                if ((*it)->data(0, Qt::UserRole) == prompt)
                    promptRow = *it;
            if (!promptRow || !promptRow->parent() || promptRow->isHidden() ||
                promptRow->parent()->isHidden() || !promptRow->parent()->isExpanded())
                return fail("HUB nested prompt search did not retain folder hierarchy.");
            promptTree->setCurrentItem(promptRow);
            if (promptPreview->toPlainText() != "Shared catalog prompt" || !promptCopy->isEnabled())
                return fail("HUB prompt selection preview missing.");
            promptLibrary.update(prompt, "HUB prompt fixture", "Updated shared catalog prompt");
            settleFrames(10);
            if (promptPreview->toPlainText() != "Updated shared catalog prompt")
                return fail("HUB library did not refresh shared catalog edits.");
            if (!hubReview.isEmpty())
                m_clipboardHub->grab().save(hubReview + "/clipboard-hub-library.png");
            detailTabs->setCurrentIndex(0);
            if (!m_clipboardHub->findChild<QPlainTextEdit *>("clipboardTextPreview")->isVisible())
                return fail("HUB preview tab did not restore history preview.");
        }
        Services::ClipboardHistory systemClipboardFixture(
            m_testSessionDirectory->filePath("SystemClipboardFixture"), true);
        const QString nativeText = "Native Windows clipboard monitoring fixture";
        const SIZE_T nativeBytes = (nativeText.size() + 1) * sizeof(wchar_t);
        const HGLOBAL nativeMemory = GlobalAlloc(GMEM_MOVEABLE, nativeBytes);
        if (!nativeMemory)
            return fail("Native clipboard fixture allocation failed.");
        auto *nativeBuffer = GlobalLock(nativeMemory);
        if (!nativeBuffer) {
            GlobalFree(nativeMemory);
            return fail("Native clipboard fixture lock failed.");
        }
        memcpy(nativeBuffer, nativeText.utf16(), nativeBytes);
        GlobalUnlock(nativeMemory);
        if (!OpenClipboard(nullptr)) {
            GlobalFree(nativeMemory);
            return fail("Native clipboard fixture could not open clipboard.");
        }
        EmptyClipboard();
        const bool nativeCopied = SetClipboardData(CF_UNICODETEXT, nativeMemory) != nullptr;
        CloseClipboard();
        if (!nativeCopied) {
            GlobalFree(nativeMemory);
            return fail("Native clipboard fixture copy failed.");
        }
        settleFrames(80);
        if (systemClipboardFixture.entries().isEmpty() ||
            systemClipboardFixture.entries().last().toObject()["text"] != nativeText)
            return fail("Windows system clipboard notification was not captured.");

        hubType->setCurrentIndex(2);
        if (hubList->topLevelItemCount() != 0)
            return fail("Clipboard image filter includes text.");
        hubType->setCurrentIndex(1);
        if (hubList->topLevelItemCount() != 1)
            return fail("Clipboard text filter drops text.");
        const auto fullHubGeometry = m_clipboardHub->geometry();
        auto *compactToggle = m_clipboardHub->findChild<QPushButton *>("clipboardCompactToggle");
        if (!compactToggle ||
            !m_clipboardHub->findChild<QWidget *>("DialogTitleBar")->isAncestorOf(compactToggle))
            return fail("Clipboard compact toggle missing from title bar.");
        m_clipboardHub->setCompactMode(true, false);
        settleFrames(20);
        if (!m_clipboardHub->isCompactMode() || m_clipboardHub->width() > 500 ||
            m_clipboardHub->height() > 600 ||
            !m_clipboardHub->findChild<QLineEdit *>("clipboardSearch")->isHidden() ||
            !hubList->isHeaderHidden() || hubList->topLevelItemCount() != 1)
            return fail("Mini HUB is not a compact flat list with type filter.");
        if (!hubPin->isVisible() ||
            !verifyPin(
                m_clipboardHub, [&](bool pinned) { m_clipboardHub->setAlwaysOnTop(pinned, false); },
                [&] { return m_clipboardHub->isAlwaysOnTop() && hubPin->isChecked(); }))
            return fail("Mini Clipboard HUB PIN failed seamless toggle.");
        const int countBeforeActivation = m_clipboardHistory->entries().size();
        emit hubList->itemClicked(hubList->topLevelItem(0), 0);
        settleFrames(20);
        if (QApplication::clipboard()->text() != hubText.text() ||
            m_clipboardHistory->entries().size() != countBeforeActivation)
            return fail("Mini HUB activation did not restore text without a duplicate.");
        QImage miniImage(480, 320, QImage::Format_ARGB32);
        miniImage.fill(QColor(19, 75, 143));
        QMimeData miniImageData;
        miniImageData.setImageData(miniImage);
        m_clipboardHistory->ingest(&miniImageData);
        hubType->setCurrentIndex(2);
        settleFrames(20);
        if (hubList->topLevelItemCount() != 1)
            return fail("Mini HUB image filter missing saved original.");
        const int imageCount = m_clipboardHistory->entries().size();
        hubList->setCurrentItem(hubList->topLevelItem(0));
        QKeyEvent activateImage(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(hubList, &activateImage);
        settleFrames(20);
        if (QApplication::clipboard()->image().size() != miniImage.size() ||
            m_clipboardHistory->entries().size() != imageCount)
            return fail("Mini HUB keyboard activation changed image resolution or duplicated history.");
        const auto miniReview = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!miniReview.isEmpty() && !m_clipboardHub->grab().save(miniReview + "/clipboard-hub-mini.png"))
            return fail("Mini HUB capture failed.");
        m_clipboardHub->setCompactMode(false, false);
        if (!hubReview.isEmpty()) {
            hubType->setCurrentIndex(2);
            settleFrames(10);
            m_clipboardHub->grab().save(hubReview + "/clipboard-hub-images.png");
        }
        hubType->setCurrentIndex(1);
        settleFrames(10);
        if (hubList->columnWidth(1) < 150 || hubList->columnWidth(2) > 130 ||
            hubList->topLevelItem(0)->text(0).isEmpty())
            return fail("HUB column/group layout collapsed after mini mode.");
        if (m_clipboardHub->geometry() != fullHubGeometry ||
            m_clipboardHub->findChild<QLineEdit *>("clipboardSearch")->isHidden())
            return fail("Full HUB layout/geometry was not restored after mini mode.");
        m_clipboardHub->hide();
        show();
        if (m_trayManager->isTrayAvailable() && !m_trayManager->findChild<QAction *>("trayClipboardHub"))
            return fail("Clipboard HUB tray entry missing.");
        MSG hubHotkey{};
        hubHotkey.message = WM_HOTKEY;
        hubHotkey.wParam = ClipboardHotkeyId;
        if (!nativeEvent("windows_generic_MSG", &hubHotkey, &result))
            return fail("Clipboard global hotkey not handled.");
        settleFrames(20);
        if (!m_clipboardHub->isVisible())
            return fail("Clipboard hotkey did not show HUB.");
        m_clipboardHub->hide();

        if (m_trayManager->isTrayAvailable() && !m_trayManager->findChild<QAction *>("trayScreenCapture"))
            return fail("Tray screenshot action missing.");
        {
            const auto mainGeometry = geometry();
            const auto oldCursor = QCursor::pos();
            const auto restoreCursor = qScopeGuard([&] { QCursor::setPos(oldCursor); });
            QuickCanvas::CaptureOverlayWidget edgeCapture;
            QImage desktopFixture(size(), QImage::Format_ARGB32);
            desktopFixture.fill(QColor(20, 40, 60));
            edgeCapture.startCapture(desktopFixture, mainGeometry);
            settleFrames(30);
            const QPoint from(2, height() / 2), to(160, height() / 2 + 80);
            QCursor::setPos(edgeCapture.mapToGlobal(from));
            QMouseEvent hover(QEvent::MouseMove, QPointF(from), QPointF(edgeCapture.mapToGlobal(from)),
                              Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&edgeCapture, &hover);
            if (edgeCapture.cursor().shape() != Qt::SizeAllCursor)
                return fail("Main window resize filter changed screenshot cursor over its border.");
            POINT nativeCursor{};
            if (GetCursorPos(&nativeCursor)) {
                const auto hit = WindowFromPoint(nativeCursor);
                const auto captureHwnd = reinterpret_cast<HWND>(edgeCapture.winId());
                if (hit != captureHwnd && !IsChild(captureHwnd, hit))
                    return fail("Screenshot surface did not intercept desktop border hit testing.");
            } else {
                qWarning("SKIP: native cursor hit check; Windows input desktop is unavailable (error %lu)",
                         GetLastError());
            }
            auto dragEvent = [&](QEvent::Type type, QPoint point, Qt::MouseButtons buttons) {
                QMouseEvent event(type, QPointF(point), QPointF(edgeCapture.mapToGlobal(point)),
                                  type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons,
                                  Qt::NoModifier);
                QApplication::sendEvent(&edgeCapture, &event);
            };
            dragEvent(QEvent::MouseButtonPress, from, Qt::LeftButton);
            dragEvent(QEvent::MouseMove, to, Qt::LeftButton);
            dragEvent(QEvent::MouseButtonRelease, to, Qt::NoButton);
            if (edgeCapture.selection() != QRect(from, to).normalized() || geometry() != mainGeometry)
                return fail("Drawing capture across main window border resized the underlying window.");
            edgeCapture.findChild<QPushButton *>("captureCancel")->click();
            settleFrames(20);
        }
        QWidget foreground;
        foreground.resize(320, 180);
        foreground.setWindowTitle("Capture foreground fixture");
        hide();
        foreground.show();
        foreground.raise();
        foreground.activateWindow();
        settleFrames(80);
        SetForegroundWindow(reinterpret_cast<HWND>(foreground.winId()));
        settleFrames(40);
        // Windows may refuse programmatic activation when the desktop host owns
        // the last input. Preserve whichever window is actually foreground.
        const HWND preceding = GetForegroundWindow();
        startRegionScreenshot();
        QImage fixture(800, 600, QImage::Format_ARGB32);
        fixture.fill(QColor(20, 40, 60));
        m_regionCapture->startCapture(fixture, QRect(0, 0, 800, 600));
        settleFrames(40);
        auto selectFixture = [&] {
            for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                const QPoint point = type == QEvent::MouseButtonPress ? QPoint(40, 40) : QPoint(200, 160);
                QMouseEvent event(
                    type, QPointF(point), QPointF(m_regionCapture->mapToGlobal(point)), Qt::LeftButton,
                    type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(m_regionCapture, &event);
            }
        };
        ++m_captureRequestCounter; // The fixture replaces the delayed desktop capture.
        selectFixture();
        const auto originalCapture = m_regionCapture->resultImage();
        const int beforeCaptureHistory = m_clipboardHistory->entries().size();
        const auto clipboardBeforeCapture = QApplication::clipboard()->text();
        m_regionCapture->findChild<QPushButton *>("captureHistory")->click();
        settleFrames(20);
        const auto savedCapture = m_clipboardHistory->entries().last().toObject();
        if (!m_regionCapture->isVisible() || !m_regionCaptureInProgress || isVisible() ||
            m_clipboardHistory->entries().size() != beforeCaptureHistory + 1 ||
            QImage(m_clipboardHistory->filePath(savedCapture)) != originalCapture ||
            QApplication::clipboard()->text() != clipboardBeforeCapture)
            return fail("Screenshot history action lost original pixels, closed capture, raised main window "
                        "or changed system clipboard.");
        Services::ClipboardHistory persistedCapture(m_testSessionDirectory->filePath("ClipboardHub"), false);
        if (persistedCapture.entries().size() != m_clipboardHistory->entries().size())
            return fail("Screenshot not persisted in Clipboard HUB history.");
        m_regionCapture->findChild<QPushButton *>("captureClipboardHub")->click();
        settleFrames(20);
        if (!m_captureClipboardHub || !m_captureClipboardHub->isVisible() ||
            !m_captureClipboardHub->isCompactMode() || !m_regionCapture->isVisible() || isVisible())
            return fail("Screenshot did not open independent mini HUB without closing capture.");
        auto *hubToggle = m_regionCapture->findChild<QPushButton *>("captureClipboardHub");
        if (!hubToggle->isChecked())
            return fail("Screenshot HUB toggle did not become active.");
        hubToggle->click();
        settleFrames(10);
        if (m_captureClipboardHub->isVisible() || hubToggle->isChecked() || !m_regionCapture->isVisible())
            return fail("Screenshot HUB toggle did not hide companion independently.");
        hubToggle->click();
        settleFrames(10);
        if (!m_captureClipboardHub->isVisible() || !hubToggle->isChecked())
            return fail("Screenshot HUB toggle did not reopen companion.");
        const auto selectionGlobal =
            QRect(m_regionCapture->mapToGlobal(m_regionCapture->selection().topLeft()),
                  m_regionCapture->selection().size());
        if (m_captureClipboardHub->geometry().left() <= selectionGlobal.right() ||
            !m_regionCapture->geometry().contains(m_captureClipboardHub->geometry()))
            return fail("Screenshot mini HUB not placed beside frame within screen.");
        if (m_regionCapture->resultImage() != originalCapture)
            return fail("Mini HUB UI leaked into exported screenshot.");
        auto *bottomActions = m_regionCapture->findChild<QWidget *>("captureToolbar");
        auto *drawingTools = m_regionCapture->findChild<QWidget *>("captureDrawingToolbar");
        auto noPanelOverlap = [&] {
            const QRect actions(bottomActions->mapToGlobal(QPoint()), bottomActions->size()),
                drawing(drawingTools->mapToGlobal(QPoint()), drawingTools->size());
            return !actions.intersects(drawing) && !m_captureClipboardHub->geometry().intersects(actions) &&
                   !m_captureClipboardHub->geometry().intersects(drawing);
        };
        if (!bottomActions || !drawingTools || !noPanelOverlap())
            return fail("Native screenshot panels and HUB overlap.");
        for (bool resize : {false, true}) {
            const auto area = m_regionCapture->selection();
            const QPoint from = resize ? QPoint(area.right(), area.center().y()) : area.center(),
                         to = from + QPoint(16, 8);
            auto mouse = [&](QEvent::Type type, QPoint point, Qt::MouseButtons buttons) {
                QMouseEvent event(type, QPointF(point), QPointF(m_regionCapture->mapToGlobal(point)),
                                  type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons,
                                  Qt::NoModifier);
                QApplication::sendEvent(m_regionCapture, &event);
            };
            mouse(QEvent::MouseButtonPress, from, Qt::LeftButton);
            const auto oldHub = m_captureClipboardHub->geometry(), oldTools = drawingTools->geometry(),
                       oldActions = bottomActions->geometry();
            settleFrames(55);
            const auto fading = m_regionCapture->property("capturePanelOpacity").toReal();
            if (fading <= 0 || fading >= 1)
                return fail("Capture panels did not fade through intermediate opacity.");
            settleFrames(120);
            if (m_captureClipboardHub->isVisible())
                return fail("HUB not hidden after fade at frame move/resize.");
            if (!hubToggle->isChecked())
                return fail("Temporary frame-drag fade reset HUB toggle.");
            mouse(QEvent::MouseMove, to, Qt::LeftButton);
            if (m_captureClipboardHub->isVisible() || m_captureClipboardHub->geometry() != oldHub ||
                drawingTools->geometry() != oldTools || bottomActions->geometry() != oldActions)
                return fail("Panels moved before frame release.");
            mouse(QEvent::MouseButtonRelease, to, Qt::NoButton);
            settleFrames(220);
            if (!m_captureClipboardHub->isVisible() || !noPanelOverlap())
                return fail("HUB not restored without overlapping panels after frame drag.");
            m_regionCapture->findChild<QPushButton *>("captureUndo")->click();
        }
        if (m_regionCapture->resultImage() != originalCapture)
            return fail("Frame drag/undo changed capture pixels.");
        m_captureClipboardHub->findChild<QPushButton *>("dialogClose")->click();
        settleFrames(10);
        if (m_captureClipboardHub->isVisible() || !m_regionCapture->isVisible())
            return fail("Closing companion HUB also closed screenshot.");
        if (hubToggle->isChecked())
            return fail("Closing companion HUB left screenshot toggle active.");
        m_regionCapture->findChild<QPushButton *>("captureClipboardHub")->click();
        settleFrames(10);
        Services::ClipboardHistory screenshotWatch(
            m_testSessionDirectory->filePath("ScreenshotSingleCopyFixture"), true);
        m_regionCapture->findChild<QPushButton *>("captureCopy")->click();
        settleFrames(40);
        if (screenshotWatch.entries().size() != 1 ||
            QImage(screenshotWatch.filePath(screenshotWatch.entries().first().toObject())) != originalCapture)
            return fail("Screenshot copy made duplicate history entries or changed pixels.");
        QMetaObject::invokeMethod(QApplication::clipboard(), "dataChanged", Qt::QueuedConnection);
        settleFrames(10);
        if (screenshotWatch.entries().size() != 1)
            return fail("Repeated Windows clipboard notification duplicated screenshot.");
        if (m_captureClipboardHub->isVisible())
            return fail("Companion HUB stayed over desktop after screenshot completed.");
        if (isVisible() || GetForegroundWindow() != preceding || m_regionCaptureInProgress)
            return fail(QString("Clipboard capture foreground: visible=%1 busy=%2 expected=%3 actual=%4")
                            .arg(isVisible())
                            .arg(m_regionCaptureInProgress)
                            .arg(quintptr(preceding))
                            .arg(quintptr(GetForegroundWindow())));
        startRegionScreenshot();
        m_regionCapture->startCapture(fixture, QRect(0, 0, 800, 600));
        settleFrames(40);
        m_regionCapture->findChild<QPushButton *>("captureCancel")->click();
        settleFrames(40);
        if (isVisible() || GetForegroundWindow() != preceding || m_regionCaptureInProgress)
            return fail("Cancelled capture raised the application or stole previous foreground.");
        startRegionScreenshot();
        m_regionCapture->startCapture(fixture, QRect(0, 0, 800, 600));
        selectFixture();
        const bool captureOwnsForeground =
            GetForegroundWindow() == reinterpret_cast<HWND>(m_regionCapture->winId());
        m_regionCapture->findChild<QPushButton *>("captureSend")->click();
        settleFrames(40);
        if (!isVisible() ||
            (captureOwnsForeground && GetForegroundWindow() != reinterpret_cast<HWND>(winId())))
            return fail("Send-to-canvas capture did not activate Prompt Modifier.");
        m_canvasWidget->getCommandHistory().undo();
        foreground.hide();

#endif
    }
    return true;
}

} // namespace App
