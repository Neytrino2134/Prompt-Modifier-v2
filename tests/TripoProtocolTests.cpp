#include "services/TripoClient.h"
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QFile>
#include <QImage>
#include <QElapsedTimer>
#include <QThread>
#include <iostream>
#include <stdexcept>
using namespace Services;
static void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
static bool waitFor(const std::function<bool()>& done,int timeout=3000){QElapsedTimer t;t.start();while(!done() && t.elapsed()<timeout){QCoreApplication::processEvents(QEventLoop::AllEvents,10);QThread::msleep(2);}return done();}
struct Request {QByteArray method,path,body;QHash<QByteArray,QByteArray> headers;};
struct Response {QByteArray body;int code{200};QHash<QByteArray,QByteArray> headers;int delay{0};};
static Response json(const QJsonObject& o,int code=200){return {QJsonDocument(o).toJson(QJsonDocument::Compact),code};}
class Fixture {
public:
    QTcpServer server;QVector<Request> received;std::function<Response(const Request&)> handle;
    Fixture(){check(server.listen(QHostAddress::LocalHost,0),"fixture listen failed");QObject::connect(&server,&QTcpServer::newConnection,&server,[this]{while(auto* socket=server.nextPendingConnection()) {
        auto data=std::make_shared<QByteArray>();auto processed=std::make_shared<bool>(false);
        QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
        QObject::connect(socket,&QTcpSocket::readyRead,socket,[this,socket,data,processed]{
            data->append(socket->readAll());if(*processed)return;const auto end=data->indexOf("\r\n\r\n");if(end<0)return;
            auto lines=data->left(end).split('\n');Request r;auto first=lines.takeFirst().trimmed().split(' ');r.method=first.value(0);r.path=first.value(1);
            for(auto line:lines){int colon=line.indexOf(':');if(colon>0)r.headers[line.left(colon).trimmed().toLower()]=line.mid(colon+1).trimmed();}
            const int length=r.headers.value("content-length").toInt();if(data->size()<end+4+length)return;*processed=true;r.body=data->mid(end+4,length);received.push_back(r);
            auto response=handle?handle(r):json({{"error","unexpected request"}},404);QPointer<QTcpSocket> guard(socket);
            QTimer::singleShot(response.delay,socket,[guard,response]{if(!guard || guard->state()!=QAbstractSocket::ConnectedState)return;
                QByteArray bytes="HTTP/1.1 "+QByteArray::number(response.code)+" Fixture\r\nContent-Length: "+QByteArray::number(response.body.size())+"\r\nConnection: close\r\n";
                for(auto i=response.headers.begin();i!=response.headers.end();++i)bytes+=i.key()+": "+i.value()+"\r\n";
                guard->write(bytes+"\r\n"+response.body);guard->disconnectFromHost();});
        });
    }});}
    QUrl endpoint() const{return QUrl(QString("http://127.0.0.1:%1/").arg(server.serverPort()));}
    int count(const QByteArray& path)const{int n=0;for(const auto& r:received)if(r.path==path)++n;return n;}
};

