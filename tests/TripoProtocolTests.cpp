#include "services/TripoClient.h"
#include "services/GlbModelLoader.h"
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
    {
        // 1. Procedural mesh generation tests
        auto cube = GlbModelLoader::createCubeMesh();
        check(cube != nullptr, "GlbModelLoader::createCubeMesh returned null");
        check(cube->vertices.size() == 24, "cube vertices count mismatch");
        check(cube->triangles.size() == 12, "cube triangles count mismatch");
        check(cube->boundingRadius > 0.8f && cube->boundingRadius < 1.2f, "cube bounding radius not normalized");

        auto gem = GlbModelLoader::createGemMesh();
        check(gem != nullptr, "GlbModelLoader::createGemMesh returned null");
        check(gem->vertices.size() == 10, "gem vertices count mismatch");
        check(gem->triangles.size() == 16, "gem triangles count mismatch");
        check(gem->boundingRadius > 0.8f && gem->boundingRadius < 1.2f, "gem bounding radius not normalized");

        // 2. Software 3D rasterization to QImage tests
        const QColor bgColor("#1e293b");
        GlbRenderOptions opt;
        opt.width = 160;
        opt.height = 160;
        opt.yaw = 30.0f;
        opt.pitch = 20.0f;
        opt.distance = 2.5f;
        opt.wireframe = false;
        opt.backgroundColor = bgColor;
        QImage rendered = GlbModelLoader::renderMesh(*cube, opt);
        check(!rendered.isNull(), "rendered cube image is null");
        check(rendered.width() == 160 && rendered.height() == 160, "rendered image dimensions mismatch");

        // Verify that rasterization drew geometry (not all background pixels)
        bool foundGeometryPixel = false;
        const QRgb bgRgb = bgColor.rgb();
        for (int y = 0; y < rendered.height() && !foundGeometryPixel; ++y) {
            const QRgb* scanline = reinterpret_cast<const QRgb*>(rendered.constScanLine(y));
            for (int x = 0; x < rendered.width(); ++x) {
                if (scanline[x] != bgRgb) {
                    foundGeometryPixel = true;
                    break;
                }
            }
        }
        check(foundGeometryPixel, "rendered 3D image contained only background pixels");

        // Wireframe rendering test
        GlbRenderOptions wireOpt;
        wireOpt.width = 120;
        wireOpt.height = 120;
        wireOpt.yaw = 45.0f;
        wireOpt.pitch = 15.0f;
        wireOpt.distance = 2.2f;
        wireOpt.wireframe = true;
        wireOpt.backgroundColor = QColor("#000000");
        QImage wire = GlbModelLoader::renderMesh(*gem, wireOpt);
        check(!wire.isNull() && wire.width() == 120 && wire.height() == 120, "wireframe render failed");

        // 3. Cache & builtin samples
        auto cachedCube = GlbModelLoader::instance().loadModel("cube");
        check(cachedCube != nullptr && cachedCube->triangles.size() == 12, "loadModel('cube') sample failed");
        auto cachedGem = GlbModelLoader::instance().loadModel("gem");
        check(cachedGem != nullptr && cachedGem->triangles.size() == 16, "loadModel('gem') sample failed");

        // 4. Corrupted file resilience test
        QString corruptPath = dir.filePath("corrupt.glb");
        QFile corruptFile(corruptPath);
        check(corruptFile.open(QIODevice::WriteOnly), "failed to open corrupt file for write");
        corruptFile.write("NOT_A_VALID_GLB_HEADER_12345678");
        corruptFile.close();
        auto fallbackMesh = GlbModelLoader::instance().loadModel(corruptPath);
        check(fallbackMesh != nullptr && !fallbackMesh->triangles.empty(), "corrupt GLB did not return safe fallback mesh");

        // 5. Valid binary glTF (GLB) file parser test
        // Construct a minimal valid GLB containing a single triangle
        QByteArray jsonChunk = R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],"accessors":[{"bufferView":0,"byteOffset":0,"componentType":5126,"count":3,"type":"VEC3"},{"bufferView":1,"byteOffset":0,"componentType":5123,"count":3,"type":"SCALAR"}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],"buffers":[{"byteLength":44}]})";
        while (jsonChunk.size() % 4 != 0) jsonChunk.append(' '); // 4-byte align JSON chunk

        QByteArray binChunk;
        // 3 vertices: (0, 0.5, 0), (-0.5, -0.5, 0), (0.5, -0.5, 0)
        float triVerts[9] = { 0.0f, 0.5f, 0.0f,  -0.5f, -0.5f, 0.0f,  0.5f, -0.5f, 0.0f };
        binChunk.append(reinterpret_cast<const char*>(triVerts), sizeof(triVerts));
        // 3 indices: 0, 1, 2
        uint16_t triIndices[3] = { 0, 1, 2 };
        binChunk.append(reinterpret_cast<const char*>(triIndices), sizeof(triIndices));
        while (binChunk.size() % 4 != 0) binChunk.append('\0'); // 4-byte align BIN chunk

        const uint32_t totalLength = 12 + 8 + jsonChunk.size() + 8 + binChunk.size();
        QByteArray glbBytes;
        QDataStream s(&glbBytes, QIODevice::WriteOnly);
        s.setByteOrder(QDataStream::LittleEndian);
        s << static_cast<uint32_t>(0x46546C67); // magic: "glTF"
        s << static_cast<uint32_t>(2);          // version: 2
        s << static_cast<uint32_t>(totalLength);

        // JSON chunk header
        s << static_cast<uint32_t>(jsonChunk.size());
        s << static_cast<uint32_t>(0x4E4F534A); // type: "JSON"
        glbBytes.append(jsonChunk);

        // BIN chunk header
        QByteArray binHeader;
        QDataStream bs(&binHeader, QIODevice::WriteOnly);
        bs.setByteOrder(QDataStream::LittleEndian);
        bs << static_cast<uint32_t>(binChunk.size());
        bs << static_cast<uint32_t>(0x004E4942); // type: "BIN\0"
        glbBytes.append(binHeader);
        glbBytes.append(binChunk);

        QString validGlbPath = dir.filePath("test_triangle.glb");
        QFile glbFile(validGlbPath);
        check(glbFile.open(QIODevice::WriteOnly), "failed to open test_triangle.glb for write");
        glbFile.write(glbBytes);
        glbFile.close();

        auto parsedMesh = GlbModelLoader::instance().loadModel(validGlbPath);
        check(parsedMesh != nullptr, "parsed valid GLB returned null");
        check(parsedMesh->vertices.size() == 3, "parsed GLB vertices count != 3");
        check(parsedMesh->triangles.size() == 1, "parsed GLB triangles count != 1");
        check(parsedMesh->boundingRadius > 0.0f, "parsed GLB boundingRadius <= 0");
    }
    std::cout<<"PASS: Tripo four views, upload MIME/order, stable IDs, cancellation, preflight, malformed response, timeout, GlbModelLoader procedural/render/parse/cache\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
