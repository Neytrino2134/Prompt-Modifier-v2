#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (m_textController.isActive()) {
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float w = static_cast<float>(width());
            float h = static_cast<float>(height());
            Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                              static_cast<float>(event->pos().y()), w, h);
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            m_textController.handleMouseRelease(QPointF(localX, localY), event->button());
        }
    }

    m_dragImageCandidateNodeId = 0;
    m_isOrbiting3D = false;
    m_orbitingNodeId = 0;

    if (m_clickCandidateImageBox && m_clickCandidateNodeId != 0) {
        bool wasClick =
            (event->pos() - m_clickCandidateMousePos).manhattanLength() < QApplication::startDragDistance();
        Canvas::EntityId candId = m_clickCandidateNodeId;
        m_clickCandidateImageBox = false;
        m_clickCandidateNodeId = 0;

        if (wasClick && event->button() == Qt::LeftButton) {
            auto candNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(candId));
            if (candNode) {
                std::string curImg = !candNode->getOutputImagePath().empty() ? candNode->getOutputImagePath()
                                                                             : candNode->getImagePathA();
                if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
                    openImageViewerForNode(candNode);
                } else {
                    QString selFile = QFileDialog::getOpenFileName(
                        this, "Select Image", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tiff)");
                    if (!selFile.isEmpty()) {
                        candNode->setImagePathA(selFile.toStdString());
                        if (candNode->getKind() == Canvas::NodeKind::ImageViewer ||
                            candNode->getKind() == Canvas::NodeKind::ImageInput) {
                            candNode->setTitle(QFileInfo(selFile).fileName().toStdString());
                        }
                        candNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(candNode->getId());
                        m_imageLoader.queueLoad(candNode->getId(), selFile.toStdString(), true);
                        emit statusMessageChanged("Loaded image: " + QFileInfo(selFile).fileName());
                        update();
                    }
                }
            }
        }
    }

    if (m_isDollyZooming) {
        m_isDollyZooming = false;
        if (m_currentTool == CanvasTool::DollyZoom) {
            setCursor(Qt::SizeHorCursor);
        } else {
            setActiveTool(m_baseTool);
        }
    }

    if (m_isResizingNode) {
        m_isResizingNode = false;
    }

    if (m_draggingCropNodeId != 0) {
        m_draggingCropNodeId = 0;
        m_draggingCropHandle = -1;
    }

    if (m_isPanning) {
        m_isPanning = false;
        if (m_isSpacePanning) {
            setCursor(Qt::OpenHandCursor);
        } else {
            setActiveTool(m_currentTool);
        }
    }

    if (m_isCutting) {
        m_isCutting = false;
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D endWorld = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                          static_cast<float>(event->pos().y()), w, h);
        Canvas::Point2D startWorld = m_cutStartWorldPos;

        // Check intersections with all connections (orthogonal & bezier)
        std::vector<Canvas::ConnectionId> toRemove;
        for (const auto &[cid, conn] : m_scene.getAllConnections()) {
            auto fromNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getFromNodeId()));
            auto toNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getToNodeId()));
            if (!fromNode || !toNode)
                continue;

            Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
            Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());

            bool hit = false;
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
                    if (lineSegmentsIntersect(startWorld, endWorld, pts[i], pts[i + 1])) {
                        hit = true;
                        break;
                    }
                }
            } else {
                float dx = std::abs(p3.x - p0.x);
                float dist = std::max(60.0f, dx * 0.5f);
                Canvas::Point2D p1{p0.x + dist, p0.y};
                Canvas::Point2D p2{p3.x - dist, p3.y};

                Canvas::Point2D prevPt = p0;
                for (int i = 1; i <= 16; ++i) {
                    float t = static_cast<float>(i) / 16.0f;
                    float omt = 1.0f - t;
                    Canvas::Point2D pt{omt * omt * omt * p0.x + 3 * omt * omt * t * p1.x +
                                           3 * omt * t * t * p2.x + t * t * t * p3.x,
                                       omt * omt * omt * p0.y + 3 * omt * omt * t * p1.y +
                                           3 * omt * t * t * p2.y + t * t * t * p3.y};
                    if (lineSegmentsIntersect(startWorld, endWorld, prevPt, pt)) {
                        hit = true;
                        break;
                    }
                    prevPt = pt;
                }
            }

            if (hit) {
                toRemove.push_back(cid);
            }
        }

        if (!toRemove.empty()) {
            for (auto cid : toRemove) {
                auto conn = m_scene.getConnection(cid);
                if (conn) {
                    m_commandHistory.executeCommand(
                        std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, conn));
                }
            }
            Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
            emit statusMessageChanged(QString("Cut %1 connection wires").arg(toRemove.size()));
        }

        m_cutScreenTrail.clear();
        update();

        if (!isPhysicalModifierDown(VK_CONTROL)) {
            setActiveTool(m_baseTool);
        }
    }

    if (m_isConnecting) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()),
                                                          static_cast<float>(event->pos().y()), w, h);

        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 30.0f, worldPos.y - 30.0f, 60.0f, 60.0f});
        for (const auto &targetEntity : nearby) {
            if (targetEntity && targetEntity->getId() != m_connectingStartNodeId) {
                auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(targetEntity);
                if (targetNode && !targetNode->isCollapsed()) {
                    const auto *targetPort = targetNode->hitTestPort(worldPos.x, worldPos.y, 22.0f);
                    if (targetPort) {
                        auto startEntity = m_scene.getEntity(m_connectingStartNodeId);
                        auto startNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(startEntity);
                        if (startNode) {
                            const auto *startPort = startNode->findPort(m_connectingStartPortId);
                            if (startPort && m_scene.canConnect(startNode->getId(), startPort->id,
                                                                targetNode->getId(), targetPort->id)) {
                                // Ensure from is output and to is input
                                Canvas::EntityId fromId =
                                    (startPort->direction == Canvas::PortDirection::Output)
                                        ? startNode->getId()
                                        : targetNode->getId();
                                std::string fromPId = (startPort->direction == Canvas::PortDirection::Output)
                                                          ? startPort->id
                                                          : targetPort->id;
                                Canvas::EntityId toId =
                                    (startPort->direction == Canvas::PortDirection::Output)
                                        ? targetNode->getId()
                                        : startNode->getId();
                                std::string toPId = (startPort->direction == Canvas::PortDirection::Output)
                                                        ? targetPort->id
                                                        : startPort->id;

                                // If target input already has a connection, disconnect existing first
                                for (const auto &[cid, existingConn] : m_scene.getAllConnections()) {
                                    if (existingConn->getToNodeId() == toId &&
                                        existingConn->getToPortId() == toPId) {
                                        m_commandHistory.executeCommand(
                                            std::make_unique<Commands::DeleteConnectionCommand>(
                                                &m_scene, existingConn));
                                        break;
                                    }
                                }

                                Canvas::PortDataType connType =
                                    (startPort->direction == Canvas::PortDirection::Output)
                                        ? startPort->dataType
                                        : targetPort->dataType;
                                auto conn = m_scene.addConnection(fromId, fromPId, toId, toPId, connType);
                                m_commandHistory.executeCommand(
                                    std::make_unique<Commands::AddConnectionCommand>(&m_scene, conn));
                                Services::AudioService::instance().playSound(
                                    Services::SoundEffect::WireConnect);
                                emit statusMessageChanged(QString("Connected %1 to %2")
                                                              .arg(QString::fromStdString(fromPId))
                                                              .arg(QString::fromStdString(toPId)));
                                break;
                            }
                        }
                    }
                }
            }
        }

        m_isConnecting = false;
        setCursor(Qt::ArrowCursor);
    }

    if (m_isDraggingEntities) {
        m_isDraggingEntities = false;
        m_activeSmartGuides.clear();

        // Record a single MoveEntitiesCommand for undo/redo
        std::vector<Commands::EntityMoveDelta> moves;
        for (const auto &item : m_draggingInitialPositions) {
            auto entity = m_scene.getEntity(item.id);
            if (entity) {
                Canvas::Point2D endPos{entity->getBounds().x, entity->getBounds().y};
                if (std::abs(endPos.x - item.initialPos.x) > 0.1f ||
                    std::abs(endPos.y - item.initialPos.y) > 0.1f) {
                    moves.push_back({item.id, item.initialPos, endPos});
                }
            }
        }

        if (!moves.empty()) {
            m_commandHistory.executeCommand(
                std::make_unique<Commands::MoveEntitiesCommand>(&m_scene, std::move(moves)));
        }
        m_draggingInitialPositions.clear();
    }

    if (m_isMarqueeSelecting) {
        m_isMarqueeSelecting = false;
        m_currentMarqueeWorldRect = Canvas::Rect{0, 0, 0, 0};

        if (!isPhysicalModifierDown(VK_SHIFT)) {
            setActiveTool(m_baseTool);
        }
    }
}

