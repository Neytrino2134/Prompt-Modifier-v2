#pragma once

#include <QMainWindow>
#include <QMenuBar>
#include <QLabel>
#include "../canvas/CanvasWidget.h"
#include "LeftToolsPanel.h"
#include "BottomNodeDock.h"
#include "ViewControlsBar.h"
#include "AppHeader.h"
#include "QuickSearchOverlay.h"
#include "BottomMediaDock.h"
#include "DebugConsolePanel.h"
#include "TrayManager.h"

namespace App {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    bool verifyNativeWorkspace(QString* error);
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

    TrayManager* trayManager() const { return m_trayManager.get(); }

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;

public slots:
    void toggleFullScreenMode();

private slots:
    void onOpenProject();
    void onSaveProject();
    void onImportImages();
    void onClearCanvas();
    void onFrameAll();
    void onResetZoom();
    void onZoomIn();
    void onZoomOut();
    void onSpawnBenchmark(int count);
    void onOpenApiKeySettings();
    void onShowHelp();
    void updateStatusInfo();

    void onExportCanvasImage();
    void onAutosaveTick();
    void onTabSwitched(const QString& tabId);
    void onTabAdded();
    void onTabClosed(const QString& tabId);
    void onTabRenamed(const QString& tabId, const QString& newName);

private:
    QByteArray serializeWorkspace() const;
    bool loadWorkspace(const QByteArray& data);
    void applyImageResult(const QString& document, quint64 nodeId, int frame, const QString& path, const QString& token);
    void restoreBatchResults();
    void restoreActiveGenerationState();
    bool loadReactProject(const QByteArray& data);
    QString m_projectPath;
    void setupUI();
    void createMenus();
    void applyDarkTheme();
    void repositionOverlayPanels();
    void updateBorderHover(bool hovered);

    bool m_isBorderHovered{false};
    bool m_wasMaximizedBeforeFullScreen{false};

    struct TabState {
        QString id;
        QString name;
        QString filePath;
        QByteArray data;
        bool isModified{false};
    };
    std::unordered_map<QString, TabState> m_tabStates;
    QString m_activeTabId{"tab_main"};
    int m_tabCounter{2};
    QTimer m_autosaveTimer;

    QWidget* m_centralContainer{nullptr};
    UI::AppHeader* m_appHeader{nullptr};
    QMenuBar* m_customMenuBar{nullptr};
    UI::CanvasWidget* m_canvasWidget{nullptr};
    UI::LeftToolsPanel* m_leftToolsPanel{nullptr};
    UI::BottomNodeDock* m_bottomNodeDock{nullptr};
    UI::ViewControlsBar* m_viewControlsBar{nullptr};
    UI::QuickSearchOverlay* m_quickSearchOverlay{nullptr};
    UI::BottomMediaDock* m_bottomMediaDock{nullptr};
    UI::DebugConsolePanel* m_debugConsolePanel{nullptr};

    QWidget* m_canvasStatusHud{nullptr};
    QLabel* m_statusLabel{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QLabel* m_entityCountLabel{nullptr};

    std::unique_ptr<TrayManager> m_trayManager;
};

} // namespace App