int main(int argc,char** argv){QCoreApplication app(argc,argv);try {
    QTemporaryDir dir;QStringList paths;
    for(int i=0;i<4;++i){auto path=dir.filePath(QString::number(i)+".jpg");QImage image(8,8,QImage::Format_RGB32);image.fill(Qt::blue);check(image.save(path,"JPEG"),"fixture image write");paths<<path;}
    {
        Fixture fixture;int uploads=0,completed=0;bool success=false;TripoTaskResult result;QJsonObject payload;
        fixture.handle=[&](const Request& r){
            check(r.headers.value("authorization")=="Bearer fixture-key","Tripo authentication missing");
            if(r.path=="/upload"){check(r.body.toLower().contains("content-type: image/jpeg"),"JPEG mislabeled PNG");check(r.body.contains(QString("filename=\"%1.jpg\"").arg(uploads).toUtf8()),"view upload order changed");return json({{"code",0},{"data",QJsonObject{{"image_token",QString("token-%1").arg(uploads++)}}}});}
            if(r.method=="POST"){payload=QJsonDocument::fromJson(r.body).object();return json({{"code",0},{"data",QJsonObject{{"task_id","remote-1"}}}});}
            return json({{"code",0},{"data",QJsonObject{{"task_id","remote-1"},{"status","success"},{"output",QJsonObject{{"model","https://fixture.invalid/model.glb"},{"rendered_image","https://fixture.invalid/preview.png"}}}}}});
        };
        TripoClient client(fixture.endpoint().toString().chopped(1),"fixture-key",5,300);
        TripoGenerateRequest req;req.frontImagePath=paths[0];req.leftImagePath=paths[1];req.backImagePath=paths[2];req.rightImagePath=paths[3];
        auto id=client.startGeneration(req,{},[&](bool ok,const TripoTaskResult& r){++completed;success=ok;result=r;});
        check(!id.isEmpty() && id!="tripo_submitting","stable local task ID missing");
        check(waitFor([&]{return completed>0;}),"Tripo pipeline timed out");
        check(success && completed==1 && uploads==4 && result.taskId=="remote-1","four-view workflow failed");
        auto files=payload["files"].toArray();check(files.size()==4,"multiview payload omitted views");
        for(int i=0;i<4;++i)check(files[i].toObject()["file_token"]==QString("token-%1").arg(i),"multiview tokens swapped");
        client.cancelTask(id);check(completed==1,"completed job called twice");
    }
    {
        Fixture f;TripoClient client(f.endpoint().toString().chopped(1),"fixture-key",5,300);TripoGenerateRequest req;req.frontImagePath=paths[0];int calls=0;
        auto id=client.startGeneration(req,{},[&](bool ok,const TripoTaskResult& r){check(!ok && r.status=="cancelled","early cancellation status");++calls;});
        client.cancelTask(id);check(waitFor([&]{return calls==1;}),"early cancellation callback missing");QCoreApplication::processEvents();check(f.received.empty(),"early cancellation sent requests");
    }
    {
        Fixture f;TripoClient client(f.endpoint().toString().chopped(1),"fixture-key",5,300);TripoGenerateRequest req;req.frontImagePath=paths[0];req.rightImagePath=dir.filePath("missing.jpg");int calls=0;
        client.startGeneration(req,{},[&](bool ok,const TripoTaskResult& r){check(!ok && !r.errorMessage.isEmpty(),"missing view accepted");++calls;});
        check(waitFor([&]{return calls==1;}),"missing view did not finish");check(f.received.empty(),"preflight failure still uploaded");
    }
    for(int mode=0;mode<4;++mode){
        Fixture f;int calls=0;bool success=false;TripoTaskResult result;
        f.handle=[&](const Request& r){
            if(r.path=="/upload") {if(mode==0)return json({{"data",QJsonObject{{"image_token","fake"}}}});auto response=json({{"code",0},{"data",QJsonObject{{"image_token","fake"}}}});if(mode==1)response.delay=400;return response;}
            if(r.method=="POST")return json({{"code",0},{"data",QJsonObject{{"task_id","remote"}}}});
            return json({{"code",0},{"data",QJsonObject{{"task_id","remote"},{"status","success"}}}});
        };
        TripoClient client(f.endpoint().toString().chopped(1),"fixture-key",5,100);TripoGenerateRequest req;req.mode="image_to_3d";req.frontImagePath=paths[0];
        auto id=client.startGeneration(req,{},[&](bool ok,const TripoTaskResult& r){++calls;success=ok;result=r;});
        if(mode==3){check(waitFor([&]{return f.count("/upload")>0;}),"upload never began");client.cancelTask(id);}
        check(waitFor([&]{return calls==1;}),"failure workflow timed out");check(!success && !result.errorMessage.isEmpty(),"malformed/timeout/no-model/cancel succeeded");
        if(mode==0 || mode==1 || mode==3)check(f.count("/task")==0,"failed upload submitted generation");
    }
    std::cout<<"PASS: Tripo four views, upload MIME/order, stable IDs, cancellation, preflight, malformed response, timeout and missing model\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
