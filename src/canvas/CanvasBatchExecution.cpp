#include "CanvasWidgetSupport.h"
#include "services/ThreeDNodeRequest.h"

namespace UI {

void CanvasWidget::triggerBatchPrepareSlice(const std::shared_ptr<Canvas::NodeEntity> &node, bool sliceAll) {
    if (!node)
        return;
    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);

    QString outDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/slices";
    QDir().mkpath(outDir);

    if (sliceAll) {
        int totalSlices = 0;
        for (const auto &imgPath : state.inputImages) {
            auto slices = state.sliceImage(imgPath, outDir);
            for (const auto &s : slices) {
                if (!state.slicedImages.contains(s))
                    state.slicedImages.append(s);
            }
            totalSlices += slices.size();
            if (!slices.isEmpty()) {
                state.activeViews.front = slices.value(0);
                state.activeViews.back = slices.value(1);
                state.activeViews.left = slices.value(2);
                state.activeViews.right = slices.value(3);
                state.mutedViews = {};
                state.addPackFromActiveViews();
            }
        }
        emit statusMessageChanged(
            QString("Batch sliced %1 images into %2 slices").arg(state.inputImages.size()).arg(totalSlices));
    } else {
        if (state.selectedInputIndex >= 0 && state.selectedInputIndex < state.inputImages.size()) {
            QString srcPath = state.inputImages[state.selectedInputIndex];
            auto slices = state.sliceImage(srcPath, outDir);
            state.slicedImages = slices;

            // Auto-assign to views if enabled
            if (state.autoSendToViews && !slices.isEmpty()) {
                state.activeViews.front = slices.value(0);
                state.activeViews.back = slices.value(1);
                state.activeViews.left = slices.value(2);
                state.activeViews.right = slices.value(3);
            }
            emit statusMessageChanged(QString("Sliced image into %1 views").arg(slices.size()));
        } else {
            emit statusMessageChanged("No source image selected to slice");
            return;
        }
    }

    m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::triggerBatchPrepare3DBatch(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);

    if (state.isBatchRunning) {
        if (m_activeBatchPrepareNode.lock() != node) {
            emit statusMessageChanged("This batch belongs to another canvas or session");
            return;
        }
        Services::Batch3DExecutionService::instance().cancelBatch();
        state = Core::Batch::BatchPrepareNodeState::fromNode(*node);
        state.isBatchRunning = false;
        state.saveToNode(*node);
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Cancelled 3D batch generation");
        return;
    }

    QString error;
    Canvas::EntityId nodeId = node->getId();

    QPointer<CanvasWidget> guard(this);
    auto weak = std::weak_ptr<Canvas::NodeEntity>(node);
    auto lifetime = m_scene.lifetime();
    auto changed = [guard, weak, lifetime, nodeId](const Core::Batch::BatchPrepareNodeState &execution) {
        if (!guard || lifetime.expired()) {
            Services::Batch3DExecutionService::instance().cancelBatch();
            return;
        }
        auto n = weak.lock();
        if (!n || guard->m_scene.getEntity(nodeId) != n) {
            Services::Batch3DExecutionService::instance().cancelBatch();
            return;
        }
        auto current = Core::Batch::BatchPrepareNodeState::fromNode(*n);
        for (auto &p : current.packs)
            for (const auto &result : execution.packs)
                if (p.id == result.id) {
                    p.taskId = result.taskId;
                    p.status = result.status;
                    p.progress = result.progress;
                    p.modelUrl = result.modelUrl;
                    p.renderedImageUrl = result.renderedImageUrl;
                    p.error = result.error;
                }
        current.isBatchRunning = execution.isBatchRunning;
        current.batchProgressCompleted = execution.batchProgressCompleted;
        current.batchProgressTotal = execution.batchProgressTotal;
        current.batchProgressPercent = execution.batchProgressPercent;
        current.saveToNode(*n);
        n->markDirty();
        guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
        guard->update();
    };
    auto done = [guard, weak, lifetime](int succ, int fail) {
        if (guard && guard->m_activeBatchPrepareNode.lock() == weak.lock())
            guard->m_activeBatchPrepareNode.reset();
        if (guard && !lifetime.expired() && !weak.expired())
            emit guard->statusMessageChanged(
                QString("3D Batch: %1 succeeded, %2 failed/interrupted").arg(succ).arg(fail));
    };
    auto checkpoint = QString::fromStdString(node->getProperty("batch_checkpoint_id"));
    if (checkpoint.isEmpty()) {
        checkpoint = QUuid::createUuid().toString(QUuid::WithoutBraces);
        node->setProperty("batch_checkpoint_id", checkpoint.toStdString());
    }
    // Provider: the node's own threed_provider, else a 3D Generation node wired to it, else Tripo.
    // Packs with remote tasks still open keep the provider they were submitted to.
    std::shared_ptr<Canvas::NodeEntity> source;
    if (!node->getProperty("threed_provider", "").empty()) source = node;
    for (const auto &connection : m_scene.getConnectionsForNode(nodeId)) {
        if (source) break;
        const auto other = connection->getFromNodeId() == nodeId ? connection->getToNodeId() : connection->getFromNodeId();
        auto candidate = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(other));
        if (candidate && candidate->getKind() == Canvas::NodeKind::ThreeDGenerator) source = candidate;
    }
    QString providerId = source ? Services::ThreeDNode::providerId(*source) : QString(Services::ThreeDProviders::kDefault);
    bool openTasks = false;
    for (const auto &p : state.packs)
        openTasks |= p.enabled && !p.taskId.isEmpty() && p.status != "success" && p.status != "failed";
    const auto pinned = QString::fromStdString(node->getProperty("batch_provider", ""));
    if (openTasks && !pinned.isEmpty()) providerId = Services::ThreeDProviders::normalizeId(pinned);
    const Services::ThreeDRequest settings = source ? Services::ThreeDNode::settings(*source) : Services::ThreeDRequest{};
    bool started = Services::Batch3DExecutionService::instance().startBatch(state, {}, {}, done, &error,
                                                                            changed, checkpoint, providerId, settings);
    if (started) node->setProperty("batch_provider", providerId.toStdString());
    if (!started) {
        emit statusMessageChanged("Failed to start 3D Batch: " + error);
        return;
    }

    m_activeBatchPrepareNode = node;
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
    update();
    emit statusMessageChanged("Started 3D Batch Generation...");
}

void CanvasWidget::triggerBatchPrepareZip(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);
    if (state.packs.empty()) {
        emit statusMessageChanged("No packs available to export");
        return;
    }

    QString defaultName =
        QString("%1_batch_packs.zip").arg(state.assetBaseName.isEmpty() ? "asset" : state.assetBaseName);
    QString target =
        Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip, defaultName);
    if (target.isEmpty())
        return;

    QString error;
    bool ok = Services::Batch3DExecutionService::exportBatchPacksZip(state.packs, state.assetBaseName, target,
                                                                     &error);
    if (ok) {
        node->setProperty("batch_zip_path", target.toStdString());
        emit statusMessageChanged("Exported batch packs to: " + target);
    } else {
        emit statusMessageChanged("ZIP export failed: " + error);
    }
}

} // namespace UI
