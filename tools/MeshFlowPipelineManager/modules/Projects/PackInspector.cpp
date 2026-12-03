#include "PackInspector.h"
#include "modules/Marketplace/FabPublisher.h"
#include <QCollator>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace MeshFlow::Projects {
namespace {
QJsonObject readJson(const QString& path) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    QByteArray bytes=file.readAll();
    if(bytes.startsWith("\xEF\xBB\xBF"))bytes.remove(0,3);
    return QJsonDocument::fromJson(bytes).object();
}
QString iso(const QDateTime& time) {return time.isValid()?time.toLocalTime().toString(Qt::ISODate):QString();}
QDateTime parse(const QString& text) {return text.isEmpty()?QDateTime():QDateTime::fromString(text,Qt::ISODate);}

struct Stage {
    QString state=QStringLiteral("none");
    double seconds=-1;   // -1: not measured
    int runs=0;
    QDateTime first,last;
    QString detail;
    void seen(const QDateTime& time) {
        if(!time.isValid())return;
        if(!first.isValid() || time<first)first=time;
        if(!last.isValid() || time>last)last=time;
    }
    void add(double value) {if(value>=0)seconds=qMax(0.0,seconds)+value;}
    QJsonObject json() const {
        return {{"state",state},{"seconds",seconds<0?QJsonValue():QJsonValue(seconds)},{"runs",runs},
                {"first_at",iso(first)},{"last_at",iso(last)},{"detail",detail}};
    }
};

QFileInfo newest(const QString& folder,const QStringList& patterns) {
    const auto list=QDir(folder).entryInfoList(patterns,QDir::Files,QDir::Time);
    return list.isEmpty()?QFileInfo():list.first();
}
int count(const QString& folder,const QStringList& patterns) {return int(QDir(folder).entryList(patterns,QDir::Files).size());}

// The newest report of one phase: its status and when it was written.
struct Report {bool found=false;QString status;int failed=0;QDateTime at;};
Report latestReport(const QString& root,int phase) {
    Report report;
    const auto folders=QDir(root+"/batch_reports").entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name|QDir::Reversed);
    for(const auto& folder:folders) {
        const QFileInfo file(folder.filePath()+"/summary.json");
        const auto summary=readJson(file.filePath());
        if(summary.isEmpty() || (summary.value("phase").toInt()==2?2:1)!=phase)continue;
        report={true,summary.value("status").toString().toUpper(),summary.value("failed_files").toInt(),file.lastModified()};
        break;
    }
    return report;
}
// The newest report MeshFlow wrote (batch_reports/meshflow/<stamp>_<job>.json), unless the
// toolkit has written a later run since.
struct ManagerReport {bool found=false;QString phase1,phase2,verdict;QJsonArray problems;QDateTime at;};
ManagerReport managerReport(const QString& root) {
    ManagerReport report;
    const auto files=QDir(root+"/batch_reports/meshflow").entryInfoList({"*.json"},QDir::Files,QDir::Name|QDir::Reversed);
    if(files.isEmpty())return report;
    const auto data=readJson(files.first().filePath());
    const auto phases=data.value("phases").toObject();
    if(phases.isEmpty())return report;
    QDateTime at=parse(data.value("finished_at").toString());
    if(!at.isValid())at=files.first().lastModified();
    for(const int phase:{1,2})if(const auto other=latestReport(root,phase);other.found && other.at>at.addSecs(120))return report;
    return {true,phases.value("phase1").toString(),phases.value("phase2").toString(),data.value("verdict").toString(),
            data.value("problems").toArray(),at};
}
// One phase from its output manifest and its newest report. A report newer than the output
// wins: a failed or interrupted rerun is not hidden by the files of an earlier one.
QString phaseState(const Report& report,const QFileInfo& output,bool outputsKept) {
    const bool succeeded=report.status.isEmpty() || report.status==QLatin1String("DONE") || report.status==QLatin1String("COMPLETED");
    if(report.found && (!succeeded || report.failed>0)) {
        if(output.isFile() && output.lastModified()>report.at)return QStringLiteral("done");
        return report.status==QLatin1String("RUNNING")?QStringLiteral("partial"):QStringLiteral("failed");
    }
    if(output.isFile() || (report.found && outputsKept))return QStringLiteral("done");
    return QStringLiteral("none");
}

