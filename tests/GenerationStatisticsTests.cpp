#include "services/GenerationStatistics.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QEventLoop>
#include <QTimer>
#include <QFile>
#include <stdexcept>
#include <iostream>
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){QCoreApplication app(argc,argv);try{
    QTemporaryDir temp;Services::GenerationQueue queue(temp.filePath("queue.json"));const auto path=temp.filePath("statistics.json");
    Services::GenerationStatistics stats(queue,path);Services::GenerationTask task;task.model="test-model";task.kind="Batch result";task.prompt="native test";task.outputs={"a.png","b.png"};task.requestSnapshot={{"aspectRatio","16:9"},{"resolution","2K"}};
    queue.enqueue(task,[](auto done){done(true,"a.png",{});return Services::GenerationQueue::Cancel{};});
    QEventLoop loop;QTimer::singleShot(30,&loop,&QEventLoop::quit);loop.exec();
    check(stats.records().size()==1,"completed generation recorded exactly once");auto record=stats.records().first().toObject();check(record["units"].toInt()==2&&record["mode"]=="Batch API"&&record["aspectRatio"]=="16:9","result count and request metadata retained");
    stats.synchronize();check(stats.records().size()==1,"repeated refresh does not duplicate statistics");queue.clearHistory();check(stats.records().size()==1,"gallery deletion must not remove lifetime statistics");
    {Services::GenerationStatistics reload(queue,path);check(reload.records().size()==1,"statistics persist across restart");}
    stats.clear();check(stats.records().isEmpty(),"explicit reset clears records");
    Services::GenerationTask three;three.kind="three_d_gen";three.model="Tripo H3.1";three.outputs={"mesh.glb","preview.png"};queue.enqueue(three,[](auto done){done(true,"mesh.glb",{});return Services::GenerationQueue::Cancel{};});QTimer::singleShot(30,&loop,&QEventLoop::quit);loop.exec();
    check(stats.records().size()==1&&stats.records().first().toObject()["units"].toInt()==1&&stats.records().first().toObject()["category"]=="3D Models","3D artifacts represent one model");stats.clear();stats.synchronize();check(stats.records().isEmpty(),"reset does not replay already-seen history");stats.synchronize(true);check(stats.records().size()==1,"explicit sync can rebuild from gallery");
    const auto invalid=temp.filePath("invalid.json");QFile broken(invalid);check(broken.open(QIODevice::WriteOnly),"fixture write");broken.write("broken statistics");broken.close();Services::GenerationStatistics corrupt(queue,invalid);corrupt.clear();broken.open(QIODevice::ReadOnly);check(broken.readAll()=="broken statistics","invalid existing journal must never be overwritten");
    std::cout<<"PASS: persistent statistics, exact counts, batch metadata, independent history, reset/sync, 3D and corrupt journal preservation\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
