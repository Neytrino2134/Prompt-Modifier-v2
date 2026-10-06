#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::generateImageEditorForNode(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if(!node) return;
    if (m_textController.isActive()) {
        m_textController.flushToNode(m_scene);
    }
    auto& queue=Services::GenerationQueue::instance();
    if(node->isGenerating()) {
        const auto batch=QString::fromStdString(node->getProperty("active_batch_id",""));
        if(!batch.isEmpty()) { Services::BatchImageService::instance().cancel(batch); return; }
        const auto ids=QString::fromStdString(node->getProperty("active_task_ids", "")).split(';',Qt::SkipEmptyParts);
        for(const auto& id:ids) queue.cancel(id);
        return;
    }
    Services::EditorInputs gathered; auto& imagesA=gathered.imagesA; auto& imagesB=gathered.imagesB;
    std::vector<std::shared_ptr<Canvas::ConnectionEntity>> inputs;
    for(const auto& [id,c]:m_scene.getAllConnections()) if(c && c->getToNodeId()==node->getId()) inputs.push_back(c);
    std::sort(inputs.begin(),inputs.end(),[](const auto& a,const auto& b){ return a->getId()<b->getId(); });
    for(const auto& c:inputs) {
        auto source=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
        if(!source) continue;
        if(c->getDataType()==Canvas::PortDataType::Text || c->getDataType()==Canvas::PortDataType::Prompt) {
            const QString text=QString::fromStdString(source->getContentText());
            Services::ImageEditorPlan::addPromptInput(gathered,text);
        } else if(c->getDataType()==Canvas::PortDataType::Image) {
            QStringList paths;
            if(source->getKind()==Canvas::NodeKind::ImageEditor) for(const auto& p:source->getEditorOutputImages()) paths<<QString::fromStdString(p);
            if(paths.isEmpty()) for(const auto& p:source->getGeneratedSlicePaths()) paths<<QString::fromStdString(p);
            if(paths.isEmpty()) paths<<QString::fromStdString(source->getOutputImagePath().empty()?source->getImagePathA():source->getOutputImagePath());
            auto& dest=c->getToPortId()=="in_image_b"?imagesB:imagesA;
            for(const auto& p:paths) if(c->getToPortId()!="in_image_b" || !p.isEmpty()) dest<<p;
        }
    }
    const auto plan=Services::ImageEditorPlan::build(*node,std::move(gathered),m_documentId);
    if(!plan.error.isEmpty()) {emit statusMessageChanged(plan.error);return;}
    const auto& frames=plan.frames;
    if(node->isBatchApiMode()) {
        QVector<Services::BatchImageItem> items;
        for(const auto& frame:frames) { Services::BatchImageItem item;item.key=QString("frame-%1").arg(frame.index);item.frame=frame.index;item.request=frame.request;items.push_back(item); }
        auto& service=Services::BatchImageService::instance();
        const QString origin=m_documentId,token=QUuid::createUuid().toString(QUuid::WithoutBraces);
        node->setProperty("generation_token",token.toStdString());
        const auto id=service.submit(items,QString::fromStdString(node->getTitle()),origin,node->getId(),token);
        node->setGenerating(true);node->setProperty("active_batch_id",id.toStdString());
        QPointer<CanvasWidget> guard(this);
        auto connection=std::make_shared<QMetaObject::Connection>();
        *connection=connect(&service,&Services::BatchImageService::itemFinished,this,[guard,node,id,origin,token](const QString& job,int frame,const QString& path,const QString& error) {
            if(job!=id) return;
            if(guard && !path.isEmpty()) emit guard->imageResultReady(origin,node->getId(),frame,path,token);
            if(!path.isEmpty()) { auto outputs=node->getEditorOutputImages();if(frame>=int(outputs.size())) outputs.resize(frame+1);outputs[frame]=path.toStdString();node->setEditorOutputImages(outputs);node->setOutputImagePath(path.toStdString()); }
            node->setProperty("frame_error_"+std::to_string(frame),error.toStdString());node->markDirty();
            if(guard && guard->m_scene.getEntity(node->getId())==node) { guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());guard->update(); }
        });
        auto finishConnection=std::make_shared<QMetaObject::Connection>();
        *finishConnection=connect(&service,&Services::BatchImageService::jobFinished,this,[guard,node,id,connection,finishConnection](const QString& job,bool ok) {
            if(job!=id) return; QObject::disconnect(*connection);QObject::disconnect(*finishConnection);
            node->setGenerating(false);node->setProperty("active_batch_id","");
            if(guard) { guard->update();emit guard->statusMessageChanged(ok?"Batch images ready.":"Batch failed; see Task Queue / Batch Jobs."); }
        });
        update(); return;
    }
    const QString origin=m_documentId, token=QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token",token.toStdString());
    node->setGenerating(true);
    QPointer<CanvasWidget> guard(this);
    for(const auto& frame:frames)node->setProperty("frame_status_"+std::to_string(frame.index),"queued");
    const auto ids=Services::ImageExecutionService::instance().submitFrames(frames,token,
            [guard,node,origin,token](int index,bool ok,const QString& path,const QString& error) {
                if(QString::fromStdString(node->getProperty("generation_token",""))!=token)return;
                node->setProperty("frame_status_"+std::to_string(index),ok?"done":(error=="Cancelled"?"cancelled":"failed"));
                node->setProperty("frame_error_"+std::to_string(index),error.toStdString());
                if(ok) {
                    auto outputs=node->getEditorOutputImages(); if(index>=int(outputs.size())) outputs.resize(index+1);
                    outputs[index]=path.toStdString(); node->setEditorOutputImages(outputs);
                    node->setOutputImagePath(path.toStdString()); node->addHistoryOutput(path.toStdString());
                }
                node->markDirty();
                if(guard && ok) emit guard->imageResultReady(origin,node->getId(),index,path,token);
                if(!guard || guard->m_scene.getEntity(node->getId())!=node) return;
                guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId()); guard->update();
            },[guard,node,token](const Services::FrameRunSummary& summary) {
                if(QString::fromStdString(node->getProperty("generation_token",""))!=token)return;
                node->setGenerating(false);node->setProperty("active_task_ids","");node->markDirty();
                if(guard && guard->m_scene.getEntity(node->getId())==node){guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());guard->update();emit guard->statusMessageChanged(QString("Editor finished: %1 failed or cancelled.").arg(summary.failed+summary.cancelled));}
            });
    node->setProperty("active_task_ids",ids.join(';').toStdString());
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId()); update();
}

