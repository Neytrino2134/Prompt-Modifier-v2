#include "TrayManager.h"
#include <QSignalBlocker>
#include "MainWindow.h"
#include "MainWindowUiTypes.h"

#include <QApplication>
#include <QSettings>
#include <QDesktopServices>
#include <QUrl>
#include <QStandardPaths>
#include <QDir>
#include <QMessageBox>
#include <QCheckBox>
#include <QIcon>
#include <QPixmap>
#include <QFileInfo>

namespace App {

TrayManager::TrayManager(MainWindow *mainWindow, QObject *parent)
    : QObject(parent), m_mainWindow(mainWindow) {
    loadSettings();

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_trayIcon = std::make_unique<QSystemTrayIcon>(this);

        // Load tray icon with fallbacks
        QIcon icon(":/icons/tray-icon.png");
        if (icon.isNull()) {
            icon = QIcon(":/icons/tray-icon-16.png");
        }
        if (icon.isNull()) {
            icon = QIcon(":/icons/icon.png");
        }
        if (icon.isNull()) {
            QString appDir = QApplication::applicationDirPath();
            if (QFileInfo::exists(appDir + "/resources/tray-icon.png")) {
                icon = QIcon(appDir + "/resources/tray-icon.png");
            } else if (QFileInfo::exists("resources/tray-icon.png")) {
                icon = QIcon("resources/tray-icon.png");
            } else if (QFileInfo::exists("resources/icon.ico")) {
                icon = QIcon("resources/icon.ico");
            }
        }
        m_trayIcon->setIcon(icon);
        m_trayIcon->setToolTip("Prompt Modifier — Нейросетевой редактор промптов");

        createMenu();

        connect(m_trayIcon.get(), &QSystemTrayIcon::activated, this, &TrayManager::onTrayActivated);
        connect(m_trayMenu, &QMenu::aboutToShow, this, &TrayManager::onAboutToShowMenu);

        m_trayIcon->show();
    }
}

bool TrayManager::isTrayAvailable() const {
    return m_trayIcon != nullptr && QSystemTrayIcon::isSystemTrayAvailable();
}

void TrayManager::showTrayIcon() {
    if (m_trayIcon) {
        m_trayIcon->show();
    }
}

void TrayManager::hideTrayIcon() {
    if (m_trayIcon) {
        m_trayIcon->hide();
    }
}

void TrayManager::showMessage(const QString &title, const QString &message, QSystemTrayIcon::MessageIcon icon,
                              int msecs) {
    if (m_trayIcon && m_trayIcon->isVisible()) {
        m_trayIcon->showMessage(title, message, icon, msecs);
    }
}

void TrayManager::updateTooltip(const QString &extraStatus) {
    if (!m_trayIcon)
        return;
    QString tip = "Prompt Modifier — Нейросетевой редактор промптов";
    if (!extraStatus.isEmpty()) {
        tip += "\n" + extraStatus;
    }
    m_trayIcon->setToolTip(tip);
}

void TrayManager::loadSettings() {
    QSettings s("PromptModifier2", "PromptModifierApp");
    QString closeStr = s.value("tray/close_action", "ask").toString();
    if (closeStr == "tray")
        m_settings.closeAction = CloseAction::Tray;
    else if (closeStr == "quit")
        m_settings.closeAction = CloseAction::Quit;
    else
        m_settings.closeAction = CloseAction::Ask;

    QString minStr = s.value("tray/minimize_action", "taskbar").toString();
    if (minStr == "tray")
        m_settings.minimizeAction = MinimizeAction::Tray;
    else
        m_settings.minimizeAction = MinimizeAction::Taskbar;

    m_settings.minimizeToTrayOnClose =
        s.value("tray/minimize_to_tray_on_close", m_settings.closeAction == CloseAction::Tray).toBool();
    m_settings.minimizeToTrayOnMinimize =
        s.value("tray/minimize_to_tray_on_minimize", m_settings.minimizeAction == MinimizeAction::Tray)
            .toBool();
}

void TrayManager::saveSettings() {
    QSettings s("PromptModifier2", "PromptModifierApp");
    QString closeStr = "ask";
    if (m_settings.closeAction == CloseAction::Tray)
        closeStr = "tray";
    else if (m_settings.closeAction == CloseAction::Quit)
        closeStr = "quit";

    QString minStr = (m_settings.minimizeAction == MinimizeAction::Tray) ? "tray" : "taskbar";

    s.setValue("tray/close_action", closeStr);
    s.setValue("tray/minimize_action", minStr);
    s.setValue("tray/minimize_to_tray_on_close", m_settings.minimizeToTrayOnClose);
    s.setValue("tray/minimize_to_tray_on_minimize", m_settings.minimizeToTrayOnMinimize);
}

