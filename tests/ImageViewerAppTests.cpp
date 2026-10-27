#include "imageviewer/FolderImageList.h"
#include "imageviewer/PromptModifierBridgeClient.h"
#include "imageviewer/ViewerBridgeProtocol.h"
#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QImage>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUuid>
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}

namespace {
// Minimal stand-in for PromptModifier2's ExternalImageBridge.
struct FakePromptModifier {
    QLocalServer server;
    ImageBridge::Request received;
    bool listening=false;
    explicit FakePromptModifier(const QString& name) {
        QObject::connect(&server,&QLocalServer::newConnection,[this] {
            auto* socket=server.nextPendingConnection();
            QObject::connect(socket,&QLocalSocket::readyRead,socket,[this,socket] {
                if(!socket->canReadLine())return;
                QString error;
                const bool ok=ImageBridge::decodeRequest(socket->readLine(),&received,&error);
                socket->write(ImageBridge::encodeReply(ok,error,int(received.files.size())));socket->flush();
                socket->disconnectFromServer();
            });
        });
        listening=server.listen(name);  // no throw: may run inside a timer callback
    }
};
}

static ImageViewerApp::PromptModifierBridgeClient::Result send(ImageViewerApp::PromptModifierBridgeClient& client,const ImageBridge::Request& request) {
    ImageViewerApp::PromptModifierBridgeClient::Result result;bool done=false;
    QEventLoop loop;
    QTimer::singleShot(10000,&loop,&QEventLoop::quit);
    client.send(request,[&](const auto& reply){result=reply;done=true;loop.quit();});
    if(!done)loop.exec();
    check(done,"bridge request finished");
    return result;
}

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    using namespace ImageViewerApp;
    try {
        check(compareNatural("img2.png","img10.png")<0,"digits compare by value");
        check(compareNatural("alpha.png","Beta.png")<0&&compareNatural("Alpha.png","alpha.png")==0,"case-insensitive order");

        QTemporaryDir temp;check(temp.isValid(),"temporary directory");
        QImage image(8,6,QImage::Format_ARGB32);image.fill(Qt::red);
        for(const auto* name:{"img10.png","img2.png","IMG1.PNG"})check(image.save(temp.filePath(name),"PNG"),"fixture image");
        QFile notes(temp.filePath("notes.txt"));check(notes.open(QIODevice::WriteOnly),"fixture text");notes.close();
        QDir(temp.path()).mkdir("nested.png");
        const auto listed=listFolderImages(temp.path());
        check(listed.size()==3,"only image files listed");
        check(QFileInfo(listed[0]).fileName()=="IMG1.PNG"&&QFileInfo(listed[1]).fileName()=="img2.png"&&QFileInfo(listed[2]).fileName()=="img10.png","Explorer natural order");
        check(isSupportedImage("photo.JPG")&&!isSupportedImage("notes.txt"),"extension filter");

        ImageBridge::Request decoded;QString error;
        const ImageBridge::Request request{ImageBridge::TargetImageEditor,{listed[1],"relative.png",temp.filePath("missing.png")}};
        check(ImageBridge::decodeRequest(ImageBridge::encodeRequest(request),&decoded,&error),"request round trip");
        check(decoded.target==ImageBridge::TargetImageEditor&&decoded.files==QStringList{listed[1]},"only absolute existing files survive");
        check(!ImageBridge::decodeRequest(ImageBridge::encodeRequest({"canvas_root",{listed[0]}}),&decoded,&error),"unknown target rejected");
        check(!ImageBridge::decodeRequest(ImageBridge::encodeRequest({ImageBridge::TargetImageInput,{"relative.png"}}),&decoded,&error),"empty file list rejected");
        check(!ImageBridge::decodeRequest("{\"version\":99}",&decoded,&error),"protocol version checked");
        check(ImageBridge::decodeRequest(ImageBridge::encodeRequest(ImageBridge::commandRequest(ImageBridge::ActionScreenshot)),&decoded,&error)
              &&decoded.action==ImageBridge::ActionScreenshot&&decoded.files.isEmpty(),"screenshot command needs no files");
        check(!ImageBridge::decodeRequest("{\"version\":1,\"action\":\"format_disk\"}",&decoded,&error),"unknown action rejected");
        const auto legacy=QString("{\"version\":1,\"target\":\"image_input\",\"files\":[\"%1\"]}").arg(listed[0]).toUtf8();
        check(ImageBridge::decodeRequest(legacy,&decoded,&error)&&decoded.sendsImages()&&decoded.files==QStringList{listed[0]},"request without action still sends images");

        const auto name="PromptModifierImageViewerTests-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        {
            FakePromptModifier running(name);check(running.listening,"fake bridge listens");
            PromptModifierBridgeClient client;client.serverName=name;
            bool launched=false;client.launchPromptModifier=[&]{launched=true;return true;};
            const auto reply=send(client,{ImageBridge::TargetImageInput,listed});
            check(reply.ok&&reply.count==3&&!launched,"running PromptModifier receives images without a launch");
            check(running.received.target==ImageBridge::TargetImageInput&&running.received.files==listed,"payload delivered intact");
            check(send(client,ImageBridge::commandRequest(ImageBridge::ActionClipboardHub)).ok&&running.received.action==ImageBridge::ActionClipboardHub,
                  "clipboard hub command delivered");
        }
        {
            // Not running: the client launches it, then retries until the bridge appears.
            std::unique_ptr<FakePromptModifier> started;
            PromptModifierBridgeClient client;client.serverName=name;
            client.launchPromptModifier=[&]{QTimer::singleShot(600,[&]{started=std::make_unique<FakePromptModifier>(name);});return true;};
            const auto reply=send(client,{ImageBridge::TargetImageViewer,{listed[0]}});
            check(reply.ok&&started&&started->received.files==QStringList{listed[0]},"client starts PromptModifier and retries");
        }
        {
            PromptModifierBridgeClient client;client.serverName=name;client.startupTimeoutMs=800;
            client.launchPromptModifier=[]{return false;};
            check(!send(client,{ImageBridge::TargetImageViewer,{listed[0]}}).ok,"missing PromptModifier reported");
        }
        std::cout<<"PASS: natural folder order, image filter, bridge protocol validation, delivery, launch and retry\n";
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
