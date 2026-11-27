#include "RemoteService.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include "modules/Queue/TaskQueue.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QUuid>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif

namespace MeshFlow::Remote {
namespace {
constexpr int kOutboxLimit=100;
constexpr int kMaxAttempts=8;
constexpr qint64 kExpirySeconds=24*3600; // an old "task finished" helps nobody
#ifdef Q_OS_WIN
constexpr wchar_t kTarget[]=L"MeshFlowRemote/TelegramBot";
#endif
QString duration(qint64 ms) {return Projects::durationText(ms/1000.0);}
QString shortTime(const QDateTime& time) {return time.toString(QStringLiteral("dd.MM HH:mm"));}
}

QJsonObject Settings::toJson() const {
    return {{"enabled",enabled},{"user_id",QString::number(userId)},{"chat_id",QString::number(chatId)},{"notify_success",notifySuccess},
            {"notify_failure",notifyFailure},{"notify_queue",notifyQueue},{"details",details}};
}
Settings Settings::fromJson(const QJsonObject& json) {
    Settings s;
    s.enabled=json.value("enabled").toBool();
    s.userId=json.value("user_id").toString().toLongLong();
    s.chatId=json.value("chat_id").toString().toLongLong();
    s.notifySuccess=json.value("notify_success").toBool(true);
    s.notifyFailure=json.value("notify_failure").toBool(true);
    s.notifyQueue=json.value("notify_queue").toBool(true);
    s.details=json.value("details").toBool(false);
    return s;
}

TokenStore TokenStore::windows() {
    TokenStore store;
#ifdef Q_OS_WIN
    store.load=[]{
        PCREDENTIALW credential=nullptr;
        if(!CredReadW(kTarget,CRED_TYPE_GENERIC,0,&credential))return QString();
        const auto token=QString::fromUtf8(reinterpret_cast<const char*>(credential->CredentialBlob),int(credential->CredentialBlobSize));
        SecureZeroMemory(credential->CredentialBlob,credential->CredentialBlobSize);
        CredFree(credential);
        return token;
    };
    store.save=[](const QString& token){
        auto bytes=token.toUtf8();
        CREDENTIALW credential{};
        credential.Type=CRED_TYPE_GENERIC;
        credential.TargetName=const_cast<wchar_t*>(kTarget);
        credential.CredentialBlobSize=DWORD(bytes.size());
        credential.CredentialBlob=reinterpret_cast<LPBYTE>(bytes.data());
        credential.Persist=CRED_PERSIST_LOCAL_MACHINE;
        const bool ok=CredWriteW(&credential,0);
        SecureZeroMemory(bytes.data(),size_t(bytes.size()));
        return ok;
    };
    store.remove=[]{return CredDeleteW(kTarget,CRED_TYPE_GENERIC,0) || GetLastError()==ERROR_NOT_FOUND;};
#endif
    return store;
}

RemoteService::RemoteService(ActivityTracker& tracker,Queue::TaskQueue* queue,QString directory,TokenStore tokens,QObject* parent,QUrl testEndpoint)
    :QObject(parent),m_tracker(tracker),m_queue(queue),m_directory(std::move(directory)),m_tokens(std::move(tokens)),m_bot(nullptr,std::move(testEndpoint)) {
    load();
    m_hasToken=m_tokens.load && !m_tokens.load().isEmpty();
    m_bot.setHandler([this](const QString& command){return answer(command);});
    connect(&m_bot,&TelegramBot::stateChanged,this,[this]{
        // The journal keeps changes of the connection, not every poll.
        if(m_bot.statusText()!=m_lastState) {m_lastState=m_bot.statusText();record("state",m_lastState);}
        if(m_bot.state()==TelegramBot::State::Stopped || m_bot.state()==TelegramBot::State::Error)
            for(auto& item:m_outbox)item.inFlight=false;
        else flush();
        emit changed();
    });
    connect(&m_bot,&TelegramBot::offsetChanged,this,[this](qint64 offset){m_offset=offset;save();});
    connect(&m_bot,&TelegramBot::received,this,[this](const QString& command){++m_commands;record("command",command);save();emit changed();});
    connect(&m_bot,&TelegramBot::rejected,this,[this]{++m_rejected;record("rejected",QStringLiteral("Message from an unauthorized user or chat"));save();emit changed();});
    connect(&m_bot,&TelegramBot::connectionChecked,this,&RemoteService::connectionChecked);
    connect(&m_bot,&TelegramBot::sent,this,[this](const QString& text,const QString& id,TelegramBot::Delivery result,int retryAfter,int http){
        const bool delivered=result==TelegramBot::Delivery::Delivered;
        int index=-1;
        for(int i=0;i<m_outbox.size();++i)if(m_outbox.at(i).id==id)index=i;
        if(index>=0 && result==TelegramBot::Delivery::Retry && m_outbox.at(index).attempts<kMaxAttempts) {
            auto& item=m_outbox[index];
            item.inFlight=false;
            item.notBefore=QDateTime::currentDateTime().addSecs(qMax(retryAfter,qMin(600,5<<item.attempts)));
        } else {
            if(index>=0)m_outbox.removeAt(index);
            if(delivered)++m_delivered;
            else ++m_failed;
            record(id.isEmpty()?"reply":"notification",text,
                   delivered?QStringLiteral("delivered"):QStringLiteral("not delivered (HTTP %1)").arg(http));
        }
        save();
        emit changed();
    });
    connect(&m_tracker,&ActivityTracker::taskFinished,this,[this](const ActivityEntry& entry){
        if(!m_settings.enabled)return;
        const bool queue=entry.module==QLatin1String("task_queue");
        const bool ok=entry.state==ActivityState::Done;
        if(queue?!m_settings.notifyQueue:ok?!m_settings.notifySuccess:!m_settings.notifyFailure)return;
        notify(notificationText(entry,m_pack,m_settings.details));
    });
    m_flush.setInterval(5000);
    connect(&m_flush,&QTimer::timeout,this,&RemoteService::flush);
    m_flush.start();
}
RemoteService::~RemoteService() {m_bot.disconnect(this);m_bot.stop();}

BotConfig RemoteService::config(const QString& typedToken) const {
    return {typedToken.isEmpty() && m_tokens.load?m_tokens.load():typedToken,m_settings.userId,m_settings.chatId};
}

bool RemoteService::apply(const Settings& settings,const QString& newToken,QString* error) {
    if(!newToken.isEmpty()) {
        BotConfig check{newToken,1,1};
        if(!check.validationError().isEmpty()) {*error=check.validationError();return false;}
        if(!m_tokens.save || !m_tokens.save(newToken)) {*error=QStringLiteral("The token could not be stored in the Windows Credential Manager.");return false;}
        m_hasToken=true;
    }
    const bool identityChanged=!newToken.isEmpty() || settings.userId!=m_settings.userId || settings.chatId!=m_settings.chatId;
    m_settings=settings;
    if(!settings.enabled)m_outbox.clear();
    save();
    if(m_bot.isRunning() && (identityChanged || !settings.enabled))m_bot.stop();
    emit changed();
    return true;
}
void RemoteService::forgetToken() {
    m_bot.stop();
    if(m_tokens.remove)m_tokens.remove();
    m_hasToken=false;
    m_settings.enabled=false;
    m_outbox.clear();
    save();
    emit changed();
}

bool RemoteService::importPrototype(QString* message) {
    // The prototype kept its settings in HKCU\Software\MeshFlow\MeshFlowRemote\telegram.
    QSettings old(QStringLiteral("MeshFlow"),QStringLiteral("MeshFlowRemote"));
    old.beginGroup(QStringLiteral("telegram"));
    const qint64 user=old.value("userId").toLongLong(),chat=old.value("chatId").toLongLong();
    if(user<=0 || chat==0) {*message=QStringLiteral("No settings of the MeshFlow Remote prototype were found.");return false;}
    m_settings.userId=user;
    m_settings.chatId=chat;
    // Continue after the last message the prototype handled.
    old.beginGroup(QStringLiteral("offset"));
    for(const auto& key:old.childKeys())m_offset=qMax(m_offset,old.value(key).toLongLong());
    m_hasToken=m_tokens.load && !m_tokens.load().isEmpty();
    save();
    *message=m_hasToken?QStringLiteral("User ID, Chat ID and the stored token are ready."):QStringLiteral("IDs imported; enter the bot token.");
    emit changed();
    return true;
}

bool RemoteService::start(QString* error) {
    const auto current=config();
    if(const auto problem=current.validationError();!problem.isEmpty()) {if(error)*error=problem;return false;}
    m_settings.enabled=true;
    save();
    const bool ok=m_bot.start(current,m_offset);
    emit changed();
    return ok;
}
void RemoteService::stop() {
    m_settings.enabled=false;
    m_outbox.clear();
    save();
    m_bot.stop();
    emit changed();
}
void RemoteService::startIfEnabled() {
    if(!m_settings.enabled)return;
    const auto current=config();
    if(current.validationError().isEmpty())m_bot.start(current,m_offset);
}
void RemoteService::testConnection(const QString& typedToken) {m_bot.testConnection(config(typedToken));}
bool RemoteService::sendTest(QString* error) {
    if(!m_bot.isRunning()) {if(error)*error=QStringLiteral("Start the bot first.");return false;}
    notify(QStringLiteral("✅ MeshFlow: test notification\nNothing was run."));
    return true;
}

void RemoteService::notify(const QString& text) {
    if(!m_settings.enabled)return;
    while(m_outbox.size()>=kOutboxLimit) {m_outbox.removeFirst();++m_failed;}
    m_outbox<<Pending{QUuid::createUuid().toString(QUuid::WithoutBraces),text,QDateTime::currentDateTime(),0,{},false};
    save();
    flush();
    emit changed();
}

// One notification at a time, oldest first.
void RemoteService::flush() {
    const auto now=QDateTime::currentDateTime();
    for(int i=int(m_outbox.size())-1;i>=0;--i)
        if(!m_outbox.at(i).inFlight && m_outbox.at(i).created.secsTo(now)>kExpirySeconds) {
            record("notification",m_outbox.at(i).text,QStringLiteral("expired"));
            m_outbox.removeAt(i);
            ++m_failed;
            save();
        }
    if(m_bot.state()!=TelegramBot::State::Online)return;
    for(const auto& item:std::as_const(m_outbox))if(item.inFlight)return;
    for(auto& item:m_outbox) {
        if(item.notBefore.isValid() && item.notBefore>now)continue;
        item.inFlight=true;
        ++item.attempts;
        save(); // an interrupted send must not be repeated after a restart
        if(!m_bot.send(item.text,item.id)) {item.inFlight=false;--item.attempts;}
        return;
    }
}

void RemoteService::setCurrentPack(const QString& root) {m_pack=root.isEmpty()?QString():QFileInfo(root).fileName();}

QString RemoteService::withoutPaths(const QString& text) {
    // Windows and UNC paths, quoted or not, up to the next quote or line end.
    static const QRegularExpression paths(QStringLiteral(R"((?:[A-Za-z]:[\\/]|\\\\)[^"'<>|\r\n]*)"));
    QString clean=text;
    clean.replace(paths,QStringLiteral("<path>"));
    return clean;
}
QString RemoteService::notificationText(const ActivityEntry& entry,const QString& pack,bool details) {
    const bool ok=entry.state==ActivityState::Done;
    QStringList lines{QStringLiteral("%1 MeshFlow: %2").arg(ok?QStringLiteral("✅"):QStringLiteral("❌"),
                                                             ok?QStringLiteral("task completed"):QStringLiteral("task failed")),
                      entry.title};
    if(details && !pack.isEmpty() && entry.module!=QLatin1String("task_queue"))lines<<QStringLiteral("Pack: %1").arg(pack);
    if(entry.durationMs>0)lines<<QStringLiteral("Duration: %1").arg(duration(entry.durationMs));
    lines<<QStringLiteral("Started by: %1").arg(entry.agent?QStringLiteral("agent"):QStringLiteral("MeshFlow"));
    // The queue's summary is only counts; other detail lines need the owner's consent.
    if(!entry.detail.isEmpty() && (details || entry.module==QLatin1String("task_queue")))lines<<withoutPaths(entry.detail).left(300);
    return lines.join('\n');
}

QString RemoteService::answer(const QString& command) const {
    const QString c=command.toLower();
    if(c=="/start" || c=="/help" || c=="help")
        return QStringLiteral("MeshFlow Pipeline Manager\n\n/status — running tasks\n/queue — task queue\n/packs — asset packs\n"
                              "/stats — production statistics\n/ping — is MeshFlow alive\n\nRead only: nothing can be started or changed from here yet.");
    if(c=="/ping")return QStringLiteral("Pong — MeshFlow is online.");
    if(c=="/status" || c=="status") {
        const auto running=m_tracker.running();
        QStringList lines{QStringLiteral("MeshFlow: %1").arg(running.isEmpty()?QStringLiteral("ready"):QStringLiteral("working (%1)").arg(running.size()))};
        for(const auto& task:running) {
            lines<<QStringLiteral("▶ %1 · %2%3").arg(task.title,duration(task.durationMs),
                                                     task.progress>=0?QStringLiteral(" · %1 %").arg(int(task.progress*100)):QString());
            if(m_settings.details && !task.detail.isEmpty())lines<<QStringLiteral("   ")+withoutPaths(task.detail).left(120);
        }
        if(m_tracker.queuedCount())lines<<QStringLiteral("Waiting: %1").arg(m_tracker.queuedCount());
        if(m_queue)lines<<QStringLiteral("Task queue: %1, %2 pack(s)").arg(m_queue->isRunning()?QStringLiteral("running"):QStringLiteral("stopped")).arg(m_queue->items().size());
        const auto recent=m_tracker.recentDone();
        if(!recent.isEmpty()) {
            lines<<QString()<<QStringLiteral("Last completed:");
            for(const auto& task:recent.mid(0,3))lines<<QStringLiteral("✓ %1 · %2").arg(task.title,shortTime(task.finishedAt));
        }
        return lines.join('\n');
    }
    if(c=="/queue" || c=="queue") {
        if(!m_queue || m_queue->items().isEmpty())return QStringLiteral("The task queue is empty.");
        QStringList lines{QStringLiteral("Task queue: %1").arg(m_queue->isRunning()?QStringLiteral("running"):QStringLiteral("stopped"))};
        int shown=0;
        for(const auto& item:m_queue->items()) {
            if(++shown>20) {lines<<QStringLiteral("…");break;}
            const auto* step=item.current();
            lines<<QStringLiteral("%1. %2 — %3").arg(shown).arg(QFileInfo(item.packRoot).fileName(),
                step?QStringLiteral("%1: %2").arg(Projects::stageTitle(step->stage),Queue::statusName(step->status)):QStringLiteral("finished"));
        }
        return lines.join('\n');
    }
    if(c=="/packs" || c=="packs") {
        const auto packs=Projects::ProjectStore().packs();
        if(packs.isEmpty())return QStringLiteral("No packs scanned yet. Open Project Status in MeshFlow.");
        QStringList lines{QStringLiteral("Asset packs:")};
        for(const auto& value:packs) {
            const auto pack=value.toObject();
            if(pack.value("missing").toBool())continue;
            lines<<QStringLiteral("• %1 — %2, %3 assets").arg(pack.value("pack").toString(),
                Projects::publicationTitle(pack.value("publication").toObject().value("status").toString())).arg(pack.value("assets").toInt());
            if(lines.size()>40) {lines<<QStringLiteral("…");break;}
        }
        return lines.join('\n');
    }
    if(c=="/stats" || c=="statistics") {
        const auto stats=Projects::statistics(Projects::ProjectStore().packs());
        QStringList lines{QStringLiteral("Production statistics"),QStringLiteral("Packs: %1").arg(stats.value("packs").toInt()),
                          QStringLiteral("Unique assets: %1").arg(stats.value("assets").toInt()),
                          QStringLiteral("Measured machine time: %1").arg(Projects::durationText(stats.value("machine_seconds").toDouble()))};
        for(const auto& value:stats.value("publication").toArray()) {
            const auto s=value.toObject();
            if(s.value("packs").toInt())lines<<QStringLiteral("%1: %2 pack(s), %3 assets").arg(s.value("title").toString()).arg(s.value("packs").toInt()).arg(s.value("assets").toInt());
        }
        return lines.join('\n');
    }
    return QStringLiteral("Unknown command. Send /help. Control commands are not available yet.");
}

void RemoteService::record(const QString& kind,const QString& text,const QString& status) {
    m_journal<<Activity{QDateTime::currentDateTime(),kind,text,status};
    while(m_journal.size()>kJournalLimit)m_journal.removeFirst();
}
void RemoteService::clearJournal() {
    m_journal.clear();
    m_delivered=m_failed=m_commands=m_rejected=0;
    save();
    emit changed();
}

void RemoteService::load() {
    if(m_directory.isEmpty())return;
    QFile file(QDir(m_directory).filePath(QStringLiteral("telegram.json")));
    if(!file.open(QIODevice::ReadOnly))return;
    const auto data=QJsonDocument::fromJson(file.readAll()).object();
    m_settings=Settings::fromJson(data.value("settings").toObject());
    m_offset=data.value("offset").toString().toLongLong();
    const auto counts=data.value("counts").toObject();
    m_delivered=counts.value("delivered").toInt();
    m_failed=counts.value("failed").toInt();
    m_commands=counts.value("commands").toInt();
    m_rejected=counts.value("rejected").toInt();
    for(const auto& value:data.value("journal").toArray()) {
        const auto o=value.toObject();
        m_journal<<Activity{QDateTime::fromString(o.value("at").toString(),Qt::ISODate),o.value("kind").toString(),o.value("text").toString(),o.value("status").toString()};
    }
    for(const auto& value:data.value("outbox").toArray()) {
        const auto o=value.toObject();
        // A message that was being sent when MeshFlow closed may have arrived: not repeated.
        if(o.value("in_flight").toBool()) {record("notification",o.value("text").toString(),QStringLiteral("unknown: MeshFlow closed while sending"));continue;}
        m_outbox<<Pending{o.value("id").toString(),o.value("text").toString(),QDateTime::fromString(o.value("created").toString(),Qt::ISODate),
                          o.value("attempts").toInt(),{},false};
    }
}
void RemoteService::save() const {
    if(m_directory.isEmpty())return;
    QJsonArray journal,outbox;
    for(const auto& a:m_journal)journal.append(QJsonObject{{"at",a.at.toString(Qt::ISODate)},{"kind",a.kind},{"text",a.text},{"status",a.status}});
    for(const auto& p:m_outbox)outbox.append(QJsonObject{{"id",p.id},{"text",p.text},{"created",p.created.toString(Qt::ISODate)},{"attempts",p.attempts},{"in_flight",p.inFlight}});
    const QJsonObject data{{"schema",1},{"settings",m_settings.toJson()},{"offset",QString::number(m_offset)},
                           {"counts",QJsonObject{{"delivered",m_delivered},{"failed",m_failed},{"commands",m_commands},{"rejected",m_rejected}}},
                           {"journal",journal},{"outbox",outbox}};
    QDir().mkpath(m_directory);
    QSaveFile file(QDir(m_directory).filePath(QStringLiteral("telegram.json")));
    if(!file.open(QIODevice::WriteOnly))return;
    file.write(QJsonDocument(data).toJson(QJsonDocument::Indented));
    file.commit();
}
}
