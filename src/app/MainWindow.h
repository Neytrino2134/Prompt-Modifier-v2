#pragma once

#include <QMainWindow>
#include <QLabel>
#include "../canvas/CanvasWidget.h"
#include "LeftToolsPanel.h"
#include "BottomNodeDock.h"
#include "ViewControlsBar.h"
#include "AppHeader.h"

namespace App {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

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

private:
    void setupUI();
    void createMenus();
    void applyDarkTheme();
    void repositionOverlayPanels();

    UI::AppHeader* m_appHeader{nullptr};
    UI::CanvasWidget* m_canvasWidget{nullptr};
    UI::LeftToolsPanel* m_leftToolsPanel{nullptr};
    UI::BottomNodeDock* m_bottomNodeDock{nullptr};
    UI::ViewControlsBar* m_viewControlsBar{nullptr};

    QLabel* m_statusLabel{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QLabel* m_entityCountLabel{nullptr};
};

} // namespace App
