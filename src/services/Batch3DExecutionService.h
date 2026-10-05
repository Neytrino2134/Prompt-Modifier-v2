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

namespace Services {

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

    using ProgressCallback = std::function<void(const QString& packId, int percent)>;
    using PackFinishedCallback = std::function<void(const QString& packId, bool ok, const QString& modelUrl, const QString& renderedUrl, const QString& error)>;
    using BatchFinishedCallback = std::function<void(int succeeded, int failed)>;

    // Start 3D batch generation for all enabled packs in the state
    bool startBatch(
        const Core::Batch::BatchPrepareNodeState& state,
        ProgressCallback onProgress,
        PackFinishedCallback onPackFinished,
        BatchFinishedCallback onBatchFinished,
        QString* error = nullptr
    );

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
    Batch3DExecutionService() = default;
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
