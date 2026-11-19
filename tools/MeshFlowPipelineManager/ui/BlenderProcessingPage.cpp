#include "BlenderProcessingPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QRegularExpression>
#include <QScrollBar>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
using namespace MeshFlow::Blender;
namespace {
QString duration(double seconds) {
    if(seconds<0)return QStringLiteral("—");
    const qint64 s=qint64(seconds);
    if(s>=3600)return QStringLiteral("%1 h %2 min").arg(s/3600).arg((s%3600)/60,2,10,QChar('0'));
    if(s>=60)return QStringLiteral("%1 min %2 s").arg(s/60).arg(s%60,2,10,QChar('0'));
    return QStringLiteral("%1 s").arg(s);
}
ChipState chipFor(JobState state,bool stalled) {
    switch(state) {
    case JobState::Completed:return ChipState::Ready;
    case JobState::Failed:case JobState::Interrupted:return ChipState::Error;
    case JobState::Paused:case JobState::Dispatched:return ChipState::Warning;
    case JobState::Running:return stalled?ChipState::Warning:ChipState::Busy;
    default:return ChipState::Busy;
    }
}
QString stateTitle(JobState state) {
    switch(state) {
    case JobState::Launching:return QStringLiteral("Starting Blender");
    case JobState::Pending:return QStringLiteral("Submitted");
    case JobState::Running:return QStringLiteral("Running");
    case JobState::Paused:return QStringLiteral("Paused");
    case JobState::Completed:return QStringLiteral("Completed");
    case JobState::Failed:return QStringLiteral("Failed");
    case JobState::Dispatched:return QStringLiteral("Needs attention");
    case JobState::Interrupted:return QStringLiteral("Interrupted");
    }
    return {};
}
// Stage codes such as WAIT_REMESH read as "Wait remesh".
QString humanize(QString text) {
    static const QRegularExpression code(QStringLiteral("^[A-Z0-9_]+$"));
    if(text.isEmpty() || !code.match(text).hasMatch())return text;
    text=text.toLower().replace('_',' ');
    text[0]=text[0].toUpper();
    return text;
}
QPushButton* linkButton(const QString& text,const QString& icon,QWidget* parent) {
    auto* button=new QPushButton(Theme::icon(icon,16),text,parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setEnabled(false);
    return button;
}
}

BlenderProcessingPage::BlenderProcessingPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("stack","Blender Processing",
        "AI Retopo Toolkit in Blender: Phase 1 (import, remesh, UV, saves) and Phase 2 (restore, LODs, rename, export, render) for a pack folder.",&m_headerChip,this));

    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(18,16,18,16);
    bodyLayout->setSpacing(12);
    auto* top=new QHBoxLayout;
    top->setSpacing(12);
    top->addWidget(createPackBox(),3);
    top->addWidget(createWorkerBox(),2);
    bodyLayout->addLayout(top);
    bodyLayout->addWidget(createProductionBox(),1);
    layout->addWidget(body,1);

    // Calls of blender.pipeline_start (from this page or the AI agent) own the job record
    // until Blender has taken the request; the monitor only reads it meanwhile.
    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        if(call->toolId()!=QLatin1String("blender.pipeline_start"))return;
        ++m_agentStarts;
        connect(call,&ToolCall::finished,this,[this](const ToolResult&){m_agentStarts=qMax(0,m_agentStarts-1);poll();});
    });

    m_timer=new QTimer(this);
    m_timer->setInterval(1500);
    connect(m_timer,&QTimer::timeout,this,&BlenderProcessingPage::poll);
    m_timer->start();

    QSettings s;
    m_format->setCurrentText(s.value("blender/last_format","AUTO").toString());
    const QString last=s.value("blender/last_source").toString();
    if(!last.isEmpty()) {m_source->setText(last);sourceChanged();}
    refreshWorker();
    updateCheck();
    QTimer::singleShot(0,this,&BlenderProcessingPage::poll);
}

bool BlenderProcessingPage::isStarting() const {return m_call!=nullptr;}

