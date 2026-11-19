#include "MeshFlowLauncher.h"
#include "../meshflow/MeshFlowIpc.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>

namespace App::MeshFlowLauncher {
namespace {
// PM2's own settings store (same organisation/application as the rest of PM2).
#define PM2_SETTINGS QSettings s("PromptModifier2","PromptModifierApp")
}
QString defaultExecutablePath() {
    return QDir(QCoreApplication::applicationDirPath()).filePath(MeshFlowIpc::ExecutableName);
}
QString executablePath() {
    PM2_SETTINGS;
    const QString configured=s.value("meshflow/executable_path").toString().trimmed();
    return configured.isEmpty()?defaultExecutablePath():configured;
}
void setExecutablePath(const QString& path) {
    PM2_SETTINGS;
    if(path.trimmed().isEmpty() || QFileInfo(path)==QFileInfo(defaultExecutablePath()))s.remove("meshflow/executable_path");
    else s.setValue("meshflow/executable_path",QDir::cleanPath(path.trimmed()));
}
bool reuseRunningWindow() {PM2_SETTINGS;return s.value("meshflow/reuse_running",true).toBool();}
void setReuseRunningWindow(bool reuse) {PM2_SETTINGS;s.setValue("meshflow/reuse_running",reuse);}

void chooseExecutable(QWidget* parent) {
    const QFileInfo current(executablePath());
    const QString picked=QFileDialog::getOpenFileName(parent,"Locate MeshFlow Pipeline Manager",
        current.absolutePath(),"MeshFlow Pipeline Manager (MeshFlowPipelineManager.exe);;Programs (*.exe)");
    if(!picked.isEmpty())setExecutablePath(picked);
}

void launch(QWidget* parent) {
    // A running MeshFlow comes to front instead of a second copy (when enabled).
    if(reuseRunningWindow() && MeshFlowIpc::sendToRunning(MeshFlowIpc::TypeActivate))return;
    const QFileInfo exe(executablePath());
    if(!exe.isFile()) {
        QMessageBox box(QMessageBox::Warning,"MeshFlow Pipeline Manager",
            QStringLiteral("MeshFlow Pipeline Manager was not found at:\n%1\n\n"
                           "Build the MeshFlowPipelineManager target (it is placed next to PromptModifier2.exe) "
                           "or choose the executable.").arg(QDir::toNativeSeparators(exe.absoluteFilePath())),
            QMessageBox::Close,parent);
        auto* locate=box.addButton("Choose Executable...",QMessageBox::ActionRole);
        box.exec();
        if(box.clickedButton()==locate) {
            chooseExecutable(parent);
            if(QFileInfo(executablePath()).isFile())launch(parent);
        }
        return;
    }
    if(!QProcess::startDetached(exe.absoluteFilePath(),{},exe.absolutePath()))
        QMessageBox::warning(parent,"MeshFlow Pipeline Manager",
            QStringLiteral("Could not start:\n%1").arg(QDir::toNativeSeparators(exe.absoluteFilePath())));
}
}
