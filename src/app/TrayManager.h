#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QAction>
#include <QActionGroup>
#include <QString>
#include <memory>

namespace App {

class MainWindow;

enum class CloseAction {
    Ask,
    Tray,
    Quit
};

enum class MinimizeAction {
    Taskbar,
    Tray
};

struct TraySettings {
    CloseAction closeAction{CloseAction::Ask};
    MinimizeAction minimizeAction{MinimizeAction::Taskbar};
    bool minimizeToTrayOnClose{false};
    bool minimizeToTrayOnMinimize{false};
};

class TrayManager : public QObject {
    Q_OBJECT

public:
    explicit TrayManager(MainWindow* mainWindow, QObject* parent = nullptr);
    ~TrayManager() override = default;

    bool isTrayAvailable() const;
    void showTrayIcon();
    void hideTrayIcon();

    const TraySettings& settings() const { return m_settings; }
    void setSettings(const TraySettings& settings);

    void loadSettings();
    void saveSettings();

    void showMessage(const QString& title, const QString& message,
                     QSystemTrayIcon::MessageIcon icon = QSystemTrayIcon::Information,
                     int msecs = 3000);

    void setAlwaysOnTopState(bool pinned);
    void updateTrayMenu();
    void updateTooltip(const QString& extraStatus = QString());

    bool handleCloseEvent();
    void handleMinimizeEvent();

signals:
    void settingsChanged(const TraySettings& settings);
    void newTabRequested();
    void screenCaptureRequested();
    void clipboardHubRequested();
    void openSettingsRequested();
    void clearCanvasRequested();
    void saveAndExitRequested();

public slots:
    void toggleWindowVisibility();
    void bringWindowToFront();

private slots:
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void onAboutToShowMenu();

private:
    void createActions();
    void createMenu();
    void syncMenuStates();

    MainWindow* m_mainWindow{nullptr};
    std::unique_ptr<QSystemTrayIcon> m_trayIcon;
    QMenu* m_trayMenu{nullptr};

    // Tray Menu Actions
    QAction* m_titleAction{nullptr};
    QAction* m_toggleVisibilityAction{nullptr};
    QAction* m_maximizeAction{nullptr};
    QAction* m_alwaysOnTopAction{nullptr};

    // Quick Actions Submenu
    QMenu* m_quickActionsMenu{nullptr};
    QAction* m_newTabAction{nullptr};
    QAction* m_openSettingsAction{nullptr};
    QAction* m_openAutosaveAction{nullptr};
    QAction* m_reloadCanvasAction{nullptr};

    // Tray Behavior Submenu
    QMenu* m_behaviorMenu{nullptr};
    QMenu* m_closeActionSubmenu{nullptr};
    QActionGroup* m_closeActionGroup{nullptr};
    QAction* m_closeAskAction{nullptr};
    QAction* m_closeTrayAction{nullptr};
    QAction* m_closeQuitAction{nullptr};

    QMenu* m_minActionSubmenu{nullptr};
    QActionGroup* m_minActionGroup{nullptr};
    QAction* m_minTaskbarAction{nullptr};
    QAction* m_minTrayAction{nullptr};

    QAction* m_minimizeOnCloseCheckAction{nullptr};
    QAction* m_minimizeOnMinimizeCheckAction{nullptr};

    // Exit
    QAction* m_exitAction{nullptr};

    TraySettings m_settings;
};

} // namespace App
