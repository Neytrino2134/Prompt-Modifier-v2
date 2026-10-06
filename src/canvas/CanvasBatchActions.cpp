#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::showBatchPrepareMenu(const std::shared_ptr<Canvas::NodeEntity>& node,const QPoint& screenPos){
    auto state=Core::Batch::BatchPrepareNodeState::fromNode(*node);QMenu menu(this);
    auto* grid=menu.addMenu("Grid and slicing settings");
    for(const auto& preset:{QString("2x2"),QString("1x4"),QString("1x3"),QString("1x2"),QString("2x1"),QString("3x1")})grid->addAction(preset,[&state,preset]{state.gridConfig.applyPreset(preset);});
    grid->addAction("Custom rows / columns",[this,&state]{bool ok=false;int cols=QInputDialog::getInt(this,"Grid","Columns",state.gridConfig.cols,1,32,1,&ok);if(!ok)return;int rows=QInputDialog::getInt(this,"Grid","Rows",state.gridConfig.rows,1,32,1,&ok);if(ok){state.gridConfig.cols=cols;state.gridConfig.rows=rows;state.gridConfig.preset="custom";}});
    grid->addAction("Gutter width",[this,&state]{bool ok=false;int value=QInputDialog::getInt(this,"Gutter","Pixels",state.gridConfig.borderWidth,0,4096,1,&ok);if(ok)state.gridConfig.borderWidth=value;});
    grid->addAction(state.gridConfig.enableBorder?"Disable gutter":"Enable gutter",[&state]{state.gridConfig.enableBorder=!state.gridConfig.enableBorder;});
    grid->addAction(state.gridConfig.borderMode=="inner"?"Gutter on all edges":"Gutter on inner edges",[&state]{state.gridConfig.borderMode=state.gridConfig.borderMode=="inner"?"all":"inner";});
    grid->addAction("Custom divider positions (0..1)",[this,&state]{
        for(bool columns:{true,false}){auto& divs=columns?state.gridConfig.colDividers:state.gridConfig.rowDividers;QStringList text;for(auto v:divs)text<<QString::number(v);
            bool ok=false;auto input=QInputDialog::getText(this,"Dividers",columns?"Column positions, comma-separated":"Row positions, comma-separated",QLineEdit::Normal,text.join(','),&ok);if(!ok)return;
            QVector<float> values;float previous=0;bool valid=true;for(const auto& item:input.split(',',Qt::SkipEmptyParts)){bool parsed=false;float v=item.trimmed().toFloat(&parsed);if(!parsed || !std::isfinite(v) || v<=previous || v>=1){valid=false;break;}values<<v;previous=v;}
            if(!valid || (!values.isEmpty() && values.size()!=(columns?state.gridConfig.cols:state.gridConfig.rows)-1)){emit statusMessageChanged("Dividers must be ordered and match the grid dimensions");return;}divs=values;
        }state.gridConfig.customDividers=true;
    });
    grid->addAction("Crop bounds (normalized)",[this,&state]{
        bool ok=false;double x=QInputDialog::getDouble(this,"Bounds","X (0..1)",state.gridConfig.bounds.x(),0,0.99,3,&ok);if(!ok)return;
        double y=QInputDialog::getDouble(this,"Bounds","Y (0..1)",state.gridConfig.bounds.y(),0,0.99,3,&ok);if(!ok)return;
        double w=QInputDialog::getDouble(this,"Bounds","Width",state.gridConfig.bounds.width(),0.001,1-x,3,&ok);if(!ok)return;
        double h=QInputDialog::getDouble(this,"Bounds","Height",state.gridConfig.bounds.height(),0.001,1-y,3,&ok);if(ok)state.gridConfig.bounds=QRectF(x,y,w,h);
    });
    auto* views=menu.addMenu("Views: assign / transform / clear");
    for(const auto& key:{QString("front"),QString("back"),QString("left"),QString("right")}){
        auto* slot=views->addMenu(key);
        slot->addAction("Assign selected slice",[&state,key]{if(state.selectedSliceIndex>=0 && state.selectedSliceIndex<state.slicedImages.size())state.activeViews.setView(key,state.slicedImages[state.selectedSliceIndex]);});
        slot->addAction("Load view image...",[this,&state,key]{const auto path=QFileDialog::getOpenFileName(this,"View image",{},"Images (*.png *.jpg *.jpeg *.webp)");if(!path.isEmpty())state.activeViews.setView(key,path);});
        slot->addAction("Clear",[&state,key]{state.activeViews.setView(key,{});});
        for(int operation=0;operation<3;++operation)slot->addAction(operation==0?"Rotate 90 degrees":operation==1?"Flip horizontal":"Flip vertical",[this,&state,key,operation]{
            QImage image(state.activeViews.getView(key));if(image.isNull())return;
            image=operation==0?image.transformed(QTransform().rotate(90)):image.mirrored(operation==1,operation==2);
            const auto folder=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/batch_inputs";QDir().mkpath(folder);
            const auto path=folder+"/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
            if(image.save(path,"PNG"))state.activeViews.setView(key,path);else emit statusMessageChanged("Could not save transformed view");
        });
        auto* swaps=slot->addMenu("Swap with");for(const auto& other:{QString("front"),QString("back"),QString("left"),QString("right")})if(other!=key)swaps->addAction(other,[&state,key,other]{const auto a=state.activeViews.getView(key);state.activeViews.setView(key,state.activeViews.getView(other));state.activeViews.setView(other,a);const bool muted=state.mutedViews.isMuted(key);state.mutedViews.setMuted(key,state.mutedViews.isMuted(other));state.mutedViews.setMuted(other,muted);});
    }
    menu.addAction("Save active views as pack",[&state]{state.addPackFromActiveViews();});
    menu.addAction("Duplicate active pack",[&state]{state.duplicatePack(state.activePackId);});
    menu.addAction("Delete active pack",[&state]{state.deletePack(state.activePackId);});
    menu.addAction("Remove selected input",[&state]{if(state.selectedInputIndex>=0 && state.selectedInputIndex<state.inputImages.size())state.inputImages.removeAt(state.selectedInputIndex);state.selectedInputIndex=std::clamp(state.selectedInputIndex,0,std::max(0,int(state.inputImages.size())-1));});
    menu.addAction("Enable pack range...",[this,&state]{bool ok=false;const auto range=QInputDialog::getText(this,"Pack range","First-last (1-based)",QLineEdit::Normal,"1-2",&ok).split('-');if(!ok || range.size()!=2)return;const int first=range[0].toInt(),last=range[1].toInt();if(first<1 || last<first || last>int(state.packs.size()))return;state.setAllPacksEnabled(false);for(int i=first-1;i<last;++i)state.packs[i].enabled=true;});
    menu.addAction("Select failed packs only",[&state]{for(auto& p:state.packs)p.enabled=p.status=="failed";});
    menu.addAction("Export active pack ZIP...",[this,&state,node]{for(const auto& p:state.packs)if(p.id==state.activePackId){const auto path=QFileDialog::getSaveFileName(this,"Export pack",p.name+".zip","ZIP (*.zip)");if(path.isEmpty())return;QString error;if(!Services::Batch3DExecutionService::exportBatchPacksZip({p},state.assetBaseName,path,&error))emit statusMessageChanged(error);else node->setProperty("batch_zip_path",path.toStdString());}});
    menu.addAction("Recover durable batch checkpoint",[this,&state,node]{QString error;Core::Batch::BatchPrepareNodeState recovered;if(Services::Batch3DExecutionService::instance().loadCheckpoint(QString::fromStdString(node->getProperty("batch_checkpoint_id")),&recovered,&error))state=recovered;else emit statusMessageChanged(error);});
    menu.addAction("Remote task verified absent: reset uncertain active pack",[&state]{for(auto& p:state.packs)if(p.id==state.activePackId && p.status=="interrupted" && p.taskId.isEmpty()){p.status="queued";p.error.clear();}});
    menu.addAction("Inspect pack status / task ID",[this,&state]{for(const auto& p:state.packs)if(p.id==state.activePackId)QMessageBox::information(this,p.name,p.status+"\nRemote task: "+p.taskId+"\n"+p.error);});
    if(state.isBatchRunning){for(auto* action:menu.actions())action->setEnabled(false);menu.addAction("Stop monitoring",[this,node]{triggerBatchPrepare3DBatch(node);});}
    const auto before=state.toJson();if(!menu.exec(screenPos))return;
    if(state.toJson()!=before){m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();}
}

