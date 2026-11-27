#include "QueueTools.h"
#include "TaskQueue.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QThread>

namespace MeshFlow::Queue {
namespace {
QJsonObject schema(const QJsonObject& properties,const QStringList& required={}) {
    QJsonObject result{{"type","object"},{"properties",properties}};
    if(!required.isEmpty())result.insert("required",QJsonArray::fromStringList(required));
    return result;
}
QJsonObject property(const QString& type,const QString& description) {return {{"type",type},{"description",description}};}
QJsonObject describe(const TaskQueue& queue) {
    QJsonArray items;
    for(int i=0;i<queue.items().size();++i) {
        const auto& item=queue.items().at(i);
        QJsonArray steps;
        for(const auto& step:item.steps)
            steps.append(QJsonObject{{"stage",step.stage},{"status",statusName(step.status)},{"message",step.message},
                                     {"seconds",step.seconds<0?QJsonValue():QJsonValue(step.seconds)},{"job_id",step.jobId}});
        items.append(QJsonObject{{"index",i},{"pack_root",item.packRoot},{"pack",QFileInfo(item.packRoot).fileName()},
                                 {"finished",item.finished()},{"active",i==queue.activeItem()},{"steps",steps}});
    }
    return {{"running",queue.isRunning()},{"busy",queue.isBusy()},{"items",items},{"options",queue.options().toJson()}};
}
// Runs work on the queue's thread and waits for its answer.
ToolResult onQueue(const QPointer<TaskQueue>& queue,const std::function<ToolResult(TaskQueue&)>& work) {
    if(!queue)return ToolResult::failure(QStringLiteral("The Task Queue is not available."));
    if(QThread::currentThread()==queue->thread())return work(*queue);
    ToolResult result=ToolResult::failure(QStringLiteral("The Task Queue did not answer."));
    QMetaObject::invokeMethod(queue.data(),[&]{result=work(*queue);},Qt::BlockingQueuedConnection);
    return result;
}
}

void registerTools(ToolRegistry& registry,TaskQueue* target) {
    const QPointer<TaskQueue> queue(target);
    const auto add=[&registry,queue](const QString& id,const QString& title,const QString& description,const QJsonObject& input,
                                     const QStringList& paths,bool writes,std::function<ToolResult(TaskQueue&,const QJsonObject&)> work) {
        ToolDescriptor d;
        d.id=id;
        d.module="task_queue";
        d.title=title;
        d.description=description;
        d.inputSchema=input;
        d.pathArguments=paths;
        d.writesFiles=writes;
        d.requiresConfirmation=writes;
        registry.registerTool(d,[queue,work](const QJsonObject& args,ToolContext&){
            return onQueue(queue,[&](TaskQueue& q){return work(q,args);});
        });
    };
    add("queue.status","Task Queue Status","Packs, stages and their state in the Task Queue. Read-only.",schema({}),{},false,
        [](TaskQueue& q,const QJsonObject&){return ToolResult::success(describe(q));});
    add("queue.add","Add Packs to Task Queue",
        "Queue packs with these stages (prepare, blender, unreal, uefn, package, media, listing, draft); a queued pack gets its "
        "steps replaced. Nothing runs until queue.start.",
        schema({{"pack_roots",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description","Asset pack folders"}}},
                {"stages",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"},{"enum",QJsonArray::fromStringList(queueStages())}}}}},
                {"blender_options",property("object","Start options of blender.pipeline_start for the queue; unset keys follow Blender Processing. "
                                                     "Omit to keep the queue's current choice.")},
                {"close_blender",property("boolean","Close the Blender the queue started once its job is verified")}},
               {"pack_roots","stages"}),
        {"pack_roots[]"},false,[](TaskQueue& q,const QJsonObject& args){
            QStringList packs,stages;
            for(const auto& value:args.value("pack_roots").toArray()) {
                const QFileInfo folder(value.toString());
                if(!folder.isAbsolute() || !folder.isDir())return ToolResult::failure(QStringLiteral("Not a pack folder: %1").arg(value.toString()));
                packs<<folder.absoluteFilePath();
            }
            for(const auto& value:args.value("stages").toArray()) {
                if(!queueStages().contains(value.toString()))return ToolResult::failure(QStringLiteral("Unknown stage: %1").arg(value.toString()));
                stages<<value.toString();
            }
            if(packs.isEmpty() || stages.isEmpty())return ToolResult::failure(QStringLiteral("pack_roots and stages must not be empty."));
            auto options=q.options();
            if(args.value("blender_options").isObject()) {
                const auto chosen=args.value("blender_options").toObject();
                const auto issues=Blender::PipelineOptions::fromJson(chosen).problems();
                if(!issues.isEmpty())return ToolResult::failure(issues.join('\n'));
                options.blender=chosen;
            }
            options.closeBlender=args.value("close_blender").toBool(options.closeBlender);
            if(q.isRunning() && options.toJson()!=q.options().toJson())
                return ToolResult::failure(QStringLiteral("The queue is running: its options cannot change now."));
            q.setOptions(options);
            const int added=q.add(packs,stages);
            auto data=describe(q);
            data.insert("added",added);
            return ToolResult::success(data);
        });
    add("queue.start","Start Task Queue",
        "Run the pending steps pack by pack. Returns at once; follow with queue.status. UEFN steps clear the UEFN hub and draft steps "
        "write to Fab: pass accept_effects only when the user asked for that.",
        schema({{"accept_effects",property("boolean","The user accepts the pending UEFN / Fab draft effects")}}),{},true,
        [](TaskQueue& q,const QJsonObject& args){
            QStringList effects;
            bool pending=false;
            for(const auto& item:q.items())for(const auto& step:item.steps) {
                if(step.status!=StepStatus::Pending)continue;
                pending=true;
                if(step.stage==QLatin1String("uefn") || step.stage==QLatin1String("draft"))
                    effects<<QStringLiteral("%1: %2").arg(QFileInfo(item.packRoot).fileName(),step.stage);
            }
            if(q.isRunning())return ToolResult::success(describe(q));
            if(!pending)return ToolResult::failure(QStringLiteral("The queue has no pending step. Add packs or retry one."));
            if(!effects.isEmpty() && !args.value("accept_effects").toBool())
                return ToolResult::failure(QStringLiteral("These steps act outside the pack folders and need accept_effects: %1").arg(effects.join(", ")));
            q.start();
            return ToolResult::success(describe(q));
        });
    add("queue.pause","Pause Task Queue","Finish the current step, then stop.",schema({}),{},false,
        [](TaskQueue& q,const QJsonObject&){q.pause();return ToolResult::success(describe(q));});
    add("queue.stop","Stop Task Queue","Cancel the current step and stop. A Blender or UEFN job already running goes on by itself.",
        schema({}),{},true,[](TaskQueue& q,const QJsonObject&){q.stop();return ToolResult::success(describe(q));});
    const auto indexed=schema({{"index",property("integer","Item index from queue.status")}},{"index"});
    const auto valid=[](TaskQueue& q,const QJsonObject& args) {
        const int index=args.value("index").toInt(-1);
        return index>=0 && index<q.items().size() && index!=q.activeItem()?index:-1;
    };
    add("queue.retry","Retry Queued Pack","Make the waiting, failed and cancelled steps of a pack pending again.",indexed,{},false,
        [valid](TaskQueue& q,const QJsonObject& args){
            const int index=valid(q,args);
            if(index<0)return ToolResult::failure(QStringLiteral("No such idle item."));
            q.retry(index);
            return ToolResult::success(describe(q));
        });
    add("queue.remove","Remove Queued Pack","Take an idle pack out of the queue; its files stay.",indexed,{},false,
        [valid](TaskQueue& q,const QJsonObject& args){
            const int index=valid(q,args);
            if(index<0)return ToolResult::failure(QStringLiteral("No such idle item."));
            q.remove(index);
            return ToolResult::success(describe(q));
        });
}
}
