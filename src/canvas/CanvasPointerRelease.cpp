#include <QScopeGuard>
#include <iostream>
#include "../serialization/SceneSerializer.h"
#include "CanvasWidgetSupport.h"
#include "IconConverterLayout.h"
#include <QTemporaryDir>
#include "services/ImageDrop.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>

namespace UI {

void CanvasWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (hostedMouseRelease(event))
        return;
    if (textFrameEditPointer(event, 2))
        return;
    if (event->button() == Qt::LeftButton && property("iconSmoothDragNode").toULongLong()) {
        setProperty("iconSmoothDragNode", QVariant());
        event->accept();
        return;
    }
    // Icon Converter: a click on a size frame opens the icon editor now, when the button is released.
    if (event->button() == Qt::LeftButton && property("iconPressNode").toULongLong()) {
        const auto id = property("iconPressNode").toULongLong();
        const int pressedCell = property("iconPressCell").toInt();
        setProperty("iconPressNode", QVariant());
        setProperty("iconPressCell", QVariant());
        const bool click = (event->pos() - m_dragImageStartPos).manhattanLength() < QApplication::startDragDistance();
        m_dragImageCandidateNodeId = 0;
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id));
        if (node && click) {
            const auto world = m_camera.screenToWorld(float(event->position().x()), float(event->position().y()), float(width()), float(height()));
            const Canvas::IconConverterLayout layout(*node);
            const int cell = layout.cellAt(world.x - node->getBounds().x, world.y - node->getBounds().y);
            if (cell == pressedCell && cell >= 0)
                openIconPixelEditor(node, Canvas::IconConverterLayout::displaySizes()[cell]);
        }
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly)) {
        // A resize / move of the frame being edited must not leave the editor without keyboard focus.
        QTimer::singleShot(0, this, [this] {
            if (auto *ed = findChild<QPlainTextEdit *>("TextFrameEditor", Qt::FindDirectChildrenOnly))
                if (!ed->hasFocus())
                    ed->setFocus(Qt::OtherFocusReason);
        });
    }
    if (event->button() == Qt::RightButton && property("rightDragPending").toBool()) {
        const bool dragged = property("rightDragging").toBool();
        setProperty("rightDragPending", false); setProperty("rightDragging", false);
        if (dragged) { unsetCursor(); return; }
        const QPointF world = property("rightDragWorld").toPointF();
        showContextMenu(property("rightDragPos").toPoint(), {float(world.x()), float(world.y())});
        return;
    }
    if (event->button() == Qt::LeftButton && (m_isDrawingArrow || m_isArrowCutting || m_arrowEndDrag || m_arrowLineDrag || m_isDrawingTextFrame || m_isDrawingRectangle)) {
        const auto world = m_camera.screenToWorld(float(event->pos().x()), float(event->pos().y()),
                                                  float(width()), float(height()));
        finishArrowGesture(event, world);
        return;
    }
    if(event->button()==Qt::LeftButton&&!property("editorInputPreviewPath").toString().isEmpty()){
        const auto path=property("editorInputPreviewPath").toString();setProperty("editorInputPreviewPath",QVariant());
        Q_UNUSED(path);
        // A single click only selects the tile; the image opens on double click (see mouseDoubleClickEvent).
        if(m_dragImageCandidateNodeId&&(event->pos()-m_dragImageStartPos).manhattanLength()<QApplication::startDragDistance()){
            m_dragImageCandidateNodeId=0;event->accept();return;
        }
    }
    if(event->button()==Qt::LeftButton&&property("textScrollNode").toULongLong()) {
        setProperty("textScrollNode",QVariant());event->accept();return;
    }
    if(event->button()==Qt::LeftButton&&property("mediaSliderNode").toULongLong()){setProperty("mediaSliderNode",QVariant());event->accept();return;}
    if(event->button()==Qt::LeftButton&&property("editorScrollNode").toULongLong()) {
        setProperty("editorScrollNode",QVariant());update();event->accept();return;
    }
    if(event->button()==Qt::LeftButton&&property("noteDragNode").toULongLong()) {
        const auto id=property("noteDragNode").toULongLong();const auto ref=property("noteDragReference").toString();
        setProperty("noteDragNode",QVariant());setProperty("noteDragReference",QVariant());
        auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id));
        if(node) {
            const auto state=Core::Text::NoteNodeState::fromNode(*node);QStringList paths;int selected=-1;
            for(const auto& item:state.references){if(QString::fromStdString(item.id)==ref)selected=paths.size();paths<<QString::fromStdString(item.image);}
            if(selected>=0){ImageViewerModal viewer(paths,selected,this);viewer.exec();}
        }
        event->accept();return;
    }
    if (event->button() == Qt::LeftButton && property("inputPanelDragNode").toULongLong()) {
        setProperty("inputPanelDragNode", QVariant());
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && property("editorLowerResizeNode").toULongLong()) {
        setProperty("editorLowerResizeNode", QVariant());
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && property("inputLowerResizeNode").toULongLong()) {
        setProperty("inputLowerResizeNode", QVariant());
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && property("inputScrollNode").toULongLong()) {
        setProperty("inputScrollNode", QVariant());
        update();
        event->accept();
        return;
    }
    update();
    if (m_glassTestDragging && event->button() == Qt::LeftButton) {
        m_glassTestDragging = false;
        unsetCursor();
        event->accept();
        return;
    }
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
                        this, "Select Image",
                        Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                        "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tiff *.svg)");
                    if (!selFile.isEmpty()) {
                        candNode->setImagePathA(selFile.toStdString());
                        if (candNode->getKind() == Canvas::NodeKind::ImageViewer ||
                            candNode->getKind() == Canvas::NodeKind::ImageInput) {
                            candNode->setTitle(QFileInfo(selFile).fileName().toStdString());
                        }
                        candNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(candNode->getId());
                        m_imageLoader.queueLoad(candNode->getId(), selFile.toStdString(), true);
                        for (const auto &[cid, c] : m_scene.getAllConnections()) {
                            if (c && c->getFromNodeId() == candNode->getId()) {
                                auto target = std::dynamic_pointer_cast<Canvas::NodeEntity>(
                                    m_scene.getEntity(c->getToNodeId()));
                                if (target && target->getKind() == Canvas::NodeKind::ImageEditor) {
                                    syncEditorImages(target);
                                }
                            }
                        }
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

    if (event->button() == Qt::LeftButton)
        finishNodeGeometryGesture();

    if (m_draggingCropNodeId != 0) {
        const auto input =
            std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_draggingCropNodeId));
        if (input && input->getKind() == Canvas::NodeKind::ImageInput)
            scheduleImageInputPreview(input);
        m_draggingCropNodeId = 0;
        m_draggingCropHandle = -1;
        setProperty("inputNewFramePending",false);
    }

    if (m_isPanning) {
        m_isPanning = false;
        if (m_isSpacePanning || m_currentTool == CanvasTool::Edit) {
            setCursor(Qt::OpenHandCursor);
        } else {
            const auto tool = m_currentTool;
            m_currentTool = CanvasTool::Edit;
            setActiveTool(tool);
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
            if (m_wireStyle==2) {
                hit=lineSegmentsIntersect(startWorld,endWorld,p0,p3);
            } else if (m_orthogonalWires) {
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
            Commands::ChangeConnectionsCommand::Connections removed;
            for (auto cid : toRemove)
                if (auto connection = m_scene.getConnection(cid))
                    removed.push_back(connection);
            m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
                &m_scene, std::move(removed), Commands::ChangeConnectionsCommand::Connections{},
                "Cut Wires"));
            for (const auto &c : removed) {
                auto tNode =
                    std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getToNodeId()));
                if (tNode && tNode->getKind() == Canvas::NodeKind::ImageEditor) {
                    syncEditorConnections(tNode);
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

        bool connected = false;
        auto nearby = queryWithGhosts(Canvas::Rect{worldPos.x - 30.0f, worldPos.y - 30.0f, 60.0f, 60.0f});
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

                                if (m_detachedConnection && m_detachedConnection->getFromNodeId() == fromId &&
                                    m_detachedConnection->getFromPortId() == fromPId &&
                                    m_detachedConnection->getToNodeId() == toId &&
                                    m_detachedConnection->getToPortId() == toPId) {
                                    m_scene.addConnection(m_detachedConnection);
                                    m_detachedConnection.reset();
                                    connected = true;
                                    break; // Dropped back on the original input: no graph change.
                                }
                                Commands::ChangeConnectionsCommand::Connections removed, added;
                                if (m_detachedConnection)
                                    removed.push_back(m_detachedConnection);
                                const auto destination=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(toId));
                                const bool multiple=destination && (destination->getKind()==Canvas::NodeKind::ImageOutput || destination->getKind()==Canvas::NodeKind::ImageEditor || destination->getKind()==Canvas::NodeKind::ImageInput || destination->getKind()==Canvas::NodeKind::DataReader);
                                bool alreadyConnected = false;
                                for (const auto &[cid, existing] : m_scene.getAllConnections())
                                    if (existing->getToNodeId() == toId && existing->getToPortId() == toPId) {
                                        if (existing->getFromNodeId() == fromId &&
                                            existing->getFromPortId() == fromPId)
                                            alreadyConnected = true;
                                        else if(!multiple)
                                            removed.push_back(existing);
                                    }
                                if (!alreadyConnected) {
                                    const auto connType =
                                        startPort->direction == Canvas::PortDirection::Output
                                            ? startPort->dataType
                                            : targetPort->dataType;
                                    added.push_back(std::make_shared<Canvas::ConnectionEntity>(
                                        m_scene.generateConnectionId(), fromId, fromPId, toId, toPId,
                                        connType));
                                }
                                if (!removed.empty() || !added.empty())
                                    m_commandHistory.executeCommand(
                                        std::make_unique<Commands::ChangeConnectionsCommand>(
                                            &m_scene, std::move(removed), std::move(added),
                                            "Connect / Rewire"));
                                auto connectedTarget =
                                    std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(toId));
                                if (connectedTarget &&
                                    connectedTarget->getKind() == Canvas::NodeKind::ImageEditor) {
                                    syncEditorConnections(connectedTarget);
                                }
                                m_detachedConnection.reset();
                                Services::AudioService::instance().playSound(
                                    Services::SoundEffect::WireConnect);
                                emit statusMessageChanged(QString("Connected %1 to %2")
                                                              .arg(QString::fromStdString(fromPId))
                                                              .arg(QString::fromStdString(toPId)));
                                connected = true;
                                break;
                            }
                        }
                    }
                }
            }
        }

        // Quick-add menu when releasing wire dragged from an output port over empty canvas
        if (!connected && !m_detachedConnection) {
            auto startEntity = m_scene.getEntity(m_connectingStartNodeId);
            auto startNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(startEntity);
            if (startNode) {
                const auto *startPort = startNode->findPort(m_connectingStartPortId);
                if (startPort && startPort->direction == Canvas::PortDirection::Output) {
                    float dx = worldPos.x - m_connectingStartWorldPos.x;
                    float dy = worldPos.y - m_connectingStartWorldPos.y;
                    float dragDist = std::sqrt(dx * dx + dy * dy);
                    if (dragDist >= 15.0f) {
                        Canvas::EntityId sId = m_connectingStartNodeId;
                        std::string sPortId = m_connectingStartPortId;
                        Canvas::PortDataType sType = startPort->dataType;
                        QPoint clickPos = event->pos();

                        // Keep wire pinned to the menu spawn point while menu is open
                        m_connectingCurrentWorldPos = worldPos;
                        update();

                        showConnectionQuickAddMenu(clickPos, worldPos, sId, sPortId, sType);
                        return;
                    }
                }
            }
        }

        m_isConnecting = false;
        setCursor(Qt::ArrowCursor);
    }

    finishConnectionGesture();

    if (m_isMarqueeSelecting) {
        m_isMarqueeSelecting = false;
        m_currentMarqueeWorldRect = Canvas::Rect{0, 0, 0, 0};

        if (!isPhysicalModifierDown(VK_SHIFT)) {
            setActiveTool(m_baseTool);
        }
    }
}

} // namespace UI
