#pragma once
#include <QString>

class QWidget;

// Starts MeshFlow Pipeline Manager (a separate executable, see
// tools/MeshFlowPipelineManager) from PM2's Tools menu. No persistent link: PM2 only
// launches it, or brings an already running window to front over the MeshFlow local
// channel (src/meshflow/MeshFlowIpc.h).
namespace App::MeshFlowLauncher {
QString defaultExecutablePath();          // next to PromptModifier2.exe
QString executablePath();                 // configured path, or the default
void setExecutablePath(const QString& path); // empty = back to the default
bool reuseRunningWindow();
void setReuseRunningWindow(bool reuse);
void launch(QWidget* parent);
void chooseExecutable(QWidget* parent);
}
