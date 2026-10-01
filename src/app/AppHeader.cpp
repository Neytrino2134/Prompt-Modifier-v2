#include "AppHeader.h"
#include <QMenu>
#include <QAction>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QWindow>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

AppHeader::AppHeader(QWidget* parent)
    : QWidget(parent) {
    setObjectName("AppHeader");
    setStyleSheet(
        "#AppHeader { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(17, 24, 39, 0.95), stop:1 rgba(15, 23, 42, 0.98)); border-bottom: 1px solid rgba(255, 255, 255, 0.15); }"
        "QPushButton { background: rgba(31, 41, 55, 0.7); color: #d1d5db; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 5px; padding: 4px 8px; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background: #00d2ff; color: #0f172a; border-color: #00d2ff; }"
        "QPushButton:pressed { background: #0284c7; color: #ffffff; }"
        "QLabel { color: #d1d5db; }"
    );

    setupUi();

    connect(&m_timerRefresh, &QTimer::timeout, this, &AppHeader::updateTimerDisplay);
    m_timerRefresh.setInterval(50); // 20 FPS timer update

    connect(&m_toastTimer, &QTimer::timeout, this, &AppHeader::onToastTimeout);
    m_toastTimer.setSingleShot(true);
}

void AppHeader::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
#ifdef _WIN32
        ReleaseCapture();
        SendMessage(reinterpret_cast<HWND>(window()->winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        event->accept();
        return;
#else
        if (window() && window()->windowHandle()) {
            window()->windowHandle()->startSystemMove();
            event->accept();
            return;
        }
#endif
    }
    QWidget::mousePressEvent(event);
}

