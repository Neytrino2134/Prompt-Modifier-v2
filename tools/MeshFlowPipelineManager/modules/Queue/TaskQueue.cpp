#include "TaskQueue.h"
#include "core/ToolDispatcher.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Motion/MotionBridge.h"
#include "modules/Projects/PackInspector.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTimer>

namespace MeshFlow::Queue {
namespace {
QString clean(const QString& path) {return QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QString packName(const QString& root) {return QFileInfo(root).fileName();}
QString stageState(const QString& pack,const QString& stage) {
    return Projects::inspectPack(pack).value("stages").toObject().value(stage).toObject().value("state").toString();
}
// A Fab step that needs the person (Chrome, the panel, the bridge) rather than a repair.
bool needsPerson(const QString& error) {
    for(const auto* text:{"Chrome shows","side panel","bridge","No access token","No Fab listing editor","listing editor"})
        if(error.contains(QLatin1String(text),Qt::CaseInsensitive))return true;
    return false;
}
StepStatus statusFrom(const QString& name) {
    for(const auto status:{StepStatus::Pending,StepStatus::Running,StepStatus::Done,StepStatus::Waiting,StepStatus::Failed,StepStatus::Cancelled})
        if(statusName(status)==name)return status;
    return StepStatus::Pending;
}
}

const QStringList& queueStages() {
    static const QStringList stages={"prepare","blender","unreal","uefn","package","media","listing","draft"};
    return stages;
}
QString statusName(StepStatus status) {
    switch(status) {
    case StepStatus::Running:return QStringLiteral("running");
    case StepStatus::Done:return QStringLiteral("done");
    case StepStatus::Waiting:return QStringLiteral("waiting");
    case StepStatus::Failed:return QStringLiteral("failed");
    case StepStatus::Cancelled:return QStringLiteral("cancelled");
    default:return QStringLiteral("pending");
    }
}
bool Item::finished() const {return !current();}
const Step* Item::current() const {
    for(const auto& step:steps)if(step.status!=StepStatus::Done)return &step;
    return nullptr;
}

TaskQueue::TaskQueue(ToolDispatcher& dispatcher,QString stateFile,QObject* parent)
    :QObject(parent),m_dispatcher(dispatcher),m_stateFile(std::move(stateFile)) {
    m_poll=new QTimer(this);
    m_poll->setInterval(3000);
    connect(m_poll,&QTimer::timeout,this,&TaskQueue::pollBlender);
    load();
}
void TaskQueue::setPollInterval(int ms) {m_poll->setInterval(ms);}
void TaskQueue::setOptions(const Options& options) {m_options=options;save();}

int TaskQueue::add(const QStringList& packRoots,const QStringList& stages,const QJsonObject& blender) {
    int added=0;
    for(const auto& path:packRoots) {
        const QString root=clean(path);
        if(!QFileInfo(root).isDir())continue;
        Item item;
        item.packRoot=root;
        item.blender=blender;
        for(const auto& stage:queueStages())if(stages.contains(stage))item.steps<<Step{stage,StepStatus::Pending,{},-1,{}};
        if(item.steps.isEmpty())continue;
        int existing=-1;
        for(int i=0;i<m_items.size();++i)if(m_items.at(i).packRoot.compare(root,Qt::CaseInsensitive)==0)existing=i;
        if(existing>=0 && existing==m_activeItem)continue; // never rewrite the pack being worked on
        if(existing>=0)m_items[existing]=item;
        else m_items<<item;
        ++added;
    }
    if(added) {save();emit changed();}
    return added;
}

bool TaskQueue::writesToFab() const {
    for(const auto& item:m_items)for(const auto& step:item.steps)
        if(step.stage==QLatin1String("draft") && step.status==StepStatus::Pending)return true;
    return false;
}

void TaskQueue::start() {
    if(m_running)return;
    if(m_dispatcher.halted()) {
        emit log(LogLevel::Warning,QStringLiteral("Emergency stop is active: release it before starting the queue."));
        return;
    }
    m_running=true;
    m_pauseRequested=false;
    // A step still followed from before the restart belongs to this run too.
    m_worked=activePack().isEmpty()?QStringList():QStringList{activePack()};
    emit changed();
    if(m_activeItem<0)QTimer::singleShot(0,this,&TaskQueue::next);
}
bool TaskQueue::halted() const {return m_dispatcher.halted();}
void TaskQueue::pause() {
    if(!m_running)return;
    m_pauseRequested=true;
    if(m_activeItem<0)halt(false);
    else emit log(LogLevel::Info,QStringLiteral("The queue pauses after the current step."));
}
void TaskQueue::stop() {
    if(!m_running)return;
    m_pauseRequested=true;
    if(auto* step=activeStep()) {
        if(m_call) {m_call->cancel();return;} // its finish records the cancel
        if(step->stage==QLatin1String("blender")) {
            m_poll->stop();
            finishStep(StepStatus::Cancelled,QStringLiteral("Stopped following. Blender keeps running its job; Retry follows it again."));
            return;
        }
    }
    halt(false);
}
void TaskQueue::retry(int index) {
    if(index<0 || index>=m_items.size() || index==m_activeItem)return;
    for(auto& step:m_items[index].steps)
        if(step.status!=StepStatus::Done) {step.status=StepStatus::Pending;step.message.clear();}
    save();emit changed();
}
void TaskQueue::remove(int index) {
    if(index<0 || index>=m_items.size() || index==m_activeItem)return;
    m_items.removeAt(index);
    if(m_activeItem>index)--m_activeItem;
    save();emit changed();
}
void TaskQueue::move(int index,int delta) {
    const int target=index+delta;
    if(index<0 || index>=m_items.size() || target<0 || target>=m_items.size())return;
    m_items.swapItemsAt(index,target);
    if(m_activeItem==index)m_activeItem=target;
    else if(m_activeItem==target)m_activeItem=index;
    save();emit changed();
}
void TaskQueue::clearFinished() {
    for(int i=int(m_items.size())-1;i>=0;--i)if(i!=m_activeItem && m_items.at(i).finished())remove(i);
}

Step* TaskQueue::activeStep() {
    if(m_activeItem<0 || m_activeItem>=m_items.size())return nullptr;
    auto& steps=m_items[m_activeItem].steps;
    return m_activeStep>=0 && m_activeStep<steps.size()?&steps[m_activeStep]:nullptr;
}
QString TaskQueue::activePack() const {return m_activeItem>=0 && m_activeItem<m_items.size()?m_items.at(m_activeItem).packRoot:QString();}

void TaskQueue::next() {
    if(!m_running || m_activeItem>=0)return;
    if(m_pauseRequested) {halt(false);return;}
    for(int i=0;i<m_items.size();++i) {
        const auto& steps=m_items.at(i).steps;
        for(int s=0;s<steps.size();++s) {
            if(steps.at(s).status==StepStatus::Done)continue;
            if(steps.at(s).status==StepStatus::Pending) {run(i,s);return;}
            break; // waiting, failed or cancelled: this pack is blocked
        }
    }
    halt(true);
}

void TaskQueue::halt(bool finished) {
    m_running=false;
    m_pauseRequested=false;
    int done=0,blocked=0;
    for(const auto& item:std::as_const(m_items)) {
        if(!m_worked.contains(item.packRoot))continue;
        if(item.finished())++done;
        else if(item.current()->status!=StepStatus::Pending)++blocked;
    }
    save();
    emit changed();
    emit stopped(done,blocked,finished);
}

void TaskQueue::run(int item,int stepIndex) {
    m_activeItem=item;
    m_activeStep=stepIndex;
    auto* step=activeStep();
    step->status=StepStatus::Running;
    step->message.clear();
    step->seconds=-1;
    m_stepTimer.start();
    m_busyWaits=0;
    m_draftSubstep.clear();
    const QString pack=activePack();
    const QString stage=step->stage;
    if(!m_worked.contains(pack))m_worked<<pack;
    emit log(LogLevel::Info,QStringLiteral("%1: %2").arg(packName(pack),Projects::stageTitle(stage)));
    save();emit changed();

    const QString state=stageState(pack,stage);
    // The files already satisfy this stage. A followed Blender job is still checked below.
    if(state==QLatin1String("done") && !(stage==QLatin1String("blender") && !step->jobId.isEmpty())) {
        finishStep(StepStatus::Done,QStringLiteral("Already done"));
        return;
    }
    const auto simple=[this,pack,stage](const QString& tool,const QJsonObject& args,bool verify) {
        call(tool,args,[this,pack,stage,verify](const ToolResult& result){
            if(result.cancelled)finishStep(StepStatus::Cancelled,QStringLiteral("Cancelled"));
            else if(!result.ok)finishStep(StepStatus::Failed,result.error);
            else if(verify && stageState(pack,stage)!=QLatin1String("done"))
                finishStep(StepStatus::Failed,QStringLiteral("The tool finished, but the pack does not hold the expected result."));
            else {
                const auto warnings=result.data.value("warnings").toArray();
                finishStep(StepStatus::Done,warnings.isEmpty()?QString()
                    :QStringLiteral("Finished with %1 warning(s): %2").arg(warnings.size()).arg(warnings.first().toString()));
            }
        });
    };
    if(stage==QLatin1String("prepare")) {
        // Preparation moves source files: only for a folder that was never worked on.
        const QDir folder(pack);
        if(!folder.entryList({"*.blend"},QDir::Files).isEmpty() || QFileInfo(pack+"/!Blend").isDir()) {
            finishStep(StepStatus::Done,QStringLiteral("Not needed: the pack has working files"));
            return;
        }
        simple(QStringLiteral("blender.prepare_pack"),{{"source_dir",QDir::toNativeSeparators(pack)}},false);
    } else if(stage==QLatin1String("blender")) {
        runBlender();
    } else if(stage==QLatin1String("unreal")) {
        simple(QStringLiteral("unreal.run_ue"),{{"pack_root",pack},{"operation","prepare"}},true);
    } else if(stage==QLatin1String("uefn")) {
        simple(QStringLiteral("unreal.run_uefn"),{{"pack_root",pack}},true);
    } else if(stage==QLatin1String("package")) {
        simple(QStringLiteral("package.build_archives"),{{"project_root",pack},{"name_prefix","Pack"},{"overwrite_existing",true}},true);
    } else if(stage==QLatin1String("media")) {
        // MeshFlow Motion renders the Fab gallery; without it the gallery is made by hand in Photoshop.
        if(Motion::motionStatus().value("available").toBool())
            simple(QStringLiteral("motion.gallery_render"),{{"pack_root",pack},{"approved",true}},false);
        else
            finishStep(StepStatus::Waiting,QStringLiteral("MeshFlow Motion is not installed (Settings → Media Gallery · MeshFlow Motion). "
                                                          "Or make the gallery in Photoshop (Media Gallery → Manual), then Retry."));
    } else if(stage==QLatin1String("listing")) {
        finishStep(StepStatus::Waiting,QStringLiteral("Prepare the listing text (Listing Editor or an agent), save it, then Retry."));
    } else if(stage==QLatin1String("draft")) {
        runDraft();
    } else {
        finishStep(StepStatus::Failed,QStringLiteral("Unknown stage %1").arg(stage));
    }
}

void TaskQueue::call(const QString& tool,const QJsonObject& arguments,std::function<void(const ToolResult&)> done) {
    m_call=m_dispatcher.invokeAsync(tool,arguments,Caller::Ui);
    connect(m_call,&ToolCall::logMessage,this,[this](LogLevel level,const QString& message){
        if(auto* step=activeStep()) {step->message=message.section('\n',0,0).left(300);emit changed();}
        if(level!=LogLevel::Info)emit log(level,message);
    });
    connect(m_call,&ToolCall::finished,this,[this,done](const ToolResult& result){m_call=nullptr;done(result);});
}

void TaskQueue::runBlender() {
    auto* step=activeStep();
    if(!step->jobId.isEmpty()) {
        // A job started earlier (before a restart or a stop): follow it if it can still finish.
        const auto known=m_dispatcher.invokeSync("blender.job_status",{{"job_id",step->jobId}},Caller::Ui);
        const QString state=known.data.value("state").toString();
        if(known.ok && (state==QLatin1String("pending") || state==QLatin1String("running") || state==QLatin1String("launching")
                        || state==QLatin1String("completed"))) {
            m_blenderPid=known.data.value("pid").toInteger();
            m_poll->start();
            return;
        }
        step->jobId.clear();
        if(stageState(activePack(),"blender")==QLatin1String("done")) {finishStep(StepStatus::Done,QStringLiteral("Already done"));return;}
    }
    const QString pack=activePack();
    // Each pack's own Name Index comes from the number in front of its folder name.
    // The start choices saved on the Blender Processing page, changed by the queue's own.
    auto chosen=m_useSavedOptions?Blender::PipelineOptions::load().toJson():QJsonObject();
    for(auto it=m_options.blender.begin();it!=m_options.blender.end();++it)chosen.insert(it.key(),it.value());
    const auto own=m_items.at(m_activeItem).blender;
    for(auto it=own.begin();it!=own.end();++it)chosen.insert(it.key(),it.value());
    auto options=Blender::PipelineOptions::fromJson(chosen);
    if(const int index=Blender::packNameIndex(pack);index>=0 && (options.engine!=QLatin1String("UNITY") || index<=99))options.nameIndex=index;
    call(QStringLiteral("blender.pipeline_start"),{{"source_dir",QDir::toNativeSeparators(pack)},{"import_format","AUTO"},{"options",options.toJson()}},
         [this](const ToolResult& result){
        auto* active=activeStep();
        if(!active)return;
        if(result.cancelled) {finishStep(StepStatus::Cancelled,QStringLiteral("Cancelled"));return;}
        if(!result.ok) {
            if(result.error.contains(QLatin1String("already running"))) {
                // Someone else's pipeline: wait for it instead of failing.
                finishStep(StepStatus::Waiting,result.error+QStringLiteral(" Retry when it has finished."));
                return;
            }
            finishStep(StepStatus::Failed,result.error);
            return;
        }
        active->jobId=result.data.value("job_id").toString();
        m_blenderPid=result.data.value("pid").toInteger();
        active->message=QStringLiteral("Blender is working…");
        save();emit changed();
        m_poll->start();
    });
}

void TaskQueue::pollBlender() {
    auto* step=activeStep();
    if(!step || step->stage!=QLatin1String("blender") || step->jobId.isEmpty()) {m_poll->stop();return;}
    const auto status=m_dispatcher.invokeSync("blender.job_status",{{"job_id",step->jobId}},Caller::Ui);
    if(!status.ok) {
        if(++m_busyWaits<5)return;
        m_poll->stop();
        finishStep(StepStatus::Failed,status.error);
        return;
    }
    const QString state=status.data.value("state").toString();
    const auto progress=status.data.value("last_status").toObject().value("progress").toObject();
    if(state==QLatin1String("completed")) {
        m_poll->stop();
        if(const auto pid=status.data.value("pid").toInteger();pid>0)m_blenderPid=pid;
        step->jobId.clear();
        // Blender's "completed" is checked against the files before the queue moves on.
        if(status.data.value("verdict").toString()==QLatin1String("problems")) {
            finishStep(StepStatus::Failed,QStringLiteral("MeshFlow check: %1").arg(status.data.value("problems").toArray().first().toString()));
            return;
        }
        if(m_options.closeBlender && m_blenderPid>0 && Blender::processAlive(m_blenderPid))Blender::terminateProcess(m_blenderPid);
        finishStep(StepStatus::Done,status.data.contains("verdict")?QStringLiteral("Verified by MeshFlow"):QString());
    } else if(state==QLatin1String("failed") || state==QLatin1String("interrupted")) {
        m_poll->stop();
        step->jobId.clear();
        const QString error=status.data.value("error").toString();
        finishStep(StepStatus::Failed,error.isEmpty()?QStringLiteral("Blender job %1").arg(state):error);
    } else {
        const double percent=progress.value("combined_percent").toDouble(-1);
        const QString message=percent>=0?QStringLiteral("Blender: %1 %").arg(percent,0,'f',0):QStringLiteral("Blender is working…");
        if(message!=step->message) {step->message=message;emit changed();}
    }
}

// The Fab upload of one pack, one recorded sub-step after another. Never submits.
void TaskQueue::runDraft() {
    const QString pack=activePack();
    const auto upload=Market::loadUploadState(pack);
    const auto done=[&upload](const QString& id){return upload.value("steps").toObject().value(id).toObject().value("status").toString()==QLatin1String("done");};
    if(upload.value("steps").toObject().value("submit").toObject().value("status").toString()==QLatin1String("done")) {
        finishStep(StepStatus::Done,QStringLiteral("Already submitted"));
        return;
    }
    QString sub,tool;
    QJsonObject args{{"pack_root",pack}};
    if(upload.value("listing_id").toString().isEmpty()) {sub="create";tool="market.create_listing";}
    else if(!done("info")) {sub="info";tool="market.fill_info";}
    else if(!done("thumbnail")) {sub="thumbnail";tool="market.upload_media";args.insert("kind","thumbnail");}
    else if(!done("gallery")) {sub="gallery";tool="market.upload_media";args.insert("kind","gallery");}
    else for(const auto& step:Market::uploadSteps()) {
        if(step.stage!=4 || done(step.id))continue;
        const bool converted=step.id==QLatin1String("format_gltf");
        if(Market::uploadArchives(pack,converted?QStringLiteral("format_glb"):step.id).isEmpty())continue;
        sub=step.id;tool="market.add_format";args.insert("step",step.id);
        break;
    }
    if(sub.isEmpty()) {finishStep(StepStatus::Done,QStringLiteral("The draft is complete. Submit for review yourself."));return;}
    if(sub==m_draftSubstep) {
        finishStep(StepStatus::Failed,QStringLiteral("Upload step %1 finished but was not recorded as done; check Marketplace Publishing.").arg(sub));
        return;
    }
    m_draftSubstep=sub;
    if(auto* step=activeStep()) {step->message=QStringLiteral("Fab: %1").arg(sub);emit changed();}
    call(tool,args,[this,sub](const ToolResult& result){
        if(result.cancelled)finishStep(StepStatus::Cancelled,QStringLiteral("Cancelled; changes already made on Fab stay."));
        else if(!result.ok)finishStep(needsPerson(result.error)?StepStatus::Waiting:StepStatus::Failed,QStringLiteral("%1: %2").arg(sub,result.error));
        else if(m_pauseRequested)finishStep(StepStatus::Cancelled,QStringLiteral("Paused after %1; Retry continues.").arg(sub));
        else runDraft();
    });
}

void TaskQueue::finishStep(StepStatus status,const QString& message) {
    auto* step=activeStep();
    if(!step)return;
    step->status=status;
    step->message=message.section('\n',0,0).left(300);
    step->seconds=m_stepTimer.elapsed()/1000.0;
    const QString line=QStringLiteral("%1: %2 %3%4").arg(packName(activePack()),Projects::stageTitle(step->stage),statusName(status),
                                                           step->message.isEmpty()?QString():QStringLiteral(" — ")+step->message);
    emit log(status==StepStatus::Failed?LogLevel::Error:status==StepStatus::Done?LogLevel::Info:LogLevel::Warning,line);
    m_activeItem=-1;
    m_activeStep=-1;
    save();
    emit changed();
    // Never recurse into the next step from a tool's own signal.
    if(m_running)QTimer::singleShot(0,this,&TaskQueue::next);
}

void TaskQueue::load() {
    if(m_stateFile.isEmpty())return;
    QFile file(m_stateFile);
    if(!file.open(QIODevice::ReadOnly))return;
    const auto data=QJsonDocument::fromJson(file.readAll()).object();
    m_options=Options::fromJson(data.value("options").toObject());
    for(const auto& value:data.value("items").toArray()) {
        const auto o=value.toObject();
        Item item;
        item.packRoot=o.value("pack_root").toString();
        item.blender=o.value("blender").toObject();
        for(const auto& entry:o.value("steps").toArray()) {
            const auto s=entry.toObject();
            Step step{s.value("stage").toString(),statusFrom(s.value("status").toString()),s.value("message").toString(),
                      s.value("seconds").toDouble(-1),s.value("job_id").toString()};
            if(step.status==StepStatus::Running) {step.status=StepStatus::Pending;step.message=QStringLiteral("Interrupted: MeshFlow closed");}
            if(queueStages().contains(step.stage))item.steps<<step;
        }
        if(!item.packRoot.isEmpty() && !item.steps.isEmpty())m_items<<item;
    }
}
void TaskQueue::save() const {
    if(m_stateFile.isEmpty())return;
    QJsonArray items;
    for(const auto& item:m_items) {
        QJsonArray steps;
        for(const auto& step:item.steps)
            steps.append(QJsonObject{{"stage",step.stage},{"status",statusName(step.status)},{"message",step.message},{"seconds",step.seconds},{"job_id",step.jobId}});
        items.append(QJsonObject{{"pack_root",item.packRoot},{"steps",steps},{"blender",item.blender}});
    }
    QDir().mkpath(QFileInfo(m_stateFile).absolutePath());
    QSaveFile file(m_stateFile);
    if(!file.open(QIODevice::WriteOnly))return;
    file.write(QJsonDocument(QJsonObject{{"schema",1},{"options",m_options.toJson()},{"items",items}}).toJson(QJsonDocument::Indented));
    file.commit();
}
}
