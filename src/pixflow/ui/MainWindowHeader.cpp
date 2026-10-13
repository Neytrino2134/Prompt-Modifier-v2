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

void MainWindow::setupTopBar() {
    auto *topContainer = new QWidget(this);
    topContainer->setObjectName("unifiedEditorHeader");
    topContainer->setStyleSheet("#unifiedEditorHeader {"
                                "  background-color: #0B0E14;"
                                "  border-bottom: 1px solid #1E2738;"
                                "}");

    auto *topLayout = new QVBoxLayout(topContainer);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(0);

    // ========================================================================
    // ROW 1: Logo + MenuBar + Window Drag Area + Window Controls (36px)
    // ========================================================================
    m_headerTopRow = new QWidget(topContainer);
    m_headerTopRow->setFixedHeight(36);
    m_headerTopRow->setStyleSheet("background-color: #0B0E14; border-bottom: 1px solid #161F2E;");

    auto *row1Layout = new QHBoxLayout(m_headerTopRow);
    row1Layout->setContentsMargins(10, 0, 4, 0);
    row1Layout->setSpacing(10);
    row1Layout->setAlignment(Qt::AlignVCenter);

    // 2. Embedded MenuBar
    auto *menuBarWidget = new QMenuBar(m_headerTopRow);
    menuBarWidget->setStyleSheet(
        "QMenuBar { background: transparent; border: none; font-size: 12px; font-family: 'Segoe UI', "
        "sans-serif; color: #CBD5E1; margin: 0px; padding: 0px; }"
        "QMenuBar::item { background: transparent; padding: 4px 8px; margin: 0px; border-radius: 4px; }"
        "QMenuBar::item:selected { background-color: #1E2D4A; color: #38BDF8; }");

    registerAllCommands(menuBarWidget);

    row1Layout->addWidget(menuBarWidget);
    row1Layout->addStretch(1);

    topLayout->addWidget(m_headerTopRow);

    // ========================================================================
    // ROW 2: Document Tabs + Action Buttons Row (38px)
    // ========================================================================
    m_tabsRow = new QWidget(topContainer);
    m_tabsRow->setFixedHeight(38);
    m_tabsRow->setStyleSheet("background-color: #0E131F; border-bottom: 1px solid #1E2738;");

    auto *tabsLayout = new QHBoxLayout(m_tabsRow);
    tabsLayout->setContentsMargins(8, 2, 8, 2);
    tabsLayout->setSpacing(8);

    m_docTabBar = new QTabBar(m_tabsRow);
    m_docTabBar->setTabsClosable(true);
    m_docTabBar->setMovable(true);
    m_docTabBar->setExpanding(false);
    m_docTabBar->setUsesScrollButtons(true);

    connect(m_docTabBar, &QTabBar::currentChanged, this, &MainWindow::onTabCurrentChanged);
    connect(m_docTabBar, &QTabBar::tabCloseRequested, this, &MainWindow::onTabCloseRequested);

    auto *btnNewDoc = new QPushButton("+", m_tabsRow);
    btnNewDoc->setFixedSize(28, 28);
    btnNewDoc->setToolTip("Создать новый документ");
    btnNewDoc->setCursor(Qt::PointingHandCursor);
    btnNewDoc->setStyleSheet(
        "QPushButton { background: #141C2A; border: 1px solid #1F293D; border-radius: 6px; color: #94A3B8; "
        "font-weight: bold; font-size: 14px; }"
        "QPushButton:hover { background: #1E2D4A; color: #38BDF8; border-color: #38BDF8; }");
    connect(btnNewDoc, &QPushButton::clicked, this, &MainWindow::newDocument);

    tabsLayout->addWidget(m_docTabBar);
    tabsLayout->addWidget(btnNewDoc);
    tabsLayout->addStretch(1);

    // Action Buttons
    auto *btnFavorites = new QPushButton("★  Избранное (Q)", m_tabsRow);
    btnFavorites->setToolTip("Открыть быстрое избранное (Quick Favorites)");
    btnFavorites->setCursor(Qt::PointingHandCursor);
    btnFavorites->setFixedHeight(28);
    btnFavorites->setStyleSheet(
        "QPushButton { background: #182232; border: 1px solid #233148; border-radius: 6px; padding: 0 10px; "
        "color: #FBBF24; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background: #1E2D4A; color: #FFFFFF; border-color: #FBBF24; }");
    connect(btnFavorites, &QPushButton::clicked, this, &MainWindow::showQuickFavorites);

    auto *btnScreenshot = new QPushButton("📷  Скриншот", m_tabsRow);
    btnScreenshot->setObjectName("primaryActionBtn");
    btnScreenshot->setToolTip("Сделать скриншот области");
    btnScreenshot->setCursor(Qt::PointingHandCursor);
    btnScreenshot->setFixedHeight(28);
    connect(btnScreenshot, &QPushButton::clicked, this, &MainWindow::startRegionCapture);

    auto *btnCopy = new QPushButton("📋  Копировать", m_tabsRow);
    btnCopy->setToolTip("Скопировать сведено в буфер");
    btnCopy->setCursor(Qt::PointingHandCursor);
    btnCopy->setFixedHeight(28);
    connect(btnCopy, &QPushButton::clicked, this, &MainWindow::copyMerged);

    auto *btnSave = new QPushButton("💾  Сохранить", m_tabsRow);
    btnSave->setToolTip("Сохранить документ");
    btnSave->setCursor(Qt::PointingHandCursor);
    btnSave->setFixedHeight(28);
    connect(btnSave, &QPushButton::clicked, this, &MainWindow::saveFile);

    auto *btnSettings = makeSettingsIconButton(m_tabsRow);
    connect(btnSettings, &QPushButton::clicked, this, &MainWindow::showSettings);

    tabsLayout->addWidget(btnFavorites);
    tabsLayout->addWidget(btnScreenshot);
    tabsLayout->addWidget(btnCopy);
    tabsLayout->addWidget(btnSave);
    tabsLayout->addWidget(btnSettings);

    topLayout->addWidget(m_tabsRow);

    // Contextual Tool Options Bar directly underneath
    m_toolOptionsBar = new ToolOptionsBar(&m_toolManager, this);
    topLayout->addWidget(m_toolOptionsBar);

    setMenuWidget(topContainer);
}

} // namespace QuickCanvas
