#include "ProjectStore.h"
#include "PackInspector.h"
#include "core/ToolDispatcher.h"
#include "core/ToolRegistry.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMap>
#include <QMutex>
#include <QSaveFile>
#include <QStandardPaths>
#include <memory>

namespace MeshFlow::Projects {
namespace {
QMutex& lock() {static QMutex mutex;return mutex;}
constexpr int kMaxRuns=300;
QString clean(const QString& path) {return path.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(path.trimmed()).absoluteFilePath());}
bool samePath(const QString& a,const QString& b) {return a.compare(b,Qt::CaseInsensitive)==0;}
QJsonObject stringProperty(const QString& description) {return {{"type","string"},{"description",description}};}
}

QString ProjectStore::defaultFile() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("projects.json"));
}
QString ProjectStore::defaultLibrary() {return QStringLiteral("D:/Work/3D Stocks/3D Asset Packs/!FinalAssetPacks");}
ProjectStore::ProjectStore(QString file):m_file(file.isEmpty()?defaultFile():std::move(file)) {}

QJsonObject ProjectStore::read() const {
    QFile file(m_file);
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
bool ProjectStore::write(const QJsonObject& data,QString* error) const {
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    if(!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(data).toJson(QJsonDocument::Indented))<0 || !file.commit()) {
        if(error)*error=QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(m_file));
        return false;
    }
    return true;
}
QString ProjectStore::library() const {
    QMutexLocker locker(&lock());
    const QString folder=read().value("library").toString();
    return folder.isEmpty()?defaultLibrary():folder;
}
QJsonArray ProjectStore::packs() const {QMutexLocker locker(&lock());return read().value("packs").toArray();}
QString ProjectStore::updatedAt() const {QMutexLocker locker(&lock());return read().value("updated_at").toString();}

QJsonObject ProjectStore::scan(const QString& libraryFolder,QString* error) {
    const QString folder=libraryFolder.trimmed().isEmpty()?library():clean(libraryFolder);
    if(!QFileInfo(folder).isDir()) {
        if(error)*error=QStringLiteral("Library folder not found: %1").arg(QDir::toNativeSeparators(folder));
        return {};
    }
    QJsonArray records;
    QStringList found;
    for(const auto& pack:findPacks(folder)) {records.append(inspectPack(pack));found<<pack;}
    QMutexLocker locker(&lock());
    auto data=read();
    for(const auto& value:data.value("packs").toArray()) {
        auto old=value.toObject();
        const QString root=old.value("root").toString();
        if(found.contains(root,Qt::CaseInsensitive))continue;
        // Packs of another library are dropped; vanished packs of this one are history.
        if(!root.startsWith(folder+'/',Qt::CaseInsensitive))continue;
        old.insert("missing",true);
        records.append(old);
    }
    data={{"schema",1},{"library",folder},{"updated_at",QDateTime::currentDateTime().toString(Qt::ISODate)},{"packs",records}};
    if(!write(data,error))return {};
    return data;
}

