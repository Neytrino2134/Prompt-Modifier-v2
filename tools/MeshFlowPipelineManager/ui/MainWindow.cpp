#include "MainWindow.h"
#include "AiAssistantPanel.h"
#include "DashboardPage.h"
#include "MeshFlowTheme.h"
#include "NavigationPanel.h"
#include "PackageBuilderPage.h"
#include "PlaceholderPage.h"
#include "SettingsPage.h"
#include "Widgets.h"
#include "core/PipelineCatalog.h"
#include "core/ToolDispatcher.h"
#include "meshflow/MeshFlowIpc.h"
#include <QCloseEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTime>
#include <QToolButton>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <dwmapi.h>
#endif

namespace MeshFlow::Ui {
MainWindow::MainWindow(ToolDispatcher& dispatcher,bool channelListening,QWidget* parent):QMainWindow(parent),m_dispatcher(dispatcher) {
    setWindowTitle("MeshFlow Pipeline Manager v0.1");
    setWindowIcon(Theme::icon("cube",64,"#00d2ff"));
    setMinimumSize(980,620);

    auto* root=new QWidget(this);
    root->setObjectName("centralRoot");
    auto* rootLayout=new QHBoxLayout(root);
    rootLayout->setContentsMargins(0,0,0,0);
    rootLayout->setSpacing(0);
    m_splitter=new QSplitter(Qt::Horizontal,root);
    m_splitter->setHandleWidth(3);
    m_splitter->setChildrenCollapsible(false);
    m_nav=new NavigationPanel(m_splitter);
    m_stack=new QStackedWidget(m_splitter);
    m_ai=new AiAssistantPanel(dispatcher,m_splitter);
    m_splitter->addWidget(m_nav);
    m_splitter->addWidget(m_stack);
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
    setCentralWidget(root);
    connect(m_aiToggle,&QToolButton::toggled,this,&MainWindow::setAiPanelVisible);
    connect(m_ai,&AiAssistantPanel::collapseRequested,this,[this]{m_aiToggle->setChecked(false);});

    // Pages.
    auto* dashboard=new DashboardPage(dispatcher.registry(),m_stack);
    connect(dashboard,&DashboardPage::pageRequested,this,&MainWindow::showPage);
    m_pages.insert("dashboard",dashboard);
    m_packageBuilder=new PackageBuilderPage(dispatcher,m_stack);
    connect(m_packageBuilder,&PackageBuilderPage::grantedFoldersChanged,m_ai,&AiAssistantPanel::refreshGrantedFolders);
    m_pages.insert("package_builder",m_packageBuilder);
    auto* settings=new SettingsPage(m_stack);
    connect(settings,&SettingsPage::resetLayoutRequested,this,&MainWindow::resetLayout);
    m_pages.insert("settings",settings);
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
    for(auto* page:std::as_const(m_pages))m_stack->addWidget(page);
    connect(m_nav,&NavigationPanel::pageRequested,this,&MainWindow::showPage);
    m_ai->refreshGrantedFolders();
    restoreLayout();
}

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
                                     "(JSON, see src/meshflow/MeshFlowIpc.h) are shown below as they arrive but are not processed in v0.1.",box));
    m_channelLog=new QListWidget(box);
    m_channelLog->setSelectionMode(QAbstractItemView::NoSelection);
    m_channelLog->setMinimumHeight(120);
    layout->addWidget(m_channelLog);
    return box;
}
void MainWindow::onChannelMessage(const QJsonObject& message) {
    if(!m_channelLog)return;
    m_channelLog->addItem(QStringLiteral("%1  %2  %3 (not processed in v0.1)").arg(QTime::currentTime().toString("HH:mm:ss"),
        message.value("type").toString(),QString::fromUtf8(QJsonDocument(message.value("payload").toObject()).toJson(QJsonDocument::Compact)).left(300)));
}

void MainWindow::showPage(const QString& id) {
    auto* page=m_pages.value(id);
    if(!page)return;
    m_current=id;
    m_stack->setCurrentWidget(page);
    m_nav->setCurrent(id);
}
void MainWindow::setAiPanelVisible(bool visible) {
    m_ai->setVisible(visible);
    if(m_aiToggle->isChecked()!=visible)m_aiToggle->setChecked(visible);
}
void MainWindow::bringToFront() {
    if(isMinimized())showNormal();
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
void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
#ifdef Q_OS_WIN
    const BOOL dark=TRUE;
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()),20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/,&dark,sizeof(dark));
#endif
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if(m_packageBuilder->isBusy()) {
        const auto answer=QMessageBox::question(this,"MeshFlow","A build is running. Cancel it and close? Finished archives are kept; the unfinished one is removed.");
        if(answer!=QMessageBox::Yes) {event->ignore();return;}
    }
    saveLayout();
    m_dispatcher.cancelAll();
    m_dispatcher.waitForIdle(10000);
    event->accept();
}
}
