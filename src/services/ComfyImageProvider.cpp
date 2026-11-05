#include "StoragePaths.h"
#include "ImageGenerationMetadata.h"
#include "ComfyImageProvider.h"
#include "ComfyWorkflow.h"
#include <QJsonArray>
#include <QFile>
#include <QCryptographicHash>
#include <QDir>
#include <QImage>
#include <QJsonDocument>
namespace Services {
namespace {
ImageResult jobResult(const ComfyJob& job){
    ImageResult result;result.paths=job.files;
    for(const auto& a:job.artifacts)result.artifacts.append(QJsonObject{{"nodeId",a.nodeId},{"index",a.imageIndex},{"path",a.asset.path},{"id",a.asset.id},{"mime",a.asset.mime},
        {"width",a.asset.dimensions.width()},{"height",a.asset.dimensions.height()},{"bytes",a.asset.bytes},{"remoteJobId",job.id},{"serverDescriptor",a.serverDescriptor}});
    return result;
}
}
ComfyImageProvider::ComfyImageProvider(ComfyOptions options,QObject* parent):QObject(parent),m_client(std::move(options),this) {
    connect(&m_client,&ComfyClient::cancellationRejected,this,&ComfyImageProvider::recoveryRequired);
    connect(&m_client,&ComfyClient::jobChanged,this,[this](const QString& id,const QString& state){
        const auto run=m_runs.value(id);if(run && state=="QueuedRemote" && run->cancelRequested)requestCancel(run);
    });
    connect(&m_client,&ComfyClient::jobFinished,this,[this](const QString& id,bool ok,const QStringList&,const QString& error){
        const auto run=m_runs.value(id);if(!run || run->finished)return;
        const auto state=m_client.jobs().value(id).state;
        if(state=="Paused" || state=="SubmissionUnknown"){emit recoveryRequired(id,error);return;}
        complete(run,ok,ok?jobResult(m_client.jobs().value(id)):ImageResult{},state=="Cancelled"?"Cancelled":error);
    });
}
void ComfyImageProvider::attach(ImageExecutionService& service,const QString& providerId,const QString& resourceGroup) {
    QPointer<ComfyImageProvider> guard(this);
    service.registerResultProvider(providerId,[guard](const ImageRequest& request,ImageExecutionService::ResultDone done){
        if(!guard){done(false,{},"Comfy profile is unavailable.");return GenerationQueue::Cancel{};}
        return guard->dispatch(request, [done=std::move(done), autoSave=request.autoSave,recipe=request.recipe()](bool ok, const ImageResult& result, const QString& error) {
            if(ok)for(const auto& path:result.paths)if(!embedPngGenerationMetadata(path,recipe)){done(false,{},"Cannot embed PNG generation metadata: "+path);return;}
            if (ok && autoSave) for (const auto& path : result.paths) {
                QString exportError;
                if (StoragePaths::copyFile(path, StoragePaths::Category::Images, &exportError, "Image").isEmpty())
                    qWarning("Automatic image export failed: %s", qPrintable(exportError));
            }
            done(ok, result, error);
        });
    },resourceGroup,true,snapshotOriginals);
}
bool ComfyImageProvider::resume(const QString& remoteId) {
    if(auto run=m_runs.value(remoteId))run->cancelSent=false;
    return m_client.resume(remoteId);
}
void ComfyImageProvider::complete(const std::shared_ptr<Run>& run,bool ok,const ImageResult& result,const QString& error) {
    if(run->finished)return;run->finished=true;run->uploadCancel={};m_runs.remove(run->id);
    auto done=std::move(run->done);if(done)done(ok,result,error);
}
void ComfyImageProvider::requestCancel(const std::shared_ptr<Run>& run) {
    if(run->finished || run->cancelSent || run->id.isEmpty())return;
    const auto state=m_client.jobs().value(run->id).state;
    if(state=="Submitting")return; // Wait for acknowledgement; never resubmit or globally interrupt.
    run->cancelSent=true;
    if(!m_client.cancel(run->id))emit recoveryRequired(run->id,"Targeted cancellation unavailable; remote job remains owned and monitored.");
}
GenerationQueue::Cancel ComfyImageProvider::dispatch(const ImageRequest& request,ImageExecutionService::ResultDone done) {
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
    if(resumeId.isEmpty()){
        if(outputs.isEmpty()){complete(run,false,{},"Select an image output node.");return {};}
        for(const auto& output:outputs)if(!graph.contains(output)){complete(run,false,{},"Output node not found: "+output);return {};}
    }
    if(resumeId.isEmpty()) {
        const auto binding=request.providerOptions["promptBinding"].toObject();
        if(!binding.isEmpty()) {
            if(!ComfyWorkflow::bind(&graph,{binding["nodeId"].toString(),binding["input"].toString()},request.prompt,&error)){complete(run,false,{},error);return {};}
        }else if(!request.prompt.isEmpty() && !request.providerOptions["useWorkflowPrompt"].toBool()){complete(run,false,{},"Configure a prompt binding or explicitly select the workflow's own prompt.");return {};}
    }
    if(resumeId.isEmpty() && request.outpaint){complete(run,false,{},"Outpaint requires an explicitly prepared canvas; generic Comfy outpaint is not available.");return {};}
    m_client.inspect([this,run,graph,outputs,resumeId,request](bool ok,const QJsonObject&,const QString& error){
        if(run->finished)return;
        if(run->cancelRequested){complete(run,false,{},"Cancelled");return;}
        if(!ok){complete(run,false,{},error);return;}
        if(!resumeId.isEmpty()) {
            if(m_runs.contains(resumeId) || !m_client.jobs().contains(resumeId)){complete(run,false,{},"Remote job is missing or already attached.");return;}
            run->id=resumeId;m_runs[resumeId]=run;const auto job=m_client.jobs().value(resumeId);
            if(job.state=="Completed"){bool available=!job.files.isEmpty();for(const auto& path:job.files)available=available && QFile::exists(path);complete(run,available,available?jobResult(job):ImageResult{},available?QString():"Original is unavailable.");return;}
            if(!m_client.resume(resumeId)){complete(run,false,{},"Remote job is not resumable.");return;}
        }else {
            uploadAndSubmit(run,graph,outputs,request);
        }
    });
    QPointer<ComfyImageProvider> guard(this);
    return [guard,run]{if(!guard || run->finished)return;run->cancelRequested=true;if(run->id.isEmpty()){const auto cancel=run->uploadCancel;if(cancel)cancel();guard->complete(run,false,{},"Cancelled");}else guard->requestCancel(run);};
}
bool ComfyImageProvider::snapshotOriginals(ImageRequest& request,QString& error){
    if(!request.providerOptions["resumeJobId"].toString().isEmpty()){error.clear();return true;}
    QStringList paths=request.images;for(const auto& role:request.imageRoles)paths<<role;if(!request.maskPath.isEmpty())paths<<request.maskPath;paths.removeDuplicates();
    qint64 total=0;for(const auto& path:paths){
        QFile file(path);if(!file.open(QIODevice::ReadOnly) || file.size()<=0 || file.size()>64LL*1024*1024){error="Cannot snapshot original image: "+path;return false;}
        total+=file.size();if(total>256LL*1024*1024){error="Comfy upload inputs exceed 256 MiB.";return false;}
        auto bytes=file.readAll();if(bytes.size()!=file.size() || QImage::fromData(bytes).isNull()){error="Invalid original image: "+path;return false;}
        request.originalInputs[path]=bytes;
    }error.clear();return true;
}
void ComfyImageProvider::uploadAndSubmit(const std::shared_ptr<Run>& run,QJsonObject graph,const QStringList& outputs,const ImageRequest& request){
    struct Upload {QString path;ComfyBinding binding;};auto uploads=std::make_shared<QVector<Upload>>();
    auto roles=request.imageRoles;if(roles.isEmpty() && !request.images.isEmpty())roles["a"]=request.images;if(!request.maskPath.isEmpty())roles["mask"]={request.maskPath};
    const auto bindings=request.providerOptions["imageBindings"].toObject();QSet<QString> targets;
    const auto promptBinding=request.providerOptions["promptBinding"].toObject();
    if(!promptBinding.isEmpty())targets.insert(promptBinding["nodeId"].toString()+"\n"+promptBinding["input"].toString());
    for(auto it=roles.begin();it!=roles.end();++it){
        if(it.value().isEmpty())continue;
        const auto raw=bindings[it.key()];QJsonArray list=raw.isArray()?raw.toArray():raw.isObject()?QJsonArray{raw}:QJsonArray{};
        if(list.size()!=it.value().size()){complete(run,false,{},"Configure one uploader binding per original for role "+it.key()+".");return;}
        for(int i=0;i<list.size();++i){const auto b=list[i].toObject();ComfyBinding binding{b["nodeId"].toString(),b["input"].toString()};QString error;
            const auto key=binding.nodeId+"\n"+binding.input;
            if(targets.contains(key)){complete(run,false,{},"Image/prompt bindings collide at "+binding.nodeId+"."+binding.input);return;}targets.insert(key);
            if(!graph[binding.nodeId].toObject()["inputs"].toObject()[binding.input].isString() || !ComfyWorkflow::bind(&graph,binding,"preflight",&error)){
                complete(run,false,{},"Uploader binding must target an image filename literal: "+binding.nodeId+"."+binding.input);return;}
            uploads->push_back({it.value()[i],binding});
        }
    }
    auto submit=[this,run,outputs,request](const QJsonObject& prepared){
        if(run->finished || run->cancelRequested)return;
        QString error;const QJsonObject origin{{"owner",request.owner},{"token",request.generationToken},{"frame",request.frame}};
        run->id=m_client.submit(prepared,outputs,&error,origin);
        if(run->id.isEmpty()){complete(run,false,{},error);return;}m_runs[run->id]=run;
    };
    if(uploads->isEmpty()){submit(graph);return;}
    m_client.objectInfo([this,run,uploads,graph,request,submit](bool ok,const QJsonObject& info,const QString& error)mutable{
        if(run->finished || run->cancelRequested)return;
        if(!ok){complete(run,false,{},"Cannot validate installed image inputs: "+error);return;}
        for(const auto& upload:*uploads){
            const auto cls=graph[upload.binding.nodeId].toObject()["class_type"].toString();const auto inputs=info[cls].toObject()["input"].toObject();
            auto spec=inputs["required"].toObject()[upload.binding.input].toArray();if(spec.isEmpty())spec=inputs["optional"].toObject()[upload.binding.input].toArray();
            if(spec.isEmpty() || !(spec[0].toString()=="STRING" || (spec[0].isArray() && (spec.size()>1?spec[1]:QJsonValue{}).toObject()["image_upload"].toBool()))){
                complete(run,false,{},"Installed node does not expose a filename input: "+cls+"."+upload.binding.input);return;}
        }
        auto prepared=std::make_shared<QJsonObject>(graph);auto next=std::make_shared<std::function<void(int)>>();std::weak_ptr<std::function<void(int)>> weak=next;
        *next=[this,run,uploads,request,prepared,submit,weak](int index){
            if(run->finished || run->cancelRequested)return;
            if(index==uploads->size()){run->uploadCancel={};submit(*prepared);return;}
            const auto upload=uploads->at(index);const auto bytes=request.originalInputs.value(upload.path);
            if(bytes.isEmpty()){complete(run,false,{},"Missing original snapshot: "+upload.path);return;}
            const auto hash=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
            QString suffix="png",mime="image/png";if(bytes.startsWith("\xff\xd8")){suffix="jpg";mime="image/jpeg";}else if(bytes.startsWith("RIFF")){suffix="webp";mime="image/webp";}else if(bytes.startsWith("GIF8")){suffix="gif";mime="image/gif";}else if(!bytes.startsWith("\x89PNG")){complete(run,false,{},"Upload supports original PNG/JPEG/WebP/GIF files.");return;}
            auto keep=weak.lock();run->uploadCancel=m_client.uploadImage(bytes,"pm-"+hash+"."+suffix,mime,[this,run,prepared,upload,index,keep](bool ok,const QString& name,const QString& error){
                if(run->finished || run->cancelRequested)return;
                if(!ok){complete(run,false,{},"Original upload failed: "+error);return;}
                QString bindingError;if(!ComfyWorkflow::bind(prepared.get(),upload.binding,name,&bindingError)){complete(run,false,{},bindingError);return;}
                (*keep)(index+1);
            });
        };(*next)(0);
    });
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