QWidget* BlenderProcessingPage::createPackBox() {
    auto* box=new QGroupBox("Pack",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1,1);

    grid->addWidget(new QLabel("Source folder",box),0,0);
    m_source=new QLineEdit(box);
    m_source->setPlaceholderText("Pack folder with the source meshes, e.g. D:\\Work\\3D Stocks\\3D Asset Packs\\!NewPackFixes\\!Test3");
    m_source->setClearButtonEnabled(true);
    grid->addWidget(m_source,0,1);
    auto* browse=new QPushButton(Theme::icon("folder",16),"Browse…",box);
    browse->setCursor(Qt::PointingHandCursor);
    grid->addWidget(browse,0,2);

    grid->addWidget(new QLabel("Asset name",box),1,0);
    m_asset=new QLineEdit(box);
    m_asset->setPlaceholderText("From the folder name");
    grid->addWidget(m_asset,1,1,1,2);

    grid->addWidget(new QLabel("Input format",box),2,0);
    m_format=new QComboBox(box);
    m_format->addItems(importFormats());
    m_format->setToolTip("AUTO imports every supported mesh: USD, FBX, OBJ, STL, GLB/GLTF, 3MF");
    grid->addWidget(m_format,2,1,Qt::AlignLeft);

    grid->addWidget(new QLabel("Working blend",box),3,0);
    m_blend=new QLabel("—",box);
    m_blend->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_blend->setWordWrap(true);
    grid->addWidget(m_blend,3,1,1,2);

    m_check=makeMutedLabel({},box);
    m_check->setTextFormat(Qt::RichText);
    grid->addWidget(m_check,4,0,1,3);

    m_start=new QPushButton(Theme::icon("play",16,"#ffffff"),"Start Phase 1 + Phase 2",box);
    UI::Design::role(m_start,"primary");
    m_start->setAutoDefault(false);
    m_start->setCursor(Qt::PointingHandCursor);
    m_start->setMinimumHeight(34);
    grid->addWidget(m_start,5,0,1,3);

    connect(browse,&QPushButton::clicked,this,&BlenderProcessingPage::chooseSource);
    connect(m_source,&QLineEdit::textChanged,this,&BlenderProcessingPage::sourceChanged);
    connect(m_asset,&QLineEdit::textEdited,this,[this]{m_assetEdited=!m_asset->text().trimmed().isEmpty();updateCheck();});
    connect(m_format,&QComboBox::currentTextChanged,this,&BlenderProcessingPage::updateCheck);
    connect(m_start,&QPushButton::clicked,this,&BlenderProcessingPage::start);
    return box;
}

QWidget* BlenderProcessingPage::createWorkerBox() {
    auto* box=new QGroupBox("Blender worker",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1,1);
    grid->addWidget(new QLabel("Blender",box),0,0,Qt::AlignTop);
    m_blenderPath=makeMutedLabel({},box);
    m_blenderPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(m_blenderPath,0,1);
    grid->addWidget(new QLabel("Bridge",box),1,0,Qt::AlignTop);
    m_bridgePath=makeMutedLabel({},box);
    m_bridgePath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(m_bridgePath,1,1);
    m_workerChip=makeChip("…",ChipState::Idle,box);
    grid->addWidget(m_workerChip,2,0,1,2,Qt::AlignLeft);
    grid->addWidget(makeMutedLabel("Blender starts in interactive mode with your normal user profile (Quad Remesher and the "
                                   "processing, baking, export and render presets come from it). Keep that Blender window open until the job ends.",box),3,0,1,2);
    auto* change=new QPushButton(Theme::icon("gear",16),"Change in Settings",box);
    change->setCursor(Qt::PointingHandCursor);
    connect(change,&QPushButton::clicked,this,&BlenderProcessingPage::settingsRequested);
    grid->addWidget(change,4,0,1,2,Qt::AlignLeft);
    grid->setRowStretch(5,1);
    return box;
}

