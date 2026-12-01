#include "NotificationEvents.h"
#include "GenerationQueue.h"
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QUuid>
#include <algorithm>

namespace Services {
namespace {
QJsonObject encode(const GenerationTask& t) {
    return {{"id",t.id},{"node",t.node},{"model",t.model},{"kind",t.kind},{"prompt",t.prompt},
        {"output",t.output},{"outputs",QJsonArray::fromStringList(t.outputs)},{"artifacts",t.artifacts},{"requestSnapshot",t.requestSnapshot},{"error",t.error},{"state",int(t.state)},{"owner",t.owner},{"frame",t.frame},{"generationToken",t.generationToken},{"provider",t.provider},{"resourceGroup",t.resourceGroup},
        {"created",t.created.toString(Qt::ISODateWithMs)}, {"started",t.started.toString(Qt::ISODateWithMs)},
        {"finished",t.finished.toString(Qt::ISODateWithMs)}};
}
GenerationTask decode(const QJsonObject& o) {
    GenerationTask t;
    t.id=o["id"].toString(); t.node=o["node"].toString(); t.model=o["model"].toString();
    t.kind=o["kind"].toString(); t.prompt=o["prompt"].toString(); t.output=o["output"].toString(); t.error=o["error"].toString();
    t.owner=o["owner"].toString();t.frame=o["frame"].toInt();t.generationToken=o["generationToken"].toString();
    for(auto path:o["outputs"].toArray())t.outputs<<path.toString();
    if(t.outputs.isEmpty() && !t.output.isEmpty())t.outputs<<t.output;
    t.artifacts=o["artifacts"].toArray();
    t.requestSnapshot=o["requestSnapshot"].toObject();
    t.provider=o["provider"].toString("gemini");t.resourceGroup=o["resourceGroup"].toString();
    const int s=o["state"].toInt(int(TaskState::Interrupted));
    t.state=s>=0 && s<=int(TaskState::Cancelling) ? TaskState(s) : TaskState::Interrupted;
    t.created=QDateTime::fromString(o["created"].toString(),Qt::ISODateWithMs);
    t.started=QDateTime::fromString(o["started"].toString(),Qt::ISODateWithMs);
    t.finished=QDateTime::fromString(o["finished"].toString(),Qt::ISODateWithMs);
    return t;
}
}
GenerationQueue& GenerationQueue::instance() {
    static GenerationQueue q(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/generation-journal.json");
    return q;
}
GenerationQueue::GenerationQueue(const QString& path, QObject* parent):QObject(parent),m_path(path) { load(); }
bool GenerationQueue::terminal(TaskState s) { return s!=TaskState::Queued && s!=TaskState::Running && s!=TaskState::Cancelling; }
QString GenerationQueue::stateName(TaskState s) {
    switch(s) {
    case TaskState::Queued:return "Queued"; case TaskState::Running:return "Running";
    case TaskState::Completed:return "Completed"; case TaskState::Failed:return "Failed";
    case TaskState::Cancelled:return "Cancelled"; case TaskState::Interrupted:return "Interrupted";
    case TaskState::Cancelling:return "Cancelling";
    }
    return "Unknown";
}
GenerationTask* GenerationQueue::find(const QString& id) {
    for(auto& t:m_tasks) if(t.id==id) return &t;
    return nullptr;
}
QString GenerationQueue::enqueue(GenerationTask t, Work work, Done consumer,bool awaitCancellation) {
    t.id=QUuid::createUuid().toString(QUuid::WithoutBraces); t.state=TaskState::Queued;
    t.created=QDateTime::currentDateTimeUtc(); t.started={}; t.finished={}; t.output.clear(); t.error.clear();
    const auto id=t.id;
    m_tasks.push_back(std::move(t)); m_pending.insert(id,{std::move(work),std::move(consumer),{},awaitCancellation});
    Notifications::post("Отправлено на генерацию: " + m_tasks.last().node, "info");
    persist(); emit changed(); pump(); return id;
}
void GenerationQueue::recordCompleted(QVector<GenerationTask> tasks) {
    if (tasks.isEmpty()) return;
    const auto now = QDateTime::currentDateTimeUtc();
    for (auto& task : tasks) {
        task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        task.state = TaskState::Completed;
        task.created = task.started = task.finished = now;
        if (!task.output.isEmpty()) {
            if (task.outputs.isEmpty()) task.outputs << task.output;
            m_history.push_back(task);
        }
        m_tasks.push_back(std::move(task));
    }
    if (m_history.size() > 2000) m_history.remove(0, m_history.size() - 2000);
    persist();
    emit changed();
}
void GenerationQueue::setConcurrency(int n) { m_limit=std::clamp(n,1,8); persist(); emit changed(); pump(); }
void GenerationQueue::setResourceConcurrency(const QString& group,int limit) {
    if(group.isEmpty())return;
    m_resourceLimits[group]=std::clamp(limit,1,8);persist();emit changed();pump();
}
void GenerationQueue::pump() {
    if(m_scheduled) return;
    m_scheduled=true;
    QTimer::singleShot(0,this,[this] {
        m_scheduled=false;
        int running=0;
        QHash<QString,int> resources;
        for(const auto& t:m_tasks) if(t.state==TaskState::Running || t.state==TaskState::Cancelling) {++running;if(!t.resourceGroup.isEmpty())++resources[t.resourceGroup];}
        QStringList start;
        for(auto& t:m_tasks) {
            if(running>=m_limit) break;
            if(t.state!=TaskState::Queued || !m_pending.contains(t.id)) continue;
            if(!t.resourceGroup.isEmpty() && resources.value(t.resourceGroup)>=m_resourceLimits.value(t.resourceGroup,1))continue;
            t.state=TaskState::Running; t.started=QDateTime::currentDateTimeUtc(); start<<t.id; ++running;
            if(!t.resourceGroup.isEmpty())++resources[t.resourceGroup];
        }
        if(!start.isEmpty()) { persist(); emit changed(); }
        for(const auto& id:start) {
            auto* task=find(id);
            if(!task || task->state!=TaskState::Running || !m_pending.contains(id)) continue;
            // Copy before invoking: synchronous completion may erase Pending or enqueue more work.
            auto work=m_pending.value(id).work;
            m_pending[id].startedWork=true;
            auto cancelWork=work([this,id](bool ok,const QString& out,const QString& err) { complete(id,ok,out,err); });
            task=find(id);
            if(task && (task->state==TaskState::Running || task->state==TaskState::Cancelling) && m_pending.contains(id)) {
                m_pending[id].cancel=std::move(cancelWork);
                if(task->state==TaskState::Cancelling){const auto cancel=m_pending.value(id).cancel;if(cancel)cancel();}
            }
        }
    });
}
void GenerationQueue::setResultDetails(const QString& id,const QStringList& outputs,const QJsonArray& artifacts) {
    auto* task=find(id);if(task && !terminal(task->state)){task->outputs=outputs;task->artifacts=artifacts;}
}
void GenerationQueue::complete(const QString& id,bool ok,const QString& output,const QString& error) {
    auto* t=find(id);
    if(!t || (t->state!=TaskState::Running && t->state!=TaskState::Cancelling)) return;
    t->state=ok?TaskState::Completed:(error=="Cancelled"?TaskState::Cancelled:TaskState::Failed); t->output=output; t->error=error; t->finished=QDateTime::currentDateTimeUtc();
    if(ok && t->outputs.isEmpty() && !output.isEmpty())t->outputs<<output;
    if(ok && !output.isEmpty()) { m_history.push_back(*t); while(m_history.size()>2000) m_history.removeFirst(); }
    Notifications::post(ok ? "Генерация завершена: " + t->node
        : error=="Cancelled" ? "Генерация отменена: " + t->node : "Ошибка генерации: " + error,
        ok ? "success" : error=="Cancelled" ? "info" : "error",{},true);
    auto consumer=m_pending.take(id).consumer;
    persist(); emit changed(); pump();
    if(consumer) consumer(ok,output,error);
}
bool GenerationQueue::cancel(const QString& id) {
    auto* t=find(id);
    if(!t || terminal(t->state)) return false;
    if(t->state==TaskState::Cancelling)return false;
    if(t->state==TaskState::Running && m_pending.value(id).awaitCancellation && m_pending.value(id).startedWork) {
        t->state=TaskState::Cancelling;t->error="Waiting for remote cancellation confirmation.";
        const auto cancelWork=m_pending.value(id).cancel;persist();emit changed();if(cancelWork)cancelWork();return true;
    }
    t->state=TaskState::Cancelled; t->finished=QDateTime::currentDateTimeUtc(); t->error="Cancelled";
    auto pending=m_pending.take(id);
    persist(); emit changed();
    if(pending.cancel) pending.cancel();
    if(pending.consumer) pending.consumer(false,{},"Cancelled");
    pump(); return true;
}
void GenerationQueue::clearFinished() {
    m_tasks.erase(std::remove_if(m_tasks.begin(),m_tasks.end(),[](const auto& t){return terminal(t.state);}),m_tasks.end());
    persist(); emit changed();
}
void GenerationQueue::clearHistory() { m_history.clear(); persist(); emit changed(); }
bool GenerationQueue::removeHistory(const QString& id) {
    const auto count=m_history.size();
    m_history.erase(std::remove_if(m_history.begin(),m_history.end(),[&](const auto& t){return t.id==id;}),m_history.end());
    if(m_history.size()==count)return false;
    persist();emit changed();return true;
}
void GenerationQueue::persist() {
    if(m_path.isEmpty()) return;
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QJsonArray tasks,history;
    for(const auto& t:m_tasks) tasks.append(encode(t));
    for(const auto& t:m_history) history.append(encode(t));
    QJsonObject resources;for(auto i=m_resourceLimits.begin();i!=m_resourceLimits.end();++i)resources[i.key()]=i.value();
    const QByteArray data=QJsonDocument(QJsonObject{{"version",1},{"concurrency",m_limit},{"resourceLimits",resources},{"tasks",tasks},{"history",history}}).toJson(QJsonDocument::Compact);
    QSaveFile f(m_path);
    if(!f.open(QIODevice::WriteOnly) || f.write(data)!=data.size() || !f.commit()) emit storageError("Cannot save generation journal: "+f.errorString());
}
void GenerationQueue::load() {
    QFile f(m_path); if(!f.open(QIODevice::ReadOnly)) return;
    const auto doc=QJsonDocument::fromJson(f.readAll()); if(!doc.isObject() || doc.object()["version"].toInt()!=1) return;
    const auto o=doc.object(); m_limit=std::clamp(o["concurrency"].toInt(2),1,8);
    const auto resources=o["resourceLimits"].toObject();for(auto i=resources.begin();i!=resources.end();++i)m_resourceLimits[i.key()]=std::clamp(i.value().toInt(1),1,8);
    for(const auto& v:o["tasks"].toArray()) {
        auto t=decode(v.toObject()); if(t.id.isEmpty()) continue;
        if(!terminal(t.state)) { t.state=TaskState::Interrupted; t.error="Application restarted; request was not automatically repeated."; t.finished=QDateTime::currentDateTimeUtc(); }
        m_tasks.push_back(std::move(t));
    }
    for(const auto& v:o["history"].toArray()) { auto t=decode(v.toObject()); if(!t.id.isEmpty()) m_history.push_back(std::move(t)); }
    persist();
}
}
