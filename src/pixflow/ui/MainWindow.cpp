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
// ============================================================================
// MainWindow implementation
// ============================================================================
MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowFlags(Qt::Widget);
    auto *keymap = new HotkeyManager(this);
    keymap->setObjectName("pixflowKeymap");
    setObjectName("rasterEditor");
    setStyleSheet("QWidget { background: #111827; color: #e2e8f0; } QMenu { background: #111827; border: 1px "
                  "solid #28374d; } QMenu::item:selected { background: #0284c7; } QToolButton, QPushButton { "
                  "background: #1e293b; border: 1px solid #334155; border-radius: 4px; padding: 4px; } "
                  "QToolButton:checked { background: #0284c7; } QDockWidget::title { background: #1e293b; "
                  "padding: 5px; } QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { min-width: 0px; "
                  "background: #0f172a; color: #e2e8f0; border: 1px solid #334155; padding: 3px; }");
    setWindowTitle("Image Editor");
    setWindowIcon(QIcon(":/app.ico"));
    resize(1400, 880);
    setMinimumSize(640, 420);

    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks);
    setCorner(Qt::TopLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

    m_autosaveManager = std::make_unique<AutosaveManager>(&m_docManager, this);

    setupTopBar();
    setupCentralCanvas();
    setupLeftToolbar();
    setupRightDock();
    setupStatusBar();
    // Tray and global shortcuts belong to Prompt Modifier.

    connect(&m_docManager, &DocumentManager::documentAdded, this, &MainWindow::onDocumentAdded);
    connect(&m_docManager, &DocumentManager::documentClosed, this, &MainWindow::onDocumentClosed);
    connect(&m_docManager, &DocumentManager::activeDocumentChanged, this,
            &MainWindow::onActiveDocumentChanged);

    connect(&HotkeyManager::instance(this), &HotkeyManager::shortcutChanged, this,
            &MainWindow::updateToolButtonTooltips);
    connect(&HotkeyManager::instance(this), &HotkeyManager::allShortcutsReset, this,
            &MainWindow::updateToolButtonTooltips);

    ClipboardHistory::instance().initialize();
    updateToolButtonTooltips();
}

MainWindow::~MainWindow() {
    if (m_autosaveManager)
        m_autosaveManager->stop();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_autosaveManager) {
        m_autosaveManager->autosaveNow();
    }
    QMainWindow::closeEvent(event);
}

} // namespace QuickCanvas

namespace QuickCanvas {}

namespace QuickCanvas {}
