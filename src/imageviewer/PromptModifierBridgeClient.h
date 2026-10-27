#pragma once
#include "ViewerBridgeProtocol.h"
#include <QElapsedTimer>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <functional>

namespace ImageViewerApp {
// Sends images to the running PromptModifier2. When it is not running, starts it
// and keeps retrying until its bridge listens or the startup timeout expires.
class PromptModifierBridgeClient final:public QObject {
    Q_OBJECT
public:
    struct Result {bool ok=false;bool queued=false;int count=0;QString error;};
    using Done=std::function<void(const Result&)>;
    explicit PromptModifierBridgeClient(QObject* parent=nullptr);
    bool busy() const {return bool(m_done);}
    void send(const ImageBridge::Request& request,Done done);
    // Overridable for tests; defaults to the executable the main app recorded, then the viewer's folder.
    std::function<bool()> launchPromptModifier;
    QString serverName=ImageBridge::serverName();
    int startupTimeoutMs=90000;
signals:
    void progress(const QString& message);
private:
    void attempt();
    void connectionFailed();
    void finish(const Result& result);
    static bool launchInstalledPromptModifier();
    QPointer<QLocalSocket> m_socket;
    QByteArray m_payload,m_reply;
    QElapsedTimer m_clock;
    Done m_done;
    bool m_launched=false;
};
}
