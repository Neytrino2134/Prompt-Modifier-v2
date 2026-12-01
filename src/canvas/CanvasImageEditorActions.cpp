#include "ImageEditorLayout.h"
#include "ImageInputSources.h"
#include "services/DataReaderPayload.h"
#include "CanvasWidgetSupport.h"
#include "rendering/ToggleAnimationManager.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"

namespace UI {

void CanvasWidget::generateImageEditorForNode(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    if (m_textController.isActive()) {
        m_textController.flushToNode(m_scene);
    }
    auto &queue = Services::GenerationQueue::instance();
    if (node->isGenerating()) {
        const auto batch = QString::fromStdString(node->getProperty("active_batch_id", ""));
        if (!batch.isEmpty()) {
            Services::BatchImageService::instance().cancel(batch);
            return;
        }
        const auto ids =
            QString::fromStdString(node->getProperty("active_task_ids", "")).split(';', Qt::SkipEmptyParts);
        for (const auto &id : ids)
            queue.cancel(id);
        return;
    }
    Services::EditorInputs gathered;
    auto &imagesA = gathered.imagesA;
    auto &imagesB = gathered.imagesB;
    std::vector<std::shared_ptr<Canvas::ConnectionEntity>> inputs;
    for (const auto &[id, c] : m_scene.getAllConnections())
        if (c && c->getToNodeId() == node->getId())
            inputs.push_back(c);
    std::sort(inputs.begin(), inputs.end(),
              [](const auto &a, const auto &b) { return a->getId() < b->getId(); });
    for (const auto &c : inputs) {
        auto source = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
        if (!source)
            continue;
        const auto& port = c->getToPortId();
        if (port == "in_image_a" || port == "in_image" || port == "in_image_b") {
            Services::DataReaderPayload::State projected;
            Services::DataReaderPayload::append(
                projected, Services::DataReaderPayload::snapshot(m_scene, c->getFromNodeId(),
                                                                 c->getFromPortId(), {node->getId()}));
            auto& dest = port == "in_image_b" ? imagesB : imagesA;
            for (const auto& path : projected.images)
                dest << QString::fromStdString(path);
        } else if (c->getDataType() == Canvas::PortDataType::Text ||
                   c->getDataType() == Canvas::PortDataType::Prompt) {
            const QString text = QString::fromStdString(source->getContentText());
            Services::ImageEditorPlan::addPromptInput(gathered, text);
        }
    }
    const auto plan = Services::ImageEditorPlan::build(*node, std::move(gathered), m_documentId);
    if (!plan.error.isEmpty()) {
        emit statusMessageChanged(plan.error);
        return;
    }
    const auto &frames = plan.frames;
    if (node->isBatchApiMode()) {
        QVector<Services::BatchImageItem> items;
        for (const auto &frame : frames) {
            Services::BatchImageItem item;
            item.key = QString("frame-%1").arg(frame.index);
            item.frame = frame.index;
            item.request = frame.request;
            items.push_back(item);
        }
        auto &service = Services::BatchImageService::instance();
        const QString origin = m_documentId, token = QUuid::createUuid().toString(QUuid::WithoutBraces);
        node->setProperty("generation_token", token.toStdString());
        const auto id =
            service.submit(items, QString::fromStdString(node->getTitle()), origin, node->getId(), token);
        node->setGenerating(true);
        node->setProperty("active_batch_id", id.toStdString());
        update();
        return;
    }
    const QString origin = m_documentId, token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token", token.toStdString());
    node->setGenerating(true);
    QPointer<CanvasWidget> guard(this);
    for (const auto &frame : frames)
        node->setProperty("frame_status_" + std::to_string(frame.index), "queued");
    const auto ids = Services::ImageExecutionService::instance().submitFrames(
        frames, token,
        [guard, node, origin, token](int index, bool ok, const QString &path, const QString &error) {
            if (QString::fromStdString(node->getProperty("generation_token", "")) != token)
                return;
            node->setProperty("frame_status_" + std::to_string(index),
                              ok ? "done" : (error == "Cancelled" ? "cancelled" : "failed"));
            node->setProperty("frame_error_" + std::to_string(index), error.toStdString());
            if (ok) {
                auto outputs = node->getEditorOutputImages();
                if (index >= int(outputs.size()))
                    outputs.resize(index + 1);
                outputs[index] = path.toStdString();
                node->setEditorOutputImages(outputs);
                node->setOutputImagePath(path.toStdString());
                node->addHistoryOutput(path.toStdString());
            }
            node->markDirty();
            if (guard && ok)
                emit guard->imageResultReady(origin, node->getId(), index, path, token);
            if (!guard || guard->m_scene.getEntity(node->getId()) != node)
                return;
            guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            guard->update();
        },
        [guard, node, token](const Services::FrameRunSummary &summary) {
            if (QString::fromStdString(node->getProperty("generation_token", "")) != token)
                return;
            node->setGenerating(false);
            node->setProperty("active_task_ids", "");
            node->markDirty();
            if (guard && guard->m_scene.getEntity(node->getId()) == node) {
                guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                guard->update();
                emit guard->statusMessageChanged(QString("Editor finished: %1 failed or cancelled.")
                                                     .arg(summary.failed + summary.cancelled));
            }
        });
    node->setProperty("active_task_ids", ids.join(';').toStdString());
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::openImageEditorForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;
    if (node->isGenerating()) {
        emit statusMessageChanged("Stop node generation before editing its mask.");
        return;
    }
    const int frame = std::clamp(node->getSelectedSourceFrameIndex(), 0, 63);
    const auto &sources = node->getEditorInputImages();
    QString imgPath = QString::fromStdString(
        frame < int(sources.size()) ? sources[frame] : (frame == 0 ? node->getImagePathA() : ""));
    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        imgPath = QFileDialog::getOpenFileName(
            this, "Select Base Image for Inpainting",
            Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
            "Image Files (*.png *.jpg *.jpeg *.webp)");
        if (imgPath.isEmpty())
            return;
    }