// Every AI Retopo Toolkit run leaves batch_reports/<stamp>[_phase2]/summary.json.
Stage blenderStage(const QString& root,const QJsonObject& project,const QJsonObject& phases) {
    Stage stage;
    static const QRegularExpression stamp(QStringLiteral(R"(^(\d{8}_\d{6}))"));
    for(const auto& folder:QDir(root+"/batch_reports").entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
        const auto summary=readJson(folder.filePath()+"/summary.json");
        if(summary.isEmpty())continue;
        const auto timings=summary.value("timings").toObject();
        const bool second=summary.value("phase").toInt()==2;
        const double seconds=second?timings.value("phase2_seconds").toDouble(-1):timings.value("phase1_seconds").toDouble(-1);
        if(seconds>=0)stage.add(seconds+(second?qMax(0.0,timings.value("handoff_seconds").toDouble()):0.0));
        if(!second)++stage.runs;
        const auto match=stamp.match(folder.fileName());
        const auto started=match.hasMatch()?QDateTime::fromString(match.captured(1),QStringLiteral("yyyyMMdd_HHmmss")):QDateTime();
        stage.seen(started);
        stage.seen(started.isValid() && seconds>=0?started.addSecs(qint64(seconds)):QDateTime());
    }
    const QFileInfo final(root+"/!Blend/MeshInfo_BlendFinal.json");
    const int reported=stage.runs;
    // Reports removed by a cleanup: the time kept in the project file stands in for them,
    // beside the reports of later runs.
    if(const auto kept=project.value("blender_archive").toObject();!kept.isEmpty()) {
        const QDateTime first=parse(kept.value("first_at").toString()),last=parse(kept.value("last_at").toString());
        const bool earlier=stage.seconds<0 || (stage.first.isValid() && last<stage.first);
        // An archive that spans the present reports already contains them.
        const bool covers=!earlier && stage.first.isValid() && first<=stage.first && last>=stage.last;
        if(earlier || covers) {
            if(covers) {stage.seconds=-1;stage.runs=0;}
            stage.add(kept.value("seconds").toDouble(-1));
            stage.runs+=kept.value("runs").toInt();
            stage.seen(first);
            stage.seen(last);
        }
    }
    if(phases.value("finished").toBool()) {
        stage.state=QStringLiteral("done");
        if(final.isFile())stage.seen(final.lastModified());
    } else if(reported>0 || count(root+"/!Blend",{"*.blend"})>0 || phases.value("phase1").toString("none")!=QLatin1String("none")) {
        stage.state=QStringLiteral("partial");
    }
    if(stage.state!=QLatin1String("none")) {
        const int blends=count(root+"/!Blend",{"*.blend"});
        stage.detail=QStringLiteral("%1 · %2 .blend file(s)").arg(phases.value("summary").toString()).arg(blends);
        if(stage.seconds<0)stage.detail+=QStringLiteral(", no timing report");
    }
    return stage;
}

Stage zbrushStage(const QString& root) {
    Stage stage;
    const auto job=readJson(root+"/!ZBrush/job_result.json");
    const int files=count(root+"/!ZBrush/ZTL",{"*.ztl"});
    if(!job.isEmpty()) {
        double seconds=0;
        for(const auto& asset:job.value("assets").toArray())seconds+=asset.toObject().value("seconds").toDouble();
        stage.add(seconds);
        stage.runs=1;
        stage.seen(QFileInfo(root+"/!ZBrush/job_result.json").lastModified());
    }
    if(files>0) {
        stage.state=job.isEmpty() || job.value("finished").toBool()?QStringLiteral("done"):QStringLiteral("partial");
        stage.detail=QStringLiteral("%1 .ztl file(s)").arg(files);
        stage.seen(newest(root+"/!ZBrush/ZTL",{"*.ztl"}).lastModified());
    }
    return stage;
}

