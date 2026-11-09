#include "ExternalImageBridge.h"
#include "Application.h"
#include "TrayManager.h"
#include "canvas/CanvasWidget.h"
#include "canvas/NodeKind.h"
#include <QImage>
#include <QImageReader>
#include <QLocalSocket>
#include <QSettings>

namespace App {
ExternalImageBridge::ExternalImageBridge(Application& app):QObject(&app),m_app(app) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server,&QLocalServer::newConnection,this,&ExternalImageBridge::accept);
    // Lets the standalone viewer start this exact build when PromptModifier is not running.
    QSettings("PromptModifier2","PromptModifierApp").setValue("image_viewer/prompt_modifier_executable",QCoreApplication::applicationFilePath());
}

bool ExternalImageBridge::listen() {
    if(m_server.listen(ImageBridge::serverName()))return true;
    qWarning("Image bridge is unavailable: %s",qPrintable(m_server.errorString()));
    return false;
}

void ExternalImageBridge::setReady() {
    m_ready=true;
    const auto pending=std::exchange(m_pending,{});
    for(const auto& request:pending)deliver(request);
}

void ExternalImageBridge::accept() {
    while(auto* socket=m_server.nextPendingConnection()) {
        connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
        connect(socket,&QLocalSocket::readyRead,socket,[this,socket] {
            if(!socket->canReadLine()) {
                if(socket->bytesAvailable()>1024*1024)socket->abort();
                return;
            }
            handle(socket,socket->readLine());
        });
    }
}

void ExternalImageBridge::handle(QLocalSocket* socket,const QByteArray& line) {
    ImageBridge::Request request;QString error;
    if(ImageBridge::decodeRequest(line,&request,&error)&&request.carriesFiles()) {
        request.files.removeIf([](const QString& file){return !QImageReader(file).canRead();});
        if(request.files.isEmpty())error="No readable image files";
    }
    QByteArray reply;
    if(!error.isEmpty())reply=ImageBridge::encodeReply(false,error);
    else if(!m_ready){m_pending<<request;reply=ImageBridge::encodeReply(true,{},int(request.files.size()),true);}
    else if(request.action==ImageBridge::ActionClipboardHistory) {
        const QString historyError=addToClipboardHistory(request);
        reply=historyError.isEmpty()?ImageBridge::encodeReply(true,{},1):ImageBridge::encodeReply(false,historyError);
    }
    else {
        const int count=deliver(request);
        reply=count>=0?ImageBridge::encodeReply(true,{},count):ImageBridge::encodeReply(false,"Canvas is not available");
    }
    socket->write(reply);socket->flush();socket->disconnectFromServer();
}

QString ExternalImageBridge::addToClipboardHistory(const ImageBridge::Request& request) {
    auto* window=m_app.mainWindow();
    const QImage image(request.files.value(0));
    if(!window)return "PromptModifier window is not available";
    if(image.isNull())return "Cannot read the image";
    QString error;
    if(!QMetaObject::invokeMethod(window,"addImageToClipboardHistory",Qt::DirectConnection,Q_RETURN_ARG(QString,error),Q_ARG(QImage,image)))
        return "Clipboard history is not available";
    return error;
}

int ExternalImageBridge::deliver(const ImageBridge::Request& request) {
    auto* window=m_app.mainWindow();
    if(window&&(request.action==ImageBridge::ActionImageToText||request.action==ImageBridge::ActionClipboardHistory)) {
        // Queued requests reach here once the workspace is ready; the image is read now,
        // so the screenshot tool may delete its temporary file after the reply.
        const QImage image(request.files.value(0));
        if(image.isNull())return -1;
        if(request.action==ImageBridge::ActionClipboardHistory)return addToClipboardHistory(request).isEmpty()?1:-1;
        return QMetaObject::invokeMethod(window,"recognizeScreenshotText",Qt::QueuedConnection,Q_ARG(QImage,image))?1:-1;
    }
    if(window&&!request.sendsImages()) {
        // Private MainWindow slots: the same entry points as the header buttons and
        // global hotkeys. The main window stays where it is, so a screenshot can
        // capture the viewer and the clipboard hub opens on its own.
        if(request.action==ImageBridge::ActionCaptureHub)
            return QMetaObject::invokeMethod(window,"showCaptureClipboardHub",Qt::QueuedConnection,Q_ARG(QRect,request.area))?0:-1;
        const char* slot=request.action==ImageBridge::ActionScreenshot?"startRegionScreenshot"
            :request.action==ImageBridge::ActionCaptureHubHide?"hideCaptureClipboardHub":"showClipboardHub";
        return QMetaObject::invokeMethod(window,slot,Qt::QueuedConnection)?0:-1;
    }
    auto* canvas=window?window->findChild<UI::CanvasWidget*>():nullptr;
    if(!canvas)return -1;
    const auto kind=request.target==ImageBridge::TargetImageInput?Canvas::NodeKind::ImageInput
        :request.target==ImageBridge::TargetImageEditor?Canvas::NodeKind::ImageEditor:Canvas::NodeKind::ImageViewer;
    const float w=float(std::max(1,canvas->width())),h=float(std::max(1,canvas->height()));
    canvas->createDroppedImageNodes(request.files,canvas->getCamera().screenToWorld(w/2,h/2,w,h),kind);
    if(window->trayManager())window->trayManager()->bringWindowToFront();
    else {window->showNormal();window->raise();window->activateWindow();}
    canvas->setFocus();
    return int(request.files.size());
}
}
