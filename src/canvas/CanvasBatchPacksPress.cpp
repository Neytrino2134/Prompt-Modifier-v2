#include "CanvasWidgetSupport.h"
#include "BatchPreparePressContext.h"

namespace UI {

bool CanvasWidget::handleBatchPacksPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                         float localY, QMouseEvent *event,
                                         BatchPreparePressContext &context) {
    auto &state = context.state;
    const float nw = context.nw, nh = context.nh, contentY = context.contentY, topBarH = context.topBarH,
                contentW = context.contentW;
    const float colGap = context.colGap, colY = context.colY, colH = context.colH, colW = context.colW;
    const float col1X = 10.0f;
    const float col2X = 10.0f + colW + colGap;
    const float col3X = 10.0f + 2.0f * (colW + colGap);
    // ---- Column 4: Packs & 3D Batch ----
    float col4X = col3X + colW + colGap;
    float c4BodyY = colY + 28.0f;

    // All / None / Invert
    float qbW = (colW - 20.0f) / 3.0f;
    float qbH = 16.0f;
    QRectF allBtn(col4X + 6.0f, c4BodyY, qbW, qbH);
    if (allBtn.contains(localX, localY)) {
        state.setAllPacksEnabled(true);
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return true;
    }
    QRectF noneBtn(col4X + 6.0f + qbW + 4.0f, c4BodyY, qbW, qbH);
    if (noneBtn.contains(localX, localY)) {
        state.setAllPacksEnabled(false);
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return true;
    }
    QRectF invBtn(col4X + 6.0f + 2 * (qbW + 4.0f), c4BodyY, qbW, qbH);
    if (invBtn.contains(localX, localY)) {
        state.invertPacksSelection();
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return true;
    }

    // Packs selection / checkbox
    float pListY = c4BodyY + qbH + 6.0f;
    float packItemH = 26.0f;
    int firstPack = std::clamp(QString::fromStdString(node->getProperty("batch_pack_scroll", "0")).toInt(), 0,
                               std::max(0, int(state.packs.size()) - 6));
    int maxPacks = std::min(firstPack + 6, static_cast<int>(state.packs.size()));
    for (int i = firstPack; i < maxPacks; ++i) {
        float py = pListY + 4.0f + (i - firstPack) * (packItemH + 2.0f);
        QRectF pr(col4X + 6.0f, py, colW - 12.0f, packItemH);
        QRectF chkR(pr.left() + 4.0f, py + 5.0f, 14.0f, 14.0f);
        if (chkR.contains(localX, localY)) {
            state.packs[i].enabled = !state.packs[i].enabled;
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
        if (pr.contains(localX, localY)) {
            state.selectPack(state.packs[i].id);
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
    }

    // Bottom actions: Export ZIP / 3D Batch
    float btmActionY = colY + colH - 52.0f;
    QRectF zipBtn(col4X + 6.0f, btmActionY, colW - 12.0f, 22.0f);
    if (zipBtn.contains(localX, localY)) {
        triggerBatchPrepareZip(node);
        return true;
    }

    QRectF batchBtn(col4X + 6.0f, btmActionY + 26.0f, colW - 12.0f, 24.0f);
    if (batchBtn.contains(localX, localY)) {
        triggerBatchPrepare3DBatch(node);
        return true;
    }

    return false;
}
} // namespace UI
