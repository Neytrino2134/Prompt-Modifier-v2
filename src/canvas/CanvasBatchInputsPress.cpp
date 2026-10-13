#include "CanvasWidgetSupport.h"
#include "BatchPreparePressContext.h"

namespace UI {

bool CanvasWidget::handleBatchInputsPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                          float localY, QMouseEvent *event,
                                          BatchPreparePressContext &context) {
    auto &state = context.state;
    const float nw = context.nw, nh = context.nh, contentY = context.contentY, topBarH = context.topBarH,
                contentW = context.contentW;
    const float colGap = context.colGap, colY = context.colY, colH = context.colH, colW = context.colW;
    // ---- Column 1: Inputs ----
    float col1X = 10.0f;
    float c1BodyY = colY + 28.0f;
    float btnH = 20.0f;
    QRectF uploadBtn(col1X + 6.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
    if (uploadBtn.contains(localX, localY)) {
        QStringList files = QFileDialog::getOpenFileNames(
            this, "Select Images",
            Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
            "Image Files (*.png *.jpg *.jpeg *.webp)");
        if (!files.isEmpty()) {
            for (const auto &f : files) {
                if (!state.inputImages.contains(f))
                    state.inputImages.append(f);
            }
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return true;
    }

    QRectF pasteBtn(uploadBtn.right() + 4.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
    if (pasteBtn.contains(localX, localY)) {
        const QClipboard *clipboard = QGuiApplication::clipboard();
        if (clipboard->mimeData() && clipboard->mimeData()->hasImage()) {
            QImage img = qvariant_cast<QImage>(clipboard->mimeData()->imageData());
            if (!img.isNull()) {
                QString folder =
                    QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/batch_inputs";
                QDir().mkpath(folder);
                QString filePath =
                    folder + QString("/paste_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
                img.save(filePath, "PNG");
                state.inputImages.append(filePath);
                m_commandHistory.executeCommand(
                    std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
            }
        }
        return true;
    }

    // Input image selection click
    float listY = c1BodyY + btnH + 6.0f;
    float thumbH = 64.0f;
    int firstInput = std::clamp(QString::fromStdString(node->getProperty("batch_input_scroll", "0")).toInt(),
                                0, std::max(0, int(state.inputImages.size()) - 4));
    int maxVisible = std::min(firstInput + 4, static_cast<int>(state.inputImages.size()));
    for (int i = firstInput; i < maxVisible; ++i) {
        float ty = listY + (i - firstInput) * (thumbH + 4.0f);
        QRectF tr(col1X + 6.0f, ty, colW - 12.0f, thumbH);
        if (tr.contains(localX, localY)) {
            state.selectedInputIndex = i;
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
    }

    return false;
}
} // namespace UI
