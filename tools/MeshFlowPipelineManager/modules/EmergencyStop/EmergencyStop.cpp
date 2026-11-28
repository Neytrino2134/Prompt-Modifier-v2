#include "EmergencyStop.h"
#include "modules/UnrealIntegration/UnrealPipeline.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

namespace MeshFlow::Emergency {
namespace {
QStringList powershell(const QString& script,QStringList* problems) {
    QProcess process;
    process.start(QStringLiteral("powershell.exe"),{"-NoProfile","-NonInteractive","-Command",script});
    if(!process.waitForFinished(30000)) {
        process.kill();
        if(problems)*problems<<QStringLiteral("PowerShell did not finish: %1").arg(process.errorString());
        return {};
    }
    return QString::fromLocal8Bit(process.readAllStandardOutput()).split('\n',Qt::SkipEmptyParts);
}
}

QStringList requestUefnStop(const QStringList& packRoots) {
    QStringList stopped;
    for(const auto& root:packRoots) {
        if(root.isEmpty())continue;
        const QDir output(QDir::fromNativeSeparators(root)+"/!Unreal/FinalProject");
        for(const auto& folder:output.entryInfoList({"*_UEFN_*"},QDir::Dirs|QDir::NoDotAndDotDot)) {
            QFile report(folder.absoluteFilePath()+"/BatchReport.json");
            if(!report.open(QIODevice::ReadOnly))continue;
            if(QJsonDocument::fromJson(report.readAll()).object().value("status").toString()!=QLatin1String("running"))continue;
            QFile flag(folder.absoluteFilePath()+"/STOP");
            if(flag.open(QIODevice::WriteOnly) && flag.write("Emergency stop")>0)stopped<<folder.absoluteFilePath();
        }
    }
    stopped.removeDuplicates();
    return stopped;
}

QString exporterKillScript() {
    return QStringLiteral("Get-CimInstance Win32_Process -Filter \"Name='python.exe'\" | "
        "Where-Object { $_.CommandLine -like '*AssetPackPipeline*export_uefn.py*' } | "
        "ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue; \"UEFN exporter process $($_.ProcessId)\" }");
}

QString editorKillScript(int uePort,int uefnPort) {
    // Only an Unreal editor, and only the one serving a configured hub port.
    return QStringLiteral("foreach($port in %1,%2){ Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue | "
        "Select-Object -ExpandProperty OwningProcess -Unique | ForEach-Object { $p=Get-Process -Id $_ -ErrorAction SilentlyContinue; "
        "if($p -and $p.ProcessName -like 'UnrealEditor*'){ taskkill /T /F /PID $p.Id | Out-Null; \"$($p.ProcessName) (port $port)\" } } }")
        .arg(uePort).arg(uefnPort);
}

Report stopUnreal(const Options& options) {
    Report report;
    for(const auto& folder:requestUefnStop(options.packRoots))
        report.done<<QStringLiteral("UEFN import told to stop: %1").arg(QDir(folder).dirName());
    for(const auto& line:powershell(exporterKillScript(),&report.problems))report.done<<QStringLiteral("Ended %1").arg(line.trimmed());
    // The plugin cancels the editor's own jobs; a busy or frozen editor cannot answer.
    Unreal::McpClient editor(options.uePort);
    QString error;
    if(editor.initialize(&error,4000)) {
        const auto result=editor.pipeline(QStringLiteral("emergency_stop"),{},15000,&error).toObject();
        if(error.isEmpty()) {
            for(const auto& value:result.value("stopped").toArray())report.done<<QStringLiteral("Unreal stopped: %1").arg(value.toString());
            if(result.value("stopped").toArray().isEmpty())report.done<<QStringLiteral("Unreal had no running jobs.");
            for(const auto& value:result.value("errors").toArray())report.problems<<value.toString();
        }
    }
    if(!error.isEmpty() && !options.forceClose)
        report.problems<<QStringLiteral("Unreal did not take the stop command (%1). It may be busy, frozen or need plugin 0.36.0; "
                                        "force closing ends it.").arg(error);
    if(options.forceClose) {
        const auto closed=powershell(editorKillScript(options.uePort,options.uefnPort),&report.problems);
        for(const auto& line:closed)report.done<<QStringLiteral("Force closed %1").arg(line.trimmed());
        if(closed.isEmpty())report.done<<QStringLiteral("No Unreal or UEFN editor was listening on ports %1 / %2.").arg(options.uePort).arg(options.uefnPort);
    }
    return report;
}
}
