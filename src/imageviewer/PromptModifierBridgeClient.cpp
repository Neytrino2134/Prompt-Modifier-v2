#include "PromptModifierBridgeClient.h"
#include "ViewerText.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTimer>
#ifdef _WIN32
#include <windows.h>
#endif

namespace ImageViewerApp {
PromptModifierBridgeClient::PromptModifierBridgeClient(QObject* parent):QObject(parent) {
    launchPromptModifier=&PromptModifierBridgeClient::launchInstalledPromptModifier;
}

bool PromptModifierBridgeClient::launchInstalledPromptModifier() {
    QStringList candidates{QSettings("PromptModifier2","PromptModifierApp").value("image_viewer/prompt_modifier_executable").toString(),
                           QDir(QCoreApplication::applicationDirPath()).filePath("PromptModifier2.exe")};
    for(const auto& candidate:candidates) {
        const QFileInfo exe(candidate);
        if(!candidate.isEmpty()&&exe.isFile()&&QProcess::startDetached(exe.absoluteFilePath(),{},exe.absolutePath()))return true;
    }
    return false;
}

void PromptModifierBridgeClient::send(const ImageBridge::Request& request,Done done) {
    if(busy()){done({false,false,0,L("Previous transfer is still running","Предыдущая отправка ещё выполняется")});return;}
    m_done=std::move(done);m_payload=ImageBridge::encodeRequest(request);
    m_launched=false;m_clock.start();
    attempt();
}

void PromptModifierBridgeClient::attempt() {
    if(m_socket)m_socket->deleteLater();
    m_reply.clear();
    auto* socket=new QLocalSocket(this);m_socket=socket;
    connect(socket,&QLocalSocket::connected,this,[this,socket] {
#ifdef _WIN32
        // PromptModifier raises its window after importing; allow it to take focus from us.
        AllowSetForegroundWindow(ASFW_ANY);
#endif
        socket->write(m_payload);socket->flush();
    });
    connect(socket,&QLocalSocket::readyRead,this,[this,socket] {
        m_reply+=socket->readAll();
        if(!m_reply.contains('\n'))return;
        const auto object=QJsonDocument::fromJson(m_reply.left(m_reply.indexOf('\n'))).object();
        Result result{object.value("ok").toBool(),object.value("queued").toBool(),object.value("count").toInt(),object.value("error").toString()};
        if(!result.ok&&result.error.isEmpty())result.error=L("Unexpected reply from PromptModifier","Неожиданный ответ PromptModifier");
        socket->disconnectFromServer();
        finish(result);
    });
    connect(socket,&QLocalSocket::errorOccurred,this,[this,socket](QLocalSocket::LocalSocketError error) {
        if(!m_done||socket!=m_socket)return;
        if(error==QLocalSocket::ServerNotFoundError||error==QLocalSocket::ConnectionRefusedError||error==QLocalSocket::UnknownSocketError)connectionFailed();
        else finish({false,false,0,socket->errorString()});
    });
    socket->connectToServer(serverName);
}

void PromptModifierBridgeClient::connectionFailed() {
    if(!m_launched) {
        m_launched=true;
        if(!launchPromptModifier||!launchPromptModifier()) {
            finish({false,false,0,L("PromptModifier2.exe was not found. Start PromptModifier once so the viewer can locate it.","PromptModifier2.exe не найден. Запустите PromptModifier один раз, чтобы просмотрщик его запомнил.")});
            return;
        }
        emit progress(L("Starting PromptModifier...","Запуск PromptModifier..."));
    }
    if(m_clock.elapsed()>startupTimeoutMs){finish({false,false,0,L("PromptModifier did not respond","PromptModifier не отвечает")});return;}
    QTimer::singleShot(400,this,[this]{if(m_done)attempt();});
}

void PromptModifierBridgeClient::finish(const Result& result) {
    if(!m_done)return;
    auto done=std::exchange(m_done,{});
    if(m_socket){m_socket->deleteLater();m_socket=nullptr;}
    done(result);
}
}