QJsonObject ProjectStore::setState(const QString& packRoot,const QJsonObject& changes,QString* error) {
    const QString root=clean(packRoot);
    if(!QFileInfo(root).isDir()) {if(error)*error=QStringLiteral("Pack folder not found: %1").arg(QDir::toNativeSeparators(root));return {};}
    const QString status=changes.value("status").toString();
    if(changes.contains("status") && status!=QLatin1String("auto") && !publicationStates().contains(status)) {
        if(error)*error=QStringLiteral("status must be auto or one of %1").arg(publicationStates().join(", "));
        return {};
    }
    for(const auto* key:{"submitted_at","published_at"}) {
        const QString text=changes.value(QLatin1String(key)).toString();
        if(!text.isEmpty() && !QDate::fromString(text.left(10),Qt::ISODate).isValid()) {
            if(error)*error=QStringLiteral("%1 must be a date (yyyy-MM-dd), got \"%2\"").arg(QLatin1String(key),text);
            return {};
        }
    }
    QMutexLocker locker(&lock());
    auto project=loadProjectFile(root);
    auto publication=project.value("publication").toObject();
    if(status==QLatin1String("auto"))publication.remove("status");
    else if(!status.isEmpty()) {
        publication.insert("status",status);
        // The day the user marked it published, unless they give one.
        if(status==QLatin1String("published") && !changes.contains("published_at") && publication.value("published_at").toString().isEmpty()
           && changes.value("stamp").toBool(true))
            publication.insert("published_at",QDate::currentDate().toString(Qt::ISODate));
    }
    for(const auto* key:{"submitted_at","published_at"})
        if(changes.contains(QLatin1String(key)))publication.insert(QLatin1String(key),changes.value(QLatin1String(key)));
    project.insert("publication",publication);
    if(changes.contains("notes"))project.insert("notes",changes.value("notes"));
    if(changes.contains("excluded"))project.insert("excluded",changes.value("excluded").toBool());
    if(changes.contains("category"))project.insert("category",changes.value("category").toString().simplified());
    if(!saveProjectFile(root,project,error))return {};
    const auto record=inspectPack(root);
    auto data=read();
    auto list=data.value("packs").toArray();
    bool replaced=false;
    for(int i=0;i<list.size();++i)if(samePath(list.at(i).toObject().value("root").toString(),root)) {list[i]=record;replaced=true;}
    if(!replaced)list.append(record);
    data.insert("packs",list);
    if(!write(data,error))return {};
    return record;
}

bool ProjectStore::remove(const QString& packRoot,QString* error) {
    const QString root=clean(packRoot);
    QMutexLocker locker(&lock());
    auto data=read();
    if(data.isEmpty())return true;
    QJsonArray kept;
    for(const auto& value:data.value("packs").toArray())
        if(!samePath(value.toObject().value("root").toString(),root))kept.append(value);
    data.insert("packs",kept);
    data.insert("updated_at",QDateTime::currentDateTime().toString(Qt::ISODate));
    return write(data,error);
}

bool ProjectStore::refresh(const QString& packRoot,QString* error) {
    const QString root=clean(packRoot);
    if(!QFileInfo(root).isDir())return false;
    const auto record=inspectPack(root);
    QMutexLocker locker(&lock());
    auto data=read();
    // A database that never saw this library is filled by the next scan.
    if(data.isEmpty() || !root.startsWith(data.value("library").toString()+'/',Qt::CaseInsensitive))return true;
    auto list=data.value("packs").toArray();
    bool replaced=false;
    for(int i=0;i<list.size();++i)if(samePath(list.at(i).toObject().value("root").toString(),root)) {list[i]=record;replaced=true;}
    if(!replaced)list.append(record);
    data.insert("packs",list);
    return write(data,error);
}

void ProjectStore::recordRun(const QString& packRoot,const QString& stage,const QString& tool,const QDateTime& startedAt,double seconds,bool ok,bool agent) {
    const QString root=clean(packRoot);
    if(!QFileInfo(root).isDir() || stage.isEmpty())return;
    QMutexLocker locker(&lock());
    auto project=loadProjectFile(root);
    auto runs=project.value("runs").toArray();
    runs.append(QJsonObject{{"stage",stage},{"tool",tool},{"started_at",startedAt.toString(Qt::ISODate)},{"seconds",seconds},{"ok",ok},
                            {"by",agent?"agent":"ui"}});
    while(runs.size()>kMaxRuns)runs.removeFirst();
    project.insert("runs",runs);
    QString ignored;
    saveProjectFile(root,project,&ignored);
}

QString durationText(double seconds) {
    if(seconds<0)return QStringLiteral("—");
    const qint64 s=qRound64(seconds);
    if(s>=3600)return QStringLiteral("%1 h %2 min").arg(s/3600).arg((s/60)%60,2,10,QChar('0'));
    if(s>=60)return QStringLiteral("%1 min %2 s").arg(s/60).arg(s%60,2,10,QChar('0'));
    return QStringLiteral("%1 s").arg(s);
}

