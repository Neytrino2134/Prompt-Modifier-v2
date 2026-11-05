#include "services/ImageOutputInputs.h"
#include "commands/EmbedImageOutputInputsCommand.h"
#include "canvas/ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/ToggleAnimationManager.h"

namespace UI {
void CanvasWidget::refreshImageOutputInputs() {
    for(const auto& [id,entity]:m_scene.getAllEntities()) {
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if(!node || node->getKind()!=Canvas::NodeKind::ImageOutput)continue;
        if(Services::ImageOutputInputs::sync(m_scene,*node)) {
            if(m_textController.isFieldActive(id,"content") && Services::ImageOutputInputs::hasPrompt(m_scene,id))m_textController.cancelEditing();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
        }
    }
}

void CanvasWidget::expandImageOutputRatio(const std::shared_ptr<Canvas::NodeEntity> &node,
                                          const QString &targetRatio) {
    if (!node)
        return;
    if(node->getProvider()=="comfy-local" || !Services::Models::ratios(QString::fromStdString(node->getModel())).contains(targetRatio))return;
    node->setAspectRatio(targetRatio.toStdString());
    if(Services::Models::provider(QString::fromStdString(node->getModel()))=="openai" && node->getResolution()=="Auto")node->setResolution("1K");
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

    Services::ImageOutputInputs::sync(m_scene,*node);
    const auto inputs=Services::ImageOutputInputs::gather(m_scene,*node);
    const auto prompt=QString::fromStdString(inputs.text);
    if(prompt.trimmed().isEmpty()) {
        emit statusMessageChanged("Введите Prompt перед генерацией");return;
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
    for(const auto& path:inputs.images)request.images<<QString::fromStdString(path);
    request.autoSave=node->isAutoDownload();
    if(request.provider!="comfy-local")request.provider=Services::Models::provider(model);
    request.quality = QString::fromStdString(node->getQuality());
    request.outputFormat = QString::fromStdString(node->getOutputFormat());
    request.providerOptions["complexity"] = QString::fromStdString(node->getProperty("openai_complexity", "high"));
    request.providerOptions["svgModel"] = QString::fromStdString(node->getProperty("openai_svg_model", "gpt-6.1-sol"));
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
    const Canvas::ImageOutputLayout layout(*hitNode);
    const float contentW=layout.contentW,imageBoxY=layout.imageBoxY,imageBoxH=layout.imageBoxH;
    const int control=layout.controlAt(QPointF(localX,localY));
    if(control>=0) {
        if(control==0){if(layout.comfy)openComfyWorkflowModalForNode(hitNode);else showModelSelectionMenu(hitNode,event->pos());}
        else if(control==1)showAspectRatioMenu(hitNode,event->pos());
        else if(control==2)showResolutionMenu(hitNode,event->pos());
        else if(control==3){hitNode->setAutoDownload(!hitNode->isAutoDownload());Rendering::ToggleAnimationManager::instance().animate(hitNode->getId(),3,hitNode->isAutoDownload(),[this,id=hitNode->getId()]{m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();});}
        else if(control==4){hitNode->setBatchApiMode(!hitNode->isBatchApiMode());Rendering::ToggleAnimationManager::instance().animate(hitNode->getId(),4,hitNode->isBatchApiMode(),[this,id=hitNode->getId()]{m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();});}
        else if(control==5)showQualityMenu(hitNode,event->pos());
        else if(control==6){generateImageForNode(hitNode);return true;}
        else if(control==7){executeChainForNode(hitNode);return true;}
        else if(control==8)hitNode->setProvider(Services::Models::provider(QString::fromStdString(hitNode->getModel())).toStdString());
        else if(control==9)hitNode->setProvider("comfy-local");
        else if(control==33){finishInNodeTextEdit();showPromptCatalogMenuUnder(hitNode,Canvas::ImageOutputLayout(*hitNode).control(33));}
        else if(control>=30 && control<=32) {
            finishInNodeTextEdit();Services::ImageOutputInputs::sync(m_scene,*hitNode);
            if(control==31)QApplication::clipboard()->setText(QString::fromStdString(hitNode->getContentText()));
            else m_commandHistory.executeCommand(std::make_unique<Commands::EmbedImageOutputInputsCommand>(&m_scene,hitNode,control==30));
        }
        else if(control>=10 && control<14){const auto value=layout.ratioChoices[control-10];if(Services::Models::ratios(QString::fromStdString(hitNode->getModel())).contains(value)){hitNode->setAspectRatio(value.toStdString());if(layout.openai && hitNode->getResolution()=="Auto")hitNode->setResolution("1K");}}
        else if(control>=20 && control<24){const auto value=layout.resolutionChoices[control-20];if(Services::Models::resolutions(QString::fromStdString(hitNode->getModel())).contains(value)){hitNode->setResolution(value.toStdString());if(layout.openai && value!="Auto" && hitNode->getAspectRatio()=="Auto")hitNode->setAspectRatio("1:1");}}
        hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;
    }
    if(localX<layout.left || localX>layout.left+contentW)return false;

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
            float cx = layout.imageRect().center().x();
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
                QString error;
                const auto savePath = Services::StoragePaths::copyFile(QString::fromStdString(curImg), Services::StoragePaths::Category::Images, &error, QString::fromStdString(hitNode->getTitle()));
                emit statusMessageChanged(savePath.isEmpty() ? error : "Saved image to: " + savePath);
                return true;
            }

            // Ratio expand pills at bottom right
            float exY = imageBoxY + imageBoxH - 24.0f;
            const auto exp169=layout.expandRatio(false);
            const auto exp916=layout.expandRatio(true);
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

    if(layout.promptRect().contains(QPointF(localX,localY))) {
        startInNodeTextEdit(hitNode,"content",QPointF(localX,localY));return true;
    }
    return false;
}

} // namespace UI
