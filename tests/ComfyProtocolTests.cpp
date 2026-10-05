#include "services/ComfyClient.h"
#include "services/ComfyWorkflow.h"
#include "services/ComfyImageProvider.h"
#include "core/execution/PortValue.h"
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
#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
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

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir;check(dir.isValid(),"temp directory");
        QJsonObject graph{{"470",QJsonObject{{"class_type","LoadImage"},{"inputs",QJsonObject{{"image","a.png"}}}}},
            {"459:474",QJsonObject{{"class_type","Edit"},{"inputs",QJsonObject{{"images.image_1",QJsonArray{"470",0}},{"prompt","edit"}}}}},
            {"461",QJsonObject{{"class_type","SaveImageAdvanced"},{"inputs",QJsonObject{{"images",QJsonArray{"459:474",0}}}}}}};
        QString error;QJsonObject parsed;
        check(ComfyWorkflow::validate(graph,&error),"nested IDs/dotted inputs");
        check(!ComfyWorkflow::parseApi("{\"version\":0.4,\"nodes\":[]}",&parsed,&error),"UI JSON must not be submitted");
        auto bound=graph;check(ComfyWorkflow::bind(&bound,{"459:474","prompt"},"new prompt",&error),"literal binding");
        check(!ComfyWorkflow::bind(&bound,{"459:474","images.image_1"},"oops",&error),"binding must not sever graph");
        auto invalid=graph;auto n=invalid["470"].toObject();n["inputs"]=QJsonObject{{"image",QJsonArray{"461",0}}};invalid["470"]=n;
        check(!ComfyWorkflow::validate(invalid,&error),"cycle rejection");
        QFile api(QString(PM_SOURCE_ROOT)+"/WorFlows/image_qwen_image_2_1_image_edit_API.json");check(api.open(QIODevice::ReadOnly),"Qwen fixture exists");
        check(ComfyWorkflow::parseApi(api.readAll(),&parsed,&error) && parsed.size()==19,"real Qwen API export parsed without losing nested IDs");
        const auto parsedClasses = ComfyWorkflow::classes(parsed);
        check(parsedClasses.contains("SaveImageAdvanced"), "Qwen classes contain SaveImageAdvanced");

        QImage image(3,4,QImage::Format_RGB32);image.fill(Qt::blue);QByteArray original;QBuffer buffer(&original);buffer.open(QIODevice::WriteOnly);check(image.save(&buffer,"PNG"),"PNG fixture");
        AssetRef asset;AssetStore store(dir.filePath("assets"));check(store.writeImage(original,&asset,&error),"asset write");
        check(asset.id.size()==64 && asset.mime=="image/png" && asset.dimensions==QSize(3,4) && asset.bytes==original.size(),"asset identity and dimensions");
        check(!store.writeImage("broken",&asset,&error),"corrupt asset rejected");
        const auto value=PortValue::images({"C:/one;image.png","","C:/other.png"});check(value.imagePaths().size()==3 && value.imagePaths()[0]=="C:/one;image.png" && value.imagePaths()[1].isEmpty(),"ordered sparse image values");
        Fixture server;QString remote;bool ready=false,remoteStopped=true;int views=0;
        server.handle=[&](const Request& r)->Response {
            if(r.path=="/system_stats")return json({{"system",QJsonObject{{"comfyui_version","0.38.0"}}}});
            if(r.path.startsWith("/api/jobs/") && r.method=="GET")return json({{"error","Job not found"}},404);
            if(r.path=="/prompt"){auto body=QJsonDocument::fromJson(r.body).object();remote=body["prompt_id"].toString();check(body["prompt"].toObject()==graph,"snapshot preserved");return json({{"prompt_id",remote}});}
            if(r.path.startsWith("/history/")) {
                if(!ready)return json({});
                const QJsonArray descriptors{QJsonObject{{"filename","../foreign.png"},{"type","output"},{"subfolder","nested"}},QJsonObject{{"filename","second.png"},{"type","output"},{"subfolder",""}}};
                const QJsonObject outputs{{"461",QJsonObject{{"images",descriptors}}}};
                const QJsonObject status{{"completed",true},{"status_str","success"}};
                return json({{remote,QJsonObject{{"status",status},{"outputs",outputs}}}});
            }
            if(r.path.startsWith("/view?")){++views;check(r.path.contains("type=output"),"descriptor type passed");return {original};}
            if(r.path.startsWith("/api/jobs/") && r.path.endsWith("/cancel"))return json({{"cancelled",true}});
            if(r.path=="/queue")return json({{"queue_running",remoteStopped?QJsonArray{}:QJsonArray{QJsonArray{0,remote}}},{"queue_pending",QJsonArray{}}});
            return json({{"error","unexpected"}},404);
        };
        ComfyOptions options;options.endpoint=server.endpoint();options.journalPath=dir.filePath("jobs.json");options.outputDirectory=dir.filePath("originals");options.pollIntervalMs=20;
        {
            ComfyClient client(options);bool inspected=false;client.inspect([&](bool ok,const QJsonObject&,const QString&){check(ok,"inspect");inspected=true;});check(waitFor([&]{return inspected;}),"inspect completed");
            const auto id=client.submit(graph,{"461"},&error);check(!id.isEmpty(),"submission accepted locally");
            check(waitFor([&]{return client.jobs()[id].state=="QueuedRemote";}),"remote acknowledgement");
            check(!client.cancel(QUuid::createUuid().toString(QUuid::WithoutBraces)),"foreign task cancellation denied");
            ready=true;check(waitFor([&]{return client.jobs()[id].state=="Completed";}),"completion plus retrieval");
            check(client.jobs()[id].files.size()==2 && views==2,"all selected images retrieved");
            check(client.jobs()[id].artifacts.size()==2 && client.jobs()[id].artifacts[1].nodeId=="461" && client.jobs()[id].artifacts[1].imageIndex==1,"named output identity retained");
            for(auto path:client.jobs()[id].files){check(path.startsWith(options.outputDirectory),"server path cannot escape output directory");QFile file(path);check(file.open(QIODevice::ReadOnly) && file.readAll()==original,"original bytes retained");}
            check(server.count("/prompt")==1,"one POST per submission");
        }
        {
            ComfyClient restored(options);check(restored.jobs()[remote].state=="Completed","completed journal restart");check(!restored.resume(remote),"no resubmit of completed task");check(restored.jobs()[remote].artifacts.size()==2,"typed artifacts survive restart");
        }
        {
            ready=false;options.journalPath=dir.filePath("cancel.json");ComfyClient client(options);bool inspected=false;
            client.inspect([&](bool ok,const QJsonObject&,const QString&){check(ok,"cancel capability inspect");inspected=true;});check(waitFor([&]{return inspected;}),"cancel inspect");
            auto id=client.submit(graph,{"461"},&error);check(waitFor([&]{return client.jobs()[id].state=="QueuedRemote";}),"queued task");
            check(client.cancel(id),"owned cancellation dispatched");check(waitFor([&]{return client.jobs()[id].state=="Cancelled";}),"scoped acknowledgement");
            bool destructive=false;for(const auto& request:server.received)if(request.method=="POST" && (request.path=="/interrupt" || request.path=="/queue"))destructive=true;
            check(!destructive,"no global cancellation");
        }
        {
            ready=false;remoteStopped=false;options.journalPath=dir.filePath("adapter.json");
            GenerationQueue queue(dir.filePath("adapter-queue.json"));queue.setConcurrency(2);queue.setResourceConcurrency("gpu",1);
            ImageExecutionService service(queue);ComfyImageProvider provider(options);provider.attach(service,"comfy-test","gpu");
            ImageRequest request;request.provider="comfy-test";request.owner="tab:42";request.generationToken="origin-token";request.frame=7;
            request.providerOptions={{"workflow",graph},{"outputNodes",QJsonArray{"461"}}};
            const int posts=server.count("/prompt");auto first=service.submit(request,{});
            check(waitFor([&]{return provider.client().jobs().contains(remote) && provider.client().jobs()[remote].state=="QueuedRemote";}),"adapter submitted through common queue");
            check(queue.cancel(first),"deferred cancellation accepted locally");
            auto second=service.submit(request,{});
            check(waitFor([&]{return provider.client().jobs()[remote].state=="CancellingRemote";}),"remote cancellation acknowledged");
            check(queue.tasks()[0].state==TaskState::Cancelling && queue.tasks()[1].state==TaskState::Queued && server.count("/prompt")==posts+1,"acknowledgement must not release GPU before terminal evidence");
            remoteStopped=true;
            check(waitFor([&]{return queue.tasks()[0].state==TaskState::Cancelled && server.count("/prompt")==posts+2;}),"terminal queue evidence releases next GPU job");
            ready=true;check(waitFor([&]{return queue.tasks()[1].state==TaskState::Completed;}),"adapter retrieves original through scheduler");
            const auto job=provider.client().jobs()[remote];check(job.origin["owner"].toString()=="tab:42" && job.origin["token"].toString()=="origin-token" && job.origin["frame"].toInt()==7,"remote origin journal retained");
            check(server.count("/interrupt")==0,"adapter never interrupts foreign jobs");
        }
        {
            options.journalPath=dir.filePath("unknown.json");server.handle=[](const Request& r)->Response {
                if(r.path=="/prompt")return json({{"error","temporarily unavailable"}},503);
                return json({});
            };
            const int before=server.count("/prompt");QString id;
            {ComfyClient client(options);id=client.submit(graph,{"461"},&error);check(waitFor([&]{return client.jobs()[id].state=="SubmissionUnknown";}),"ambiguous POST must be distinct");}
            ComfyClient restored(options);check(restored.jobs()[id].state=="SubmissionUnknown","unknown state retained");
            check(server.count("/prompt")==before+1,"ambiguous POST never automatically repeated");
        }
        {
            GenerationQueue queue(dir.filePath("restart-queue.json"));ImageExecutionService service(queue);ComfyImageProvider provider(options);provider.attach(service,"restart-comfy","gpu");
            ImageRequest request;request.provider="restart-comfy";request.providerOptions={{"workflow",graph},{"outputNodes",QJsonArray{"461"}}};
            const int posts=server.count("/prompt");bool rejected=false;service.submit(request,[&](bool ok,const QString&,const QString& error){rejected=!ok && error.contains("Reattach");});
            check(waitFor([&]{return rejected;}),"unresolved restart journal blocks fresh submissions");check(server.count("/prompt")==posts,"restart does not submit over unresolved ownership");
        }
        {
            const auto path=dir.filePath("damaged.json");QFile file(path);check(file.open(QIODevice::WriteOnly),"damaged journal creation");file.write("broken");file.close();
            options.journalPath=path;ComfyClient client(options);check(client.submit(graph,{"461"},&error).isEmpty(),"damaged journal blocks overwrite/submission");
            check(file.open(QIODevice::ReadOnly) && file.readAll()=="broken","damaged journal preserved");
        }
        {
            options.journalPath=dir.filePath("uncertain-adapter.json");bool reconnected=false;
            server.handle=[&](const Request& r)->Response {
                if(r.path=="/system_stats")return json({{"system",QJsonObject{{"comfyui_version","0.38.0"}}}});
                if(r.path.startsWith("/api/jobs/"))return json({{"error","Job not found"}},404);
                if(r.path=="/prompt")return json({{"error","lost acknowledgement"}},503);
                if(r.path.startsWith("/history/") && reconnected) {
                    const auto id=QString::fromUtf8(r.path.mid(9));const QJsonObject outputs{{"461",QJsonObject{{"images",QJsonArray{QJsonObject{{"filename","original.png"},{"type","output"}}}}}}};
                    return json({{id,QJsonObject{{"status",QJsonObject{{"completed",true},{"status_str","success"}}},{"outputs",outputs}}}});
                }
                if(r.path.startsWith("/view?"))return {original};return json({});
            };
            GenerationQueue queue(dir.filePath("uncertain-queue.json"));ImageExecutionService service(queue);ComfyImageProvider provider(options);provider.attach(service,"comfy-recovery","gpu");
            int attention=0,done=0;QObject::connect(&provider,&ComfyImageProvider::recoveryRequired,&app,[&](const QString&,const QString&){++attention;});
            ImageRequest request;request.provider="comfy-recovery";request.providerOptions={{"workflow",graph},{"outputNodes",QJsonArray{"461"}}};
            const int posts=server.count("/prompt");service.submit(request,[&](bool ok,const QString&,const QString&){check(ok,"resume must retrieve original");++done;});
            check(waitFor([&]{return attention==1;}),"unknown submission requires recovery");
            check(queue.tasks()[0].state==TaskState::Running && done==0,"unknown remote ownership must retain resource slot");
            reconnected=true;const auto id=provider.client().jobs().keys().value(0);check(provider.resume(id),"reattach uncertain owned job");
            check(waitFor([&]{return done==1;}),"resumed job completed");check(server.count("/prompt")==posts+1,"recovery did not submit a duplicate");
        }
        {
            ImageRequest request;request.prompt="external text";QUrl url;
            check(ComfyWorkflow::endpoint("HTTP://LOCALHOST:80/proxy",&url,&error) && url.toString()=="http://localhost/proxy/","endpoint normalization");
            check(!ComfyWorkflow::endpoint("file:///tmp/comfy",&url,&error),"non HTTP endpoint rejected");
            check(!ComfyWorkflow::endpoint("http://user:secret@localhost/",&url,&error),"credentials cannot enter profile identity");
            check(!ComfyWorkflow::endpoint("http://localhost/?token=secret",&url,&error),"endpoint query rejected");
            auto preview=graph;auto output=preview["461"].toObject();output["class_type"]="PreviewImage";preview["461"]=output;
            check(ComfyWorkflow::outputNodes(preview)==QStringList{"461"},"PreviewImage autodetect must match graph and inspector");
            check(!ComfyWorkflow::prepare(&request,graph,{},server.endpoint().toString(),false,{},&error),"external prompt must not silently fall back");
            check(ComfyWorkflow::prepare(&request,graph,{},server.endpoint().toString(),false,{"459:474","prompt"},&error),"external prompt with nested ID");
            check(request.providerOptions["serverUrl"].toString()==server.endpoint().toString() && request.providerOptions["outputNodes"].toArray()==QJsonArray{"461"},"shared request profile and output snapshot");
            check(!ComfyWorkflow::prepare(&request,graph,{"missing"},server.endpoint().toString(),true,{},&error),"missing output rejection before submission");
        }
        {
            Fixture first,second;
            auto install=[&](Fixture& fixture){fixture.handle=[&](const Request& r)->Response {
                if(r.path=="/system_stats")return json({{"system",QJsonObject{{"comfyui_version","fixture"}}}});
                if(r.path.startsWith("/api/jobs/"))return json({{"error","Job not found"}},404);
                if(r.path=="/prompt")return json({{"prompt_id",QJsonDocument::fromJson(r.body).object()["prompt_id"]}});
                if(r.path.startsWith("/history/")){
                    const auto id=QString::fromUtf8(r.path.mid(9));
                    return json({{id,QJsonObject{{"status",QJsonObject{{"completed",true},{"status_str","success"}}},
                        {"outputs",QJsonObject{{"461",QJsonObject{{"images",QJsonArray{QJsonObject{{"filename","image.png"},{"type","output"}}}}}}}}}}});
                }
                if(r.path.startsWith("/view?"))return {original};return json({},404);
            };};install(first);install(second);
            GenerationQueue queue(dir.filePath("profiles-queue.json"));ImageExecutionService service(queue);
            ComfyProfileRegistry registry(service,dir.filePath("profiles"));ImageRequest a,b;
            a.prompt="first prompt";b.prompt="second prompt";
            check(ComfyWorkflow::prepare(&a,graph,{},first.endpoint().toString(),false,{"459:474","prompt"},&error),"first profile request");
            check(ComfyWorkflow::prepare(&b,graph,{},second.endpoint().toString(),false,{"459:474","prompt"},&error),"second profile request");
            int completed=0;service.submit(a,[&](bool ok,const QString&,const QString&){check(ok,"first endpoint execution");++completed;});
            service.submit(b,[&](bool ok,const QString&,const QString&){check(ok,"second endpoint execution");++completed;});
            a.providerOptions["serverUrl"]=second.endpoint().toString();
            check(waitFor([&]{return completed==2;}),"both endpoint profiles completed");
            check(first.count("/prompt")==1 && second.count("/prompt")==1,"selected endpoint must own exactly its submission");
            check(queue.tasks()[0].provider!=queue.tasks()[1].provider && queue.tasks()[0].resourceGroup!=queue.tasks()[1].resourceGroup,"server profiles isolate scheduler admission");
            auto verifyPrompt=[&](const Fixture& fixture,const QString& prompt){for(const auto& r:fixture.received)if(r.path=="/prompt")
                check(QJsonDocument::fromJson(r.body).object()["prompt"].toObject()["459:474"].toObject()["inputs"].toObject()["prompt"].toString()==prompt,"queued endpoint/request snapshot drifted");};
            verifyPrompt(first,"first prompt");verifyPrompt(second,"second prompt");
            check(queue.history()[0].output!=queue.history()[1].output,"server original caches must be isolated");
            ImageRequest equivalent=b;equivalent.providerOptions["serverUrl"]=second.endpoint().toString().chopped(1);QString resolveError;
            check(registry.resolve(equivalent,resolveError) && equivalent.provider==queue.tasks()[1].provider,"trailing slash must reuse same profile");
            ImageRequest invalidRequest=b;invalidRequest.providerOptions["serverUrl"]="bad endpoint";bool rejected=false;
            service.submit(invalidRequest,[&](bool ok,const QString&,const QString& reason){rejected=!ok && reason.contains("HTTP(S)");});
            check(waitFor([&]{return rejected;}),"profile resolution fails through task lifecycle");
            check(second.count("/prompt")==1,"invalid endpoint cannot submit to previous server");
            const auto referencePath=dir.filePath("reference.png");{QFile f(referencePath);check(f.open(QIODevice::WriteOnly),"reference write");f.write(original);}
            ImageRequest unsupported=b;unsupported.images<<referencePath;bool unsupportedFailed=false;
            service.submit(unsupported,[&](bool ok,const QString&,const QString& reason){unsupportedFailed=!ok && reason.contains("binding");});
            check(waitFor([&]{return unsupportedFailed;}),"references must fail explicitly until uploader exists");
            check(second.count("/prompt")==1,"unsupported references cannot be silently dropped");
        }
        {
            Fixture uploadServer;QString remoteId;int uploadNumber=0;bool failUpload=false;int uploadDelay=0;
            QJsonObject uploadGraph=graph;uploadGraph["471"]=QJsonObject{{"class_type","LoadImage"},{"inputs",QJsonObject{{"image","old-b.png"}}}};
            uploadGraph["472"]=QJsonObject{{"class_type","LoadImageMask"},{"inputs",QJsonObject{{"image","old-mask.png"},{"channel","red"}}}};
            uploadServer.handle=[&](const Request& r)->Response{
                if(r.path=="/system_stats")return json({{"system",QJsonObject{}}});
                if(r.path.startsWith("/api/jobs/"))return json({{"error","Job not found"}},404);
                if(r.path=="/object_info"){
                    const auto input=QJsonObject{{"required",QJsonObject{{"image",QJsonArray{QJsonArray{"old.png"},QJsonObject{{"image_upload",true}}}}}}};
                    return json({{"LoadImage",QJsonObject{{"input",input}}},{"LoadImageMask",QJsonObject{{"input",input}}}});
                }
                if(r.path=="/upload/image"){
                    check(r.headers.value("content-type").startsWith("multipart/form-data"),"multipart content type");
                    check(r.body.contains(original) && r.body.contains("name=\"overwrite\"") && r.body.contains("false"),"original bytes and no overwrite upload");
                    ++uploadNumber;if(failUpload)return json({{"error","upload failure"}},500);
                    auto response=json({{"name",QString("uploaded-%1.png").arg(uploadNumber)},{"subfolder","nested"},{"type","input"}});response.delay=uploadDelay;return response;
                }
                if(r.path=="/prompt"){
                    const auto body=QJsonDocument::fromJson(r.body).object();remoteId=body["prompt_id"].toString();const auto submitted=body["prompt"].toObject();
                    check(submitted["459:474"].toObject()["inputs"].toObject()["prompt"].toString().isEmpty(),"explicit empty external prompt must clear workflow literal");
                    check(submitted["470"].toObject()["inputs"].toObject()["image"].toString().startsWith("nested/uploaded-"),"A binds returned descriptor");
                    check(submitted["471"].toObject()["inputs"].toObject()["image"].toString()!=submitted["470"].toObject()["inputs"].toObject()["image"].toString(),"A/B remain distinct uploads");
                    check(submitted["472"].toObject()["inputs"].toObject()["channel"].toString()=="red","mask loader semantics must not be rewritten");
                    return json({{"prompt_id",remoteId}});
                }
                if(r.path.startsWith("/history/"))return json({{remoteId,QJsonObject{{"status",QJsonObject{{"completed",true},{"status_str","success"}}},{"outputs",QJsonObject{{"461",QJsonObject{{"images",QJsonArray{QJsonObject{{"filename","one.png"},{"type","output"}},QJsonObject{{"filename","two.png"},{"type","output"}}}}}}}}}}});
                if(r.path.startsWith("/view?"))return {original};return json({},404);
            };
            const auto local=dir.filePath("upload-original.png");auto write=[&](const QByteArray& bytes){QFile f(local);check(f.open(QIODevice::WriteOnly),"upload fixture write");f.write(bytes);};write(original);
            GenerationQueue queue(dir.filePath("upload-queue.json"));ImageExecutionService service(queue);ComfyOptions options;options.endpoint=uploadServer.endpoint();options.journalPath=dir.filePath("upload-jobs.json");options.outputDirectory=dir.filePath("upload-results");options.pollIntervalMs=20;
            ComfyImageProvider provider(options);provider.attach(service,"uploads","gpu");ImageRequest request;request.provider="uploads";
            request.imageRoles={{"a",{local}},{"b",{local}}};request.images={local,local};request.maskPath=local;
            request.providerOptions={{"workflow",uploadGraph},{"promptBinding",QJsonObject{{"nodeId","459:474"},{"input","prompt"}}},{"outputNodes",QJsonArray{"461"}},{"imageBindings",QJsonObject{
                {"a",QJsonObject{{"nodeId","470"},{"input","image"}}},{"b",QJsonObject{{"nodeId","471"},{"input","image"}}},{"mask",QJsonObject{{"nodeId","472"},{"input","image"}}}}}};
            bool completed=false;ImageResult result;service.submitResult(request,[&](bool ok,const ImageResult& r,const QString&){check(ok,"upload execution");result=r;completed=true;});
            write("changed after enqueue");check(waitFor([&]{return completed;}),"upload run completed from immutable originals");
            check(uploadNumber==3 && result.paths.size()==2 && result.artifacts.size()==2,"roles upload and complete named results");
            check(result.artifacts[1].toObject()["index"].toInt()==1 && result.artifacts[0].toObject()["remoteJobId"].toString()==remoteId,"named provenance");
            check(queue.history().last().outputs.size()==2 && queue.history().last().artifacts.size()==2,"shared history retains all originals");
            GenerationQueue restored(dir.filePath("upload-queue.json"));check(restored.history().last().outputs==result.paths && restored.history().last().artifacts==result.artifacts,"typed results survive queue restart");
            write(original);uploadDelay=300;bool cancelled=false;const int posts=uploadServer.count("/prompt");const int uploads=uploadNumber;
            const auto id=service.submitResult(request,[&](bool ok,const ImageResult&,const QString& error){cancelled=!ok && error=="Cancelled";});
            check(waitFor([&]{return uploadNumber>uploads;}),"upload in flight");queue.cancel(id);check(waitFor([&]{return cancelled;}),"cancel upload acknowledged locally");
            QElapsedTimer pause;pause.start();while(pause.elapsed()<350){QCoreApplication::processEvents();QThread::msleep(2);}
            check(uploadServer.count("/prompt")==posts,"upload cancellation must prevent prompt submission");
            uploadDelay=0;failUpload=true;bool failed=false;service.submitResult(request,[&](bool ok,const ImageResult&,const QString& error){failed=!ok && error.contains("upload failed");});
            check(waitFor([&]{return failed;}),"upload error settles queue");check(uploadServer.count("/prompt")==posts,"failed upload cannot submit prompt");
        }
        std::cout<<"PASS: API workflows, binding safety, scoped cancellation, original downloads, journals and ambiguous submission\n";return 0;
    } catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