QJsonObject statistics(const QJsonArray& packs) {
    int counted=0,assets=0,meshes=0,timedAssets=0,timedPacks=0;
    double machine=0,timedSeconds=0;
    QMap<QString,double> stageSeconds;
    QMap<QString,int> stagePacks,statusPacks,statusAssets,months;
    for(const auto& value:packs) {
        const auto pack=value.toObject();
        if(pack.value("excluded").toBool() || pack.value("missing").toBool())continue;
        ++counted;
        const int own=pack.value("assets").toInt();
        assets+=own;
        meshes+=pack.value("meshes").toInt();
        const double seconds=pack.value("machine_seconds").toDouble();
        machine+=seconds;
        const auto stages=pack.value("stages").toObject();
        for(const auto& id:stageIds()) {
            const auto time=stages.value(id).toObject().value("seconds");
            if(!time.isDouble())continue;
            stageSeconds[id]+=time.toDouble();
            ++stagePacks[id];
        }
        // Per asset only where the heavy stage was measured, otherwise the average lies.
        if(own>0 && stages.value("blender").toObject().value("seconds").isDouble()) {timedAssets+=own;timedSeconds+=seconds;++timedPacks;}
        const QString status=pack.value("publication").toObject().value("status").toString(QStringLiteral("none"));
        ++statusPacks[status];
        statusAssets[status]+=own;
        QString date=pack.value("first_activity").toString();
        if(date.isEmpty())date=pack.value("created_at").toString();
        if(own>0 && date.size()>=7)months[date.left(7)]+=own;
    }
    QJsonArray stages,statuses,byMonth;
    for(const auto& id:stageIds())
        stages.append(QJsonObject{{"stage",id},{"title",stageTitle(id)},{"seconds",stageSeconds.value(id)},{"measured_packs",stagePacks.value(id)}});
    for(const auto& status:publicationStates())
        statuses.append(QJsonObject{{"status",status},{"title",publicationTitle(status)},{"packs",statusPacks.value(status)},{"assets",statusAssets.value(status)}});
    for(auto it=months.cbegin();it!=months.cend();++it)byMonth.append(QJsonObject{{"month",it.key()},{"assets",it.value()}});
    return {{"packs",counted},{"assets",assets},{"meshes",meshes},{"machine_seconds",machine},
            {"seconds_per_asset",timedAssets?QJsonValue(timedSeconds/timedAssets):QJsonValue()},{"timed_packs",timedPacks},{"timed_assets",timedAssets},
            {"stages",stages},{"publication",statuses},{"months",byMonth}};
}

