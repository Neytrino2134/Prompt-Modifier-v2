#include "MainWindow.h"
#include "GenerationPage.h"
#include "MeshCheckPage.h"
#include "AiAssistantPanel.h"
#include "BlenderProcessingPage.h"
#include "DashboardPage.h"
#include "MediaGalleryPage.h"
#include "MiniWindow.h"
#include "Notifications.h"
#include "MarketplacePage.h"
#include "UnrealIntegrationPage.h"
#include "MeshFlowTheme.h"
#include "NavigationPanel.h"
#include "PackSourceBar.h"
#include "PackageBuilderPage.h"
#include "PlaceholderPage.h"
#include "ProjectsPage.h"
#include "ServicePage.h"
#include "StatisticsPage.h"
#include "TaskQueuePage.h"
#include "TelegramPage.h"
#include "BotActivityPage.h"
#include "modules/Remote/RemoteService.h"
#include "modules/BlenderProcessing/JobReport.h"
#include "modules/Queue/TaskQueue.h"
#include "ListingEditorPage.h"
#include "TaskPanel.h"
#include "NewPackDialog.h"
#include "modules/EmergencyStop/EmergencyStop.h"
#include <QThread>
#include "modules/UnrealIntegration/UnrealPipeline.h"
#include "modules/Projects/ProjectStore.h"
#include "SettingsPage.h"
#include "Widgets.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include "core/ActivityTracker.h"
#include "core/PipelineCatalog.h"
#include "core/ToolDispatcher.h"
#include "meshflow/MeshFlowIpc.h"
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QCloseEvent>
#include <QGroupBox>
#include <QIcon>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSystemTrayIcon>
#include <QWindow>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTime>
#include <QToolButton>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#endif
#include <QtMath>

namespace MeshFlow::Ui {
MainWindow::MainWindow(ToolDispatcher& dispatcher,bool channelListening,QWidget* parent):QMainWindow(parent),m_dispatcher(dispatcher) {
    setWindowTitle("MeshFlow Pipeline Manager v0.1");
    setWindowIcon(QIcon(QStringLiteral(":/icons/PipelineManager.ico")));
    setWindowFlag(Qt::FramelessWindowHint);
    setMinimumSize(520, 320);
    // Before any page: it has to see every call from the first one.
    m_activity=new ActivityTracker(dispatcher,
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("activity.json")),this);

    auto* frame = new QWidget(this);
    auto* frameLayout = new QVBoxLayout(frame);
    frameLayout->setContentsMargins(0, 0, 0, 0);
    frameLayout->setSpacing(0);
    m_titleBar = createTitleBar();
    frameLayout->addWidget(m_titleBar);

    // The window is a set of fixed blocks: window header, page header, navigation, page area and
    // AI panel. Nothing scrolls as a whole; each block scrolls its own content only.
    auto* root=new QWidget(frame);
    root->setObjectName("centralRoot");
    frameLayout->addWidget(root, 1);
    auto* rootLayout=new QHBoxLayout(root);
    rootLayout->setContentsMargins(0,0,0,0);
    rootLayout->setSpacing(0);
    m_splitter=new QSplitter(Qt::Horizontal,root);
    m_splitter->setHandleWidth(3);
    m_splitter->setChildrenCollapsible(false);
    m_nav=new NavigationPanel(m_splitter);
    auto* center=new QWidget(m_splitter);
    auto* centerLayout=new QVBoxLayout(center);
    centerLayout->setContentsMargins(0,0,0,0);
    centerLayout->setSpacing(0);
    m_headerHost=new QWidget(center);
    m_headerHost->setObjectName("pageHeaderHost");
    m_headerHost->setAttribute(Qt::WA_StyledBackground);
    auto* headerHostLayout=new QVBoxLayout(m_headerHost);
    headerHostLayout->setContentsMargins(0,0,0,0);
    headerHostLayout->setSpacing(0);
    // Pinned under the page header on every tab: the one asset pack the whole pipeline works on.
    m_packBar=new PackSourceBar(m_headerHost);
    headerHostLayout->addWidget(m_packBar);
    centerLayout->addWidget(m_headerHost);
    m_stack=new QStackedWidget(center);
    centerLayout->addWidget(m_stack,1);
    // Pinned under every page: the core's worker slots (buttons and agent jobs).
    auto* tasks=new TaskPanel(dispatcher,center);
    connect(tasks,&TaskPanel::emergencyRequested,this,&MainWindow::emergencyStop);
    centerLayout->addWidget(tasks);
    center->setMinimumWidth(240);
    m_ai=new AiAssistantPanel(dispatcher,m_splitter);
    m_splitter->addWidget(m_nav);
    m_splitter->addWidget(center);
    m_splitter->addWidget(m_ai);
    m_splitter->setStretchFactor(0,0);
    m_splitter->setStretchFactor(1,1);
    m_splitter->setStretchFactor(2,0);
    m_splitter->setSizes({200,900,280});
    rootLayout->addWidget(m_splitter,1);

