#include "JobReport.h"
#include "RetopoBridge.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace MeshFlow::Blender {
namespace {
QJsonObject readJson(const QString& path) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))return {};
    QByteArray bytes=file.readAll();
    if(bytes.startsWith("\xEF\xBB\xBF"))bytes.remove(0,3);
    return QJsonDocument::fromJson(bytes).object();
}
int countFiles(const QString& folder,const QStringList& patterns) {
    int count=0;
    for(QDirIterator it(folder,patterns,QDir::Files,QDirIterator::Subdirectories);it.hasNext();it.next())++count;
    return count;
}
QString iso(double unixSeconds) {
    return unixSeconds>0?QDateTime::fromMSecsSinceEpoch(qint64(unixSeconds*1000)).toString(Qt::ISODate):QString();
}
// The toolkit's own summary of one phase run, found through the job status.
QJsonObject phaseSummary(const QJsonObject& status,const QString& phase) {
    QString folder=status.value(phase+"_report").toString();
    if(folder.isEmpty())folder=status.value(phase).toObject().value("directory").toString();
    auto summary=folder.isEmpty()?QJsonObject():readJson(folder+"/summary.json");
    if(summary.isEmpty())summary=status.value(phase).toObject().value("summary").toObject();
    if(summary.isEmpty())return {};
    return {{"report",QDir::fromNativeSeparators(folder)},{"status",summary.value("status")},{"total",summary.value("total_files")},
            {"successful",summary.value("successful_files")},{"failed",summary.value("failed_files")},{"skipped",summary.value("skipped_files")}};
}
bool phaseOk(const QJsonObject& phase,const QString& expected) {
    return phase.value("status").toString()==expected && phase.value("failed").toInt()==0 && phase.value("skipped").toInt()==0
        && phase.value("successful").toInt()>0 && phase.value("successful").toInt()==phase.value("total").toInt();
}
}

