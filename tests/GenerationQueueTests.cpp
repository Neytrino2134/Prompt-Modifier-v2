#include "services/GenerationQueue.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <iostream>
#include <stdexcept>

using namespace Services;
static void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
static void drain() { for(int i=0;i<12;++i) QCoreApplication::processEvents(); }
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir directory;
        const QString path=directory.path()+"/journal.json";
        GenerationQueue q(path); q.setConcurrency(1);
        GenerationQueue::Done finish1,finish2;
        int started=0,cancelled=0,notifications=0;
        GenerationTask task; task.prompt="Test prompt"; task.model="offline-fixture";
        task.requestSnapshot={{"schemaVersion",1},{"provider","comfy-local"},{"providerOptions",QJsonObject{{"serverUrl","http://localhost:8188/"}}}};
        auto id1=q.enqueue(task,[&](auto done) { ++started; finish1=done; return [&]{++cancelled;}; },[&](bool,const auto&,const auto&){++notifications;});
        auto id2=q.enqueue(task,[&](auto done) { ++started; finish2=done; return []{}; });
        drain(); check(started==1,"sequential capacity violated");
        check(q.cancel(id1),"running cancellation failed"); drain();
        check(started==2 && cancelled==1 && notifications==1,"cancel did not release capacity or notify exactly once");
        finish1(true,"late.png",{}); check(q.history().isEmpty(),"late reply resurrected cancellation");
        finish2(true,"actual.png",{}); drain(); check(q.history().size()==1,"real completion missing from history");
        q.clearFinished(); check(q.tasks().isEmpty() && q.history().size()==1,"queue clear erased history");
        q.setConcurrency(2);
        q.enqueue(task,[&](auto){++started; return []{};}); q.enqueue(task,[&](auto){++started; return []{};});
        drain(); check(started==4,"parallel capacity failed");
        {
            GenerationQueue restored(path);
            check(restored.history().size()==1,"persistent history lost");
            check(restored.history()[0].requestSnapshot==task.requestSnapshot,"History lost provider/workflow recipe");
            check(restored.tasks().size()==2,"persistent tasks lost");
            for(const auto& t:restored.tasks()) check(t.state==TaskState::Interrupted,"restart replayed paid work");
            const auto historyId=restored.history()[0].id;
            check(restored.removeHistory(historyId) && restored.history().isEmpty() && !restored.removeHistory(historyId),"Individual history deletion failed");
            restored.clearHistory(); check(restored.history().isEmpty(),"history clear failed");
        }
        GenerationQueue immediate({});
        immediate.enqueue(task,[](auto done){done(true,"sync.png",{});return []{};}); drain();
        check(immediate.tasks().first().state==TaskState::Completed,"synchronous completion broke scheduler");
        int queuedStarted=0;
        auto queued=immediate.enqueue(task,[&](auto){++queuedStarted;return []{};});
        check(immediate.cancel(queued),"queued cancellation failed"); drain(); check(queuedStarted==0,"cancelled queued work started");
        std::cout<<"PASS: sequential/parallel capacity, real cancellation, late reply suppression, persistence, restart, history, synchronous completion\n";
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