QWidget* BlenderProcessingPage::createProductionBox() {
    auto* box=new QGroupBox("Production",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(10);

    auto* head=new QHBoxLayout;
    m_stateChip=makeChip("Idle",ChipState::Idle,box);
    head->addWidget(m_stateChip);
    m_jobTitle=new QLabel("No job yet",box);
    m_jobTitle->setObjectName("cardTitle");
    head->addWidget(m_jobTitle);
    head->addStretch(1);
    m_message=makeMutedLabel({},box);
    m_message->setWordWrap(false);
    head->addWidget(m_message);
    layout->addLayout(head);

    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1000);
    m_progress->setValue(0);
    m_progress->setFormat("—");
    layout->addWidget(m_progress);

    auto* fields=new QGridLayout;
    fields->setHorizontalSpacing(18);
    fields->setVerticalSpacing(6);
    const QList<QPair<QString,QString>> names={
        {"phase","Phase"},{"stage","Stage"},{"assets","Assets"},{"file","Current file"},
        {"elapsed","Elapsed"},{"eta","ETA"},{"remesh","Quad Remesher"},{"phase2","Phase 2"},
        {"render","Render"},{"heartbeat","Blender heartbeat"}};
    for(int i=0;i<names.size();++i) {
        const int row=i/2,column=(i%2)*2;
        auto* name=new QLabel(names[i].second,box);
        name->setStyleSheet("color:#7f98b3;");
        fields->addWidget(name,row,column,Qt::AlignTop);
        auto* value=new QLabel("—",box);
        value->setWordWrap(true);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        // Never squeeze a row below one text line when the window is short.
        name->setMinimumHeight(name->fontMetrics().lineSpacing()+2);
        value->setMinimumHeight(value->fontMetrics().lineSpacing()+2);
        fields->addWidget(value,row,column+1,Qt::AlignTop);
        m_fields.insert(names[i].first,value);
    }
    fields->setColumnStretch(1,1);
    fields->setColumnStretch(3,1);
    layout->addLayout(fields);

    m_result=new QLabel(box);
    m_result->setWordWrap(true);
    m_result->setTextFormat(Qt::RichText);
    m_result->hide();
    layout->addWidget(m_result);
    m_issues=new QListWidget(box);
    m_issues->setSelectionMode(QAbstractItemView::NoSelection);
    m_issues->setMaximumHeight(130);
    m_issues->setWordWrap(true);
    m_issues->hide();
    layout->addWidget(m_issues);

    auto* links=new QHBoxLayout;
    links->setSpacing(6);
    m_openBlend=linkButton("Working blend","document",box);
    m_openFolder=linkButton("Pack folder","folder",box);
    m_phase1Report=linkButton("Phase 1 log","console",box);
    m_phase2Report=linkButton("Phase 2 log","console",box);
    m_consoleLog=linkButton("Blender console","console",box);
    m_closeBlender=linkButton("Close Blender","close",box);
    for(auto* button:{m_openBlend,m_openFolder,m_phase1Report,m_phase2Report,m_consoleLog})links->addWidget(button);
    links->addStretch(1);
    links->addWidget(m_closeBlender);
    layout->addLayout(links);
    connect(m_openBlend,&QPushButton::clicked,this,[this]{openPath(m_record.lastStatus.value("blend").toString(m_record.blendPath));});
    connect(m_openFolder,&QPushButton::clicked,this,[this]{openPath(m_record.sourceDir);});
    connect(m_phase1Report,&QPushButton::clicked,this,[this]{openPath(m_record.lastStatus.value("phase1_report").toString());});
    connect(m_phase2Report,&QPushButton::clicked,this,[this]{openPath(m_record.lastStatus.value("phase2_report").toString());});
    connect(m_consoleLog,&QPushButton::clicked,this,[this]{openPath(Session(m_record.sessionDir).logFile());});
    connect(m_closeBlender,&QPushButton::clicked,this,&BlenderProcessingPage::closeBlender);

    m_log=new QPlainTextEdit(box);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    m_log->setMinimumHeight(110);
    layout->addWidget(m_log,1);
    return box;
}

void BlenderProcessingPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refreshWorker();
    updateCheck();
}

void BlenderProcessingPage::chooseSource() {
    QString start=m_source->text().trimmed();
    if(start.isEmpty())start=QSettings().value("blender/last_source").toString();
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the pack folder",start);
    if(!dir.isEmpty())m_source->setText(QDir::toNativeSeparators(dir));
}
void BlenderProcessingPage::sourceChanged() {
    if(!m_assetEdited)m_asset->setText(defaultAssetName(m_source->text().trimmed()));
    updateCheck();
}