void CanvasWidget::handleBatchPrepareMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY, QMouseEvent* event) {
    if (!node || node->isCollapsed()) return;

    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);

    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float topBarH = 26.0f;
    float contentW = nw - 20.0f;

    if(state.isBatchRunning){
        if(QRectF(nw*0.75f,nh-38,nw*0.25f,26).contains(localX,localY))triggerBatchPrepare3DBatch(node);
        return;
    }
    // 1. Top Bar Actions
    // Asset Name rename
    QRectF nameBadge(10.0f, contentY, 210.0f, topBarH);
    if (nameBadge.contains(localX, localY)) {
        bool ok = false;
        QString newName = QInputDialog::getText(this, "Asset Base Name", "Enter asset base name for packs:", QLineEdit::Normal, state.assetBaseName, &ok);
        if (ok && !newName.trimmed().isEmpty()) {
            state.assetBaseName = newName.trimmed();
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return;
    }

    // Auto-Assign toggle
    QRectF autoAssignBtn(228.0f, contentY, 110.0f, topBarH);
    if (autoAssignBtn.contains(localX, localY)) {
        state.autoSendToViews = !state.autoSendToViews;
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Bake original collections before disconnecting; unresolved inputs stay connected.
    QRectF bakeBtn(nw-130,contentY,120,topBarH);
    if(bakeBtn.contains(localX,localY)){
        const auto connections=m_scene.getConnectionsForNode(node->getId());
        for(const auto& c:connections){
            if(c->getToNodeId()!=node->getId())continue;
            auto source=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));if(!source)continue;
            QStringList images;const auto handle=c->getFromPortId();
            if(source->getKind()==Canvas::NodeKind::BatchPrepare){const auto upstream=Core::Batch::BatchPrepareNodeState::fromNode(*source);
                if(handle.starts_with("out_") && handle!="out_multiview")images<<upstream.activeViews.getView(QString::fromStdString(handle.substr(4)));
                else for(const auto& key:{QString("front"),QString("back"),QString("left"),QString("right")})if(!upstream.mutedViews.isMuted(key))images<<upstream.activeViews.getView(key);
            }else{
                const auto& outputs=source->getEditorOutputImages();for(const auto& path:outputs)images<<QString::fromStdString(path);
                if(images.isEmpty())for(const auto& path:source->getGeneratedSlicePaths())images<<QString::fromStdString(path);
                if(images.isEmpty())images<<QString::fromStdString(source->getOutputImagePath().empty()?source->getImagePathA():source->getOutputImagePath());
                if(handle=="out_image" && images.size()>1)images={images.first()};
            }
            bool resolved=false;for(const auto& image:images)if(QFileInfo(image).isFile()){resolved=true;if(!state.inputImages.contains(image))state.inputImages.append(image);}
            if(resolved)m_commandHistory.executeCommand(std::make_unique<Commands::DeleteConnectionCommand>(&m_scene,c));
        }
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();return;
    }

    float colGap = 8.0f;
    float colY = contentY + topBarH + 8.0f;
    float colH = nh - colY - 12.0f;
    float colW = (contentW - 3.0f * colGap) / 4.0f;

    // ---- Column 1: Inputs ----
    float col1X = 10.0f;
    float c1BodyY = colY + 28.0f;
    float btnH = 20.0f;
    QRectF uploadBtn(col1X + 6.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
    if (uploadBtn.contains(localX, localY)) {
        QStringList files = QFileDialog::getOpenFileNames(this, "Select Images", "", "Image Files (*.png *.jpg *.jpeg *.webp)");
        if (!files.isEmpty()) {
            for (const auto& f : files) {
                if (!state.inputImages.contains(f)) state.inputImages.append(f);
            }
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return;
    }

    QRectF pasteBtn(uploadBtn.right() + 4.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
    if (pasteBtn.contains(localX, localY)) {
        const QClipboard* clipboard = QGuiApplication::clipboard();
        if (clipboard->mimeData() && clipboard->mimeData()->hasImage()) {
            QImage img = qvariant_cast<QImage>(clipboard->mimeData()->imageData());
            if (!img.isNull()) {
                QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/batch_inputs";
                QDir().mkpath(folder);
                QString filePath = folder + QString("/paste_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
                img.save(filePath, "PNG");
                state.inputImages.append(filePath);
                m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
            }
        }
        return;
    }

    // Input image selection click
    float listY = c1BodyY + btnH + 6.0f;
    float thumbH = 64.0f;
    int firstInput=std::clamp(QString::fromStdString(node->getProperty("batch_input_scroll","0")).toInt(),0,std::max(0,int(state.inputImages.size())-4));
    int maxVisible = std::min(firstInput+4, static_cast<int>(state.inputImages.size()));
    for (int i = firstInput; i < maxVisible; ++i) {
        float ty = listY + (i-firstInput) * (thumbH + 4.0f);
        QRectF tr(col1X + 6.0f, ty, colW - 12.0f, thumbH);
        if (tr.contains(localX, localY)) {
            state.selectedInputIndex = i;
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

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
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    float infoY = c2BodyY + 2 * (pillH + 4.0f) + 4.0f;
    if(QRectF(col2X+6,infoY,colW-12,18).contains(localX,localY)){showBatchPrepareMenu(node,event->globalPosition().toPoint());return;}
    float actionBtnY = infoY + 22.0f;
    QRectF sliceCurrentBtn(col2X + 6.0f, actionBtnY, colW - 12.0f, 24.0f);
    if (sliceCurrentBtn.contains(localX, localY)) {
        triggerBatchPrepareSlice(node, false);
        return;
    }

    QRectF sliceAllBtn(col2X + 6.0f, actionBtnY + 28.0f, colW - 12.0f, 22.0f);
    if (sliceAllBtn.contains(localX, localY)) {
        triggerBatchPrepareSlice(node, true);
        return;
    }

    const float previewsY=actionBtnY+56.0f;const int sliceFirst=QString::fromStdString(node->getProperty("batch_slice_scroll","0")).toInt();
    for(int i=0;i<4 && sliceFirst+i<state.slicedImages.size();++i){
        QRectF r(col2X+6+(i%2)*((colW-16)*0.5f+4),previewsY+(i/2)*50,(colW-16)*0.5f,46);
        if(r.contains(localX,localY)){state.selectedSliceIndex=sliceFirst+i;m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));showBatchPrepareMenu(node,event->globalPosition().toPoint());return;}
    }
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
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    for(int i=0;i<4;++i)if(QRectF(col3X+6,c3BodyY+i*(vSlotH+4),colW-12,vSlotH).contains(localX,localY)){
        node->setProperty("batch_action_slot",slotKeys[i].toStdString());showBatchPrepareMenu(node,event->globalPosition().toPoint());return;
    }
    // Save as Pack button
    float addPackBtnY = c3BodyY + 4 * (vSlotH + 4.0f) + 4.0f;
    QRectF addPackBtn(col3X + 6.0f, addPackBtnY, colW - 12.0f, 22.0f);
    if (addPackBtn.contains(localX, localY)) {
        state.addPackFromActiveViews();
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Saved pack: %1").arg(state.packs.back().name));
        return;
    }

    // ---- Column 4: Packs & 3D Batch ----
    float col4X = col3X + colW + colGap;
    float c4BodyY = colY + 28.0f;

    // All / None / Invert
    float qbW = (colW - 20.0f) / 3.0f;
    float qbH = 16.0f;
    QRectF allBtn(col4X + 6.0f, c4BodyY, qbW, qbH);
    if (allBtn.contains(localX, localY)) {
        state.setAllPacksEnabled(true);
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    QRectF noneBtn(col4X + 6.0f + qbW + 4.0f, c4BodyY, qbW, qbH);
    if (noneBtn.contains(localX, localY)) {
        state.setAllPacksEnabled(false);
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    QRectF invBtn(col4X + 6.0f + 2 * (qbW + 4.0f), c4BodyY, qbW, qbH);
    if (invBtn.contains(localX, localY)) {
        state.invertPacksSelection();
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Packs selection / checkbox
    float pListY = c4BodyY + qbH + 6.0f;
    float packItemH = 26.0f;
    int firstPack=std::clamp(QString::fromStdString(node->getProperty("batch_pack_scroll","0")).toInt(),0,std::max(0,int(state.packs.size())-6));
    int maxPacks = std::min(firstPack+6, static_cast<int>(state.packs.size()));
    for (int i = firstPack; i < maxPacks; ++i) {
        float py = pListY + 4.0f + (i-firstPack) * (packItemH + 2.0f);
        QRectF pr(col4X + 6.0f, py, colW - 12.0f, packItemH);
        QRectF chkR(pr.left() + 4.0f, py + 5.0f, 14.0f, 14.0f);
        if (chkR.contains(localX, localY)) {
            state.packs[i].enabled = !state.packs[i].enabled;
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
        if (pr.contains(localX, localY)) {
            state.selectPack(state.packs[i].id);
            m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // Bottom actions: Export ZIP / 3D Batch
    float btmActionY = colY + colH - 52.0f;
    QRectF zipBtn(col4X + 6.0f, btmActionY, colW - 12.0f, 22.0f);
    if (zipBtn.contains(localX, localY)) {
        triggerBatchPrepareZip(node);
        return;
    }

    QRectF batchBtn(col4X + 6.0f, btmActionY + 26.0f, colW - 12.0f, 24.0f);
    if (batchBtn.contains(localX, localY)) {
        triggerBatchPrepare3DBatch(node);
        return;
    }
}

void CanvasWidget::triggerBatchPrepareSlice(const std::shared_ptr<Canvas::NodeEntity>& node, bool sliceAll) {
    if (!node) return;
    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);

    QString outDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/slices";
    QDir().mkpath(outDir);

    if (sliceAll) {
        int totalSlices = 0;
        for (const auto& imgPath : state.inputImages) {
            auto slices = state.sliceImage(imgPath, outDir);
            for (const auto& s : slices) {
                if (!state.slicedImages.contains(s)) state.slicedImages.append(s);
            }
            totalSlices += slices.size();
            if(!slices.isEmpty()){
                state.activeViews.front=slices.value(0);state.activeViews.back=slices.value(1);state.activeViews.left=slices.value(2);state.activeViews.right=slices.value(3);
                state.mutedViews={};state.addPackFromActiveViews();
            }
        }
        emit statusMessageChanged(QString("Batch sliced %1 images into %2 slices").arg(state.inputImages.size()).arg(totalSlices));
    } else {
        if (state.selectedInputIndex >= 0 && state.selectedInputIndex < state.inputImages.size()) {
            QString srcPath = state.inputImages[state.selectedInputIndex];
            auto slices = state.sliceImage(srcPath, outDir);
            state.slicedImages = slices;

            // Auto-assign to views if enabled
            if (state.autoSendToViews && !slices.isEmpty()) {
                state.activeViews.front = slices.value(0);
                state.activeViews.back = slices.value(1);
                state.activeViews.left = slices.value(2);
                state.activeViews.right = slices.value(3);
            }
            emit statusMessageChanged(QString("Sliced image into %1 views").arg(slices.size()));
        } else {
            emit statusMessageChanged("No source image selected to slice");
            return;
        }
    }

    m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node,state));
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::triggerBatchPrepare3DBatch(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);

    if (state.isBatchRunning) {
        if(m_activeBatchPrepareNode.lock()!=node){emit statusMessageChanged("This batch belongs to another canvas or session");return;}
        Services::Batch3DExecutionService::instance().cancelBatch();
        state=Core::Batch::BatchPrepareNodeState::fromNode(*node);state.isBatchRunning = false;
        state.saveToNode(*node);
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Cancelled 3D batch generation");
        return;
    }

    QString error;
    Canvas::EntityId nodeId = node->getId();

    QPointer<CanvasWidget> guard(this);auto weak=std::weak_ptr<Canvas::NodeEntity>(node);auto lifetime=m_scene.lifetime();
    auto changed=[guard,weak,lifetime,nodeId](const Core::Batch::BatchPrepareNodeState& execution){
        if(!guard || lifetime.expired()){Services::Batch3DExecutionService::instance().cancelBatch();return;}auto n=weak.lock();if(!n || guard->m_scene.getEntity(nodeId)!=n){Services::Batch3DExecutionService::instance().cancelBatch();return;}
        auto current=Core::Batch::BatchPrepareNodeState::fromNode(*n);
        for(auto& p:current.packs)for(const auto& result:execution.packs)if(p.id==result.id){p.taskId=result.taskId;p.status=result.status;p.progress=result.progress;p.modelUrl=result.modelUrl;p.renderedImageUrl=result.renderedImageUrl;p.error=result.error;}
        current.isBatchRunning=execution.isBatchRunning;current.batchProgressCompleted=execution.batchProgressCompleted;
        current.batchProgressTotal=execution.batchProgressTotal;current.batchProgressPercent=execution.batchProgressPercent;
        current.saveToNode(*n);n->markDirty();guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);guard->update();
    };
    auto done=[guard,weak,lifetime](int succ,int fail){if(guard && guard->m_activeBatchPrepareNode.lock()==weak.lock())guard->m_activeBatchPrepareNode.reset();if(guard && !lifetime.expired() && !weak.expired())emit guard->statusMessageChanged(QString("3D Batch: %1 succeeded, %2 failed/interrupted").arg(succ).arg(fail));};
    auto checkpoint=QString::fromStdString(node->getProperty("batch_checkpoint_id"));
    if(checkpoint.isEmpty()){checkpoint=QUuid::createUuid().toString(QUuid::WithoutBraces);node->setProperty("batch_checkpoint_id",checkpoint.toStdString());}
    bool started=Services::Batch3DExecutionService::instance().startBatch(state,{}, {},done,&error,changed,checkpoint);
    if (!started) {
        emit statusMessageChanged("Failed to start 3D Batch: " + error);
        return;
    }

    m_activeBatchPrepareNode=node;
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
    update();
    emit statusMessageChanged("Started 3D Batch Generation...");
}

void CanvasWidget::triggerBatchPrepareZip(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(*node);
    if (state.packs.empty()) {
        emit statusMessageChanged("No packs available to export");
        return;
    }

    QString defaultName = QString("%1_batch_packs.zip").arg(state.assetBaseName.isEmpty() ? "asset" : state.assetBaseName);
    QString target = QFileDialog::getSaveFileName(this, "Export Batch Packs ZIP", defaultName, "ZIP Archive (*.zip)");
    if (target.isEmpty()) return;

    QString error;
    bool ok = Services::Batch3DExecutionService::exportBatchPacksZip(state.packs, state.assetBaseName, target, &error);
    if (ok) {
        node->setProperty("batch_zip_path",target.toStdString());
        emit statusMessageChanged("Exported batch packs to: " + target);
    } else {
        emit statusMessageChanged("ZIP export failed: " + error);
    }
}

} // namespace UI