    // Activity strip on the right: opens and closes the AI Assistant panel.
    auto* strip=new QWidget(root);
    strip->setObjectName("navPanel");
    strip->setAttribute(Qt::WA_StyledBackground);
    strip->setFixedWidth(36);
    auto* stripLayout=new QVBoxLayout(strip);
    stripLayout->setContentsMargins(4,10,4,10);
    m_aiToggle=new QToolButton(strip);
    m_aiToggle->setCheckable(true);
    m_aiToggle->setIcon(Theme::icon("sparkle",18,"#aeb6c0"));
    m_aiToggle->setIconSize(QSize(18,18));
    m_aiToggle->setToolTip("AI Assistant panel");
    m_aiToggle->setCursor(Qt::PointingHandCursor);
    stripLayout->addWidget(m_aiToggle);
    stripLayout->addStretch(1);
    rootLayout->addWidget(strip);
    setCentralWidget(frame);
    connect(m_aiToggle,&QToolButton::toggled,this,&MainWindow::setAiPanelVisible);
    connect(m_ai,&AiAssistantPanel::collapseRequested,this,[this]{m_aiToggle->setChecked(false);});

    // Pages.
    auto* dashboard=new DashboardPage(dispatcher.registry(),m_stack);
    connect(dashboard,&DashboardPage::pageRequested,this,&MainWindow::showPage);
    m_pages.insert("dashboard",dashboard);
    m_packageBuilder=new PackageBuilderPage(dispatcher,m_stack);
    connect(m_packageBuilder,&PackageBuilderPage::grantedFoldersChanged,m_ai,&AiAssistantPanel::refreshGrantedFolders);
    m_pages.insert("package_builder",m_packageBuilder);
    m_blender=new BlenderProcessingPage(dispatcher,m_stack);
    m_pages.insert("blender",m_blender);
    m_mediaGallery=new MediaGalleryPage(dispatcher,m_stack);
    m_pages.insert("media_gallery",m_mediaGallery);
    m_generation=new GenerationPage(dispatcher,m_stack);
    m_pages.insert("ai_3d_generation",m_generation);
    m_meshCheck=new MeshCheckPage(dispatcher,m_stack);
    m_pages.insert("meshcheck",m_meshCheck);
    m_unreal=new UnrealIntegrationPage(dispatcher,m_stack);
    m_pages.insert("unreal",m_unreal);
    m_listingEditor=new ListingEditorPage(dispatcher,m_stack);
    m_pages.insert("listing_editor",m_listingEditor);
    m_marketplace=new MarketplacePage(dispatcher,m_stack);
    connect(m_marketplace,&MarketplacePage::settingsRequested,this,[this]{showPage("settings");});
    m_pages.insert("marketplace",m_marketplace);
    auto* settings=new SettingsPage(m_stack);
    connect(settings,&SettingsPage::marketplaceSettingsChanged,m_marketplace,&MarketplacePage::refresh);
    connect(settings,&SettingsPage::resetLayoutRequested,this,&MainWindow::resetLayout);
    connect(settings,&SettingsPage::agentControlChanged,this,[this](bool on){m_dispatcher.setAgentAutoApprove(on);});
    connect(settings,&SettingsPage::mediaGallerySettingsChanged,m_mediaGallery,&MediaGalleryPage::refresh);
    connect(m_blender,&BlenderProcessingPage::settingsRequested,this,[this]{showPage("settings");});
    connect(m_mediaGallery,&MediaGalleryPage::settingsRequested,this,[this]{showPage("settings");});
    m_pages.insert("settings",settings);
    createProductionPages();
    createRemotePages();
    for(const auto& module:Pipeline::modules()) {
        if(m_pages.contains(module.id))continue;
        QWidget* extra=nullptr;
        if(module.id=="connections")extra=createConnectionsExtra(channelListening);
        if(module.id=="ai_assistant") {
            auto* show=new QPushButton("Show AI Assistant Panel");
            show->setCursor(Qt::PointingHandCursor);
            connect(show,&QPushButton::clicked,this,[this]{m_aiToggle->setChecked(true);});
            extra=show;
        }
        m_pages.insert(module.id,new PlaceholderPage(module,dispatcher.registry(),m_stack,extra));
    }
    for(auto it=m_pages.cbegin();it!=m_pages.cend();++it) {
        QWidget* page=it.value();
        // The page header becomes the fixed block above the page area; the page body scrolls on its own.
        if(auto* header=page->findChild<QWidget*>("pageHeader",Qt::FindDirectChildrenOnly)) {
            if(page->layout())page->layout()->removeWidget(header);
            header->setParent(m_headerHost);
            header->hide();
            static_cast<QVBoxLayout*>(m_headerHost->layout())->insertWidget(0,header); // above the Source bar
            m_headers.insert(it.key(),header);
        }
        auto* pane=makeScrollPane(page,m_stack);
        m_panes.insert(it.key(),pane);
        m_stack->addWidget(pane);
    }
    connect(m_nav,&NavigationPanel::pageRequested,this,&MainWindow::showPage);