// <pack>/!Unreal/FinalProject/<name>_{Unreal|UEFN}_<stamp>/PipelineReport{UE|UEFN}.json
Stage unrealStage(const QString& root,bool uefn) {
    Stage stage;
    const QString kind=uefn?QStringLiteral("UEFN"):QStringLiteral("Unreal");
    const QString report=uefn?QStringLiteral("PipelineReportUEFN.json"):QStringLiteral("PipelineReportUE.json");
    bool passed=false;
    QDateTime delivered; // an export from before the plugin wrote timing reports
    for(const auto& folder:QDir(root+"/!Unreal/FinalProject").entryInfoList({QStringLiteral("*_%1_*").arg(kind)},QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
        const auto data=readJson(folder.filePath()+'/'+report);
        if(data.isEmpty()) {
            const QString info=uefn?QStringLiteral("/ProjectInfoUEFN.json"):QStringLiteral("/ProjectInfoUE.json");
            if(QFileInfo(folder.filePath()+info).isFile() && !QDir(folder.filePath()).entryList({"*.zip"},QDir::Files).isEmpty())
                delivered=qMax(delivered,QFileInfo(folder.filePath()+info).lastModified());
            continue;
        }
        ++stage.runs;
        stage.add(data.value("elapsed_seconds").toDouble(-1));
        stage.seen(parse(data.value("started_at_utc").toString()).toLocalTime());
        stage.seen(parse(data.value("finished_at_utc").toString()).toLocalTime());
        if(data.value("status").toString()==QLatin1String("passed"))passed=true;
    }
    if(stage.runs>0) {
        stage.state=passed?QStringLiteral("done"):QStringLiteral("partial");
        stage.detail=QStringLiteral("%1 run(s)%2").arg(stage.runs).arg(passed?QString():QStringLiteral(", none passed"));
    }
    if(delivered.isValid() && !passed) {
        stage.state=QStringLiteral("done");
        stage.seen(delivered);
        stage.detail=QStringLiteral("delivered export without a timing report");
    }
    return stage;
}

Stage packageStage(const QString& root,bool unrealDone,const QDateTime& lastExport) {
    Stage stage;
    const QString output=Market::outputFolder(root);
    const int zips=count(output,{"*.zip"});
    if(!zips)return stage;
    const bool fbx=!Market::formatArchives(root,QStringLiteral("FBX")).isEmpty();
    const bool ue=!Market::formatArchives(root,QStringLiteral("Unreal Engine")).isEmpty();
    stage.state=fbx && (ue || !unrealDone)?QStringLiteral("done"):QStringLiteral("partial");
    stage.detail=QStringLiteral("%1 archive(s) in Output").arg(zips);
    const QDateTime built=newest(output,{"*.zip"}).lastModified();
    stage.seen(built);
    // An export newer than every archive is not in Output yet.
    if(lastExport.isValid() && built.addSecs(60)<lastExport) {
        stage.state=QStringLiteral("partial");
        stage.detail+=QStringLiteral(", older than the latest Unreal export");
    }
    return stage;
}

Stage mediaStage(const QString& root) {
    Stage stage;
    const auto plan=Market::mediaPlan(root);
    const int thumbnails=plan.value("thumbnails").toArray().size();
    const int gallery=plan.value("gallery").toArray().size();
    if(!thumbnails && !gallery)return stage;
    stage.state=thumbnails==1 && gallery>0?QStringLiteral("done"):QStringLiteral("partial");
    const auto folder=Market::fabGallery(root);
    stage.detail=QStringLiteral("%1: %2 thumbnail, %3 gallery image(s)").arg(folder.motion?QStringLiteral("Motion gallery"):QStringLiteral("Photoshop gallery")).arg(thumbnails).arg(gallery);
    stage.seen(newest(folder.path,{"*.jpg","*.jpeg","*.png"}).lastModified());
    return stage;
}

Stage listingStage(const QString& root) {
    Stage stage;
    const QFileInfo file(Market::listingDataPath(root));
    if(!file.isFile())return stage;
    stage.state=QStringLiteral("done");
    stage.seen(file.lastModified());
    stage.detail=QStringLiteral("FabListing.json");
    return stage;
}

Stage draftStage(const QString& root,const QJsonObject& upload) {
    Stage stage;
    const auto steps=upload.value("steps").toObject();
    if(upload.value("listing_id").toString().isEmpty())return stage;
    QStringList open;
    for(const auto& step:Market::uploadSteps()) {
        if(step.id==QLatin1String("submit") || step.id==QLatin1String("model"))continue; // review is separate, the preview optional
        const bool format=step.stage==4;
        const bool converted=step.id==QLatin1String("format_gltf");
        if(format && Market::uploadArchives(root,converted?QStringLiteral("format_glb"):step.id).isEmpty())continue;
        const auto entry=steps.value(step.id).toObject();
        if(entry.value("status").toString()!=QLatin1String("done"))open<<step.title;
    }
    for(auto it=steps.begin();it!=steps.end();++it)stage.seen(parse(it.value().toObject().value("at").toString()));
    stage.seen(parse(upload.value("created_at").toString()));
    // A submitted listing is complete whatever steps were done by hand.
    const bool submitted=steps.value("submit").toObject().value("status").toString()==QLatin1String("done");
    stage.state=open.isEmpty() || submitted?QStringLiteral("done"):QStringLiteral("partial");
    stage.detail=open.isEmpty() || submitted?QStringLiteral("listing %1").arg(upload.value("listing_id").toString().left(8))
                                            :QStringLiteral("open: %1").arg(open.join(", "));
    return stage;
}

void assetCount(const QString& root,QJsonObject& pack) {
    const QString output=Market::outputFolder(root);
    const auto ue=readJson(newest(output,{"*ProjectInfoUE.json"}).filePath());
    const int fromUnreal=ue.value("geometry").toObject().value("assets").toInt();
    int assets=0,meshes=0;
    QString source;
    // Newest exports first: they describe the pack as it is now.
    const QStringList candidates={root+"/!Unreal/FBX/MeshInfo_FBX.json",root+"/!Unreal/GLB/MeshInfo_GLB.json",
                                  root+"/!Blend/MeshInfo_BlendFinal.json",newest(output,{"*MeshInfo_FBX.json"}).filePath(),
                                  newest(output,{"*MeshInfo_BlendFinal.json"}).filePath()};
    for(const auto& path:candidates) {
        const auto info=readJson(path);
        const int found=int(info.value("assets").toArray().size());
        if(!found)continue;
        assets=found;
        meshes=info.value("totals").toObject().value("meshes").toInt();
        source=QFileInfo(path).fileName();
        break;
    }
    if(fromUnreal>0) {
        assets=fromUnreal;
        source=QStringLiteral("ProjectInfoUE");
        if(const int unique=ue.value("geometry").toObject().value("unique_meshes").toInt();!meshes)meshes=unique;
    }
    if(!assets) {
        const auto manifest=readJson(newest(root,{"*_import_manifest.json"}).filePath());
        assets=manifest.value("summary").toObject().value("completed").toInt();
        if(assets)source=QStringLiteral("import manifest");
    }
    pack.insert("assets",assets);
    pack.insert("assets_source",source);
    pack.insert("meshes",meshes);
}
}

