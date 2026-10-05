#include "ComfyImageProvider.h"
#include "ComfyWorkflow.h"
#include <QJsonArray>
#include <QFile>
#include <QCryptographicHash>
#include <QDir>
namespace Services {
ComfyImageProvider::ComfyImageProvider(ComfyOptions options,QObject* parent):QObject(parent),m_client(std::move(options),this) {
    connect(&m_client,&ComfyClient::cancellationRejected,this,&ComfyImageProvider::recoveryRequired);
    connect(&m_client,&ComfyClient::jobChanged,this,[this](const QString& id,const QString& state){
        const auto run=m_runs.value(id);if(run && state=="QueuedRemote" && run->cancelRequested)requestCancel(run);
    });
    connect(&m_client,&ComfyClient::jobFinished,this,[this](const QString& id,bool ok,const QStringList& paths,const QString& error){
        const auto run=m_runs.value(id);if(!run || run->finished)return;
        const auto state=m_client.jobs().value(id).state;
        if(state=="Paused" || state=="SubmissionUnknown"){emit recoveryRequired(id,error);return;}
        complete(run,ok,ok?paths.value(0):QString(),state=="Cancelled"?"Cancelled":error);
    });
}
void ComfyImageProvider::attach(ImageExecutionService& service,const QString& providerId,const QString& resourceGroup) {
    QPointer<ComfyImageProvider> guard(this);
    service.registerProvider(providerId,[guard](const ImageRequest& request,GenerationQueue::Done done){
        if(!guard){done(false,{},"Comfy profile is unavailable.");return GenerationQueue::Cancel{};}
        return guard->dispatch(request,std::move(done));
    },{},resourceGroup,true);
}
bool ComfyImageProvider::resume(const QString& remoteId) {
    if(auto run=m_runs.value(remoteId))run->cancelSent=false;
    return m_client.resume(remoteId);
}
void ComfyImageProvider::complete(const std::shared_ptr<Run>& run,bool ok,const QString& path,const QString& error) {
    if(run->finished)return;run->finished=true;m_runs.remove(run->id);
    auto done=std::move(run->done);if(done)done(ok,path,error);
}
void ComfyImageProvider::requestCancel(const std::shared_ptr<Run>& run) {
    if(run->finished || run->cancelSent || run->id.isEmpty())return;
    const auto state=m_client.jobs().value(run->id).state;
    if(state=="Submitting")return; // Wait for acknowledgement; never resubmit or globally interrupt.
    run->cancelSent=true;
    if(!m_client.cancel(run->id))emit recoveryRequired(run->id,"Targeted cancellation unavailable; remote job remains owned and monitored.");
}
GenerationQueue::Cancel ComfyImageProvider::dispatch(const ImageRequest& request,GenerationQueue::Done done) {
    auto run=std::make_shared<Run>();run->done=std::move(done);
    auto graph=request.providerOptions["workflow"].toObject();QStringList outputs;
    for(auto value:request.providerOptions["outputNodes"].toArray())outputs<<value.toString();
    const auto resumeId=request.providerOptions["resumeJobId"].toString();QString error;
    if(resumeId.isEmpty())for(const auto& job:m_client.jobs()) {
        if(!m_runs.contains(job.id) && (job.state=="Paused" || job.state=="SubmissionUnknown" || job.state=="Submitting" || job.state=="QueuedRemote" || job.state=="CancellingRemote")) {
            const auto reason="Reattach unresolved owned Comfy job before new submissions: "+job.id;
            emit recoveryRequired(job.id,reason);complete(run,false,{},reason);return {};
        }
    }
    if(resumeId.isEmpty() && !ComfyWorkflow::validate(graph,&error)){complete(run,false,{},error);return {};}
    if(resumeId.isEmpty() && !request.prompt.isEmpty()) {
        const auto binding=request.providerOptions["promptBinding"].toObject();
        if(!binding.isEmpty()) {
            if(!ComfyWorkflow::bind(&graph,{binding["nodeId"].toString(),binding["input"].toString()},request.prompt,&error)){complete(run,false,{},error);return {};}
        }else if(!request.providerOptions["useWorkflowPrompt"].toBool()){complete(run,false,{},"Configure a prompt binding or explicitly select the workflow's own prompt.");return {};}
    }
    if(resumeId.isEmpty() && (!request.images.isEmpty() || !request.maskPath.isEmpty() || request.outpaint)) {
        complete(run,false,{},"Comfy local image/mask bindings require the workflow uploader; no references were silently ignored.");return {};
    }
    m_client.inspect([this,run,graph,outputs,resumeId,request](bool ok,const QJsonObject&,const QString& error){
        if(run->finished)return;
        if(run->cancelRequested){complete(run,false,{},"Cancelled");return;}
        if(!ok){complete(run,false,{},error);return;}
        if(!resumeId.isEmpty()) {
            if(m_runs.contains(resumeId) || !m_client.jobs().contains(resumeId)){complete(run,false,{},"Remote job is missing or already attached.");return;}
            run->id=resumeId;m_runs[resumeId]=run;const auto job=m_client.jobs().value(resumeId);
            if(job.state=="Completed"){const bool available=!job.files.isEmpty() && QFile::exists(job.files.value(0));complete(run,available,available?job.files.value(0):QString(),available?QString():"Original is unavailable.");return;}
            if(!m_client.resume(resumeId)){complete(run,false,{},"Remote job is not resumable.");return;}
        }else {
            QString submitError;const QJsonObject origin{{"owner",request.owner},{"token",request.generationToken},{"frame",request.frame}};
            run->id=m_client.submit(graph,outputs,&submitError,origin);
            if(run->id.isEmpty()){complete(run,false,{},submitError);return;}
            m_runs[run->id]=run;
        }
    });
    QPointer<ComfyImageProvider> guard(this);
    return [guard,run]{if(!guard || run->finished)return;run->cancelRequested=true;guard->requestCancel(run);};
}
}

namespace Services {
ComfyProfileRegistry::ComfyProfileRegistry(ImageExecutionService& service,const QString& storageRoot,QObject* parent)
    :QObject(parent),m_service(service),m_storageRoot(storageRoot) {
    QPointer<ComfyProfileRegistry> guard(this);
    service.registerResolver("comfy-local",[guard](ImageRequest& request,QString& error){
        if(!guard){error="Comfy profile registry unavailable.";return false;}return guard->resolve(request,error);
    });
}
bool ComfyProfileRegistry::resolve(ImageRequest& request,QString& error) {
    QUrl endpoint;if(!ComfyWorkflow::endpoint(request.providerOptions["serverUrl"].toString("http://127.0.0.1:8188/"),&endpoint,&error))return false;
    const auto key=endpoint.toString(QUrl::FullyEncoded);
    const auto digest=QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha256).toHex());
    const auto id="comfy-profile-"+digest;
    if(!m_profiles.contains(key)){
        ComfyOptions options;options.endpoint=endpoint;
        const auto directory=QDir(m_storageRoot).filePath(key=="http://127.0.0.1:8188/"?"comfy-local":"comfy-profiles/"+digest);
        options.journalPath=directory+"/jobs.json";options.outputDirectory=directory+"/originals";
        auto profile=std::make_shared<ComfyImageProvider>(options);
        profile->attach(m_service,id,"comfy-gpu-"+digest);m_profiles.insert(key,profile);
    }
    request.provider=id;request.providerOptions["serverUrl"]=key;error.clear();return true;
}
}