QJsonObject buildJobReport(const JobRecord& record) {
    const QString pack=QDir::cleanPath(QDir::fromNativeSeparators(record.sourceDir));
    const auto& status=record.lastStatus;
    const auto options=PipelineOptions::fromJson(status.value("options").toObject(record.options));
    const auto first=phaseSummary(status,QStringLiteral("phase1"));
    const auto second=phaseSummary(status,QStringLiteral("phase2"));
    const QString engine=pack+(options.engine==QLatin1String("UNITY")?QStringLiteral("/!Unity"):QStringLiteral("/!Unreal"));

    const auto finalInfo=readJson(pack+"/!Blend/MeshInfo_BlendFinal.json");
    const int assets=int(finalInfo.value("assets").toArray().size());
    const QJsonObject outputs{
        {"blend_files",countFiles(pack+"/!Blend",{"*.blend"})},
        {"generated_manifest",QFileInfo(pack+"/!Blend/MeshInfo_BlendGenerated.json").isFile()},
        {"final_manifest",QFileInfo(pack+"/!Blend/MeshInfo_BlendFinal.json").isFile()},
        {"final_assets",assets},
        {"fbx",countFiles(engine,{"*.fbx"})},{"glb",countFiles(engine,{"*.glb"})},{"gltf",countFiles(engine,{"*.gltf"})},
        {"ztl",countFiles(pack+"/!ZBrush",{"*.ztl"})},
        {"renders",countFiles(pack+"/!Renders",{"*.png","*.jpg","*.jpeg","*.webp"})},
        {"textures",countFiles(pack+"/Textures",{"*.png","*.jpg","*.jpeg","*.webp","*.exr","*.tga"})}};

    QJsonArray checks,problems;
    const auto check=[&](const QString& name,bool ok,const QString& detail) {
        checks.append(QJsonObject{{"name",name},{"ok",ok},{"detail",detail}});
        if(!ok)problems.append(QStringLiteral("%1: %2").arg(name,detail));
    };
    const auto phaseDetail=[](const QJsonObject& p) {
        return p.isEmpty()?QStringLiteral("no Blender report")
            :QStringLiteral("%1, %2 of %3 successful, %4 failed, %5 skipped").arg(p.value("status").toString()).arg(p.value("successful").toInt())
                .arg(p.value("total").toInt()).arg(p.value("failed").toInt()).arg(p.value("skipped").toInt());
    };
    const bool firstOk=phaseOk(first,QStringLiteral("DONE"));
    check(QStringLiteral("Phase 1 report"),firstOk,phaseDetail(first));
    check(QStringLiteral("Phase 2 report"),phaseOk(second,QStringLiteral("COMPLETED")),phaseDetail(second));
    const int imported=first.value("successful").toInt();
    check(QStringLiteral("Final blends"),assets>0 && assets>=imported && outputs.value("blend_files").toInt()>=assets,
          QStringLiteral("%1 asset(s) in the final manifest for %2 imported mesh(es)").arg(assets).arg(imported));
    const auto files=[&](bool wanted,const QString& name,const char* key) {
        const int found=outputs.value(QLatin1String(key)).toInt();
        if(wanted)check(name,found>=qMax(1,assets),QStringLiteral("%1 file(s) for %2 asset(s)").arg(found).arg(assets));
    };
    // Every export layout writes at least one file per asset.
    files(options.exportFbx,QStringLiteral("FBX export"),"fbx");
    files(options.exportGlb,QStringLiteral("GLB export"),"glb");
    files(options.exportGltf,QStringLiteral("GLTF export"),"gltf");
    files(options.zbrush(),QStringLiteral("ZBrush ZTL"),"ztl");
    files(options.render,QStringLiteral("Renders"),"renders");
    const QFileInfo blend(status.value("blend").toString(record.blendPath));
    check(QStringLiteral("Working blend"),blend.isFile(),QDir::toNativeSeparators(blend.filePath()));
    if(!record.error.isEmpty() && record.state!=JobState::Completed)problems.prepend(record.error);

    const bool verified=record.state==JobState::Completed && problems.isEmpty();
    const auto phaseState=[](bool ran,bool ok){return ok?QStringLiteral("done"):ran?QStringLiteral("failed"):QStringLiteral("none");};
    // Phase 2 is only "done" when its files passed the check as well.
    const QJsonObject phases{{"phase1",phaseState(!first.isEmpty() || record.state!=JobState::Completed,firstOk)},
                             {"phase2",phaseState(!second.isEmpty(),verified)}};
    QJsonArray warnings;
    for(const auto* phase:{"phase1","phase2"})
        for(const auto& warning:status.value(QLatin1String(phase)).toObject().value("warnings").toArray())warnings.append(warning);
    return {{"schema",1},{"writer","MeshFlow Pipeline Manager"},{"job_id",record.jobId},{"pack",pack},{"asset_name",record.assetName},
            {"state",toString(record.state)},{"started_at",iso(record.startedAt)},{"finished_at",iso(record.finishedAt)},
            {"elapsed_seconds",record.startedAt>0 && record.finishedAt>record.startedAt?record.finishedAt-record.startedAt:0.0},
            {"options",status.value("options").toObject(record.options)},{"blender",QJsonObject{{"phase1",first},{"phase2",second}}},
            {"timings",status.value("timings")},{"outputs",outputs},{"checks",checks},{"problems",problems},{"warnings",warnings},
            {"phases",phases},{"verdict",verified?"verified":"problems"}};
}

QString jobReportPath(const QString& packRoot,const QString& jobId) {
    if(packRoot.trimmed().isEmpty() || jobId.size()<8)return {};
    const QDir folder(QDir(packRoot).filePath(QStringLiteral("batch_reports/meshflow")));
    const auto found=folder.entryList({QStringLiteral("*_%1.json").arg(jobId.left(8))},QDir::Files,QDir::Name);
    return found.isEmpty()?QString():folder.filePath(found.last());
}

QString writeJobReport(const JobRecord& record) {
    if(!isTerminal(record.state) || record.jobId.size()<8 || record.sourceDir.isEmpty() || !QFileInfo(record.sourceDir).isDir())return {};
    if(const auto existing=jobReportPath(record.sourceDir,record.jobId);!existing.isEmpty())return existing;
    const QString folder=QDir(record.sourceDir).filePath(QStringLiteral("batch_reports/meshflow"));
    if(!QDir().mkpath(folder))return {};
    const auto when=record.finishedAt>0?QDateTime::fromMSecsSinceEpoch(qint64(record.finishedAt*1000)):QDateTime::currentDateTime();
    const QString path=QStringLiteral("%1/%2_%3.json").arg(folder,when.toString(QStringLiteral("yyyyMMdd_HHmmss")),record.jobId.left(8));
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(buildJobReport(record)).toJson(QJsonDocument::Indented))<0 || !file.commit())
        return {};
    return path;
}
}
