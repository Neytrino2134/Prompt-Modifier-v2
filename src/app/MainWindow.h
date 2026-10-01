#pragma once

#include <QMainWindow>
#include <QLabel>
#include "../canvas/CanvasWidget.h"

namespace App {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override = default;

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
    void onShowHelp();
    void updateStatusInfo();

private:
    void setupUI();
    void createMenus();
    void applyDarkTheme();

    UI::CanvasWidget* m_canvasWidget{nullptr};
    QLabel* m_statusLabel{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QLabel* m_entityCountLabel{nullptr};
};

} // namespace App