void TrayManager::setSettings(const TraySettings &settings) {
    m_settings = settings;
    saveSettings();
    syncMenuStates();
    emit settingsChanged(m_settings);
}

void TrayManager::createMenu() {
    m_trayMenu = new QMenu();
    m_trayMenu->setStyleSheet("QMenu {"
                              "  background-color: #111827;"
                              "  color: #e2e8f0;"
                              "  border: 1px solid #28374d;"
                              "  padding: 6px 4px;"
                              "  font-size: 12px;"
                              "  border-radius: 8px;"
                              "}"
                              "QMenu::item {"
                              "  padding: 6px 24px 6px 12px;"
                              "  border-radius: 4px;"
                              "  margin: 1px 2px;"
                              "}"
                              "QMenu::item:selected {"
                              "  background-color: #0284c7;"
                              "  color: #ffffff;"
                              "}"
                              "QMenu::item:disabled {"
                              "  color: #94a3b8;"
                              "  font-weight: bold;"
                              "  padding-left: 12px;"
                              "}"
                              "QMenu::separator {"
                              "  height: 1px;"
                              "  background: rgba(255, 255, 255, 0.12);"
                              "  margin: 4px 2px;"
                              "}");

    createActions();
    m_trayIcon->setContextMenu(m_trayMenu);
}

