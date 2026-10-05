#include "ImageExecutionService.h"
#include <QTimer>
#include <memory>

namespace Services {
void ImageExecutionService::registerProvider(const QString& id,Dispatch dispatch,Normalize normalize,const QString& resourceGroup,bool awaitCancellation) {
    m_providers.insert(id,{std::move(dispatch),std::move(normalize),resourceGroup,awaitCancellation});
}
void ImageExecutionService::registerResolver(const QString& id,Resolve resolve) { m_resolvers.insert(id,std::move(resolve)); }
void ImageExecutionService::registerResultProvider(const QString& id,ResultDispatch dispatch,const QString& resourceGroup,bool awaitCancellation,Snapshot snapshot) {
    Provider provider;provider.snapshot=std::move(snapshot);provider.resultDispatch=std::move(dispatch);provider.resourceGroup=resourceGroup;provider.awaitCancellation=awaitCancellation;m_providers.insert(id,std::move(provider));
}
QString ImageExecutionService::submit(ImageRequest request,GenerationQueue::Done done) {
    return submitResult(std::move(request),[done=std::move(done)](bool ok,const ImageResult& result,const QString& error){if(done)done(ok,result.primary(),error);});
}
QString ImageExecutionService::submitResult(ImageRequest request,ResultDone done) {
    const auto logicalProvider=request.provider;
    QString resolutionError;const auto resolver=m_resolvers.value(request.provider);
    if(resolver && !resolver(request,resolutionError) && resolutionError.isEmpty())resolutionError="Provider profile resolution failed.";
    const auto provider=m_providers.value(request.provider);if(provider.normalize)provider.normalize(request);
    if(resolutionError.isEmpty() && provider.snapshot && !provider.snapshot(request,resolutionError) && resolutionError.isEmpty())resolutionError="Input snapshot failed.";
    GenerationTask task;task.node=request.nodeTitle;task.model=request.model;task.prompt=request.prompt;
    task.owner=request.owner;task.frame=request.frame;task.generationToken=request.generationToken;
    task.provider=request.provider;task.resourceGroup=provider.resourceGroup;
    task.requestSnapshot=request.recipe();task.requestSnapshot["provider"]=logicalProvider;task.requestSnapshot["resolvedProvider"]=request.provider;
    task.kind=request.images.isEmpty()?"Image generation":(!request.maskPath.isEmpty()?"Masked editing":"Image editing");
    struct Completion {ImageResult result;QString id;bool finished{false};};auto state=std::make_shared<Completion>();
    state->id=m_queue.enqueue(task,[this,provider,request,resolutionError,state](GenerationQueue::Done callback){
        if(!resolutionError.isEmpty()){callback(false,{},resolutionError);return GenerationQueue::Cancel{};}
        auto finish=[this,state,callback](bool ok,const ImageResult& result,const QString& error){
            if(state->finished)return;state->finished=true;state->result=ok?result:ImageResult{};
            if(ok)m_queue.setResultDetails(state->id,result.paths,result.artifacts);
            callback(ok,ok?result.primary():QString(),error);
        };
        if(provider.resultDispatch)return provider.resultDispatch(request,std::move(finish));
        if(!provider.dispatch){callback(false,{},"Image provider is not registered: "+request.provider);return GenerationQueue::Cancel{};}
        return provider.dispatch(request,[finish](bool ok,const QString& path,const QString& error){ImageResult result;if(ok)result.paths<<path;finish(ok,result,error);});
    },[state,done=std::move(done)](bool ok,const QString&,const QString& error){if(done)done(ok,ok?state->result:ImageResult{},error);},provider.awaitCancellation);
    return state->id;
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
