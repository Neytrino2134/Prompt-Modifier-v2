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

bool MainWindow::verifyNativeCatalog(QString *error, UI::CatalogModal &catalog,
                                     UI::PromptLibraryDialog &library) {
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
    m_canvasWidget->setGlassEnabled(false);
    UI::GlassMenu flatMenu;
    flatMenu.setStyleSheet("QMenu { background: transparent; }");
    m_canvasWidget->applyGlassSurface(&flatMenu);
    flatMenu.resize(120, 100);
    flatMenu.show();
    settleFrames(30);
    if (flatMenu.grab().toImage().pixelColor(60, 80).alpha() != 255)
        return fail("New menu in flat mode remains transparent.");
    flatMenu.hide();
    m_canvasWidget->setGlassEnabled(true);
    settleFrames(30);
    {
        auto *button = m_bottomNodeDock->getMainDockWidget()->findChild<QPushButton *>("catalogToggle");
        auto *action = findChild<QAction *>("toggleCatalogAction");
        if (!button || !button->isCheckable() || !action ||
            !action->shortcuts().contains(QKeySequence("Ctrl+Space")))
            return fail("Catalog toggle/default shortcut missing.");
        button->click();
        settleFrames(30);
        const auto opened = m_catalogModal;
        if (!opened || !opened->isVisible() || !button->isChecked())
            return fail("Catalog button did not show checked reusable catalog.");
        const auto catalogReview = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!catalogReview.isEmpty())
            opened->grab().save(catalogReview + "/catalog-window.png");
        button->click();
        settleFrames(10);
        if (opened->isVisible() || button->isChecked())
            return fail("Catalog button did not hide catalog.");
        action->trigger();
        settleFrames(30);
        if (m_catalogModal != opened || !opened->isVisible() || !button->isChecked())
            return fail("Catalog shortcut action recreated window.");
        QApplication::setActiveWindow(opened);
        opened->activateWindow();
        auto *search = opened->findChild<QLineEdit *>();
        if (search)
            search->setFocus();
        settleFrames(10);
        QKeyEvent catalogKey(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier);
        QApplication::sendEvent(search ? static_cast<QWidget *>(search) : opened.data(), &catalogKey);
        settleFrames(20);
        if (opened->isVisible() || button->isChecked())
            return fail("Ctrl+Space in catalog did not hide it.");
        QApplication::setActiveWindow(this);
        m_canvasWidget->setFocus();
        QKeyEvent canvasKey(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier);
        QApplication::sendEvent(m_canvasWidget, &canvasKey);
        settleFrames(20);
        if (!opened->isVisible() || !button->isChecked())
            return fail("Ctrl+Space on canvas did not reopen catalog.");
        opened->findChild<QPushButton *>("dialogClose")->click();
        settleFrames(10);
        if (opened->isVisible() || button->isChecked())
            return fail("Catalog title close did not reset toggle.");
    }
    {
        if (Services::Models::images().size() != 7 ||
            Services::Models::normalize("gemini-3-pro-image-preview") != "gemini-3-pro-image" ||
            Services::Models::resolutions("gemini-3.1-flash-lite-image") != QStringList{"1K"})
            return fail("Current model catalog/capabilities invalid.");
        std::vector<UI::GenerationOption> options;
        for (const auto &model : Services::Models::images())
            options.push_back({model.id, model.label, model.description, model.badge});
        UI::GenerationOptionPanel panel("Выбор модели генерации", options, "gemini-nano-banana-2.1", false,
                                        m_canvasWidget);
        m_canvasWidget->applyGlassSurface(&panel, 10);
        panel.place(mapToGlobal(QPoint(450, 500)));
        panel.show();
        settleFrames(30);
        const auto choices = panel.findChildren<QPushButton *>("generationChoice");
        if (choices.size() != 7 || !choices.first()->isChecked() || choices.first()->height() < 100)
            return fail("Large model panel cards missing/current model not indicated.");
        const auto groups = panel.findChildren<QLabel *>("generationProviderGroup");
        if (groups.size() != 2 || groups[0]->x() >= groups[1]->x() || choices[0]->x() >= choices[4]->x())
            return fail("Model providers are not in separate columns.");
        const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!review.isEmpty())
            panel.grab().save(review + "/image-model-panel.png");
        choices[1]->click();
        if (panel.selection != "gemini-3-pro-image" || panel.result() != QDialog::Accepted)
            return fail("Model card did not select exact API ID.");
        std::vector<UI::GenerationOption> ratios;
        for (const auto &ratio : Services::Models::ratios("gemini-nano-banana-2.1"))
            ratios.push_back({ratio, ratio, "Формат изображения", {}});
        UI::GenerationOptionPanel ratioPanel("Соотношение сторон", ratios, "1:1", true, m_canvasWidget);
        m_canvasWidget->applyGlassSurface(&ratioPanel, 10);
        ratioPanel.place(mapToGlobal(QPoint(450, 500)));
        ratioPanel.show();
        settleFrames(20);
        if (!review.isEmpty())
            ratioPanel.grab().save(review + "/image-ratio-panel.png");
        ratioPanel.reject();
    }
    for (QDialog *dialog : {static_cast<QDialog *>(&catalog), static_cast<QDialog *>(&library)})
        if (!dialog->windowFlags().testFlag(Qt::FramelessWindowHint) ||
            !dialog->findChild<QWidget *>("DialogTitleBar"))
            return fail("Catalog/library custom title bar missing.");
    auto *tabs = catalog.findChild<QTabWidget *>();
    auto *next = catalog.findChild<QPushButton *>("nextCatalogTab");
    auto *previous = catalog.findChild<QPushButton *>("previousCatalogTab");
    if (!tabs || !next || !previous || next->width() < 40 || previous->width() < 40)
        return fail("Catalog tab arrows missing.");
    next->click();
    if (tabs->currentIndex() != 1 || !previous->isEnabled())
        return fail("Catalog tab navigation failed.");
    previous->click();
    m_quickSearchOverlay->showAt(mapToGlobal(QPoint(100, 160)), {0, 0});
    QEventLoop settle;
    QTimer::singleShot(80, &settle, &QEventLoop::quit);
    settle.exec();
    auto *results = m_quickSearchOverlay->findChild<QListWidget *>("quickSearchResults");
    if (m_quickSearchOverlay->size() != QSize(320, 480))
        return fail("Quick search must stay 320 x 480.");
    if (!results || results->count() < 20 || results->verticalScrollBar()->maximum() <= 0 ||
        results->horizontalScrollBar()->maximum() != 0 || results->viewMode() != QListView::ListMode ||
        results->horizontalScrollBarPolicy() != Qt::ScrollBarAlwaysOff ||
        results->verticalScrollBarPolicy() != Qt::ScrollBarAlwaysOff)
        return fail("Quick search must be a vertical list with hidden scrollbars.");
    if (results->visualItemRect(results->item(0)).height() <= 56)
        return fail("Quick search descriptions must wrap into multiple lines.");
    auto *search = m_quickSearchOverlay->findChild<QLineEdit *>();
    if (!search)
        return fail("Quick search input missing.");
    search->setText("ComfyUI Workflow");
    if (results->count() != 1 || m_quickSearchOverlay->size() != QSize(320, 480))
        return fail("Filtering resized the fixed quick search window.");
    search->clear();
    settleFrames(30);
    results->scrollToItem(results->item(results->count() - 1));
    if (results->verticalScrollBar()->value() <= 0)
        return fail("Quick search vertical scrolling failed.");
    auto *dragHeader = m_quickSearchOverlay->findChild<QLabel *>("quickSearchDragHeader");
    if (!dragHeader)
        return fail("Quick search drag header missing.");
    const QPoint beforeMove = m_quickSearchOverlay->pos();
    const QPoint start = dragHeader->mapToGlobal(QPoint(12, 8));
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(12, 8), QPointF(start), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(dragHeader, &press);
    QMouseEvent motion(QEvent::MouseMove, QPointF(12, 8), QPointF(start - QPoint(20, 20)), Qt::NoButton,
                       Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(dragHeader, &motion);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(12, 8), QPointF(start - QPoint(20, 20)),
                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(dragHeader, &release);
    if (m_quickSearchOverlay->pos() == beforeMove)
        return fail("Quick search title drag did not move the popup.");
    m_quickSearchOverlay->close();
    return true;
}

} // namespace App
