#include "CanvasWidgetSupport.h"
#include "BatchPreparePressContext.h"

namespace UI {

bool CanvasWidget::handleBatchSlicePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                         float localY, QMouseEvent *event,
                                         BatchPreparePressContext &context) {
    auto &state = context.state;
    const float nw = context.nw, nh = context.nh, contentY = context.contentY, topBarH = context.topBarH,
                contentW = context.contentW;
    const float colGap = context.colGap, colY = context.colY, colH = context.colH, colW = context.colW;
    const float col1X = 10.0f;
    // ---- Column 2: Slice ----
    float col2X = col1X + colW + colGap;
    float c2BodyY = colY + 28.0f;

    // Preset pills
    const QStringList presets = {"2x2", "1x4", "1x3", "1x2"};
    float pillW = (colW - 16.0f) * 0.5f;
    float pillH = 18.0f;
    for (int i = 0; i < presets.size(); ++i) {
        float px = col2X + 6.0f + (i % 2) * (pillW + 4.0f);
        float py = c2BodyY + (i / 2) * (pillH + 4.0f);
        QRectF pr(px, py, pillW, pillH);
        if (pr.contains(localX, localY)) {
            state.gridConfig.applyPreset(presets[i]);
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
    }

    float infoY = c2BodyY + 2 * (pillH + 4.0f) + 4.0f;
    if (QRectF(col2X + 6, infoY, colW - 12, 18).contains(localX, localY)) {
        showBatchPrepareMenu(node, event->globalPosition().toPoint());
        return true;
    }
    float actionBtnY = infoY + 22.0f;
    QRectF sliceCurrentBtn(col2X + 6.0f, actionBtnY, colW - 12.0f, 24.0f);
    if (sliceCurrentBtn.contains(localX, localY)) {
        triggerBatchPrepareSlice(node, false);
        return true;
    }

    QRectF sliceAllBtn(col2X + 6.0f, actionBtnY + 28.0f, colW - 12.0f, 22.0f);
    if (sliceAllBtn.contains(localX, localY)) {
        triggerBatchPrepareSlice(node, true);
        return true;
    }

    const float previewsY = actionBtnY + 56.0f;
    const int sliceFirst = QString::fromStdString(node->getProperty("batch_slice_scroll", "0")).toInt();
    for (int i = 0; i < 4 && sliceFirst + i < state.slicedImages.size(); ++i) {
        QRectF r(col2X + 6 + (i % 2) * ((colW - 16) * 0.5f + 4), previewsY + (i / 2) * 50, (colW - 16) * 0.5f,
                 46);
        if (r.contains(localX, localY)) {
            state.selectedSliceIndex = sliceFirst + i;
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            showBatchPrepareMenu(node, event->globalPosition().toPoint());
            return true;
        }
    }

    return false;
}
} // namespace UI
