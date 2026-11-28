#pragma once
#include "core/ToolTypes.h"
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QTimer;

namespace MeshFlow {
class ToolCall;
class ToolDispatcher;
}

namespace MeshFlow::Queue {
// Queue stages in order: prepare, blender, unreal, uefn, package, media, listing, draft.
const QStringList& queueStages();

enum class StepStatus { Pending, Running, Done, Waiting, Failed, Cancelled };
QString statusName(StepStatus status);

struct Step {
    QString stage;
    StepStatus status=StepStatus::Pending;
    QString message;
    double seconds=-1;     // wall time of this run
    QString jobId;         // blender: the pipeline job followed
};
struct Item {
    QString packRoot;
    QList<Step> steps;
    QJsonObject blender;                   // start options of this pack, over the queue's
    bool finished() const;                 // every step done
    const Step* current() const;           // the first step that is not done
};
struct Options {
    QJsonObject blender;                   // options of blender.pipeline_start
    bool closeBlender=true;                // close the Blender the queue started once its job completed
    QJsonObject toJson() const {return {{"blender",blender},{"close_blender",closeBlender}};}
    static Options fromJson(const QJsonObject& json) {return {json.value("blender").toObject(),json.value("close_blender").toBool(true)};}
};

// Runs the production stages of several packs one at a time through the registered tools.
// A stage already satisfied by the pack's files is skipped; a failed or waiting step blocks
// only its pack. It never submits a listing for review. Lives in the GUI thread.
class TaskQueue final : public QObject {
    Q_OBJECT
public:
    // stateFile keeps the queue across restarts; empty = memory only.
    explicit TaskQueue(ToolDispatcher& dispatcher,QString stateFile={},QObject* parent=nullptr);
    const QList<Item>& items() const {return m_items;}
    Options options() const {return m_options;}
    void setOptions(const Options& options);
    // Adds the packs with these stages (queue order); a pack already queued gets its steps replaced.
    // Returns how many were added or updated.
    // blender: start options for these packs only.
    int add(const QStringList& packRoots,const QStringList& stages,const QJsonObject& blender={});
    bool isRunning() const {return m_running;}
    bool halted() const;          // the emergency stop is active: start() does nothing
    bool isBusy() const {return m_activeItem>=0;}
    int activeItem() const {return m_activeItem;}
    // True when a pending step of the queue writes to Fab.
    bool writesToFab() const;
    void start();
    void pause();                 // finish the current step, then stop
    void stop();                  // cancel the current step
    void retry(int index);        // waiting, failed and cancelled steps become pending
    void remove(int index);
    void move(int index,int delta);
    void clearFinished();
    // Blender is followed by polling; tests use a shorter interval.
    void setPollInterval(int ms);
    // The running app takes the Blender Processing page's saved start choices as the base.
    void setUseSavedOptions(bool use) {m_useSavedOptions=use;}
signals:
    void changed();
    void log(MeshFlow::LogLevel level,const QString& message);
    // The queue stopped: nothing left to run (finished) or paused / stopped by the user.
    // done and blocked count the packs worked on since start().
    void stopped(int done,int blocked,bool finished);
private:
    void next();
    void run(int item,int step);
    void call(const QString& tool,const QJsonObject& arguments,std::function<void(const ToolResult&)> done);
    void runBlender();
    void pollBlender();
    void runDraft();
    void finishStep(StepStatus status,const QString& message);
    void halt(bool finished);
    Step* activeStep();
    QString activePack() const;
    void load();
    void save() const;

    ToolDispatcher& m_dispatcher;
    QString m_stateFile;
    QList<Item> m_items;
    Options m_options;
    bool m_useSavedOptions=false;
    QStringList m_worked;         // pack folders with a step run since start()
    bool m_running=false;
    bool m_pauseRequested=false;
    int m_activeItem=-1;
    int m_activeStep=-1;
    QElapsedTimer m_stepTimer;
    QPointer<ToolCall> m_call;
    QTimer* m_poll=nullptr;
    qint64 m_blenderPid=0;
    int m_busyWaits=0;
    QString m_draftSubstep;       // the upload step just run, to stop a loop on one that never records
};
}