void CanvasWidget::openImageEditorForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    if(node->isGenerating()) {emit statusMessageChanged("Stop node generation before editing its mask.");return;}
    const int frame=std::clamp(node->getSelectedSourceFrameIndex(),0,63);
    const auto& sources=node->getEditorInputImages();
    QString imgPath=QString::fromStdString(frame<int(sources.size())?sources[frame]:(frame==0?node->getImagePathA():""));
    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        imgPath = QFileDialog::getOpenFileName(this, "Select Base Image for Inpainting", "", "Image Files (*.png *.jpg *.jpeg *.webp)");
        if (imgPath.isEmpty()) return;
    }

    auto* dlg = new ImageEditorModal(imgPath, this);
    dlg->setGenerationSettings(QString::fromStdString(node->getModel()),QString::fromStdString(node->getAspectRatio()),QString::fromStdString(node->getResolution()));
    dlg->setInitialPrompt(QString::fromStdString(node->getContentText()));
    if(node->getProperty("editor_mask_source","")==imgPath.toStdString())dlg->setInitialMask(QString::fromStdString(node->getProperty("editor_mask_path","")));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    connect(dlg, &QDialog::accepted, this, [this, node, dlg, frame, imgPath]() {
        if (dlg->isApplied()) {
            if(node->isGenerating())return;
            auto inputs=node->getEditorInputImages();if(frame>=int(inputs.size()))inputs.resize(frame+1);inputs[frame]=dlg->sourcePath().toStdString();node->setEditorInputImages(inputs);if(frame==0)node->setImagePathA(dlg->sourcePath().toStdString());
            node->setProperty("editor_mask_path",dlg->maskPath().toStdString());
            node->setProperty("editor_mask_frame",std::to_string(frame));node->setProperty("editor_mask_source",dlg->sourcePath().toStdString());
            if(!dlg->getPrompt().isEmpty())node->setContentText(dlg->getPrompt().toStdString());
            if(!dlg->outputPath().isEmpty()) {auto outputs=node->getEditorOutputImages();if(frame>=int(outputs.size()))outputs.resize(frame+1);outputs[frame]=dlg->outputPath().toStdString();node->setEditorOutputImages(outputs);node->setOutputImagePath(dlg->outputPath().toStdString());node->addHistoryOutput(dlg->outputPath().toStdString());}
            if(m_scene.getEntity(node->getId())==node) { node->markDirty(); m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId()); update(); }
            emit statusMessageChanged(QString("Inpainting mask applied to: %1").arg(QString::fromStdString(node->getTitle())));
        }
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void CanvasWidget::exportEditorImages(std::shared_ptr<Canvas::NodeEntity> node,bool all) {
    const auto frames=Services::exportFrames(*node,all);
    if(frames.isEmpty()){emit statusMessageChanged("No generated frames selected");return;}
    const bool zip=node->getProperty("editor_create_zip","0")=="1";
    const auto destination=zip?QFileDialog::getSaveFileName(this,"Export frames ZIP","frames.zip","ZIP archive (*.zip)"):QFileDialog::getExistingDirectory(this,"Export frames");
    if(destination.isEmpty())return;
    const auto result=zip?Services::exportFramesZip(frames,destination):Services::exportFramesFolder(frames,destination);
    emit statusMessageChanged(result.error.isEmpty()?QString("Exported %1 frames to %2").arg(result.count).arg(destination):QString("Exported %1 frames. %2").arg(result.count).arg(result.error));
}

void CanvasWidget::exportEditorImagesZip(std::shared_ptr<Canvas::NodeEntity> node, bool all) {
    if (!node) return;
    const auto frames = Services::exportFrames(*node, all);
    if (frames.isEmpty()) {
        emit statusMessageChanged("No generated frames selected for ZIP export");
        return;
    }
    QString defaultName = QString("frames_%1.zip").arg(node->getId());
    QString destination = QFileDialog::getSaveFileName(this, "Export frames ZIP", defaultName, "ZIP archive (*.zip)");
    if (destination.isEmpty()) return;
    const auto result = Services::exportFramesZip(frames, destination);
    emit statusMessageChanged(result.error.isEmpty()
        ? QString("Exported %1 frames to ZIP: %2").arg(result.count).arg(destination)
        : QString("Exported %1 frames. %2").arg(result.count).arg(result.error));
}

void CanvasWidget::sendEditorInputsToNote(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    auto imgs = node->getEditorInputImages();
    if (imgs.empty() && !node->getImagePathA().empty()) imgs.push_back(node->getImagePathA());
    if (imgs.empty()) {
        emit statusMessageChanged("No input images to send to Note");
        return;
    }

    Canvas::EntityId noteId = m_scene.generateId();
    float nx = node->getBounds().x + node->getBounds().width + 40.0f;
    float ny = node->getBounds().y;
    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, nx, ny);

    Core::Text::NoteNodeState noteState;
    noteState.text = QString("References from %1 (Inputs)").arg(QString::fromStdString(node->getTitle())).toStdString();
    noteState.activeTab = "reference";

    int idx = 1;
    for (const auto& img : imgs) {
        if (img.empty() || !QFile::exists(QString::fromStdString(img))) continue;
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = img;
        item.caption = QString("Input Image #%1").arg(idx++).toStdString();
        noteState.references.push_back(item);
    }

    noteState.saveToNode(*noteNode);
    m_scene.addEntity(noteNode);
    m_scene.clearSelection();
    noteNode->setSelected(true);

    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
    update();
    emit statusMessageChanged(QString("Created Note node with %1 input references").arg(noteState.references.size()));
}