const QStringList& stageIds() {
    static const QStringList ids={"prepare","blender","zbrush","unreal","uefn","package","media","listing","draft"};
    return ids;
}
QString stageTitle(const QString& id) {
    static const QHash<QString,QString> titles={{"prepare","Prepare"},{"blender","Blender"},{"zbrush","ZBrush"},{"unreal","Unreal"},
        {"uefn","UEFN"},{"package","Package"},{"media","Media"},{"listing","Listing"},{"draft","Fab draft"}};
    return titles.value(id,id);
}
const QStringList& publicationStates() {
    static const QStringList states={"none","draft","in_review","published","rejected"};
    return states;
}
QString publicationTitle(const QString& state) {
    static const QHash<QString,QString> titles={{"none","Not listed"},{"draft","Draft"},{"in_review","In review"},{"published","Published"},{"rejected","Rejected"}};
    return titles.value(state,state);
}

QString projectFilePath(const QString& packRoot) {
    return packRoot.trimmed().isEmpty()?QString():QDir::cleanPath(QFileInfo(packRoot.trimmed()).absoluteFilePath())+QStringLiteral("/meshflow.project.json");
}
QJsonObject loadProjectFile(const QString& packRoot) {return readJson(projectFilePath(packRoot));}
bool saveProjectFile(const QString& packRoot,const QJsonObject& data,QString* error) {
    const QString path=projectFilePath(packRoot);
    QJsonObject out=data;
    out.insert("schema",1);
    QSaveFile file(path);
    if(path.isEmpty() || !QFileInfo(QFileInfo(path).absolutePath()).isDir() || !file.open(QIODevice::WriteOnly)
       || file.write(QJsonDocument(out).toJson(QJsonDocument::Indented))<0 || !file.commit()) {
        if(error)*error=QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    return true;
}

QJsonObject blenderPhases(const QString& packRoot) {
    const QString root=QDir::cleanPath(QFileInfo(packRoot).absoluteFilePath());
    const bool kept=QFileInfo(root+"/!Blend").isDir();
    const QFileInfo generated(root+"/!Blend/MeshInfo_BlendGenerated.json");
    const QFileInfo final(root+"/!Blend/MeshInfo_BlendFinal.json");
    const bool separated=!QDir(root).entryList({"*_Generated_*.blend"},QDir::Files).isEmpty();
    QString second=packRoot.trimmed().isEmpty()?QStringLiteral("none"):phaseState(latestReport(root,2),final,kept);
    QString first=packRoot.trimmed().isEmpty()?QStringLiteral("none"):phaseState(latestReport(root,1),generated,kept || separated);
    // The import manifest outlives the reports.
    if(first==QLatin1String("none") && !packRoot.trimmed().isEmpty()) {
        const auto manifest=readJson(newest(root,{"*_import_manifest.json"}).filePath());
        const auto files=manifest.value("files").toArray();
        int completed=0;
        for(const auto& file:files)completed+=file.toObject().value("status").toString()==QLatin1String("completed")?1:0;
        if(!files.isEmpty() && (separated || kept))first=completed==files.size()?QStringLiteral("done"):QStringLiteral("partial");
    }
    // MeshFlow's report guards the toolkit's: its failed file check overrules, and it stands
    // in when the toolkit's reports are gone. Newer runs or outputs make it stale.
    const auto manager=managerReport(root);
    const auto guard=[&manager,kept](QString& state,const QString& own,const QFileInfo& output) {
        if(!manager.found || (output.isFile() && output.lastModified()>manager.at.addSecs(60)))return;
        if(own==QLatin1String("failed"))state=own;
        else if(own==QLatin1String("done") && state==QLatin1String("none") && kept)state=own;
    };
    guard(first,manager.phase1,generated);
    guard(second,manager.phase2,final);
    const bool finished=second==QLatin1String("done");
    if(finished)first=QStringLiteral("done"); // Phase 2 is made from Phase 1
    const auto title=[](const QString& state) {
        if(state==QLatin1String("done"))return QStringLiteral("finished");
        if(state==QLatin1String("failed"))return QStringLiteral("failed");
        if(state==QLatin1String("partial"))return QStringLiteral("not completed");
        return QStringLiteral("not run");
    };
    return {{"phase1",first},{"phase2",second},{"finished",finished},
            {"sources",QJsonObject{{"blender",latestReport(root,1).found || latestReport(root,2).found},{"meshflow",manager.found},
                                   {"manifest",generated.isFile() || final.isFile()}}},
            {"check",manager.verdict},{"problems",manager.problems},
            {"finalized_at",finished && final.isFile()?iso(final.lastModified()):QString()},
            {"summary",QStringLiteral("Phase 1 %1 · Phase 2 %2").arg(title(first),title(second))}};
}

QJsonObject blenderTimingArchive(const QString& packRoot) {
    const QString root=QDir::cleanPath(QFileInfo(packRoot).absoluteFilePath());
    if(!QFileInfo(root+"/batch_reports").isDir())return {};
    const Stage stage=blenderStage(root,{},{});
    if(stage.seconds<0)return {};
    return {{"seconds",stage.seconds},{"runs",stage.runs},{"first_at",iso(stage.first)},{"last_at",iso(stage.last)}};
}

bool keepBlenderTiming(const QString& packRoot,QString* error) {
    auto archive=blenderTimingArchive(packRoot);
    if(archive.isEmpty())return true;
    auto project=loadProjectFile(packRoot);
    const auto old=project.value("blender_archive").toObject();
    // Earlier cleaned runs are added to; the same reports archived twice are not.
    if(!old.isEmpty() && parse(old.value("last_at").toString())<parse(archive.value("first_at").toString())) {
        archive.insert("seconds",archive.value("seconds").toDouble()+old.value("seconds").toDouble());
        archive.insert("runs",archive.value("runs").toInt()+old.value("runs").toInt());
        archive.insert("first_at",old.value("first_at"));
    }
    project.insert("blender_archive",archive);
    return saveProjectFile(packRoot,project,error);
}

QStringList referenceImages(const QString& packRoot) {
    const QDir root(QDir::cleanPath(QFileInfo(packRoot).absoluteFilePath()));
    if(packRoot.trimmed().isEmpty() || !root.exists())return {};
    const QStringList types={"*.png","*.jpg","*.jpeg","*.webp","*.bmp"};
    const auto files=root.entryInfoList(types,QDir::Files,QDir::Name|QDir::IgnoreCase);
    const QRegularExpression numbered(QStringLiteral("^%1_REF_\\d+$").arg(QRegularExpression::escape(root.dirName())),
                                      QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression named(QStringLiteral(R"(_ref([_\s\-]?\d+)?$)"),QRegularExpression::CaseInsensitiveOption);
    QStringList exact,marked,other;
    for(const auto& file:files) {
        const QString name=file.completeBaseName();
        (numbered.match(name).hasMatch()?exact:named.match(name).hasMatch()?marked:other)<<file.absoluteFilePath();
    }
    // A renamed pack keeps older reference names beside the numbered ones.
    if(!exact.isEmpty())return exact+marked;
    if(!marked.isEmpty())return marked;
    if(!other.isEmpty())return other;
    const QDir media(Market::fabGallery(root.absolutePath()).path);
    QStringList thumbnails;
    for(const auto& file:media.entryInfoList({"01_Thumbnail*"},QDir::Files,QDir::Name))thumbnails<<file.absoluteFilePath();
    return thumbnails;
}

QStringList sourceImages(const QString& packRoot,int limit) {
    const QDir root(QDir::cleanPath(QFileInfo(packRoot).absoluteFilePath()));
    if(packRoot.trimmed().isEmpty() || !root.exists())return {};
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    const auto sorted=[&order](QFileInfoList list) {
        std::sort(list.begin(),list.end(),[&order](const QFileInfo& a,const QFileInfo& b){return order.compare(a.fileName(),b.fileName())<0;});
        return list;
    };
    const auto folders=[&sorted](const QDir& folder) {return sorted(folder.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks));};
    QStringList pending;
    if(QFileInfo(root.filePath("!SourceFiles")).isDir())pending<<root.filePath("!SourceFiles");
    else for(const auto& folder:folders(root)) {
        static const QRegularExpression numbered(QStringLiteral(R"(^\d{2}_)"));
        if(numbered.match(folder.fileName()).hasMatch() && !folder.isJunction())pending<<folder.absoluteFilePath();
    }
    QStringList images;
    while(!pending.isEmpty() && images.size()<limit) {
        const QDir folder(pending.takeFirst());
        for(const auto& file:sorted(folder.entryInfoList({"*.png","*.jpg","*.jpeg","*.webp","*.bmp"},QDir::Files)))
            if(images.size()<limit)images<<file.absoluteFilePath();
        // Depth first: a folder's own sub-folders come right after it.
        int at=0;
        for(const auto& child:folders(folder))if(!child.isJunction())pending.insert(at++,child.absoluteFilePath());
    }
    return images;
}

QStringList findPacks(const QString& libraryFolder) {
    QStringList packs;
    if(libraryFolder.trimmed().isEmpty())return packs;
    static const QRegularExpression numbered(QStringLiteral(R"(^!?\d+[\s_\-])"));
    for(const auto& folder:QDir(libraryFolder).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)) {
        const QString path=folder.absoluteFilePath();
        bool pack=numbered.match(folder.fileName()).hasMatch() || QFileInfo::exists(path+"/pack.layout.json");
        for(const auto* marker:{"!Blend","!SourceFiles","!Unreal","!ZBrush"})pack=pack || QFileInfo(path+'/'+QLatin1String(marker)).isDir();
        if(pack)packs<<QDir::cleanPath(path);
    }
    return packs;
}