void BlenderProcessingPage::updateCheck() {
    const QString source=m_source->text().trimmed();
    const QString name=m_asset->text().trimmed().isEmpty()?defaultAssetName(source):m_asset->text().trimmed();
    if(source.isEmpty()) {
        m_blend->setText("—");
        m_check->setText("Choose a pack folder. Every supported mesh in it and its subfolders becomes one asset.");
        m_checkErrors={QStringLiteral("Choose the pack folder.")};
    } else {
        const auto check=checkSource(source,name,m_format->currentText());
        m_checkErrors=check.errors;
        // The pack of the shown job: its own working blend is not an error to report.
        if(!m_record.jobId.isEmpty() && QDir::cleanPath(m_record.sourceDir).compare(QDir::cleanPath(source),Qt::CaseInsensitive)==0) {
            m_blend->setText(QDir::toNativeSeparators(m_record.blendPath));
            m_check->setText(QStringLiteral("This pack belongs to job %1 (%2). Choose a fresh pack folder for a new run.")
                .arg(m_record.jobId.left(8),stateTitle(m_record.state).toLower()));
            if(m_checkErrors.isEmpty())m_checkErrors<<QStringLiteral("This pack was already started from MeshFlow.");
        } else {
        m_blend->setText(check.blendPath.isEmpty()?QStringLiteral("—"):check.blendPath);
        QStringList lines;
        for(const auto& e:check.errors)lines<<QStringLiteral("<span style='color:#f0687a'>✕ %1</span>").arg(e.toHtmlEscaped());
        if(!check.meshes.isEmpty()) {
            QStringList shown=check.meshes.mid(0,6);
            for(auto& m:shown)m=m.toHtmlEscaped();
            lines<<QStringLiteral("<span style='color:#34d399'>%1 source mesh(es)</span>: %2%3").arg(check.meshes.size())
                   .arg(shown.join(", ")).arg(check.meshes.size()>6?QStringLiteral(", …"):QString());
        }
        if(normalizeAssetName(name)!=name && !normalizeAssetName(name).isEmpty())
            lines<<QStringLiteral("Asset name is normalized to <b>%1</b>").arg(normalizeAssetName(name).toHtmlEscaped());
        m_check->setText(lines.join("<br>"));
        }
    }
    const auto config=WorkerConfig::load();
    const bool workerOk=config.problems().isEmpty();
    const auto active=m_store.active();
    const bool busy=m_call || m_agentStarts>0 || (active && !isTerminal(active->state));
    m_start->setEnabled(m_checkErrors.isEmpty() && workerOk && !busy);
    m_start->setToolTip(busy?QStringLiteral("A Blender pipeline is running"):!workerOk?config.problems().join('\n'):m_checkErrors.join('\n'));
}

void BlenderProcessingPage::refreshWorker() {
    const auto config=WorkerConfig::load();
    const QString exe=config.blenderExecutable();
    m_blenderPath->setText(exe.isEmpty()?QDir::toNativeSeparators(config.blenderPath):exe);
    m_bridgePath->setText(QDir::toNativeSeparators(config.bootstrapScript));
    const auto problems=config.problems();
    setChip(m_workerChip,problems.isEmpty()?QStringLiteral("Ready"):QStringLiteral("Not configured"),problems.isEmpty()?ChipState::Ready:ChipState::Error);
    m_workerChip->setToolTip(problems.join('\n'));
    setChip(m_headerChip,problems.isEmpty()?QStringLiteral("Ready"):QStringLiteral("Not configured"),problems.isEmpty()?ChipState::Ready:ChipState::Warning);
}

