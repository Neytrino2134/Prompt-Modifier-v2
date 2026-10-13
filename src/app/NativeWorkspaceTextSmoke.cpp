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

bool MainWindow::verifyNativeTextInput(QString *error) {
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

    QTemporaryDir fixtureDirectory;
    Services::PromptLibrary fixtureLibrary(fixtureDirectory.filePath("library.json"), nullptr, false);
    const auto folder = fixtureLibrary.add("Folder", "", {}, true);
    fixtureLibrary.add("Test prompt", "Library content", folder);
    UI::PromptLibraryPanel panel(fixtureLibrary, this);
    panel.show();
    settleFrames(10);
    auto *explorer =
        dynamic_cast<UI::CatalogExplorerPage *>(panel.findChild<QWidget *>("promptLibraryExplorer"));
    explorer->navigate(folder);
    auto *list = explorer->findChild<QTreeWidget *>("catalogContents");
    if (!list || list->topLevelItemCount() != 1)
        return fail("Text library folder navigation failed.");
    list->setCurrentItem(list->topLevelItem(0));
    settleFrames(5);
    auto *insert = panel.findChild<QPushButton *>("insertLibraryPrompt");
    if (!insert->isEnabled() || panel.selection != "Library content")
        return fail("Text library selection/preview failed.");
    panel.findChild<QLineEdit *>("promptLibrarySearch")->setText("not-found");
    if (list->topLevelItemCount() != 0)
        return fail("Text library search failed.");
    panel.findChild<QLineEdit *>("promptLibrarySearch")->clear();
    explorer->findChild<QPushButton *>("catalogBack")->click();
    if (!explorer->currentFolder().isEmpty())
        return fail("Text library back navigation failed.");
    const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
    if (!review.isEmpty())
        panel.grab().save(review + "/text-prompt-library.png");
    panel.close();
    UI::SettingsDialog settings(this);
    auto *speech = settings.findChild<QComboBox *>("speechTranscriptionModel");
    if (!speech || speech->count() != Services::Models::speech().size() + 2 ||
        speech->currentData() != Services::Models::speechDefault())
        return fail("Default speech model missing in settings.");
    if (!m_canvasWidget->verifyTextInputInteractions(error))
        return false;
    return true;
}

} // namespace App