    // One Source folder for the whole pipeline. Start from the remembered one (or the one the
    // pages used before this existed), push it to every stage, and keep them in step afterwards.
    {
        QSettings s;
        QString packRoot=s.value("pipeline/pack_root").toString();
        if(packRoot.isEmpty())packRoot=s.value("package_builder/project_root").toString();
        if(packRoot.isEmpty())packRoot=s.value("media_gallery/pack_root").toString();
        m_packBar->setRootSilently(packRoot);
        m_appliedPack=m_packBar->root();
        applyPackSource(m_appliedPack);
    }
    connect(m_packBar,&PackSourceBar::rootChanged,this,&MainWindow::onPackSourceChanged);
    connect(m_packBar,&PackSourceBar::newPackRequested,this,[this]{
        NewPackDialog dialog(m_dispatcher,this);
        dialog.exec();
        // The new pack becomes the Source of the whole pipeline.
        const QString root=dialog.createdRoot();
        if(root.isEmpty())return;
        m_packBar->reloadPacks();
        m_packBar->setRootSilently(root);
        onPackSourceChanged(root);
    });
    // Marketplace follows the listing open in Chrome to its pack.
    connect(m_marketplace,&MarketplacePage::packSourceRequested,this,[this](const QString& root){
        m_packBar->setRootSilently(root);
        onPackSourceChanged(root);
    });
    connect(m_listingEditor,&ListingEditorPage::marketplaceRequested,this,[this](const QString& root){
        m_packBar->setRootSilently(root);
        onPackSourceChanged(root);
        showPage("marketplace");
    });
    for(auto* page:std::initializer_list<QObject*>{m_generation,m_mediaGallery,m_unreal,m_marketplace})
        connect(page,SIGNAL(packFolderRequested()),m_packBar,SLOT(chooseFolder()));
    m_ai->refreshGrantedFolders();
    createActivityViews();
    m_remote->setCurrentPack(m_appliedPack);
    m_remote->startIfEnabled();
    connect(settings,&SettingsPage::testNotificationRequested,this,&MainWindow::showTestNotification);
    connect(settings,&SettingsPage::agentControlChanged,m_mini,&MiniWindow::refresh);
    restoreLayout();
}

MainWindow::~MainWindow() {delete m_mini;}

void MainWindow::createProductionPages() {
    const QDir appData(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    m_queue=new Queue::TaskQueue(m_dispatcher,appData.filePath(QStringLiteral("queue.json")),this);
    m_queue->setUseSavedOptions(true);
    auto* projects=new ProjectsPage(m_dispatcher,m_stack);
    auto* statistics=new StatisticsPage(m_dispatcher,m_stack);
    auto* queue=new TaskQueuePage(*m_queue,m_dispatcher,m_stack);
    m_pages.insert("projects",projects);
    m_pages.insert("statistics",statistics);
    m_pages.insert("task_queue",queue);
    m_service=new ServicePage(m_dispatcher,m_stack);
    m_pages.insert("service",m_service);
    connect(&m_dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& tool,const ToolResult& result){
        const bool deleted=tool==QLatin1String("service.delete_pack"),restored=tool==QLatin1String("service.restore_pack");
        if(!result.ok || (!deleted && !restored))return;
        const QString root=result.data.value("root").toString();
        if(deleted) {
            for(int i=int(m_queue->items().size())-1;i>=0;--i)
                if(m_queue->items().at(i).packRoot.compare(root,Qt::CaseInsensitive)==0)m_queue->remove(i);
            if(m_packBar->root().compare(root,Qt::CaseInsensitive)==0) {
                m_packBar->setRootSilently({});
                m_appliedPack.clear();
                QSettings().remove("pipeline/pack_root");
                m_blender->clearSource();
            }
        }
        m_packBar->reloadPacks();
    });
    connect(projects,&ProjectsPage::sourceRequested,this,[this](const QString& root){
        m_packBar->setRootSilently(root);
        onPackSourceChanged(root);
    });
    connect(projects,&ProjectsPage::queueRequested,this,[this,queue](const QStringList& packs){
        queue->addPacks(packs);
        showPage("task_queue");
    });
    connect(m_queue,&Queue::TaskQueue::stopped,this,[this](int done,int blocked,bool finished){
        // The stages notify on their own; this one says the whole queue came to an end.
        if(!finished || (!done && !blocked))return;
        // The last pack's pipeline notification comes before the queue's summary.
        m_blender->followNow();
        m_activity->setExternal(QStringLiteral("queue"),tr("Task queue"),QStringLiteral("task_queue"),{},-1);
        m_activity->finishExternal(QStringLiteral("queue"),blocked==0,
            tr("%1 pack(s) done, %2 waiting or failed").arg(done).arg(blocked),0);
    });
}

void MainWindow::emergencyStop() {
    if(m_dispatcher.halted()) {
        m_dispatcher.setHalted(false);
        return;
    }
    // Everything that costs no data stops before any question is asked.
    QStringList packs{m_packBar->root()};
    for(const auto& arguments:m_dispatcher.activeArguments())packs<<arguments.value("pack_root").toString();
    for(const auto& value:Projects::ProjectStore().packs())packs<<value.toObject().value("root").toString();
    m_dispatcher.setHalted(true);
    if(m_queue)m_queue->stop();
    m_dispatcher.cancelAll();
    const auto config=Unreal::UnrealConfig::load();
    Emergency::Options options;
    options.uePort=config.uePort;
    options.uefnPort=config.uefnPort;
    options.packRoots=packs;
    runEmergency(options);
}

