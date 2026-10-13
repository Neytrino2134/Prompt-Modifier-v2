#include "app/ShortcutRegistry.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "../platform/windows/WindowsPlatform.h"
#include "../capture/ScreenCaptureEngine.h"
#include "../clipboard/ClipboardManager.h"
#include "../clipboard/ClipboardHistory.h"
#include "../viewer/ViewerManager.h"
#include "../selection/SelectionOps.h"
#include "../storage/ProjectSerializer.h"
#include "../hotkeys/HotkeyManager.h"
#include "../hotkeys/BlenderContextMenu.h"
#include "../hotkeys/QuickFavoritesPopup.h"
#include "ClipboardHistoryDialog.h"
#include "RecentCapturesDialog.h"
#include "KeymapWidget.h"
#include <QDialog>

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QDockWidget>
#include <QTabWidget>
#include <QFileDialog>
#include <QColorDialog>
#include <QMessageBox>
#include <QCloseEvent>
#include <QApplication>
#include <QScreen>
#include <QSettings>
#include <QPainter>
#include <QPainterPath>
#include <QKeyEvent>
#include <windows.h>
#include <windowsx.h>

#include "EditorToolButtons.h"

namespace QuickCanvas {

void MainWindow::copyMerged() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        if (!doc->getSelectionMask().isEmpty()) {
            ClipboardManager::instance().copySelection(*doc);
        } else {
            ClipboardManager::instance().copyDocument(*doc);
        }
        statusBar()->showMessage("Изображение скопировано в буфер обмена", 2500);
    }
}

void MainWindow::pasteClipboard() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc) {
        if (ClipboardManager::instance().hasImage()) {
            QImage img = ClipboardManager::instance().getImage();
            m_docManager.addDocumentFromImage(img, "Из буфера");
        }
        return;
    }

    auto layer = ClipboardManager::instance().pasteLayer();
    if (layer) {
        doc->getLayerStack().addLayer(layer);
        doc->setModified(true);
        emit doc->contentChanged();
        statusBar()->showMessage("Слой вставлен из буфера обмена", 2500);
    }
}

void MainWindow::extractSelectionToLayer() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        auto newLayer = SelectionOps::extractToLayer(*doc);
        if (newLayer) {
            statusBar()->showMessage("Выделение извлечено в новый слой (Ctrl+J)", 2500);
        }
    }
}

void MainWindow::cutSelectionToLayer() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        auto newLayer = SelectionOps::cutToLayer(*doc);
        if (newLayer) {
            statusBar()->showMessage("Выделение вырезано в новый слой", 2500);
        }
    }
}

void MainWindow::deleteSelection() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        if (!doc->getSelectionMask().isEmpty()) {
            SelectionOps::deleteSelection(*doc);
        } else {
            int activeIdx = doc->getLayerStack().getActiveIndex();
            if (activeIdx >= 0) {
                doc->getLayerStack().removeLayer(activeIdx);
            }
        }
    }
}

void MainWindow::showClipboardHistory() {
    ClipboardHistoryDialog dlg(this);
    connect(&dlg, &ClipboardHistoryDialog::pasteItemRequested, this, [this](const QImage &img) {
        auto doc = m_docManager.getActiveDocument();
        if (doc) {
            auto layer = std::make_shared<BitmapLayer>("Из истории буфера", img);
            doc->getLayerStack().addLayer(layer);
            doc->setModified(true);
        } else {
            m_docManager.addDocumentFromImage(img, "Из истории буфера");
        }
    });
    connect(&dlg, &ClipboardHistoryDialog::openInViewerRequested, this,
            [this](const QImage &img) { openViewer(img, "История буфера"); });
    connect(&dlg, &ClipboardHistoryDialog::openAsDocumentRequested, this,
            [this](const QImage &img) { m_docManager.addDocumentFromImage(img, "Из истории"); });
    dlg.exec();
}

void MainWindow::showRecentCaptures() {
    RecentCapturesDialog dlg(m_autosaveManager.get(), this);
    connect(&dlg, &RecentCapturesDialog::openProjectRequested, this, [this](const QString &path) {
        auto doc = ProjectSerializer::loadProject(path);
        if (doc)
            m_docManager.addDocument(doc);
    });
    dlg.exec();
}

} // namespace QuickCanvas
