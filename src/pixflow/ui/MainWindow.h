#pragma once

#include <QMainWindow>
#include <QTabBar>
#include <QButtonGroup>
#include <QToolButton>
#include <QSlider>
#include <QLabel>
#include <QSystemTrayIcon>
#include <memory>
#include <map>

#include "../document/DocumentManager.h"
#include "../tools/ToolManager.h"
#include "../canvas/CanvasWidget.h"
#include "../capture/CaptureOverlayWidget.h"
#include "../storage/AutosaveManager.h"
#include "../hotkeys/HotkeyManager.h"
#include "ToolOptionsBar.h"
#include "FloatingQuickToolbar.h"
#include "LayersPanel.h"
#include "PropertiesPanel.h"

namespace QuickCanvas {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
    QImage compositeImage() const;
    void openViewer(const QImage& image, const QString& title);
    void replaceActiveImage(const QImage& image);
    DocumentManager& documents() { return m_docManager; }

signals:
    void captureRequested();
    void fullScreenCaptureRequested();

public slots:
    void startRegionCapture();
    void captureFullScreen();
    void onRegionCaptured(const QImage& img);

    void newDocument();
    void openImageInNewDocument(const QImage& img, const QString& title = "PixFlow Image");
    void openFile();
    void saveFile();
    void saveFileAs();
    void exportImage();
    void copyMerged();
    void pasteClipboard();
    void extractSelectionToLayer();
    void cutSelectionToLayer();
    void deleteSelection();

    void showClipboardHistory();
    void showRecentCaptures();
    void showSettings();
    void showQuickFavorites();

private slots:
    void onDocumentAdded(int index, std::shared_ptr<Document> doc);
    void onDocumentClosed(int index, std::shared_ptr<Document> doc);
    void onActiveDocumentChanged(std::shared_ptr<Document> doc);
    void onTabCurrentChanged(int index);
    void onTabCloseRequested(int index);
    void updateStatusBarInfo();
    void updateToolButtonTooltips();

protected:
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setupMenuBar();
    void setupTopBar();
    void setupLeftToolbar();
    void setupCentralCanvas();
    void setupRightDock();
    void setupStatusBar();
    void registerAllCommands(QMenuBar* menuBarWidget);

    // Managers
    DocumentManager m_docManager;
    ToolManager m_toolManager;
    std::unique_ptr<AutosaveManager> m_autosaveManager;

    // UI Elements
    QTabBar* m_docTabBar;
    ToolOptionsBar* m_toolOptionsBar;
    CanvasWidget* m_canvasWidget;
    FloatingQuickToolbar* m_floatingQuickToolbar;
    QMetaObject::Connection m_selectionConnection;
    LayersPanel* m_layersPanel;
    PropertiesPanel* m_propertiesPanel;
    QButtonGroup* m_toolBtnGroup;
    std::map<ToolType, QToolButton*> m_toolButtons;

    // Color Swatches
    QPushButton* m_fgColorBtn;
    QPushButton* m_bgColorBtn;

    // Status Bar Widgets
    QLabel* m_zoomLabel;
    QSlider* m_zoomSlider;
    QLabel* m_dimensionLabel;
    QLabel* m_coordLabel;
    QPushButton* m_fitBtn;
    QPushButton* m_actualSizeBtn;

    // Left Toolbar
    void rebuildToolsLayout();
    bool m_twoColumnToolbar{false};
    QWidget* m_toolContainer{nullptr};
    QGridLayout* m_toolGridLayout{nullptr};
    QPushButton* m_colToggleBtn{nullptr};

    // Header & Frameless Window state
    QWidget* m_headerTopRow{nullptr};
    QWidget* m_tabsRow{nullptr};

};

} // namespace QuickCanvas