QJsonObject inspectPack(const QString& packRoot) {
    const QString root=QDir::cleanPath(QFileInfo(packRoot).absoluteFilePath());
    const QFileInfo folder(root);
    QJsonObject pack{{"pack",folder.fileName()},{"root",root},{"created_at",iso(folder.birthTime())}};
    static const QRegularExpression index(QStringLiteral(R"(^!?(\d+))"));
    if(const auto match=index.match(folder.fileName());match.hasMatch())pack.insert("index",match.captured(1));
    const auto project=loadProjectFile(root);
    const auto upload=Market::loadUploadState(root);

    QMap<QString,Stage> stages;
    const auto phases=blenderPhases(root);
    pack.insert("blender_phases",phases);
    stages["blender"]=blenderStage(root,project,phases);
    stages["zbrush"]=zbrushStage(root);
    stages["unreal"]=unrealStage(root,false);
    stages["uefn"]=unrealStage(root,true);
    stages["package"]=packageStage(root,stages["unreal"].state==QLatin1String("done"),qMax(stages["unreal"].last,stages["uefn"].last));
    stages["media"]=mediaStage(root);
    stages["listing"]=listingStage(root);
    stages["draft"]=draftStage(root,upload);
    Stage prepare;
    const QFileInfo layout(root+"/pack.layout.json");
    if(layout.isFile()) {prepare.state=QStringLiteral("done");prepare.seen(layout.lastModified());}
    else if(stages["blender"].state!=QLatin1String("none")) {prepare.state=QStringLiteral("done");prepare.detail=QStringLiteral("older layout");}
    stages["prepare"]=prepare;

    // Runs MeshFlow timed itself, for stages whose tools leave no report.
    for(const auto& value:project.value("runs").toArray()) {
        const auto run=value.toObject();
        const QString id=run.value("stage").toString();
        if(!QStringList{"prepare","package","listing","draft","media"}.contains(id))continue;
        auto& stage=stages[id];
        stage.add(run.value("seconds").toDouble(-1));
        ++stage.runs;
        stage.seen(parse(run.value("started_at").toString()));
    }

    double machine=0;
    QDateTime first,last;
    QJsonObject json;
    for(const auto& id:stageIds()) {
        const Stage& stage=stages[id];
        json.insert(id,stage.json());
        if(stage.seconds>0)machine+=stage.seconds;
        if(stage.first.isValid() && (!first.isValid() || stage.first<first))first=stage.first;
        if(stage.last.isValid() && (!last.isValid() || stage.last>last))last=stage.last;
    }
    const auto submit=upload.value("steps").toObject().value("submit").toObject();
    const bool submitted=submit.value("status").toString()==QLatin1String("done");
    const QString listing=upload.value("listing_id").toString();
    const auto manual=project.value("publication").toObject();
    QString status=submitted?QStringLiteral("in_review"):listing.isEmpty()?QStringLiteral("none"):QStringLiteral("draft");
    QString source=QStringLiteral("auto");
    if(publicationStates().contains(manual.value("status").toString())) {status=manual.value("status").toString();source=QStringLiteral("manual");}
    QString submittedAt=manual.value("submitted_at").toString();
    if(submittedAt.isEmpty() && submitted)submittedAt=submit.value("at").toString();
    pack.insert("publication",QJsonObject{{"status",status},{"source",source},{"submitted_at",submittedAt},
                                          {"published_at",manual.value("published_at").toString()}});
    // A listing that went to review is complete, whoever filled it.
    if(QStringList{"in_review","published","rejected"}.contains(status)) {
        auto draft=json.value("draft").toObject();
        if(draft.value("state").toString()!=QLatin1String("done")) {
            draft.insert("state","done");
            draft.insert("detail",QStringLiteral("listing %1").arg(publicationTitle(status).toLower()));
            json.insert("draft",draft);
        }
    }
    pack.insert("stages",json);
    pack.insert("machine_seconds",machine);
    pack.insert("first_activity",iso(first));
    pack.insert("last_activity",iso(last));
    assetCount(root,pack);

    pack.insert("listing_id",listing);
    pack.insert("title",readJson(Market::listingDataPath(root)).value("product").toObject().value("title").toString());
    pack.insert("excluded",project.value("excluded").toBool());
    pack.insert("notes",project.value("notes").toString());
    pack.insert("category",project.value("category").toString());
    return pack;
}
}
