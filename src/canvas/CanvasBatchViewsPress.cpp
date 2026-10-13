#include "CanvasWidgetSupport.h"
#include "BatchPreparePressContext.h"

namespace UI {

bool CanvasWidget::handleBatchViewsPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                         float localY, QMouseEvent *event,
                                         BatchPreparePressContext &context) {
    auto &state = context.state;
    const float nw = context.nw, nh = context.nh, contentY = context.contentY, topBarH = context.topBarH,
                contentW = context.contentW;
    const float colGap = context.colGap, colY = context.colY, colH = context.colH, colW = context.colW;
    const float col1X = 10.0f;
    const float col2X = 10.0f + colW + colGap;
    // ---- Column 3: Views ----
    float col3X = col2X + colW + colGap;
    float c3BodyY = colY + 28.0f;
    float vSlotH = 68.0f;
    const QString slotKeys[4] = {"front", "back", "left", "right"};
    for (int i = 0; i < 4; ++i) {
        float vy = c3BodyY + i * (vSlotH + 4.0f);
        QRectF vr(col3X + 6.0f, vy, colW - 12.0f, vSlotH);
        QRectF mutePill(vr.right() - 28.0f, vy + 3.0f, 24.0f, 14.0f);
        if (mutePill.contains(localX, localY)) {
            state.mutedViews.toggleMuted(slotKeys[i]);
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
    }

    for (int i = 0; i < 4; ++i)
        if (QRectF(col3X + 6, c3BodyY + i * (vSlotH + 4), colW - 12, vSlotH).contains(localX, localY)) {
            node->setProperty("batch_action_slot", slotKeys[i].toStdString());
            showBatchPrepareMenu(node, event->globalPosition().toPoint());
            return true;
        }
    // Save as Pack button
    float addPackBtnY = c3BodyY + 4 * (vSlotH + 4.0f) + 4.0f;
    QRectF addPackBtn(col3X + 6.0f, addPackBtnY, colW - 12.0f, 22.0f);
    if (addPackBtn.contains(localX, localY)) {
        state.addPackFromActiveViews();
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Saved pack: %1").arg(state.packs.back().name));
        return true;
    }

    return false;
}
} // namespace UI
