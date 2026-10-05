#pragma once
#include "../core/execution/ImageExecutionPlan.h"
#include "GenerationQueue.h"
#include <QHash>

namespace Services {
// Owns dispatch and frame lifecycle; canvas/graph callbacks only project results.
class ImageExecutionService {
public:
    using ResultDone=std::function<void(bool,const ImageResult&,const QString&)>;
    using ResultDispatch=std::function<GenerationQueue::Cancel(const ImageRequest&,ResultDone)>;
    using Dispatch=std::function<GenerationQueue::Cancel(const ImageRequest&,GenerationQueue::Done)>;
    using Snapshot=std::function<bool(ImageRequest&,QString&)>;
    using Resolve=std::function<bool(ImageRequest&,QString&)>;
    using Normalize=std::function<void(ImageRequest&)>;
    using FrameDone=std::function<void(int,bool,const QString&,const QString&)>;
    using RunDone=std::function<void(const FrameRunSummary&)>;
    static ImageExecutionService& instance();
    explicit ImageExecutionService(GenerationQueue& queue):m_queue(queue) {}
    void registerProvider(const QString& id,Dispatch dispatch,Normalize normalize={},const QString& resourceGroup={},bool awaitCancellation=false);
    void registerResultProvider(const QString& id,ResultDispatch dispatch,const QString& resourceGroup={},bool awaitCancellation=false,Snapshot snapshot={});
    QString submitResult(ImageRequest request,ResultDone done);
    void registerResolver(const QString& id,Resolve resolve);
    QString submit(ImageRequest request,GenerationQueue::Done done);
    QStringList submitFrames(QVector<EditorFrame> frames,const QString& token,FrameDone onFrame,RunDone onRun);
    void cancel(const QStringList& ids);
private:
    struct Provider {Dispatch dispatch;Normalize normalize;QString resourceGroup;bool awaitCancellation{false};ResultDispatch resultDispatch;Snapshot snapshot;};
    GenerationQueue& m_queue;
    QHash<QString,Provider> m_providers;
    QHash<QString,Resolve> m_resolvers;
};
}