void BlenderProcessingPage::start() {
    updateCheck();
    if(!m_start->isEnabled())return;
    const QString source=QDir::toNativeSeparators(QDir::cleanPath(m_source->text().trimmed()));
    const QString name=normalizeAssetName(m_asset->text().trimmed().isEmpty()?defaultAssetName(source):m_asset->text().trimmed());
    const auto check=checkSource(source,name,m_format->currentText());
    const auto answer=QMessageBox::question(this,"Start Blender pipeline",
        QStringLiteral("Blender will start and run Phase 1 + Phase 2 for %1 source mesh(es).\n\n"
                       "Pack folder: %2\nAsset name: %3\nWorking blend: %4\n\n"
                       "The toolkit writes the working blend, generated blends, textures, exports, renders and reports into the pack folder. Start?")
            .arg(check.meshes.size()).arg(source,name,check.blendPath));
    if(answer!=QMessageBox::Yes)return;
    QSettings s;
    s.setValue("blender/last_source",source);
    s.setValue("blender/last_format",m_format->currentText());
    m_log->clear();
    m_shownJob.clear();
    appendLog(QStringLiteral("Starting the pipeline for %1").arg(source));
    const QJsonObject args{{"source_dir",source},{"asset_name",name},{"import_format",m_format->currentText()}};
    m_call=m_dispatcher.invokeAsync("blender.pipeline_start",args,Caller::Ui);
    connect(m_call,&ToolCall::logMessage,this,[this](LogLevel level,const QString& text){
        appendLog(text,level==LogLevel::Error?QStringLiteral("#f0687a"):level==LogLevel::Warning?QStringLiteral("#f5b84b"):QString());
    });
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){if(!p.current.isEmpty())m_message->setText(p.current);});
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        if(result.ok)appendLog(QStringLiteral("Blender accepted job %1").arg(result.data.value("job_id").toString()),"#34d399");
        else if(!result.cancelled) {
            appendLog(result.error,"#f0687a");
            QMessageBox::warning(this,"Blender pipeline",result.error);
        }
        m_call=nullptr;
        updateCheck();
        poll();
    });
    updateCheck();
}

void BlenderProcessingPage::poll() {
    auto active=m_store.active();
    if(!active) {updateCheck();return;}
    Observation observation;
    JobRecord record=*active;
    if(m_call || m_agentStarts>0) {
        // The starting call owns the record; show what it stored.
        observation.state=record.state;
        observation.message=m_message->text();
        observation.status=record.lastStatus;
        observation.heartbeatAge=Session(record.sessionDir).heartbeatAge(nowUnix());
    } else {
        record=refreshJob(m_store,record,&observation);
    }
    render(record,observation);
    updateCheck();
}

