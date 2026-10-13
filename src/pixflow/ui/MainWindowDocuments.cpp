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

void MainWindow::startRegionCapture() { emit captureRequested(); }

void MainWindow::captureFullScreen() { emit fullScreenCaptureRequested(); }

void MainWindow::onRegionCaptured(const QImage &img) {
    if (img.isNull())
        return;

    auto doc = m_docManager.addDocumentFromImage(img, "Скриншот");
    ClipboardManager::instance().copyDocument(*doc);

    show();
    raise();
    activateWindow();
}

void MainWindow::newDocument() { m_docManager.createDocument(1920, 1080, "Новый документ"); }

void MainWindow::openImageInNewDocument(const QImage &img, const QString &title) {
    if (img.isNull())
        return;
    m_docManager.addDocumentFromImage(img, title);
    show();
    raise();
    activateWindow();
}

void MainWindow::openFile() {
    QString path = QFileDialog::getOpenFileName(
        this, "Открыть изображение или проект", Services::StoragePaths::root(),
        "Изображения и проекты (*.png *.jpg *.jpeg *.webp *.bmp *.qcanvas);;Все файлы (*.*)");
    if (!path.isEmpty()) {
        if (path.endsWith(".qcanvas", Qt::CaseInsensitive)) {
            auto doc = ProjectSerializer::loadProject(path);
            if (doc)
                m_docManager.addDocument(doc);
        } else {
            m_docManager.openImage(path);
        }
    }
}

void MainWindow::saveFile() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc)
        return;

    if (doc->getFilePath().isEmpty()) {
        saveFileAs();
    } else {
        if (doc->getFilePath().endsWith(".qcanvas", Qt::CaseInsensitive)) {
            ProjectSerializer::saveProject(*doc, doc->getFilePath());
        } else {
            doc->savePng(doc->getFilePath());
        }
        doc->setModified(false);
    }
}

void MainWindow::saveFileAs() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc)
        return;

    QString path = QFileDialog::getSaveFileName(
        this, "Сохранить проект или изображение",
        QDir(Services::StoragePaths::directory(Services::StoragePaths::Category::Projects))
            .filePath(doc->getTitle()),
        "Проект QuickCanvas (*.qcanvas);;PNG изображение (*.png);;JPEG изображение (*.jpg);;WebP (*.webp)");
    if (!path.isEmpty()) {
        if (path.endsWith(".qcanvas", Qt::CaseInsensitive)) {
            ProjectSerializer::saveProject(*doc, path);
        } else {
            doc->savePng(path);
        }
        doc->setFilePath(path);
        doc->setModified(false);
    }
}

void MainWindow::exportImage() {
    auto doc = m_docManager.getActiveDocument();
    if (!doc)
        return;

    QString path = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Images,
                                                      doc->getTitle() + ".png");
    if (!path.isEmpty()) {
        if (doc->savePng(path))
            Services::Notifications::fileSaved(path, "Изображение сохранено");
        else
            Services::Notifications::post("Не удалось сохранить изображение", "error");
    }
}

void MainWindow::onDocumentAdded(int index, std::shared_ptr<Document> doc) {
    int tabIdx = m_docTabBar->insertTab(index, doc->getTitle());
    m_docTabBar->setCurrentIndex(tabIdx);
}

void MainWindow::onDocumentClosed(int index, std::shared_ptr<Document> doc) {
    Q_UNUSED(doc);
    m_docTabBar->removeTab(index);
}

void MainWindow::onActiveDocumentChanged(std::shared_ptr<Document> doc) {
    m_canvasWidget->setDocument(doc);
    m_layersPanel->setDocument(doc);
    m_propertiesPanel->setDocument(doc);

    int idx = m_docManager.indexOf(doc);
    if (idx >= 0 && m_docTabBar->currentIndex() != idx) {
        m_docTabBar->setCurrentIndex(idx);
    }

    updateStatusBarInfo();
}

void MainWindow::onTabCurrentChanged(int index) { m_docManager.setActiveIndex(index); }

void MainWindow::onTabCloseRequested(int index) {
    m_autosaveManager->autosaveNow();
    m_docManager.closeDocument(index);
}

void MainWindow::updateStatusBarInfo() {
    auto doc = m_docManager.getActiveDocument();
    if (doc) {
        m_dimensionLabel->setText(QString("%1 × %2 px").arg(doc->getWidth()).arg(doc->getHeight()));
    } else {
        m_dimensionLabel->setText("0 × 0 px");
    }
}

QImage MainWindow::compositeImage() const {
    auto doc = m_docManager.getActiveDocument();
    return doc ? doc->renderComposite() : QImage();
}

void MainWindow::replaceActiveImage(const QImage &image) {
    // Keep the source document and its layers as a recovery point.
    openImageInNewDocument(image, "AI result");
}

void MainWindow::openViewer(const QImage &image, const QString &title) {
    auto *viewer = ViewerManager::instance().openViewer(image, title);
    connect(viewer, &MiniImageViewer::openInEditorRequested, this, [this](const QImage &result) {
        openImageInNewDocument(result, "Из просмотрщика");
        window()->show();
        window()->raise();
        window()->activateWindow();
    });
}

} // namespace QuickCanvas
