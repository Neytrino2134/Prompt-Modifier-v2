#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QString>
#include <QVector>
#include <QHash>
#include <functional>
#include <memory>
#include "core/batch/BatchPrepareNodeState.h"
#include <QTemporaryDir>

namespace Services {

class TripoClient;

struct BatchJobProgress {
    int total{0};
    int completed{0};
    int failed{0};
    int running{0};
    int percent{0};
};

class Batch3DExecutionService : public QObject {
    Q_OBJECT

public:
    static Batch3DExecutionService& instance();
    explicit Batch3DExecutionService(TripoClient& client, QObject* parent=nullptr);
    ~Batch3DExecutionService() override;
    using StateCallback = std::function<void(const Core::Batch::BatchPrepareNodeState&)>;

    using ProgressCallback = std::function<void(const QString& packId, int percent)>;
    using PackFinishedCallback = std::function<void(const QString& packId, bool ok, const QString& modelUrl, const QString& renderedUrl, const QString& error)>;
    using BatchFinishedCallback = std::function<void(int succeeded, int failed)>;

    // Start 3D batch generation for all enabled packs in the state
    bool startBatch(
        const Core::Batch::BatchPrepareNodeState& state,
        ProgressCallback onProgress,
        PackFinishedCallback onPackFinished,
        BatchFinishedCallback onBatchFinished,
        QString* error = nullptr,
        StateCallback onState = {},
        const QString& checkpointId = {}
    );

    bool loadCheckpoint(const QString& checkpointId, Core::Batch::BatchPrepareNodeState* state, QString* error=nullptr) const;
    void cancelBatch();
    bool isRunning() const { return m_isRunning; }

    // Export packs and their views into a ZIP archive
    static bool exportBatchPacksZip(
        const std::vector<Core::Batch::BatchPreparePack>& packs,
        const QString& assetBaseName,
        const QString& destinationZipPath,
        QString* error = nullptr
    );

signals:
    void batchProgressChanged(int completed, int total, int percent);
    void batchCompleted(int succeeded, int failed);

private:
    TripoClient& m_client;
    quint64 m_epoch{0};
    QString m_checkpointId;
    bool m_checkpointFailed{false};
    std::unique_ptr<QTemporaryDir> m_inputSnapshot;
    Core::Batch::BatchPrepareNodeState m_state;
    StateCallback m_onState;
    void publish();
    void complete();
    void processNextQueue();

    bool m_isRunning{false};
    std::vector<Core::Batch::BatchPreparePack> m_pendingPacks;
    QHash<QString, QString> m_activeTasks; // packId -> taskId
    int m_totalCount{0};
    int m_completedCount{0};
    int m_failedCount{0};

    ProgressCallback m_onProgress;
    PackFinishedCallback m_onPackFinished;
    BatchFinishedCallback m_onBatchFinished;
};

} // namespace Services