void CanvasWidget::sendEditorOutputsToNote(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    const auto& imgs = node->getEditorOutputImages();
    std::vector<std::string> validImgs;
    for (const auto& img : imgs) {
        if (!img.empty() && QFile::exists(QString::fromStdString(img))) {
            validImgs.push_back(img);
        }
    }
    if (validImgs.empty() && !node->getOutputImagePath().empty() && QFile::exists(QString::fromStdString(node->getOutputImagePath()))) {
        validImgs.push_back(node->getOutputImagePath());
    }
    if (validImgs.empty()) {
        emit statusMessageChanged("No output images to send to Note");
        return;
    }

    Canvas::EntityId noteId = m_scene.generateId();
    float nx = node->getBounds().x + node->getBounds().width + 40.0f;
    float ny = node->getBounds().y;
    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, nx, ny);

    Core::Text::NoteNodeState noteState;
    noteState.text = QString("References from %1 (Generated Outputs)").arg(QString::fromStdString(node->getTitle())).toStdString();
    noteState.activeTab = "reference";

    int idx = 1;
    for (const auto& img : validImgs) {
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = img;
        item.caption = QString("Frame #%1").arg(idx++).toStdString();
        noteState.references.push_back(item);
    }

    noteState.saveToNode(*noteNode);
    m_scene.addEntity(noteNode);
    m_scene.clearSelection();
    noteNode->setSelected(true);

    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
    update();
    emit statusMessageChanged(QString("Created Note node with %1 output frame references").arg(noteState.references.size()));
}