    auto *dlg = new ImageEditorModal(imgPath, this);
    dlg->setGenerationSettings(QString::fromStdString(node->getModel()),
                               QString::fromStdString(node->getAspectRatio()),
                               QString::fromStdString(node->getResolution()));
    dlg->setInitialPrompt(QString::fromStdString(node->getContentText()));
    if (node->getProperty("editor_mask_source", "") == imgPath.toStdString())
        dlg->setInitialMask(QString::fromStdString(node->getProperty("editor_mask_path", "")));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    connect(dlg, &QDialog::accepted, this, [this, node, dlg, frame, imgPath]() {
        if (dlg->isApplied()) {
            if (node->isGenerating())
                return;
            auto inputs = Canvas::ImageInputSources::manual(*node);
            if(frame<int(inputs.size()))inputs[frame]=dlg->sourcePath().toStdString();else inputs.push_back(dlg->sourcePath().toStdString());
            Canvas::ImageInputSources::setManual(*node,inputs);
            node->setProperty("editor_mask_path", dlg->maskPath().toStdString());
            node->setProperty("editor_mask_frame", std::to_string(frame));
            node->setProperty("editor_mask_source", dlg->sourcePath().toStdString());
            if (!dlg->getPrompt().isEmpty())
                node->setContentText(dlg->getPrompt().toStdString());
            if (!dlg->outputPath().isEmpty()) {
                auto outputs = node->getEditorOutputImages();
                if (frame >= int(outputs.size()))
                    outputs.resize(frame + 1);
                outputs[frame] = dlg->outputPath().toStdString();
                node->setEditorOutputImages(outputs);
                node->setOutputImagePath(dlg->outputPath().toStdString());
                node->addHistoryOutput(dlg->outputPath().toStdString());
            }
            if (m_scene.getEntity(node->getId()) == node) {
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
            }
            emit statusMessageChanged(
                QString("Inpainting mask applied to: %1").arg(QString::fromStdString(node->getTitle())));
        }
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

} // namespace UI
