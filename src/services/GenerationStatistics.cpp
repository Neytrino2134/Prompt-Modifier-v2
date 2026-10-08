#include "GenerationStatistics.h"
#include "NotificationEvents.h"
#include <QStandardPaths>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
namespace Services {
GenerationStatistics& GenerationStatistics::instance(){static GenerationStatistics store(GenerationQueue::instance(),QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/generation-statistics.json");return store;}
bool GenerationStatistics::is3D(const GenerationTask& t){return t.kind.contains("3d",Qt::CaseInsensitive)||t.model.contains("tripo",Qt::CaseInsensitive)||t.provider.contains("tripo",Qt::CaseInsensitive);}
GenerationStatistics::GenerationStatistics(GenerationQueue& queue,const QString& path,QObject* parent):QObject(parent),m_queue(queue),m_path(path){
    QFile file(path);if(file.exists()){
        if(!file.open(QIODevice::ReadOnly))m_valid=false;
        else {QJsonParseError error;auto doc=QJsonDocument::fromJson(file.readAll(),&error);m_valid=error.error==QJsonParseError::NoError && doc.isObject();if(m_valid){m_records=doc.object()["records"].toArray();for(const auto& v:doc.object()["seen"].toArray())m_seen.insert(v.toString());}}
    }
    connect(&queue,&GenerationQueue::changed,this,[this]{synchronize();});synchronize();
}
bool GenerationStatistics::persist(){
    if(!m_valid)return false;
    QDir().mkpath(QFileInfo(m_path).absolutePath());QSaveFile file(m_path);QJsonArray seen;for(const auto& id:m_seen)seen.append(id);
    const auto data=QJsonDocument(QJsonObject{{"version",1},{"records",m_records},{"seen",seen}}).toJson();
    if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit()){Notifications::post("Cannot save generation statistics","error");return false;}return true;
}
void GenerationStatistics::synchronize(bool includeSeen){
    if(!m_valid)return;
    const auto previousRecords=m_records;const auto previousSeen=m_seen;
    QSet<QString> ids;for(const auto& r:m_records)ids.insert(r.toObject()["id"].toString());bool updated=false;
    for(const auto& task:m_queue.history()) {
        if(ids.contains(task.id)||(!includeSeen&&m_seen.contains(task.id)))continue;
        const bool three=is3D(task);const int units=three?1:qMax(1,int(task.outputs.size()));
        m_records.append(QJsonObject{{"id",task.id},{"timestamp",task.finished.toString(Qt::ISODateWithMs)},{"model",task.model},{"provider",task.provider},{"prompt",task.prompt},{"category",three?"3D Models":"Images"},{"mode",task.kind.contains("batch",Qt::CaseInsensitive)||task.owner.contains("batch",Qt::CaseInsensitive)?"Batch API":"Normal"},{"aspectRatio",task.requestSnapshot["aspectRatio"].toString("Unknown")},{"resolution",task.requestSnapshot["resolution"].toString("Unknown")},{"units",units},{"seconds",qMax(0.,task.started.msecsTo(task.finished)/1000.)},{"recipe",task.requestSnapshot}});
        m_seen.insert(task.id);ids.insert(task.id);updated=true;
    }
    if(updated){if(persist())emit changed();else{m_records=previousRecords;m_seen=previousSeen;}}
}
void GenerationStatistics::clear(){auto previous=m_records;m_records={};if(persist())emit changed();else m_records=previous;}
}
