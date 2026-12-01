#include "TripoTools.h"
#include "TripoPack.h"
#include "core/ToolRegistry.h"
#include "modules/Marketplace/FabPublisher.h"
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QMutex>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTimer>

namespace MeshFlow::Tripo {
namespace {
constexpr int kPollMs=4000;
constexpr int kExportTimeoutMs=3'600'000;

// The extension's wording: too few credits for the next model; nothing was created.
bool isCreditsShortage(const QString& message) {return message.contains(QLatin1String("Not enough Tripo credits"));}
QString shortageNotice(const QString& message) {
    static const QRegularExpression numbers(QStringLiteral("Not enough Tripo credits: (\\d+) left, (\\d+) needed"));
    const auto match=numbers.match(message);
    return match.hasMatch()?QStringLiteral("Недостаточно кредитов Tripo для генерации: осталось %1, нужно %2.").arg(match.captured(1),match.captured(2))
                           :QStringLiteral("Недостаточно кредитов Tripo для генерации.");
}

// The preset file is read, changed and written as one step: the queue run and an edit may overlap.
QMutex& presetLock() {static QMutex mutex;return mutex;}
QMutex& runLock() {static QMutex mutex;return mutex;}

QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
QString packOf(const QJsonObject& args) {return clean(args.value("pack_root").toString());}
void pause(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms,&loop,&QEventLoop::quit);
    loop.exec();
}

// An old bridge window or a not reloaded extension does not know the new calls.
QString explain(const QString& error) {
    if(error.contains("Unknown tool") || error.contains("Unknown panel call") || error.contains("Update the extension"))
        return error+QStringLiteral(" — the FAB Publisher is older than MeshFlow: reload the extension in chrome://extensions and restart "
                                    "the bridge (close its window; MeshFlow starts it again).");
    return error;
}

class Studio {
public:
    explicit Studio(ToolContext& context):m_context(context),m_client(Market::BridgeConfig::load()) {}
    bool open(QString* error) {
        QStringList notes;
        if(!m_client.connect(error,&notes))return false;
        for(const auto& note:notes)m_context.info(note);
        if(!m_client.panelConnected()) {
            *error=QStringLiteral("The side panel is not connected: open FAB Publisher in Chrome → Agent Control → Allow Agent Control.");
            return false;
        }
        return true;
    }
    // The tool's result object; error is set when the call failed.
    QJsonObject call(const QString& tool,const QJsonObject& args,QString* error,const std::atomic_bool* cancel=nullptr,int timeoutMs=600000) {
        error->clear();
        const auto outcome=m_client.execute(tool,args,cancel,error,timeoutMs);
        if(error->isEmpty() && !outcome.value("success").toBool())
            *error=outcome.value("error").toString(QStringLiteral("%1 did not finish (%2).").arg(tool,outcome.value("status").toString()));
        if(!error->isEmpty())*error=explain(*error);
        return outcome.value("result").toObject();
    }
    int port() const {return m_client.port();}
    QJsonObject bridge() const {return m_client.status().value("bridge").toObject();}
private:
    ToolContext& m_context;
    Market::BridgeClient m_client;
};

struct Synced {
    QJsonObject preset;
    bool exists=false;
    QStringList imported,problems;
};
// Loads the preset, takes over the panel's jobs for this pack, moves new exports in and saves.
bool sync(const QString& root,const QJsonObject& state,Synced* out,QString* error) {
    QMutexLocker lock(&presetLock());
    out->preset=loadPreset(root,error,&out->exists);
    if(out->preset.isEmpty())return false;
    bool changed=false;
    if(!state.isEmpty() && state.value("folderKey")==out->preset.value("folderKey"))
        changed=mergeJobs(out->preset,state.value("assets").toArray())>0;
    const auto before=out->preset;
    out->imported=importDownloads(root,out->preset,&out->problems);
    changed=changed || out->preset!=before;
    if(changed || !out->exists) {
        if(!savePreset(root,out->preset,error))return false;
        out->exists=true;
    }
    return true;
}

QJsonObject jobOf(const QJsonObject& preset,const QString& folder) {
    const int index=assetIndex(preset,folder);
    return index<0?QJsonObject():preset.value("assets").toArray().at(index).toObject().value("job").toObject();
}
QString assetName(const QString& folder) {return folder.section('/',-1);}

ToolResult presetGet(const QJsonObject& args,ToolContext&) {
    const QString root=packOf(args);
    QString error;
    bool exists=false;
    QMutexLocker lock(&presetLock());
    const auto preset=loadPreset(root,&error,&exists);
    if(preset.isEmpty())return ToolResult::failure(error);
    return ToolResult::success(describePreset(root,preset,exists));
}

ToolResult presetEdit(const QJsonObject& args,ToolContext&) {
    const QString root=packOf(args);
    QString error;
    QMutexLocker lock(&presetLock());
    auto preset=loadPreset(root,&error);
    if(preset.isEmpty() || !editPreset(root,preset,args,&error) || !savePreset(root,preset,&error))return ToolResult::failure(error);
    return ToolResult::success(describePreset(root,preset,true));
}

ToolResult importTool(const QJsonObject& args,ToolContext& context) {
    const QString root=packOf(args);
    Synced synced;
    QString error;
    if(!sync(root,{},&synced,&error))return ToolResult::failure(error);
    for(const auto& problem:synced.problems)context.warning(problem);
    auto data=describePreset(root,synced.preset,synced.exists);
    data.insert("imported",QJsonArray::fromStringList(synced.imported));
    data.insert("problems",QJsonArray::fromStringList(synced.problems));
    return ToolResult::success(data);
}

ToolResult studioState(const QJsonObject& args,ToolContext& context) {
    Studio studio(context);
    QString error;
    if(!studio.open(&error))return ToolResult::failure(error);
    const auto state=studio.call("tripo_queue_state",{},&error);
    if(!error.isEmpty())return ToolResult::failure(error);
    QJsonObject data{{"bridge_port",studio.port()},{"panel_version",studio.bridge().value("panelVersion")},{"queue",state}};
    const QString root=packOf(args);
    if(!root.isEmpty()) {
        Synced synced;
        if(!sync(root,state,&synced,&error))return ToolResult::failure(error,data);
        data.insert("preset",describePreset(root,synced.preset,synced.exists));
        data.insert("loaded",state.value("folderKey")==synced.preset.value("folderKey"));
        data.insert("imported",QJsonArray::fromStringList(synced.imported));
    }
    if(args.value("studio").toBool()) {
        // Opens or activates the Studio tab.
        const auto page=studio.call("tripo_get_state",{},&error);
        if(error.isEmpty())data.insert("studio",page.value("state"));
        else data.insert("studio_error",error);
    }
    return ToolResult::success(data);
}

// Sends the pack's preset and images to the panel's queue.
bool loadQueue(Studio& studio,const QString& root,QJsonObject* state,QString* error,const std::atomic_bool* cancel) {
    *state=studio.call("tripo_queue_load",{{"packRoot",QDir::toNativeSeparators(root)},
        {"presetPath",QDir::toNativeSeparators(presetPath(root))}},error,cancel,kExportTimeoutMs);
    return error->isEmpty();
}

// Saves the preset (with the panel's jobs for this pack) and refuses while the queue runs.
bool prepare(Studio& studio,const QString& root,Synced* synced,QString* error) {
    if(!studio.open(error))return false;
    const auto state=studio.call("tripo_queue_state",{},error);
    if(!error->isEmpty())return false;
    if(state.value("running").toBool()) {
        *error=QStringLiteral("The Tripo queue is already running (%1). Stop it or wait for it.").arg(state.value("folder").toString());
        return false;
    }
    return sync(root,state,synced,error);
}

ToolResult queueLoad(const QJsonObject& args,ToolContext& context) {
    const QString root=packOf(args);
    if(!runLock().tryLock())return ToolResult::failure("A Tripo run of MeshFlow is active.");
    const auto unlock=qScopeGuard([]{runLock().unlock();});
    Studio studio(context);
    Synced synced;
    QString error;
    QJsonObject state;
    if(!prepare(studio,root,&synced,&error) || !loadQueue(studio,root,&state,&error,context.cancelFlag))return ToolResult::failure(error);
    return ToolResult::success({{"queue",state},{"preset",describePreset(root,synced.preset,synced.exists)}});
}

// One pass of the panel's queue: action = generate | download | redownload | check.
ToolResult runQueue(const QString& action,const QJsonObject& args,ToolContext& context) {
    const QString root=packOf(args);
    const bool generate=action=="generate";
    const bool exporting=action=="download" || action=="redownload" || (generate && args.value("auto_export").toBool(true));
    const int maxCredits=args.value("max_credits").toInt(-1);
    if(generate && maxCredits<0)return ToolResult::failure("max_credits (credit limit per asset) is required.");
    if(!runLock().tryLock())return ToolResult::failure("A Tripo run of MeshFlow is already active.");
    const auto unlock=qScopeGuard([]{runLock().unlock();});

    Studio studio(context);
    Synced synced;
    QString error;
    context.progress({0,"Connecting to FAB Publisher"});
    if(!prepare(studio,root,&synced,&error))return ToolResult::failure(error);

    // The assets: named ones, otherwise the preset's selection that needs this action; count limits them.
    const auto overview=describePreset(root,synced.preset,true).value("assets").toArray();
    const auto needs=[&](const QJsonObject& asset) {
        const QString status=asset.value("status").toString();
        if(generate)return status=="ready";
        if(action=="redownload")return status=="exported";
        return status=="submitted" || status=="generated";
    };
    QStringList targets;
    const auto named=args.value("assets").toArray();
    if(!named.isEmpty()) {
        for(const auto& value:named) {
            const int index=assetIndex(synced.preset,value.toString());
            if(index<0)return ToolResult::failure(QStringLiteral("No single asset called \"%1\" in the preset.").arg(value.toString()));
            const auto asset=overview.at(index).toObject();
            if(needs(asset))targets<<asset.value("folder").toString();
            // A created asset of a "generate + export" run still waits for its export.
            else if(generate && exporting && (asset.value("status")=="submitted" || asset.value("status")=="generated"))targets<<asset.value("folder").toString();
            else context.warning(QStringLiteral("%1 is skipped: %2%3").arg(asset.value("name").toString(),asset.value("status").toString(),
                asset.value("problem").toString().isEmpty()?QString():" — "+asset.value("problem").toString()));
        }
    } else {
        const int count=args.value("count").toInt(0);
        for(const auto& value:overview) {
            const auto asset=value.toObject();
            if(asset.value("selected").toBool() && needs(asset))targets<<asset.value("folder").toString();
            if(count>0 && targets.size()>=count)break;
        }
    }
    if(targets.isEmpty())return ToolResult::failure("No asset needs this action.",describePreset(root,synced.preset,true));

    QJsonObject state;
    context.progress({0,"Loading the pack into the queue"});
    if(!loadQueue(studio,root,&state,&error,context.cancelFlag))return ToolResult::failure(error);
    if(context.isCancelled())return ToolResult::cancel();
    QJsonObject start{{"action",action},{"assets",QJsonArray::fromStringList(targets)}};
    if(generate) {
        start.insert("maxCredits",maxCredits);
        start.insert("autoExport",exporting);
        start.insert("model",args.value("model").toString("H3.1"));
    }
    studio.call("tripo_queue_start",start,&error);
    if(!error.isEmpty())return ToolResult::failure(error);
    context.info(QStringLiteral("Tripo queue started: %1, %2 asset(s)%3.").arg(action).arg(targets.size())
        .arg(generate?QStringLiteral(", up to %1 credits each").arg(maxCredits):QString()));

    const double timeoutMs=args.value("timeout_minutes").toDouble(240)*60000;
    QElapsedTimer elapsed,silent;
    elapsed.start();
    QStringList imported;
    QJsonObject errors;
    QString lastStatus;
    bool cancelled=false,stopSent=false;
    const auto reached=[&](const QString& status) {
        if(action=="check")return status=="generated" || status=="exported";
        if(!exporting)return status=="submitted" || status=="generated" || status=="exported";
        return status=="exported";
    };
    while(true) {
        pause(kPollMs);
        if(context.isCancelled() && !stopSent) {
            QString ignored;
            studio.call("tripo_queue_stop",{},&ignored);
            stopSent=cancelled=true;
            context.warning("Stopping the Tripo queue after its current action. Jobs already created in Studio keep running there.");
        }
        state=studio.call("tripo_queue_state",{},&error);
        if(!error.isEmpty()) {
            if(!silent.isValid())silent.start();
            if(silent.elapsed()<120000)continue;
            return ToolResult::failure(QStringLiteral("Lost the panel while the queue ran: %1 Follow it with tripo.studio_state.").arg(error),
                                       QJsonObject{{"imported",QJsonArray::fromStringList(imported)}});
        }
        silent.invalidate();
        if(!sync(root,state,&synced,&error))return ToolResult::failure(error);
        for(const auto& file:synced.imported) {imported<<file;context.info("Model saved: "+QDir::toNativeSeparators(file));}
        for(const auto& problem:synced.problems)context.warning(problem);
        const auto seen=state.value("errors").toObject();
        for(auto it=seen.begin();it!=seen.end();++it)
            if(errors.value(it.key())!=it.value()) {
                errors.insert(it.key(),it.value());
                context.warning(QStringLiteral("%1: %2").arg(it.key().startsWith('[')?"queue":it.key(),it.value().toString()));
            }
        // Progress: created and exported are one step each.
        int done=0,finished=0;
        QStringList lines;
        for(const auto& folder:std::as_const(targets)) {
            const QString status=jobOf(synced.preset,folder).value("status").toString();
            const bool made=status=="submitted" || status=="generated" || status=="exported";
            if(generate && exporting)done+=(made?1:0)+(status=="exported"?1:0);
            else done+=reached(status)?1:0;
            finished+=reached(status)?1:0;
            lines<<QStringLiteral("%1 %2 · %3").arg(reached(status) && action!="redownload"?QStringLiteral("✓"):QStringLiteral("○"),
                assetName(folder),status.isEmpty()?QStringLiteral("not submitted"):status);
        }
        const int steps=targets.size()*(generate && exporting?2:1);
        const QString current=state.value("current").toString(),text=state.value("status").toString();
        if(text!=lastStatus && !text.isEmpty()) {context.info(current.isEmpty()?text:current+": "+text);lastStatus=text;}
        ToolProgress progress{steps?double(done)/steps:0,current.isEmpty()?text:current+" · "+text};
        progress.filesDone=finished;
        progress.filesTotal=targets.size();
        progress.tasks=lines.join('\n');
        context.progress(progress);
        if(!state.value("running").toBool())break;
        if(elapsed.elapsed()>timeoutMs)
            return ToolResult::failure("The Tripo queue is still running after the time limit. Follow it with tripo.studio_state.",
                                       QJsonObject{{"imported",QJsonArray::fromStringList(imported)}});
    }

    // Too few credits end a pass early: the assets left without a job were simply not created.
    QString shortage=state.value("notice").toString();
    for(auto it=errors.begin();shortage.isEmpty() && it!=errors.end();++it)
        if(isCreditsShortage(it.value().toString()))shortage=it.value().toString();
    if(!isCreditsShortage(shortage))shortage.clear();

    QJsonArray results,notGenerated;
    int ok=0,failed=0;
    for(const auto& folder:std::as_const(targets)) {
        const auto job=jobOf(synced.preset,folder);
        const bool good=reached(job.value("status").toString());
        ok+=good?1:0;
        if(!good) {
            if(!shortage.isEmpty() && job.isEmpty())notGenerated.append(assetName(folder));
            else ++failed;
        }
        results.append(QJsonObject{{"asset",assetName(folder)},{"status",job.value("status").toString("not submitted")},
            {"model_id",job.value("modelId")},{"file",job.value("file")},{"ok",good}});
    }
    QJsonObject data{{"action",action},{"requested",targets.size()},{"succeeded",ok},{"assets",results},
        {"imported",QJsonArray::fromStringList(imported)},{"errors",errors}};
    if(!shortage.isEmpty()) {
        const QString notice=shortageNotice(shortage)+(notGenerated.isEmpty()?QString():QStringLiteral(" Не сгенерировано ассетов: %1.").arg(notGenerated.size()));
        context.warning(notice);
        data.insert("credits_short",true);
        data.insert("not_generated",notGenerated);
        data.insert("warnings",QJsonArray{notice});
    }
    if(cancelled)return ToolResult::cancel(data);
    if(failed) {
        const QString first=errors.isEmpty()?QString():errors.begin().value().toString();
        return ToolResult::failure(QStringLiteral("%1 of %2 assets finished.%3").arg(ok).arg(targets.size()).arg(first.isEmpty()?QString():" "+first),data);
    }
    return ToolResult::success(data);
}

ToolResult queueGenerate(const QJsonObject& args,ToolContext& context) {return runQueue("generate",args,context);}
ToolResult queueDownload(const QJsonObject& args,ToolContext& context) {
    const QString action=args.value("action").toString("download");
    if(action!="download" && action!="redownload" && action!="check")return ToolResult::failure("action: download, redownload or check.");
    return runQueue(action,args,context);
}

ToolResult queueStop(const QJsonObject&,ToolContext& context) {
    Studio studio(context);
    QString error;
    if(!studio.open(&error))return ToolResult::failure(error);
    const auto data=studio.call("tripo_queue_stop",{},&error);
    return error.isEmpty()?ToolResult::success(data):ToolResult::failure(error,data);
}

ToolResult forgetJobs(const QJsonObject& args,ToolContext& context) {
    const QString root=packOf(args);
    const auto names=args.value("assets").toArray();
    if(names.isEmpty())return ToolResult::failure("Name the assets whose jobs are forgotten.");
    if(!runLock().tryLock())return ToolResult::failure("A Tripo run of MeshFlow is active.");
    const auto unlock=qScopeGuard([]{runLock().unlock();});
    Studio studio(context);
    Synced synced;
    QString error;
    // The panel remembers jobs too: they are forgotten there first, or they would come back.
    if(!prepare(studio,root,&synced,&error))return ToolResult::failure(error);
    QJsonArray folders;
    for(const auto& value:names) {
        const int index=assetIndex(synced.preset,value.toString());
        if(index<0)return ToolResult::failure(QStringLiteral("No single asset called \"%1\" in the preset.").arg(value.toString()));
        folders.append(synced.preset.value("assets").toArray().at(index).toObject().value("folder"));
    }
    QJsonObject state;
    if(!loadQueue(studio,root,&state,&error,context.cancelFlag))return ToolResult::failure(error);
    studio.call("tripo_queue_reset",{{"assets",folders}},&error);
    if(!error.isEmpty())return ToolResult::failure(error);
    QMutexLocker lock(&presetLock());
    auto preset=loadPreset(root,&error);
    if(preset.isEmpty())return ToolResult::failure(error);
    auto assets=preset.value("assets").toArray();
    for(const auto& folder:std::as_const(folders)) {
        const int index=assetIndex(preset,folder.toString());
        if(index<0)continue;
        auto row=assets.at(index).toObject();
        row.remove("job");
        assets.replace(index,row);
    }
    preset.insert("assets",assets);
    if(!savePreset(root,preset,&error))return ToolResult::failure(error);
    return ToolResult::success(describePreset(root,preset,true));
}

// Single generation: images chosen directly, without a pack queue.
QJsonObject imageArguments(const QJsonObject& args,QString* error) {
    const bool single=args.value("mode").toString("multiview")=="single";
    QJsonObject upload{{"mode",single?"single":"multiview"}};
    for(const auto& view:views()) {
        const QString file=args.value(view).toString();
        if(file.isEmpty() || (single && view!="front"))continue;
        if(!QFileInfo(file).isFile()) {*error=QStringLiteral("Image not found: %1").arg(file);return {};}
        upload.insert(view,QDir::toNativeSeparators(clean(file)));
    }
    if(upload.size()<2)*error=single?"Give the front image.":"Give at least one view image.";
    return upload;
}

// Uploads the images and selects mode and model; returns Studio's state (with the price).
bool uploadSingle(Studio& studio,const QJsonObject& args,QJsonObject* state,QString* error,ToolContext& context) {
    const auto upload=imageArguments(args,error);
    if(!error->isEmpty() || !studio.open(error))return false;
    context.progress({0.05,"Uploading images to Tripo Studio"});
    studio.call("tripo_upload_images",upload,error,context.cancelFlag);
    if(!error->isEmpty())return false;
    context.progress({0.2,"Selecting the AI model"});
    *state=studio.call("tripo_configure",{{"mode",upload.value("mode")},{"model",args.value("model").toString("H3.1")}},error,context.cancelFlag)
               .value("state").toObject();
    return error->isEmpty();
}

ToolResult singleUpload(const QJsonObject& args,ToolContext& context) {
    Studio studio(context);
    QJsonObject state;
    QString error;
    if(!uploadSingle(studio,args,&state,&error,context))return ToolResult::failure(error);
    return ToolResult::success({{"studio",state}});
}

bool exportModel(Studio& studio,const QString& modelId,const QString& name,const QString& destination,QJsonObject* data,QString* error,ToolContext& context) {
    context.progress({0.5,"Waiting for the model and exporting"});
    const auto saved=studio.call("tripo_download",{{"modelId",modelId},{"name",name}},error,context.cancelFlag,kExportTimeoutMs);
    if(!error->isEmpty())return false;
    QString file=findDownload(saved.value("file").toString());
    if(!destination.isEmpty() && !file.isEmpty())file=moveModel(file,destination,name,error);
    if(file.isEmpty()) {
        if(error->isEmpty())*error="Chrome did not report the saved file.";
        return false;
    }
    data->insert("file",file);
    return true;
}

ToolResult singleGenerate(const QJsonObject& args,ToolContext& context) {
    const int maxCredits=args.value("max_credits").toInt(-1);
    if(maxCredits<0)return ToolResult::failure("max_credits is required.");
    const bool exporting=args.value("export").toBool(true);
    const QString name=args.value("name").toString().trimmed(),destination=clean(args.value("destination").toString());
    if(exporting && name.isEmpty())return ToolResult::failure("Give the model's file name (name).");
    if(!runLock().tryLock())return ToolResult::failure("A Tripo run of MeshFlow is already active.");
    const auto unlock=qScopeGuard([]{runLock().unlock();});
    Studio studio(context);
    QJsonObject state;
    QString error;
    if(!uploadSingle(studio,args,&state,&error,context))return ToolResult::failure(error);
    const int credits=state.value("credits").toInt(-1);
    if(!state.value("ready").toBool() || credits<0)return ToolResult::failure("Studio did not confirm the images, model or price.",{{"studio",state}});
    const auto shortageResult=[&context](const QString& message,QJsonObject data) {
        const QString notice=shortageNotice(message);
        context.warning(notice);
        data.insert("credits_short",true);
        data.insert("warnings",QJsonArray{notice});
        return ToolResult::success(data);
    };
    if(const int left=state.value("balance").toInt(-1);left>=0 && left<credits)
        return shortageResult(QStringLiteral("Not enough Tripo credits: %1 left, %2 needed.").arg(left).arg(credits),{{"studio",state}});
    if(credits>maxCredits)return ToolResult::failure(QStringLiteral("Studio asks %1 credits, the limit is %2.").arg(credits).arg(maxCredits),{{"studio",state}});
    if(context.isCancelled())return ToolResult::cancel();
    context.progress({0.3,"Creating the model"});
    const auto created=studio.call("tripo_generate",{{"mode",state.value("mode")},{"model",args.value("model").toString("H3.1")},
        {"maxCredits",maxCredits},{"track",true}},&error);
    const QString modelId=created.value("modelId").toString();
    if(isCreditsShortage(error))return shortageResult(error,{{"studio",state}});
    if(!error.isEmpty() || modelId.isEmpty())
        return ToolResult::failure(QStringLiteral("%1 Check Studio before trying again.").arg(error.isEmpty()?"Studio did not return a job ID.":error));
    QJsonObject data{{"model_id",modelId},{"credits",created.value("credits")}};
    context.info(QStringLiteral("Created model %1 for %2 credits.").arg(modelId).arg(created.value("credits").toInt()));
    if(exporting && !exportModel(studio,modelId,name,destination,&data,&error,context))
        return ToolResult::failure(QStringLiteral("The model %1 was created, but not exported: %2").arg(modelId,error),data);
    return ToolResult::success(data);
}

ToolResult downloadModel(const QJsonObject& args,ToolContext& context) {
    const QString name=args.value("name").toString().trimmed(),id=args.value("model_id").toString().trimmed().toLower();
    if(name.isEmpty() || id.isEmpty())return ToolResult::failure("model_id and name are required.");
    Studio studio(context);
    QString error;
    QJsonObject data{{"model_id",id}};
    if(!studio.open(&error) || !exportModel(studio,id,name,clean(args.value("destination").toString()),&data,&error,context))
        return ToolResult::failure(error,data);
    return ToolResult::success(data);
}

QJsonObject text(const QString& description) {return {{"type","string"},{"description",description}};}
QJsonObject flag(const QString& description) {return {{"type","boolean"},{"description",description}};}
QJsonObject integer(const QString& description) {return {{"type","integer"},{"description",description}};}
QJsonObject list(const QString& description) {return {{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description",description}};}
QJsonObject choice(const QStringList& values,const QString& description) {
    return {{"type","string"},{"enum",QJsonArray::fromStringList(values)},{"description",description}};
}
QJsonObject schema(const QJsonObject& properties,const QStringList& required) {
    return {{"type","object"},{"properties",properties},{"required",QJsonArray::fromStringList(required)}};
}
}

void registerTools(ToolRegistry& registry) {
    const QJsonObject pack{{"pack_root",text("Asset pack folder, e.g. D:/Work/3D Stocks/3D Asset Packs/!FinalAssetPacks/25_Meteorite_Rocks")}};
    const auto with=[](QJsonObject base,const QJsonObject& more) {
        for(auto it=more.begin();it!=more.end();++it)base.insert(it.key(),it.value());
        return base;
    };
    const auto add=[&registry](const QString& id,const QString& title,const QString& description,const QJsonObject& properties,
                               const QStringList& required,const QStringList& paths,bool writes,bool confirm,bool alwaysAsk,ToolHandler handler) {
        ToolDescriptor tool;
        tool.id=id;tool.module="ai_3d_generation";tool.title=title;tool.description=description;
        tool.inputSchema=schema(properties,required);tool.pathArguments=paths;
        tool.writesFiles=writes;tool.requiresConfirmation=confirm;tool.alwaysAsk=alwaysAsk;
        registry.registerTool(tool,std::move(handler));
    };
    add("tripo.preset_get","Tripo Preset",
        "Reads the pack's Tripo preset (<pack>/<folder>-tripo-preset.json, or one built from !SourceFiles): assets, views front/back/left/right, "
        "switched-off views, jobs, imported models and each asset's status. Read-only.",
        pack,{"pack_root"},{"pack_root"},false,false,false,presetGet);
    add("tripo.preset_edit","Edit Tripo Preset",
        "Changes the pack's Tripo preset and saves it. selected selects assets[] (all when empty). For one view: view plus file (image of the asset "
        "folder, empty clears), import_file (copies an outside image in) or enabled; swap exchanges two views. model_id records a job checked in "
        "Studio. auto_export, path_hint, rescan.",
        with(pack,{{"assets",list("Asset names or folders")},{"selected",flag("Include in the queue")},{"view",choice(views(),"View to change")},
                   {"file",text("Image file name in the asset folder; empty clears the view")},{"import_file",text("Absolute path of an image to copy into the asset folder")},
                   {"enabled",flag("Upload this view")},{"swap",list("Two views to exchange, e.g. [\"left\",\"right\"]")},
                   {"model_id",text("Studio model ID of an existing job")},{"auto_export",flag("Preset's download-after-submission option")},
                   {"path_hint",text("Preset's folder path hint")},{"rescan",flag("Add new asset folders, drop vanished ones without a job")}}),
        {"pack_root"},{"pack_root","import_file"},true,false,false,presetEdit);
    add("tripo.import_downloads","Import Tripo Downloads",
        "Moves exported models that Chrome saved outside the pack into their asset folders as <asset>.<ext> and updates the preset.",
        pack,{"pack_root"},{"pack_root"},true,false,false,importTool);
    add("tripo.studio_state","Tripo Queue State",
        "Connects to the FAB Publisher panel and reads its Tripo queue. With pack_root the jobs are taken into the preset and finished downloads "
        "imported. studio=true also reads the Studio tab (opening it when needed).",
        with(pack,{{"studio",flag("Also read the Studio tab")}}),{},{"pack_root"},false,false,false,studioState);
    add("tripo.queue_load","Load Pack into Tripo Queue",
        "Sends the pack's preset and view images to the panel's generation queue (no folder picker). Spends nothing.",
        pack,{"pack_root"},{"pack_root"},true,true,false,queueLoad);
    add("tripo.queue_generate","Generate with Tripo (credits)",
        "SPENDS PAID TRIPO CREDITS: only on the user's request (approved=true). Creates the chosen assets (assets[], or the first `count` selected "
        "ready ones, or all selected) with at most max_credits each, waits, exports and saves the models into the asset folders (auto_export, on by "
        "default). Assets with a job are never created again.",
        with(pack,{{"assets",list("Asset names or folders")},{"count",integer("Only the first N selected assets that need it")},
                   {"max_credits",integer("Credit limit per asset")},{"model",choice(models(),"Studio AI model (default H3.1)")},
                   {"auto_export",flag("Wait for the models and download them (default true)")},{"timeout_minutes",integer("Default 240")}}),
        {"pack_root","max_credits"},{"pack_root"},true,true,true,queueGenerate);
    add("tripo.queue_download","Download Tripo Models",
        "For assets with a job: download waits for the model and saves it into the asset folder, redownload exports finished ones again, check only "
        "reads readiness. Spends nothing.",
        with(pack,{{"action",choice({"download","redownload","check"},"Default download")},{"assets",list("Asset names or folders")},
                   {"count",integer("Only the first N")},{"timeout_minutes",integer("Default 240")}}),
        {"pack_root"},{"pack_root"},true,true,false,queueDownload);
    add("tripo.queue_stop","Stop Tripo Queue",
        "Stops the panel's queue after its current action. Jobs already created in Studio keep running there.",
        {},{},{},false,false,false,queueStop);
    add("tripo.forget_jobs","Forget Tripo Jobs",
        "Removes the recorded jobs of assets[] (panel and preset) so they can be generated again, which costs credits again. Only when the user "
        "asks, after checking Studio.",
        with(pack,{{"assets",list("Asset names or folders")}}),{"pack_root","assets"},{"pack_root"},true,true,true,forgetJobs);

    const QJsonObject images{{"mode",choice({"single","multiview"},"Default multiview")},{"front",text("Front image (the single image)")},
        {"back",text("Back image")},{"left",text("Left image")},{"right",text("Right image")},{"model",choice(models(),"Default H3.1")}};
    const QStringList imagePaths{"front","back","left","right"};
    add("tripo.single_upload","Upload Images to Tripo",
        "Uploads one image or up to four views into Tripo Studio and selects the AI model; returns the price. Spends nothing.",
        images,{"front"},imagePaths,false,true,false,singleUpload);
    add("tripo.single_generate","Generate One Model (credits)",
        "SPENDS PAID TRIPO CREDITS: only on the user's request (approved=true). Uploads the images, creates one model with at most max_credits, "
        "and with export (default) saves it as <name> into destination.",
        with(images,{{"max_credits",integer("Credit limit")},{"name",text("File name of the model")},
                     {"destination",text("Folder the model is moved into; empty keeps it in Downloads")},{"export",flag("Download the model (default true)")}}),
        {"front","max_credits"},imagePaths+QStringList{"destination"},true,true,true,singleGenerate);
    add("tripo.download_model","Download a Tripo Model",
        "Exports an existing Studio model by ID under `name` and moves it into destination. Spends nothing.",
        {{"model_id",text("Studio model ID")},{"name",text("File name without extension")},{"destination",text("Target folder")}},
        {"model_id","name"},{"destination"},true,true,false,downloadModel);
}
}
