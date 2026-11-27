#include "CleanupTools.h"
#include "CleanupCore.h"
#include "PackBackup.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QFileInfo>
#include <QJsonArray>

namespace MeshFlow::Cleanup {
namespace {
QJsonObject schema(const QJsonObject& properties,const QStringList& required) {
    return {{"type","object"},{"properties",properties},{"required",QJsonArray::fromStringList(required)}};
}
QJsonObject property(const QString& type,const QString& description) {return {{"type",type},{"description",description}};}

ToolResult packCleanup(const QString& store,const QJsonObject& args,bool execute) {
    const QString pack=args.value("source_dir").toString().trimmed();
    const QString mode=args.value("mode").toString();
    if(!QFileInfo(pack).isAbsolute())return ToolResult::failure(QStringLiteral("Choose an existing absolute pack folder."));
    if(execute && !args.value("expect").isObject())
        return ToolResult::failure(QStringLiteral("Preview the cleanup first and pass its files and bytes as expect."));
    Blender::JobStore jobs(store);
    if(const auto active=jobs.active();active && !Blender::isTerminal(active->state)
       && QDir::cleanPath(QDir::fromNativeSeparators(active->sourceDir)).compare(QDir::cleanPath(QDir::fromNativeSeparators(pack)),Qt::CaseInsensitive)==0
       && !Blender::isTerminal(Blender::refreshJob(jobs,*active).state))
        return ToolResult::failure(QStringLiteral("A Blender pipeline is running on this pack."));
    const bool bakes=args.value("delete_bakes").toBool();
    QString error;
    QJsonObject data;
    if(execute) {
        const auto expect=args.value("expect").toObject();
        data=cleanPack(pack,mode,bakes,expect.value("files").toInteger(-1),expect.value("bytes").toInteger(-1),&error);
    } else {
        const auto scan=scanPack(pack,mode,bakes,&error);
        if(error.isEmpty())data=preview(scan);
    }
    return error.isEmpty()?ToolResult::success(data):ToolResult::failure(error);
}

struct Files {QString jobs,projects,queue;};
bool samePack(const QString& a,const QString& b) {
    return QDir::cleanPath(QDir::fromNativeSeparators(a)).compare(QDir::cleanPath(QDir::fromNativeSeparators(b)),Qt::CaseInsensitive)==0;
}
// A pack a pipeline or the queue is working on stays.
QString busyWith(const Files& files,const QString& pack) {
    Blender::JobStore jobs(files.jobs);
    if(const auto active=jobs.active();active && !Blender::isTerminal(active->state) && samePack(active->sourceDir,pack)
       && !Blender::isTerminal(Blender::refreshJob(jobs,*active).state))
        return QStringLiteral("A Blender pipeline is running on this pack.");
    QFile queue(files.queue);
    if(queue.open(QIODevice::ReadOnly))
        for(const auto& value:QJsonDocument::fromJson(queue.readAll()).object().value("items").toArray()) {
            const auto item=value.toObject();
            if(!samePack(item.value("pack_root").toString(),pack))continue;
            for(const auto& step:item.value("steps").toArray())
                if(step.toObject().value("status").toString()==QLatin1String("running"))
                    return QStringLiteral("The Task Queue is working on this pack.");
        }
    return {};
}
QString backupFolderOf(const QJsonObject& args) {
    const QString given=args.value("backup_folder").toString().trimmed();
    return given.isEmpty()?BackupSettings::load().folder:given;
}
Progress report(ToolContext& context,qint64 total) {
    auto shown=std::make_shared<QElapsedTimer>();
    return [&context,total,shown](qint64 done,const QString& file) {
        if(!shown->isValid() || shown->elapsed()>200) {
            ToolProgress progress;
            progress.overall=total>0?double(done)/total:0;
            progress.current=file;
            context.progress(progress);
            shown->start();
        }
        return !context.isCancelled();
    };
}
ToolResult listPacks(const Files& files,const QJsonObject& args,ToolContext& context) {
    const QString given=args.value("folder").toString().trimmed();
    const QString folder=given.isEmpty()?Projects::ProjectStore(files.projects).library():QDir::fromNativeSeparators(given);
    if(!QFileInfo(folder).isDir())return ToolResult::failure(QStringLiteral("Folder not found: %1").arg(folder));
    QJsonArray packs;
    for(const auto& root:Projects::findPacks(folder)) {
        if(context.isCancelled())return ToolResult::cancel({{"folder",folder},{"packs",packs}});
        const auto record=Projects::inspectPack(root);
        const Size size=folderSize(root);
        packs.append(QJsonObject{{"pack",record.value("pack")},{"root",root},{"assets",record.value("assets")},
                                 {"publication",record.value("publication").toObject().value("status")},
                                 {"files",size.files},{"bytes",size.bytes}});
        ToolProgress progress;
        progress.current=record.value("pack").toString();
        context.progress(progress);
    }
    return ToolResult::success({{"folder",folder},{"packs",packs}});
}
ToolResult deletePack(const Files& files,const QJsonObject& args,ToolContext& context) {
    const QString given=args.value("pack_root").toString().trimmed();
    if(!QFileInfo(given).isAbsolute())return ToolResult::failure(QStringLiteral("pack_root must be an absolute pack folder."));
    const QString root=QDir::cleanPath(QDir::fromNativeSeparators(given));
    const auto settings=BackupSettings::load();
    const bool backup=args.value("backup").toBool(settings.enabled);
    const QString folder=backupFolderOf(args);
    Projects::ProjectStore store(files.projects);
    if(const auto why=packRemovalRefusal(root,store.library(),folder);!why.isEmpty())return ToolResult::failure(why);
    if(const auto why=busyWith(files,root);!why.isEmpty())return ToolResult::failure(why);
    const auto record=Projects::inspectPack(root);
    context.info(backup?QStringLiteral("Backing %1 up to %2").arg(QFileInfo(root).fileName(),QDir::toNativeSeparators(folder))
                       :QStringLiteral("Deleting %1 without a backup").arg(QFileInfo(root).fileName()));
    QString error;
    auto result=removePack(root,folder,backup,record,report(context,folderSize(root).bytes),&error);
    if(!error.isEmpty())return context.isCancelled()?ToolResult::cancel({{"root",root}}):ToolResult::failure(error);
    // A pack that is gone leaves the statistics.
    if(!QFileInfo::exists(root)) {
        QString why;
        if(!store.remove(root,&why)) {
            auto errors=result.value("errors").toArray();
            errors.append(why);
            result.insert("errors",errors);
        }
    }
    if(QFileInfo::exists(root))
        return ToolResult::failure(QStringLiteral("The pack folder could not be removed completely: %1")
                                       .arg(result.value("errors").toArray().first().toString()),result);
    return ToolResult::success(result);
}
ToolResult restore(const Files& files,const QJsonObject& args,ToolContext& context) {
    QString error;
    const auto result=restorePack(backupFolderOf(args),args.value("id").toString(),report(context,0),&error);
    if(!error.isEmpty())return ToolResult::failure(error);
    QString ignored;
    Projects::ProjectStore(files.projects).refresh(result.value("root").toString(),&ignored);
    return ToolResult::success(result);
}

QJsonObject describe(const Item& item) {
    return {{"path",item.path},{"kind",item.category},{"bytes",item.bytes},{"modified",item.modified}};
}
ToolResult scanTemp(const QJsonObject& args,ToolContext& context) {
    const QFileInfo folder(args.value("folder").toString().trimmed());
    if(!folder.isAbsolute() || !folder.isDir())return ToolResult::failure(QStringLiteral("Choose an existing absolute folder."));
    const BackupOptions options{args.value("backups").toBool(true),args.value("autosaves").toBool(true),
                                args.value("include_sources").toBool(false)};
    int visited=0;
    QElapsedTimer shown;
    shown.start();
    const auto found=findBackups(folder.absoluteFilePath(),options,[&](const QString& current){
        ++visited;
        if(shown.elapsed()>200) {
            ToolProgress progress;
            progress.current=QStringLiteral("%1 folder(s) · %2").arg(visited).arg(QDir::toNativeSeparators(current));
            context.progress(progress);
            shown.restart();
        }
        return !context.isCancelled();
    });
    QJsonArray files;
    qint64 bytes=0;
    for(const auto& item:found) {files.append(describe(item));bytes+=item.bytes;}
    const QJsonObject data{{"folder",QDir::cleanPath(folder.absoluteFilePath())},{"files",files},{"count",int(found.size())},
                           {"bytes",bytes},{"folders",visited}};
    return context.isCancelled()?ToolResult::cancel(data):ToolResult::success(data);
}
ToolResult deleteTemp(const QJsonObject& args,ToolContext& context) {
    const bool recycle=args.value("recycle_bin").toBool(true);
    const auto list=args.value("files").toArray();
    if(list.isEmpty())return ToolResult::failure(QStringLiteral("files must list the entries of service.scan_temp to delete."));
    int deleted=0;
    qint64 bytes=0;
    QStringList errors;
    for(int i=0;i<list.size() && !context.isCancelled();++i) {
        const auto o=list.at(i).toObject();
        const Item item{o.value("path").toString(),o.value("kind").toString(),false,1,o.value("bytes").toInteger(),o.value("modified").toInteger()};
        if(const auto why=removeBackup(item,recycle);why.isEmpty()) {++deleted;bytes+=item.bytes;}
        else errors<<why;
        ToolProgress progress;
        progress.overall=double(i+1)/list.size();
        progress.current=QFileInfo(item.path).fileName();
        context.progress(progress);
    }
    const QJsonObject data{{"deleted",deleted},{"deleted_bytes",bytes},{"recycle_bin",recycle},{"errors",QJsonArray::fromStringList(errors)}};
    return context.isCancelled()?ToolResult::cancel(data):ToolResult::success(data);
}
}

void registerTools(ToolRegistry& registry) {registerTools(registry,Blender::dataDirectory());}
void registerTools(ToolRegistry& registry,const QString& blenderStore,const QString& projectStore,const QString& queueFile) {
    const Files files{blenderStore,projectStore,queueFile.isEmpty()
        ?QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("queue.json")):queueFile};
    const auto service=[&registry](const QString& id,const QString& title,const QString& description,const QJsonObject& input,
                                   const QStringList& paths,bool writes,bool ask,ToolHandler handler) {
        ToolDescriptor d;
        d.id=id;
        d.module="service";
        d.title=title;
        d.description=description;
        d.inputSchema=input;
        d.pathArguments=paths;
        d.writesFiles=writes;
        d.requiresConfirmation=writes;
        d.alwaysAsk=ask;
        registry.registerTool(d,std::move(handler));
    };
    const auto folderProperty=property("string","Backup folder; default: the one set in Service");
    service("service.list_packs","List Packs with Sizes","Asset packs of the catalog (or a folder) with assets, publication state and "
            "size. Read-only.",schema({{"folder",property("string","Catalog folder; default: the saved one")}},{}),{"folder"},false,false,
            [files](const QJsonObject& a,ToolContext& c){return listPacks(files,a,c);});
    service("service.delete_pack","Delete Asset Pack","Remove a whole pack folder and drop it from the statistics. By default it is "
            "backed up first and can be restored. Run it only on the user's request for that pack.",
            schema({{"pack_root",property("string","The pack folder")},{"backup",property("boolean","Keep a restorable backup (default: the Service setting, on)")},
                    {"backup_folder",folderProperty}},{"pack_root"}),{"pack_root","backup_folder"},true,true,
            [files](const QJsonObject& a,ToolContext& c){return deletePack(files,a,c);});
    service("service.list_backups","List Pack Backups","Deleted packs that are kept as backups. Read-only.",
            schema({{"backup_folder",folderProperty}},{}),{"backup_folder"},false,false,[](const QJsonObject& a,ToolContext&){
                const QString folder=backupFolderOf(a);
                return ToolResult::success({{"folder",folder},{"backups",listBackups(folder)}});
            });
    service("service.restore_pack","Restore Deleted Pack","Move a backed-up pack back to where it was; nothing is overwritten.",
            schema({{"id",property("string","Entry id from service.list_backups")},{"backup_folder",folderProperty}},{"id"}),{"backup_folder"},
            true,false,[files](const QJsonObject& a,ToolContext& c){return restore(files,a,c);});
    service("service.delete_backup","Delete Pack Backup","Delete one backup for good. Run it only on the user's request.",
            schema({{"id",property("string","Entry id from service.list_backups")},{"backup_folder",folderProperty}},{"id"}),{"backup_folder"},
            true,true,[](const QJsonObject& a,ToolContext&){
                QString error;
                if(!removeBackupEntry(backupFolderOf(a),a.value("id").toString(),&error))return ToolResult::failure(error);
                return ToolResult::success({{"id",a.value("id")}});
            });

