#include "BatchImageService.h"
#include "GeminiClient.h"
#include "ImageProcessing.h"
#include <QStandardPaths>
#include <QSaveFile>
#include <QFile>
#include <QDir>
#include <QImage>
#include <QUuid>
#include <QRegularExpression>
#include <QFileInfo>
#include <QJsonParseError>
#include <algorithm>

namespace Services {
namespace {
QString canonical(QString state) {return state.replace("JOB_STATE_","BATCH_STATE_");}
bool resource(const QString& name,const QString& prefix) {return QRegularExpression("^"+prefix+"/[a-zA-Z0-9._-]+$").match(name).hasMatch();}
bool transient(QNetworkReply* r) {const int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();return code==0 || code==429 || code>=500;}
QString message(QNetworkReply* r,const QJsonObject& body={}) {return body["error"].toObject()["message"].toString(r->errorString());}
BatchServiceOptions defaults() {
    BatchServiceOptions o;o.storagePath=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/batch-journal.json";
    o.outputDirectory=QDir::homePath()+"/PromptModifier2/Outputs";
    o.apiKey=[]{return GeminiClient::instance().getApiKey();};o.historyQueue=&GenerationQueue::instance();return o;
}
}
BatchImageService& BatchImageService::instance() {static BatchImageService service;return service;}
BatchImageService::BatchImageService():BatchImageService(defaults()) {
    connect(&GeminiClient::instance(),&GeminiClient::apiKeyChanged,this,[this]{refresh();});
}
BatchImageService::BatchImageService(BatchServiceOptions options,QObject* parent):QObject(parent),m_options(std::move(options)),m_path(m_options.storagePath) {
    load();connect(&m_timer,&QTimer::timeout,this,&BatchImageService::refresh);
    m_timer.start(std::max(1,m_options.pollIntervalMs));QTimer::singleShot(0,this,&BatchImageService::refresh);
}
BatchImageService::~BatchImageService() {
    m_timer.stop();
    for(const auto& reply:m_replies)if(reply){reply->disconnect(this);for(auto* file:reply->findChildren<QFile*>())file->close();reply->abort();}
    for(const auto& path:m_spoolPaths)QFile::remove(path);
}
bool BatchImageService::terminal(const QString& state) {
    const auto s=canonical(state);return s=="BATCH_STATE_SUCCEEDED" || s=="BATCH_STATE_FAILED" || s=="BATCH_STATE_CANCELLED" || s=="BATCH_STATE_EXPIRED" || s=="Interrupted" || s=="Submission failed";
}
BatchImageJob* BatchImageService::find(const QString& id) {for(auto& j:m_jobs)if(j.id==id)return &j;return nullptr;}
QNetworkRequest BatchImageService::request(const QString& path) const {
    QNetworkRequest r(m_options.endpoint.resolved(QUrl("v1beta/"+path)));
    r.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    r.setRawHeader("x-goog-api-key",m_options.apiKey?m_options.apiKey().toUtf8():QByteArray{});r.setTransferTimeout(m_options.timeoutMs);return r;
}
void BatchImageService::track(const QString& id,QNetworkReply* reply) {m_busy.insert(id);m_replies[id]=reply;}
bool BatchImageService::release(const QString& id,QNetworkReply* reply) {
    reply->deleteLater();if(m_replies.value(id)!=reply)return false;m_replies.remove(id);m_busy.remove(id);return true;
}
void BatchImageService::stopNetwork(const QString& id) {
    const auto reply=m_replies.take(id);m_busy.remove(id);if(reply)reply->abort();
}
bool BatchImageService::validUploadUrl(const QUrl& url) const {
    if(!url.userInfo().isEmpty() || url.hasFragment())return false;
    if(m_options.endpoint.scheme()=="https" && m_options.endpoint.host()=="generativelanguage.googleapis.com")return url.scheme()=="https" && url.host().endsWith(".googleapis.com") && (url.port()==-1 || url.port()==443);
    return url.scheme()==m_options.endpoint.scheme() && url.host()==m_options.endpoint.host() && url.port()==m_options.endpoint.port();
}
QJsonObject BatchImageService::buildPayload(const QVector<BatchImageItem>& items,const QString& title,QString* error) {
    if(error)error->clear();if(items.isEmpty()){if(error)*error="Batch is empty.";return {};}
    QJsonArray requests;QSet<QString> keys;QSet<int> frames;const QString model=items.first().request.model;
    for(const auto& item:items) {
        if(item.key.isEmpty() || keys.contains(item.key) || frames.contains(item.frame) || item.frame<0 || item.frame>1023 || item.request.model!=model) {if(error)*error="Batch needs unique keys and frames, and one model.";return {};}
        keys.insert(item.key);frames.insert(item.frame);QString message;const auto payload=GeminiClient::buildImagePayload(item.request,&message);
        if(!message.isEmpty()){if(error)*error=message;return {};}
        requests.append(QJsonObject{{"request",payload},{"metadata",QJsonObject{{"key",item.key}}}});
    }
    return {{"batch",QJsonObject{{"displayName",title},{"inputConfig",QJsonObject{{"requests",QJsonObject{{"requests",requests}}}}}}}};
}
QString BatchImageService::submit(const QVector<BatchImageItem>& items,const QString& title,const QString& document,quint64 nodeId,const QString& token) {
    QString error;const auto payload=buildPayload(items,title,&error);
    if(!m_options.apiKey || m_options.apiKey().isEmpty())error="Gemini API key is required.";
    if(!items.isEmpty() && !QRegularExpression("^[a-zA-Z0-9._-]+$").match(items.first().request.model).hasMatch())error="Invalid model identifier.";
    BatchImageJob job;job.id=QUuid::createUuid().toString(QUuid::WithoutBraces);job.title=title;job.created=QDateTime::currentDateTimeUtc();job.items=items;
    for(auto& item:job.items){item.output.clear();item.error.clear();item.request.frame=item.frame;}
    job.document=document;job.nodeId=nodeId;job.originToken=token;job.state=error.isEmpty()?"Submitting":"Submission failed";job.error=error;
    m_jobs.push_back(job);
    if(!persist()) {auto* saved=find(job.id);saved->state="Submission failed";saved->error="Batch journal is not writable; remote generation was not submitted.";QTimer::singleShot(0,this,[this,id=job.id]{emit jobFinished(id,false);});emit changed();return job.id;}
    emit changed();
    if(!error.isEmpty()){QTimer::singleShot(0,this,[this,id=job.id]{emit jobFinished(id,false);});return job.id;}
    const auto model=items.first().request.model;
    if(QJsonDocument(payload).toJson(QJsonDocument::Compact).size()>m_options.inlineLimit)uploadRequests(job.id,model,payload["batch"].toObject()["inputConfig"].toObject()["requests"].toObject()["requests"].toArray());
    else createRemote(job.id,model,payload);
    return job.id;
}
void BatchImageService::finish(const QString& id,const QString& state,const QString& error) {
    if(auto* job=find(id)){job->state=state;job->error=error;persist();emit changed();QTimer::singleShot(0,this,[this,id,ok=state=="BATCH_STATE_SUCCEEDED"]{emit jobFinished(id,ok);});}
}
void BatchImageService::fail(const QString& id,const QString& error) {finish(id,"Submission failed",error);}
void BatchImageService::retry(const QString& id,const QString& error) {
    if(auto* job=find(id)){job->error=error;job->failures=std::min(job->failures+1,6);job->nextAttempt=QDateTime::currentDateTimeUtc().addMSecs(std::min(300000,m_options.pollIntervalMs*(1<<job->failures)));persist();emit changed();}
}
void BatchImageService::createRemote(const QString& id,const QString& model,const QJsonObject& payload) {
    auto* reply=m_network.post(request("models/"+model+":batchGenerateContent"),QJsonDocument(payload).toJson(QJsonDocument::Compact));track(id,reply);
    connect(reply,&QNetworkReply::finished,this,[this,reply,id]{
        const auto bytes=reply->readAll();const auto body=QJsonDocument::fromJson(bytes).object();if(!release(id,reply))return;auto* job=find(id);if(!job)return;
        if(reply->error()!=QNetworkReply::NoError || !resource(body["name"].toString(),"batches")) {
            // A dropped acknowledgement may already correspond to a paid remote job. Never repeat POST automatically.
            finish(id,(transient(reply) || reply->error()==QNetworkReply::NoError)?"Interrupted":"Submission failed",(reply->error()==QNetworkReply::NoError?QString("Invalid Batch creation acknowledgement."):message(reply,body))+" Submission was not repeated; remote acknowledgement is unavailable.");return;
        }
        job->remoteName=body["name"].toString();job->state=job->cancelRequested?"Cancel requested":"BATCH_STATE_PENDING";persist();emit changed();
        const auto* latest=find(id);if(!latest || terminal(latest->state))return;
        if(latest->cancelRequested)sendCancel(id);else poll(id);
    });
}
void BatchImageService::uploadRequests(const QString& id,const QString& model,const QJsonArray& requests) {
    auto* job=find(id);if(!job)return;const QString title=job->title;
    const QString dir=QFileInfo(m_path).absolutePath()+"/batch-inputs";QDir().mkpath(dir);const QString path=dir+"/"+id+".jsonl";
    QSaveFile output(path);if(!output.open(QIODevice::WriteOnly)){fail(id,output.errorString());return;}
    for(const auto& item:requests){const auto o=item.toObject();const auto bytes=QJsonDocument(QJsonObject{{"key",o["metadata"].toObject()["key"]},{"request",o["request"]}}).toJson(QJsonDocument::Compact)+"\n";if(output.write(bytes)!=bytes.size()){fail(id,output.errorString());return;}}
    if(!output.commit()){fail(id,output.errorString());return;}const qint64 size=QFileInfo(path).size();
    if(size>m_options.fileLimit){QFile::remove(path);fail(id,"Batch file exceeds the native limit; split the generation into smaller groups.");return;}
    m_spoolPaths[id]=path;job->state="Uploading requests";persist();emit changed();
    auto req=request("files");req.setUrl(m_options.endpoint.resolved(QUrl("upload/v1beta/files")));
    req.setRawHeader("X-Goog-Upload-Protocol","resumable");req.setRawHeader("X-Goog-Upload-Command","start");req.setRawHeader("X-Goog-Upload-Header-Content-Length",QByteArray::number(size));req.setRawHeader("X-Goog-Upload-Header-Content-Type","application/jsonl");
    auto* start=m_network.post(req,QJsonDocument(QJsonObject{{"file",QJsonObject{{"display_name",title}}}}).toJson(QJsonDocument::Compact));track(id,start);
    connect(start,&QNetworkReply::finished,this,[this,start,id,model,path,size,title]{
        const QUrl url(QString::fromUtf8(start->rawHeader("X-Goog-Upload-URL")));
        if(!release(id,start)){QFile::remove(path);m_spoolPaths.remove(id);return;}
        if(start->error()!=QNetworkReply::NoError || !validUploadUrl(url)){QFile::remove(path);m_spoolPaths.remove(id);fail(id,"Cannot start batch file upload; invalid session or network error.");return;}
        auto* file=new QFile(path);if(!file->open(QIODevice::ReadOnly)){auto error=file->errorString();delete file;QFile::remove(path);m_spoolPaths.remove(id);fail(id,error);return;}
        QNetworkRequest req(url);req.setTransferTimeout(m_options.timeoutMs);req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
        req.setRawHeader("X-Goog-Upload-Offset","0");req.setRawHeader("X-Goog-Upload-Command","upload, finalize");req.setHeader(QNetworkRequest::ContentTypeHeader,"application/jsonl");req.setHeader(QNetworkRequest::ContentLengthHeader,size);
        auto* upload=m_network.post(req,file);file->setParent(upload);track(id,upload);
        connect(upload,&QNetworkReply::finished,this,[this,upload,id,model,path,title,file]{
            const auto body=QJsonDocument::fromJson(upload->readAll()).object();const auto name=body["file"].toObject()["name"].toString();file->close();QFile::remove(path);m_spoolPaths.remove(id);if(!release(id,upload))return;
            if(upload->error()!=QNetworkReply::NoError || !resource(name,"files")){fail(id,"Batch upload failed: "+message(upload,body));return;}
            if(auto* job=find(id);!job || terminal(job->state))return;
            createRemote(id,model,{{"batch",QJsonObject{{"displayName",title},{"inputConfig",QJsonObject{{"fileName",name}}}}}});
        });
    });
}
void BatchImageService::refresh() {
    if(!m_options.apiKey || m_options.apiKey().isEmpty())return;
    QStringList ids;for(const auto& j:m_jobs)if(!terminal(j.state) && !j.remoteName.isEmpty() && (!j.nextAttempt.isValid() || j.nextAttempt<=QDateTime::currentDateTimeUtc()))ids<<j.id;
    for(const auto& id:ids){auto* j=find(id);if(!j || m_busy.contains(id))continue;if(j->cancelRequested && !j->cancelAcknowledged)sendCancel(id);else if(!j->resultFile.isEmpty() && j->state=="Retrieving results")downloadResults(id,j->resultFile);else poll(id);}
}
void BatchImageService::poll(const QString& id) {
    auto* j=find(id);if(!j || terminal(j->state) || m_busy.contains(id) || !resource(j->remoteName,"batches"))return;
    auto* reply=m_network.get(request(j->remoteName));track(id,reply);
    connect(reply,&QNetworkReply::finished,this,[this,reply,id]{
        QJsonParseError parse;const auto obj=QJsonDocument::fromJson(reply->readAll(),&parse).object();if(!release(id,reply))return;auto* job=find(id);if(!job || terminal(job->state))return;
        if(reply->error()!=QNetworkReply::NoError){if(transient(reply))retry(id,message(reply,obj));else finish(id,"BATCH_STATE_FAILED",message(reply,obj));return;}
        if(parse.error!=QJsonParseError::NoError || obj.isEmpty()){retry(id,"Invalid Batch status response.");return;}
        job->failures=0;job->nextAttempt={};
        const auto meta=obj["metadata"].toObject();QString state=canonical(meta["state"].toString(obj["state"].toString()));
        if(obj["done"].toBool() && obj.contains("error"))state=obj["error"].toObject()["code"].toInt()==1?"BATCH_STATE_CANCELLED":"BATCH_STATE_FAILED";
        if(obj["done"].toBool() && !obj.contains("error"))state="BATCH_STATE_SUCCEEDED";
        if(state.isEmpty())state="BATCH_STATE_PENDING";
        job->state=state;job->error=obj["error"].toObject()["message"].toString();
        if(state=="BATCH_STATE_SUCCEEDED") {
            auto response=obj["response"].toObject();if(response.isEmpty())response=obj["output"].toObject();if(response.isEmpty())response=obj["dest"].toObject();if(response.contains("output"))response=response["output"].toObject();
            const auto fields=response;
            const QString file=fields["responsesFile"].toString(fields["fileName"].toString(fields["responses_file"].toString()));
            if(!file.isEmpty()){job->resultFile=file;job->state="Retrieving results";persist();emit changed();downloadResults(id,file);return;}
            consume(id,response);return;
        }
        if(terminal(state)){const auto error=job->error;finish(id,state,error);return;}
        if(job->cancelRequested)job->state="Cancel requested";persist();emit changed();
    });
}
void BatchImageService::downloadResults(const QString& id,const QString& file) {
    if(!resource(file,"files")){finish(id,"BATCH_STATE_FAILED","Invalid batch result file identifier.");return;}if(m_busy.contains(id))return;
    auto req=request(file);req.setUrl(m_options.endpoint.resolved(QUrl("download/v1beta/"+file+":download?alt=media")));
    auto* reply=m_network.get(req);track(id,reply);reply->setReadBufferSize(m_options.fileLimit+1);
    connect(reply,&QNetworkReply::downloadProgress,this,[this,reply](qint64 received,qint64 total){if(received>m_options.fileLimit || total>m_options.fileLimit){reply->setProperty("oversized",true);reply->abort();}});
    connect(reply,&QNetworkReply::finished,this,[this,reply,id]{
        const auto bytes=reply->readAll();if(!release(id,reply))return;
        if(reply->property("oversized").toBool() || bytes.size()>m_options.fileLimit){finish(id,"BATCH_STATE_FAILED","Batch result file exceeds native size limit.");return;}
        if(reply->error()!=QNetworkReply::NoError){if(transient(reply))retry(id,message(reply));else finish(id,"BATCH_STATE_FAILED",message(reply));return;}
        QJsonArray results;for(const auto& line:bytes.split('\n')){if(line.trimmed().isEmpty())continue;const auto doc=QJsonDocument::fromJson(line);if(!doc.isObject()){finish(id,"BATCH_STATE_FAILED","Invalid JSONL result.");return;}results.append(doc.object());}
        consume(id,{{"inlinedResponses",results}});
    });
}
void BatchImageService::consume(const QString& id,const QJsonObject& response) {
    auto* job=find(id);if(!job)return;QJsonArray results=response["inlinedResponses"].toArray();if(response["inlinedResponses"].isObject())results=response["inlinedResponses"].toObject()["inlinedResponses"].toArray();
    QHash<QString,QJsonObject> keyed;QSet<QString> duplicates;bool hasKeys=false;
    for(const auto& v:results){const auto row=v.toObject();const auto key=row["key"].toString(row["metadata"].toObject()["key"].toString());if(!key.isEmpty()){hasKeys=true;if(keyed.contains(key))duplicates.insert(key);else keyed.insert(key,row);}}
    QDir().mkpath(m_options.outputDirectory);QVector<BatchImageItem> delivered;
    for(int i=0;i<job->items.size();++i) {
        auto& item=job->items[i];if(!item.output.isEmpty())continue;
        const auto result=hasKeys?keyed.value(item.key):(i<results.size()?results[i].toObject():QJsonObject{});
        item.error=duplicates.contains(item.key)?"Duplicate result key: "+item.key:result["error"].toObject()["message"].toString();
        if(item.error.isEmpty() && result.contains("code") && result.contains("message"))item.error=result["message"].toString();
        auto output=result["response"].toObject();if(output.isEmpty() && result.contains("candidates"))output=result;
        if(item.error.isEmpty())for(const auto& candidate:output["candidates"].toArray())for(const auto& p:candidate.toObject()["content"].toObject()["parts"].toArray()) {
            const auto part=p.toObject();const auto data=part.contains("inlineData")?part["inlineData"].toObject():part["inline_data"].toObject();QImage image=QImage::fromData(QByteArray::fromBase64(data["data"].toString().toLatin1()));if(image.isNull() || !item.output.isEmpty())continue;
            const QString path=m_options.outputDirectory+"/batch_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";if(ImageProcessing::saveResult(image,item.request,path,&item.error))item.output=path;
        }
        if(item.output.isEmpty() && item.error.isEmpty())item.error="Batch response has no image for key "+item.key;
        delivered.push_back(item);
    }
    int failed=0;for(const auto& item:job->items)if(item.output.isEmpty())++failed;
    const auto title=job->title,owner=job->document+":"+QString::number(job->nodeId),token=job->originToken;
    job->state=failed?"BATCH_STATE_FAILED":"BATCH_STATE_SUCCEEDED";job->error=failed?QString("%1 of %2 frames failed; successful results are retained.").arg(failed).arg(job->items.size()):QString{};persist();emit changed();
    for(const auto& item:delivered) {
        if(!item.output.isEmpty() && m_options.historyQueue){GenerationTask t;t.node=title;t.model=item.request.model;t.prompt=item.request.prompt;t.kind="Batch result";t.owner=owner;t.frame=item.frame;t.generationToken=token;const auto path=item.output;m_options.historyQueue->enqueue(t,[path](auto done){done(true,path,{});return GenerationQueue::Cancel{};});}
        emit itemFinished(id,item.frame,item.output,item.error);
    }
    emit jobFinished(id,failed==0);
}
void BatchImageService::cancel(const QString& id) {
    auto* job=find(id);if(!job || terminal(job->state) || job->cancelRequested)return;
    job->cancelRequested=true;const bool creating=job->state=="Submitting";job->state="Cancel requested";persist();emit changed();
    if(job->remoteName.isEmpty()) {
        if(creating)return; // Wait for creation acknowledgement to cancel the actual remote job.
        stopNetwork(id);finish(id,"BATCH_STATE_CANCELLED","Cancelled before submitting remote generation.");return;
    }
    stopNetwork(id);sendCancel(id);
}
void BatchImageService::sendCancel(const QString& id) {
    auto* job=find(id);if(!job || terminal(job->state) || m_busy.contains(id) || !resource(job->remoteName,"batches"))return;
    auto* reply=m_network.post(request(job->remoteName+":cancel"),QByteArray{});track(id,reply);
    connect(reply,&QNetworkReply::finished,this,[this,reply,id]{const auto body=QJsonDocument::fromJson(reply->readAll()).object();if(!release(id,reply))return;auto* job=find(id);if(!job || terminal(job->state))return;
        if(reply->error()!=QNetworkReply::NoError){if(transient(reply)){retry(id,message(reply,body));return;}job->cancelAcknowledged=true;job->error="Cancellation rejected: "+message(reply,body);}
        else{job->cancelAcknowledged=true;job->error.clear();}persist();emit changed();poll(id);
    });
}
bool BatchImageService::persist() {
    if(m_invalidJournal) {
        const auto backup=m_path+".corrupt-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        if(!QFile::copy(m_path,backup)){emit storageError("Cannot preserve damaged Batch journal; new state was not written.");return false;}
        m_invalidJournal=false;
    }
    QJsonArray jobs;for(const auto& j:m_jobs){QJsonArray items;for(const auto& i:j.items)items.append(QJsonObject{{"key",i.key},{"frame",i.frame},{"prompt",i.request.prompt},{"model",i.request.model},{"aspectRatio",i.request.aspectRatio},{"resolution",i.request.resolution},{"crop169",i.request.crop169},{"autoSave",i.request.autoSave},{"output",i.output},{"error",i.error}});
        jobs.append(QJsonObject{{"id",j.id},{"remoteName",j.remoteName},{"title",j.title},{"state",j.state},{"error",j.error},{"created",j.created.toString(Qt::ISODateWithMs)},{"items",items},{"document",j.document},{"nodeId",QString::number(j.nodeId)},{"originToken",j.originToken},{"resultFile",j.resultFile},{"cancelRequested",j.cancelRequested},{"cancelAcknowledged",j.cancelAcknowledged},{"failures",j.failures},{"nextAttempt",j.nextAttempt.toString(Qt::ISODateWithMs)}});
    }
    QDir().mkpath(QFileInfo(m_path).absolutePath());QSaveFile f(m_path);const auto bytes=QJsonDocument(QJsonObject{{"version",1},{"jobs",jobs}}).toJson(QJsonDocument::Compact);
    if(!f.open(QIODevice::WriteOnly) || f.write(bytes)!=bytes.size() || !f.commit()){emit storageError("Cannot save Batch journal: "+f.errorString());return false;}
    return true;
}
void BatchImageService::load() {
    QFile file(m_path);if(!file.open(QIODevice::ReadOnly))return;QJsonParseError parse;const auto root=QJsonDocument::fromJson(file.readAll(),&parse).object();
    if(parse.error!=QJsonParseError::NoError || root["version"].toInt()!=1 || !root["jobs"].isArray()){m_invalidJournal=true;QTimer::singleShot(0,this,[this]{emit storageError("Invalid Batch journal; original file will be preserved in a backup.");});return;}
    QSet<QString> ids;
    for(const auto& v:root["jobs"].toArray()){
        const auto o=v.toObject();BatchImageJob j;j.id=o["id"].toString();j.remoteName=o["remoteName"].toString();j.title=o["title"].toString();j.state=canonical(o["state"].toString());j.error=o["error"].toString();j.created=QDateTime::fromString(o["created"].toString(),Qt::ISODateWithMs);
        j.document=o["document"].toString();j.nodeId=o["nodeId"].toString().toULongLong();j.originToken=o["originToken"].toString();j.resultFile=o["resultFile"].toString();j.cancelRequested=o["cancelRequested"].toBool();j.cancelAcknowledged=o["cancelAcknowledged"].toBool();j.failures=std::clamp(o["failures"].toInt(),0,6);j.nextAttempt=QDateTime::fromString(o["nextAttempt"].toString(),Qt::ISODateWithMs);
        if(!terminal(j.state) && !resource(j.remoteName,"batches")){j.state="Interrupted";j.error="Submission acknowledgement was not saved or is invalid; generation is not automatically repeated.";}
        for(const auto& p:o["items"].toArray()){const auto a=p.toObject();BatchImageItem i;i.key=a["key"].toString();i.frame=a["frame"].toInt();i.request.prompt=a["prompt"].toString();i.request.model=a["model"].toString();i.request.frame=i.frame;i.request.aspectRatio=a["aspectRatio"].toString("Auto");i.request.resolution=a["resolution"].toString("1K");i.request.crop169=a["crop169"].toBool();i.request.autoSave=a["autoSave"].toBool();i.output=a["output"].toString();i.error=a["error"].toString();j.items.push_back(i);}
        if(!j.id.isEmpty() && !ids.contains(j.id)){ids.insert(j.id);m_jobs.push_back(j);}
    }
}
}