void BlenderProcessingPage::render(const JobRecord& record,const Observation& observation) {
    const bool newJob=record.jobId!=m_shownJob;
    const JobState previous=m_shownState;
    m_record=record;
    m_shownJob=record.jobId;
    m_shownState=record.state;
    if(newJob) {
        m_lastStage.clear();
        appendLog(QStringLiteral("Job %1 · %2 · %3").arg(record.jobId.left(8),record.assetName,QDir::toNativeSeparators(record.sourceDir)));
    } else if(previous!=record.state) {
        appendLog(QStringLiteral("State: %1").arg(stateTitle(record.state)),
                  record.state==JobState::Completed?QStringLiteral("#34d399"):isTerminal(record.state)?QStringLiteral("#f0687a"):QString());
        if(isTerminal(record.state))QApplication::alert(window());
    }

    setChip(m_stateChip,stateTitle(record.state)+(observation.stalled?QStringLiteral(" · no heartbeat"):QString()),chipFor(record.state,observation.stalled));
    m_jobTitle->setText(QStringLiteral("%1  ·  %2").arg(record.assetName,QFileInfo(record.sourceDir).fileName()));
    m_message->setText(observation.message);

    const auto& s=record.lastStatus;
    const auto p=s.value("progress").toObject();
    const int phase=p.value("phase").toInt();
    const bool terminal=isTerminal(record.state);
    double percent=p.value("combined_percent").toDouble(-1);
    if(record.state==JobState::Completed)percent=100;
    if(percent>=0) {
        m_progress->setValue(qRound(qBound(0.0,percent,100.0)*10));
        m_progress->setFormat(QStringLiteral("%1 %").arg(percent,0,'f',1));
    } else {
        m_progress->setValue(0);
        m_progress->setFormat(terminal?QStringLiteral("—"):stateTitle(record.state));
    }

    QString phaseText=QStringLiteral("—");
    if(phase==1)phaseText=QStringLiteral("Phase 1 · import and remesh");
    else if(phase==2)phaseText=QStringLiteral("Phase 2 · finalization");
    else if(s.contains("handoff"))phaseText=QStringLiteral("Phase 1 → Phase 2 handoff (%1)").arg(s.value("handoff").toString());
    else if(record.state==JobState::Completed)phaseText=QStringLiteral("Phase 1 + Phase 2 done");
    m_fields["phase"]->setText(phaseText);

    QString stage=phase==2?p.value("phase2_pipeline_stage_label").toString():p.value("batch_stage").toString();
    stage=humanize(stage);

    if(phase==2 && !p.value("phase2_pipeline_detail").toString().isEmpty())stage+=QStringLiteral(" — ")+p.value("phase2_pipeline_detail").toString();
    m_fields["stage"]->setText(stage.isEmpty()?QStringLiteral("—"):stage);
    if(!stage.isEmpty() && stage!=m_lastStage && !terminal) {appendLog(stage);m_lastStage=stage;}

    const int total=p.value("batch_total_count").toInt();
    const int imported=p.value("batch_imported_count").toInt();
    const int failed=p.value("batch_failed_count").toInt();
    QString assets=total>0?QStringLiteral("%1 / %2 imported").arg(imported).arg(total):QStringLiteral("—");
    if(failed>0)assets+=QStringLiteral(" · <span style='color:#f0687a'>%1 failed</span>").arg(failed);
    if(phase==2 || p.value("phase2_pipeline_total").toInt()>0)
        assets+=QStringLiteral(" · Phase 2 %1 / %2").arg(p.value("phase2_pipeline_collection_index").toInt()).arg(p.value("phase2_pipeline_collection_total").toInt());
    m_fields["assets"]->setText(assets);
    m_fields["file"]->setText(terminal||p.value("batch_current_file").toString().isEmpty()?QStringLiteral("—"):QFileInfo(p.value("batch_current_file").toString()).fileName());

    const double end=terminal&&record.finishedAt>0?record.finishedAt:nowUnix();
    m_fields["elapsed"]->setText(record.startedAt>0?duration(end-record.startedAt):QStringLiteral("—"));
    double eta=phase==2?p.value("phase2_pipeline_stage_eta").toDouble(-1):p.value("batch_eta_seconds").toDouble(-1);
    m_fields["eta"]->setText(!terminal && eta>0?duration(eta)+(phase==2?QStringLiteral(" (stage)"):QString()):QStringLiteral("—"));

    const auto remesh=p.value("remesh").toObject();
    const QString remeshMessage=humanize(remesh.value("message").toString());
    m_fields["remesh"]->setText(phase==1||remesh.value("percent").toDouble()>0
        ?QStringLiteral("%1 %%2").arg(remesh.value("percent").toDouble(),0,'f',0).arg(remeshMessage.isEmpty()?QString():QStringLiteral(" · ")+remeshMessage)
        :QStringLiteral("—"));
    const QString p2status=p.value("phase2_pipeline_status").toString();
    m_fields["phase2"]->setText(phase==2||p.value("phase2_done_count").toInt()>0
        ?QStringLiteral("%1 done · %2 failed · %3 skipped%4").arg(p.value("phase2_done_count").toInt()).arg(p.value("phase2_failed_count").toInt())
            .arg(p.value("phase2_skipped_count").toInt()).arg(p2status.isEmpty()?QString():QStringLiteral(" · ")+p2status)
        :QStringLiteral("—"));
    const auto render=p.value("render").toObject();
    m_fields["render"]->setText(render.value("total").toInt()>0
        ?QStringLiteral("%1 / %2%3").arg(render.value("completed").toInt()).arg(render.value("total").toInt()).arg(render.value("running").toBool()?QStringLiteral(" · rendering"):QString())
        :QStringLiteral("—"));
    m_fields["heartbeat"]->setText(observation.heartbeatAge<0?QStringLiteral("—"):QStringLiteral("%1 s ago · pid %2%3")
        .arg(qRound(observation.heartbeatAge)).arg(record.pid).arg(processAlive(record.pid)?QString():QStringLiteral(" · exited")));

    // Result: what Blender reported, never inferred.
    m_issues->clear();
    QStringList issues;
    const auto collect=[&issues](const QJsonObject& report,const QString& phaseName) {
        for(const auto& e:report.value("errors").toArray())issues<<QStringLiteral("%1 error: %2").arg(phaseName,e.toObject().value("message").toString());
        if(report.contains("error"))issues<<QStringLiteral("%1: %2").arg(phaseName,report.value("error").toString());
    };
    collect(s.value("phase1").toObject(),"Phase 1");
    collect(s.value("phase2").toObject(),"Phase 2");
    const auto assetWarnings=s.value("asset_warnings").toObject();
    for(auto it=assetWarnings.begin();it!=assetWarnings.end();++it)issues<<QStringLiteral("%1: %2").arg(it.key(),it.value().toVariant().toString());
    if(!record.error.isEmpty() && record.state!=JobState::Completed)issues.prepend(record.error);
    int warnings=0;
    for(const auto& key:{"phase1","phase2"})warnings+=s.value(key).toObject().value("warnings").toArray().size();
    if(terminal) {
        m_result->show();
        if(record.state==JobState::Completed) {
            const auto p1=s.value("phase1").toObject().value("summary").toObject();
            const auto p2=s.value("phase2").toObject().value("summary").toObject();
            m_result->setText(QStringLiteral("<span style='color:#34d399;font-weight:700'>Completed successfully.</span> "
                                             "Phase 1: %1 of %2 files · Phase 2: %3 of %4 assets · %5 prepared asset(s)%6")
                .arg(p1.value("successful_files").toInt()).arg(p1.value("total_files").toInt())
                .arg(p2.value("successful_files").toInt()).arg(p2.value("total_files").toInt())
                .arg(s.value("assets").toArray().size())
                .arg(warnings?QStringLiteral(" · %1 warning(s) in the logs").arg(warnings):QString()));
        } else {
            m_result->setText(QStringLiteral("<span style='color:#f0687a;font-weight:700'>%1 with errors.</span> Nothing is passed to the next stage.")
                .arg(stateTitle(record.state)));
        }
    } else {
        m_result->hide();
    }
    for(const auto& issue:issues)m_issues->addItem(issue);
    m_issues->setVisible(!issues.isEmpty());

    m_openBlend->setEnabled(QFileInfo::exists(s.value("blend").toString(record.blendPath)));
    m_openFolder->setEnabled(QFileInfo(record.sourceDir).isDir());
    m_phase1Report->setEnabled(!s.value("phase1_report").toString().isEmpty());
    m_phase2Report->setEnabled(!s.value("phase2_report").toString().isEmpty());
    m_consoleLog->setEnabled(QFileInfo::exists(Session(record.sessionDir).logFile()));
    m_closeBlender->setEnabled(processAlive(record.pid));
}