    for(const bool execute:{false,true}) {
        ToolDescriptor d;
        d.id=execute?"cleanup.pack":"cleanup.preview";
        d.module="blender";
        d.title=execute?"Clean Up Asset Pack":"Preview Asset Pack Cleanup";
        d.description=execute
            ?"Delete what cleanup.preview listed, without Blender. TEMP finalizes a finished pack (backup saves, extra .blend files; "
             "batch_reports stay, Bakes only with delete_bakes); PHASE2 removes the ! folders except !SourceFiles and the Textures "
             "folders; ALL also removes Phase 1 checkpoints, reports and the import manifest so the pack can be started again. "
             "Deleted files cannot be restored: run it only on the user's request."
            :"List what a pack cleanup would delete. Reads only; Blender is not started.";
        QJsonObject properties{{"source_dir",property("string","Pack folder")},
                               {"mode",QJsonObject{{"type","string"},{"enum",QJsonArray::fromStringList(modes())}}},
                               {"delete_bakes",property("boolean","TEMP: also delete the Bakes folder the working blend may use")}};
        QStringList required{"source_dir","mode"};
        if(execute) {
            properties.insert("expect",property("object","{files, bytes} of the preview the user confirmed"));
            required<<"expect";
        }
        d.inputSchema=schema(properties,required);
        d.pathArguments={"source_dir"};
        d.writesFiles=execute;
        d.requiresConfirmation=execute;
        d.alwaysAsk=execute; // agent control mode never deletes pack files on its own
        registry.registerTool(d,[blenderStore,execute](const QJsonObject& a,ToolContext&){return packCleanup(blenderStore,a,execute);});
    }
    ToolDescriptor find;
    find.id="service.scan_temp";
    find.module="service";
    find.title="Find Temporary Blender Files";
    find.description="Find *.blendN backup saves and *.blendAutosaveN files below a folder (the pack catalog or any other). Reads only.";
    find.inputSchema=schema({{"folder",property("string","Folder to search, subfolders included")},
                             {"backups",property("boolean","Include .blend1, .blend2 ... (default true)")},
                             {"autosaves",property("boolean","Include .blendAutosave files (default true)")},
                             {"include_sources",property("boolean","Also search !SourceFiles folders (default false)")}},{"folder"});
    find.pathArguments={"folder"};
    registry.registerTool(find,scanTemp);

    ToolDescriptor remove;
    remove.id="service.delete_temp";
    remove.module="service";
    remove.title="Delete Temporary Blender Files";
    remove.description="Delete entries returned by service.scan_temp (to the Recycle Bin by default). Only backup saves and autosaves "
                       "that are unchanged since the scan are removed. Run it only on the user's request.";
    remove.inputSchema=schema({{"files",property("array","Entries {path, kind, bytes, modified} from service.scan_temp")},
                               {"recycle_bin",property("boolean","Move to the Recycle Bin (default true) instead of deleting")}},{"files"});
    remove.pathArguments={"files[].path"};
    remove.writesFiles=true;
    remove.requiresConfirmation=true;
    remove.alwaysAsk=true;
    registry.registerTool(remove,deleteTemp);
}
}
