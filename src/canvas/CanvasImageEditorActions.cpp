#include "ImageEditorLayout.h"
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
        if (c->getDataType() == Canvas::PortDataType::Text ||
            c->getDataType() == Canvas::PortDataType::Prompt) {
            const QString text = QString::fromStdString(source->getContentText());
            Services::ImageEditorPlan::addPromptInput(gathered, text);
        } else if (c->getDataType() == Canvas::PortDataType::Image) {
            QStringList paths;
            if (source->getKind() == Canvas::NodeKind::ImageEditor)
                for (const auto &p : source->getEditorOutputImages())
                    paths << QString::fromStdString(p);
            if (paths.isEmpty())
                for (const auto &p : source->getGeneratedSlicePaths())
                    paths << QString::fromStdString(p);
            if (paths.isEmpty())
                paths << QString::fromStdString(source->getOutputImagePath().empty()
                                                    ? source->getImagePathA()
                                                    : source->getOutputImagePath());
            auto &dest = c->getToPortId() == "in_image_b" ? imagesB : imagesA;
            for (const auto &p : paths)
                if (c->getToPortId() != "in_image_b" || !p.isEmpty())
                    dest << p;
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
        QPointer<CanvasWidget> guard(this);
        auto connection = std::make_shared<QMetaObject::Connection>();
        *connection =
            connect(&service, &Services::BatchImageService::itemFinished, this,
                    [guard, node, id, origin, token](const QString &job, int frame, const QString &path,
                                                     const QString &error) {
                        if (job != id)
                            return;
                        if (guard && !path.isEmpty())
                            emit guard->imageResultReady(origin, node->getId(), frame, path, token);
                        if (!path.isEmpty()) {
                            auto outputs = node->getEditorOutputImages();
                            if (frame >= int(outputs.size()))
                                outputs.resize(frame + 1);
                            outputs[frame] = path.toStdString();
                            node->setEditorOutputImages(outputs);
                            node->setOutputImagePath(path.toStdString());
                        }
                        node->setProperty("frame_error_" + std::to_string(frame), error.toStdString());
                        node->markDirty();
                        if (guard && guard->m_scene.getEntity(node->getId()) == node) {
                            guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                            guard->update();
                        }
                    });
        auto finishConnection = std::make_shared<QMetaObject::Connection>();
        *finishConnection =
            connect(&service, &Services::BatchImageService::jobFinished, this,
                    [guard, node, id, connection, finishConnection](const QString &job, bool ok) {
                        if (job != id)
                            return;
                        QObject::disconnect(*connection);
                        QObject::disconnect(*finishConnection);
                        node->setGenerating(false);
                        node->setProperty("active_batch_id", "");
                        if (guard) {
                            guard->update();
                            emit guard->statusMessageChanged(
                                ok ? "Batch images ready." : "Batch failed; see Task Queue / Batch Jobs.");
                        }
                    });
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
            auto inputs = node->getEditorInputImages();
            if (frame >= int(inputs.size()))
                inputs.resize(frame + 1);
            inputs[frame] = dlg->sourcePath().toStdString();
            node->setEditorInputImages(inputs);
            if (frame == 0)
                node->setImagePathA(dlg->sourcePath().toStdString());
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
