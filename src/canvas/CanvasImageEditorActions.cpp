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
        imgPath = QFileDialog::getOpenFileName(this, "Select Base Image for Inpainting", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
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

bool CanvasWidget::handleImageEditorBodyPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode,
                                              float localX, float localY, QMouseEvent *event,
                                              const Canvas::Point2D &worldPos) {
    const Canvas::ImageEditorLayout layout(*hitNode);
    const float leftW=layout.leftW,leftX=layout.leftX,rightX=layout.rightX,rightW=layout.rightW;
    const float contentY=layout.contentY;
    const int control=layout.controlAt(QPointF(localX,localY),hitNode->isSequenceMode());
    if(control>=0) {
        if(control==0)showModelSelectionMenu(hitNode,event->pos());
        else if(control==1)showAspectRatioMenu(hitNode,event->pos());
        else if(control==2)showResolutionMenu(hitNode,event->pos());
        else if(control==3){hitNode->setAutoDownload(!hitNode->isAutoDownload());Rendering::ToggleAnimationManager::instance().animate(hitNode->getId(),3,hitNode->isAutoDownload(),[this,id=hitNode->getId()]{m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();});}
        else if(control==4)openNodeInspector(hitNode);
        else if(control==5)showProviderMenu(hitNode,event->pos());
        else if(control==6){if(!hitNode->isGenerating())generateImageEditorForNode(hitNode);}
        else if(control==7){hitNode->clearEditorOutputImages();hitNode->setOutputImagePath("");}
        else if(control>=10 && control<14){const auto value=Canvas::ImageEditorLayout::quickRatios[control-10];if(Services::Models::ratios(QString::fromStdString(hitNode->getModel())).contains(value))hitNode->setAspectRatio(value.toStdString());}
        else if(control>=20 && control<24){const auto value=Canvas::ImageEditorLayout::quickResolutions[control-20];if(Services::Models::resolutions(QString::fromStdString(hitNode->getModel())).contains(value))hitNode->setResolution(value.toStdString());}
        else if(control==30){hitNode->setBatchApiMode(!hitNode->isBatchApiMode());Rendering::ToggleAnimationManager::instance().animate(hitNode->getId(),30,hitNode->isBatchApiMode(),[this,id=hitNode->getId()]{m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();});}
        else if(control==50){showPromptCatalogMenu(hitNode,event->pos());return true;}
        else if(control==51){
            PromptLibraryPanel panel(Services::PromptLibrary::instance(),this);
            panel.place(mapToGlobal(event->pos()));
            if(panel.exec()==QDialog::Accepted && !panel.selection.trimmed().isEmpty()){
                m_textController.finishEditing(m_scene);
                auto current=QString::fromStdString(hitNode->getContentText());
                if(!current.isEmpty())current+="\n";
                m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode,(current+panel.selection).toStdString()));
                hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
            }
            return true;
        }
        else if(control==52){openPromptLibrary(hitNode);return true;}
        else if(control==53){
            static const QStringList keywords={"cyberpunk samurai","neon city rain reflections","8k resolution","cinematic lighting","octane render","photorealistic","volumetric fog","dramatic lighting","hyperdetailed","unreal engine 5","concept art","matte painting","masterpiece"};
            static int index=0;
            m_textController.finishEditing(m_scene);
            auto current=QString::fromStdString(hitNode->getContentText());
            if(!current.isEmpty())current+=", ";
            m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode,(current+keywords[index++%keywords.size()]).toStdString()));
            hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
            return true;
        }
        else if(control==54){
            for(auto* existing:findChildren<QDialog*>("DictationDialog")){
                if(existing->property("dictationNode").toULongLong()==hitNode->getId()){existing->show();existing->raise();existing->activateWindow();return true;}
            }
            auto* dialog=new DictationDialog(this);
            dialog->setProperty("dictationNode",QVariant::fromValue(qulonglong(hitNode->getId())));
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            connect(dialog,&QDialog::accepted,this,[this,dialog,hitNode]{
                if(dialog->transcript().trimmed().isEmpty() || m_scene.getEntity(hitNode->getId())!=hitNode)return;
                m_textController.finishEditing(m_scene);
                auto current=QString::fromStdString(hitNode->getContentText());
                if(!current.isEmpty())current+="\n";
                m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode,(current+dialog->transcript()).toStdString()));
                hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();
            });
            dialog->show();
            return true;
        }
        else if(!hitNode->isGenerating()) {
            if(control==31){hitNode->setSequenceMode(!hitNode->isSequenceMode());Rendering::ToggleAnimationManager::instance().animate(hitNode->getId(),31,hitNode->isSequenceMode(),[this,id=hitNode->getId()]{m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();});}
            else if(control==32)hitNode->setSequentialCombinationMode(!hitNode->isSequentialCombinationMode());
            else if(control==33)hitNode->setSequentialPromptMode(!hitNode->isSequentialPromptMode());
            else if(control==34)hitNode->setSequentialEditingWithPrompts(!hitNode->isSequentialEditingWithPrompts());
            if(hitNode->isSequentialEditingWithPrompts()){hitNode->setSequentialCombinationMode(false);hitNode->setSequentialPromptMode(true);}
        }
        hitNode->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return true;
    }

    // ==========================================
    // 1. LEFT PANE INTERACTIONS
    // ==========================================
    if (localX >= leftX && localX <= leftX + leftW) {
        // (A) Input Images Header Icons
        float inHdrY = contentY;
        float inHdrH = 26.0f;
        if (localY >= inHdrY && localY <= inHdrY + inHdrH) {
            const QPointF local(localX, localY);
            if (Canvas::EditorCanvasPaging::bank(inHdrY,leftX).contains(local)) {
                hitNode->setProperty("editor_source_bank",
                                     Canvas::EditorCanvasPaging::sourceB(*hitNode) ? "A" : "B");
                update();
                return true;
            }
            if (Canvas::EditorCanvasPaging::previous(leftX + 136, inHdrY).contains(local) ||
                Canvas::EditorCanvasPaging::next(leftX + 136, inHdrY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(
                    *hitNode, false,
                    Canvas::EditorCanvasPaging::next(leftX + 136, inHdrY).contains(local) ? 1 : -1);
                update();
                return true;
            }
            if (hitNode->isGenerating())
                return true;
            float iconX = leftX + leftW - 20.0f;
            if (localX >= iconX - 44.0f && localX <= iconX - 24.0f) {
                // Add/Paste images from files
                QStringList files = QFileDialog::getOpenFileNames(this, "Select Images for Input Grid", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                                  "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                if (!files.isEmpty()) {
                    auto curImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
                    for (const auto &f : files) {
                        if (curImgs.size() < Canvas::EditorCanvasPaging::limit) {
                            if (!Canvas::EditorCanvasPaging::sourceB(*hitNode))
                                hitNode->setEditorInputChecked(int(curImgs.size()), true);
                            curImgs.push_back(f.toStdString());
                        }
                    }
                    if (Canvas::EditorCanvasPaging::sourceB(*hitNode)) {
                        hitNode->setEditorInputImagesB(curImgs);
                        if (!curImgs.empty())
                            hitNode->setImagePathB(curImgs[0]);
                    } else {
                        hitNode->setEditorInputImages(curImgs);
                        if (!curImgs.empty())
                            hitNode->setImagePathA(curImgs[0]);
                    }
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(QString("Added %1 input images").arg(files.size()));
                }
                return true;
            } else if (localX >= iconX - 22.0f && localX <= iconX - 4.0f) {
                openNodeInspector(hitNode);
                return true;
            } else if (localX >= iconX && localX <= iconX + 18.0f) {
                if (Canvas::EditorCanvasPaging::sourceB(*hitNode)) {
                    hitNode->setEditorInputImagesB({});
                    hitNode->setImagePathB("");
                } else {
                    hitNode->clearEditorInputImages();
                    hitNode->setImagePathA("");
                    for (int i = 0; i < 64; ++i)
                        hitNode->setEditorInputChecked(i, true);
                }
                hitNode->setProperty(Canvas::EditorCanvasPaging::key(*hitNode, false), "0");
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared all input images");
                return true;
            }
        }

        // (B) Input Grid (4x3 slots)
        float inGridY = inHdrY + inHdrH + 6.0f;
        int inCols = 4;
        int inRows = 3;
        float slotGap = 4.0f;
        float slotW = (leftW - (inCols - 1) * slotGap) / static_cast<float>(inCols);
        float slotH = 58.0f;
        float inGridH = inRows * slotH + (inRows - 1) * slotGap;

        if (localY >= inGridY && localY <= inGridY + inGridH) {
            int c = std::clamp(static_cast<int>((localX - leftX) / (slotW + slotGap)), 0, inCols - 1);
            int r = std::clamp(static_cast<int>((localY - inGridY) / (slotH + slotGap)), 0, inRows - 1);
            int slotIdx = Canvas::EditorCanvasPaging::inputCell(*hitNode, QPointF(localX, localY));
            if (slotIdx < 0 || slotIdx >= Canvas::EditorCanvasPaging::limit || hitNode->isGenerating())
                return true;
            float sx = leftX + c * (slotW + slotGap);
            float sy = inGridY + r * (slotH + slotGap);

            // Checkbox click (top-left 16x16)
            if (!Canvas::EditorCanvasPaging::sourceB(*hitNode) && localX <= sx + 18.0f &&
                localY <= sy + 18.0f) {
                hitNode->setEditorInputChecked(slotIdx, !hitNode->isEditorInputChecked(slotIdx));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }

            // Slot Body Click: if empty browse, if filled select or prepare drag
            auto inImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
            const int totalImages = inImgs.empty() ? (Canvas::EditorCanvasPaging::fallback(*hitNode).empty() ? 0 : 1) : static_cast<int>(inImgs.size());
            if (slotIdx > totalImages)
                return true;
            std::string existingPath = (slotIdx < static_cast<int>(inImgs.size())) ? inImgs[slotIdx] : "";
            if (existingPath.empty() && slotIdx == 0)
                existingPath = Canvas::EditorCanvasPaging::fallback(*hitNode);

            if (!existingPath.empty() && QFile::exists(QString::fromStdString(existingPath))) {
                if (Canvas::EditorCanvasPaging::sourceB(*hitNode))
                    hitNode->setProperty("editor_selected_b_index", std::to_string(slotIdx));
                else
                    hitNode->setSelectedSourceFrameIndex(slotIdx);
                hitNode->setProperty("editor_drag_source",
                                     Canvas::EditorCanvasPaging::sourceB(*hitNode) ? "B" : "A");
                m_dragImageStartPos = event->pos();
                m_dragImageCandidateNodeId = hitNode->getId();
                emit statusMessageChanged(QString("Selected input slot #%1").arg(slotIdx + 1));
            } else {
                QString selFile =
                    QFileDialog::getOpenFileName(this, QString("Select Image for Slot #%1").arg(slotIdx + 1), Services::StoragePaths::directory(Services::StoragePaths::Category::Images), "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                if (!selFile.isEmpty()) {
                    if (slotIdx >= static_cast<int>(inImgs.size())) {
                        inImgs.resize(slotIdx + 1);
                    }
                    inImgs[slotIdx] = selFile.toStdString();
                    if (Canvas::EditorCanvasPaging::sourceB(*hitNode)) {
                        hitNode->setEditorInputImagesB(inImgs);
                        if (slotIdx == 0)
                            hitNode->setImagePathB(selFile.toStdString());
                    } else {
                        hitNode->setEditorInputImages(inImgs);
                        hitNode->setEditorInputChecked(slotIdx, true);
                        if (slotIdx == 0)
                            hitNode->setImagePathA(selFile.toStdString());
                    }
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(QString("Loaded image into slot #%1").arg(slotIdx + 1));
                }
            }
            return true;
        }

        // (E) Multiline text area click -> start in-node edit
        if (layout.prompt().contains(localX, localY)) {
            startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
            return true;
        }
    }

    // ==========================================
    // 2. RIGHT PANE INTERACTIONS
    // ==========================================
    if (localX >= rightX && localX <= rightX + rightW) {
        // (A) Output Header Bar
        float outHdrY = contentY;
        float outHdrH = 26.0f;
        if (localY >= outHdrY && localY <= outHdrY + outHdrH) {
            const QPointF local(localX, localY);
            if (Canvas::EditorCanvasPaging::previous(rightX + 340, outHdrY).contains(local) ||
                Canvas::EditorCanvasPaging::next(rightX + 340, outHdrY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(
                    *hitNode, true,
                    Canvas::EditorCanvasPaging::next(rightX + 340, outHdrY).contains(local) ? 1 : -1);
                update();
                return true;
            }
            if (localX >= rightX + rightW - 86.0f) {
                hitNode->clearEditorOutputImages();
                hitNode->setOutputImagePath("");
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared output images state");
                return true;
            }
        }

        // (B) Toolbar (Range selector & action buttons)
        float toolY = outHdrY + outHdrH + 6.0f;
        float toolH = 28.0f;
        if (localY >= toolY && localY <= toolY + toolH) {
            // Left range steppers
            float rX = rightX + 6.0f;
            if (localX >= rX && localX <= rX + 44.0f) {
                // Range Start ⇅
                int curStart = hitNode->getEditorRangeStart();
                hitNode->setEditorRangeStart(curStart >= 12 ? 1 : curStart + 1);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            rX += 64.0f;
            if (localX >= rX && localX <= rX + 44.0f) {
                // Range End ⇅
                int curEnd = hitNode->getEditorRangeEnd();
                hitNode->setEditorRangeEnd(curEnd >= 12 ? 1 : curEnd + 1);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            rX += 48.0f;
            if (localX >= rX && localX <= rX + 24.0f) {
                // Apply range check
                int rS = hitNode->getEditorRangeStart();
                int rE = hitNode->getEditorRangeEnd();
                int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);
                for (int i = 0; i < totalFrames; ++i) {
                    hitNode->setEditorOutputChecked(i, (i + 1 >= rS && i + 1 <= rE));
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged(QString("Selected range %1 to %2").arg(rS).arg(rE));
                return true;
            }

            // Right Action Buttons: [✓] [⊘] [⇄] [▶] [⬇] [📁] [🗑️] [🔄]
            float tBtnW = 24.0f;
            float tBtnGap = 4.0f;
            float tStartX = rightX + rightW - (8 * (tBtnW + tBtnGap)) - 4.0f;
            if (localX >= tStartX) {
                int tIdx = static_cast<int>((localX - tStartX) / (tBtnW + tBtnGap));
                int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);
                switch (tIdx) {
                case 0: { // Select all [✓]
                    for (int i = 0; i < totalFrames; ++i)
                        hitNode->setEditorOutputChecked(i, true);
                    emit statusMessageChanged("Selected all output frames");
                    break;
                }
                case 1: { // Deselect all [⊘]
                    for (int i = 0; i < totalFrames; ++i)
                        hitNode->setEditorOutputChecked(i, false);
                    emit statusMessageChanged("Deselected all output frames");
                    break;
                }
                case 2: { // Invert selection [⇄]
                    for (int i = 0; i < totalFrames; ++i)
                        hitNode->setEditorOutputChecked(i, !hitNode->isEditorOutputChecked(i));
                    emit statusMessageChanged("Inverted frame selection");
                    break;
                }
                case 3: { // Run Selected [▶]
                    generateImageEditorForNode(hitNode);
                    return true;
                }
                case 4: { // Download Selected [⬇]
                    exportEditorImages(hitNode, false);
                    break;
                }
                case 5: { // Export Selected as ZIP [📦]
                    exportEditorImagesZip(hitNode, false);
                    break;
                }
                case 6: { // Send Outputs to Note [📝]
                    sendEditorOutputsToNote(hitNode);
                    break;
                }
                case 7: { // Sync Prompts and Images / Refresh [🔄]
                    syncEditorPrompts(hitNode);
                    syncEditorImages(hitNode);
                    break;
                }
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }

        const float botCtrlY=layout.controlsY;

        // (D) Output Cards Grid (6x2)
        float outGridY = toolY + toolH + 6.0f;
        float outGridH = botCtrlY - outGridY - 6.0f;
        int outCols = 6;
        int outRows = 2;
        float outGap = 6.0f;
        float cardW = (rightW - (outCols - 1) * outGap) / static_cast<float>(outCols);
        float cardH = (outGridH - (outRows - 1) * outGap) / static_cast<float>(outRows);
        int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);

        if (localY >= outGridY && localY <= outGridY + outGridH) {
            int c = std::clamp(static_cast<int>((localX - rightX) / (cardW + outGap)), 0, outCols - 1);
            int r = std::clamp(static_cast<int>((localY - outGridY) / (cardH + outGap)), 0, outRows - 1);
            int cardIdx = Canvas::EditorCanvasPaging::index(*hitNode, true, r * outCols + c);
            if (cardIdx < totalFrames) {
                float cx = rightX + c * (cardW + outGap);
                float cy = outGridY + r * (cardH + outGap);

                // Checkbox click top-left (18x18)
                if (localX <= cx + 20.0f && localY <= cy + 20.0f) {
                    hitNode->setEditorOutputChecked(cardIdx, !hitNode->isEditorOutputChecked(cardIdx));
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    return true;
                }

                // Card body click: select card and prepare drag or view
                hitNode->setEditorSelectedOutputIndex(cardIdx);
                hitNode->setProperty("editor_drag_source", "output");
                const auto &outs = hitNode->getEditorOutputImages();
                std::string cardImg = (cardIdx < static_cast<int>(outs.size())) ? outs[cardIdx] : "";
                if (cardImg.empty() && cardIdx == 0)
                    cardImg = hitNode->getOutputImagePath();

                if (!cardImg.empty() && QFile::exists(QString::fromStdString(cardImg))) {
                    m_dragImageStartPos = event->pos();
                    m_dragImageCandidateNodeId = hitNode->getId();
                    emit statusMessageChanged(QString("Selected output frame #%1").arg(cardIdx + 1));
                } else {
                    emit statusMessageChanged(
                        QString("Selected empty frame #%1; use Run to generate selected frames.")
                            .arg(cardIdx + 1));
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }
    }
    return false;
}

} // namespace UI
