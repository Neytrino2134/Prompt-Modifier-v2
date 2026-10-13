#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

void CanvasWidget::mouseMoveEvent(QMouseEvent *event) {
    if (m_glassTestDragging) {
        const auto r = glassTestRect();
        const QPoint p = event->pos() - m_glassDragOffset;
        m_glassTestPosition = QPoint(std::clamp(p.x(), 0, std::max(0, width()-qRound(r.width))),
                                    std::clamp(p.y(), 0, std::max(0, height()-qRound(r.height))));
        update();
        event->accept();
        return;
    }
    if (m_glassTestVisible && event->buttons() == Qt::NoButton &&
        glassTestRect().contains(float(event->pos().x()), float(event->pos().y()))) {
        StyledTooltip::hideTooltip();
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }
    const auto globalAnchor = [this](float worldX, float worldY) {
        const auto screen = m_camera.worldToScreen(worldX, worldY,
                                                   static_cast<float>(width()), static_cast<float>(height()));
        return mapToGlobal(QPoint(qRound(screen.x), qRound(screen.y)));
    };
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                      static_cast<float>(event->pos().y()), w, h);

    if (m_isOrbiting3D && (event->buttons() & Qt::LeftButton)) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_orbitingNodeId));
        if (node) {
            QPoint diff = event->pos() - m_orbitStartMousePos;
            float newYaw = m_orbitInitialYaw + static_cast<float>(diff.x()) * 0.75f;
            float newPitch =
                std::clamp(m_orbitInitialPitch + static_cast<float>(diff.y()) * 0.75f, -85.0f, 85.0f);
            node->setProperty("threed_yaw", std::to_string(newYaw));
            node->setProperty("threed_pitch", std::to_string(newPitch));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    if (m_textController.isActive() && (event->buttons() & Qt::LeftButton)) {
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            if (m_textController.handleMouseMove(QPointF(localX, localY), event->buttons())) {
                m_imageRenderer->getNodeUiRenderer().invalidateNode(ent->getId());
                update();
                m_lastMousePos = event->pos();
                return;
            }
        }
    }

    if ((event->buttons() & Qt::LeftButton) && m_dragImageCandidateNodeId != 0) {
        if ((event->pos() - m_dragImageStartPos).manhattanLength() >= QApplication::startDragDistance()) {
            Canvas::EntityId dragNodeId = m_dragImageCandidateNodeId;
            m_dragImageCandidateNodeId = 0;
            m_clickCandidateImageBox = false;
            m_clickCandidateNodeId = 0;
            m_isDraggingEntities = false;
            m_draggingInitialPositions.clear();

            auto candNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(dragNodeId));
            if (candNode) {
                std::string imgPath = !candNode->getOutputImagePath().empty() ? candNode->getOutputImagePath()
                                                                              : candNode->getImagePathA();
                if (candNode->getKind() == Canvas::NodeKind::ImageEditor) {
                    const auto bank = candNode->getProperty("editor_drag_source", "output");
                    const auto &images = bank == "output" ? candNode->getEditorOutputImages()
                                                          : (bank == "B" ? candNode->getEditorInputImagesB()
                                                                         : candNode->getEditorInputImages());
                    const int index =
                        bank == "output"
                            ? candNode->getEditorSelectedOutputIndex()
                            : (bank == "B" ? QString::fromStdString(
                                                 candNode->getProperty("editor_selected_b_index", "0"))
                                                 .toInt()
                                           : candNode->getSelectedSourceFrameIndex());
                    imgPath = index >= 0 && index < int(images.size()) ? images[index] : "";
                    if (imgPath.empty() && index == 0)
                        imgPath = bank == "output"
                                      ? candNode->getOutputImagePath()
                                      : (bank == "B" ? candNode->getImagePathB() : candNode->getImagePathA());
                }
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    auto *drag = new QDrag(this);
                    auto *mimeData = new QMimeData();

                    QList<QUrl> urls;
                    urls.append(QUrl::fromLocalFile(QString::fromStdString(imgPath)));
                    mimeData->setUrls(urls);
                    mimeData->setText(QString::fromStdString(imgPath));

                    QImage fullImg(QString::fromStdString(imgPath));
                    if (!fullImg.isNull()) {
                        mimeData->setImageData(fullImg);
                        QImage preview =
                            fullImg.scaled(100, 100, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        drag->setPixmap(QPixmap::fromImage(preview));
                        drag->setHotSpot(QPoint(preview.width() / 2, preview.height() / 2));
                    }

                    drag->setMimeData(mimeData);
                    drag->exec(Qt::CopyAction | Qt::MoveAction);
                    return;
                }
            }
        }
    }

    if (m_isDraggingEntities &&
        (event->pos() - m_clickCandidateMousePos).manhattanLength() >= QApplication::startDragDistance()) {
        m_clickCandidateImageBox = false;
        m_clickCandidateNodeId = 0;
    }

    if (m_isDollyZooming) {
        float deltaX = static_cast<float>(event->pos().x() - m_dollyStartScreenPos.x());
        float factor = std::pow(1.008f, deltaX);
        float targetZoom = std::clamp(m_dollyInitialZoom * factor, 0.10f, 3.00f);

        float screenX = static_cast<float>(m_dollyStartScreenPos.x());
        float screenY = static_cast<float>(m_dollyStartScreenPos.y());
        float currentZoom = m_camera.getZoom();
        if (std::abs(currentZoom) > 0.0001f) {
            float stepFactor = targetZoom / currentZoom;
            m_camera.zoomAt(screenX, screenY, stepFactor, w, h);
            emit zoomChanged(m_camera.getZoom());
        }
        m_lastMousePos = event->pos();
        return;
    }

    if (m_isPanning) {
        float deltaX = static_cast<float>(event->pos().x() - m_lastMousePos.x());
        float deltaY = static_cast<float>(event->pos().y() - m_lastMousePos.y());
        m_camera.pan(deltaX, deltaY);
        m_lastMousePos = event->pos();
        return;
    }

    if (m_isCutting) {
        m_cutEndWorldPos = worldPos;
        m_cutScreenTrail.push_back(event->pos());
        update();
        m_lastMousePos = event->pos();
        return;
    }

    // Cutter Tool Hover: Highlight connection under cursor in glowing Red
    if (m_currentTool == CanvasTool::Cutter) {
        auto hitConn = hitTestConnection(worldPos, 14.0f);
        Canvas::ConnectionId hitCid = hitConn ? hitConn->getId() : 0;

        if (m_hoveredConnectionId != hitCid) {
            for (const auto &[cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(cid == hitCid);
            }
            m_hoveredConnectionId = hitCid;
        }

        if (hitCid != 0) {
            StyledTooltip::showTooltip("Sever Connection", event->globalPosition().toPoint(),
                                       TooltipPlacement::AboveCursor, "Click to Cut");
            setCursor(Qt::PointingHandCursor);
        } else {
            StyledTooltip::hideCanvasTooltip();
            setCursor(Qt::CrossCursor);
        }
        m_lastMousePos = event->pos();
        return;
    } else if (m_hoveredConnectionId != 0) {
        for (const auto &[cid, conn] : m_scene.getAllConnections()) {
            conn->setHovered(false);
        }
        m_hoveredConnectionId = 0;
    }

    if (m_isConnecting) {
        m_connectingCurrentWorldPos = worldPos;
        m_hoveredNodeId = 0;
        m_hoveredPortId.clear();

        auto startEntity = m_scene.getEntity(m_connectingStartNodeId);
        auto startNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(startEntity);
        const auto *startPort = startNode ? startNode->findPort(m_connectingStartPortId) : nullptr;

        // Find candidate compatible input port under cursor to highlight and magnetic-snap
        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 40.0f, worldPos.y - 40.0f, 80.0f, 80.0f});
        for (const auto &ent : nearby) {
            if (ent && ent->getId() != m_connectingStartNodeId) {
                auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
                if (targetNode && !targetNode->isCollapsed()) {
                    const auto *targetPort = targetNode->hitTestPort(worldPos.x, worldPos.y, 22.0f);
                    if (targetPort && targetPort->direction == Canvas::PortDirection::Input) {
                        // Strict type compatibility check
                        if (startPort && m_scene.canConnect(startNode->getId(), startPort->id,
                                                            targetNode->getId(), targetPort->id)) {
                            m_hoveredNodeId = targetNode->getId();
                            m_hoveredPortId = targetPort->id;
                            // Magnetic snap wire to port center
                            m_connectingCurrentWorldPos = targetNode->getPortWorldPosition(targetPort->id);
                            setCursor(Qt::PointingHandCursor);
                            break;
                        }
                    }
                }
            }
        }

        if (m_hoveredNodeId == 0) {
            setCursor(Qt::CrossCursor);
        }

        m_lastMousePos = event->pos();
        return;
    }

    if (m_isResizingNode) {
        float dx = worldPos.x - m_resizeStartWorldPos.x;
        float dy = worldPos.y - m_resizeStartWorldPos.y;

        auto ent = m_scene.getEntity(m_resizingNodeId);
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            float minW = (node->getKind() == Canvas::NodeKind::TextInput)
                             ? 380.0f
                             : ((node->getKind() == Canvas::NodeKind::ImageOutput) ? 480.0f : 220.0f);
            float minH = (node->getKind() == Canvas::NodeKind::TextInput)
                             ? 240.0f
                             : ((node->getKind() == Canvas::NodeKind::ImageOutput)
                                    ? 720.0f
                                    : (node->getHeaderHeight() + 70.0f));
            if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                minW = 1040.0f;
                minH = 700.0f;
            }
            float newW = std::max(minW, m_resizeInitialBounds.width + dx);
            float newH = std::max(minH, m_resizeInitialBounds.height + dy);

            if (m_snapToGrid) {
                newW = std::max(minW, std::round(newW / 20.0f) * 20.0f);
                newH = std::max(minH, std::round(newH / 20.0f) * 20.0f);
            }

            if (node->getBounds().width == newW && node->getBounds().height == newH)
                return;
            m_scene.updateEntityBounds(node->getId(),
                Canvas::Rect{m_resizeInitialBounds.x, m_resizeInitialBounds.y, newW, newH});
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            if (m_textController.isActive() && m_textController.getActiveNodeId() == node->getId()) {
                m_textController.refreshFieldLayout(m_scene);
            }
        }
        return;
    }

    if (m_draggingCropNodeId != 0 && m_draggingCropHandle >= 0) {
        auto ent = m_scene.getEntity(m_draggingCropNodeId);
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            float dx = (worldPos.x - m_cropDragStartWorldPos.x) / std::max(50.0f, node->getBounds().width);
            float dy = (worldPos.y - m_cropDragStartWorldPos.y) / std::max(50.0f, node->getBounds().height);

            float nx = m_cropInitialBounds.x();
            float ny = m_cropInitialBounds.y();
            float nw = m_cropInitialBounds.width();
            float nh = m_cropInitialBounds.height();

            if (m_draggingCropHandle == 8) { // Move
                nx = std::clamp(nx + dx, 0.0f, 1.0f - nw);
                ny = std::clamp(ny + dy, 0.0f, 1.0f - nh);
            } else {
                if (m_draggingCropHandle == 0 || m_draggingCropHandle == 3 ||
                    m_draggingCropHandle == 6) { // Left (NW, SW, W)
                    float newX = std::clamp(nx + dx, 0.0f, nx + nw - 0.05f);
                    nw += nx - newX;
                    nx = newX;
                }
                if (m_draggingCropHandle == 1 || m_draggingCropHandle == 2 ||
                    m_draggingCropHandle == 7) { // Right (NE, SE, E)
                    nw = std::clamp(nw + dx, 0.05f, 1.0f - nx);
                }
                if (m_draggingCropHandle == 0 || m_draggingCropHandle == 1 ||
                    m_draggingCropHandle == 4) { // Top (NW, NE, N)
                    float newY = std::clamp(ny + dy, 0.0f, ny + nh - 0.05f);
                    nh += ny - newY;
                    ny = newY;
                }
                if (m_draggingCropHandle == 2 || m_draggingCropHandle == 3 ||
                    m_draggingCropHandle == 5) { // Bottom (SE, SW, S)
                    nh = std::clamp(nh + dy, 0.05f, 1.0f - ny);
                }
            }

            node->setCropBounds(nx, ny, nw, nh);
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return;
    }

    if (m_isDraggingEntities) {
        float rawDx = worldPos.x - m_dragStartWorldPos.x;
        float rawDy = worldPos.y - m_dragStartWorldPos.y;

        float effectiveDx = rawDx;
        float effectiveDy = rawDy;
        m_activeSmartGuides.clear();

        // If dragging single node, calculate smart guides snapping against nearby nodes
        if (m_draggingInitialPositions.size() == 1) {
            auto draggedEnt = m_scene.getEntity(m_draggingInitialPositions[0].id);
            if (draggedEnt) {
                Canvas::Rect targetBounds = draggedEnt->getBounds();
                float curTargetX = m_draggingInitialPositions[0].initialPos.x + rawDx;
                float curTargetY = m_draggingInitialPositions[0].initialPos.y + rawDy;
                float targetW = targetBounds.width;
                float targetH = targetBounds.height;

                float snapThreshold = 10.0f / std::max(0.01f, m_camera.getZoom());
                bool snappedX = false;
                bool snappedY = false;

                if (m_smartGuidesEnabled) {
                    float bestDistX = snapThreshold;
                    float snapDeltaX = 0.0f;
                    Rendering::SmartGuide bestGuideX;

                    float bestDistY = snapThreshold;
                    float snapDeltaY = 0.0f;
                    Rendering::SmartGuide bestGuideY;

                    float myPointsX[3] = {curTargetX, curTargetX + targetW * 0.5f, curTargetX + targetW};
                    float myPointsY[3] = {curTargetY, curTargetY + targetH * 0.5f, curTargetY + targetH};

                    for (const auto &[otherId, otherEnt] : m_scene.getAllEntities()) {
                        if (otherId == draggedEnt->getId() || !otherEnt)
                            continue;
                        const Canvas::Rect &ob = otherEnt->getBounds();

                        float otherPointsX[3] = {ob.x, ob.x + ob.width * 0.5f, ob.x + ob.width};
                        float otherPointsY[3] = {ob.y, ob.y + ob.height * 0.5f, ob.y + ob.height};

                        // Check X alignment
                        for (int i = 0; i < 3; ++i) {
                            for (int j = 0; j < 3; ++j) {
                                float dist = std::abs(myPointsX[i] - otherPointsX[j]);
                                if (dist < bestDistX) {
                                    bestDistX = dist;
                                    snapDeltaX = otherPointsX[j] - myPointsX[i];
                                    snappedX = true;
                                    float guidePos = otherPointsX[j];
                                    float yStart = std::min(curTargetY, ob.y) - 40.0f;
                                    float yEnd = std::max(curTargetY + targetH, ob.y + ob.height) + 40.0f;
                                    bestGuideX = {true, guidePos, yStart, yEnd};
                                }
                            }
                        }

                        // Check Y alignment
                        for (int i = 0; i < 3; ++i) {
                            for (int j = 0; j < 3; ++j) {
                                float dist = std::abs(myPointsY[i] - otherPointsY[j]);
                                if (dist < bestDistY) {
                                    bestDistY = dist;
                                    snapDeltaY = otherPointsY[j] - myPointsY[i];
                                    snappedY = true;
                                    float guidePos = otherPointsY[j];
                                    float xStart = std::min(curTargetX, ob.x) - 40.0f;
                                    float xEnd = std::max(curTargetX + targetW, ob.x + ob.width) + 40.0f;
                                    bestGuideY = {false, guidePos, xStart, xEnd};
                                }
                            }
                        }
                    }

                    if (snappedX) {
                        effectiveDx = rawDx + snapDeltaX;
                        m_activeSmartGuides.push_back(bestGuideX);
                    }
                    if (snappedY) {
                        effectiveDy = rawDy + snapDeltaY;
                        m_activeSmartGuides.push_back(bestGuideY);
                    }
                }

                // Grid snap if not magnetically snapped by smart guides
                if (m_snapToGrid) {
                    if (!snappedX) {
                        float finalX =
                            std::round((m_draggingInitialPositions[0].initialPos.x + effectiveDx) / 20.0f) *
                            20.0f;
                        effectiveDx = finalX - m_draggingInitialPositions[0].initialPos.x;
                    }
                    if (!snappedY) {
                        float finalY =
                            std::round((m_draggingInitialPositions[0].initialPos.y + effectiveDy) / 20.0f) *
                            20.0f;
                        effectiveDy = finalY - m_draggingInitialPositions[0].initialPos.y;
                    }
                }
            }
        } else if (m_snapToGrid && !m_draggingInitialPositions.empty()) {
            // Multi-drag: snap leader entity to 20px grid
            float finalX = std::round((m_draggingInitialPositions[0].initialPos.x + rawDx) / 20.0f) * 20.0f;
            float finalY = std::round((m_draggingInitialPositions[0].initialPos.y + rawDy) / 20.0f) * 20.0f;
            effectiveDx = finalX - m_draggingInitialPositions[0].initialPos.x;
            effectiveDy = finalY - m_draggingInitialPositions[0].initialPos.y;
        }

        for (const auto &item : m_draggingInitialPositions) {
            auto entity = m_scene.getEntity(item.id);
            if (entity) {
                Canvas::Rect b = entity->getBounds();
                b.x = item.initialPos.x + effectiveDx;
                b.y = item.initialPos.y + effectiveDy;
                m_scene.updateEntityBounds(item.id, b);
            }
        }
        return;
    }

    if (m_isMarqueeSelecting) {
        float startX = m_marqueeStartWorldPos.x;
        float startY = m_marqueeStartWorldPos.y;
        float currX = worldPos.x;
        float currY = worldPos.y;

        m_currentMarqueeWorldRect = Canvas::Rect{std::min(startX, currX), std::min(startY, currY),
                                                 std::abs(currX - startX), std::abs(currY - startY)};

        bool isAdditive = (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
        m_scene.selectInRect(m_currentMarqueeWorldRect, isAdditive);
        return;
    }

    if (window() && !window()->isMaximized() && !window()->isFullScreen()) {
        QPoint winLocal = window()->mapFromGlobal(event->globalPosition().toPoint());
        const int border = 10;
        if (winLocal.x() <= border || winLocal.x() >= window()->width() - border || winLocal.y() <= border ||
            winLocal.y() >= window()->height() - border) {
            m_lastMousePos = event->pos();
            return;
        }
    }

    // Dynamic Hover Cursor and Socket Highlights when no buttons are pressed
    auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 40.0f, worldPos.y - 40.0f, 80.0f, 80.0f});

    // 1. Check Ports
    Canvas::EntityId hitPortNodeId = 0;
    std::string hitPortId = "";
    for (const auto &ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            const auto *hp = node->hitTestPort(worldPos.x, worldPos.y, 14.0f);
            if (hp) {
                hitPortNodeId = node->getId();
                hitPortId = hp->id;
                break;
            }
        }
    }

    if (hitPortNodeId != 0) {
        m_hoveredNodeId = hitPortNodeId;
        m_hoveredPortId = hitPortId;
        setCursor(Qt::CrossCursor); // "+" cursor on socket hover

        auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(hitPortNodeId));
        if (targetNode) {
            const auto *p = targetNode->findPort(hitPortId);
            if (p) {
                QString typeStr = (p->dataType == Canvas::PortDataType::Image ||
                                   p->dataType == Canvas::PortDataType::Control)
                                      ? "Image"
                                      : "Text";
                QString dirStr =
                    (p->direction == Canvas::PortDirection::Output) ? "Output Port" : "Input Port";
                QString hintStr = (p->direction == Canvas::PortDirection::Output)
                                      ? "Drag to Connect"
                                      : (p->isConnected ? "Drag to Disconnect" : "Accepts " + typeStr);
                StyledTooltip::showTooltip(
                    QString("%1: %2 (%3)").arg(dirStr, QString::fromStdString(p->name), typeStr),
                    globalAnchor(targetNode->getPortWorldPosition(hitPortId).x,
                                 targetNode->getPortWorldPosition(hitPortId).y),
                    TooltipPlacement::Top, hintStr);
            }
        }

        m_lastMousePos = event->pos();
        return;
    } else {
        m_hoveredNodeId = 0;
        m_hoveredPortId = "";
    }

    // 2. Check Resize Grip at Bottom-Right Corner
    Canvas::EntityId hitResizeId = 0;
    for (const auto &ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node && !node->isCollapsed() && node->getKind() != Canvas::NodeKind::RerouteDot) {
            float rx = node->getBounds().x + node->getBounds().width;
            float ry = node->getBounds().y + node->getBounds().height;
            if (worldPos.x >= rx - 18.0f && worldPos.x <= rx + 4.0f && worldPos.y >= ry - 18.0f &&
                worldPos.y <= ry + 4.0f) {
                hitResizeId = node->getId();
                break;
            }
        }
    }

    if (m_hoveredResizeNodeId != hitResizeId) {
        if (m_hoveredResizeNodeId != 0) {
            auto prevNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
            if (prevNode) {
                prevNode->setResizeGripHovered(false);
            }
        }
        m_hoveredResizeNodeId = hitResizeId;
        if (m_hoveredResizeNodeId != 0) {
            auto currNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
            if (currNode) {
                currNode->setResizeGripHovered(true);
            }
        }
        update();
    }

    if (hitResizeId != 0) {
        StyledTooltip::showTooltip("Resize Node", event->globalPosition().toPoint(),
                                   TooltipPlacement::AboveCursor, "Drag Corner");
        setCursor(Qt::SizeFDiagCursor); // Resize diagonal cursor
        m_lastMousePos = event->pos();
        return;
    }

    // 3. Check Entity Hover & Header Button Hover
    Canvas::EntityId hitHeaderNodeId = 0;
    int hitHeaderBtn = -1;

    auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
    const auto hoverId=hitEntity?hitEntity->getId():0;
    const auto previousHover=property("appearanceHoverNode").toULongLong();
    if(previousHover!=hoverId) {
        if(auto previous=m_scene.getEntity(previousHover)){previous->setHovered(false);if(auto previousNode=std::dynamic_pointer_cast<Canvas::NodeEntity>(previous))previousNode->setHoveredEditorControl(-1);}
        setProperty("appearanceHoverNode",QVariant::fromValue(qulonglong(hoverId)));
        if(hitEntity && Rendering::NodeAppearance::glowEnabled) {
            hitEntity->setHovered(true);
            if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);node && !node->isPinned())m_scene.bringToFront(hoverId);
        }
        update();
    } else if(hitEntity)hitEntity->setHovered(Rendering::NodeAppearance::glowEnabled);
    if (hitEntity) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (node) {
            float localX = worldPos.x - node->getBounds().x;
            float localY = worldPos.y - node->getBounds().y;
            float nw = node->getBounds().width;
            float hdrH = node->getHeaderHeight();

            if(node->getKind()==Canvas::NodeKind::TextInput) {
                const int control=node->isCollapsed()?-1:Canvas::TextInputLayout(*node).hit(QPointF(localX,localY));
                if(node->getHoveredEditorControl()!=control){node->setHoveredEditorControl(control);update();}
            }
            if(node->getKind()==Canvas::NodeKind::ImageEditor) {
                const int control=node->isCollapsed()?-1:Canvas::ImageEditorLayout(*node).hoverAt(QPointF(localX,localY),node->isSequenceMode());
                if(node->getHoveredEditorControl()!=control){node->setHoveredEditorControl(control);update();}
            } else if(node->getKind()==Canvas::NodeKind::ImageOutput) {
                const int control=node->isCollapsed()?-1:Canvas::ImageOutputLayout(*node).controlAt(QPointF(localX,localY));
                if(node->getHoveredEditorControl()!=control){node->setHoveredEditorControl(control);update();}
            } else if(node->getKind()==Canvas::NodeKind::ImageInput) {
                const int control=node->isCollapsed()?-1:Canvas::ImageInputLayout(*node).controlAt(QPointF(localX,localY),node->getImageInputMode());
                if(node->getHoveredEditorControl()!=control){node->setHoveredEditorControl(control);update();}
            }

            if (node->isHeaderHidden() && Canvas::NodeHeaderLayout::restoreButton().contains(localX,localY)) {
                hitHeaderNodeId=node->getId();hitHeaderBtn=12;setCursor(Qt::PointingHandCursor);
            }
            if (!node->isHeaderHidden() && localY <= hdrH) {
                const Canvas::NodeHeaderLayout headerLayout(nw);
                const int button=headerLayout.hit(localX,localY);
                if(button>=0) {hitHeaderNodeId=node->getId();hitHeaderBtn=button;setCursor(Qt::PointingHandCursor);}
                else if(node->getKind()==Canvas::NodeKind::ImageEditor && headerLayout.hasStatusPills() &&
                        (headerLayout.statusPill(0).contains(localX,localY) || headerLayout.statusPill(2).contains(localX,localY)))setCursor(Qt::PointingHandCursor);
                else setCursor(Qt::ArrowCursor);
            } else if (node->isHeaderHidden() && localY<=hdrH && hitHeaderBtn!=12) {
                setCursor(Qt::OpenHandCursor);
            } else if (hitHeaderBtn != 12) {
                // Body: Buttons / Links vs Text input
                if (node->getKind() == Canvas::NodeKind::TextInput) {
                    const Canvas::TextInputLayout layout(*node);
                    setCursor(layout.hit(QPointF(localX,localY))>=0?Qt::PointingHandCursor:layout.field().contains(QPointF(localX,localY))?Qt::IBeamCursor:Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    setCursor(Canvas::ImageEditorLayout(*node).prompt().contains(QPointF(localX,localY))?Qt::IBeamCursor:Qt::PointingHandCursor);
                } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                    const std::string path=!node->getOutputImagePath().empty()?node->getOutputImagePath():node->getImagePathA();
                    const bool hasImage=!node->isGenerating() && !path.empty() && QFile::exists(QString::fromStdString(path));
                    setCursor(Canvas::ImageOutputLayout(*node).cursorAt(QPointF(localX,localY),hasImage));
                } else if (
                           node->getKind() == Canvas::NodeKind::ImageViewer ||
                           node->getKind() == Canvas::NodeKind::ImageInput) {
                    setCursor(Qt::PointingHandCursor);
                } else {
                    setCursor(Qt::IBeamCursor);
                }
            }
        }
    }

    // 3.5 Check Image Area & Floating Action Pill Hover
    Canvas::EntityId hitImageNodeId = 0;
    int hitImageBtn = -1;
    QPoint imageButtonAnchor;

    if (hitEntity) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (node && !node->isCollapsed()) {
            float localX = worldPos.x - node->getBounds().x;
            float localY = worldPos.y - node->getBounds().y;
            float nw = node->getBounds().width;
            float nh = node->getBounds().height;
            float hdrH = node->getHeaderHeight();

            if (localY > hdrH) {
                std::string imgPath =
                    !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    QRectF imgBox;
                    if (node->getKind() == Canvas::NodeKind::ImageViewer ||
                        node->getKind() == Canvas::NodeKind::ImageInput) {
                        imgBox = QRectF(10, hdrH + 6.0f, nw - 20.0f, nh - (hdrH + 6.0f) - 10.0f);
                    } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                        imgBox = Canvas::ImageOutputLayout(*node).imageRect();
                    }

                    if (imgBox.isValid() && imgBox.contains(localX, localY)) {
                        hitImageNodeId = node->getId();
                        float pillW = 76.0f;
                        float pillH = 26.0f;
                        float pillX = imgBox.right() - pillW - 6.0f;
                        float pillY = imgBox.top() + 6.0f;
                        QRectF pillRect(pillX, pillY, pillW, pillH);

                        if (pillRect.contains(localX, localY) && (node->getKind()!=Canvas::NodeKind::ImageOutput || (!node->isGenerating() && Canvas::ImageOutputLayout(*node).actionAt(QPointF(localX,localY))>=0))) {
                            int bIdx = static_cast<int>((localX - (pillX + 4.0f)) / 23.0f);
                            hitImageBtn = std::clamp(bIdx, 0, 2);
                            imageButtonAnchor = globalAnchor(node->getBounds().x + pillX + 4.0f +
                                                                 hitImageBtn * 23.0f + 11.5f,
                                                             node->getBounds().y + pillY);
                            setCursor(Qt::PointingHandCursor);
                        } else {
                            if (node->getKind()!=Canvas::NodeKind::ImageOutput) setCursor(Qt::OpenHandCursor);
                        }
                    }
                }
            }
        }
    }

    // Update Hovered Image Action Bar across nodes
    if (m_hoveredImageNodeId != hitImageNodeId || m_hoveredImageActionBtn != hitImageBtn) {
        if (m_hoveredImageNodeId != 0) {
            auto prevNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
            if (prevNode) {
                prevNode->setImageAreaHovered(false);
                prevNode->setHoveredImageActionBtn(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
            }
        }
        m_hoveredImageNodeId = hitImageNodeId;
        m_hoveredImageActionBtn = hitImageBtn;
        if (m_hoveredImageNodeId != 0) {
            auto currNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
            if (currNode) {
                currNode->setImageAreaHovered(true);
                currNode->setHoveredImageActionBtn(hitImageBtn);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(currNode->getId());
            }
        }
        update();
    }

    // Update Hovered Header Button state across nodes & show StyledTooltip
    if (m_hoveredHeaderNodeId != hitHeaderNodeId || m_hoveredHeaderButton != hitHeaderBtn) {
        if (m_hoveredHeaderNodeId != 0) {
            auto prevNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
            if (prevNode) {
                prevNode->setHoveredHeaderButton(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
            }
        }
        m_hoveredHeaderNodeId = hitHeaderNodeId;
        m_hoveredHeaderButton = hitHeaderBtn;
        if (m_hoveredHeaderNodeId != 0) {
            auto currNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
            if (currNode) {
                currNode->setHoveredHeaderButton(hitHeaderBtn);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(currNode->getId());
            }
        }
        update();
    }

    auto textHover = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
    if(textHover && textHover->getHoveredEditorControl()>=0 && hitHeaderBtn<0 && hitResizeId==0) {
        if(textHover->getKind()==Canvas::NodeKind::TextInput) {
            const int control=textHover->getHoveredEditorControl();
            const Canvas::TextInputLayout layout(*textHover);
            const auto rect = (control == 0) ? layout.library()
                            : (control == 4) ? layout.libraryWindow()
                            : layout.action(control - 1);
            const auto bounds=textHover->getBounds();
            const char* captions[] = {
                "Prompt Library (Меню каталога)",
                "Добавить в библиотеку",
                "Добавить творческую подсказку",
                "Диктовка",
                "Открыть окно библиотеки промптов"
            };
            const char* caption = (control >= 0 && control < 5) ? captions[control] : "Prompt Library";
            StyledTooltip::showTooltip(QString::fromUtf8(caption),globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::AboveCursor);
        } else if(textHover->getKind()==Canvas::NodeKind::ImageEditor) {
            const int control=textHover->getHoveredEditorControl();
            if(control>=50 && control<=54) {
                const Canvas::ImageEditorLayout layout(*textHover);
                const auto rect = (control == 50) ? layout.promptLibrary()
                                : (control == 51) ? layout.promptLibraryWindow()
                                : layout.promptAction(control - 52);
                const auto bounds=textHover->getBounds();
                const char* captions[] = {
                    "Prompt Library (Меню каталога)",
                    "Открыть окно библиотеки промптов",
                    "Добавить в библиотеку",
                    "Добавить творческую подсказку",
                    "Диктовка"
                };
                StyledTooltip::showTooltip(QString::fromUtf8(captions[control - 50]),globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::AboveCursor);
            }
        }
    } else if (hitImageBtn >= 0) {
        QPoint gp = imageButtonAnchor;
        switch (hitImageBtn) {
        case 0:
            StyledTooltip::showTooltip("Download Image", gp, TooltipPlacement::AboveCursor, "Save",
                                       "Save image to disk");
            break;
        case 1:
            StyledTooltip::showTooltip("Copy Image", gp, TooltipPlacement::AboveCursor, "Ctrl+C",
                                       "Copy image to clipboard");
            break;
        case 2:
            StyledTooltip::showTooltip("Clear Image", gp, TooltipPlacement::AboveCursor, "Delete",
                                       "Remove image from node");
            break;
        }
    } else if (hitHeaderBtn >= 0) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(hitHeaderNodeId));
        const auto bounds = node->getBounds();
        const auto buttonRect=node->isHeaderHidden()?Canvas::NodeHeaderLayout::restoreButton():Canvas::NodeHeaderLayout(bounds.width).button(hitHeaderBtn);
        const QPoint gp=globalAnchor(bounds.x+float(buttonRect.center().x()),bounds.y+float(buttonRect.top()));
        switch (hitHeaderBtn) {
        case 12:
            StyledTooltip::showTooltip(node->isHeaderHidden() ? "Show Panel" : "Hide Panel",gp,TooltipPlacement::AboveCursor,"H","Toggle node header");
            break;
        case 10:
            StyledTooltip::showTooltip("Collapse / Expand Node", gp, TooltipPlacement::AboveCursor, "Click");
            break;
        case 11:
            StyledTooltip::showTooltip("Pin Node (Always on Top)", gp, TooltipPlacement::AboveCursor,
                                       "Click");
            break;
        case 0:
            StyledTooltip::showTooltip("Close Node", gp, TooltipPlacement::AboveCursor, "Delete",
                                       "Remove node from canvas");
            break;
        case 1:
            StyledTooltip::showTooltip("Detach Mini-App Inspector", gp, TooltipPlacement::AboveCursor,
                                       "Popout", "Open node in standalone dialog");
            break;
        case 2:
            StyledTooltip::showTooltip("Sever All Connections", gp, TooltipPlacement::AboveCursor, "Cut",
                                       "Disconnect all wires");
            break;
        case 3:
            StyledTooltip::showTooltip("Duplicate Node", gp, TooltipPlacement::AboveCursor, "Ctrl+D",
                                       "Create copy of node");
            break;
        case 4:
            StyledTooltip::showTooltip("Duplicate with Content", gp, TooltipPlacement::AboveCursor, "+",
                                       "Clone node including prompt and outputs");
            break;
        case 5:
            StyledTooltip::showTooltip("Copy Node Content", gp, TooltipPlacement::AboveCursor, "Ctrl+C",
                                       "Copy prompt/image to clipboard");
            break;
        case 6:
            StyledTooltip::showTooltip("Paste Clipboard Content", gp, TooltipPlacement::AboveCursor, "Ctrl+V",
                                       "Paste text/image into node");
            break;
        case 7:
            StyledTooltip::showTooltip("Clear Node Content", gp, TooltipPlacement::AboveCursor, "Trash",
                                       "Reset prompt and generated images");
            break;
        case 8:
            StyledTooltip::showTooltip("Rename Node", gp, TooltipPlacement::AboveCursor, "F2",
                                       "Edit node title");
            break;
        case 9:
            StyledTooltip::showTooltip("Node Help & Presets", gp, TooltipPlacement::AboveCursor, "?",
                                       "Show parameters and guidance");
            break;
        }
    } else if (hitPortNodeId == 0 && hitResizeId == 0) {
        StyledTooltip::hideCanvasTooltip();
    }

    if (hitEntity) {
        m_lastMousePos = event->pos();
        return;
    }

    // 4. Default Tool Cursor on Canvas
    if (m_currentTool == CanvasTool::Cutter || m_currentTool == CanvasTool::Selection) {
        setCursor(Qt::CrossCursor);
    } else if (m_currentTool == CanvasTool::Reroute) {
        setCursor(Qt::PointingHandCursor);
    } else if (m_currentTool == CanvasTool::DollyZoom || m_isZPressed) {
        setCursor(Qt::SizeHorCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    m_lastMousePos = event->pos();
}

} // namespace UI