void AppHeader::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (window()->isMaximized()) {
            window()->showNormal();
        } else {
            window()->showMaximized();
        }
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool AppHeader::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_row1Widget) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
#ifdef _WIN32
                ReleaseCapture();
                SendMessage(reinterpret_cast<HWND>(window()->winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return true;
#else
                if (window() && window()->windowHandle()) {
                    window()->windowHandle()->startSystemMove();
                    return true;
                }
#endif
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                if (window()->isMaximized()) window()->showNormal();
                else window()->showMaximized();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void AppHeader::setupUi() {
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setContentsMargins(10, 6, 10, 6);
    m_mainLayout->setSpacing(4);

    createRow1Titlebar();
    createRow2StatusLine();
    createRow3Toolbar();
}

void AppHeader::createRow1Titlebar() {
    m_row1Widget = new QWidget(this);
    m_row1Widget->setFixedHeight(32);
    m_row1Widget->installEventFilter(this);
    auto* layout = new QHBoxLayout(m_row1Widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    // 1. Logo & App Title with Cyber Glow
    auto* logoBox = new QWidget(m_row1Widget);
    auto* logoLayout = new QHBoxLayout(logoBox);
    logoLayout->setContentsMargins(0, 0, 0, 0);
    logoLayout->setSpacing(6);

    auto* iconLabel = new QLabel("⚡", logoBox);
    iconLabel->setStyleSheet("font-size: 15px; color: #00d2ff;");
    logoLayout->addWidget(iconLabel);

    m_logoLabel = new QLabel("<b style='color:#ffffff; font-size:13px;'>Prompt</b> <b style='color:#00d2ff; font-size:13px;'>Modifier</b>", logoBox);
    m_logoLabel->setTextFormat(Qt::RichText);
    logoLayout->addWidget(m_logoLabel);

    auto* verLabel = new QLabel("v0.2.9", logoBox);
    verLabel->setStyleSheet("background: rgba(31, 41, 55, 0.9); color: #9ca3af; border: 1px solid #374151; border-radius: 4px; padding: 1px 5px; font-size: 10px; font-family: 'Consolas', monospace;");
    logoLayout->addWidget(verLabel);

    layout->addWidget(logoBox);

    auto* sep1 = new QLabel("|", m_row1Widget);
    sep1->setStyleSheet("color: rgba(75, 85, 99, 0.6); font-size: 14px;");
    layout->addWidget(sep1);

    // 2. Quick Actions (Lang, Help, Clear Cache, Settings)
    m_langBtn = new QPushButton(m_currentLanguage, m_row1Widget);
    m_langBtn->setFixedSize(30, 26);
    m_langBtn->setToolTip("Toggle Language (RU / EN)");
    connect(m_langBtn, &QPushButton::clicked, this, [this]() {
        m_currentLanguage = (m_currentLanguage == "RU") ? "EN" : "RU";
        m_langBtn->setText(m_currentLanguage);
        emit languageToggleRequested();
    });
    layout->addWidget(m_langBtn);

    m_helpBtn = new QPushButton("?", m_row1Widget);
    m_helpBtn->setFixedSize(26, 26);
    m_helpBtn->setToolTip("Help & Shortcuts");
    connect(m_helpBtn, &QPushButton::clicked, this, &AppHeader::helpRequested);
    layout->addWidget(m_helpBtn);

    m_clearCacheBtn = new QPushButton("🧹", m_row1Widget);
    m_clearCacheBtn->setFixedSize(26, 26);
    m_clearCacheBtn->setToolTip("Clear Unused Full-Size Image Cache");
    connect(m_clearCacheBtn, &QPushButton::clicked, this, &AppHeader::clearCacheRequested);
    layout->addWidget(m_clearCacheBtn);

    m_settingsBtn = new QPushButton("⚙️", m_row1Widget);
    m_settingsBtn->setFixedSize(26, 26);
    m_settingsBtn->setToolTip("Settings (Ctrl + K)");
    connect(m_settingsBtn, &QPushButton::clicked, this, &AppHeader::settingsRequested);
    layout->addWidget(m_settingsBtn);

    layout->addStretch();

    // 3. Center Mode Pill Switcher (Realtime ⚡ vs Batch API 📦 -50%)
    m_modePillBtn = new QPushButton(m_row1Widget);
    m_modePillBtn->setFixedHeight(26);
    m_modePillBtn->setCursor(Qt::PointingHandCursor);
    m_modePillBtn->setStyleSheet(
        "QPushButton { background: rgba(3, 7, 18, 0.85); color: #e5e7eb; border: 1px solid rgba(75, 85, 99, 0.5); border-radius: 13px; padding: 0 12px; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background: rgba(17, 24, 39, 0.95); border-color: #00d2ff; }"
    );
    m_modePillBtn->setText("⚡ Realtime Direct   [Direct]");
    m_modePillBtn->setToolTip("Click to toggle Realtime Direct Mode / Deferred Batch API Mode (-50% Cost)");
    connect(m_modePillBtn, &QPushButton::clicked, this, &AppHeader::onModePillClicked);
    layout->addWidget(m_modePillBtn);

    layout->addStretch();

    // 4. Right Controls (Status toggle, History, Queue, Theme, Bg, Cursor, Fullscreen, Reload, Pin, Win Controls)
    m_statusLineToggleBtn = new QPushButton("📊", m_row1Widget);
    m_statusLineToggleBtn->setFixedSize(26, 26);
    m_statusLineToggleBtn->setToolTip("Toggle Queue & Batch Status Line");
    connect(m_statusLineToggleBtn, &QPushButton::clicked, this, &AppHeader::onStatusLineToggleClicked);
    layout->addWidget(m_statusLineToggleBtn);

    m_historyBtn = new QPushButton("📜", m_row1Widget);
    m_historyBtn->setFixedSize(26, 26);
    m_historyBtn->setToolTip("Generation History & Statistics");
    connect(m_historyBtn, &QPushButton::clicked, this, &AppHeader::historyRequested);
    layout->addWidget(m_historyBtn);

    m_queueDrawerBtn = new QPushButton("📋", m_row1Widget);
    m_queueDrawerBtn->setFixedSize(26, 26);
    m_queueDrawerBtn->setToolTip("Task Queue Drawer (Ctrl + T)");
    connect(m_queueDrawerBtn, &QPushButton::clicked, this, &AppHeader::taskQueueRequested);
    layout->addWidget(m_queueDrawerBtn);

    m_themeBtn = new QPushButton("🎨", m_row1Widget);
    m_themeBtn->setFixedSize(26, 26);
    m_themeBtn->setToolTip("Theme Palette");
    auto* themeMenu = new QMenu(this);
    themeMenu->setStyleSheet("QMenu { background-color: #111827; color: #f3f4f6; border: 1px solid #374151; } QMenu::item:selected { background-color: #00d2ff; color: #0f172a; }");
    themeMenu->addAction("Neon Cyberpunk", [this]() { emit themeChanged("cyberpunk"); });
    themeMenu->addAction("Midnight Blue", [this]() { emit themeChanged("midnight"); });
    themeMenu->addAction("Obsidian Dark", [this]() { emit themeChanged("obsidian"); });
    themeMenu->addAction("Emerald Matrix", [this]() { emit themeChanged("matrix"); });
    themeMenu->addAction("Deep Violet", [this]() { emit themeChanged("violet"); });
    m_themeBtn->setMenu(themeMenu);
    layout->addWidget(m_themeBtn);

    m_panelBgBtn = new QPushButton("🌌", m_row1Widget);
    m_panelBgBtn->setFixedSize(26, 26);
    m_panelBgBtn->setToolTip("Panel Animation Background");
    auto* bgMenu = new QMenu(this);
    bgMenu->setStyleSheet("QMenu { background-color: #111827; color: #f3f4f6; border: 1px solid #374151; } QMenu::item:selected { background-color: #00d2ff; color: #0f172a; }");
    bgMenu->addAction("Cyber Grid", [this]() { emit panelBgChanged("cyber-grid"); });
    bgMenu->addAction("Procedural Bubbles", [this]() { emit panelBgChanged("bubbles"); });
    bgMenu->addAction("Gradient Pulse", [this]() { emit panelBgChanged("pulse"); });
    bgMenu->addAction("Static Glass", [this]() { emit panelBgChanged("static"); });
    m_panelBgBtn->setMenu(bgMenu);
    layout->addWidget(m_panelBgBtn);

    m_cursorSkinBtn = new QPushButton("🖱️", m_row1Widget);
    m_cursorSkinBtn->setFixedSize(26, 26);
    m_cursorSkinBtn->setToolTip("Cursor Skin");
    auto* cursorMenu = new QMenu(this);
    cursorMenu->setStyleSheet("QMenu { background-color: #111827; color: #f3f4f6; border: 1px solid #374151; } QMenu::item:selected { background-color: #00d2ff; color: #0f172a; }");
    cursorMenu->addAction("Cyberpunk Cyan", [this]() { emit cursorSkinChanged("cyan"); });
    cursorMenu->addAction("Neon Gold", [this]() { emit cursorSkinChanged("gold"); });
    cursorMenu->addAction("Minimal Glow", [this]() { emit cursorSkinChanged("glow"); });
    m_cursorSkinBtn->setMenu(cursorMenu);
    layout->addWidget(m_cursorSkinBtn);

    m_fullscreenBtn = new QPushButton("⛶", m_row1Widget);
    m_fullscreenBtn->setFixedSize(26, 26);
    m_fullscreenBtn->setToolTip("Fullscreen (F11)");
    connect(m_fullscreenBtn, &QPushButton::clicked, this, &AppHeader::fullscreenToggled);
    layout->addWidget(m_fullscreenBtn);

    m_reloadBtn = new QPushButton("🔄", m_row1Widget);
    m_reloadBtn->setFixedSize(26, 26);
    m_reloadBtn->setToolTip("Reload Project");
    connect(m_reloadBtn, &QPushButton::clicked, this, &AppHeader::reloadProjectRequested);
    layout->addWidget(m_reloadBtn);

    auto* sep2 = new QLabel("|", m_row1Widget);
    sep2->setStyleSheet("color: rgba(75, 85, 99, 0.6); font-size: 14px;");
    layout->addWidget(sep2);

    // PIN (Always on Top)
    m_pinBtn = new QPushButton("📌", m_row1Widget);
    m_pinBtn->setFixedSize(26, 26);
    m_pinBtn->setToolTip("PIN — Always on Top");
    connect(m_pinBtn, &QPushButton::clicked, this, &AppHeader::onPinClicked);
    layout->addWidget(m_pinBtn);

    // Window controls
    m_minBtn = new QPushButton("—", m_row1Widget);
    m_minBtn->setFixedSize(26, 26);
    connect(m_minBtn, &QPushButton::clicked, this, &AppHeader::minimizeRequested);
    layout->addWidget(m_minBtn);

    m_maxBtn = new QPushButton("▢", m_row1Widget);
    m_maxBtn->setFixedSize(26, 26);
    connect(m_maxBtn, &QPushButton::clicked, this, &AppHeader::maximizeRequested);
    layout->addWidget(m_maxBtn);

    m_closeBtn = new QPushButton("✕", m_row1Widget);
    m_closeBtn->setFixedSize(26, 26);
    m_closeBtn->setStyleSheet("QPushButton:hover { background: #ef4444; color: white; border-color: #ef4444; }");
    connect(m_closeBtn, &QPushButton::clicked, this, &AppHeader::closeRequested);
    layout->addWidget(m_closeBtn);

    m_mainLayout->addWidget(m_row1Widget);
}

void AppHeader::createRow2StatusLine() {
    m_row2Widget = new QWidget(this);
    m_row2Widget->setFixedHeight(28);
    auto* layout = new QHBoxLayout(m_row2Widget);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(8);

    // Realtime Section
    m_realtimeStatusBox = new QWidget(m_row2Widget);
    auto* rtLayout = new QHBoxLayout(m_realtimeStatusBox);
    rtLayout->setContentsMargins(8, 2, 8, 2);
    rtLayout->setSpacing(6);
    m_realtimeStatusBox->setStyleSheet("background: rgba(31, 41, 55, 0.6); border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px;");

    m_realtimePulseDot = new QLabel("⚡", m_realtimeStatusBox);
    m_realtimePulseDot->setStyleSheet("color: #00d2ff; font-weight: bold;");
    rtLayout->addWidget(m_realtimePulseDot);

    auto* rtTitle = new QLabel("<b style='color:#e5e7eb; font-size:11px;'>Generation (Queue)</b>", m_realtimeStatusBox);
    rtTitle->setTextFormat(Qt::RichText);
    rtLayout->addWidget(rtTitle);

    m_realtimeCountsLabel = new QLabel("Queue idle", m_realtimeStatusBox);
    m_realtimeCountsLabel->setStyleSheet("color: #9ca3af; font-size: 11px;");
    rtLayout->addWidget(m_realtimeCountsLabel);

    m_activeSnippetLabel = new QLabel("", m_realtimeStatusBox);
    m_activeSnippetLabel->setStyleSheet("color: #38bdf8; font-size: 11px; font-family: 'Consolas', monospace;");
    rtLayout->addWidget(m_activeSnippetLabel);

    layout->addWidget(m_realtimeStatusBox);

    // Batch API Section
    m_batchStatusBox = new QWidget(m_row2Widget);
    auto* batchLayout = new QHBoxLayout(m_batchStatusBox);
    batchLayout->setContentsMargins(8, 2, 8, 2);
    batchLayout->setSpacing(6);
    m_batchStatusBox->setStyleSheet("background: rgba(31, 41, 55, 0.6); border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px;");

    m_batchPulseDot = new QLabel("📦", m_batchStatusBox);
    batchLayout->addWidget(m_batchPulseDot);

    auto* batchTitle = new QLabel("<b style='color:#e5e7eb; font-size:11px;'>Deferred Batch API</b>", m_batchStatusBox);
    batchTitle->setTextFormat(Qt::RichText);
    batchLayout->addWidget(batchTitle);

    m_batchCountsLabel = new QLabel("No active batches", m_batchStatusBox);
    m_batchCountsLabel->setStyleSheet("color: #9ca3af; font-size: 11px;");
    batchLayout->addWidget(m_batchCountsLabel);

    m_pollBatchBtn = new QPushButton("🔄", m_batchStatusBox);
    m_pollBatchBtn->setFixedSize(20, 20);
    m_pollBatchBtn->setToolTip("Poll Batch Status on Server");
    connect(m_pollBatchBtn, &QPushButton::clicked, this, &AppHeader::pollBatchRequested);
    batchLayout->addWidget(m_pollBatchBtn);

    layout->addWidget(m_batchStatusBox);

    layout->addStretch();

    // Auto-Save Indicator
    m_autoSaveLabel = new QLabel("● Auto-save: 30s", m_row2Widget);
    m_autoSaveLabel->setStyleSheet("background: rgba(17, 24, 39, 0.7); color: #10b981; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 2px 8px; font-size: 10px; font-family: 'Consolas', monospace;");
    layout->addWidget(m_autoSaveLabel);

    m_mainLayout->addWidget(m_row2Widget);
}

void AppHeader::createRow3Toolbar() {
    m_row3Widget = new QWidget(this);
    m_row3Widget->setFixedHeight(36);
    auto* layout = new QHBoxLayout(m_row3Widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    m_collapseToolbarBtn = new QPushButton("⮌", m_row3Widget);
    m_collapseToolbarBtn->setFixedSize(26, 26);
    m_collapseToolbarBtn->setToolTip("Expand / Collapse Toolbar");
    connect(m_collapseToolbarBtn, &QPushButton::clicked, this, [this]() {
        m_isToolbarCollapsed = !m_isToolbarCollapsed;
        m_collapseToolbarBtn->setText(m_isToolbarCollapsed ? "⮎" : "⮌");
        m_homeBtn->setVisible(!m_isToolbarCollapsed);
        m_resetCanvasBtn->setVisible(!m_isToolbarCollapsed);
        m_clearCanvasBtn->setVisible(!m_isToolbarCollapsed);
    });
    layout->addWidget(m_collapseToolbarBtn);

    m_homeBtn = new QPushButton("🏠", m_row3Widget);
    m_homeBtn->setFixedSize(26, 26);
    m_homeBtn->setToolTip("Home / Welcome Screen");
    connect(m_homeBtn, &QPushButton::clicked, this, &AppHeader::homeRequested);
    layout->addWidget(m_homeBtn);

    m_resetCanvasBtn = new QPushButton("⟳", m_row3Widget);
    m_resetCanvasBtn->setFixedSize(26, 26);
    m_resetCanvasBtn->setToolTip("Reset Canvas View");
    connect(m_resetCanvasBtn, &QPushButton::clicked, this, &AppHeader::resetCanvasRequested);
    layout->addWidget(m_resetCanvasBtn);

    m_clearCanvasBtn = new QPushButton("🗑️", m_row3Widget);
    m_clearCanvasBtn->setFixedSize(26, 26);
    m_clearCanvasBtn->setToolTip("Clear Canvas Content");
    m_clearCanvasBtn->setStyleSheet("QPushButton:hover { background: #ef4444; color: white; border-color: #ef4444; }");
    connect(m_clearCanvasBtn, &QPushButton::clicked, this, &AppHeader::clearCanvasRequested);
    layout->addWidget(m_clearCanvasBtn);

    // Multi-project TabsBar
    m_tabsBar = new TabsBar(m_row3Widget);
    layout->addWidget(m_tabsBar);

    // Toast Notification Label (Centered floating)
    m_toastNotificationLabel = new QLabel("", m_row3Widget);
    m_toastNotificationLabel->setVisible(false);
    m_toastNotificationLabel->setStyleSheet("background: rgba(14, 165, 233, 0.2); color: #38bdf8; border: 1px solid #0284c7; border-radius: 4px; padding: 2px 10px; font-size: 11px;");
    layout->addWidget(m_toastNotificationLabel);

    layout->addStretch();

    // Telemetry: System Status
    m_systemStatusLabel = new QLabel("System: Ready", m_row3Widget);
    m_systemStatusLabel->setStyleSheet("background: rgba(31, 41, 55, 0.7); color: #10b981; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 3px 8px; font-size: 11px; font-weight: bold;");
    layout->addWidget(m_systemStatusLabel);

    // Telemetry: Execution Time
    m_timerDisplayLabel = new QLabel("0.00s", m_row3Widget);
    m_timerDisplayLabel->setStyleSheet("background: rgba(31, 41, 55, 0.7); color: #f3f4f6; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 3px 8px; font-size: 11px; font-family: 'Consolas', monospace; font-weight: bold;");
    layout->addWidget(m_timerDisplayLabel);

    // Telemetry: Live FPS
    m_fpsDisplayLabel = new QLabel("60 FPS", m_row3Widget);
    m_fpsDisplayLabel->setStyleSheet("background: rgba(31, 41, 55, 0.7); color: #00d2ff; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 3px 8px; font-size: 11px; font-family: 'Consolas', monospace; font-weight: bold;");
    layout->addWidget(m_fpsDisplayLabel);

    // Debug Console Button
    m_debugConsoleBtn = new QPushButton("⚡ Console", m_row3Widget);
    m_debugConsoleBtn->setFixedHeight(26);
    m_debugConsoleBtn->setToolTip("Open Debug Console Log");
    connect(m_debugConsoleBtn, &QPushButton::clicked, this, &AppHeader::debugConsoleRequested);
    layout->addWidget(m_debugConsoleBtn);

    m_mainLayout->addWidget(m_row3Widget);
}

void AppHeader::onModePillClicked() {
    m_isBatchMode = !m_isBatchMode;
    if (m_isBatchMode) {
        m_modePillBtn->setText("📦 Batch API (-50%)   [Queued]");
        m_modePillBtn->setStyleSheet(
            "QPushButton { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #4338ca, stop:1 #6366f1); color: #ffffff; border: 1px solid #818cf8; border-radius: 13px; padding: 0 12px; font-size: 11px; font-weight: bold; }"
            "QPushButton:hover { border-color: #c7d2fe; }"
        );
    } else {
        m_modePillBtn->setText("⚡ Realtime Direct   [Direct]");
        m_modePillBtn->setStyleSheet(
            "QPushButton { background: rgba(3, 7, 18, 0.85); color: #e5e7eb; border: 1px solid rgba(75, 85, 99, 0.5); border-radius: 13px; padding: 0 12px; font-size: 11px; font-weight: 600; }"
            "QPushButton:hover { background: rgba(17, 24, 39, 0.95); border-color: #00d2ff; }"
        );
    }
    emit batchModeToggled(m_isBatchMode);
}

void AppHeader::onPinClicked() {
    m_isAlwaysOnTop = !m_isAlwaysOnTop;
    if (m_isAlwaysOnTop) {
        m_pinBtn->setStyleSheet("background: rgba(6, 182, 212, 0.3); color: #00d2ff; border: 1px solid #00d2ff;");
        showToast("Window Pinned Always on Top", "info");
    } else {
        m_pinBtn->setStyleSheet("");
        showToast("Window Unpinned", "info");
    }
    emit alwaysOnTopToggled(m_isAlwaysOnTop);
}

void AppHeader::onStatusLineToggleClicked() {
    m_isStatusLineOpen = !m_isStatusLineOpen;
    m_row2Widget->setVisible(m_isStatusLineOpen);
    emit statusLineToggleRequested(m_isStatusLineOpen);
}

void AppHeader::setFps(int fps) {
    if (m_fpsDisplayLabel) {
        m_fpsDisplayLabel->setText(QString("%1 FPS").arg(fps));
    }
}

void AppHeader::setSystemStatus(const QString& status, bool isProcessing) {
    if (!m_systemStatusLabel) return;
    if (isProcessing) {
        m_systemStatusLabel->setText("System: " + status);
        m_systemStatusLabel->setStyleSheet("background: rgba(2, 132, 199, 0.3); color: #38bdf8; border: 1px solid #38bdf8; border-radius: 4px; padding: 3px 8px; font-size: 11px; font-weight: bold;");
    } else {
        m_systemStatusLabel->setText("System: " + status);
        m_systemStatusLabel->setStyleSheet("background: rgba(31, 41, 55, 0.7); color: #10b981; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 3px 8px; font-size: 11px; font-weight: bold;");
    }
}

void AppHeader::setAutoSaveCountdown(int seconds) {
    if (!m_autoSaveLabel) return;
    if (seconds <= 0) {
        m_autoSaveLabel->setText("● Saved");
        m_autoSaveLabel->setStyleSheet("background: rgba(17, 24, 39, 0.7); color: #10b981; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 2px 8px; font-size: 10px; font-family: 'Consolas', monospace;");
    } else {
        m_autoSaveLabel->setText(QString("● Auto-save: %1s").arg(seconds));
        m_autoSaveLabel->setStyleSheet("background: rgba(17, 24, 39, 0.7); color: #9ca3af; border: 1px solid rgba(75, 85, 99, 0.4); border-radius: 4px; padding: 2px 8px; font-size: 10px; font-family: 'Consolas', monospace;");
    }
}

void AppHeader::setTaskQueueStats(int running, int queued, int completed, int failed, const QString& activeSnippet) {
    if (m_realtimeCountsLabel) {
        if (running == 0 && queued == 0 && completed == 0 && failed == 0) {
            m_realtimeCountsLabel->setText("Queue idle");
        } else {
            m_realtimeCountsLabel->setText(QString("%1 running | %2 queued | %3 done | %4 failed")
                                            .arg(running).arg(queued).arg(completed).arg(failed));
        }
    }
    if (m_activeSnippetLabel) {
        m_activeSnippetLabel->setText(activeSnippet);
    }
}

void AppHeader::setBatchStats(int activeJobs, int totalItems, int readyDownloads) {
    if (m_batchCountsLabel) {
        if (activeJobs == 0 && readyDownloads == 0) {
            m_batchCountsLabel->setText("No active batches");
        } else {
            m_batchCountsLabel->setText(QString("%1 jobs (%2 frames) | %3 ready to download")
                                            .arg(activeJobs).arg(totalItems).arg(readyDownloads));
        }
    }
}

void AppHeader::startExecutionTimer() {
    m_executionTimer.restart();
    m_isTimerRunning = true;
    m_timerRefresh.start();
    updateTimerDisplay();
}

void AppHeader::stopExecutionTimer() {
    m_isTimerRunning = false;
    m_timerRefresh.stop();
    updateTimerDisplay();
}

void AppHeader::resetExecutionTimer() {
    m_isTimerRunning = false;
    m_timerRefresh.stop();
    if (m_timerDisplayLabel) {
        m_timerDisplayLabel->setText("0.00s");
    }
}

void AppHeader::updateTimerDisplay() {
    if (!m_timerDisplayLabel) return;
    qint64 ms = m_isTimerRunning ? m_executionTimer.elapsed() : 0;
    double sec = ms / 1000.0;
    m_timerDisplayLabel->setText(QString("%1s").arg(sec, 0, 'f', 2));
}

void AppHeader::showToast(const QString& message, const QString& type) {
    if (!m_toastNotificationLabel) return;
    m_toastNotificationLabel->setText(message);
    if (type == "error") {
        m_toastNotificationLabel->setStyleSheet("background: rgba(239, 68, 68, 0.2); color: #f87171; border: 1px solid #ef4444; border-radius: 4px; padding: 2px 10px; font-size: 11px;");
    } else if (type == "success") {
        m_toastNotificationLabel->setStyleSheet("background: rgba(16, 185, 129, 0.2); color: #34d399; border: 1px solid #10b981; border-radius: 4px; padding: 2px 10px; font-size: 11px;");
    } else {
        m_toastNotificationLabel->setStyleSheet("background: rgba(14, 165, 233, 0.2); color: #38bdf8; border: 1px solid #0284c7; border-radius: 4px; padding: 2px 10px; font-size: 11px;");
    }
    m_toastNotificationLabel->setVisible(true);
    m_toastTimer.start(3500);
}

void AppHeader::onToastTimeout() {
    if (m_toastNotificationLabel) {
        m_toastNotificationLabel->setVisible(false);
    }
}

} // namespace UI
