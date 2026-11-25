#include "SingleInstance.h"
#include "meshflow/MeshFlowIpc.h"
#include <QLocalServer>
#include <QLocalSocket>

namespace MeshFlow::Ui {
SingleInstance::SingleInstance(QObject* parent):QObject(parent),m_server(new QLocalServer(this)) {
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server,&QLocalServer::newConnection,this,[this]{
        while(auto* socket=m_server->nextPendingConnection()) {
            connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
            connect(socket,&QLocalSocket::readyRead,this,[this,socket]{
                while(socket->canReadLine()) {
                    const auto message=MeshFlowIpc::decode(socket->readLine(64*1024));
                    if(message.isEmpty())continue;
                    const auto type=message.value("type").toString();
                    if(type==MeshFlowIpc::TypeActivate)emit activateRequested();
                    else if(type.startsWith(QLatin1String("job.")))emit requestReceived(message,socket);
                    else emit messageReceived(message);
                }
            });
        }
    });
}
bool SingleInstance::listen() {
    // On Windows listen() also succeeds while another instance owns the pipe name (it just adds a
    // pipe instance), so ask first: a running MeshFlow answers and this launch only activates it.
    if(MeshFlowIpc::isRunning())return false;
    if(m_server->listen(MeshFlowIpc::serverName()))return true;
    // A stale server name left by a crashed instance: nobody answers, so take it over.
    if(MeshFlowIpc::isRunning())return false;
    QLocalServer::removeServer(MeshFlowIpc::serverName());
    return m_server->listen(MeshFlowIpc::serverName());
}
}
