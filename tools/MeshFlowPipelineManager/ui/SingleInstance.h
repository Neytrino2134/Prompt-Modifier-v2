#pragma once
#include <QJsonObject>
#include <QObject>

class QLocalServer;
class QLocalSocket;

namespace MeshFlow::Ui {
// Local channel of the running MeshFlow (src/meshflow/MeshFlowIpc.h). It brings the
// window to front for a second launch and receives the future PM2 messages.
class SingleInstance final : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(QObject* parent=nullptr);
    // false when another instance already owns the channel.
    bool listen();
signals:
    void activateRequested();
    void messageReceived(const QJsonObject& message);
    // job.* requests of an agent; the socket stays open for the replies.
    void requestReceived(const QJsonObject& message,QLocalSocket* socket);
private:
    QLocalServer* m_server=nullptr;
};
}