void registerTools(ToolRegistry& registry,const QString& storeFile) {
    ToolDescriptor scan;
    scan.id="projects.scan";
    scan.module="projects";
    scan.title="Scan Pack Library";
    scan.description="Reads every asset pack of the library (stages, measured time, unique assets, publication state) and updates MeshFlow's "
                     "project database. Nothing is written into the packs.";
    scan.inputSchema={{"type","object"},{"properties",QJsonObject{{"folder",stringProperty("Library folder; default: the saved one")}}}};
    scan.pathArguments={"folder"};
    registry.registerTool(scan,[storeFile](const QJsonObject& args,ToolContext& context){
        ProjectStore store(storeFile);
        QString error;
        const auto data=store.scan(args.value("folder").toString(),&error);
        if(!error.isEmpty())return ToolResult::failure(error);
        context.info(QStringLiteral("%1 pack(s) in %2").arg(data.value("packs").toArray().size()).arg(QDir::toNativeSeparators(data.value("library").toString())));
        return ToolResult::success(data);
    });

    ToolDescriptor list;
    list.id="projects.list";
    list.module="projects";
    list.title="List Projects";
    list.description="The packs of MeshFlow's project database as last scanned. Read-only.";
    list.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(list,[storeFile](const QJsonObject&,ToolContext&){
        ProjectStore store(storeFile);
        return ToolResult::success({{"library",store.library()},{"updated_at",store.updatedAt()},{"packs",store.packs()}});
    });

    ToolDescriptor stats;
    stats.id="projects.stats";
    stats.module="projects";
    stats.title="Production Statistics";
    stats.description="Totals of the scanned packs: unique assets (MID+LOW = one asset), publication states, measured machine time per stage "
                      "and per asset, assets per month. Excluded packs are not counted. Read-only.";
    stats.inputSchema={{"type","object"},{"properties",QJsonObject{}}};
    registry.registerTool(stats,[storeFile](const QJsonObject&,ToolContext&){
        return ToolResult::success(statistics(ProjectStore(storeFile).packs()));
    });

    ToolDescriptor set;
    set.id="projects.set_state";
    set.module="projects";
    set.title="Set Project State";
    set.description="Sets a pack's publication state (auto, none, draft, in_review, published, rejected), dates, notes, category or exclusion from "
                    "statistics in <pack>/meshflow.project.json. Change the publication state only on the user's word.";
    set.inputSchema={{"type","object"},{"properties",QJsonObject{
        {"pack_root",stringProperty("The asset pack folder")},
        {"status",stringProperty("auto, none, draft, in_review, published or rejected")},
        {"submitted_at",stringProperty("yyyy-MM-dd, empty clears")},{"published_at",stringProperty("yyyy-MM-dd, empty clears")},
        {"stamp",QJsonObject{{"type","boolean"},{"description","published without published_at: use today (default true)"}}},
        {"notes",stringProperty("Free text")},{"category",stringProperty("Series of the pack, e.g. Desert Environment")},{"excluded",QJsonObject{{"type","boolean"},{"description","Do not count in statistics"}}}}},
        {"required",QJsonArray{"pack_root"}}};
    set.pathArguments={"pack_root"};
    set.writesFiles=true;
    set.requiresConfirmation=true;
    registry.registerTool(set,[storeFile](const QJsonObject& args,ToolContext&){
        QString error;
        const auto record=ProjectStore(storeFile).setState(args.value("pack_root").toString(),args,&error);
        if(!error.isEmpty())return ToolResult::failure(error);
        return ToolResult::success(record);
    });
}

QString RunRecorder::stageOfTool(const QString& toolId) {
    // Blender, ZBrush and Unreal write their own timing reports.
    if(toolId==QLatin1String("blender.prepare_pack"))return QStringLiteral("prepare");
    if(toolId==QLatin1String("package.build_archives"))return QStringLiteral("package");
    if(toolId==QLatin1String("media.copy_assets") || toolId==QLatin1String("media.collect_results"))return QStringLiteral("media");
    if(toolId==QLatin1String("listing.save"))return QStringLiteral("listing");
    if(toolId==QLatin1String("market.create_listing") || toolId==QLatin1String("market.fill_info") || toolId==QLatin1String("market.upload_media")
       || toolId==QLatin1String("market.add_format"))return QStringLiteral("draft");
    return {};
}

RunRecorder::RunRecorder(ToolDispatcher& dispatcher,QString storeFile,QObject* parent):QObject(parent),m_storeFile(std::move(storeFile)) {
    connect(&dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        const QString stage=stageOfTool(call->toolId());
        if(stage.isEmpty())return;
        const auto args=call->arguments();
        QString pack=args.value("pack_root").toString();
        if(pack.isEmpty())pack=args.value("project_root").toString();
        if(pack.isEmpty())pack=args.value("source_dir").toString();
        if(pack.isEmpty())return;
        auto timer=std::make_shared<QElapsedTimer>();
        auto startedAt=std::make_shared<QDateTime>();
        connect(call,&ToolCall::started,this,[timer,startedAt]{timer->start();*startedAt=QDateTime::currentDateTime();});
        connect(call,&ToolCall::finished,this,[this,timer,startedAt,pack,stage,tool=call->toolId(),agent=call->caller()==Caller::Agent](const ToolResult& result){
            if(!timer->isValid())return; // refused before it ran
            ProjectStore(m_storeFile).recordRun(pack,stage,tool,*startedAt,timer->elapsed()/1000.0,result.ok,agent);
        });
    });
}
}
