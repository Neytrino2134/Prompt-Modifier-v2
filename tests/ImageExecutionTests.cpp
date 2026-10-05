#include "services/ImageExecutionService.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <stdexcept>
#include <iostream>
using namespace Services;
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void drain(){for(int i=0;i<15;++i)QCoreApplication::processEvents();}
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir;GenerationQueue queue(dir.filePath("queue.json"));queue.setConcurrency(3);queue.setResourceConcurrency("gpu",1);
        ImageExecutionService service(queue);QVector<ImageRequest> started;QHash<int,GenerationQueue::Done> pending;int cancellations=0;
        service.registerProvider("local",[&](const ImageRequest& r,GenerationQueue::Done done){started<<r;pending[r.frame]=done;return [&]{++cancellations;};}, {},"gpu");
        service.registerProvider("cloud",[&](const ImageRequest& r,GenerationQueue::Done done){started<<r;done(true,"cloud.png",{});return GenerationQueue::Cancel{};});
        ImageRequest input;input.provider="local";input.prompt="immutable prompt";input.images={"original;name.png"};input.owner="document:42";
        QVector<EditorFrame> frames{{2,input},{7,input}};int frameEvents=0,runEvents=0;FrameRunSummary summary;
        const auto ids=service.submitFrames(frames,"run-token",[&](int,bool,const QString&,const QString&){++frameEvents;},[&](const FrameRunSummary& s){summary=s;++runEvents;});
        frames[0].request.prompt="modified after enqueue";frames.clear();
        // Replacing a provider cannot reroute already queued immutable requests.
        service.registerProvider("local",[](const ImageRequest&,GenerationQueue::Done done){done(false,{},"replacement must not execute");return GenerationQueue::Cancel{};});
        ImageRequest cloud=input;cloud.provider="cloud";cloud.frame=99;service.submit(cloud,{});drain();
        check(started.size()==2 && pending.contains(2) && !pending.contains(7),"GPU admission must not block independent cloud work");
        check(started[0].prompt=="immutable prompt" && started[0].images.first()=="original;name.png" && started[0].generationToken=="run-token","request/frame snapshot drifted");
        auto first=pending[2];first(true,"frame2.png",{});first(true,"late-duplicate.png",{});drain();
        check(pending.contains(7) && frameEvents==1,"next GPU task starts once after slot release");
        pending[7](true,"frame7.png",{});drain();
        check(runEvents==1 && summary.success() && summary.succeeded==2 && frameEvents==2,"group completes exactly once");
        check(queue.history().size()==3,"cloud and frame originals remain in history");
        check(queue.tasks()[0].owner=="document:42" && queue.tasks()[0].generationToken=="run-token" && queue.tasks()[0].provider=="local","journal provenance metadata");
        int finishEvents=0;service.registerProvider("local",[&](const ImageRequest& r,GenerationQueue::Done done){pending[r.frame]=done;return [&]{++cancellations;};},{},"gpu");
        const auto cancelled=service.submitFrames({{3,input},{8,input}},"cancel-token",{},[&](const FrameRunSummary& s){check(s.cancelled==2 && !s.success(),"cancellation aggregate");++finishEvents;});
        drain();auto late=pending[3];service.cancel(cancelled);late(true,"obsolete.png",{});drain();
        check(finishEvents==1 && cancellations==1 && !pending.contains(8),"queued/running cancellation and late callbacks");
        ImageRequest unknown=input;unknown.provider="missing";bool failed=false;service.submit(unknown,[&](bool ok,const QString&,const QString& error){failed=!ok && error.contains("not registered");});drain();check(failed,"unknown provider fails through queue");
        bool empty=false;service.submitFrames({},"empty",{},[&](const FrameRunSummary& s){empty=!s.success() && !s.error.isEmpty();});drain();check(empty,"empty group fails asynchronously");
        QFile file(dir.filePath("queue.json"));check(file.open(QIODevice::ReadOnly),"journal read");auto stored=QJsonDocument::fromJson(file.readAll()).object();check(stored["resourceLimits"].toObject()["gpu"].toInt()==1,"resource limits persisted");
        GenerationQueue restored(dir.filePath("queue.json"));check(restored.tasks()[0].provider=="local" && restored.tasks()[0].resourceGroup=="gpu","provider/resource restored");
        const auto recipe=restored.tasks()[0].requestSnapshot;
        check(recipe["schemaVersion"].toInt()==1 && recipe["prompt"]=="immutable prompt" && recipe["images"].toArray().first()=="original;name.png" && recipe["generationToken"]=="run-token","Persistent request recipe drifted or omitted originals/origin");
        GenerationQueue beforeDispatch(dir.filePath("before-dispatch.json"));bool workStarted=false;
        QObject::connect(&beforeDispatch,&GenerationQueue::changed,&app,[&]{for(const auto& task:beforeDispatch.tasks())if(task.state==TaskState::Running){beforeDispatch.cancel(task.id);break;}});
        GenerationTask task;beforeDispatch.enqueue(task,[&](GenerationQueue::Done){workStarted=true;return GenerationQueue::Cancel{};},{},true);drain();
        check(!workStarted && beforeDispatch.tasks()[0].state==TaskState::Cancelled,"cancel before transport dispatch must not hang awaiting acknowledgement");
        std::cout<<"PASS: immutable requests, sparse frame groups, provider registry, resource admission and cancellation\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
