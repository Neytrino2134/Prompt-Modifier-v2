#include "ImageExecutionService.h"
#include <QTimer>
#include <memory>

namespace Services {
void ImageExecutionService::registerProvider(const QString& id,Dispatch dispatch,Normalize normalize,const QString& resourceGroup,bool awaitCancellation) {
    m_providers.insert(id,{std::move(dispatch),std::move(normalize),resourceGroup,awaitCancellation});
}
void ImageExecutionService::registerResolver(const QString& id,Resolve resolve) { m_resolvers.insert(id,std::move(resolve)); }
QString ImageExecutionService::submit(ImageRequest request,GenerationQueue::Done done) {
    QString resolutionError;
    const auto resolver=m_resolvers.value(request.provider);
    if(resolver && !resolver(request,resolutionError) && resolutionError.isEmpty())resolutionError="Provider profile resolution failed.";
    // Snapshot provider and request together; queued work never rereads UI/registry.
    const auto provider=m_providers.value(request.provider);
    if(provider.normalize)provider.normalize(request);
    GenerationTask task;task.node=request.nodeTitle;task.model=request.model;task.prompt=request.prompt;
    task.owner=request.owner;task.frame=request.frame;task.generationToken=request.generationToken;
    task.provider=request.provider;task.resourceGroup=provider.resourceGroup;
    task.kind=request.images.isEmpty()?"Image generation":(!request.maskPath.isEmpty()?"Masked editing":"Image editing");
    return m_queue.enqueue(task,[provider,request,resolutionError](GenerationQueue::Done callback) {
        if(!resolutionError.isEmpty()){callback(false,{},resolutionError);return GenerationQueue::Cancel{};}
        if(!provider.dispatch){callback(false,{},"Image provider is not registered: "+request.provider);return GenerationQueue::Cancel{};}
        return provider.dispatch(request,std::move(callback));
    },std::move(done),provider.awaitCancellation);
}
QStringList ImageExecutionService::submitFrames(QVector<EditorFrame> frames,const QString& token,FrameDone onFrame,RunDone onRun) {
    struct Run {FrameRunSummary summary;FrameDone onFrame;RunDone onRun;};
    auto run=std::make_shared<Run>();run->summary.total=int(frames.size());run->onFrame=std::move(onFrame);run->onRun=std::move(onRun);
    if(frames.isEmpty()) {
        run->summary.error="No frames selected.";
        QTimer::singleShot(0,&m_queue,[run]{if(run->onRun)run->onRun(run->summary);});return {};
    }
    QStringList ids;
    for(auto frame:frames) {
        frame.request.frame=frame.index;frame.request.generationToken=token;
        ids<<submit(frame.request,[run,index=frame.index](bool ok,const QString& path,const QString& error) {
            if(ok)++run->summary.succeeded;
            else if(error=="Cancelled")++run->summary.cancelled;
            else ++run->summary.failed;
            if(!ok && run->summary.error.isEmpty())run->summary.error=error.isEmpty()?"Image frame failed.":error;
            if(run->onFrame)run->onFrame(index,ok,path,error);
            if(run->summary.succeeded+run->summary.failed+run->summary.cancelled==run->summary.total && run->onRun)run->onRun(run->summary);
        });
    }
    return ids;
}
void ImageExecutionService::cancel(const QStringList& ids){for(const auto& id:ids)m_queue.cancel(id);}
}
