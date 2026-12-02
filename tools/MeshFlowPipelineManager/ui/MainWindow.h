#pragma once
#include <QHash>
#include <QJsonObject>
#include <QMainWindow>

class QAction;
class QLabel;
class QListWidget;
class QSplitter;
class QStackedWidget;
class QToolButton;
class QSystemTrayIcon;

namespace MeshFlow {class ActivityTracker;class ToolDispatcher;}
namespace MeshFlow::Queue {class TaskQueue;}
namespace MeshFlow::Remote {class RemoteService;}
namespace MeshFlow::Emergency {struct Options;}

namespace MeshFlow::Ui {
class AiAssistantPanel;
class BlenderProcessingPage;
class ServicePage;
class NavigationPanel;
class PackSourceBar;
class PackageBuilderPage;
class MediaGalleryPage;
class MiniWindow;
class TaskQueuePage;
class ToastManager;
class MarketplacePage;
class ListingEditorPage;
class UnrealIntegrationPage;
class GenerationPage;
class MeshCheckPage;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    Queue::TaskQueue* taskQueue() const {return m_queue;}
    MainWindow(ToolDispatcher& dispatcher,bool channelListening,QWidget* parent=nullptr);
    ~MainWindow() override;
    void showPage(const QString& id);
    void bringToFront();
    void onChannelMessage(const QJsonObject& message);
    // An agent job of the local channel changed state (AgentJobs::jobChanged).
    void onAgentJob(const QString& jobId,const QString& tool,const QString& state,const QString& detail);
protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
#endif
private:
    QWidget* createTitleBar();
    void createActivityViews();     // popup notifications and the mini window
    void createProductionPages();   // project status, statistics and the task queue
    void createRemotePages();       // Telegram bot and its activity
    void emergencyStop();           // the Tasks panel's red button
    void runEmergency(const Emergency::Options& options);
    void showTestNotification();
    void toggleMaximized();
    void toggleFullScreen();
    void snapToHalf(bool right);
    void cycleWindowSize();
    QWidget* createConnectionsExtra(bool channelListening);
    void applyPackSource(const QString& root);
    void onPackSourceChanged(const QString& root);
    void setAiPanelVisible(bool visible);
    void restoreLayout();
    void saveLayout();
    void resetLayout();
    void quitApplication();          // tray menu Exit: the real close (asks while jobs run)

    ToolDispatcher& m_dispatcher;
    NavigationPanel* m_nav=nullptr;
    QStackedWidget* m_stack=nullptr;
    AiAssistantPanel* m_ai=nullptr;
    QSplitter* m_splitter=nullptr;
    QToolButton* m_aiToggle=nullptr;
    QWidget* m_titleBar = nullptr;
    QLabel* m_titleSubtitle = nullptr;
    QWidget* m_headerHost = nullptr;
    PackSourceBar* m_packBar = nullptr;
    QString m_appliedPack;
    QHash<QString,QWidget*> m_headers;
    QHash<QString,QWidget*> m_panes;
    QToolButton* m_maximizeButton = nullptr;
    QToolButton* m_fullscreenButton = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    ActivityTracker* m_activity = nullptr;
    ToastManager* m_toasts = nullptr;
    MiniWindow* m_mini = nullptr;       // top-level, owned here
    QToolButton* m_miniButton = nullptr;
    Queue::TaskQueue* m_queue = nullptr;
    ServicePage* m_service = nullptr;
    Remote::RemoteService* m_remote = nullptr;
    QAction* m_miniAction = nullptr;
    bool m_fullscreenWasMaximized = false;
    bool m_quitting = false;
    bool m_trayHintShown = false;
    int m_sizePreset = 0;
    PackageBuilderPage* m_packageBuilder=nullptr;
    BlenderProcessingPage* m_blender=nullptr;
    MediaGalleryPage* m_mediaGallery=nullptr;
    MarketplacePage* m_marketplace=nullptr;
    ListingEditorPage* m_listingEditor=nullptr;
    UnrealIntegrationPage* m_unreal=nullptr;
    GenerationPage* m_generation=nullptr;
    MeshCheckPage* m_meshCheck=nullptr;
    QListWidget* m_channelLog=nullptr;
    QHash<QString,QWidget*> m_pages;
    QString m_current;
};
}
