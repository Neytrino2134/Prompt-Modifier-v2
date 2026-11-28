#include "ActivityTracker.h"
#include "ToolDispatcher.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace MeshFlow {
ActivityTracker::ActivityTracker(ToolDispatcher& dispatcher,QString historyFile,QObject* parent)
    :QObject(parent),m_dispatcher(dispatcher),m_historyFile(std::move(historyFile)) {
    load();
    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,&ActivityTracker::track);
}

bool ActivityTracker::notable(const ToolDescriptor& descriptor,qint64 durationMs) {
    // pipeline_start only hands the job to Blender; its real end is reported by the external job.
    if(descriptor.id==QLatin1String("blender.pipeline_start"))return false;
    // Queue commands only steer it; its stages and its end are reported themselves.
    if(descriptor.id.startsWith(QLatin1String("queue.")))return false;
    return descriptor.writesFiles || descriptor.requiresConfirmation || durationMs>=kLongTaskMs;
}

QList<ActivityEntry> ActivityTracker::running() const {
    QList<ActivityEntry> list;
    for(const auto& live:m_live) {
        if(live.entry.state!=ActivityState::Running)continue;
        auto entry=live.entry;
        entry.durationMs=live.offsetMs+(entry.timer.isValid()?entry.timer.elapsed():0);
        list<<entry;
    }
    return list;
}
int ActivityTracker::queuedCount() const {
    int count=0;
    for(const auto& live:m_live)count+=live.entry.state==ActivityState::Queued?1:0;
    return count;
}

ActivityTracker::Live* ActivityTracker::find(const ToolCall* call) {
    for(auto& live:m_live)if(live.call==call)return &live;
    return nullptr;
}
ActivityTracker::Live* ActivityTracker::find(const QString& key) {
    for(auto& live:m_live)if(live.entry.key==key)return &live;
    return nullptr;
}

void ActivityTracker::track(ToolCall* call) {
    Live live;
    live.call=call;
    live.entry.key=QStringLiteral("call:%1").arg(m_nextKey++);
    live.entry.toolId=call->toolId();
    live.entry.agent=call->caller()==Caller::Agent;
    const auto descriptor=m_dispatcher.registry().descriptor(call->toolId());
    live.entry.title=descriptor && !descriptor->title.isEmpty()?descriptor->title:call->toolId();
    live.entry.module=descriptor?descriptor->module:QString();
    m_live<<live;

    connect(call,&ToolCall::started,this,[this,call]{
        if(auto* item=find(call)) {item->entry.state=ActivityState::Running;item->entry.timer.start();emit changed();}
    });
    connect(call,&ToolCall::progress,this,[this,call](const ToolProgress& p){
        auto* item=find(call);
        if(!item)return;
        item->entry.progress=qBound(0.0,p.overall,1.0);
        if(!p.current.trimmed().isEmpty())item->entry.detail=p.current.trimmed();
        emit changed();
    });
    connect(call,&ToolCall::logMessage,this,[this,call](LogLevel,const QString& message){
        if(auto* item=find(call)) {item->entry.detail=message.section('\n',0,0).left(240);emit changed();}
    });
    connect(call,&ToolCall::finished,this,[this,call](const ToolResult& result){
        auto* item=find(call);
        if(!item)return;
        auto entry=item->entry;
        // A refused call finishes without ever starting: there was no task.
        const bool started=entry.state==ActivityState::Running;
        const auto descriptor=m_dispatcher.registry().descriptor(entry.toolId);
        entry.durationMs=entry.timer.isValid()?entry.timer.elapsed():0;
        entry.state=result.ok?ActivityState::Done:ActivityState::Failed;
        if(!result.ok)entry.detail=result.error.section('\n',0,0).left(240);
        else {
            const auto warnings=result.data.value(QStringLiteral("warnings")).toArray();
            entry.warnings=int(warnings.size());
            if(entry.warnings)entry.detail=warnings.first().toString().section('\n',0,0).left(240);
        }
        m_live.removeIf([call](const Live& other){return other.call==call;});
        if(started && !result.cancelled && descriptor && notable(*descriptor,entry.durationMs))report(entry);
        emit changed();
    });
    emit changed();
}

void ActivityTracker::setExternal(const QString& key,const QString& title,const QString& module,const QString& detail,double progress,qint64 elapsedMs) {
    auto* item=find(key);
    if(!item) {
        Live live;
        live.entry.key=key;
        live.entry.state=ActivityState::Running;
        live.entry.timer.start();
        live.offsetMs=qMax<qint64>(0,elapsedMs);
        m_live<<live;
        item=&m_live.last();
    } else if(item->entry.title==title && item->entry.detail==detail && qFuzzyCompare(item->entry.progress+2,progress+2)) {
        return; // the poll saw nothing new
    }
    item->entry.title=title;
    item->entry.module=module;
    item->entry.detail=detail;
    item->entry.progress=progress<0?-1:qMin(1.0,progress);
    emit changed();
}

void ActivityTracker::finishExternal(const QString& key,bool ok,const QString& detail,qint64 durationMs) {
    auto* item=find(key);
    if(!item || item->call)return;
    auto entry=item->entry;
    entry.state=ok?ActivityState::Done:ActivityState::Failed;
    entry.detail=detail;
    entry.durationMs=durationMs>0?durationMs:item->offsetMs+entry.timer.elapsed();
    m_live.removeIf([&key](const Live& other){return other.entry.key==key;});
    report(entry);
    emit changed();
}

void ActivityTracker::report(const ActivityEntry& finished) {
    auto entry=finished;
    entry.finishedAt=QDateTime::currentDateTime();
    entry.timer.invalidate();
    if(entry.state==ActivityState::Done) {
        m_recent.prepend(entry);
        while(m_recent.size()>kRecentLimit)m_recent.removeLast();
        save();
    }
    emit taskFinished(entry);
}

void ActivityTracker::load() {
    if(m_historyFile.isEmpty())return;
    QFile file(m_historyFile);
    if(!file.open(QIODevice::ReadOnly))return;
    const auto list=QJsonDocument::fromJson(file.readAll()).object().value("recent").toArray();
    for(const auto& value:list) {
        const auto o=value.toObject();
        ActivityEntry entry;
        entry.toolId=o.value("tool").toString();
        entry.title=o.value("title").toString();
        entry.module=o.value("module").toString();
        entry.detail=o.value("detail").toString();
        entry.agent=o.value("agent").toBool();
        entry.state=ActivityState::Done;
        entry.warnings=o.value("warnings").toInt();
        entry.durationMs=qint64(o.value("duration_ms").toDouble());
        entry.finishedAt=QDateTime::fromString(o.value("finished_at").toString(),Qt::ISODate);
        if(entry.title.isEmpty() || !entry.finishedAt.isValid())continue;
        m_recent<<entry;
        if(m_recent.size()>=kRecentLimit)break;
    }
}

void ActivityTracker::save() const {
    if(m_historyFile.isEmpty())return;
    QJsonArray list;
    for(const auto& e:m_recent)
        list.append(QJsonObject{{"tool",e.toolId},{"title",e.title},{"module",e.module},{"detail",e.detail},{"agent",e.agent},{"warnings",e.warnings},
                                {"duration_ms",double(e.durationMs)},{"finished_at",e.finishedAt.toString(Qt::ISODate)}});
    QDir().mkpath(QFileInfo(m_historyFile).absolutePath());
    QSaveFile file(m_historyFile);
    if(!file.open(QIODevice::WriteOnly))return;
    file.write(QJsonDocument(QJsonObject{{"recent",list}}).toJson(QJsonDocument::Indented));
    file.commit();
}
}