void MainWindow::runEmergency(const Emergency::Options& options) {
    auto report=std::make_shared<Emergency::Report>();
    auto* thread=QThread::create([report,options]{*report=Emergency::stopUnreal(options);});
    thread->setParent(this);
    connect(thread,&QThread::finished,this,[this,thread,report,options]{
        thread->deleteLater();
        QStringList lines=report->done;
        for(const auto& problem:std::as_const(report->problems))lines<<QStringLiteral("⚠ ")+problem;
        QMessageBox box(QMessageBox::Warning,tr("Emergency stop"),
                        tr("MeshFlow cancelled its tasks, stopped the queue and blocks agent changes until you press "
                           "\"STOPPED · Release\". A running Blender job continues in Blender."),QMessageBox::NoButton,this);
        box.setInformativeText(lines.join('\n'));
        QPushButton* force=nullptr;
        if(!options.forceClose)force=box.addButton(tr("Force close Unreal and UEFN…"),QMessageBox::DestructiveRole);
        box.setDefaultButton(box.addButton(QMessageBox::Close));
        box.exec();
        if(!force || box.clickedButton()!=force)return;
        if(QMessageBox::warning(this,tr("Emergency stop"),tr("End the Unreal Editor on port %1 and UEFN on port %2 now? "
               "Unsaved changes in them are lost.").arg(options.uePort).arg(options.uefnPort),
               QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        auto forced=options;
        forced.forceClose=true;
        runEmergency(forced);
    });
    thread->start();
}

void MainWindow::createRemotePages() {
    const QString appData=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    // The bot hears of finished tasks from the activity tracker, like the desktop popups.
    m_remote=new Remote::RemoteService(*m_activity,m_queue,appData,Remote::TokenStore::windows(),this);
    auto* bot=new TelegramPage(*m_remote,m_stack);
    connect(bot,&TelegramPage::activityRequested,this,[this]{showPage("bot_activity");});
    m_pages.insert("telegram",bot);
    m_pages.insert("bot_activity",new BotActivityPage(*m_remote,m_stack));
}

void MainWindow::createActivityViews() {
    m_toasts=new ToastManager(this);
    m_mini=new MiniWindow(*m_activity,m_dispatcher);
    m_mini->setPack(m_appliedPack);
    m_toasts->setObstacle([this]{return m_mini && m_mini->isVisible()?m_mini->frameGeometry():QRect();});
    connect(m_mini,&MiniWindow::moved,m_toasts,&ToastManager::reposition);
    const auto open=[this](const QString& page){
        if(!page.isEmpty())showPage(page);
        bringToFront();
    };
    connect(m_mini,&MiniWindow::openRequested,this,open);
    connect(m_toasts,&ToastManager::activated,this,[open](const ActivityEntry& entry){open(entry.module);});
    connect(m_mini,&MiniWindow::shownChanged,this,[this](bool shown){
        m_miniButton->setChecked(shown);
        if(m_miniAction)m_miniAction->setChecked(shown);
        m_toasts->reposition();
    });
    connect(m_activity,&ActivityTracker::taskFinished,this,[this](const ActivityEntry& entry){
        if(!ToastManager::popupsEnabled())return;
        if(entry.state==ActivityState::Failed && !ToastManager::failurePopupsEnabled())return;
        m_toasts->show(entry);
        QApplication::alert(this);
    });
    // The Blender pipeline runs in Blender: follow it through the page that monitors it.
    connect(m_blender,&BlenderProcessingPage::pipelineObserved,this,[this](const Blender::JobRecord& record,const QString& message,double progress){
        const QString key=QStringLiteral("blender:")+record.jobId;
        const qint64 elapsed=record.startedAt>0
            ?qint64(((record.finishedAt>0?record.finishedAt:QDateTime::currentMSecsSinceEpoch()/1000.0)-record.startedAt)*1000):0;
        if(Blender::isTerminal(record.state)) {
            // Blender's "completed" counts only when MeshFlow's own file check agrees.
            QFile own(Blender::jobReportPath(record.sourceDir,record.jobId));
            const auto report=own.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(own.readAll()).object():QJsonObject();
            const bool problems=report.value("verdict").toString()==QLatin1String("problems");
            const QString detail=problems?tr("MeshFlow check: %1").arg(report.value("problems").toArray().first().toString())
                :report.isEmpty()?message:tr("MeshFlow check passed");
            m_activity->finishExternal(key,record.state==Blender::JobState::Completed && !problems,
                                       message.isEmpty()?detail:message,elapsed);
        } else
            m_activity->setExternal(key,QStringLiteral("Blender pipeline · %1").arg(record.assetName),QStringLiteral("blender"),message,progress,elapsed);
    });
    if(MiniWindow::wasVisible())m_mini->setShown(true);
}

void MainWindow::showTestNotification() {
    ActivityEntry entry;
    entry.title=tr("Test notification");
    entry.module=QStringLiteral("settings");
    entry.detail=tr("This is how a finished task looks");
    entry.state=ActivityState::Done;
    entry.durationMs=83000;
    m_toasts->show(entry);
}

QWidget* MainWindow::createTitleBar() {
    using UI::IconType;
    auto* bar = new QWidget(this);
    bar->setObjectName("windowTitleBar");
    bar->setAttribute(Qt::WA_StyledBackground);
    bar->setFixedHeight(60);
    bar->installEventFilter(this);
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(16, 6, 9, 6);
    row->setSpacing(4);
    auto* logo = new QLabel(bar);
    logo->setPixmap(windowIcon().pixmap(36, 36));
    logo->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(logo);
    // One header for the whole window: the application name and a subtitle that follows the open tab.
    auto* names = new QVBoxLayout;
    names->setContentsMargins(10, 0, 0, 0);
    names->setSpacing(0);
    auto* title = new QLabel(QStringLiteral("MeshFlow Pipeline Manager"), bar);
    title->setObjectName("windowTitle");
    title->setToolTip(windowTitle());
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    names->addWidget(title);
    m_titleSubtitle = new QLabel(bar);
    m_titleSubtitle->setObjectName("windowSubtitle");
    m_titleSubtitle->setAttribute(Qt::WA_TransparentForMouseEvents);
    names->addWidget(m_titleSubtitle);
    row->addLayout(names);
    row->addStretch();

    const auto button = [bar, row](const char* name, const QString& label, IconType icon) {
        auto* control = new QToolButton(bar);
        control->setObjectName(QString::fromLatin1(name));
        control->setAccessibleName(label);
        control->setToolTip(label);
        control->setIcon(UI::VectorIcons::get(icon, 18, "#94a3b8", "#ffffff", "#ffffff"));
        control->setIconSize(QSize(18, 18));
        control->setFixedSize(34, 32);
        row->addWidget(control);
        return control;
    };
    auto* fullscreen = button("windowFullscreen", tr("Full screen (F11)"), IconType::FullscreenBox);
    fullscreen->setCheckable(true);
    m_fullscreenButton = fullscreen;
    connect(fullscreen, &QToolButton::clicked, this, &MainWindow::toggleFullScreen);
    auto* fullscreenShortcut = new QShortcut(QKeySequence(Qt::Key_F11), this);
    connect(fullscreenShortcut, &QShortcut::activated, this, &MainWindow::toggleFullScreen);

    auto* sizes = button("windowSize", tr("Cycle window size"), IconType::WinSizeCycle);
    connect(sizes, &QToolButton::clicked, this, &MainWindow::cycleWindowSize);
    auto* left = button("windowSnapLeft", tr("Left half of screen"), IconType::ChevronLeft);
    auto* right = button("windowSnapRight", tr("Right half of screen"), IconType::ChevronRight);
    connect(left, &QToolButton::clicked, this, [this] { snapToHalf(false); });
    connect(right, &QToolButton::clicked, this, [this] { snapToHalf(true); });

    auto* pin = button("windowPin", tr("Always on top"), IconType::PushPin);
    pin->setCheckable(true);
    connect(pin, &QToolButton::toggled, this, [this](bool pinned) {
        const auto state = windowState();
        const auto bounds = geometry();
        setWindowFlag(Qt::WindowStaysOnTopHint, pinned);
        if (state == Qt::WindowNoState) setGeometry(bounds);
        setWindowState(state);
        show();
    });
    m_miniButton = button("windowMini", tr("Mini window"), IconType::GridDots);
    m_miniButton->setCheckable(true);
    connect(m_miniButton, &QToolButton::clicked, this, [this](bool on) { m_mini->setShown(on); });
    auto* hideButton = button("windowHide", tr("Hide to notification area"), IconType::PxEyeOff);
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        // Always in the notification area while MeshFlow runs; closing the window only hides it.
        m_tray = new QSystemTrayIcon(windowIcon(), this);
        m_tray->setToolTip(windowTitle());
        auto* trayMenu = new QMenu(this);
        trayMenu->addAction(windowIcon(), tr("Show MeshFlow"), this, &MainWindow::bringToFront);
        m_miniAction = trayMenu->addAction(tr("Mini window"));
        m_miniAction->setCheckable(true);
        connect(m_miniAction, &QAction::triggered, this, [this](bool on) { m_mini->setShown(on); });
        QString section;
        for (const auto& module : Pipeline::modules()) {
            if (module.section.isEmpty() && module.id != "dashboard") continue; // dashboard-only stages have no tab
            if (module.section != section) {
                trayMenu->addSeparator();
                section = module.section;
            }
            const QString id = module.id;
            trayMenu->addAction(Theme::icon(module.icon, 16), tr("Open %1").arg(module.title), this, [this, id] {
                showPage(id);
                bringToFront();
            });
        }
        trayMenu->addSeparator();
        trayMenu->addAction(tr("Exit MeshFlow"), this, &MainWindow::quitApplication);
        m_tray->setContextMenu(trayMenu);
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                if (isVisible() && !isMinimized() && isActiveWindow()) hide();
                else bringToFront();
            }
        });
        connect(hideButton, &QToolButton::clicked, this, &QWidget::hide);
        m_tray->show();
    } else {
        hideButton->setEnabled(false);
        hideButton->setToolTip(tr("Notification area is unavailable"));
    }
    auto* minimize = button("windowMinimize", tr("Minimize"), IconType::WinMinimize);
    connect(minimize, &QToolButton::clicked, this, &QWidget::showMinimized);
    m_maximizeButton = button("windowMaximize", tr("Maximize"), IconType::WinMaximize);
    connect(m_maximizeButton, &QToolButton::clicked, this, &MainWindow::toggleMaximized);
    auto* closeButton = button("windowClose", tr("Close"), IconType::WinClose);
    connect(closeButton, &QToolButton::clicked, this, &QWidget::close);
    return bar;
}

