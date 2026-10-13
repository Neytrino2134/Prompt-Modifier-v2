#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"

namespace UI {

std::shared_ptr<Canvas::ConnectionEntity> CanvasWidget::hitTestConnection(const Canvas::Point2D &worldPos,
                                                                          float hitThreshold) const {
    std::shared_ptr<Canvas::ConnectionEntity> bestConn = nullptr;
    float minDistance = hitThreshold;

    for (const auto &[cid, conn] : m_scene.getAllConnections()) {
        auto fromNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getFromNodeId()));
        auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getToNodeId()));
        if (!fromNode || !toNode)
            continue;

        Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
        Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());

        // Fast bounding box check
        Canvas::Rect connBounds{std::min(p0.x, p3.x) - hitThreshold - 20.0f,
                                std::min(p0.y, p3.y) - hitThreshold - 20.0f,
                                std::abs(p3.x - p0.x) + (hitThreshold + 20.0f) * 2.0f,
                                std::abs(p3.y - p0.y) + (hitThreshold + 20.0f) * 2.0f};
        if (!connBounds.contains(worldPos.x, worldPos.y))
            continue;

        float d = hitThreshold + 1.0f;
        if (m_orthogonalWires) {
            std::vector<Canvas::Point2D> pts;
            pts.push_back(p0);
            const float margin = 24.0f;
            if (p3.x > p0.x + margin * 2.0f) {
                float midX = (p0.x + p3.x) * 0.5f;
                pts.push_back({midX, p0.y});
                pts.push_back({midX, p3.y});
            } else {
                float stepOutX = p0.x + margin;
                float stepInX = p3.x - margin;
                float midY = (p0.y + p3.y) * 0.5f;
                pts.push_back({stepOutX, p0.y});
                pts.push_back({stepOutX, midY});
                pts.push_back({stepInX, midY});
                pts.push_back({stepInX, p3.y});
            }
            pts.push_back(p3);

            for (size_t i = 0; i < pts.size() - 1; ++i) {
                float segDist = distanceToSegment(worldPos, pts[i], pts[i + 1]);
                if (segDist < d)
                    d = segDist;
            }
        } else {
            float dx = std::abs(p3.x - p0.x);
            float handleOffset = std::max(60.0f, dx * 0.5f);
            Canvas::Point2D p1{p0.x + handleOffset, p0.y};
            Canvas::Point2D p2{p3.x - handleOffset, p3.y};

            const int segments = 24;
            Canvas::Point2D prevPt = p0;
            for (int i = 1; i <= segments; ++i) {
                float t = static_cast<float>(i) / static_cast<float>(segments);
                float u = 1.0f - t;
                Canvas::Point2D pt{
                    u * u * u * p0.x + 3.0f * u * u * t * p1.x + 3.0f * u * t * t * p2.x + t * t * t * p3.x,
                    u * u * u * p0.y + 3.0f * u * u * t * p1.y + 3.0f * u * t * t * p2.y + t * t * t * p3.y};
                float segDist = distanceToSegment(worldPos, prevPt, pt);
                if (segDist < d)
                    d = segDist;
                prevPt = pt;
            }
        }

        if (d < minDistance) {
            minDistance = d;
            bestConn = conn;
        }
    }

    return bestConn;
}

