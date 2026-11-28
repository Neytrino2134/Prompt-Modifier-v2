#include "RemoteService.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include "modules/Queue/TaskQueue.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRandomGenerator>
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
constexpr int kConfirmSeconds=60;
QString bar(double progress) {
    const int filled=qBound(0,int(progress*10+0.5),10);
    return QString(filled,QChar(0x2593))+QString(10-filled,QChar(0x2591));
}
#ifdef Q_OS_WIN
constexpr wchar_t kTarget[]=L"MeshFlowRemote/TelegramBot";
#endif
QString duration(qint64 ms) {return Projects::durationText(ms/1000.0);}
QString shortTime(const QDateTime& time) {return time.toString(QStringLiteral("dd.MM HH:mm"));}
}

QJsonObject Settings::toJson() const {
    return {{"enabled",enabled},{"user_id",QString::number(userId)},{"chat_id",QString::number(chatId)},{"notify_success",notifySuccess},
            {"notify_failure",notifyFailure},{"notify_queue",notifyQueue},{"details",details},{"live_progress",liveProgress},
            {"live_interval",liveInterval},{"control",control}};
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
    s.liveProgress=json.value("live_progress").toBool(true);
    s.liveInterval=qBound(10,json.value("live_interval").toInt(20),600);
    s.control=json.value("control").toBool(false);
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
    m_bot.setHandler([this](const QString& command){return respond(command);});
    m_bot.setButtonHandler([this](const QString& data){return press(data);});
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
    m_live.setInterval(1000);
    connect(&m_live,&QTimer::timeout,this,&RemoteService::updateLive);
    m_live.start();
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
    m_settings.liveInterval=qBound(10,settings.liveInterval,600);
    if(!settings.enabled)m_outbox.clear();
    // Buttons already in the chat stop working when control is switched off.
    if(!settings.control || identityChanged)m_confirmations.clear();
    if(!settings.liveProgress)m_bot.endLive(QStringLiteral("Live progress was switched off."));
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

QString RemoteService::liveText() const {
    QStringList lines;
    for(const auto& task:m_tracker.running()) {
        if(task.durationMs<m_liveThresholdMs)continue;
        lines<<QStringLiteral("▶ %1").arg(m_settings.details?task.title:task.title.section(QStringLiteral(" · "),0,0));
        lines<<(task.progress>=0?QStringLiteral("%1 %2 % · %3").arg(bar(task.progress)).arg(int(task.progress*100)).arg(duration(task.durationMs))
                                :QStringLiteral("working · %1").arg(duration(task.durationMs)));
        // Unreal's "Step 2/9 · … · 10/20 meshes" holds counts only, so it needs no consent.
        const bool counts=task.module==QLatin1String("unreal") && task.detail.startsWith(QLatin1String("Step "));
        if((m_settings.details || counts) && !task.detail.isEmpty())lines<<withoutPaths(task.detail).left(120);
    }
    if(m_queue && m_queue->isRunning()) {
        const int active=m_queue->activeItem();
        if(active>=0) {
            const auto& item=m_queue->items().at(active);
            if(const auto* step=item.current())
                lines<<QStringLiteral("Queue: pack %1 of %2 · %3%4").arg(active+1).arg(m_queue->items().size()).arg(Projects::stageTitle(step->stage),
                    m_settings.details?QStringLiteral(" · ")+QFileInfo(item.packRoot).fileName():QString());
        }
    }
    if(lines.isEmpty())return {};
    lines.prepend(QStringLiteral("⏳ MeshFlow is working · %1").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
    return lines.join('\n');
}

// One message follows the work instead of a stream of them.
void RemoteService::updateLive() {
    if(!m_settings.enabled || !m_settings.liveProgress || m_bot.state()!=TelegramBot::State::Online)return;
    const QString text=liveText();
    if(text.isEmpty()) {
        const bool working=!m_tracker.running().isEmpty() || (m_queue && m_queue->isRunning());
        if(!working && m_bot.hasLive()) {
            m_bot.endLive(QStringLiteral("✔ MeshFlow: work finished · %1").arg(QTime::currentTime().toString(QStringLiteral("HH:mm"))));
            m_liveSince.invalidate();
        }
        return;
    }
    const int interval=m_liveIntervalMs>0?m_liveIntervalMs:m_settings.liveInterval*1000;
    if(m_liveSince.isValid() && m_liveSince.elapsed()<interval)return;
    m_liveSince.start();
    m_bot.updateLive(text);
}

Reply RemoteService::controlMenu() const {
    if(!m_settings.control)return {QStringLiteral("Control from Telegram is switched off. Enable it in MeshFlow → Telegram Bot."),{}};
    QStringList lines{answer(QStringLiteral("/queue")),QString(),
                      QStringLiteral("/pause — stop after the current step\n/resume — start the queue\n/stop — cancel the current step\n"
                                     "/retry N — retry pack N\nEach asks for confirmation.")};
    return {lines.join('\n'),{}};
}

QString RemoteService::refusal(const QString& action,int item) const {
    if(!m_settings.control)return QStringLiteral("Control from Telegram is switched off. Enable it in MeshFlow → Telegram Bot.");
    if(!m_queue)return QStringLiteral("The task queue is not available.");
    if((action=="resume" || action=="retry") && m_queue->halted())
        return QStringLiteral("Emergency stop is active. Release it on the computer first.");
    if(action=="pause" || action=="stop")
        return m_queue->isRunning()?QString():QStringLiteral("The queue is not running.");
    if(action=="resume") {
        if(m_queue->isRunning())return QStringLiteral("The queue is already running.");
        bool pending=false;
        for(const auto& entry:m_queue->items())pending=pending || (entry.current() && entry.current()->status==Queue::StepStatus::Pending);
        if(!pending)return QStringLiteral("Nothing is waiting to run. Use /retry N for a waiting or failed pack.");
        if(m_queue->writesToFab())return QStringLiteral("The queue holds Fab draft steps. Start it on the computer.");
        return {};
    }
    if(action=="retry") {
        if(item<0 || item>=m_queue->items().size())return QStringLiteral("No such pack. Send /queue and use its number: /retry 2");
        if(item==m_queue->activeItem())return QStringLiteral("That pack is being processed.");
        const auto& entry=m_queue->items().at(item);
        const auto* step=entry.current();
        if(!step || step->status==Queue::StepStatus::Pending)return QStringLiteral("That pack has nothing to retry.");
        // A retried pack could be picked up at once and write to Fab.
        for(const auto& s:entry.steps)
            if(s.stage==QLatin1String("draft") && s.status!=Queue::StepStatus::Done)
                return QStringLiteral("That pack has a Fab draft step. Retry it on the computer.");
        return {};
    }
    return QStringLiteral("Unknown action.");
}

Reply RemoteService::confirm(const QString& action,int item) {
    if(const auto problem=refusal(action,item);!problem.isEmpty())return {problem,{}};
    const auto now=QDateTime::currentDateTime();
    for(auto it=m_confirmations.begin();it!=m_confirmations.end();)it=it->expires<now?m_confirmations.erase(it):std::next(it);
    const QString code=QString::number(QRandomGenerator::system()->generate64(),16);
    const QString pack=action=="retry"?m_queue->items().at(item).packRoot:QString();
    m_confirmations.insert(code,{action,item,pack,now.addSecs(kConfirmSeconds)});
    QString question;
    if(action=="pause")question=QStringLiteral("Pause the queue after the current step?");
    else if(action=="stop")question=QStringLiteral("Cancel the current step and stop the queue?");
    else if(action=="retry")question=QStringLiteral("Retry pack %1 (%2)?%3").arg(item+1).arg(QFileInfo(pack).fileName(),
        m_queue->isRunning()?QStringLiteral("\nThe queue is running and will pick it up."):QStringLiteral("\nThen send /resume."));
    else {
        QStringList effects;
        int prepare=0,uefn=0;
        for(const auto& entry:m_queue->items())for(const auto& step:entry.steps) {
            if(step.status!=Queue::StepStatus::Pending)continue;
            prepare+=step.stage==QLatin1String("prepare");
            uefn+=step.stage==QLatin1String("uefn");
        }
        if(prepare)effects<<QStringLiteral("Prepare may move source folders of %1 fresh pack(s).").arg(prepare);
        if(uefn)effects<<QStringLiteral("UEFN export clears the temporary hub (%1 pack(s)).").arg(uefn);
        question=QStringLiteral("Start the task queue?");
        if(!effects.isEmpty())question+='\n'+effects.join('\n');
    }
    // inline_keyboard is an array of rows; append keeps the row nested.
    QJsonArray rows;
    rows.append(QJsonArray{inlineButton(QStringLiteral("✅ Confirm"),"ok:"+code),inlineButton(QStringLiteral("Cancel"),"no:"+code)});
    return {question+QStringLiteral("\n\nThe buttons work for %1 s.").arg(kConfirmSeconds),rows};
}

Reply RemoteService::respond(const QString& command) {
    const QString c=command.toLower();
    if(c=="/control" || c=="control")return controlMenu();
    if(c=="/pause")return confirm("pause",-1);
    if(c=="/resume")return confirm("resume",-1);
    if(c=="/stop")return confirm("stop",-1);
    if(c.startsWith("/retry")) {
        bool ok=false;
        const int number=c.mid(6).remove('_').trimmed().toInt(&ok);
        return confirm("retry",ok?number-1:-1);
    }
    return {answer(command),{}};
}

Reply RemoteService::press(const QString& data) {
    const bool yes=data.startsWith(QLatin1String("ok:"));
    const QString code=data.mid(3);
    // A button works once: whatever happens, its code is gone.
    if(!m_confirmations.contains(code))return {QStringLiteral("This button has expired. Send the command again."),{}};
    const auto request=m_confirmations.take(code);
    if(!yes)return {QStringLiteral("Cancelled. Nothing changed."),{}};
    QString result;
    if(request.expires<QDateTime::currentDateTime())result=QStringLiteral("The confirmation expired. Send the command again.");
    else if(const auto problem=refusal(request.action,request.item);!problem.isEmpty())result=problem; // the state may have changed
    else if(request.action=="retry" && m_queue->items().at(request.item).packRoot!=request.pack)result=QStringLiteral("The queue changed. Send /queue again.");
    else if(request.action=="pause") {m_queue->pause();result=QStringLiteral("The queue pauses after the current step.");}
    else if(request.action=="stop") {m_queue->stop();result=QStringLiteral("Stop requested.");}
    else if(request.action=="resume") {m_queue->start();result=QStringLiteral("The queue started.");}
    else {m_queue->retry(request.item);result=QStringLiteral("Pack %1 is pending again.").arg(request.item+1);}
    record("action",request.action+(request.action=="retry"?QStringLiteral(" %1").arg(request.item+1):QString()),result);
    save();
    emit changed();
    return {result,{}};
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
    const bool warned=ok && entry.warnings>0;
    QStringList lines{QStringLiteral("%1 MeshFlow: %2").arg(!ok?QStringLiteral("❌"):warned?QStringLiteral("⚠️"):QStringLiteral("✅"),
                          !ok?QStringLiteral("task failed"):warned?QStringLiteral("finished with warnings"):QStringLiteral("task completed")),
                      // "Blender pipeline · <pack>": the name after the dot needs the owner's consent.
                      details?entry.title:entry.title.section(QStringLiteral(" · "),0,0)};
    if(details && !pack.isEmpty() && entry.module!=QLatin1String("task_queue"))lines<<QStringLiteral("Pack: %1").arg(pack);
    // "0 s" says nothing (the queue summary has no duration of its own).
    if(entry.durationMs>=1000)lines<<QStringLiteral("Duration: %1").arg(duration(entry.durationMs));
    lines<<QStringLiteral("Started by: %1").arg(entry.agent?QStringLiteral("agent"):QStringLiteral("MeshFlow"));
    if(warned)lines<<QStringLiteral("Warnings: %1").arg(entry.warnings);
    // The queue's summary is only counts; other detail lines need the owner's consent.
    if(!entry.detail.isEmpty() && (details || entry.module==QLatin1String("task_queue")))lines<<withoutPaths(entry.detail).left(300);
    return lines.join('\n');
}

QString RemoteService::answer(const QString& command) const {
    const QString c=command.toLower();
    if(c=="/start" || c=="/help" || c=="help")
        return QStringLiteral("MeshFlow Pipeline Manager\n\n/status — running tasks\n/queue — task queue\n/packs — asset packs\n/pack N — one pack\n"
                              "/stats — production statistics\n/control — manage the task queue\n/ping — is MeshFlow alive");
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
    if(c=="/packs" || c=="packs") { // before /pack N below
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
    if(c.startsWith("/pack")) {
        QList<QJsonObject> packs;
        for(const auto& value:Projects::ProjectStore().packs())
            if(!value.toObject().value("missing").toBool())packs<<value.toObject();
        bool ok=false;
        const int number=c.mid(5).remove('_').trimmed().toInt(&ok);
        if(!ok || number<1 || number>packs.size()) {
            QStringList lines{QStringLiteral("Send /pack N:")};
            for(int i=0;i<packs.size() && i<40;++i)lines<<QStringLiteral("%1. %2").arg(i+1).arg(packs.at(i).value("pack").toString());
            return lines.join('\n');
        }
        const auto pack=packs.at(number-1);
        const auto publication=pack.value("publication").toObject();
        QStringList lines{pack.value("pack").toString(),
            QStringLiteral("%1 · %2 unique assets").arg(Projects::publicationTitle(publication.value("status").toString())).arg(pack.value("assets").toInt()),
            QStringLiteral("Machine time: %1").arg(Projects::durationText(pack.value("machine_seconds").toDouble())),QString()};
        const auto stages=pack.value("stages").toObject();
        for(const auto& id:Projects::stageIds()) {
            const auto stage=stages.value(id).toObject();
            const QString state=stage.value("state").toString();
            const auto seconds=stage.value("seconds");
            lines<<QStringLiteral("%1 %2%3").arg(state=="done"?QStringLiteral("✓"):state=="partial"?QStringLiteral("◐"):QStringLiteral("–"),Projects::stageTitle(id),
                                                 seconds.isDouble()?QStringLiteral(" · ")+Projects::durationText(seconds.toDouble()):QString());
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
    return QStringLiteral("Unknown command. Send /help.");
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
