#include "services/BatchImageService.h"
#include "core/batch/BatchPrepareNodeState.h"
#include "services/Batch3DExecutionService.h"
#include "services/TripoClient.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QThread>
#include <QBuffer>
#include <QImage>
#include <QPointer>
#include <QDir>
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
static QVector<BatchImageItem> items(){QVector<BatchImageItem> list;for(int i=0;i<2;++i){BatchImageItem a;a.key=QString("key-%1").arg(i);a.frame=i*4+3;a.request.prompt="Fixture prompt";a.request.crop169=true;a.request.frame=a.frame;list<<a;}return list;}
static QJsonObject imageResponse(QSize size = {16, 12}, bool noisy = false) {
    QImage image(size, QImage::Format_RGB32);
    if (noisy) {
        QRandomGenerator random(1234);
        for (int y = 0; y < image.height(); ++y) {
            auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) row[x] = random.generate() | 0xff000000u;
        }
    } else {
        image.fill(Qt::blue);
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    check(image.save(&buffer, "PNG"), "fixture PNG encoding failed");
    const QJsonObject part{{"inlineData", QJsonObject{{"mimeType", "image/png"},
                                                     {"data", QString::fromLatin1(bytes.toBase64())}}}};
    const QJsonObject candidate{{"content", QJsonObject{{"parts", QJsonArray{part}}}}};
    return {{"candidates", QJsonArray{candidate}}};
}
static QJsonObject result(const QString& key){return {{"key",key},{"response",imageResponse()}};}
static BatchServiceOptions options(Fixture& f,const QString& path){BatchServiceOptions o;o.endpoint=f.endpoint();o.storagePath=path+"/journal.json";o.outputDirectory=path+"/outputs";o.apiKey=[]{return QString("fixture-key");};o.pollIntervalMs=10;o.timeoutMs=300;return o;}
static BatchImageJob job(BatchImageService& service,const QString& id){for(const auto& j:service.jobs())if(j.id==id)return j;throw std::runtime_error("job missing");}
static void awaitDone(BatchImageService& service,const QString& id){check(waitFor([&]{return BatchImageService::terminal(job(service,id).state);}),"batch did not finish");}
static void writeJournal(const QString& path,QJsonObject entry){QFile f(path);check(f.open(QIODevice::WriteOnly),"journal fixture write failed");f.write(QJsonDocument(QJsonObject{{"version",1},{"jobs",QJsonArray{entry}}}).toJson());}
static QJsonObject storedJob(QString state,QString remote="batches/resumed"){return {{"id","saved"},{"remoteName",remote},{"title","Saved"},{"state",state},{"document","canvas-1"},{"nodeId","42"},{"originToken","origin"},{"items",QJsonArray{QJsonObject{{"key","key-0"},{"frame",3},{"prompt","Saved prompt"},{"model","gemini-2.5-flash-image"},{"crop169",true}}}}};}
int main(int argc,char** argv){QCoreApplication app(argc,argv);QStandardPaths::setTestModeEnabled(true);try {
    {
        QTemporaryDir dir;Fixture f;GenerationQueue history(dir.path()+"/history.json");auto o=options(f,dir.path());o.historyQueue=&history;
        f.handle=[&](const Request& r){if(r.method=="POST")return json({{"name","batches/inline"}});
            return json({{"metadata",QJsonObject{{"state","BATCH_STATE_SUCCEEDED"}}},{"response",QJsonObject{{"inlinedResponses",QJsonObject{{"inlinedResponses",QJsonArray{result("key-1"),result("key-0")}}}}}}});};
        BatchImageService service(o);int delivered=0;QObject::connect(&service,&BatchImageService::itemFinished,[&](auto,int,auto,auto){++delivered;});
        const auto id=service.submit(items(),"Inline","canvas-1",42,"origin");awaitDone(service,id);auto j=job(service,id);
        if (j.state != "BATCH_STATE_SUCCEEDED" || delivered != 2) {
            std::cerr << j.state.toStdString() << ": " << j.error.toStdString() << " (delivered " << delivered << ")\n";
            for (const auto& item : j.items) std::cerr << item.key.toStdString() << ": " << item.error.toStdString() << '\n';
        }
        check(j.state=="BATCH_STATE_SUCCEEDED" && delivered==2,"current state or nested inline result not recognized");
        check(QImage(j.items[1].output).text("frame")=="8" && QImage(j.items[0].output).size()==QSize(16,9),"key mapping, frame metadata or crop lost");
        check(waitFor([&]{return history.history().size()==2;}),"Batch history not recorded");check(history.history().first().owner=="canvas-1:42","history provenance lost");
        const auto payload=QJsonDocument::fromJson(f.received.first().body).object()["batch"].toObject();check(payload["displayName"].toString().endsWith(" Inline") && payload.contains("inputConfig"),"REST payload does not use canonical fields");
        check(f.received.first().headers.value("x-goog-api-key")=="fixture-key","authentication header missing");
        service.refresh();check(delivered==2 && f.count("/v1beta/batches/inline")==1,"terminal Batch fetched twice");
    }
    {
        QTemporaryDir dir;
        Fixture fixture;
        GenerationQueue history(dir.filePath("history.json"));
        history.setConcurrency(1);
        const auto running = history.enqueue({}, [](auto) { return GenerationQueue::Cancel{}; });
        check(waitFor([&] { return history.tasks().first().state == TaskState::Running; }), "queue fixture did not start");
        auto options = ::options(fixture, dir.path());
        options.historyQueue = &history;
        options.timeoutMs = 5000;
        auto pending = storedJob("BATCH_STATE_PENDING", "batches/twenty");
        QJsonArray requests, replies;
        const auto image = imageResponse({512, 512}, true);
        for (int frame = 0; frame < 20; ++frame) {
            const auto key = QString("frame-%1").arg(frame);
            requests.append(QJsonObject{{"key", key}, {"frame", frame}, {"prompt", "Fixture"}});
            replies.prepend(QJsonObject{{"key", key}, {"response", image}});
        }
        pending["items"] = requests;
        writeJournal(options.storagePath, pending);
        const auto response = json({{"done", true}, {"response", QJsonObject{{"inlinedResponses", replies}}}});
        fixture.handle = [response](const Request&) { return response; };
        BatchImageService service(options);
        int changes = 0, ticksWhileProcessing = 0, delivered = 0;
        QObject::connect(&history, &GenerationQueue::changed, [&] { ++changes; });
        QObject::connect(&service, &BatchImageService::itemFinished, [&](auto, int, auto, auto) { ++delivered; });
        QTimer heartbeat;
        QObject::connect(&heartbeat, &QTimer::timeout, [&] {
            if (job(service, "saved").state == "Processing results") ++ticksWhileProcessing;
        });
        heartbeat.start(1);
        check(waitFor([&] { return BatchImageService::terminal(job(service, "saved").state); }, 12000),
              "twenty-frame Batch did not finish");
        check(ticksWhileProcessing > 0, "event loop did not tick while saving twenty images");
        std::cout << "20 images, " << response.body.size() << " response bytes, "
                  << ticksWhileProcessing << " event loop ticks while processing\n";
        check(delivered == 20 && changes == 1 && history.history().size() == 20,
              "twenty Batch results did not reach history in one update");
        const auto completed = job(service, "saved");
        check(completed.state == "BATCH_STATE_SUCCEEDED" && history.tasks().first().id == running &&
              history.tasks().first().state == TaskState::Running, "Batch history used the generation queue slot");
        for (const auto& item : completed.items)
            check(QImage(item.output).text("frame").toInt() == item.frame + 1, "out-of-order Batch result was mapped incorrectly");
    }
    {
        QTemporaryDir dir;
        Fixture fixture;
        auto opts = options(fixture, dir.path());
        BatchImageService service(opts);
        const auto id = service.submit(items(), "Cancel preparation");
        service.cancel(id);
        awaitDone(service, id);
        check(job(service, id).state == "BATCH_STATE_CANCELLED" && fixture.received.isEmpty(),
              "cancelled preparation submitted remote work");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());o.inlineLimit=1;
        f.handle=[&](const Request& r){if(r.path=="/upload/v1beta/files"){auto response=json({});response.headers["X-Goog-Upload-URL"]=f.endpoint().resolved(QUrl("session")).toEncoded();return response;}
            if(r.path=="/session")return json({{"file",QJsonObject{{"name","files/input"}}}});
            if(r.method=="POST")return json({{"name","batches/file"}});
            if(r.path.startsWith("/download/"))return Response{QJsonDocument(result("key-1")).toJson(QJsonDocument::Compact)+"\n"+QJsonDocument(result("key-0")).toJson(QJsonDocument::Compact)+"\n"};
            return json({{"metadata",QJsonObject{{"state","BATCH_STATE_SUCCEEDED"}}},{"response",QJsonObject{{"responsesFile","files/results"}}}});};
        BatchImageService service(o);const auto id=service.submit(items(),"File");awaitDone(service,id);if(job(service,id).state!="BATCH_STATE_SUCCEEDED"){std::cerr<<job(service,id).state.toStdString()<<": "<<job(service,id).error.toStdString()<<"\n";for(const auto& r:f.received)std::cerr<<r.method.constData()<<" "<<r.path.constData()<<"\n";}check(job(service,id).state=="BATCH_STATE_SUCCEEDED","file Batch failed");
        check(f.count("/upload/v1beta/files")==1 && f.count("/session")==1,"resumable upload phases missing");
        for(const auto& r:f.received)if(r.path=="/session"){check(r.headers.value("x-goog-upload-command")=="upload, finalize","upload finalization header wrong");check(r.body.split('\n').size()==3,"JSONL requests incomplete");}
        check(QDir(dir.path()+"/batch-inputs").entryList(QDir::Files).isEmpty(),"upload spool not removed");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());writeJournal(o.storagePath,storedJob("Retrieving results"));auto saved=storedJob("Retrieving results");saved["resultFile"]="files/results";writeJournal(o.storagePath,saved);
        int attempts=0;f.handle=[&](const Request&){if(++attempts==1)return json({{"error",QJsonObject{{"message","temporary"}}}},503);return Response{QJsonDocument(imageResponse()).toJson(QJsonDocument::Compact)+"\n"};};
        BatchImageService service(o);awaitDone(service,"saved");auto j=job(service,"saved");check(j.state=="BATCH_STATE_SUCCEEDED" && attempts==2,"restart retrieval or backoff retry failed");
        check(QImage(j.items.first().output).text("prompt")=="Saved prompt" && QImage(j.items.first().output).size()==QSize(16,9),"restart output settings lost");
        check(f.count("/v1beta/batches/resumed")==0,"restart needlessly repeated completed poll");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());auto saved=storedJob("JOB_STATE_PENDING");auto second=saved["items"].toArray();second.append(QJsonObject{{"key","key-1"},{"frame",7},{"prompt","Second"},{"model","gemini-2.5-flash-image"}});saved["items"]=second;writeJournal(o.storagePath,saved);
        f.handle=[](const Request&){return json({{"done",true},{"response",QJsonObject{{"inlinedResponses",QJsonArray{imageResponse(),QJsonObject{{"code",8},{"message","Frame rejected"}}}}}}});};
        BatchImageService service(o);awaitDone(service,"saved");const auto j=job(service,"saved");check(j.state=="BATCH_STATE_FAILED" && !j.items[0].output.isEmpty() && j.items[1].error=="Frame rejected","partial results or raw ordered responses lost");check(!j.error.isEmpty(),"partial failure summary missing");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());f.handle=[](const Request& r){if(r.method=="POST")return json({{"name","batches/duplicates"}});return json({{"done",true},{"response",QJsonObject{{"inlinedResponses",QJsonArray{result("key-0"),result("key-0")}}}}});};
        BatchImageService service(o);const auto id=service.submit(items(),"Duplicates");awaitDone(service,id);check(job(service,id).items[0].error.contains("Duplicate") && job(service,id).items[1].output.isEmpty(),"duplicate/missing keys incorrectly assigned outputs");
    }
    for(bool finalize:{false,true}) {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());o.inlineLimit=1;
        f.handle=[&](const Request& r){auto response=json({});if(r.path=="/upload/v1beta/files"){response.headers["X-Goog-Upload-URL"]=f.endpoint().resolved(QUrl("session")).toEncoded();if(!finalize)response.delay=200;}else{response=json({{"file",QJsonObject{{"name","files/input"}}}});response.delay=200;}return response;};
        BatchImageService service(o);const auto id=service.submit(items(),"Cancel upload");check(waitFor([&]{return f.count(finalize?"/session":"/upload/v1beta/files")>0;}),"upload phase never reached");service.cancel(id);awaitDone(service,id);
        check(job(service,id).state=="BATCH_STATE_CANCELLED","upload cancellation failed");check(waitFor([&]{return QDir(dir.path()+"/batch-inputs").entryList(QDir::Files).isEmpty();}),"cancelled spool left behind");
        for(const auto& r:f.received)check(!r.path.contains("batchGenerateContent"),"cancelled upload created remote generation");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());
        f.handle=[](const Request& r){if(r.path.contains("batchGenerateContent")){auto response=json({{"name","batches/cancelling"}});response.delay=40;return response;}if(r.path.endsWith(":cancel"))return json({});return json({{"done",true},{"error",QJsonObject{{"code",1},{"message","Cancelled"}}}});};
        BatchImageService service(o);const auto id=service.submit(items(),"Cancel creation");
        check(waitFor([&]{return !f.received.isEmpty();}), "creation request never started");
        service.cancel(id);check(!BatchImageService::terminal(job(service,id).state),"creation cancel prematurely assumed remote cancelled");awaitDone(service,id);
        check(job(service,id).state=="BATCH_STATE_CANCELLED" && f.count("/v1beta/batches/cancelling:cancel")==1,"creation acknowledgement/cancel/status not followed");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());writeJournal(o.storagePath,storedJob("BATCH_STATE_RUNNING"));
        f.handle=[](const Request& r){if(r.path.endsWith(":cancel"))return json({});auto response=json({{"metadata",QJsonObject{{"state","BATCH_STATE_PENDING"}}}});response.delay=100;return response;};
        BatchImageService service(o);check(waitFor([&]{return f.count("/v1beta/batches/resumed")==1;}),"busy poll not reached");service.cancel("saved");check(waitFor([&]{return f.count("/v1beta/batches/resumed:cancel")==1;}),"busy poll blocked cancellation");
        check(job(service,"saved").state=="Cancel requested","cancel response was mistaken for confirmed cancellation");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());writeJournal(o.storagePath,storedJob("Submitting",""));BatchImageService service(o);
        check(job(service,"saved").state=="Interrupted" && f.received.isEmpty(),"ambiguous submission repeated on restart");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());writeJournal(o.storagePath,storedJob("BATCH_STATE_PENDING"));int attempts=0;
        f.handle=[&](const Request&){if(++attempts==1)return json({{"error",QJsonObject{{"message","Rate limit"}}}},429);if(attempts==2)return json({{"metadata",QJsonObject{{"state","BATCH_STATE_RUNNING"}}}});return json({{"done",true},{"metadata",QJsonObject{{"state","FUTURE_STATE"}}},{"response",QJsonObject{{"inlinedResponses",QJsonArray{result("key-0")}}}}});};
        BatchImageService service(o);awaitDone(service,"saved");check(job(service,"saved").state=="BATCH_STATE_SUCCEEDED" && attempts==3,"429 retry, running state or done flag failed");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());o.timeoutMs=40;writeJournal(o.storagePath,storedJob("BATCH_STATE_PENDING"));int attempts=0;
        f.handle=[&](const Request&){auto response=json({{"done",true},{"response",QJsonObject{{"inlinedResponses",QJsonArray{result("key-0")}}}}});if(++attempts==1)response.delay=500;return response;};
        BatchImageService service(o);awaitDone(service,"saved");check(job(service,"saved").state=="BATCH_STATE_SUCCEEDED" && attempts==2,"timeout failed to retry read-only poll");
    }
    for(int variant:{0,1,2}) {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());auto saved=storedJob("Retrieving results");saved["resultFile"]="files/results";writeJournal(o.storagePath,saved);if(variant==2)o.fileLimit=32;
        f.handle=[variant](const Request&){if(variant==0)return Response{QByteArray("not json\n")};if(variant==1)return json({{"error",QJsonObject{{"message","Permission denied"}}}},403);return Response{QByteArray(256,'x')};};
        BatchImageService service(o);awaitDone(service,"saved");check(job(service,"saved").state=="BATCH_STATE_FAILED" && job(service,"saved").items.first().output.isEmpty(),"invalid/denied/oversized result accepted");check(f.received.size()==1,"permanent result error was retried");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());o.inlineLimit=1;
        f.handle=[](const Request&){auto response=json({});response.headers["X-Goog-Upload-URL"]="https://foreign.invalid/session";return response;};
        BatchImageService service(o);const auto id=service.submit(items(),"Unsafe session");awaitDone(service,id);check(job(service,id).state=="Submission failed" && f.received.size()==1,"foreign upload session accepted");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());o.inlineLimit=1;o.fileLimit=1;BatchImageService service(o);int finished=0;QObject::connect(&service,&BatchImageService::jobFinished,[&](auto,bool){++finished;});
        const auto id=service.submit(items(),"Preflight failure");check(waitFor([&]{return finished==1;}),"synchronous submission failure missed completion subscriber");check(job(service,id).state=="Submission failed" && f.received.isEmpty(),"oversized input reached network");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());auto saved=storedJob("Cancel requested");saved["cancelRequested"]=true;writeJournal(o.storagePath,saved);
        f.handle=[](const Request& r){if(r.path.endsWith(":cancel"))return json({});return json({{"done",true},{"error",QJsonObject{{"code",1},{"message","Cancelled"}}}});};
        BatchImageService service(o);awaitDone(service,"saved");check(job(service,"saved").state=="BATCH_STATE_CANCELLED" && f.count("/v1beta/batches/resumed:cancel")==1,"cancel request did not survive restart");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());o.inlineLimit=1;
        f.handle=[&](const Request&){auto response=json({});response.delay=500;response.headers["X-Goog-Upload-URL"]=f.endpoint().resolved(QUrl("session")).toEncoded();return response;};
        auto service=std::make_unique<BatchImageService>(o);service->submit(items(),"Close during upload");check(waitFor([&]{return !f.received.isEmpty();}),"upload not started before shutdown");service.reset();check(QDir(dir.path()+"/batch-inputs").entryList(QDir::Files).isEmpty(),"shutdown leaked upload spool");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());QFile damaged(o.storagePath);damaged.open(QIODevice::WriteOnly);damaged.write("{damaged-journal");damaged.close();o.apiKey=[]{return QString{};};
        BatchImageService service(o);service.submit(items(),"Preserve corrupted journal");const auto backups=QDir(dir.path()).entryList({"journal.json.corrupt-*"},QDir::Files);check(backups.size()==1,"corrupt journal overwritten without backup");
        QFile backup(dir.path()+"/"+backups.first());backup.open(QIODevice::ReadOnly);check(backup.readAll()=="{damaged-journal","corrupt journal backup modified original bytes");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());f.handle=[](const Request&){return json({});};BatchImageService service(o);const auto id=service.submit(items(),"Missing acknowledgement");awaitDone(service,id);service.refresh();check(job(service,id).state=="Interrupted" && f.received.size()==1,"missing acknowledgement was retried or misreported");
    }
    {
        QTemporaryDir dir;Fixture f;auto o=options(f,dir.path());QFile blocked(dir.path()+"/blocked");blocked.open(QIODevice::WriteOnly);blocked.write("file");blocked.close();o.storagePath=dir.path()+"/blocked/journal.json";
        BatchImageService service(o);int errors=0;QObject::connect(&service,&BatchImageService::storageError,[&](auto){++errors;});const auto id=service.submit(items(),"Unwritable journal");awaitDone(service,id);check(job(service,id).state=="Submission failed" && errors==1 && f.received.isEmpty(),"paid request submitted without durable journal");
    }
    {
        QTemporaryDir dir;
        QString frontPath = dir.filePath("front.png");
        QImage dummy(32, 32, QImage::Format_RGB32);
        dummy.fill(Qt::red);
        check(dummy.save(frontPath, "PNG"), "failed to save dummy front image");

        Core::Batch::BatchPreparePack p;
        p.id = "p-1";
        p.name = "CyberSamurai";
        p.views.front = frontPath;

        QString zipPath = dir.filePath("export.zip");
        QString err;
        check(Services::Batch3DExecutionService::exportBatchPacksZip({p}, "SamuraiAsset", zipPath, &err), "exportBatchPacksZip failed");
        check(QFile::exists(zipPath), "ZIP archive file not created");
        check(QFileInfo(zipPath).size() > 64, "ZIP archive file is suspiciously small");

        QString emptyErr;
        check(!Services::Batch3DExecutionService::exportBatchPacksZip({}, "Empty", zipPath, &emptyErr), "empty packs must fail export");
    }
    // Real dispatcher lifecycle against an isolated HTTP server: no cloud credentials.
    {
        QTemporaryDir files;const auto view=files.filePath("view.png");QImage image(24,24,QImage::Format_RGB32);image.fill(Qt::green);check(image.save(view),"batch view write");
        Fixture f;int submitted=0,uploads=0;bool finish=false,failThird=true;
        f.handle=[&](const Request& r){
            if(r.path=="/upload"){
                const int start=r.body.indexOf(QByteArray::fromHex("89504e470d0a1a0a"));check(start>=0,"snapshot upload PNG missing");
                const auto input=QImage::fromData(r.body.mid(start));check(!input.isNull(),"snapshot upload malformed");
                if(uploads++<2)check(input.pixelColor(0,0)==QColor(Qt::green),"queued original changed after admission");
                return json({{"code",0},{"data",QJsonObject{{"image_token","view-token"}}}});
            }
            if(r.method=="POST")return json({{"code",0},{"data",QJsonObject{{"task_id",QString("batch-%1").arg(++submitted)}}}});
            const auto id=QString::fromUtf8(r.path.split('/').last());
            return json({{"code",0},{"data",QJsonObject{{"task_id",id},{"status",finish?(failThird && id=="batch-3"?"failed":"success"):"running"},{"progress",25},{"output",QJsonObject{{"model","https://fixture.invalid/model.glb"}}}}}});
        };
        TripoClient client(f.endpoint().toString().chopped(1),"fixture-key",5,300);Batch3DExecutionService batch(client);
        Core::Batch::BatchPrepareNodeState state,saved;for(int i=0;i<3;++i){Core::Batch::BatchPreparePack p;p.id=QString::number(i);p.name=p.id;p.views.front=view;state.packs.push_back(p);}
        int completions=0;QString error;auto changed=[&](const auto& current){saved=current;};
        check(batch.startBatch(state,{}, {},[&](int,int){++completions;},&error,changed,"batch-fixture"),"batch start");
        image.fill(Qt::red);check(image.save(view),"source mutation fixture");
        check(waitFor([&]{return submitted==2 && !saved.packs[1].taskId.isEmpty();}),"two slots did not start");
        check(submitted==2 && saved.packs[2].taskId.isEmpty(),"concurrency bound violated");
        batch.cancelBatch();QCoreApplication::processEvents();
        check(!batch.isRunning() && completions==1 && submitted==2,"stop dispatched queued pack or completed twice");
        check(saved.packs[0].status=="interrupted" && !saved.packs[0].taskId.isEmpty(),"stop lost durable remote identity");
        Core::Batch::BatchPrepareNodeState checkpoint;
        check(batch.loadCheckpoint("batch-fixture",&checkpoint,&error) && checkpoint.packs[0].taskId==saved.packs[0].taskId && !checkpoint.isBatchRunning,"durable checkpoint lost remote IDs");
        finish=true;
        check(batch.startBatch(saved,{}, {},[&](int,int){++completions;},&error,changed),"resume failed");
        check(waitFor([&]{return completions==2;}),"resume did not finish");
        check(submitted==3 && saved.batchProgressCompleted==3 && saved.batchProgressPercent==100,"resume re-submitted existing remote tasks");
        check(saved.packs[2].status=="failed","partial batch failure not retained");
        const auto firstTask=saved.packs[0].taskId,secondTask=saved.packs[1].taskId;
        failThird=false;check(batch.startBatch(saved,{}, {},[&](int,int){++completions;},&error,changed),"failed-pack retry");
        check(waitFor([&]{return completions==3;}),"failed-pack retry timeout");
        check(submitted==4 && saved.packs[0].taskId==firstTask && saved.packs[1].taskId==secondTask,"retry regenerated successful packs");
        check(!batch.startBatch(saved,{}, {},{},&error),"completed packs were submitted twice");
        // Muted views are absent from ZIP; failures cannot replace an existing archive.
        auto pack=saved.packs.front();pack.views.left=view;pack.mutedViews.left=true;
        const auto zip=files.filePath("views.zip");check(Batch3DExecutionService::exportBatchPacksZip({pack},"asset",zip,&error),"view ZIP");
        QFile archive(zip);check(archive.open(QIODevice::ReadOnly),"ZIP read");const auto bytes=archive.readAll();archive.close();
        check(bytes.contains("Pack_1_0/front.png") && !bytes.contains("/left.png"),"ZIP layout or mute mismatch");
        pack.views.front=files.filePath("missing.png");check(!Batch3DExecutionService::exportBatchPacksZip({pack},"asset",zip,&error),"missing ZIP source accepted");
        archive.open(QIODevice::ReadOnly);check(archive.readAll()==bytes,"failed export replaced previous ZIP");
    }
    std::cout<<"PASS: inline and file HTTP protocol, key/order matching, resume/retry, partial errors, upload/creation/busy cancellation, no paid submission replay\n";return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