void BlenderProcessingPage::appendLog(const QString& text,const QString& color) {
    const QString line=QStringLiteral("%1  %2").arg(QDateTime::currentDateTime().toString("HH:mm:ss"),text.toHtmlEscaped());
    auto* bar=m_log->verticalScrollBar();
    const bool follow=bar->value()>=bar->maximum()-4;
    m_log->appendHtml(color.isEmpty()?line:QStringLiteral("<span style='color:%1'>%2</span>").arg(color,line));
    if(follow) {
        // A wrapped last line is one block: scroll to the cursor, not just to the last block.
        m_log->moveCursor(QTextCursor::End);
        m_log->ensureCursorVisible();
    }
}
void BlenderProcessingPage::openPath(const QString& path) {
    if(path.isEmpty() || !QFileInfo::exists(path)) {QMessageBox::information(this,"MeshFlow",QStringLiteral("Not found: %1").arg(path));return;}
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
void BlenderProcessingPage::closeBlender() {
    if(!processAlive(m_record.pid))return;
    const bool running=!isTerminal(m_record.state);
    const auto answer=QMessageBox::question(this,"Close Blender",running
        ?QStringLiteral("The pipeline is still running. Closing Blender stops it and loses unsaved work; the job will be marked as interrupted. Close Blender?")
        :QStringLiteral("Close the Blender worker (pid %1)? The job is finished; unsaved changes made by hand in that Blender are lost.").arg(m_record.pid));
    if(answer!=QMessageBox::Yes)return;
    if(!terminateProcess(m_record.pid))QMessageBox::warning(this,"Close Blender","Blender could not be closed.");
    appendLog(QStringLiteral("Blender (pid %1) closed from MeshFlow").arg(m_record.pid));
    QTimer::singleShot(500,this,&BlenderProcessingPage::poll);
}
}