void MainWindow::toggleMaximized() {
    if (isMaximized() || isFullScreen()) showNormal();
    else showMaximized();
}

void MainWindow::toggleFullScreen() {
    if (isFullScreen()) {
        if (m_fullscreenWasMaximized) showMaximized();
        else showNormal();
    } else {
        m_fullscreenWasMaximized = isMaximized();
        showFullScreen();
    }
}

void MainWindow::snapToHalf(bool right) {
    const auto area = screen()->availableGeometry();
    const int leftWidth = area.width() / 2;
    const QRect half = right ? QRect(area.x() + leftWidth, area.y(), area.width() - leftWidth, area.height())
                            : QRect(area.topLeft(), QSize(leftWidth, area.height()));
    showNormal();
    setGeometry(half);
}

void MainWindow::cycleWindowSize() {
    if (isMaximized() || isFullScreen() || isMinimized()) {
        showNormal();
        return;
    }
    const QSize presets[] = {{1024, 768}, {1920, 1080}, {960, 1080}};
    const auto area = screen()->availableGeometry();
    resize(presets[m_sizePreset].boundedTo(area.size()));
    move(area.center() - rect().center());
    m_sizePreset = (m_sizePreset + 1) % 3;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_titleBar) {
        if (event->type() == QEvent::MouseButtonDblClick &&
            static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
            toggleMaximized();
            return true;
        }
        if (event->type() == QEvent::MouseButtonPress &&
            static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton &&
            !isFullScreen() && windowHandle()) {
            return windowHandle()->startSystemMove();
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() != QEvent::WindowStateChange || !m_maximizeButton) return;
    const bool restore = isMaximized() || isFullScreen();
    const auto icon = restore ? UI::IconType::WinRestore : UI::IconType::WinMaximize;
    m_maximizeButton->setIcon(UI::VectorIcons::get(icon, 18, "#94a3b8", "#ffffff", "#ffffff"));
    const auto label = restore ? tr("Restore window") : tr("Maximize");
    m_maximizeButton->setToolTip(label);
    m_maximizeButton->setAccessibleName(label);
    m_fullscreenButton->setChecked(isFullScreen());
}

