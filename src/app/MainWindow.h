#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QTemporaryDir>
#include <QMenuBar>
#include <QLabel>
#include <QTimer>
#include <QHashFunctions>
#include <memory>
#include <unordered_map>

namespace Canvas {
class NodeEntity;
}

namespace UI {
class CanvasWidget;
class LeftToolsPanel;
class BottomNodeDock;
class ViewControlsBar;
class AppHeader;
class QuickSearchOverlay;
class BottomMediaDock;
class DebugConsolePanel;
class ImageEditorModal;
class NotificationCenter;
class GenerationPanel;
class ClipboardHub;
class CatalogModal;
class SettingsDialog;
class PromptLibraryDialog;
} // namespace UI
namespace Services {
class ClipboardHistory;
}
namespace ClipboardHubTool { class DownloadSorter; }
namespace QuickCanvas {
class CaptureOverlayWidget;
}

namespace App {
class TrayManager;

class MainWindow : public QMainWindow {
    Q_OBJECT

  public:
    bool verifyNativeWorkspace(QString *error);
    explicit MainWindow(QWidget *parent = nullptr, const QString &sessionPath = {},
                        bool restoreExistingSession = true);
    ~MainWindow() override;

    TrayManager *trayManager() const { return m_trayManager.get(); }
    bool hasPreviousSession() const;
    bool resumePreviousSession();
    void startNewWorkspace();

  protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

  public slots:
    void configureCaptureClipboard(QuickCanvas::CaptureOverlayWidget *capture);
    void setAlwaysOnTop(bool pinned);
    bool isAlwaysOnTop() const;
    void toggleFullScreenMode();
    void setNodeFocusMode(bool on); // Full Screen Focus of a node: window full screen, chrome hidden
    void reloadAutosaveSettings();
    // Realtime autosave: a change (command, finished generation, tab added / closed) saves the project shortly after.
    void requestRealtimeSave();

  private slots:
    // Hands the capture to PromptModifierScreenshot.exe; the in-process overlay is the fallback.
    void startRegionScreenshot();
    void startInProcessScreenshot();
    // Full-screen capture (monitor chosen in Settings > ScreenShots): handed to the tool, saved in-process otherwise.
    void startFullScreenshot();
    // Compact always-on-top Clipboard HUB requested from the screenshot tool's overlay.
    void showCaptureClipboardHub(const QRect &area);
    void hideCaptureClipboardHub();
    // Image bridge entry points for the screenshot tool. Returns an error, empty on success.
    QString addImageToClipboardHistory(const QImage &image);
    void recognizeScreenshotText(const QImage &image);
    void showClipboardHub();
    void toggleCatalog();
    void onOpenProject();
    void onSaveProject();
    void onQuickSave();
    void onSaveCanvas();
    void saveDocumentAs(bool canvas);
    void onImportImages();
    void onClearCanvas();
    void onFrameAll();
    void onResetZoom();
    void onResetCamera();
    void onZoomIn();
    void onZoomOut();
    void onSpawnBenchmark(int count);
    void onOpenApiKeySettings();
    void onShowHelp();
    void updateStatusInfo();
    void setStatusMessage(const QString& message);

    void onExportCanvasImage();
    void onAutosaveTick();
    void onTabSwitched(const QString &tabId);
    void onTabAdded();
    void onTabClosed(const QString &tabId);
    void onTabRenamed(const QString &tabId, const QString &newName);

  private:
    void cycleWindowSize();
    void stepWindowPlacement(int direction);
    bool verifyNativeAutosave(QString *error, UI::SettingsDialog &preferences,
                              const std::shared_ptr<Canvas::NodeEntity> &restored);
    bool verifyNativeDesign(QString *error, UI::SettingsDialog &preferences, UI::CatalogModal &catalog,
                            UI::PromptLibraryDialog &library,
                            const std::shared_ptr<Canvas::NodeEntity> &restored);
    bool verifyNativeEditorWorkspace(QString *error, std::shared_ptr<Canvas::NodeEntity> &restored);
    bool verifyNativeClipboard(QString *error);
    bool verifyNativeCatalog(QString *error, UI::CatalogModal &catalog, UI::PromptLibraryDialog &library);
    bool verifyNativePreferences(QString *error, UI::SettingsDialog &preferences);
    bool verifyNativeGlass(QString *error);
    bool verifyNativeTextInput(QString *error);
    bool saveSession();
    bool restoreSession(bool restoreWindowGeometry = true);
    QString m_sessionPath, m_sessionError;
    std::unique_ptr<QTemporaryDir> m_testSessionDirectory;
    bool m_sessionWritable{true};
    bool m_startupDecisionPending{false};
    QByteArray serializeWorkspace() const;
    bool loadWorkspace(const QByteArray &data);
    void applyImageResult(const QString &document, quint64 nodeId, int frame, const QString &path,
                          const QString &token);
    void applyImageResults(const QString& document, quint64 nodeId, const QString& token,
                           const QList<QPair<int, QString>>& frames);
    void restoreBatchResults();
    void restoreActiveGenerationState();
    bool loadReactProject(const QByteArray &data);
    QString m_projectPath;
    void setupCanvasStatusHud();
    void setupCanvasDocks();
    void setupCanvasToolPanels();
    void setupHeaderActions();
    void setupUI();
    void toggleGenerationPanel(bool history);
    UI::GenerationPanel *m_historyPanel{nullptr};
    UI::GenerationPanel *m_taskPanel{nullptr};
    QPointer<UI::CatalogModal> m_catalogModal;
    QPointer<UI::ImageEditorModal> m_standaloneEditor;
    QPointer<QuickCanvas::CaptureOverlayWidget> m_regionCapture;
    QList<QPointer<QWidget>> m_captureHiddenWindows;
    bool m_regionCaptureInProgress{false};
    quint64 m_captureRequestCounter = 0;
    Services::ClipboardHistory *m_clipboardHistory{};
    ClipboardHubTool::DownloadSorter* m_downloadSorter{};
    QPointer<QWidget> m_downloadSortNotice;
    QPointer<UI::ClipboardHub> m_clipboardHub;
    QPointer<UI::ClipboardHub> m_captureClipboardHub;
    bool m_clipboardHotkeyRegistered = false;
    static constexpr int ClipboardHotkeyId = 0x504e;
    bool m_captureHotkeyRegistered{false};
    static constexpr int CaptureHotkeyId = 0x504d;
    void restoreCaptureWindows();
    bool addCapturedImage(const QImage &image, bool insertOnCanvas = true);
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
    QTimer m_realtimeSaveTimer;
    bool m_realtimeAutosave{false};

    QWidget *m_centralContainer{nullptr};
    bool m_nodeFocus{false}, m_focusWasFullScreen{false};
    UI::AppHeader *m_appHeader{nullptr};
    UI::NotificationCenter *m_notifications{nullptr};
    QMenuBar *m_customMenuBar{nullptr};
    UI::CanvasWidget *m_canvasWidget{nullptr};
    UI::LeftToolsPanel *m_leftToolsPanel{nullptr};
    UI::BottomNodeDock *m_bottomNodeDock{nullptr};
    UI::ViewControlsBar *m_viewControlsBar{nullptr};
    UI::QuickSearchOverlay *m_quickSearchOverlay{nullptr};
    UI::BottomMediaDock *m_bottomMediaDock{nullptr};
    UI::DebugConsolePanel *m_debugConsolePanel{nullptr};


    std::unique_ptr<TrayManager> m_trayManager;
};

} // namespace App
