#pragma once
#include "TelegramBot.h"
#include "core/ActivityTracker.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <functional>

namespace MeshFlow::Queue {class TaskQueue;}

namespace MeshFlow::Remote {
// What the owner chose; the token is kept apart in the Windows Credential Manager.
struct Settings {
    bool enabled=false;           // start the bot with MeshFlow
    qint64 userId=0;
    qint64 chatId=0;
    bool notifySuccess=true;
    bool notifyFailure=true;
    bool notifyQueue=true;
    // Off: only the task type, result and duration leave the computer. On: also pack names
    // and the first line of errors, with file paths removed.
    bool details=false;
    bool liveProgress=true;       // one edited message while something runs
    int liveInterval=20;          // seconds between edits, 10..600
    bool control=false;           // pause, resume, stop and retry the task queue from the chat
    QJsonObject toJson() const;
    static Settings fromJson(const QJsonObject& json);
};

// Where the bot token lives. The default is the Windows Credential Manager entry the
// MeshFlow Remote prototype already used; tests supply their own.
struct TokenStore {
    std::function<QString()> load;
    std::function<bool(const QString&)> save;
    std::function<bool()> remove;
    static TokenStore windows();
};

// One line of the bot's activity journal. kind: command, reply, notification, state, rejected.
struct Activity {
    QDateTime at;
    QString kind;
    QString text;
    QString status;
};

// The Telegram bot inside MeshFlow: settings, read-only commands, task notifications with a
// persisted outbox, and an activity journal. It cannot start, stop or change anything.
class RemoteService final : public QObject {
    Q_OBJECT
public:
    static constexpr int kJournalLimit=300;
    // directory holds settings, journal and outbox (telegram.json); empty = memory only.
    RemoteService(ActivityTracker& tracker,Queue::TaskQueue* queue,QString directory,TokenStore tokens=TokenStore::windows(),
                  QObject* parent=nullptr,QUrl testEndpoint={});
    ~RemoteService() override;

    Settings settings() const {return m_settings;}
    // Saves the settings; a non-empty token replaces the stored one.
    bool apply(const Settings& settings,const QString& newToken,QString* error);
    bool hasToken() const {return m_hasToken;}
    void forgetToken();
    // The User / Chat ID and the message position of the standalone prototype, when present.
    bool importPrototype(QString* message);

    bool start(QString* error);
    void stop();
    void startIfEnabled();
    void testConnection(const QString& typedToken);
    bool sendTest(QString* error);
    const TelegramBot& bot() const {return m_bot;}

    QList<Activity> journal() const {return m_journal;}   // newest last
    void clearJournal();
    int pending() const {return int(m_outbox.size());}
    int deliveredCount() const {return m_delivered;}
    int failedCount() const {return m_failed;}
    int commandCount() const {return m_commands;}
    int rejectedCount() const {return m_rejected;}

    // Task title, result and duration; details adds pack and error without file paths.
    static QString notificationText(const ActivityEntry& entry,const QString& pack,bool details);
    static QString withoutPaths(const QString& text);
    // The answer to a read-only command (exposed for tests).
    QString answer(const QString& command) const;
    // Any command: control commands answer with a confirmation button.
    Reply respond(const QString& command);
    // A pressed confirmation button ("ok:<code>" or "no:<code>").
    Reply press(const QString& data);
    // Text of the live progress message; empty when there is nothing long enough to show.
    QString liveText() const;
    // How old a task must be to appear, and the pause between edits (tests shorten both).
    void setLiveTiming(int thresholdMs,int intervalMs) {m_liveThresholdMs=thresholdMs;m_liveIntervalMs=intervalMs;}
    // Pack name used by the next notifications when details are on.
    void setCurrentPack(const QString& root);
    void notify(const QString& text);

signals:
    void changed();
    void connectionChecked(bool ok,const QString& message);
private:
    BotConfig config(const QString& typedToken={}) const;
    void updateLive();
    Reply controlMenu() const;
    // Why the action cannot run now; empty when it can.
    QString refusal(const QString& action,int item) const;
    Reply confirm(const QString& action,int item);
    struct Confirmation {QString action;int item=-1;QString pack;QDateTime expires;};
    void record(const QString& kind,const QString& text,const QString& status={});
    void flush();
    void load();
    void save() const;
    struct Pending {QString id;QString text;QDateTime created;int attempts=0;QDateTime notBefore;bool inFlight=false;};

    ActivityTracker& m_tracker;
    Queue::TaskQueue* m_queue=nullptr;
    QString m_directory;
    TokenStore m_tokens;
    TelegramBot m_bot;
    Settings m_settings;
    QList<Activity> m_journal;
    QList<Pending> m_outbox;
    QTimer m_flush,m_live;
    QHash<QString,Confirmation> m_confirmations;
    QElapsedTimer m_liveSince;
    int m_liveThresholdMs=15000;
    int m_liveIntervalMs=0;       // 0: the interval of the settings
    qint64 m_offset=0;
    QString m_pack,m_lastState;
    quint64 m_next=1;
    bool m_hasToken=false;
    int m_delivered=0,m_failed=0,m_commands=0,m_rejected=0;
};
}
