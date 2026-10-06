#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::expandImageOutputRatio(const std::shared_ptr<Canvas::NodeEntity> &node,
                                          const QString &targetRatio) {
    if (!node)
        return;
    node->setAspectRatio(targetRatio.toStdString());
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(QString("Aspect ratio expanded to %1").arg(targetRatio));
}

void CanvasWidget::generateImageForNode(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    if (m_textController.isActive()) {
        m_textController.flushToNode(m_scene);
    }
    if (node->isGenerating()) {
        const auto ids =
            QString::fromStdString(node->getProperty("active_task_ids", "")).split(';', Qt::SkipEmptyParts);
        for (const auto &id : ids)
            Services::GenerationQueue::instance().cancel(id);
        node->setGenerating(false);
        node->setProperty("active_task_ids", "");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Cancelled image generation");
        return;
    }

    // Find upstream prompt or own prompt / custom prompt
    QString prompt;
    for (const auto &[cid, conn] : m_scene.getAllConnections()) {
        if (conn->getToNodeId() == node->getId()) {
            auto srcEntity = m_scene.getEntity(conn->getFromNodeId());
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEntity);
            if (srcNode && !srcNode->getContentText().empty()) {
                prompt = QString::fromStdString(srcNode->getContentText());
                break;
            }
        }
    }
    if (prompt.isEmpty() && !node->getCustomPrompt().empty()) {
        prompt = QString::fromStdString(node->getCustomPrompt());
    }
    if (prompt.isEmpty() && !node->getContentText().empty()) {
        prompt = QString::fromStdString(node->getContentText());
    }
    if (prompt.isEmpty()) {
        prompt = "cyberpunk samurai with glowing katana, neon city rain reflections, 8k resolution, "
                 "cinematic lighting";
    }

    node->setGenerating(true);
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Generating image with model " + QString::fromStdString(node->getModel()) +
                              "...");

    QString model =
        QString::fromStdString(node->getModel().empty() ? "gemini-2.5-flash-image" : node->getModel());
    QString ar = QString::fromStdString(node->getAspectRatio().empty() ? "1:1" : node->getAspectRatio());
    QString res = QString::fromStdString(node->getResolution().empty() ? "1K" : node->getResolution());

    const auto origin = m_documentId, token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token", token.toStdString());
    Services::ImageRequest request;
    request.prompt = prompt;
    request.model = model;
    request.aspectRatio = ar;
    request.resolution = res;
    request.provider = QString::fromStdString(node->getProperty("provider", "gemini"));
    request.quality = QString::fromStdString(node->getQuality());
    request.outputFormat = QString::fromStdString(node->getOutputFormat());
    request.owner = origin + ":" + QString::number(node->getId());
    request.nodeTitle = QString::fromStdString(node->getTitle());
    request.generationToken = token;
    if (request.provider == "comfy-local") {
        QString error;
        if (!Services::ComfyWorkflow::prepareNode(&request, *node, &error)) {
            node->setGenerating(false);
            node->setProperty("active_task_ids", "");
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged(error);
            return;
        }
    }
    const auto taskId = Services::ImageExecutionService::instance().submit(
        request, [guard = QPointer<CanvasWidget>(this), node, origin,
                  token](bool success, const QString &savedPath, const QString &errorMsg) {
            if (QString::fromStdString(node->getProperty("generation_token", "")) != token)
                return;
            node->setProperty("active_task_ids", "");
            if (guard && success)
                emit guard->imageResultReady(origin, node->getId(), 0, savedPath, token);
            if (!guard || guard->m_scene.getEntity(node->getId()) != node) {
                node->setGenerating(false);
                return;
            }
            auto *self = guard.data();
            node->setGenerating(false);
            if (success && !savedPath.isEmpty()) {
                node->setImagePathA(savedPath.toStdString());
                node->setOutputImagePath(savedPath.toStdString());
                node->addHistoryOutput(savedPath.toStdString());
                emit self->statusMessageChanged("Image generated successfully!");
            } else {
                emit self->statusMessageChanged("Image generation failed: " + errorMsg);
            }
            node->markDirty();
            self->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            self->update();
        });
    node->setProperty("active_task_ids", taskId.toStdString());
}

void CanvasWidget::executeChainForNode(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    finishInNodeTextEdit();
    emit statusMessageChanged("Executing AI chain...");
    Services::GraphExecutionEngine::instance().executeGraph(
        m_scene,
        [guard = QPointer<CanvasWidget>(this)](bool success, const QString &message) {
            if (!guard)
                return;
            emit guard->statusMessageChanged(success ? "Chain execution finished"
                                                     : "Chain failed: " + message);
            guard->update();
        },
        m_documentId, node->getId());
}

