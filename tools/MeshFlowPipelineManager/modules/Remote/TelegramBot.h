#pragma once
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <functional>

class QNetworkReply;

namespace MeshFlow::Remote {
struct BotConfig {
    QString token;
    qint64 userId=0;
    qint64 chatId=0;
    // Empty when complete; the message never contains the token.
    QString validationError() const;
};

// An answer of the bot; buttons are inline keyboard rows shown under the message.
struct Reply {
    QString text;
    QJsonArray buttons;
};
// {"text","callback_data"} of one inline button.
QJsonObject inlineButton(const QString& text,const QString& data);

// Telegram Bot API over long polling. Only the configured user in the configured chat is
// answered. The token is never logged and never leaves the request URL.
class TelegramBot final : public QObject {
    Q_OBJECT
public:
    enum class State { Stopped, Connecting, Online, Offline, Error };
    enum class Delivery {
        Delivered,
        Retry,      // certainly not delivered (rate limit, no connection): may be sent again
        Failed      // refused or unknown outcome: never sent again, to avoid duplicates
    };
    // testEndpoint: "http://127.0.0.1:port" for synthetic tests only; never from settings.
    explicit TelegramBot(QObject* parent=nullptr,QUrl testEndpoint={});
    ~TelegramBot() override;
    bool start(const BotConfig& config,qint64 offset);
    void stop();
    bool isRunning() const {return m_running;}
    State state() const {return m_state;}
    QString statusText() const {return m_status;}
    QString username() const {return m_username;}
    // getMe with these settings, without starting to poll.
    void testConnection(const BotConfig& config);
    // Queues a message for the authorized chat; false when stopped or the queue is full.
    bool send(const QString& text,const QString& deliveryId={},const QJsonArray& buttons={});
    // The one "live" message: sent silently the first time, edited afterwards.
    void updateLive(const QString& text);
    // Writes the last text into the live message; the next update starts a new one.
    void endLive(const QString& text);
    bool hasLive() const {return m_liveId!=0 || m_liveBusy;}
    // Answer of an authorized message; empty text = no reply.
    void setHandler(std::function<Reply(const QString&)> handler) {m_handler=std::move(handler);}
    // A pressed inline button: the answer replaces the message that held the buttons.
    void setButtonHandler(std::function<Reply(const QString&)> handler) {m_buttonHandler=std::move(handler);}
    // The command a message stands for ("/status"), empty for a foreign user, chat or bot.
    static QString authorizedText(const QJsonObject& update,const BotConfig& config,const QString& username);
    static QJsonObject keyboard();
    // The data of a button pressed by the authorized user in the authorized chat, else empty.
    static QString authorizedButton(const QJsonObject& update,const BotConfig& config);
signals:
    void stateChanged();
    void offsetChanged(qint64 offset);
    void received(const QString& command);
    void rejected();                       // a message from someone else; its content is dropped
    void sent(const QString& text,const QString& deliveryId,MeshFlow::Remote::TelegramBot::Delivery result,int retryAfter,int httpStatus);
    void connectionChecked(bool ok,const QString& message);
private:
    using Callback=std::function<void(bool ok,const QJsonObject& body,int http,int networkError)>;
    void request(const QString& method,const QJsonObject& data,int timeoutMs,Callback callback);
    void identify(bool thenPoll);
    void poll();
    void sendNext();
    void pollFailed(const QJsonObject& body,int http);
    void setState(State state,const QString& text);
    void pressButton(const QJsonObject& update,const QString& data);
    struct Message {QString text;QString deliveryId;QJsonArray buttons;};
    QNetworkAccessManager m_network;
    QTimer m_pollTimer,m_sendTimer;
    QSet<QNetworkReply*> m_replies;
    QQueue<Message> m_messages;
    BotConfig m_config;
    QUrl m_testEndpoint;
    std::function<Reply(const QString&)> m_handler,m_buttonHandler;
    qint64 m_liveId=0;
    bool m_liveBusy=false;
    QString m_liveFinal;
    QDateTime m_liveBlockedUntil;
    QString m_username,m_status=QStringLiteral("Stopped");
    State m_state=State::Stopped;
    qint64 m_offset=0;
    int m_generation=0,m_failures=0;
    bool m_running=false,m_sending=false;
};
}
