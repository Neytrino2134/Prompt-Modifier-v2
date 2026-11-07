#pragma once
#include "imageviewer/ViewerBridgeProtocol.h"
#include <QList>
#include <QLocalServer>
#include <QObject>

namespace App {
class Application;

// Accepts images and clipboard-hub/screenshot commands from PromptModifierImageViewer.
// deliver() returns the number of imported images, or -1 when the window is missing.
// Requests that arrive while the
// startup welcome screen is still choosing the workspace are queued, so the
// chosen session cannot overwrite freshly created nodes.
class ExternalImageBridge final:public QObject {
public:
    explicit ExternalImageBridge(Application& app);
    bool listen();
    void setReady();

private:
    void accept();
    void handle(class QLocalSocket* socket,const QByteArray& line);
    int deliver(const ImageBridge::Request& request);
    QString addToClipboardHistory(const ImageBridge::Request& request);

    Application& m_app;
    QLocalServer m_server;
    QList<ImageBridge::Request> m_pending;
    bool m_ready=false;
};
}