void CanvasWidget::openImageViewerForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;
    QStringList sources;
    int initialIdx = 0;

    // 1. Check if node has multiple gallery sources
    auto gallery = node->getGallerySources();
    if (!gallery.empty()) {
        for (const auto &g : gallery) {
            if (QFile::exists(QString::fromStdString(g))) {
                sources << QString::fromStdString(g);
            }
        }
        initialIdx =
            std::clamp(node->getGalleryIndex(), 0, std::max(0, static_cast<int>(sources.size() - 1)));
    }

    // 2. Check if node has output images collection (e.g. ImageOutput or AI Image Editor)
    if (sources.isEmpty()) {
        auto outImgs = node->getEditorOutputImages();
        for (const auto &oi : outImgs) {
            if (QFile::exists(QString::fromStdString(oi))) {
                sources << QString::fromStdString(oi);
            }
        }
        initialIdx = 0;
    }

    // 3. Check batch files if ImageInput in batch mode
    if (sources.isEmpty() && node->getImageInputMode() == 4) {
        auto bFiles = node->getBatchFiles();
        for (const auto &bf : bFiles) {
            if (QFile::exists(QString::fromStdString(bf))) {
                sources << QString::fromStdString(bf);
            }
        }
        initialIdx =
            std::clamp(node->getSelectedBatchIndex(), 0, std::max(0, static_cast<int>(sources.size() - 1)));
    }

    // 4. Fallback to single primary image path
    if (sources.isEmpty()) {
        std::string path =
            !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
        if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
            sources << QString::fromStdString(path);
            initialIdx = 0;
        }
    }

    if (!sources.isEmpty()) {
        auto *dlg = new ImageViewerModal(sources, initialIdx, this);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }
}

