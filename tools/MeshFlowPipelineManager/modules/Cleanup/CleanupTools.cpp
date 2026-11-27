#include "CleanupTools.h"
#include "CleanupCore.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include <QDir>
#include <QElapsedTimer>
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
void registerTools(ToolRegistry& registry,const QString& blenderStore) {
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