void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
#ifdef Q_OS_WIN
    // Rounded corners and a visible outline for the frameless window (Windows 11 DWM),
    // the same treatment as PromptModifier2 and its Image Viewer.
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    const int corners = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corners, sizeof(corners));
    const COLORREF border = RGB(0x3a, 0x5a, 0x7c);
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
#endif
}

#ifdef Q_OS_WIN
bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
    if (eventType != "windows_generic_MSG") return QMainWindow::nativeEvent(eventType, message, result);
    auto* msg = static_cast<MSG*>(message);
    if (msg->message == WM_GETMINMAXINFO) {
        auto* info = reinterpret_cast<MINMAXINFO*>(msg->lParam);
        const qreal scale = devicePixelRatioF();
        info->ptMinTrackSize.x = LONG(minimumWidth() * scale);
        info->ptMinTrackSize.y = LONG(minimumHeight() * scale);
        *result = 0;
        return true;
    }
    // Resize band along the window edge, over our own widgets.
    if (msg->message == WM_NCHITTEST && !isMaximized() && !isFullScreen()) {
        // lParam is in physical screen pixels: make it window-relative, then logical.
        RECT frame{};
        GetWindowRect(msg->hwnd, &frame);
        const qreal scale = devicePixelRatioF();
        const QPoint local(qFloor((GET_X_LPARAM(msg->lParam) - frame.left) / scale),
                           qFloor((GET_Y_LPARAM(msg->lParam) - frame.top) / scale));
        const int edge = 6, corner = 16;
        const bool nearLeft = local.x() < corner, nearRight = local.x() >= width() - corner;
        const bool nearTop = local.y() < corner, nearBottom = local.y() >= height() - corner;
        const bool left = local.x() < edge, right = local.x() >= width() - edge;
        const bool top = local.y() < edge, bottom = local.y() >= height() - edge;
        LRESULT hit = 0;
        if ((top && nearLeft) || (left && nearTop)) hit = HTTOPLEFT;
        else if ((top && nearRight) || (right && nearTop)) hit = HTTOPRIGHT;
        else if ((bottom && nearLeft) || (left && nearBottom)) hit = HTBOTTOMLEFT;
        else if ((bottom && nearRight) || (right && nearBottom)) hit = HTBOTTOMRIGHT;
        else if (left) hit = HTLEFT;
        else if (right) hit = HTRIGHT;
        else if (top) hit = HTTOP;
        else if (bottom) hit = HTBOTTOM;
        if (hit) {
            *result = hit;
            return true;
        }
    }
    // A frameless (popup) window gets no sizing cursors from DefWindowProc...
    if (msg->message == WM_SETCURSOR && LOWORD(msg->lParam) >= HTLEFT && LOWORD(msg->lParam) <= HTBOTTOMRIGHT) {
        LPCWSTR shape = IDC_SIZEWE;
        switch (LOWORD(msg->lParam)) {
        case HTTOP: case HTBOTTOM: shape = IDC_SIZENS; break;
        case HTTOPLEFT: case HTBOTTOMRIGHT: shape = IDC_SIZENWSE; break;
        case HTTOPRIGHT: case HTBOTTOMLEFT: shape = IDC_SIZENESW; break;
        default: break;
        }
        SetCursor(LoadCursorW(nullptr, shape));
        *result = TRUE;
        return true;
    }
    // ...and no sizing loop: enter it synchronously while the button is down.
    // HTLEFT..HTBOTTOMRIGHT (10..17) map onto WMSZ_LEFT..WMSZ_BOTTOMRIGHT (1..8).
    if (msg->message == WM_NCLBUTTONDOWN && msg->wParam >= HTLEFT && msg->wParam <= HTBOTTOMRIGHT) {
        SendMessageW(msg->hwnd, WM_SYSCOMMAND, SC_SIZE | WPARAM(msg->wParam - HTLEFT + 1), msg->lParam);
        *result = 0;
        return true;
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}
#endif


