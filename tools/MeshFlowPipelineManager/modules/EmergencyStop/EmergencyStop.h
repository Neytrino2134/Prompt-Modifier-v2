#pragma once
#include <QString>
#include <QStringList>

// The owner's emergency stop for Unreal and UEFN work. It runs in its own thread, not in
// the tool pool, which may be fully occupied by the jobs being stopped.
namespace MeshFlow::Emergency {

struct Options {
    int uePort=8008;
    int uefnPort=8001;
    QStringList packRoots;     // packs whose running UEFN import gets a STOP file
    bool forceClose=false;     // also end the editor processes that listen on those ports
};
struct Report {
    QStringList done;
    QStringList problems;
};

// Writes STOP next to every BatchReport.json that is still running; returns those folders.
// The importer inside UEFN reads it before each mesh, whether or not an editor answers.
QStringList requestUefnStop(const QStringList& packRoots);
// PowerShell that ends the plugin's external UEFN exporters / the editors on two ports.
QString exporterKillScript();
QString editorKillScript(int uePort,int uefnPort);
// Blocking: call from a worker thread.
Report stopUnreal(const Options& options);
}
