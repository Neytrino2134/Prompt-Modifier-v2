#include "SettingsPage.h"
#include "Notifications.h"
#include "Widgets.h"
#include "meshflow/MeshFlowIpc.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include "modules/MediaGallery/MediaGallery.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Motion/MotionBridge.h"
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLineEdit>
#include <functional>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
bool SettingsPage::singleInstance() {return QSettings().value("app/single_instance",true).toBool();}
bool SettingsPage::agentAutoApprove() {return QSettings().value("agent/auto_approve",true).toBool();}
qint64 SettingsPage::largeArchiveBytes() {return qint64(QSettings().value("package/large_archive_mb",4096).toInt())*1024*1024;}

SettingsPage::SettingsPage(QWidget* parent):QWidget(parent) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("gear","Settings","MeshFlow application settings. Package Builder options live on its own page and are remembered there."));
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(18,16,18,16);
    bodyLayout->setSpacing(12);

    auto* app=new QGroupBox("Application",body);
    auto* appForm=new QFormLayout(app);
    auto* single=new QCheckBox("Bring the running window to front instead of starting a second copy",app);
    single->setChecked(singleInstance());
    connect(single,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("app/single_instance",on);});
    appForm->addRow(single);
    auto* reset=new QPushButton("Reset Window Layout",app);
    connect(reset,&QPushButton::clicked,this,&SettingsPage::resetLayoutRequested);
    appForm->addRow(reset);
    bodyLayout->addWidget(app);

    auto* agent=new QGroupBox("AI Agent Control",body);
    auto* agentForm=new QFormLayout(agent);
    auto* autoApprove=new QCheckBox("Agent calls run without confirmation dialogs (Submit for review still needs approved=true)",agent);
    autoApprove->setChecked(agentAutoApprove());
    connect(autoApprove,&QCheckBox::toggled,this,[this](bool on){QSettings().setValue("agent/auto_approve",on);emit agentControlChanged(on);});
    agentForm->addRow(autoApprove);
    auto* agentNote=new QLabel("Agents send jobs with MeshFlowPipelineManager.exe --agent-request (see AGENTS.md). They run in this window's core "
                               "and show in the AI Assistant tool calls; only the folders granted in the request or in the UI are reachable.",agent);
    agentNote->setWordWrap(true);
    agentForm->addRow(agentNote);
    bodyLayout->addWidget(agent);

    auto* notify=new QGroupBox("Notifications",body);
    auto* notifyForm=new QFormLayout(notify);
    auto* popups=new QCheckBox("Show a popup in the corner of the screen when a task finishes",notify);
    popups->setChecked(ToastManager::popupsEnabled());
    auto* failures=new QCheckBox("Also show a popup when a task fails",notify);
    failures->setChecked(ToastManager::failurePopupsEnabled());
    failures->setEnabled(popups->isChecked());
    connect(popups,&QCheckBox::toggled,this,[failures](bool on){QSettings().setValue("notifications/popups",on);failures->setEnabled(on);});
    connect(failures,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("notifications/failures",on);});
    notifyForm->addRow(popups);
    notifyForm->addRow(failures);
    auto* test=new QPushButton("Show Test Notification",notify);
    connect(test,&QPushButton::clicked,this,&SettingsPage::testNotificationRequested);
    notifyForm->addRow(test);
    notifyForm->addRow(makeMutedLabel("Reported: tasks that change files or listings, any task longer than 10 seconds and the Blender pipeline. "
                                      "Quick checks stay silent.",notify));
    bodyLayout->addWidget(notify);

    auto* packages=new QGroupBox("Package Builder",body);
    auto* packageForm=new QFormLayout(packages);
    auto* large=new QSpinBox(packages);
    large->setRange(1,1024*1024);
    large->setSuffix(" MB");
    large->setValue(QSettings().value("package/large_archive_mb",4096).toInt());
    connect(large,&QSpinBox::valueChanged,this,[this](int mb){QSettings().setValue("package/large_archive_mb",mb);emit largeArchiveLimitChanged();});
    packageForm->addRow("Warn about archives larger than",large);
    bodyLayout->addWidget(packages);

    // Blender worker for Blender Processing (AI Retopo Toolkit agent API).
    auto* blender=new QGroupBox("Blender Processing",body);
    auto* blenderForm=new QFormLayout(blender);
    const auto config=Blender::WorkerConfig::load();
    const auto pathRow=[this,blender](const QString& value,const QString& placeholder,std::function<QString(const QString&)> choose,std::function<void(const QString&)> store,
                                      QWidget* parentBox=nullptr,bool media=false) {
        auto* row=new QWidget(parentBox?parentBox:blender);
        auto* rowLayout=new QHBoxLayout(row);
        rowLayout->setContentsMargins(0,0,0,0);
        auto* edit=new QLineEdit(QDir::toNativeSeparators(value),row);
        edit->setPlaceholderText(placeholder);
        edit->setClearButtonEnabled(true);
        rowLayout->addWidget(edit,1);
        auto* browse=new QPushButton("Browse…",row);
        browse->setCursor(Qt::PointingHandCursor);
        rowLayout->addWidget(browse);
        const auto changed=[this,media]{if(media)emit mediaGallerySettingsChanged();else emit blenderSettingsChanged();};
        connect(edit,&QLineEdit::editingFinished,this,[edit,store,changed]{store(QDir::fromNativeSeparators(edit->text().trimmed()));changed();});
        connect(browse,&QPushButton::clicked,this,[edit,choose,store,changed]{
            const auto chosen=choose(edit->text().trimmed());
            if(chosen.isEmpty())return;
            edit->setText(QDir::toNativeSeparators(chosen));
            store(chosen);
            changed();
        });
        return row;
    };
    const auto update=[](auto apply){auto c=Blender::WorkerConfig::load();apply(c);c.save();};
    blenderForm->addRow("Blender (exe or folder)",pathRow(config.blenderPath,Blender::WorkerConfig::defaultBlenderPath(),
        [this](const QString& current){return QFileDialog::getExistingDirectory(this,"Choose the Blender folder (with blender.exe)",current);},
        [update](const QString& v){update([&](Blender::WorkerConfig& c){c.blenderPath=v;});}));
    blenderForm->addRow("Bridge script",pathRow(config.bootstrapScript,Blender::WorkerConfig::defaultBootstrapScript(),
        [this](const QString& current){return QFileDialog::getOpenFileName(this,"Choose start_bridge.py of AI Retopo Toolkit",current,"Python (*.py)");},
        [update](const QString& v){update([&](Blender::WorkerConfig& c){c.bootstrapScript=v;});}));
    blenderForm->addRow("Approved scripts manifest",pathRow(config.scriptsManifest,"Optional JSON manifest of locally approved scripts",
        [this](const QString& current){return QFileDialog::getOpenFileName(this,"Choose the approved scripts manifest",current,"JSON (*.json)");},
        [update](const QString& v){update([&](Blender::WorkerConfig& c){c.scriptsManifest=v;});}));
    blenderForm->addRow(makeMutedLabel("Blender starts interactively with your normal user profile; AI Retopo Toolkit and Quad Remesher must be enabled there. "
                                       "The bridge script is scripts/agent/start_bridge.py in the AI Retopo Toolkit repository.",blender));
    bodyLayout->addWidget(blender);

    // MeshFlow Motion makes the Media Gallery (Output/MediaGallery/FAB). Empty = find the installed one.
    auto* motion=new QGroupBox("Media Gallery · MeshFlow Motion",body);
    auto* motionForm=new QFormLayout(motion);
    const auto motionStatusText=[]{
        const auto s=Motion::motionStatus();
        return s.value("available").toBool()?QStringLiteral("Uses %1").arg(s.value("executable").toString()):s.value("reason").toString();
    };
    auto* motionStatus=makeMutedLabel(motionStatusText(),motion);
    motionForm->addRow("MeshFlow Motion.exe",pathRow(Motion::MotionConfig::load().executable,"Found automatically when installed",
        [this](const QString& current){return QFileDialog::getOpenFileName(this,"Choose MeshFlow Motion.exe",current,"Programs (*.exe)");},
        [motionStatus,motionStatusText](const QString& v){auto c=Motion::MotionConfig::load();c.executable=v;c.save();motionStatus->setText(motionStatusText());},motion,true));
    motionForm->addRow(motionStatus);
    motionForm->addRow(makeMutedLabel("Render with Motion renders the Fab gallery into <pack>\Output\MediaGallery\FAB; Marketplace uploads that folder. "
                                       "Leave the field empty to use the installed MeshFlow Motion.",motion));
    bodyLayout->addWidget(motion);

    // Photoshop environment of the Media Gallery stage (Manual tab). An empty field falls back to the default.
    auto* media=new QGroupBox("Media Gallery · Manual (Photoshop)",body);
    auto* mediaForm=new QFormLayout(media);
    const auto gallery=Media::GalleryConfig::load();
    const auto defaults=Media::GalleryConfig::defaults();
    const auto updateMedia=[](auto apply){auto c=Media::GalleryConfig::load();apply(c);c.save();};
    const auto chooseFile=[this](const QString& title,const QString& filter){
        return std::function<QString(const QString&)>([this,title,filter](const QString& current){return QFileDialog::getOpenFileName(this,title,current,filter);});
    };
    const auto chooseFolder=[this](const QString& title){
        return std::function<QString(const QString&)>([this,title](const QString& current){return QFileDialog::getExistingDirectory(this,title,current);});
    };
    mediaForm->addRow("Photoshop",pathRow(gallery.photoshopPath,defaults.photoshopPath,chooseFile("Choose Photoshop.exe","Programs (*.exe)"),
        [updateMedia](const QString& v){updateMedia([&](Media::GalleryConfig& c){c.photoshopPath=v;});},media,true));
    mediaForm->addRow("Gallery template",pathRow(gallery.galleryTemplate,defaults.galleryTemplate,chooseFile("Choose the FAB media gallery PSD","Photoshop (*.psd *.psb)"),
        [updateMedia](const QString& v){updateMedia([&](Media::GalleryConfig& c){c.galleryTemplate=v;});},media,true));
    mediaForm->addRow("Assets template",pathRow(gallery.assetsTemplate,defaults.assetsTemplate,chooseFile("Choose the all-assets PSD","Photoshop (*.psd *.psb)"),
        [updateMedia](const QString& v){updateMedia([&](Media::GalleryConfig& c){c.assetsTemplate=v;});},media,true));
    mediaForm->addRow("!Renders folder",pathRow(gallery.rendersDir,defaults.rendersDir,chooseFolder("Choose the template's !Renders folder"),
        [updateMedia](const QString& v){updateMedia([&](Media::GalleryConfig& c){c.rendersDir=v;});},media,true));
    mediaForm->addRow("!UnrealRenders folder",pathRow(gallery.unrealRendersDir,defaults.unrealRendersDir,chooseFolder("Choose the template's !UnrealRenders folder"),
        [updateMedia](const QString& v){updateMedia([&](Media::GalleryConfig& c){c.unrealRendersDir=v;});},media,true));
    mediaForm->addRow("Gallery export folder",pathRow(gallery.resultsDir,defaults.resultsDir,chooseFolder("Choose the folder Photoshop exports the gallery to"),
        [updateMedia](const QString& v){updateMedia([&](Media::GalleryConfig& c){c.resultsDir=v;});},media,true));
    mediaForm->addRow(makeMutedLabel("Copy Assets replaces files in the two template folders; Copy Results to Pack copies the export folder to "
                                     "<pack>\\MediaGallery\\FAB. Clear a field to return to its default.",media));
    bodyLayout->addWidget(media);

    // FAB Publisher Assistant (Chrome extension) Agent Bridge of the Marketplace Publishing stage.
    auto* market=new QGroupBox("Marketplace · FAB Publisher Assistant",body);
    auto* marketForm=new QFormLayout(market);
    const auto bridge=Market::BridgeConfig::load();
    const auto updateBridge=[this](auto apply){auto c=Market::BridgeConfig::load();apply(c);c.save();emit marketplaceSettingsChanged();};
    {
        auto* row=new QWidget(market);
        auto* rowLayout=new QHBoxLayout(row);
        rowLayout->setContentsMargins(0,0,0,0);
        auto* edit=new QLineEdit(QDir::toNativeSeparators(bridge.extensionDir),row);
        edit->setPlaceholderText(QDir::toNativeSeparators(Market::BridgeConfig::defaults().extensionDir));
        edit->setClearButtonEnabled(true);
        rowLayout->addWidget(edit,1);
        auto* browse=new QPushButton("Browse…",row);
        browse->setCursor(Qt::PointingHandCursor);
        rowLayout->addWidget(browse);
        connect(edit,&QLineEdit::editingFinished,this,[edit,updateBridge]{
            const QString v=QDir::fromNativeSeparators(edit->text().trimmed());
            updateBridge([&](Market::BridgeConfig& c){c.extensionDir=v.isEmpty()?Market::BridgeConfig::defaults().extensionDir:v;});
        });
        connect(browse,&QPushButton::clicked,this,[this,edit,updateBridge]{
            const auto chosen=QFileDialog::getExistingDirectory(this,"Choose the Fab-Publisher-Assistant-Chrome folder",edit->text().trimmed());
            if(chosen.isEmpty())return;
            edit->setText(QDir::toNativeSeparators(chosen));
            updateBridge([&](Market::BridgeConfig& c){c.extensionDir=chosen;});
        });
        marketForm->addRow("Extension folder",row);
    }
    auto* port=new QSpinBox(market);
    port->setRange(1024,65535);
    port->setValue(bridge.port);
    connect(port,&QSpinBox::editingFinished,this,[port,updateBridge]{updateBridge([&](Market::BridgeConfig& c){c.port=port->value();});});
    marketForm->addRow("Bridge port",port);
    auto* token=new QLineEdit(bridge.token,market);
    token->setEchoMode(QLineEdit::Password);
    token->setPlaceholderText("Empty: read from <extension folder>\\bridge\\.bridge-token");
    token->setClearButtonEnabled(true);
    connect(token,&QLineEdit::editingFinished,this,[token,updateBridge]{updateBridge([&](Market::BridgeConfig& c){c.token=token->text().trimmed();});});
    marketForm->addRow("Access token",token);
    auto* autoStart=new QCheckBox("Start the bridge automatically when a Marketplace action finds none",market);
    autoStart->setChecked(bridge.autoStart);
    connect(autoStart,&QCheckBox::toggled,this,[updateBridge](bool on){updateBridge([&](Market::BridgeConfig& c){c.autoStart=on;});});
    marketForm->addRow(autoStart);
    marketForm->addRow(makeMutedLabel("Start Bridge runs npm run bridge on this port. MeshFlow also finds a running bridge on ports 47821–47830; "
                                      "the side panel (Agent Control) must use the same port and token.",market));
    bodyLayout->addWidget(market);

    auto* integration=new QGroupBox("Prompt Modifier 2",body);
    auto* integrationLayout=new QVBoxLayout(integration);
    integrationLayout->addWidget(makeMutedLabel(QStringLiteral(
        "PM2 starts MeshFlow from Tools → MeshFlow Pipeline Manager; the path to this executable is set in PM2 under the same menu. "
        "MeshFlow listens on the local channel \"%1\" for JSON messages (see src/meshflow/MeshFlowIpc.h). "
        "v0.1 only handles \"activate\"; project and concept messages are logged but not processed yet.").arg(MeshFlowIpc::serverName()),integration));
    integrationLayout->addWidget(makeMutedLabel(QStringLiteral("Settings file: %1").arg(QDir::toNativeSeparators(QSettings().fileName())),integration));
    bodyLayout->addWidget(integration);
    bodyLayout->addStretch(1);
    layout->addWidget(body,1);
}
}