QWidget* MainWindow::createConnectionsExtra(bool channelListening) {
    auto* box=new QGroupBox("Local channel");
    auto* layout=new QVBoxLayout(box);
    auto* row=new QHBoxLayout;
    row->addWidget(new QLabel(QStringLiteral("MeshFlow channel  <b>%1</b>").arg(MeshFlowIpc::serverName()),box),1);
    row->addWidget(makeChip(channelListening?"Listening":"Unavailable",channelListening?ChipState::Ready:ChipState::Warning,box));
    layout->addLayout(row);
    auto* pm2=new QHBoxLayout;
    pm2->addWidget(new QLabel("Prompt Modifier 2",box),1);
    pm2->addWidget(makeChip("Not Connected",ChipState::Idle,box));
    layout->addLayout(pm2);
    layout->addWidget(makeMutedLabel("PM2 can start MeshFlow and bring it to front. Project, concept and job messages "
                                     "(JSON, see src/meshflow/MeshFlowIpc.h) are shown below as they arrive. project.open (MeshFlow Motion → Open in Pipeline Manager) "
                                     "switches to that pack and shows its Media Gallery.",box));
    m_channelLog=new QListWidget(box);
    m_channelLog->setSelectionMode(QAbstractItemView::NoSelection);
    m_channelLog->setMinimumHeight(120);
    layout->addWidget(m_channelLog);
    return box;
}
void MainWindow::onChannelMessage(const QJsonObject& message) {
    // project.open (MeshFlow Motion "Open in Pipeline Manager"): switch to that pack folder and show
    // the requested page (default Media Gallery). A busy stage refuses the switch as for the Source bar.
    if(message.value("type").toString()==MeshFlowIpc::TypeProjectOpen) {
        const auto payload=message.value("payload").toObject();
        const QString root=QDir::cleanPath(payload.value("projectPath").toString());
        if(!root.isEmpty() && QFileInfo(root).isDir()) {
            bringToFront();
            if(QDir::cleanPath(m_appliedPack)!=root) {
                m_packBar->setRootSilently(root);
                onPackSourceChanged(root);
            }
            const QString page=payload.value("page").toString(QStringLiteral("media_gallery"));
            if(QDir::cleanPath(m_appliedPack)==root)showPage(m_pages.contains(page)?page:QStringLiteral("media_gallery"));
        }
        if(m_channelLog)m_channelLog->addItem(QStringLiteral("%1  project.open  %2").arg(QTime::currentTime().toString("HH:mm:ss"),QDir::toNativeSeparators(root)));
        return;
    }
    if(!m_channelLog)return;
    m_channelLog->addItem(QStringLiteral("%1  %2  %3 (not processed in v0.1)").arg(QTime::currentTime().toString("HH:mm:ss"),
        message.value("type").toString(),QString::fromUtf8(QJsonDocument(message.value("payload").toObject()).toJson(QJsonDocument::Compact)).left(300)));
}

void MainWindow::onAgentJob(const QString& jobId,const QString& tool,const QString& state,const QString& detail) {
    if(!m_channelLog)return;
    m_channelLog->addItem(QStringLiteral("%1  agent job %2  %3  %4%5").arg(QTime::currentTime().toString("HH:mm:ss"),jobId.left(8),tool,state,
                                                                         detail.isEmpty()?QString():QStringLiteral(": ")+detail.left(200)));
    m_channelLog->scrollToBottom();
}

