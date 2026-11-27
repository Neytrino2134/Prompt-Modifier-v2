#include "TelegramBot.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <algorithm>

namespace MeshFlow::Remote {
namespace {
constexpr int kQueueLimit=32;
constexpr int kMaxText=3900;   // Telegram's limit is 4096
bool neverSent(int networkError) {
    // The request did not reach Telegram, so sending it again cannot duplicate it.
    return networkError==QNetworkReply::ConnectionRefusedError || networkError==QNetworkReply::HostNotFoundError
        || networkError==QNetworkReply::TemporaryNetworkFailureError || networkError==QNetworkReply::NetworkSessionFailedError;
}
int retryAfterOf(const QJsonObject& body) {return std::clamp(body.value("parameters").toObject().value("retry_after").toInt(),0,3600);}
}

QJsonObject inlineButton(const QString& text,const QString& data) {return {{"text",text},{"callback_data",data}};}

QString BotConfig::validationError() const {
    static const QRegularExpression pattern(QStringLiteral("^[0-9]{5,20}:[A-Za-z0-9_-]{20,200}$"));
    if(!pattern.match(token).hasMatch())return QStringLiteral("Enter a valid bot token.");
    if(userId<=0 || chatId==0)return QStringLiteral("The numeric User ID and Chat ID are required.");
    return {};
}

TelegramBot::TelegramBot(QObject* parent,QUrl testEndpoint):QObject(parent),m_testEndpoint(std::move(testEndpoint)) {
    m_pollTimer.setSingleShot(true);
    m_sendTimer.setSingleShot(true);
    connect(&m_pollTimer,&QTimer::timeout,this,&TelegramBot::poll);
    connect(&m_sendTimer,&QTimer::timeout,this,&TelegramBot::sendNext);
}
TelegramBot::~TelegramBot() {stop();}

void TelegramBot::setState(State state,const QString& text) {
    if(m_state==state && m_status==text)return;
    m_state=state;
    m_status=text;
    emit stateChanged();
}

void TelegramBot::stop() {
    ++m_generation;
    m_running=false;
    m_pollTimer.stop();
    m_sendTimer.stop();
    const auto replies=m_replies;
    for(auto* reply:replies)reply->abort();
    m_replies.clear();
    m_messages.clear();
    m_sending=false;
    m_liveId=0;
    m_liveBusy=false;
    m_liveFinal.clear();
    m_config.token.clear();
    setState(State::Stopped,QStringLiteral("Stopped"));
}

bool TelegramBot::start(const BotConfig& config,qint64 offset) {
    stop();
    if(const auto error=config.validationError();!error.isEmpty()) {setState(State::Error,error);return false;}
    m_config=config;
    m_username.clear();
    m_offset=offset;
    m_failures=0;
    m_running=true;
    identify(true);
    return true;
}

void TelegramBot::testConnection(const BotConfig& config) {
    if(m_running) {emit connectionChecked(true,QStringLiteral("The bot is running: %1").arg(m_status));return;}
    if(const auto error=config.validationError();!error.isEmpty()) {emit connectionChecked(false,error);return;}
    m_config=config;
    identify(false);
}

void TelegramBot::request(const QString& method,const QJsonObject& data,int timeoutMs,Callback callback) {
    const bool loopback=m_testEndpoint.scheme()==QLatin1String("http") && m_testEndpoint.host()==QLatin1String("127.0.0.1");
    QNetworkRequest request(loopback?QUrl(m_testEndpoint.toString()+'/'+method)
                                    :QUrl(QStringLiteral("https://api.telegram.org/bot")+m_config.token+'/'+method));
    request.setHeader(QNetworkRequest::ContentTypeHeader,QStringLiteral("application/json"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(timeoutMs);
    auto* reply=m_network.post(request,QJsonDocument(data).toJson(QJsonDocument::Compact));
    m_replies.insert(reply);
    const int generation=m_generation;
    connect(reply,&QNetworkReply::readyRead,reply,[reply]{if(reply->bytesAvailable()>2*1024*1024)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,generation,callback]{
        m_replies.remove(reply);
        reply->deleteLater();
        if(generation!=m_generation)return;
        const int http=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto body=reply->isOpen()?QJsonDocument::fromJson(reply->readAll()).object():QJsonObject{};
        // The URL, body and error text may hold the token: only codes are passed on.
        callback(reply->error()==QNetworkReply::NoError && body.value("ok").toBool(),body,http,int(reply->error()));
    });
}

void TelegramBot::identify(bool thenPoll) {
    setState(State::Connecting,QStringLiteral("Connecting…"));
    request(QStringLiteral("getMe"),{},15000,[this,thenPoll](bool ok,const QJsonObject& body,int http,int){
        if(!ok) {
            if(thenPoll) {pollFailed(body,http);return;}
            m_config.token.clear();
            const auto message=http==401?QStringLiteral("Telegram rejected the token."):QStringLiteral("Telegram did not answer (HTTP %1).").arg(http);
            setState(State::Error,message);
            emit connectionChecked(false,message);
            return;
        }
        m_username=body.value("result").toObject().value("username").toString();
        if(thenPoll && m_running) {
            setState(State::Online,QStringLiteral("Online · @%1").arg(m_username));
            emit connectionChecked(true,QStringLiteral("Connected as @%1").arg(m_username));
            poll();
            if(!m_sending && !m_sendTimer.isActive())sendNext();
        } else {
            m_config.token.clear();
            setState(State::Stopped,QStringLiteral("Stopped"));
            emit connectionChecked(true,QStringLiteral("Connected as @%1").arg(m_username));
        }
    });
}

void TelegramBot::pollFailed(const QJsonObject& body,int http) {
    const int code=body.value("error_code").toInt(http);
    if(code==401 || code==403 || code==409) {
        const auto message=code==409?QStringLiteral("Another program is reading this bot (HTTP 409). Close it, then start again.")
                                    :QStringLiteral("Telegram rejected the bot (HTTP %1). Check the token.").arg(code);
        stop();
        setState(State::Error,message);
        return;
    }
    ++m_failures;
    const int delay=std::max(retryAfterOf(body)*1000,std::min(30000,1000*(1<<std::min(m_failures,5))));
    setState(State::Offline,QStringLiteral("Offline · retrying (HTTP %1)").arg(code));
    if(m_running)m_pollTimer.start(delay);
}

void TelegramBot::poll() {
    if(!m_running)return;
    if(m_username.isEmpty()) {identify(true);return;}
    request(QStringLiteral("getUpdates"),{{"offset",m_offset},{"timeout",25},{"limit",20},{"allowed_updates",QJsonArray{"message","callback_query"}}},35000,
        [this](bool ok,const QJsonObject& body,int http,int){
        if(!ok || !body.value("result").isArray()) {pollFailed(body,http);return;}
        m_failures=0;
        setState(State::Online,QStringLiteral("Online · @%1").arg(m_username));
        for(const auto& item:body.value("result").toArray()) {
            const auto update=item.toObject();
            const qint64 id=update.value("update_id").toInteger(-1);
            if(id<m_offset)continue;
            // Stored before handling: a command is handled at most once, also across restarts.
            m_offset=id+1;
            emit offsetChanged(m_offset);
            if(!m_running)return;
            if(update.contains("callback_query")) {
                const auto data=authorizedButton(update,m_config);
                if(data.isEmpty())emit rejected();
                else pressButton(update,data);
                if(!m_running)return;
                continue;
            }
            const auto text=authorizedText(update,m_config,m_username);
            if(text.isEmpty()) {emit rejected();continue;}
            emit received(text);
            const auto answer=m_handler?m_handler(text):Reply();
            if(!answer.text.isEmpty())send(answer.text,{},answer.buttons);
        }
        if(m_running)m_pollTimer.start(100);
    });
}

void TelegramBot::pressButton(const QJsonObject& update,const QString& data) {
    const auto query=update.value("callback_query").toObject();
    const auto message=query.value("message").toObject();
    // Stops the spinner on the button, whatever the outcome.
    request(QStringLiteral("answerCallbackQuery"),{{"callback_query_id",query.value("id")}},15000,[](bool,const QJsonObject&,int,int){});
    const auto reply=m_buttonHandler?m_buttonHandler(data):Reply();
    if(reply.text.isEmpty() || !m_running)return;
    request(QStringLiteral("editMessageText"),{{"chat_id",m_config.chatId},{"message_id",message.value("message_id")},
            {"text",reply.text.left(kMaxText)},{"reply_markup",QJsonObject{{"inline_keyboard",reply.buttons}}}},15000,
        [this,text=reply.text](bool ok,const QJsonObject& body,int http,int){
        const int code=body.value("error_code").toInt(http);
        emit sent(text,{},ok?Delivery::Delivered:Delivery::Failed,0,code);
    });
}

void TelegramBot::updateLive(const QString& text) {
    if(!m_running || m_liveBusy || m_username.isEmpty() || text.isEmpty())return;
    if(m_liveBlockedUntil.isValid() && QDateTime::currentDateTime()<m_liveBlockedUntil)return;
    m_liveBusy=true;
    const bool fresh=m_liveId==0;
    QJsonObject data{{"chat_id",m_config.chatId},{"text",text.left(kMaxText)}};
    if(fresh)data.insert("disable_notification",true);
    else data.insert("message_id",m_liveId);
    request(fresh?QStringLiteral("sendMessage"):QStringLiteral("editMessageText"),data,15000,
        [this,fresh](bool ok,const QJsonObject& body,int http,int){
        m_liveBusy=false;
        const int code=body.value("error_code").toInt(http);
        if(ok) {
            if(fresh)m_liveId=body.value("result").toObject().value("message_id").toInteger();
        } else if(code==429) {
            m_liveBlockedUntil=QDateTime::currentDateTime().addSecs(std::max(5,retryAfterOf(body)));
        } else if(code==400 && !body.value("description").toString().contains(QLatin1String("not modified"))) {
            m_liveId=0; // the message was deleted: start a new one next time
        }
        if(!m_liveFinal.isEmpty()) {const QString last=m_liveFinal;m_liveFinal.clear();endLive(last);}
    });
}

void TelegramBot::endLive(const QString& text) {
    if(m_liveBusy) {m_liveFinal=text;return;}
    if(!m_running || !m_liveId)return;
    m_liveBlockedUntil={};
    updateLive(text);
    m_liveId=0; // finished: later work gets its own message
}

bool TelegramBot::send(const QString& text,const QString& deliveryId,const QJsonArray& buttons) {
    if(!m_running || m_messages.size()>=kQueueLimit || text.isEmpty())return false;
    m_messages.enqueue({text.left(kMaxText),deliveryId,buttons});
    if(!m_sending && !m_sendTimer.isActive() && !m_username.isEmpty())sendNext();
    return true;
}

void TelegramBot::sendNext() {
    if(!m_running || m_sending || m_messages.isEmpty())return;
    m_sending=true;
    const auto message=m_messages.dequeue();
    const QJsonObject markup=message.buttons.isEmpty()?keyboard():QJsonObject{{"inline_keyboard",message.buttons}};
    request(QStringLiteral("sendMessage"),{{"chat_id",m_config.chatId},{"text",message.text},{"reply_markup",markup}},15000,
        [this,message](bool ok,const QJsonObject& body,int http,int networkError){
        m_sending=false;
        const int code=body.value("error_code").toInt(http);
        const int retry=retryAfterOf(body);
        const auto result=ok?Delivery::Delivered:code==429 || neverSent(networkError)?Delivery::Retry:Delivery::Failed;
        emit sent(message.text,message.deliveryId,result,retry,code);
        if(m_running)m_sendTimer.start(std::max(1100,retry*1000)); // Telegram: about one message a second per chat
    });
}

QString TelegramBot::authorizedText(const QJsonObject& update,const BotConfig& config,const QString& username) {
    const auto message=update.value("message").toObject();
    const auto from=message.value("from").toObject();
    if(config.userId<=0 || config.chatId==0 || from.value("id").toInteger()!=config.userId || from.value("is_bot").toBool()
       || message.value("chat").toObject().value("id").toInteger()!=config.chatId)return {};
    QString text=message.value("text").toString().trimmed().left(200);
    if(text.startsWith('/')) {
        const QString argument=text.section(' ',1,1,QString::SectionSkipEmpty);
        text=text.section(' ',0,0);
        if(text.contains('@')) {
            if(username.isEmpty() || text.section('@',1).compare(username,Qt::CaseInsensitive)!=0)return {};
            text=text.section('@',0,0);
        }
        // The only argument any command takes is a pack number.
        static const QRegularExpression number(QStringLiteral("^[0-9]{1,3}$"));
        if((text.compare(QLatin1String("/retry"),Qt::CaseInsensitive)==0 || text.compare(QLatin1String("/pack"),Qt::CaseInsensitive)==0)
           && number.match(argument).hasMatch())text+=' '+argument;
    }
    return text;
}

QString TelegramBot::authorizedButton(const QJsonObject& update,const BotConfig& config) {
    const auto query=update.value("callback_query").toObject();
    const auto from=query.value("from").toObject();
    if(config.userId<=0 || config.chatId==0 || from.value("id").toInteger()!=config.userId || from.value("is_bot").toBool()
       || query.value("message").toObject().value("chat").toObject().value("id").toInteger()!=config.chatId)return {};
    return query.value("data").toString().left(64);
}

QJsonObject TelegramBot::keyboard() {
    return {{"keyboard",QJsonArray{QJsonArray{"Status","Queue"},QJsonArray{"Packs","Statistics"},QJsonArray{"Control","Help"}}},{"resize_keyboard",true}};
}
}
