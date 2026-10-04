#include "BatchImageService.h"
#include "ImageProcessing.h"
#include <QStandardPaths>
#include <QSaveFile>
#include <QFile>
#include <QDir>
#include <QImage>
#include <QUuid>
#include <QRegularExpression>
#include <QFileInfo>

namespace Services {
BatchImageService& BatchImageService::instance() { static BatchImageService service; return service; }
BatchImageService::BatchImageService() {
    m_path=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/batch-journal.json";
    load(); connect(&m_timer,&QTimer::timeout,this,&BatchImageService::refresh); m_timer.start(30000);
    connect(&GeminiClient::instance(),&GeminiClient::apiKeyChanged,this,[this]{refresh();});
    QTimer::singleShot(0,this,&BatchImageService::refresh);
}
bool BatchImageService::terminal(const QString& s) {
    return s=="JOB_STATE_SUCCEEDED" || s=="JOB_STATE_FAILED" || s=="JOB_STATE_CANCELLED" || s=="JOB_STATE_EXPIRED" || s=="Interrupted" || s=="Submission failed";
}
BatchImageJob* BatchImageService::find(const QString& id) { for(auto& j:m_jobs) if(j.id==id) return &j; return nullptr; }
QNetworkRequest BatchImageService::request(const QString& path) const {
    QNetworkRequest r(QUrl("https://generativelanguage.googleapis.com/v1beta/"+path));
    r.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    r.setRawHeader("x-goog-api-key",GeminiClient::instance().getApiKey().toUtf8()); r.setTransferTimeout(120000); return r;
}
QJsonObject BatchImageService::buildPayload(const QVector<BatchImageItem>& items,const QString& title,QString* error) {
    if(error) error->clear();
    if(items.isEmpty()) { if(error) *error="Batch is empty."; return {}; }
    QJsonArray requests; QSet<QString> keys;
    const QString model=items.first().request.model;
    for(const auto& item:items) {
        if(item.key.isEmpty() || keys.contains(item.key) || item.request.model!=model) { if(error) *error="Batch needs unique keys and one model."; return {}; }
        keys.insert(item.key);
        QString message; const auto payload=GeminiClient::buildImagePayload(item.request,&message);
        if(!message.isEmpty()) { if(error) *error=message; return {}; }
        requests.append(QJsonObject{{"request",payload},{"metadata",QJsonObject{{"key",item.key}}}});
    }
    QJsonObject payload{{"batch",QJsonObject{{"display_name",title},{"input_config",QJsonObject{{"requests",QJsonObject{{"requests",requests}}}}}}}};
    return payload;
}
QString BatchImageService::submit(const QVector<BatchImageItem>& items,const QString& title,const QString& document,quint64 nodeId,const QString& token) {
    QString error; const auto payload=buildPayload(items,title,&error);
    if(!GeminiClient::instance().hasApiKey()) error="Gemini API key is required.";
    BatchImageJob job; job.id=QUuid::createUuid().toString(QUuid::WithoutBraces); job.title=title; job.created=QDateTime::currentDateTimeUtc(); job.items=items;
    job.document=document;job.nodeId=nodeId;job.originToken=token;
    job.state=error.isEmpty()?"Submitting":"Submission failed"; job.error=error;
    m_jobs.push_back(job); persist(); emit changed();
    if(!error.isEmpty()) { QTimer::singleShot(0,this,[this,id=job.id]{emit jobFinished(id,false);}); return job.id; }
    const auto model=items.first().request.model;
    if(!QRegularExpression("^[a-zA-Z0-9._-]+$").match(model).hasMatch()) {
        QTimer::singleShot(0,this,[this,id=job.id]{fail(id,"Invalid model identifier");});return job.id;
    }
    if(QJsonDocument(payload).toJson(QJsonDocument::Compact).size()>18*1024*1024)
        uploadRequests(job.id,model,payload["batch"].toObject()["input_config"].toObject()["requests"].toObject()["requests"].toArray());
    else createRemote(job.id,model,payload);
    return job.id;
}
void BatchImageService::fail(const QString& id,const QString& message) {
    if(auto* job=find(id)) {job->state="Submission failed";job->error=message;persist();emit changed();emit jobFinished(id,false);}
}
void BatchImageService::createRemote(const QString& id,const QString& model,const QJsonObject& payload) {
    auto* reply=m_network.post(request("models/"+model+":batchGenerateContent"),QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply,&QNetworkReply::finished,this,[this,reply,id] {
        const auto body=QJsonDocument::fromJson(reply->readAll()).object(); auto* job=find(id);
        reply->deleteLater(); if(!job) return;
        if(reply->error()!=QNetworkReply::NoError || body["name"].toString().isEmpty()) {
            job->state="Submission failed"; job->error=body["error"].toObject()["message"].toString(reply->errorString());
            persist(); emit changed(); emit jobFinished(id,false); return;
        }
        job->remoteName=body["name"].toString(); job->state="JOB_STATE_PENDING";
        persist(); emit changed(); poll(id);
    });
}
void BatchImageService::uploadRequests(const QString& id,const QString& model,const QJsonArray& requests) {
    auto* job=find(id);if(!job) return;
    const QString title=job->title;
    const QString dir=QFileInfo(m_path).absolutePath()+"/batch-inputs";QDir().mkpath(dir);
    const QString path=dir+"/"+id+".jsonl";
    QSaveFile output(path);
    if(!output.open(QIODevice::WriteOnly)) {fail(id,output.errorString());return;}
    for(const auto& item:requests) {
        const auto o=item.toObject();
        const auto bytes=QJsonDocument(QJsonObject{{"key",o["metadata"].toObject()["key"]},{"request",o["request"]}}).toJson(QJsonDocument::Compact)+"\n";
        if(output.write(bytes)!=bytes.size()) {fail(id,output.errorString());return;}
    }
    if(!output.commit()) {fail(id,output.errorString());return;}
    const qint64 size=QFileInfo(path).size();
    if(size>512LL*1024*1024) {QFile::remove(path);fail(id,"Batch file exceeds the native 512 MB limit; split the generation into smaller groups.");return;}
    job->state="Uploading requests";persist();emit changed();
    auto req=request("files");req.setUrl(QUrl("https://generativelanguage.googleapis.com/upload/v1beta/files"));
    req.setRawHeader("X-Goog-Upload-Protocol","resumable");req.setRawHeader("X-Goog-Upload-Command","start");
    req.setRawHeader("X-Goog-Upload-Header-Content-Length",QByteArray::number(size));
    req.setRawHeader("X-Goog-Upload-Header-Content-Type","application/jsonl");
    auto* start=m_network.post(req,QJsonDocument(QJsonObject{{"file",QJsonObject{{"display_name",title}}}}).toJson(QJsonDocument::Compact));
    connect(start,&QNetworkReply::finished,this,[this,start,id,model,path,size,title] {
        const QUrl uploadUrl(QString::fromUtf8(start->rawHeader("X-Goog-Upload-URL")));start->deleteLater();
        if(start->error()!=QNetworkReply::NoError || uploadUrl.scheme()!="https" || !uploadUrl.host().endsWith(".googleapis.com")) {
            QFile::remove(path);fail(id,"Cannot start batch file upload: "+start->errorString());return;
        }
        auto* file=new QFile(path,this);
        if(!file->open(QIODevice::ReadOnly)) {auto error=file->errorString();file->deleteLater();fail(id,error);return;}
        QNetworkRequest req(uploadUrl);req.setTransferTimeout(300000);
        req.setRawHeader("X-Goog-Upload-Offset","0");req.setRawHeader("X-Goog-Upload-Command","upload, finalize");
        req.setHeader(QNetworkRequest::ContentTypeHeader,"application/jsonl");req.setHeader(QNetworkRequest::ContentLengthHeader,size);
        auto* upload=m_network.post(req,file);file->setParent(upload);
        connect(upload,&QNetworkReply::finished,this,[this,upload,id,model,path,title,file] {
            const auto body=QJsonDocument::fromJson(upload->readAll()).object();const auto name=body["file"].toObject()["name"].toString();
            file->close();QFile::remove(path);upload->deleteLater();
            if(upload->error()!=QNetworkReply::NoError || name.isEmpty()) {fail(id,"Batch upload failed: "+upload->errorString());return;}
            createRemote(id,model,QJsonObject{{"batch",QJsonObject{{"display_name",title},{"input_config",QJsonObject{{"file_name",name}}}}}});
        });
    });
}
void BatchImageService::refresh() {
    if(!GeminiClient::instance().hasApiKey()) return;
    QStringList ids; for(const auto& j:m_jobs) if(!terminal(j.state) && !j.remoteName.isEmpty()) ids<<j.id;
    for(const auto& id:ids) poll(id);
}
void BatchImageService::poll(const QString& id) {
    auto* j=find(id); if(!j || m_busy.contains(id) || j->remoteName.isEmpty()) return;
    if(!QRegularExpression("^batches/[a-zA-Z0-9._-]+$").match(j->remoteName).hasMatch()) return;
    m_busy.insert(id); auto* reply=m_network.get(request(j->remoteName));
    connect(reply,&QNetworkReply::finished,this,[this,reply,id] {
        const auto obj=QJsonDocument::fromJson(reply->readAll()).object(); reply->deleteLater(); m_busy.remove(id);
        auto* job=find(id); if(!job) return;
        if(reply->error()!=QNetworkReply::NoError) { job->error=reply->errorString(); persist(); emit changed(); return; }
        const auto meta=obj["metadata"].toObject();
        QString state=meta["state"].toString(obj["state"].toString());
        if(state.isEmpty()) state=obj["done"].toBool(false)?(obj.contains("error")?"JOB_STATE_FAILED":"JOB_STATE_SUCCEEDED"):"JOB_STATE_PENDING";
        job->state=state; job->error=obj["error"].toObject()["message"].toString();
        if(state=="JOB_STATE_SUCCEEDED") {
            const auto response=obj.contains("response")?obj["response"].toObject():obj["dest"].toObject();
            const QString file=response["responsesFile"].toString(response["fileName"].toString(response["responses_file"].toString()));
            if(!file.isEmpty()) {job->state="Retrieving results";downloadResults(id,file);return;}
            consume(id,response); return;
        }
        persist(); emit changed(); if(terminal(state)) emit jobFinished(id,false);
    });
}
void BatchImageService::downloadResults(const QString& id,const QString& file) {
    if(!QRegularExpression("^files/[a-zA-Z0-9._-]+$").match(file).hasMatch()) {
        if(auto* job=find(id)) {job->error="Invalid batch result file identifier.";job->state="JOB_STATE_FAILED";persist();emit changed();emit jobFinished(id,false);}return;
    }
    if(m_busy.contains(id)) return;
    m_busy.insert(id);
    auto req=request(file);req.setUrl(QUrl("https://generativelanguage.googleapis.com/download/v1beta/"+file+":download?alt=media"));
    auto* reply=m_network.get(req);
    connect(reply,&QNetworkReply::downloadProgress,this,[reply](qint64 received,qint64 total){if(received>512LL*1024*1024 || total>512LL*1024*1024) reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,id] {
        const auto bytes=reply->readAll();reply->deleteLater();m_busy.remove(id);
        if(reply->error()!=QNetworkReply::NoError) {if(auto* job=find(id)){job->state="Retrieving results";job->error=reply->errorString();persist();emit changed();}return;}
        QJsonArray results;
        for(const auto& line:bytes.split('\n')) {
            if(line.trimmed().isEmpty()) continue;
            const auto doc=QJsonDocument::fromJson(line);
            if(!doc.isObject()) {if(auto* job=find(id)){job->state="JOB_STATE_FAILED";job->error="Invalid JSONL result.";persist();emit changed();emit jobFinished(id,false);}return;}
            results.append(doc.object());
        }
        consume(id,QJsonObject{{"inlinedResponses",results}});
    });
}
void BatchImageService::consume(const QString& id,const QJsonObject& response) {
    auto* job=find(id); if(!job) return;
    QJsonArray results=response["inlinedResponses"].toArray();
    if(results.isEmpty() && response["inlinedResponses"].isObject()) results=response["inlinedResponses"].toObject()["inlinedResponses"].toArray();
    const QString dir=QDir::homePath()+"/PromptModifier2/Outputs"; QDir().mkpath(dir);
    // Commit each item before emitting: callbacks may alter jobs or open another window.
    QVector<BatchImageItem> delivered;
    for(int i=0;i<job->items.size();++i) {
        auto& item=job->items[i]; if(!item.output.isEmpty()) continue;
        QJsonObject result;
        for(const auto& v:results) { auto o=v.toObject(); if(o["metadata"].toObject()["key"].toString()==item.key || o["key"].toString()==item.key) {result=o;break;} }
        // Documented inline response order is the request order when metadata is absent.
        if(result.isEmpty() && i<results.size() && results[i].toObject()["metadata"].toObject()["key"].toString().isEmpty() && results[i].toObject()["key"].toString().isEmpty()) result=results[i].toObject();
        item.error=result["error"].toObject()["message"].toString();
        const auto contents=result["response"].toObject()["candidates"].toArray();
        for(const auto& candidate:contents) for(const auto& p:candidate.toObject()["content"].toObject()["parts"].toArray()) {
            auto part=p.toObject(); auto data=part.contains("inlineData")?part["inlineData"].toObject():part["inline_data"].toObject();
            QImage image=QImage::fromData(QByteArray::fromBase64(data["data"].toString().toLatin1()));
            if(image.isNull() || !item.output.isEmpty()) continue;
            const QString path=dir+"/batch_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
            if(ImageProcessing::saveResult(image,item.request,path,&item.error)) item.output=path;
        }
        if(item.output.isEmpty() && item.error.isEmpty()) item.error="Batch response has no image for key "+item.key;
        delivered.push_back(item);
    }
    bool ok=true; for(const auto& item:job->items) if(item.output.isEmpty()) ok=false;
    const auto title=job->title;
    job->state=ok?"JOB_STATE_SUCCEEDED":"JOB_STATE_FAILED"; persist(); emit changed();
    for(const auto& item:delivered) {
        if(!item.output.isEmpty()) {
            GenerationTask t; t.node=title; t.model=item.request.model; t.prompt=item.request.prompt; t.kind="Batch result";
            const auto output=item.output;
            GenerationQueue::instance().enqueue(t,[output](auto done){done(true,output,{});return GenerationQueue::Cancel{};});
        }
        emit itemFinished(id,item.frame,item.output,item.error);
    }
    emit jobFinished(id,ok);
}
void BatchImageService::cancel(const QString& id) {
    auto* j=find(id); if(!j || terminal(j->state) || j->remoteName.isEmpty() || m_busy.contains(id)) return;
    auto* reply=m_network.post(request(j->remoteName+":cancel"),"{}");
    j->state="Cancel requested"; persist(); emit changed();
    connect(reply,&QNetworkReply::finished,this,[this,reply,id]{reply->deleteLater();if(auto* j=find(id)) {
        if(reply->error()!=QNetworkReply::NoError) j->error=reply->errorString(); persist(); emit changed();poll(id);
    }});
}
void BatchImageService::persist() {
    QJsonArray jobs;
    for(const auto& j:m_jobs) {
        QJsonArray items; for(const auto& i:j.items) items.append(QJsonObject{{"key",i.key},{"frame",i.frame},{"prompt",i.request.prompt},{"model",i.request.model},{"aspectRatio",i.request.aspectRatio},{"resolution",i.request.resolution},{"crop169",i.request.crop169},{"autoSave",i.request.autoSave},{"output",i.output},{"error",i.error}});
        jobs.append(QJsonObject{{"id",j.id},{"remoteName",j.remoteName},{"title",j.title},{"state",j.state},{"error",j.error},{"created",j.created.toString(Qt::ISODateWithMs)},{"items",items},
            {"document",j.document},{"nodeId",QString::number(j.nodeId)},{"originToken",j.originToken}});
    }
    QDir().mkpath(QFileInfo(m_path).absolutePath()); QSaveFile f(m_path);
    const auto bytes=QJsonDocument(QJsonObject{{"version",1},{"jobs",jobs}}).toJson(QJsonDocument::Compact);
    if(f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size()) f.commit();
}
void BatchImageService::load() {
    QFile f(m_path); if(!f.open(QIODevice::ReadOnly)) return; const auto root=QJsonDocument::fromJson(f.readAll()).object();
    if(root["version"].toInt()!=1) return;
    for(const auto& v:root["jobs"].toArray()) {
        const auto o=v.toObject(); BatchImageJob j;
        j.id=o["id"].toString(); j.remoteName=o["remoteName"].toString(); j.title=o["title"].toString(); j.state=o["state"].toString(); j.error=o["error"].toString();j.created=QDateTime::fromString(o["created"].toString(),Qt::ISODateWithMs);
        j.document=o["document"].toString();j.nodeId=o["nodeId"].toString().toULongLong();j.originToken=o["originToken"].toString();
        if(j.remoteName.isEmpty() && !terminal(j.state)) { j.state="Interrupted";j.error="Submission acknowledgement was not saved; not automatically repeated."; }
        for(const auto& p:o["items"].toArray()) { const auto a=p.toObject(); BatchImageItem i;i.key=a["key"].toString();i.frame=a["frame"].toInt();i.request.prompt=a["prompt"].toString();i.request.model=a["model"].toString();i.request.frame=i.frame;i.request.aspectRatio=a["aspectRatio"].toString("Auto");i.request.resolution=a["resolution"].toString("1K");i.request.crop169=a["crop169"].toBool();i.request.autoSave=a["autoSave"].toBool();i.output=a["output"].toString();i.error=a["error"].toString();j.items.push_back(i); }
        if(!j.id.isEmpty()) m_jobs.push_back(j);
    }
}
}
