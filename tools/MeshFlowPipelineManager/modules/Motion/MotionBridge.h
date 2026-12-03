#pragma once
#include "core/ToolTypes.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace MeshFlow {
class ToolRegistry;
}

// MeshFlow Motion bridge: the Media Gallery stage made by MeshFlow Motion (static Fab gallery and
// promo video). PM starts Motion with `MeshFlow Motion.exe --agent-request <request.json>`; Motion
// runs one tool without a window, writes its state to result_path (queued → running → done |
// failed | cancelled) and records the run in <pack>/meshflow.project.json itself.
// Gallery images go to <pack>/Output/MediaGallery/FAB with gallery.manifest.json.
namespace MeshFlow::Motion {

// Where MeshFlow Motion is. QSettings "motion/executable"; empty means "find it".
struct MotionConfig {
    QString executable;
    static MotionConfig load();
    void save() const;
    // The configured executable when it exists, else the first one found: MESHFLOW_MOTION_EXE,
    // the uninstall entry of "MeshFlow Motion", the default per-user and per-machine folders.
    QString resolvedExecutable() const;
};
QStringList candidateExecutables();

// {available, executable, configured, reason}.
QJsonObject motionStatus();

// One Motion agent call. Blocks the calling (worker) thread until Motion finishes; reports
// Motion's progress and log through the context; cancelling writes <result>.cancel.
// The pack folder (if any) is granted to Motion; writing tools are sent approved.
ToolResult runMotionTool(const QString& tool,const QJsonObject& arguments,const QString& packRoot,ToolContext& context);

// Opens the pack in Motion's Media Gallery (`--open-pack`), reusing a running Motion.
QString openPackInMotion(const QString& packRoot);

void registerTools(ToolRegistry& registry);
}