void TrayManager::createActions() {
    // Title Action (disabled header)
    m_titleAction = m_trayMenu->addAction("✨ Prompt Modifier 2");
    m_titleAction->setEnabled(false);
    m_trayMenu->addSeparator();

    // Toggle visibility action
    m_toggleVisibilityAction =
        m_trayMenu->addAction("Показать Prompt Modifier", this, &TrayManager::toggleWindowVisibility);

    auto *screenshot = m_trayMenu->addAction("Скриншот области (Ctrl + Print Screen)");
    screenshot->setObjectName("trayScreenCapture");
    screenshot->setParent(this);
    connect(screenshot, &QAction::triggered, this, &TrayManager::screenCaptureRequested);

    auto *hub = m_trayMenu->addAction("HUB буфера обмена (Alt + Shift + V)");
    hub->setObjectName("trayClipboardHub");
    hub->setParent(this);
    connect(hub, &QAction::triggered, this, &TrayManager::clipboardHubRequested);

    // Maximize action
    m_maximizeAction = m_trayMenu->addAction("Развернуть на весь экран", [this]() {
        if (m_mainWindow) {
            bringWindowToFront();
            m_mainWindow->showMaximized();
        }
    });

    // Always on top action
    m_alwaysOnTopAction = m_trayMenu->addAction("Поверх всех окон (PIN)");
    m_alwaysOnTopAction->setCheckable(true);
    m_alwaysOnTopAction->setObjectName("trayAlwaysOnTop");
    m_alwaysOnTopAction->setParent(this);
    connect(m_alwaysOnTopAction, &QAction::toggled, [this](bool checked) {
        if (m_mainWindow) {
            m_mainWindow->setAlwaysOnTop(checked);
        }
    });

    m_trayMenu->addSeparator();

    // Quick Actions Submenu
    m_quickActionsMenu = m_trayMenu->addMenu("⚡ Быстрые действия");
    m_quickActionsMenu->setStyleSheet(m_trayMenu->styleSheet());

    m_newTabAction = m_quickActionsMenu->addAction("➕ Новый холст", [this]() {
        bringWindowToFront();
        emit newTabRequested();
    });

    m_openSettingsAction = m_quickActionsMenu->addAction("⚙️ Настройки приложения", [this]() {
        bringWindowToFront();
        emit openSettingsRequested();
    });

    m_openAutosaveAction = m_quickActionsMenu->addAction("📁 Открыть папку автосохранений", [this]() {
        QString autoDir =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/PromptModifier2/Autosave";
        QDir().mkpath(autoDir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(autoDir));
    });

    m_reloadCanvasAction = m_quickActionsMenu->addAction("🔄 Очистить / сбросить холст", [this]() {
        bringWindowToFront();
        emit clearCanvasRequested();
    });

    // Behavior Submenu
    m_behaviorMenu = m_trayMenu->addMenu("⚙️ Поведение трея");
    m_behaviorMenu->setStyleSheet(m_trayMenu->styleSheet());

    // Close action submenu
    m_closeActionSubmenu = m_behaviorMenu->addMenu("Действие при закрытии (крестик)");
    m_closeActionSubmenu->setStyleSheet(m_trayMenu->styleSheet());
    m_closeActionGroup = new QActionGroup(this);
    m_closeActionGroup->setExclusive(true);

    m_closeAskAction = m_closeActionSubmenu->addAction("Спрашивать действие (Диалог)");
    m_closeAskAction->setCheckable(true);
    m_closeActionGroup->addAction(m_closeAskAction);

    m_closeTrayAction = m_closeActionSubmenu->addAction("Сворачивать в трей");
    m_closeTrayAction->setCheckable(true);
    m_closeActionGroup->addAction(m_closeTrayAction);

    m_closeQuitAction = m_closeActionSubmenu->addAction("Закрывать приложение");
    m_closeQuitAction->setCheckable(true);
    m_closeActionGroup->addAction(m_closeQuitAction);

    connect(m_closeAskAction, &QAction::triggered, [this]() {
        m_settings.closeAction = CloseAction::Ask;
        m_settings.minimizeToTrayOnClose = false;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    connect(m_closeTrayAction, &QAction::triggered, [this]() {
        m_settings.closeAction = CloseAction::Tray;
        m_settings.minimizeToTrayOnClose = true;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    connect(m_closeQuitAction, &QAction::triggered, [this]() {
        m_settings.closeAction = CloseAction::Quit;
        m_settings.minimizeToTrayOnClose = false;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    // Minimize action submenu
    m_minActionSubmenu = m_behaviorMenu->addMenu("Действие при сворачивании окна");
    m_minActionSubmenu->setStyleSheet(m_trayMenu->styleSheet());
    m_minActionGroup = new QActionGroup(this);
    m_minActionGroup->setExclusive(true);

    m_minTaskbarAction = m_minActionSubmenu->addAction("Сворачивать на панель задач");
    m_minTaskbarAction->setCheckable(true);
    m_minActionGroup->addAction(m_minTaskbarAction);

    m_minTrayAction = m_minActionSubmenu->addAction("Сворачивать в трей");
    m_minTrayAction->setCheckable(true);
    m_minActionGroup->addAction(m_minTrayAction);

    connect(m_minTaskbarAction, &QAction::triggered, [this]() {
        m_settings.minimizeAction = MinimizeAction::Taskbar;
        m_settings.minimizeToTrayOnMinimize = false;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    connect(m_minTrayAction, &QAction::triggered, [this]() {
        m_settings.minimizeAction = MinimizeAction::Tray;
        m_settings.minimizeToTrayOnMinimize = true;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    m_behaviorMenu->addSeparator();

    // Checkbox toggles
    m_minimizeOnCloseCheckAction = m_behaviorMenu->addAction("Сворачивать в трей при закрытии");
    m_minimizeOnCloseCheckAction->setCheckable(true);
    connect(m_minimizeOnCloseCheckAction, &QAction::toggled, [this](bool checked) {
        m_settings.minimizeToTrayOnClose = checked;
        m_settings.closeAction = checked ? CloseAction::Tray : CloseAction::Ask;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    m_minimizeOnMinimizeCheckAction = m_behaviorMenu->addAction("Сворачивать в трей при сворачивании");
    m_minimizeOnMinimizeCheckAction->setCheckable(true);
    connect(m_minimizeOnMinimizeCheckAction, &QAction::toggled, [this](bool checked) {
        m_settings.minimizeToTrayOnMinimize = checked;
        m_settings.minimizeAction = checked ? MinimizeAction::Tray : MinimizeAction::Taskbar;
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    });

    m_trayMenu->addSeparator();

    // Exit Action
    m_exitAction = m_trayMenu->addAction("💾 Сохранить и выйти", [this]() { emit saveAndExitRequested(); });

    syncMenuStates();
}

void TrayManager::syncMenuStates() {
    if (m_closeAskAction)
        m_closeAskAction->setChecked(m_settings.closeAction == CloseAction::Ask);
    if (m_closeTrayAction)
        m_closeTrayAction->setChecked(m_settings.closeAction == CloseAction::Tray);
    if (m_closeQuitAction)
        m_closeQuitAction->setChecked(m_settings.closeAction == CloseAction::Quit);

    if (m_minTaskbarAction)
        m_minTaskbarAction->setChecked(m_settings.minimizeAction == MinimizeAction::Taskbar);
    if (m_minTrayAction)
        m_minTrayAction->setChecked(m_settings.minimizeAction == MinimizeAction::Tray);

    if (m_minimizeOnCloseCheckAction)
        m_minimizeOnCloseCheckAction->setChecked(m_settings.minimizeToTrayOnClose);
    if (m_minimizeOnMinimizeCheckAction)
        m_minimizeOnMinimizeCheckAction->setChecked(m_settings.minimizeToTrayOnMinimize);
}

void TrayManager::onAboutToShowMenu() {
    if (!m_mainWindow)
        return;

    bool isVis = m_mainWindow->isVisible() && !m_mainWindow->isMinimized();
    if (m_toggleVisibilityAction) {
        m_toggleVisibilityAction->setText(isVis ? "Скрыть в трей" : "Показать Prompt Modifier");
    }

    if (m_alwaysOnTopAction) {
        setAlwaysOnTopState(m_mainWindow->isAlwaysOnTop());
    }

    syncMenuStates();
}

void TrayManager::setAlwaysOnTopState(bool pinned) {
    if (m_alwaysOnTopAction) {
        const QSignalBlocker block(m_alwaysOnTopAction);
        m_alwaysOnTopAction->setChecked(pinned);
    }
}

void TrayManager::onTrayActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::Trigger) { // Single Left Click
        toggleWindowVisibility();
    } else if (reason == QSystemTrayIcon::DoubleClick) {
        bringWindowToFront();
    }
}

void TrayManager::toggleWindowVisibility() {
    if (!m_mainWindow)
        return;

    if (m_mainWindow->isVisible() && !m_mainWindow->isMinimized()) {
        m_mainWindow->hide();
    } else {
        bringWindowToFront();
    }
}

void TrayManager::bringWindowToFront() {
    if (!m_mainWindow)
        return;

    if (m_mainWindow->isMinimized()) {
        m_mainWindow->setWindowState(m_mainWindow->windowState() & ~Qt::WindowMinimized);
    }
    m_mainWindow->show();
    m_mainWindow->raise();
    m_mainWindow->activateWindow();
}

bool TrayManager::handleCloseEvent() {
    if (m_settings.closeAction == CloseAction::Tray || m_settings.minimizeToTrayOnClose) {
        if (m_mainWindow) {
            m_mainWindow->hide();
            showMessage("Prompt Modifier", "Приложение свернуто в системный трей.",
                        QSystemTrayIcon::Information, 2000);
        }
        return true; // Handled (ignored close)
    }

    if (m_settings.closeAction == CloseAction::Quit) {
        return false; // Let normal close proceed
    }

    // Ask Dialog
    QMessageBox msgBox(m_mainWindow);
    msgBox.setWindowTitle("Prompt Modifier — Закрытие");
    msgBox.setText("<b>Что вы хотите сделать при закрытии окна?</b>");
    msgBox.setInformativeText("Вы можете свернуть окно в трей или полностью закрыть приложение.");
    msgBox.setIcon(QMessageBox::Question);

    QPushButton *trayBtn = msgBox.addButton("Свернуть в трей", QMessageBox::AcceptRole);
    QPushButton *quitBtn = msgBox.addButton("Закрыть приложение", QMessageBox::DestructiveRole);
    QPushButton *cancelBtn = msgBox.addButton("Отмена", QMessageBox::RejectRole);
    msgBox.setDefaultButton(trayBtn);

    QCheckBox *rememberCheck = new QCheckBox("Запомнить мой выбор", &msgBox);
    msgBox.setCheckBox(rememberCheck);

    msgBox.setStyleSheet(
        "QMessageBox { background-color: #111827; color: #f1f5f9; }"
        "QLabel { color: #f1f5f9; font-size: 13px; }"
        "QCheckBox { color: #cbd5e1; font-size: 12px; margin-top: 8px; }"
        "QPushButton {"
        "  background-color: #1e293b; color: #e2e8f0; border: 1px solid #334155;"
        "  border-radius: 6px; padding: 6px 14px; font-weight: 500;"
        "}"
        "QPushButton:hover { background-color: #0284c7; color: #ffffff; border-color: transparent; }"
        "QPushButton:pressed { background-color: #0369a1; }");

    msgBox.exec();

    if (msgBox.clickedButton() == cancelBtn) {
        return true; // Cancel close
    }

    if (rememberCheck->isChecked()) {
        if (msgBox.clickedButton() == trayBtn) {
            m_settings.closeAction = CloseAction::Tray;
            m_settings.minimizeToTrayOnClose = true;
        } else if (msgBox.clickedButton() == quitBtn) {
            m_settings.closeAction = CloseAction::Quit;
            m_settings.minimizeToTrayOnClose = false;
        }
        saveSettings();
        syncMenuStates();
        emit settingsChanged(m_settings);
    }

    if (msgBox.clickedButton() == trayBtn) {
        if (m_mainWindow) {
            m_mainWindow->hide();
            showMessage("Prompt Modifier", "Приложение свернуто в системный трей.",
                        QSystemTrayIcon::Information, 2000);
        }
        return true; // Handled
    }

    return false; // Proceed with normal quit
}

void TrayManager::handleMinimizeEvent() {
    if (m_settings.minimizeAction == MinimizeAction::Tray || m_settings.minimizeToTrayOnMinimize) {
        if (m_mainWindow && !m_mainWindow->isHidden()) {
            m_mainWindow->hide();
        }
    }
}

} // namespace App