void CanvasWidget::syncEditorPrompts(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    Services::EditorInputs gathered;
    for (const auto& [id, c] : m_scene.getAllConnections()) {
        if (c && c->getToNodeId() == node->getId()) {
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
            if (srcNode) {
                if (c->getDataType() == Canvas::PortDataType::Text || c->getDataType() == Canvas::PortDataType::Prompt || c->getDataType() == Canvas::PortDataType::Any) {
                    QString text = QString::fromStdString(srcNode->getContentText());
                    Services::ImageEditorPlan::addPromptInput(gathered, text);
                    if (srcNode->getKind() == Canvas::NodeKind::PromptSequenceEditor) {
                        auto seqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*srcNode);
                        int pIdx = 0;
                        for (const auto& p : seqState.sourcePrompts) {
                            if (!p.prompt.empty()) gathered.framePrompts[pIdx] = QString::fromStdString(p.prompt);
                            pIdx++;
                        }
                    }
                }
            }
        }
    }

    if (!gathered.framePrompts.isEmpty()) {
        QJsonObject localObj;
        for (auto it = gathered.framePrompts.begin(); it != gathered.framePrompts.end(); ++it) {
            localObj[QString::number(it.key())] = it.value();
        }
        node->setProperty("editor_frame_prompts", QJsonDocument(localObj).toJson(QJsonDocument::Compact).toStdString());
        node->setSequentialPromptMode(true);
        node->setSequenceMode(true);
        if (!gathered.framePrompts.value(0).isEmpty()) {
            node->setContentText(gathered.framePrompts.value(0).toStdString());
        }
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Synced %1 frame prompts from upstream sequence").arg(gathered.framePrompts.size()));
    } else if (!gathered.text.isEmpty()) {
        node->setContentText(gathered.text.join(", ").toStdString());
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Synced prompt from upstream text");
    } else {
        emit statusMessageChanged("No upstream sequence prompts found to sync");
    }
}

void CanvasWidget::moveSelectedInputToB(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    auto inImgs = node->getEditorInputImages();
    int selIdx = node->getSelectedSourceFrameIndex();
    if (selIdx >= 0 && selIdx < static_cast<int>(inImgs.size())) {
        std::string imgPath = inImgs[selIdx];
        if (!imgPath.empty()) {
            auto bImgs = node->getEditorInputImagesB();
            bImgs.push_back(imgPath);
            node->setEditorInputImagesB(bImgs);
            if (bImgs.size() == 1) node->setImagePathB(imgPath);

            inImgs.erase(inImgs.begin() + selIdx);
            node->setEditorInputImages(inImgs);
            if (!inImgs.empty()) node->setImagePathA(inImgs[0]);
            else node->setImagePathA("");
            node->setSelectedSourceFrameIndex(std::max(0, std::min(selIdx, static_cast<int>(inImgs.size()) - 1)));

            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Moved input image to Slot B");
            return;
        }
    }
    emit statusMessageChanged("No valid input image selected in Slot A to move to B");
}

