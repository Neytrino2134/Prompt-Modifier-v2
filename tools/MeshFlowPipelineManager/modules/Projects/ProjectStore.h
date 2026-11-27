#pragma once
#include "core/ToolTypes.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

namespace MeshFlow {
class ToolDispatcher;
class ToolRegistry;
}

namespace MeshFlow::Projects {
// MeshFlow's own database of the pack library: <AppLocalData>/projects.json
//   {library, updated_at, packs:[inspectPack() records]}
// A pack that disappears from disk stays, marked "missing". Safe to use from worker threads.
class ProjectStore {
public:
    explicit ProjectStore(QString file=defaultFile());
    static QString defaultFile();
    static QString defaultLibrary();
    QString file() const {return m_file;}
    QString library() const;
    QJsonArray packs() const;
    QString updatedAt() const;
    // Re-reads every pack of the library (or of the given folder, which becomes the library).
    QJsonObject scan(const QString& libraryFolder,QString* error);
    // Writes publication / notes / excluded into the pack's project file and refreshes it here.
    // Keys: status ("auto" returns to the automatic state), submitted_at, published_at, notes, excluded.
    QJsonObject setState(const QString& packRoot,const QJsonObject& changes,QString* error);
    // Forgets a pack (deleted by the user): it leaves the statistics.
    bool remove(const QString& packRoot,QString* error);
    // Reads one pack again and stores it (restored, or changed).
    bool refresh(const QString& packRoot,QString* error);
    // A stage run MeshFlow measured; kept in the pack's project file.
    void recordRun(const QString& packRoot,const QString& stage,const QString& tool,const QDateTime& startedAt,double seconds,bool ok,bool agent);
private:
    QJsonObject read() const;
    bool write(const QJsonObject& data,QString* error) const;
    QString m_file;
};

// Totals over the records: counted (not excluded, present) packs, unique assets by publication
// state, measured machine time per stage and per asset, assets per production month.
QJsonObject statistics(const QJsonArray& packs);
// "1 h 02 min", "5 min 07 s", "42 s"; "—" below zero.
QString durationText(double seconds);

// projects.scan, projects.list, projects.stats, projects.set_state
void registerTools(ToolRegistry& registry,const QString& storeFile={});

// Times the tools whose stages leave no report of their own (prepare, package, media,
// listing, Fab upload) and records the run with the pack. Lives in the dispatcher's thread.
class RunRecorder final : public QObject {
public:
    explicit RunRecorder(ToolDispatcher& dispatcher,QString storeFile={},QObject* parent=nullptr);
    // The pipeline stage a tool's run is charged to; empty = not recorded.
    static QString stageOfTool(const QString& toolId);
private:
    QString m_storeFile;
};
}