void CanvasWidget::mousePressEvent(QMouseEvent *event) {
    StyledTooltip::hideTooltip();
    if (m_glassTestVisible && event->button() == Qt::LeftButton &&
        glassTestRect().contains(float(event->pos().x()), float(event->pos().y()))) {
        const auto r = glassTestRect();
        m_glassTestPosition = QPoint(qRound(r.x), qRound(r.y));
        m_glassDragOffset = event->pos() - m_glassTestPosition;
        m_glassTestDragging = true;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    m_lastMousePos = event->pos();
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                      static_cast<float>(event->pos().y()), w, h);

    // If in-node text editing is active and user clicked outside the active field, finish editing
    if (m_textController.isActive()) {
        bool clickOnActiveField = false;
        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity && hitEntity->getId() == m_textController.getActiveNodeId()) {
            auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (hitNode) {
                float lx = worldPos.x - hitNode->getBounds().x;
                float ly = worldPos.y - hitNode->getBounds().y;
                auto field = Canvas::NodeLayout::hitTestTextField(*hitNode, QPointF(lx, ly));
                if (field && field->fieldKey == m_textController.getActiveFieldKey()) {
                    clickOnActiveField = true;
                }
            }
        }
        if (!clickOnActiveField) {
            finishInNodeTextEdit();
        }
    }

    // 1. Right Click -> Context Menu (Add Node Palette)
    if (event->button() == Qt::RightButton) {
        auto batch = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x, worldPos.y));
        if (batch && batch->getKind() == Canvas::NodeKind::BatchPrepare) {
            showBatchPrepareMenu(batch, event->globalPosition().toPoint());
            return;
        }
        showContextMenu(event->pos(), worldPos);
        return;
    }

    // 2. Space / Alt or Middle Mouse Button -> Pan
    if (event->button() == Qt::MiddleButton || m_isSpacePanning ||
        (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier))) {
        m_isPanning = true;
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    // 3. Left Mouse Button -> Tool Actions & Entity Interactions
    if (event->button() == Qt::LeftButton) {
        // Dolly Zoom Tool: Click and drag horizontally to zoom
        if (m_currentTool == CanvasTool::DollyZoom || m_isZPressed) {
            m_isDollyZooming = true;
            m_dollyStartScreenPos = event->pos();
            m_dollyStartWorldPos = worldPos;
            m_dollyInitialZoom = m_camera.getZoom();
            setCursor(Qt::SizeHorCursor);
            return;
        }

        // Cutter Tool: Click to delete wire or drag to slice
        if (m_currentTool == CanvasTool::Cutter) {
            auto hitConn = hitTestConnection(worldPos, 14.0f);
            if (hitConn) {
                m_commandHistory.executeCommand(
                    std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, hitConn));
                Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
                emit statusMessageChanged("Cut connection wire");
                m_hoveredConnectionId = 0;
                update();
                return;
            }

            m_isCutting = true;
            m_cutStartWorldPos = worldPos;
            m_cutEndWorldPos = worldPos;
            m_cutScreenTrail.clear();
            m_cutScreenTrail.push_back(event->pos());
            return;
        }

        // Reroute Tool: Click on canvas -> spawn Reroute Dot
        if (m_currentTool == CanvasTool::Reroute) {
            spawnNode(Canvas::NodeKind::RerouteDot, worldPos);
            return;
        }

        // Selection Tool: Always box marquee select
        if (m_currentTool == CanvasTool::Selection) {
            if (!(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
                m_scene.clearSelection();
            }
            m_isMarqueeSelecting = true;
            m_marqueeStartWorldPos = worldPos;
            m_currentMarqueeWorldRect = Canvas::Rect{worldPos.x, worldPos.y, 0.0f, 0.0f};
            return;
        }

        // Check bottom-right corner resize on all entities
        for (const auto &ent : m_scene.getAllEntities()) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent.second);
            if (node && !node->isCollapsed() && node->getKind() != Canvas::NodeKind::RerouteDot) {
                float rx = node->getBounds().x + node->getBounds().width;
                float ry = node->getBounds().y + node->getBounds().height;
                if (worldPos.x >= rx - 18.0f && worldPos.x <= rx + 6.0f && worldPos.y >= ry - 18.0f &&
                    worldPos.y <= ry + 6.0f) {
                    m_isResizingNode = true;
                    m_resizingNodeId = node->getId();
                    m_imageRenderer->getNodeUiRenderer().setInteractiveResize(
                        node->getId(), m_camera.getZoom() * float(devicePixelRatioF()));
                    m_resizeStartWorldPos = worldPos;
                    m_resizeInitialBounds = node->getBounds();
                    m_scene.select(node->getId(), true);
                    m_scene.bringToFront(node->getId());
                    node->setResizeGripHovered(true);
                    m_hoveredResizeNodeId = node->getId();
                    setCursor(Qt::SizeFDiagCursor);
                    return;
                }
            }
        }

        // Check port connection wire dragging
        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 30.0f, worldPos.y - 30.0f, 60.0f, 60.0f});
        for (const auto &ent : nearby) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (node && !node->isCollapsed()) {
                const auto *hitPort = node->hitTestPort(worldPos.x, worldPos.y, 18.0f);
                if (hitPort) {
                    if (hitPort->direction == Canvas::PortDirection::Output) {
                        // Start dragging from output port
                        m_isConnecting = true;
                        m_connectingStartNodeId = node->getId();
                        m_connectingStartPortId = hitPort->id;
                        m_connectingStartWorldPos = node->getPortWorldPosition(hitPort->id);
                        m_connectingCurrentWorldPos = worldPos;
                        m_connectingColor = hitPort->getColor();
                        setCursor(Qt::CrossCursor);
                        return;
                    } else if (hitPort->direction == Canvas::PortDirection::Input) {
                        // Dragging on input port: disconnect attached wire if connected
                        std::shared_ptr<Canvas::ConnectionEntity> connToDisconnect = nullptr;
                        for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                            if (conn->getToNodeId() == node->getId() && conn->getToPortId() == hitPort->id) {
                                connToDisconnect = conn;
                                break;
                            }
                        }

                        if (connToDisconnect) {
                            Canvas::EntityId fromNodeId = connToDisconnect->getFromNodeId();
                            std::string fromPortId = connToDisconnect->getFromPortId();
                            auto fromNode =
                                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(fromNodeId));

                            // Disconnect the wire and re-route dragging from its source output port
                            m_detachedConnection=connToDisconnect;
                            m_scene.removeConnection(connToDisconnect->getId());
                            Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
                            emit statusMessageChanged("Disconnected wire from " +
                                                      QString::fromStdString(hitPort->id));

                            if (fromNode) {
                                const auto *fromPort = fromNode->findPort(fromPortId);
                                m_isConnecting = true;
                                m_connectingStartNodeId = fromNodeId;
                                m_connectingStartPortId = fromPortId;
                                m_connectingStartWorldPos = fromNode->getPortWorldPosition(fromPortId);
                                m_connectingCurrentWorldPos = worldPos;
                                m_connectingColor = fromPort ? fromPort->getColor() : hitPort->getColor();
                                setCursor(Qt::CrossCursor);
                            }
                            return;
                        } else {
                            // Input port has no connected wire - do not pull out new wire from input
                            return;
                        }
                    }
                }
            }
        }

        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity) {
            bool isCtrl = (event->modifiers() & Qt::ControlModifier);
            bool isShift = (event->modifiers() & Qt::ShiftModifier);

            if (isCtrl) {
                m_scene.toggleSelect(hitEntity->getId());
            } else if (isShift) {
                m_scene.select(hitEntity->getId(), false);
            } else {
                if (!hitEntity->isSelected()) {
                    m_scene.select(hitEntity->getId(), true);
                }
                m_scene.bringToFront(hitEntity->getId());
            }

            auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (hitNode && !isCtrl && !isShift) {
                float localX = worldPos.x - hitNode->getBounds().x;
                float localY = worldPos.y - hitNode->getBounds().y;
                float nw = hitNode->getBounds().width;
                float hdrH = hitNode->getHeaderHeight();

                // The small restore control only appears on hover in headerless mode.
                if (hitNode->isHeaderHidden() && Canvas::NodeHeaderLayout::restoreButton().contains(localX,localY)) {
                    finishInNodeTextEdit();
                    m_commandHistory.executeCommand(std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene,hitNode,false));
                    update();return;
                }
                // 1. Header Controls & Dragging (localY <= hdrH)
                if (!hitNode->isHeaderHidden() && localY <= hdrH) {
                    finishInNodeTextEdit();
                    const Canvas::NodeHeaderLayout headerLayout(nw);

                    // Left side: Collapse Chevron
                    if (headerLayout.button(10).contains(localX,localY)) {
                        m_commandHistory.executeCommand(std::make_unique<Commands::CollapseNodeCommand>(&m_scene,hitNode));
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged(hitNode->isCollapsed() ? "Node collapsed"
                                                                         : "Node expanded");
                        return;
                    }
                    if (headerLayout.button(12).contains(localX,localY)) {
                        m_commandHistory.executeCommand(std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene,hitNode,true));
                        update();return;
                    }
                    // Left side: Pin Button
                    if (headerLayout.button(11).contains(localX,localY)) {
                        hitNode->setPinned(!hitNode->isPinned());
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged(hitNode->isPinned() ? "Node pinned to top"
                                                                      : "Node unpinned");
                        return;
                    }

                    // Header Status Pills for ImageEditor (Auto-insert, Download)
                    if (hitNode->getKind() == Canvas::NodeKind::ImageEditor && headerLayout.hasStatusPills()) {
                        const auto insertPill=headerLayout.statusPill(0),downloadPill=headerLayout.statusPill(2);
                        const float pillY=insertPill.y(),pillH=insertPill.height(),pill1X=insertPill.x(),pill1W=insertPill.width(),pill3X=downloadPill.x(),pill3W=downloadPill.width();

                        if (localY >= pillY && localY <= pillY + pillH) {
                            if (localX >= pill1X && localX <= pill1X + pill1W) {
                                hitNode->setAutoInsertIntoNode(!hitNode->isAutoInsertIntoNode());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged(hitNode->isAutoInsertIntoNode()
                                                              ? "Auto-insert into node: ON"
                                                              : "Auto-insert into node: OFF");
                                return;
                            } else if (localX >= pill3X && localX <= pill3X + pill3W) {
                                exportEditorImages(hitNode, true);
                                return;
                            }
                        }
                    }

                    // Action controls use the same rectangles as the painter.
                    for (int i = 0; i < 10; ++i) {
                        if (headerLayout.button(i).contains(localX,localY)) {
                            switch (i) {
                            case 0: { // Close ✕
                                m_commandHistory.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(&m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{hitNode}));
                                emit statusMessageChanged("Node closed");
                                return;
                            }
                            case 1: { // Detach / Mini-App ↗
                                openNodeInspector(hitNode);
                                return;
                            }
                            case 2: { // Cut Connections ✂
                                auto connections=m_scene.getConnectionsForNode(hitNode->getId());
                                if(!connections.empty()) m_commandHistory.executeCommand(
                                    std::make_unique<Commands::ChangeConnectionsCommand>(&m_scene,std::move(connections),Commands::ChangeConnectionsCommand::Connections{},"Disconnect Node"));
                                emit statusMessageChanged(
                                    QString("Severed connections for %1")
                                        .arg(QString::fromStdString(hitNode->getTitle())));
                                return;
                            }
                            case 3: { // Duplicate Node 🔲
                                Canvas::EntityId newId = m_scene.generateId();
                                auto cloned = Canvas::NodeFactory::createNode(
                                    hitNode->getKind(), newId, hitNode->getBounds().x + 30.0f,
                                    hitNode->getBounds().y + 30.0f, hitNode->getTitle());
                                if (cloned) {
                                    m_scene.clearSelection();
                                    cloned->setSelected(true);
                                    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {cloned};
                                    m_commandHistory.executeCommand(
                                        std::make_unique<Commands::AddEntitiesCommand>(&m_scene,
                                                                                       std::move(ents)));
                                    emit statusMessageChanged("Duplicated node");
                                }
                                return;
                            }
                            case 4: { // Duplicate with Content ➕
                                Canvas::EntityId newId = m_scene.generateId();
                                auto cloned = Canvas::NodeFactory::createNode(
                                    hitNode->getKind(), newId, hitNode->getBounds().x + 30.0f,
                                    hitNode->getBounds().y + 30.0f, hitNode->getTitle());
                                if (cloned) {
                                    cloned->setContentText(hitNode->getContentText());
                                    cloned->setImagePathA(hitNode->getImagePathA());
                                    cloned->setImagePathB(hitNode->getImagePathB());
                                    cloned->setOutputImagePath(hitNode->getOutputImagePath());
                                    m_scene.clearSelection();
                                    cloned->setSelected(true);
                                    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {cloned};
                                    m_commandHistory.executeCommand(
                                        std::make_unique<Commands::AddEntitiesCommand>(&m_scene,
                                                                                       std::move(ents)));
                                    emit statusMessageChanged("Duplicated node with content");
                                }
                                return;
                            }
                            case 5: { // Copy 📄
                                QString textToCopy = QString::fromStdString(hitNode->getContentText());
                                if (textToCopy.isEmpty())
                                    textToCopy = QString::fromStdString(hitNode->getTitle());
                                QApplication::clipboard()->setText(textToCopy);
                                emit statusMessageChanged("Copied node content to clipboard");
                                return;
                            }
                            case 6: { // Paste 📋
                                QString clip = QApplication::clipboard()->text();
                                if (!clip.isEmpty()) {
                                    hitNode->setContentText(clip.toStdString());
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    emit statusMessageChanged("Pasted content into node");
                                }
                                return;
                            }
                            case 7: { // Clear 🗑
                                hitNode->setContentText("");
                                hitNode->setImagePathA("");
                                hitNode->setImagePathB("");
                                hitNode->setOutputImagePath("");
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                emit statusMessageChanged("Cleared node content");
                                return;
                            }
                            case 8: { // Rename ✏
                                bool ok = false;
                                QString newTitle = QInputDialog::getText(
                                    this, "Rename Node", "Enter new title for node:", QLineEdit::Normal,
                                    QString::fromStdString(hitNode->getTitle()), &ok);
                                if (ok && !newTitle.isEmpty()) {
                                    hitNode->setTitle(newTitle.toStdString());
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    emit statusMessageChanged("Renamed node to: " + newTitle);
                                }
                                return;
                            }
                            case 9: { // Help ?
                                emit statusMessageChanged(
                                    QString("Node: %1 (%2)")
                                        .arg(QString::fromStdString(hitNode->getTitle()),
                                             QString::fromStdString(
                                                 Canvas::NodeEntity::getNodeKindName(hitNode->getKind()))));
                                return;
                            }
                            }
                        }
                    }

                    // Clicking on header drag area -> initiate dragging
                    m_isDraggingEntities = true;
                    m_dragStartWorldPos = worldPos;
                    m_draggingInitialPositions.clear();

                    auto selected = m_scene.getSelectedEntities();
                    for (const auto &sEnt : selected) {
                        m_draggingInitialPositions.push_back(
                            {sEnt->getId(), Canvas::Point2D{sEnt->getBounds().x, sEnt->getBounds().y}});
                    }
                    return;
                }

                if (hitNode->isHeaderHidden() && (localY<=hdrH || localX<=4 || localX>=nw-4)) {
                    finishInNodeTextEdit();
                    m_isDraggingEntities=true;m_dragStartWorldPos=worldPos;m_draggingInitialPositions.clear();
                    setCursor(Qt::ClosedHandCursor);
                    for(const auto& entity:m_scene.getSelectedEntities())
                        m_draggingInitialPositions.push_back({entity->getId(),{entity->getBounds().x,entity->getBounds().y}});
                    return;
                }
                // 2. Node Body Interactions (localY > hdrH)
                // Check floating image action pill buttons
                const int imageAction = hitNode->getKind()==Canvas::NodeKind::ImageOutput
                    ? (hitNode->isGenerating()?-1:Canvas::ImageOutputLayout(*hitNode).actionAt(QPointF(localX,localY)))
                    : (hitNode->isImageAreaHovered()?hitNode->getHoveredImageActionBtn():-1);
                if (imageAction >= 0) {
                    int btn = imageAction;
                    std::string imgPath = !hitNode->getOutputImagePath().empty()
                                              ? hitNode->getOutputImagePath()
                                              : hitNode->getImagePathA();
                    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                        if (btn == 0) { // Download / Save
                            QString error;
                            const auto savePath = Services::StoragePaths::copyFile(QString::fromStdString(imgPath), Services::StoragePaths::Category::Images, &error);
                            emit statusMessageChanged(savePath.isEmpty() ? error : "Saved image to: " + savePath);
                            return;
                        } else if (btn == 1) { // Copy
                            QImage img(QString::fromStdString(imgPath));
                            if (!img.isNull()) {
                                QApplication::clipboard()->setImage(img);
                                emit statusMessageChanged("Image copied to clipboard");
                            }
                            return;
                        } else if (btn == 2) { // Close / Clear
                            hitNode->setImagePathA("");
                            hitNode->setOutputImagePath("");
                            hitNode->setImageAreaHovered(false);
                            hitNode->setHoveredImageActionBtn(-1);
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged("Image removed from node");
                            return;
                        }
                    }
                }

                // If clicked inside body with an image, prepare for dragging the image out
                std::string currImg = !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath()
                                                                             : hitNode->getImagePathA();
                if (!currImg.empty() && QFile::exists(QString::fromStdString(currImg))) {
                    m_dragImageStartPos = event->pos();
                    m_dragImageCandidateNodeId = hitNode->getId();
                }

                if (hitNode->getKind() == Canvas::NodeKind::TextInput) {
                    if (handleTextInputBodyPress(hitNode, localX, localY, event, worldPos))
                        return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
                    if (handleImageEditorBodyPress(hitNode, localX, localY, event, worldPos))
                        return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageInput) {
                    if (handleImageInputBodyPress(hitNode, localX, localY, event, worldPos))
                        return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageOutput) {
                    if (handleImageOutputBodyPress(hitNode, localX, localY, event, worldPos))
                        return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageViewer ||
                           hitNode->getKind() == Canvas::NodeKind::ImageInput) {
                    float nw = hitNode->getBounds().width;
                    float nh = hitNode->getBounds().height;
                    QRectF imgBox(10, hdrH + 6.0f, nw - 20.0f, nh - (hdrH + 6.0f) - 10.0f);

                    if (hitNode->getKind() == Canvas::NodeKind::ImageViewer) {
                        auto gallery = hitNode->getGallerySources();
                        if (gallery.size() > 1) {
                            float pillW = 86.0f;
                            float pillH = 20.0f;
                            QRectF gPill(imgBox.right() - pillW - 8.0f, imgBox.bottom() - pillH - 8.0f, pillW,
                                         pillH);
                            if (gPill.contains(localX, localY)) {
                                if (localX <= gPill.left() + 22.0f) {
                                    hitNode->cycleGallery(-1);
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    m_imageLoader.queueLoad(hitNode->getId(), hitNode->getImagePathA(), true);
                                    update();
                                    emit statusMessageChanged(QString("Gallery %1 / %2")
                                                                  .arg(hitNode->getGalleryIndex() + 1)
                                                                  .arg(gallery.size()));
                                    return;
                                } else if (localX >= gPill.left() + 64.0f) {
                                    hitNode->cycleGallery(1);
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    m_imageLoader.queueLoad(hitNode->getId(), hitNode->getImagePathA(), true);
                                    update();
                                    emit statusMessageChanged(QString("Gallery %1 / %2")
                                                                  .arg(hitNode->getGalleryIndex() + 1)
                                                                  .arg(gallery.size()));
                                    return;
                                }
                            }
                        }
                    }

                    if (imgBox.contains(localX, localY)) {
                        m_clickCandidateImageBox = true;
                        m_clickCandidateNodeId = hitNode->getId();
                        m_clickCandidateMousePos = event->pos();
                        std::string curImg = !hitNode->getOutputImagePath().empty()
                                                 ? hitNode->getOutputImagePath()
                                                 : hitNode->getImagePathA();
                        if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
                            m_dragImageStartPos = event->pos();
                            m_dragImageCandidateNodeId = hitNode->getId();
                        }
                        return;
                    }
                } else if (hitNode->getKind() == Canvas::NodeKind::ComfyWorkflow) {
                    float nw = hitNode->getBounds().width;
                    float nh = hitNode->getBounds().height;
                    float contentW = nw - 20.0f;
                    float btnH = 28.0f;
                    float btnY = nh - 12.0f - btnH;
                    QRectF runBtn(10, btnY, (contentW - 8.0f) * 0.65f, btnH);
                    QRectF cfgBtn(runBtn.right() + 8.0f, btnY, contentW - runBtn.width() - 8.0f, btnH);

                    if (runBtn.contains(localX, localY)) {
                        executeChainForNode(hitNode);
                        return;
                    }
                    if (cfgBtn.contains(localX, localY)) {
                        openComfyWorkflowModalForNode(hitNode);
                        return;
                    }
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::GeminiChat) {
                    handleGeminiChatMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::PromptProcessor) {
                    handlePromptProcessorMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::Translator) {
                    handleTranslatorMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::PromptSanitizer) {
                    handlePromptSanitizerMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::PromptAnalyzer) {
                    handlePromptAnalyzerMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageAnalyzer) {
                    handleImageAnalyzerMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::DataReader) {
                    handleDataReaderMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::Note) {
                    handleNoteMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::PromptSequenceEditor) {
                    handlePromptSequenceEditorMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageSequenceGenerator) {
                    handleImageSequenceGeneratorMousePress(hitNode, localX, localY);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                    handleThreeDGeneratorMousePress(hitNode, localX, localY, event);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::ThreeDViewer) {
                    handleThreeDViewerMousePress(hitNode, localX, localY, event);
                    return;
                } else if (hitNode->getKind() == Canvas::NodeKind::BatchPrepare) {
                    handleBatchPrepareMousePress(hitNode, localX, localY, event);
                    return;
                } else {
                    auto hitField = Canvas::NodeLayout::hitTestTextField(*hitNode, QPointF(localX, localY));
                    if (hitField) {
                        startInNodeTextEdit(hitNode, hitField->fieldKey, QPointF(localX, localY));
                    }
                    return;
                }
            } else if (!hitNode) {
                // If clicked an image entity, allow dragging
                m_isDraggingEntities = true;
                m_dragStartWorldPos = worldPos;
                m_draggingInitialPositions.clear();
                auto selected = m_scene.getSelectedEntities();
                for (const auto &sEnt : selected) {
                    m_draggingInitialPositions.push_back(
                        {sEnt->getId(), Canvas::Point2D{sEnt->getBounds().x, sEnt->getBounds().y}});
                }
            }
        } else {
            // Clicked empty canvas
            if (!(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
                m_scene.clearSelection();
            }

            // In Edit Tool: Left drag on empty canvas pans the view like Hand tool!
            if (m_currentTool == CanvasTool::Edit) {
                m_isPanning = true;
                setCursor(Qt::ClosedHandCursor);
                return;
            }

            // Start marquee selection
            m_isMarqueeSelecting = true;
            m_marqueeStartWorldPos = worldPos;
            m_currentMarqueeWorldRect = Canvas::Rect{worldPos.x, worldPos.y, 0.0f, 0.0f};
        }
    }
}

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                          static_cast<float>(event->pos().y()), w, h);

        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (node) {
                float localX = worldPos.x - node->getBounds().x;
                float localY = worldPos.y - node->getBounds().y;
                float hdrH = node->getHeaderHeight();
                float nw = node->getBounds().width;

                if (!node->isHeaderHidden() && localY <= hdrH) {
                    const Canvas::NodeHeaderLayout headerLayout(nw);

                    const bool hitBtn=headerLayout.hit(localX,localY)>=0 || (headerLayout.hasStatusPills() && (headerLayout.statusPill(0).contains(localX,localY) || headerLayout.statusPill(1).contains(localX,localY) || headerLayout.statusPill(2).contains(localX,localY)));

                    // Only toggle collapse when double-clicking FREE header space (not buttons)
                    if (!hitBtn) {
                        m_commandHistory.executeCommand(std::make_unique<Commands::CollapseNodeCommand>(&m_scene,node));
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        emit statusMessageChanged(node->isCollapsed() ? "Node collapsed" : "Node expanded");
                    }
                    return;
                }

                auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
                if (hitField) {
                    if (!m_textController.isActive() || m_textController.getActiveNodeId() != node->getId() ||
                        m_textController.getActiveFieldKey() != hitField->fieldKey) {
                        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
                    }
                    m_textController.handleMouseDoubleClick(QPointF(localX, localY));
                    return;
                }

                // If double-clicking body controls/switches/buttons -> treat as second click so toggle toggles on then off!
                if (node->getKind() == Canvas::NodeKind::TextInput) {
                    if (handleTextInputBodyPress(node, localX, localY, event, worldPos))
                        return;
                    startInlineTextEdit(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::Note) {
                    startInlineTextEdit(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    if (handleImageEditorBodyPress(node, localX, localY, event, worldPos))
                        return;
                    if (localX >= 402) {
                        const auto &images = node->getEditorOutputImages();
                        const int frame = node->getEditorSelectedOutputIndex();
                        const auto path =
                            QString::fromStdString(frame >= 0 && frame < int(images.size())
                                                       ? images[frame]
                                                       : (frame == 0 ? node->getOutputImagePath() : ""));
                        if (!path.isEmpty()) {
                            auto *viewer = new ImageViewerModal(path, this);
                            viewer->setAttribute(Qt::WA_DeleteOnClose);
                            viewer->show();
                        }
                    } else if (Canvas::EditorCanvasPaging::inputCell(*node, QPointF(localX, localY)) >= 0) {
                        if (Canvas::EditorCanvasPaging::sourceB(*node)) {
                            const int index =
                                Canvas::EditorCanvasPaging::inputCell(*node, QPointF(localX, localY));
                            const auto &inputs = Canvas::EditorCanvasPaging::inputs(*node);
                            const auto path = QString::fromStdString(
                                index < int(inputs.size()) ? inputs[index]
                                                           : (index == 0 ? node->getImagePathB() : ""));
                            if (!path.isEmpty()) {
                                auto *viewer = new ImageViewerModal(path, this);
                                viewer->setAttribute(Qt::WA_DeleteOnClose);
                                viewer->show();
                            }
                        }
                    }
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ImageInput) {
                    if (handleImageInputBodyPress(node, localX, localY, event, worldPos))
                        return;
                    if (!node->getImagePathA().empty() &&
                        QFile::exists(QString::fromStdString(node->getImagePathA()))) {
                        openImageViewerForNode(node);
                        return;
                    }
                } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                    if (handleImageOutputBodyPress(node, localX, localY, event, worldPos))
                        return;
                } else if (node->getKind() == Canvas::NodeKind::ImageViewer ||
                           node->getKind() == Canvas::NodeKind::MediaViewer) {
                    if (!node->getImagePathA().empty() &&
                        QFile::exists(QString::fromStdString(node->getImagePathA()))) {
                        openImageViewerForNode(node);
                        return;
                    }
                } else if (node->getKind() == Canvas::NodeKind::ComfyWorkflow) {
                    openComfyWorkflowModalForNode(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                    openThreeDViewerForNode(node);
                    return;
                }
                return;
            }

            auto img = std::dynamic_pointer_cast<Canvas::ImageEntity>(hitEntity);
            if (img && !img->getFilePath().empty()) {
                auto *dlg = new ImageViewerModal(QString::fromStdString(img->getFilePath()), this);
                dlg->show();
                dlg->raise();
                dlg->activateWindow();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

} // namespace UI
