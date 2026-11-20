#include "BlenderJobStore.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QMutex>
#include <QSaveFile>

namespace MeshFlow::Blender {
namespace {
QMutex& storeLock() {static QMutex lock;return lock;}
constexpr int MaxJobs=50;
}

QJsonObject JobRecord::toJson() const {
    return {{"job_id",jobId},{"action",action},{"session_dir",sessionDir},{"pid",pid},{"source_dir",sourceDir},
            {"asset_name",assetName},{"import_format",importFormat},{"blend",blendPath},{"options",options},{"started_at",startedAt},
            {"finished_at",finishedAt},{"state",toString(state)},{"error",error},{"last_status",lastStatus}};
}
JobRecord JobRecord::fromJson(const QJsonObject& json) {
    JobRecord r;
    r.jobId=json.value("job_id").toString();
    r.action=json.value("action").toString(QStringLiteral("pipeline.start"));
    r.sessionDir=json.value("session_dir").toString();
    r.pid=json.value("pid").toInteger();
    r.sourceDir=json.value("source_dir").toString();
    r.assetName=json.value("asset_name").toString();
    r.importFormat=json.value("import_format").toString(QStringLiteral("AUTO"));
    r.blendPath=json.value("blend").toString();
    r.options=json.value("options").toObject();
    r.startedAt=json.value("started_at").toDouble();
    r.finishedAt=json.value("finished_at").toDouble();
    r.state=jobStateFromString(json.value("state").toString());
    r.error=json.value("error").toString();
    r.lastStatus=json.value("last_status").toObject();
    return r;
}

JobStore::JobStore(QString directory):m_directory(std::move(directory)) {QDir().mkpath(m_directory);}
QString JobStore::jobsFile() const {return QDir(m_directory).filePath(QStringLiteral("jobs.json"));}
QString JobStore::eventsFile() const {return QDir(m_directory).filePath(QStringLiteral("events.jsonl"));}

QJsonObject JobStore::readAll() const {
    QFile file(jobsFile());
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
bool JobStore::writeAll(const QJsonObject& data) const {
    QSaveFile file(jobsFile());
    if(!file.open(QIODevice::WriteOnly))return false;
    file.write(QJsonDocument(data).toJson(QJsonDocument::Indented));
    return file.commit();
}
QList<JobRecord> JobStore::jobs() const {
    QMutexLocker lock(&storeLock());
    QList<JobRecord> result;
    for(const auto& value:readAll().value("jobs").toArray())result<<JobRecord::fromJson(value.toObject());
    return result;
}
std::optional<JobRecord> JobStore::job(const QString& jobId) const {
    for(const auto& record:jobs())if(record.jobId==jobId)return record;
    return std::nullopt;
}
std::optional<JobRecord> JobStore::active() const {
    QString id;
    {QMutexLocker lock(&storeLock());id=readAll().value("active").toString();}
    return id.isEmpty()?std::nullopt:job(id);
}
bool JobStore::save(const JobRecord& record,bool makeActive) {
    QMutexLocker lock(&storeLock());
    auto data=readAll();
    QJsonArray jobs{record.toJson()};
    for(const auto& value:data.value("jobs").toArray())
        if(value.toObject().value("job_id").toString()!=record.jobId && jobs.size()<MaxJobs)jobs.append(value);
    data.insert("jobs",jobs);
    if(makeActive)data.insert("active",record.jobId);
    return writeAll(data);
}
void JobStore::clearActive(const QString& jobId) {
    QMutexLocker lock(&storeLock());
    auto data=readAll();
    if(data.value("active").toString()!=jobId)return;
    data.insert("active",QString());
    writeAll(data);
}

QJsonObject JobStore::worker() const {
    QMutexLocker lock(&storeLock());
    return readAll().value("worker").toObject();
}
void JobStore::setWorker(const QString& sessionDir,qint64 pid,const QString& blend) {
    QMutexLocker lock(&storeLock());
    auto data=readAll();
    data.insert("worker",QJsonObject{{"session_dir",sessionDir},{"pid",pid},{"blend",blend}});
    writeAll(data);
}

QList<QJsonObject> JobStore::events() const {
    QList<QJsonObject> result;
    QFile file(eventsFile());
    if(!file.open(QIODevice::ReadOnly))return result;
    while(!file.atEnd()) {
        const auto line=file.readLine().trimmed();
        if(line.isEmpty())continue;
        const auto document=QJsonDocument::fromJson(line);
        if(document.isObject())result<<document.object();
    }
    return result;
}
bool JobStore::hasEvent(const QString& type,const QString& jobId) const {
    for(const auto& event:events())
        if(event.value("event").toString()==type && event.value("job_id").toString()==jobId)return true;
    return false;
}
bool JobStore::emitEvent(const QString& type,const JobRecord& record,const QJsonObject& payload) {
    QMutexLocker lock(&storeLock());
    if(type.isEmpty() || hasEvent(type,record.jobId))return false;
    QJsonObject event{{"event",type},{"job_id",record.jobId},{"emitted_at",nowUnix()},{"payload",payload}};
    QFile file(eventsFile());
    if(!file.open(QIODevice::WriteOnly|QIODevice::Append))return false;
    file.write(QJsonDocument(event).toJson(QJsonDocument::Compact)+'\n');
    return file.flush();
}

QString eventTypeFor(JobState state) {
    switch(state) {
    case JobState::Completed:return QStringLiteral("pipeline.completed");
    case JobState::Failed:return QStringLiteral("pipeline.failed");
    case JobState::Interrupted:return QStringLiteral("pipeline.interrupted");
    case JobState::Dispatched:return QStringLiteral("pipeline.attention");
    default:return {};
    }
}
QJsonObject completionPayload(const JobRecord& record) {
    const auto& s=record.lastStatus;
    const auto phase1=s.value("phase1").toObject();
    const auto phase2=s.value("phase2").toObject();
    QJsonObject payload{{"blend",s.value("blend").toString(record.blendPath)},{"source_dir",record.sourceDir},
                        {"asset_name",s.value("asset_name").toString(record.assetName)},{"state",toString(record.state)},
                        {"phase1_report",s.value("phase1_report").toString()},{"phase2_report",s.value("phase2_report").toString()},
                        {"phase1_successful",phase1.value("summary").toObject().value("successful_files").toInt()},
                        {"phase2_successful",phase2.value("summary").toObject().value("successful_files").toInt()},
                        {"assets",s.value("assets").toArray().size()},
                        {"options",s.value("options").toObject(record.options)},
                        {"output_directories",s.value("output_directories").toArray()}};
    if(record.state==JobState::Completed)payload.insert("verification",QStringLiteral("pending"));
    if(!record.error.isEmpty())payload.insert("error",record.error);
    return payload;
}
}