void MainWindow::showPage(const QString& id) {
    auto* page=m_pages.value(id);
    if(!page)return;
    if(auto* old=m_headers.value(m_current))old->hide();
    m_current=id;
    m_stack->setCurrentWidget(m_panes.value(id,page));
    if(auto* header=m_headers.value(id))header->show();
    m_nav->setCurrent(id);
    const auto* module=Pipeline::find(id);
    m_titleSubtitle->setText(module?(module->section.isEmpty()?module->title:module->section+QStringLiteral("  ·  ")+module->title):QString());
}
void MainWindow::applyPackSource(const QString& root) {
    if(root.isEmpty())return;
    m_blender->setSource(root);
    if(m_service)m_service->setSource(root);
    m_packageBuilder->setSourceRoot(root);
    m_mediaGallery->followPackageBuilder(root);
    m_unreal->followPackageBuilder(root);
    m_generation->followPackageBuilder(root);
    m_meshCheck->followPackageBuilder(root);
    m_marketplace->followPackageBuilder(root);
    m_listingEditor->followPackageBuilder(root);
}
void MainWindow::onPackSourceChanged(const QString& root) {
    // A stage that is copying, building or filling a listing keeps working on its pack: refuse
    // the switch and put the previous folder back.
    QString busy;
    if(m_packageBuilder->isBusy())busy=QStringLiteral("Package Builder");
    else if(m_mediaGallery->isBusy())busy=QStringLiteral("Media Gallery");
    else if(m_unreal->isBusy())busy=QStringLiteral("Unreal Integration");
    else if(m_marketplace->isBusy())busy=QStringLiteral("Marketplace Publishing");
    else if(m_generation->isBusy())busy=QStringLiteral("AI 3D Generation");
    else if(m_meshCheck->isBusy())busy=QStringLiteral("Mesh Check");
    else if(m_blender->isStarting())busy=QStringLiteral("Blender Processing");
    if(!busy.isEmpty()) {
        m_packBar->setRootSilently(m_appliedPack);
        QMessageBox::information(this,"MeshFlow",QStringLiteral("%1 is running. Change the Source folder when it has finished.").arg(busy));
        return;
    }
    m_appliedPack=root;
    if(m_mini)m_mini->setPack(root);
    if(m_remote)m_remote->setCurrentPack(root);
    QSettings().setValue("pipeline/pack_root",root);
    applyPackSource(root);
}
void MainWindow::setAiPanelVisible(bool visible) {
    m_ai->setVisible(visible);
    if(m_aiToggle->isChecked()!=visible)m_aiToggle->setChecked(visible);
}
void MainWindow::bringToFront() {
    if (isMinimized()) setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
#ifdef Q_OS_WIN
    // Windows only lets the foreground process take focus; flash-free fallback.
    SetForegroundWindow(reinterpret_cast<HWND>(winId()));
#endif
}
void MainWindow::restoreLayout() {
    QSettings s;
    s.beginGroup("window");
    if(!restoreGeometry(s.value("geometry").toByteArray())) {
        if(auto* screen=QGuiApplication::primaryScreen()) {
            const auto area=screen->availableGeometry();
            resize(qMin(1440,area.width()*9/10),qMin(900,area.height()*9/10));
            move(area.center()-rect().center());
        }
    }
    m_splitter->restoreState(s.value("splitter").toByteArray());
    const bool ai=s.value("ai_panel",true).toBool();
    m_aiToggle->setChecked(ai);
    setAiPanelVisible(ai);
    showPage(s.value("page","dashboard").toString());
    if(m_current.isEmpty())showPage("dashboard");
    s.endGroup();
}
void MainWindow::saveLayout() {
    QSettings s;
    s.beginGroup("window");
    s.setValue("geometry",saveGeometry());
    s.setValue("splitter",m_splitter->saveState());
    s.setValue("ai_panel",m_aiToggle->isChecked());
    s.setValue("page",m_current);
    s.endGroup();
    m_packageBuilder->saveSettings();
}
void MainWindow::resetLayout() {
    QSettings s;
    s.remove("window");
    s.remove("package_builder/top_splitter");
    s.remove("package_builder/main_splitter");
    m_splitter->setSizes({200,qMax(600,width()-520),280});
    m_aiToggle->setChecked(true);
    QMessageBox::information(this,"MeshFlow","Panel sizes were reset. Package Builder panels return to their default sizes on the next start.");
}
void MainWindow::quitApplication() {
    m_quitting=true;
    if(!isVisible())bringToFront(); // the questions below need a visible parent
    if(!close())m_quitting=false;
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if(!m_quitting && m_tray && m_tray->isVisible()) {
        // The close button hides to the tray; running jobs keep going. Exit is in the tray menu.
        saveLayout();
        hide();
        event->ignore();
        if(!m_trayHintShown) {
            m_trayHintShown=true;
            m_tray->showMessage("MeshFlow",tr("MeshFlow keeps running in the notification area. Use Exit MeshFlow in its menu to quit."),
                                windowIcon(),4000);
        }
        return;
    }
    if(m_queue->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","The task queue is working on a pack. Close anyway? The current step is cancelled and can be "
                                                                 "retried later; a Blender or UEFN job keeps running on its own.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    if(m_packageBuilder->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","A build is running. Cancel it and close? Finished archives are kept; the unfinished one is removed.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    if(m_mediaGallery->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","Media Gallery is copying files. Cancel it and close? Files copied so far are kept.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    if(m_unreal->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","An Unreal workflow is running. Close anyway? A UE workflow is cancelled at its next "
                                                                 "safe boundary; a UEFN export keeps running on its own.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    if(m_marketplace->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","Marketplace Publishing is filling the Fab listing. Cancel it and close? Changes already made on the page stay.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    if(m_generation->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","AI 3D Generation is running. Close anyway? The queue is stopped after its current action; jobs created in Studio keep running there.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    if(m_blender->isStarting()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","Blender is still starting for the pipeline. Closing MeshFlow now stops that start and closes the new Blender. Close anyway?");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    saveLayout();
    m_dispatcher.cancelAll();
    m_dispatcher.waitForIdle(10000);
    if(m_tray)m_tray->hide();
    m_mini->hide(); // keeps the user's choice and position for the next start
    m_toasts->closeAll();
    event->accept();
    QMetaObject::invokeMethod(qApp,&QCoreApplication::quit,Qt::QueuedConnection);
}
}