bool CanvasWidget::handleImageEditorBodyPress(const std::shared_ptr<Canvas::NodeEntity>& hitNode, float localX, float localY, QMouseEvent* event, const Canvas::Point2D& worldPos) {
    const float nw = hitNode->getBounds().width;
    const float nh = hitNode->getBounds().height;
    const float hdrH = hitNode->getHeaderHeight();
    float nh = hitNode->getBounds().height;
    float leftW = 380.0f;
    float leftX = 10.0f;
    float rightX = leftX + leftW + 12.0f;
    float rightW = nw - rightX - 10.0f;
    float contentY = hdrH + 6.0f;
    float contentH = nh - hdrH - 16.0f;

    // ==========================================
    // 1. LEFT PANE INTERACTIONS
    // ==========================================
    if (localX >= leftX && localX <= leftX + leftW) {
        // (A) Input Images Header Icons
        float inHdrY = contentY;
        float inHdrH = 26.0f;
        if (localY >= inHdrY && localY <= inHdrY + inHdrH) {
            const QPointF local(localX,localY);
            if(Canvas::EditorCanvasPaging::bank(inHdrY).contains(local)) {
                hitNode->setProperty("editor_source_bank",Canvas::EditorCanvasPaging::sourceB(*hitNode)?"A":"B");update();return true;
            }
            if(Canvas::EditorCanvasPaging::previous(leftX+136,inHdrY).contains(local) || Canvas::EditorCanvasPaging::next(leftX+136,inHdrY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(*hitNode,false,Canvas::EditorCanvasPaging::next(leftX+136,inHdrY).contains(local)?1:-1);update();return true;
            }
            if(hitNode->isGenerating())return true;
            float iconX = leftX + leftW - 20.0f;
            if (localX >= iconX - 44.0f && localX <= iconX - 24.0f) {
                // Add/Paste images from files
                QStringList files = QFileDialog::getOpenFileNames(this, "Select Images for Input Grid", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                if (!files.isEmpty()) {
                    auto curImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
                    for (const auto& f : files) {
                        if (curImgs.size() < Canvas::EditorCanvasPaging::limit) {if(!Canvas::EditorCanvasPaging::sourceB(*hitNode))hitNode->setEditorInputChecked(int(curImgs.size()),true);curImgs.push_back(f.toStdString());}
                    }
                    if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB(curImgs);if(!curImgs.empty())hitNode->setImagePathB(curImgs[0]);}
                    else {hitNode->setEditorInputImages(curImgs);if(!curImgs.empty())hitNode->setImagePathA(curImgs[0]);}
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
                if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB({});hitNode->setImagePathB("");}
                else {hitNode->clearEditorInputImages();hitNode->setImagePathA("");for(int i=0;i<64;++i)hitNode->setEditorInputChecked(i,true);}
                hitNode->setProperty(Canvas::EditorCanvasPaging::key(*hitNode,false),"0");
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
            int slotIdx = Canvas::EditorCanvasPaging::inputCell(*hitNode,QPointF(localX,localY));
            if(slotIdx<0 || slotIdx>=Canvas::EditorCanvasPaging::limit || hitNode->isGenerating())return true;
            float sx = leftX + c * (slotW + slotGap);
            float sy = inGridY + r * (slotH + slotGap);

            // Checkbox click (top-left 16x16)
            if (!Canvas::EditorCanvasPaging::sourceB(*hitNode) && localX <= sx + 18.0f && localY <= sy + 18.0f) {
                hitNode->setEditorInputChecked(slotIdx, !hitNode->isEditorInputChecked(slotIdx));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }

            // Slot Body Click: if empty browse, if filled select or prepare drag
            auto inImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
            std::string existingPath = (slotIdx < static_cast<int>(inImgs.size())) ? inImgs[slotIdx] : "";
            if (existingPath.empty() && slotIdx == 0) existingPath = Canvas::EditorCanvasPaging::fallback(*hitNode);

            if (!existingPath.empty() && QFile::exists(QString::fromStdString(existingPath))) {
                if(Canvas::EditorCanvasPaging::sourceB(*hitNode))hitNode->setProperty("editor_selected_b_index",std::to_string(slotIdx));
                else hitNode->setSelectedSourceFrameIndex(slotIdx);
                hitNode->setProperty("editor_drag_source",Canvas::EditorCanvasPaging::sourceB(*hitNode)?"B":"A");
                m_dragImageStartPos = event->pos();
                m_dragImageCandidateNodeId = hitNode->getId();
                emit statusMessageChanged(QString("Selected input slot #%1").arg(slotIdx + 1));
            } else {
                QString selFile = QFileDialog::getOpenFileName(this, QString("Select Image for Slot #%1").arg(slotIdx + 1), "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                if (!selFile.isEmpty()) {
                    if (slotIdx >= static_cast<int>(inImgs.size())) {
                        inImgs.resize(slotIdx + 1);
                    }
                    inImgs[slotIdx] = selFile.toStdString();
                    if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB(inImgs);if(slotIdx==0)hitNode->setImagePathB(selFile.toStdString());}
                    else {hitNode->setEditorInputImages(inImgs);hitNode->setEditorInputChecked(slotIdx,true);if(slotIdx==0)hitNode->setImagePathA(selFile.toStdString());}
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(QString("Loaded image into slot #%1").arg(slotIdx + 1));
                }
            }
            return true;
        }

        // (C) Batch API Mode Box
        float batchBoxY = inGridY + inGridH + 8.0f;
        float batchBoxH = 40.0f;
        if (localY >= batchBoxY && localY <= batchBoxY + batchBoxH) {
            hitNode->setBatchApiMode(!hitNode->isBatchApiMode());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged(hitNode->isBatchApiMode() ? "Batch API Mode enabled (-50% cost)" : "Batch API Mode disabled (Standard)");
            return true;
        }

        // (D) Sequence Mode Box
        float seqBoxY = batchBoxY + batchBoxH + 8.0f;
        float seqBoxH = hitNode->isSequenceMode() ? 112.0f : 52.0f;
        if (localY >= seqBoxY && localY <= seqBoxY + seqBoxH) {
            if (hitNode->isGenerating()) return true;
            if (localY <= seqBoxY + 28.0f) {
                // Toggle Sequence Mode switch
                hitNode->setSequenceMode(!hitNode->isSequenceMode());
                emit statusMessageChanged(hitNode->isSequenceMode() ? "Sequence Mode enabled" : "Sequence Mode disabled");
            } else if (hitNode->isSequenceMode()) {
                float optY = seqBoxY + 30.0f;
                if (localY >= optY && localY < optY + 24.0f) {
                    hitNode->setSequentialCombinationMode(!hitNode->isSequentialCombinationMode());
                } else if (localY >= optY + 24.0f && localY < optY + 48.0f) {
                    hitNode->setSequentialPromptMode(!hitNode->isSequentialPromptMode());
                } else if (localY >= optY + 48.0f && localY <= optY + 72.0f) {
                    hitNode->setSequentialEditingWithPrompts(!hitNode->isSequentialEditingWithPrompts());
                }
            }
            if (hitNode->isSequentialEditingWithPrompts()) {
                hitNode->setSequentialCombinationMode(false);
                hitNode->setSequentialPromptMode(true);
            }
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }

        // (E) Prompt Box & Library
        float promptHdrY = seqBoxY + seqBoxH + 8.0f;
        float promptHdrH = 24.0f;
        if (localY >= promptHdrY && localY <= promptHdrY + promptHdrH) {
            if (localX >= leftX + leftW - 24.0f) {
                // Clear prompt
                m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode, ""));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared prompt");
                return true;
            } else if (localX <= leftX + 90.0f) {
                openPromptLibrary(hitNode);
                return true;
            }
        }

        // Multiline text area click -> start in-node edit
        float promptInputY = promptHdrY + promptHdrH + 4.0f;
        if (localY >= promptInputY) {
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
            const QPointF local(localX,localY);
            if(Canvas::EditorCanvasPaging::previous(rightX+340,outHdrY).contains(local) || Canvas::EditorCanvasPaging::next(rightX+340,outHdrY).contains(local)) {
                Canvas::EditorCanvasPaging::turn(*hitNode,true,Canvas::EditorCanvasPaging::next(rightX+340,outHdrY).contains(local)?1:-1);update();return true;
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
                        for (int i = 0; i < totalFrames; ++i) hitNode->setEditorOutputChecked(i, true);
                        emit statusMessageChanged("Selected all output frames");
                        break;
                    }
                    case 1: { // Deselect all [⊘]
                        for (int i = 0; i < totalFrames; ++i) hitNode->setEditorOutputChecked(i, false);
                        emit statusMessageChanged("Deselected all output frames");
                        break;
                    }
                    case 2: { // Invert selection [⇄]
                        for (int i = 0; i < totalFrames; ++i) hitNode->setEditorOutputChecked(i, !hitNode->isEditorOutputChecked(i));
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
                    case 7: { // Sync Prompts from Sequence / Refresh [🔄]
                        syncEditorPrompts(hitNode);
                        break;
                    }
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }

        // (C) Bottom Controls Row
        float botCtrlH = 40.0f;
        float botCtrlY = contentY + contentH - botCtrlH;
        if (localY >= botCtrlY && localY <= botCtrlY + botCtrlH) {
            float bx = rightX + 6.0f;
            if (localX >= bx && localX <= bx + 20.0f) {
                // Cycle previous model <
                std::string curModel = hitNode->getModel();
                int curIdx = 0;
                for (size_t i = 0; i < s_allImageModels.size(); ++i) {
                    if (s_allImageModels[i].id.toStdString() == curModel) { curIdx = static_cast<int>(i); break; }
                }
                int newIdx = (curIdx - 1 + static_cast<int>(s_allImageModels.size())) % static_cast<int>(s_allImageModels.size());
                hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
                return true;
            }
            bx += 24.0f;
            if (localX >= bx && localX <= bx + 20.0f) {
                // Cycle next model >
                std::string curModel = hitNode->getModel();
                int curIdx = 0;
                for (size_t i = 0; i < s_allImageModels.size(); ++i) {
                    if (s_allImageModels[i].id.toStdString() == curModel) { curIdx = static_cast<int>(i); break; }
                }
                int newIdx = (curIdx + 1) % static_cast<int>(s_allImageModels.size());
                hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
                return true;
            }
            bx += 26.0f;
            float modelPillW = 160.0f;
            if (localX >= bx && localX <= bx + modelPillW) {
                showModelSelectionMenu(hitNode, event->pos());
                return true;
            }
            bx += modelPillW + 6.0f;
            float arPillW = 68.0f;
            if (localX >= bx && localX <= bx + arPillW) {
                static const std::vector<QString> ratios = { "1:1", "16:9", "9:16", "4:3", "3:4" };
                std::string curRatio = hitNode->getAspectRatio();
                int curIdx = 0;
                for (size_t i = 0; i < ratios.size(); ++i) {
                    if (ratios[i].toStdString() == curRatio) { curIdx = static_cast<int>(i); break; }
                }
                int newIdx = (curIdx + 1) % static_cast<int>(ratios.size());
                hitNode->setAspectRatio(ratios[newIdx].toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Selected Aspect Ratio: " + ratios[newIdx]);
                return true;
            }
            bx += arPillW + 6.0f;
            float resPillW = 58.0f;
            if (localX >= bx && localX <= bx + resPillW) {
                static const std::vector<QString> ress = { "1K", "2K", "4K" };
                std::string curRes = hitNode->getResolution();
                int curIdx = 0;
                for (size_t i = 0; i < ress.size(); ++i) {
                    if (ress[i].toStdString() == curRes) { curIdx = static_cast<int>(i); break; }
                }
                int newIdx = (curIdx + 1) % static_cast<int>(ress.size());
                hitNode->setResolution(ress[newIdx].toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Selected Resolution: " + ress[newIdx]);
                return true;
            }
            bx += resPillW + 6.0f;
            float provPillW = 84.0f;
            if (localX >= bx && localX <= bx + provPillW) {
                showProviderMenu(hitNode, event->pos());
                return true;
            }
            // Run Selected Button
            float runBtnW = 120.0f;
            float runBtnX = rightX + rightW - runBtnW - 36.0f;
            if (localX >= runBtnX && localX <= runBtnX + runBtnW) {
                generateImageEditorForNode(hitNode);
                return true;
            }
            // Trash Button
            if (localX >= rightX + rightW - 30.0f && localX <= rightX + rightW - 6.0f) {
                hitNode->clearEditorOutputImages();
                hitNode->setOutputImagePath("");
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared output images");
                return true;
            }
        }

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
            int cardIdx = Canvas::EditorCanvasPaging::index(*hitNode,true,r * outCols + c);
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
                hitNode->setProperty("editor_drag_source","output");
                const auto& outs = hitNode->getEditorOutputImages();
                std::string cardImg = (cardIdx < static_cast<int>(outs.size())) ? outs[cardIdx] : "";
                if (cardImg.empty() && cardIdx == 0) cardImg = hitNode->getOutputImagePath();

                if (!cardImg.empty() && QFile::exists(QString::fromStdString(cardImg))) {
                    m_dragImageStartPos = event->pos();
                    m_dragImageCandidateNodeId = hitNode->getId();
                    emit statusMessageChanged(QString("Selected output frame #%1").arg(cardIdx + 1));
                } else {
                    emit statusMessageChanged(QString("Selected empty frame #%1; use Run to generate selected frames.").arg(cardIdx+1));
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