void CanvasWidget::openComfyWorkflowModalForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;
    auto *dlg = new UI::ComfyWorkflowModal(node, this, m_documentId + ":" + QString::number(node->getId()));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &QDialog::accepted, this, [this, node]() {
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

bool CanvasWidget::handleImageOutputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode,
                                              float localX, float localY, QMouseEvent *event,
                                              const Canvas::Point2D &worldPos) {
    const float hdrH = hitNode->getHeaderHeight();
    float nw = hitNode->getBounds().width;
    float contentW = nw - 20.0f;
    float contentH = hitNode->getBounds().height - hdrH - 16.0f;
    float actionRowH = 34.0f;
    float actionRowY = hdrH + 6.0f + contentH - actionRowH;
    float batchBoxH = 42.0f;
    float batchBoxY = actionRowY - batchBoxH - 8.0f;
    float autoDownloadH = 18.0f;
    float autoDownloadY = batchBoxY - autoDownloadH - 6.0f;
    float aspectBoxH = 30.0f;
    float aspectLabelH = 14.0f;
    float aspectBoxY = autoDownloadY - aspectBoxH - 6.0f;
    float aspectLabelY = aspectBoxY - aspectLabelH - 2.0f;
    float modelBoxH = 30.0f;
    float modelLabelH = 14.0f;
    float modelBoxY = aspectLabelY - modelBoxH - 6.0f;
    float modelLabelY = modelBoxY - modelLabelH - 2.0f;
    float promptBoxH = 44.0f;
    float promptBoxY = modelLabelY - promptBoxH - 8.0f;

    // Top Bar (Provider & Quality/Format Pills)
    float topBarY = hdrH + 6.0f;
    float topBarH = 24.0f;
    float imageBoxY = topBarY + topBarH + 6.0f;
    float imageBoxH = std::max(60.0f, promptBoxY - imageBoxY - 8.0f);

    if (localY >= topBarY && localY <= topBarY + topBarH) {
        if (localX >= 10.0f && localX <= 96.0f) {
            showProviderMenu(hitNode, event->pos());
            return true;
        } else if (localX >= 10.0f + contentW - 96.0f && localX <= 10.0f + contentW) {
            showQualityMenu(hitNode, event->pos());
            return true;
        }
    }

    // 1. Click / Drag on Image Preview Box & Ratio Expands
    if (localY >= imageBoxY && localY < imageBoxY + imageBoxH) {
        if (hitNode->isGenerating()) {
            generateImageForNode(hitNode); // Cancels generation
            return true;
        }

        std::string curImg =
            !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
        if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
            // Check Large Copy & Save Centered Buttons
            float cx = 10.0f + contentW * 0.5f;
            float cy = imageBoxY + imageBoxH * 0.5f;
            QRectF bigCopy(cx - 36, cy - 16, 32, 32);
            QRectF bigSave(cx + 4, cy - 16, 32, 32);

            if (bigCopy.contains(localX, localY)) {
                QImage img(QString::fromStdString(curImg));
                if (!img.isNull())
                    QApplication::clipboard()->setImage(img);
                emit statusMessageChanged("Image copied to clipboard");
                return true;
            }
            if (bigSave.contains(localX, localY)) {
                QString defName = QFileInfo(QString::fromStdString(curImg)).fileName();
                QString savePath = QFileDialog::getSaveFileName(
                    this, "Save Image", defName, "Images (*.png *.jpg *.webp *.bmp);;All Files (*.*)");
                if (!savePath.isEmpty()) {
                    if (QFile::exists(savePath))
                        QFile::remove(savePath);
                    if (QFile::copy(QString::fromStdString(curImg), savePath)) {
                        emit statusMessageChanged(QString("Saved image to: %1").arg(savePath));
                    }
                }
                return true;
            }

            // Ratio expand pills at bottom right
            float exY = imageBoxY + imageBoxH - 24.0f;
            QRectF exp169(10.0f + contentW - 86.0f, exY, 38.0f, 18.0f);
            QRectF exp916(10.0f + contentW - 44.0f, exY, 38.0f, 18.0f);
            if (exp169.contains(localX, localY)) {
                expandImageOutputRatio(hitNode, "16:9");
                return true;
            }
            if (exp916.contains(localX, localY)) {
                expandImageOutputRatio(hitNode, "9:16");
                return true;
            }
        }

        m_clickCandidateImageBox = true;
        m_clickCandidateNodeId = hitNode->getId();
        m_clickCandidateMousePos = event->pos();
        if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
            m_dragImageStartPos = event->pos();
            m_dragImageCandidateNodeId = hitNode->getId();
        }
        return true;
    }

    // 2. Click on Prompt Box -> in-node edit
    if (localY >= promptBoxY && localY < promptBoxY + promptBoxH) {
        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
        return true;
    }

    // 3. Click on Generation Model Select Box / Left / Right arrows
    if (localY >= modelBoxY && localY < modelBoxY + modelBoxH) {
        float leftArrowW = 28.0f;
        float rightArrowW = 28.0f;
        std::string curModel = hitNode->getModel();
        if (curModel.empty())
            curModel = "gemini-2.5-flash-image";

        int curIdx = 0;
        for (size_t i = 0; i < s_allImageModels.size(); ++i) {
            if (s_allImageModels[i].id.toStdString() == curModel) {
                curIdx = static_cast<int>(i);
                break;
            }
        }

        if (localX <= 10.0f + leftArrowW) {
            int newIdx = (curIdx - 1 + static_cast<int>(s_allImageModels.size())) %
                         static_cast<int>(s_allImageModels.size());
            hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
            return true;
        } else if (localX >= 10.0f + contentW - rightArrowW) {
            int newIdx = (curIdx + 1) % static_cast<int>(s_allImageModels.size());
            hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
            return true;
        } else {
            showModelSelectionMenu(hitNode, event->pos());
            return true;
        }
    }

    // 4. Click on Aspect Ratio Select Box / Left / Right arrows
    if (localY >= aspectBoxY && localY < aspectBoxY + aspectBoxH) {
        float leftArrowW = 28.0f;
        float rightArrowW = 28.0f;
        static const std::vector<QString> ratios = {"1:1", "16:9", "9:16", "4:3", "3:4"};
        std::string curRatio = hitNode->getAspectRatio();
        if (curRatio.empty())
            curRatio = "1:1";

        int curIdx = 0;
        for (size_t i = 0; i < ratios.size(); ++i) {
            if (ratios[i].toStdString() == curRatio) {
                curIdx = static_cast<int>(i);
                break;
            }
        }

        if (localX <= 10.0f + leftArrowW) {
            int newIdx = (curIdx - 1 + static_cast<int>(ratios.size())) % static_cast<int>(ratios.size());
            hitNode->setAspectRatio(ratios[newIdx].toStdString());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Selected Aspect Ratio: " + ratios[newIdx]);
            return true;
        } else if (localX >= 10.0f + contentW - rightArrowW) {
            int newIdx = (curIdx + 1) % static_cast<int>(ratios.size());
            hitNode->setAspectRatio(ratios[newIdx].toStdString());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Selected Aspect Ratio: " + ratios[newIdx]);
            return true;
        } else {
            showAspectRatioMenu(hitNode, event->pos());
            return true;
        }
    }

    // 5. Click on Auto Download Checkbox
    if (localY >= autoDownloadY && localY < autoDownloadY + autoDownloadH) {
        hitNode->setAutoDownload(!hitNode->isAutoDownload());
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        emit statusMessageChanged(hitNode->isAutoDownload() ? "Auto Download enabled"
                                                            : "Auto Download disabled");
        return true;
    }

    // 6. Click on Batch API Mode Box
    if (localY >= batchBoxY && localY < batchBoxY + batchBoxH) {
        hitNode->setBatchApiMode(!hitNode->isBatchApiMode());
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        emit statusMessageChanged(hitNode->isBatchApiMode() ? "Batch API Mode enabled (-50% cost)"
                                                            : "Batch API Mode disabled (Real-time)");
        return true;
    }

    // 7. Click on Bottom Action Row
    if (localY >= actionRowY && localY <= actionRowY + actionRowH) {
        if (localX >= 10.0f && localX < 10.0f + contentW - 40.0f) {
            generateImageForNode(hitNode);
            return true;
        } else if (localX >= 10.0f + contentW - 34.0f && localX <= 10.0f + contentW) {
            executeChainForNode(hitNode);
            return true;
        }
    }
    return false;
}

} // namespace UI