void CanvasWidget::focusOutEvent(QFocusEvent *event) {
    m_isSpacePanning = false;
    m_isPanning = false;
    m_isDollyZooming = false;
    m_isZPressed = false;
    m_isCutting = false;
    m_isMarqueeSelecting = false;
    m_isConnecting = false;
    m_isDraggingEntities = false;
    m_dragImageCandidateNodeId = 0;
    m_clickCandidateImageBox = false;
    m_clickCandidateNodeId = 0;
    m_activeSmartGuides.clear();
    if (m_hoveredResizeNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
        if (prevNode) {
            prevNode->setResizeGripHovered(false);
        }
        m_hoveredResizeNodeId = 0;
        update();
    }
    if (m_hoveredImageNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
        if (prevNode) {
            prevNode->setImageAreaHovered(false);
            prevNode->setHoveredImageActionBtn(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredImageNodeId = 0;
        m_hoveredImageActionBtn = -1;
        update();
    }
    setActiveTool(m_baseTool);
    QWidget::focusOutEvent(event);
}

void CanvasWidget::leaveEvent(QEvent *event) {
    m_dragImageCandidateNodeId = 0;
    m_clickCandidateImageBox = false;
    m_clickCandidateNodeId = 0;
    if (m_hoveredResizeNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
        if (prevNode) {
            prevNode->setResizeGripHovered(false);
        }
        m_hoveredResizeNodeId = 0;
        update();
    }
    if (m_hoveredHeaderNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
        if (prevNode) {
            prevNode->setHoveredHeaderButton(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredHeaderNodeId = 0;
        m_hoveredHeaderButton = -1;
        update();
    }
    if (m_hoveredImageNodeId != 0) {
        auto prevNode =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
        if (prevNode) {
            prevNode->setImageAreaHovered(false);
            prevNode->setHoveredImageActionBtn(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredImageNodeId = 0;
        m_hoveredImageActionBtn = -1;
        update();
    }
    if (m_hoveredNodeId != 0 || !m_hoveredPortId.empty()) {
        m_hoveredNodeId = 0;
        m_hoveredPortId.clear();
        update();
    }
    StyledTooltip::hideTooltip();
    QWidget::leaveEvent(event);
}

} // namespace UI
