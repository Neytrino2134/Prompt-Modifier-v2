#include "ComfyClient.h"
#include "ComfyWorkflow.h"
#include "../core/assets/AssetStore.h"
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSaveFile>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QUuid>
#include <QUrlQuery>
#include <QImage>
#include <QCryptographicHash>

namespace Services {
namespace {
bool live(const QString& state){return state=="QueuedRemote" || state=="Retrieving";}
QByteArray json(const QJsonObject& object){return QJsonDocument(object).toJson(QJsonDocument::Compact);}
}
ComfyClient::ComfyClient(ComfyOptions options,QObject* parent):QObject(parent),m_options(std::move(options)) {
    auto path=m_options.endpoint.path();if(!path.endsWith('/'))m_options.endpoint.setPath(path+'/');
    load(); m_timer.setInterval(qMax(20,m_options.pollIntervalMs));
    connect(&m_timer,&QTimer::timeout,this,[this]{for(auto it=m_jobs.begin();it!=m_jobs.end();++it)if(live(it->state))poll(it.key());});
    m_timer.start();
}
void ComfyClient::request(const QString& path,const QByteArray* body,ReplyDone done) {
    QNetworkRequest req(m_options.endpoint.resolved(QUrl(path)));
    req.setTransferTimeout(m_options.timeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    QNetworkReply* reply;
    if(body){req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");reply=m_network.post(req,*body);}
    else reply=m_network.get(req);
    connect(reply,&QNetworkReply::downloadProgress,reply,[reply](qint64 received,qint64){if(received>512LL*1024*1024)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[reply,done=std::move(done)]{
        auto bytes=reply->readAll();const auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok=reply->error()==QNetworkReply::NoError && code>=200 && code<300;
        auto error=ok?QString():reply->errorString();reply->deleteLater();done(ok,bytes,code,error);
    });
}
void ComfyClient::inspect(JsonDone done) {
    request("system_stats",nullptr,[this,done](bool ok,const QByteArray& bytes,int,const QString& error){
        auto doc=QJsonDocument::fromJson(bytes);
        if(!ok || !doc.isObject()){done(false,{},error.isEmpty()?"Invalid system_stats response.":error);return;}
        const auto stats=doc.object();
        // Capability probing is read-only. No global-interrupt fallback.
        request("api/jobs/"+QUuid::createUuid().toString(QUuid::WithoutBraces),nullptr,[this,done,stats](bool,const QByteArray& bytes,int code,const QString&){
            const auto response=QJsonDocument::fromJson(bytes).object();
            m_cancelAvailable=(code==404 && response.contains("error")) || code==200;
            done(true,stats,{});
        });
    });
}
QString ComfyClient::submit(const QJsonObject& graph,const QStringList& outputNodes,QString* error) {
    if(!ComfyWorkflow::validate(graph,error))return {};
    if(outputNodes.isEmpty()){if(error)*error="Select at least one output node.";return {};}
    for(const auto& node:outputNodes)if(!graph.contains(node)){if(error)*error="Selected output node does not exist: "+node;return {};}
    if(m_options.endpoint.scheme()!="http" && m_options.endpoint.scheme()!="https") {if(error)*error="Invalid Comfy endpoint.";return {};}
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_jobs.insert(id,{id,"Submitting",{},graph,outputNodes,{}});
    if(!persist()){m_jobs.remove(id);if(error)*error="Cannot persist Comfy job before submission.";return {};}
    emit jobChanged(id,"Submitting");
    const auto payload=json({{"prompt",graph},{"client_id",id},{"prompt_id",id}});
    request("prompt",&payload,[this,id](bool ok,const QByteArray& bytes,int code,const QString& error){
        const auto response=QJsonDocument::fromJson(bytes).object();
        if(!ok){
            const bool rejected=code>=400 && code<500;
            finish(id,rejected?"Failed":"SubmissionUnknown",rejected?QString::fromUtf8(bytes):"Submission acknowledgement unavailable. Not resubmitted: "+error);return;
        }
        if(response["prompt_id"].toString()!=id){finish(id,"SubmissionUnknown","Invalid submission acknowledgement; automatic resubmission disabled.");return;}
        m_jobs[id].state="QueuedRemote";persist();emit jobChanged(id,"QueuedRemote");poll(id);
    });
    if(error)error->clear();return id;
}
void ComfyClient::poll(const QString& id) {
    if(m_busy.contains(id) || !m_jobs.contains(id) || !live(m_jobs[id].state))return;
    m_busy.insert(id);
    request("history/"+id,nullptr,[this,id](bool ok,const QByteArray& bytes,int,const QString& error){
        m_busy.remove(id);if(!live(m_jobs[id].state))return;
        QJsonParseError parse;const auto doc=QJsonDocument::fromJson(bytes,&parse);
        if(!ok || parse.error!=QJsonParseError::NoError || !doc.isObject()){
            if(++m_failures[id]>=5)finish(id,"Paused",error.isEmpty()?"Invalid history response; resume retrieval when server recovers.":error);
            return;
        }
        m_failures.remove(id);
        if(!doc.object().contains(id))return;
        const auto record=doc.object()[id].toObject(),status=record["status"].toObject();
        if(status["status_str"].toString()=="error"){
            finish(id,"Failed","Comfy execution failed: "+QString::fromUtf8(json(status)));return;
        }
        if(!status["completed"].toBool())return;
        retrieve(id,record["outputs"].toObject());
    });
}
void ComfyClient::retrieve(const QString& id,const QJsonObject& outputs) {
    struct Image {QString node;int index;QJsonObject descriptor;};
    auto images=std::make_shared<QVector<Image>>();
    for(const auto& node:m_jobs[id].selectedOutputNodes){int imageIndex=0;for(auto value:outputs[node].toObject()["images"].toArray()) {
        auto descriptor=value.toObject();
        if(!descriptor["filename"].isString() || descriptor["filename"].toString().isEmpty()) {finish(id,"RetrievalFailed","Invalid image descriptor.");return;}
        images->push_back({node,imageIndex++,descriptor});
    }}
    if(images->isEmpty()){finish(id,"RetrievalFailed","Selected output nodes returned no image assets.");return;}
    if(m_options.outputDirectory.isEmpty() || !QDir().mkpath(m_options.outputDirectory)){finish(id,"RetrievalFailed","Cannot create artifact directory.");return;}
    m_jobs[id].state="Retrieving";persist();emit jobChanged(id,"Retrieving");m_busy.insert(id);
    auto next=std::make_shared<std::function<void(int)>>();std::weak_ptr<std::function<void(int)>> weak=next;
    *next=[this,id,images,weak](int index){
        if(!live(m_jobs[id].state)){m_busy.remove(id);return;}
        if(index==images->size()){m_busy.remove(id);finish(id,"Completed");return;}
        const auto descriptor=images->at(index).descriptor;
        QUrlQuery query;for(const auto& key:{"filename","subfolder","type"})query.addQueryItem(key,descriptor[key].toString(key==QString("type")?"output":""));
        auto keep=weak.lock();
        const auto image=images->at(index);
        request("view?"+query.toString(QUrl::FullyEncoded),nullptr,[this,id,index,keep,image](bool ok,const QByteArray& bytes,int,const QString& error){
            if(!live(m_jobs[id].state)){m_busy.remove(id);return;}
            if(!ok){m_busy.remove(id);finish(id,"RetrievalFailed","Original image download failed: "+error);return;}
            AssetRef asset;QString storageError;AssetStore store(m_options.outputDirectory);
            if(!store.writeImage(bytes,&asset,&storageError)){m_busy.remove(id);finish(id,"RetrievalFailed",storageError);return;}
            m_jobs[id].files<<asset.path;
            m_jobs[id].artifacts.push_back({image.node,image.index,asset,image.descriptor});
            (*keep)(index+1);
        });
    };
    m_jobs[id].files.clear();m_jobs[id].artifacts.clear();(*next)(0);
}
bool ComfyClient::cancel(const QString& id) {
    if(!m_cancelAvailable || !m_jobs.contains(id) || !live(m_jobs[id].state) || m_cancelling.contains(id))return false;
    m_cancelling.insert(id);const auto payload=json({});
    request("api/jobs/"+id+"/cancel",&payload,[this,id](bool ok,const QByteArray& bytes,int,const QString& error){
        m_cancelling.remove(id);if(!live(m_jobs[id].state))return;
        const auto response=QJsonDocument::fromJson(bytes).object();
        if(ok && response["cancelled"].toBool())finish(id,"Cancelled","Cancelled by user.");
        else {m_jobs[id].error=ok?"Job cancellation was not acknowledged.":error;persist();emit jobChanged(id,m_jobs[id].state);}
    });return true;
}
bool ComfyClient::resume(const QString& id) {
    if(!m_jobs.contains(id) || (m_jobs[id].state!="Paused" && m_jobs[id].state!="SubmissionUnknown" && m_jobs[id].state!="RetrievalFailed"))return false;
    m_jobs[id].state="QueuedRemote";m_jobs[id].error.clear();m_failures.remove(id);persist();poll(id);return true;
}
void ComfyClient::finish(const QString& id,const QString& state,const QString& error) {
    auto& job=m_jobs[id];job.state=state;job.error=error;persist();emit jobChanged(id,state);
    emit jobFinished(id,state=="Completed",job.files,error);
}
bool ComfyClient::persist() {
    if(!m_journalUsable || m_options.journalPath.isEmpty())return false;
    if(!QDir().mkpath(QFileInfo(m_options.journalPath).absolutePath()))return false;
    QJsonArray jobs;for(const auto& job:m_jobs) {
        QJsonArray artifacts;for(const auto& output:job.artifacts)artifacts.append(QJsonObject{{"nodeId",output.nodeId},{"index",output.imageIndex},{"id",output.asset.id},{"path",output.asset.path},{"mime",output.asset.mime},{"width",output.asset.dimensions.width()},{"height",output.asset.dimensions.height()},{"bytes",output.asset.bytes},{"serverDescriptor",output.serverDescriptor}});
        jobs.append(QJsonObject{{"id",job.id},{"state",job.state},{"error",job.error},{"graph",job.graph},{"outputs",QJsonArray::fromStringList(job.selectedOutputNodes)},{"files",QJsonArray::fromStringList(job.files)},{"artifacts",artifacts}});
    }
    const auto bytes=json({{"version",1},{"endpoint",m_options.endpoint.toString()},{"jobs",jobs}});QSaveFile file(m_options.journalPath);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()){emit storageError("Cannot persist Comfy job journal.");return false;}return true;
}
void ComfyClient::load() {
    QFile file(m_options.journalPath);if(!file.exists())return;
    if(!file.open(QIODevice::ReadOnly)){m_journalUsable=false;QTimer::singleShot(0,this,[this]{emit storageError("Cannot read Comfy job journal.");});return;}
    const auto root=QJsonDocument::fromJson(file.readAll()).object();
    if(root["version"].toInt()!=1 || root["endpoint"].toString()!=m_options.endpoint.toString()) {
        m_journalUsable=false;
        QTimer::singleShot(0,this,[this]{emit storageError("Journal version or endpoint mismatch; existing journal retained.");});return;
    }
    for(auto value:root["jobs"].toArray()) {
        auto object=value.toObject();ComfyJob job;job.id=object["id"].toString();
        if(QUuid(job.id).isNull())continue;
        job.state=object["state"].toString();if(job.state=="Submitting")job.state="SubmissionUnknown";
        job.error=object["error"].toString();job.graph=object["graph"].toObject();
        for(auto v:object["outputs"].toArray())job.selectedOutputNodes<<v.toString();
        for(auto v:object["files"].toArray())job.files<<v.toString();
        for(auto artifactValue:object["artifacts"].toArray()) {
            auto o=artifactValue.toObject();AssetRef asset{o["id"].toString(),o["path"].toString(),o["mime"].toString(),QSize(o["width"].toInt(),o["height"].toInt()),o["bytes"].toInteger()};
            job.artifacts.push_back({o["nodeId"].toString(),o["index"].toInt(),asset,o["serverDescriptor"].toObject()});
        }
        if(live(job.state))job.state="Paused"; // Reattach explicitly, never resubmit on startup.
        m_jobs.insert(job.id,job);
    }
}
}
