#include <QScopeGuard>
#include <iostream>
#include "../serialization/SceneSerializer.h"
#include "CanvasWidgetSupport.h"
#include <QTemporaryDir>
#include "services/ImageDrop.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>

namespace UI {

void CanvasWidget::mouseReleaseEvent(QMouseEvent *event) {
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
                        this, "Select Image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images), "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tiff)");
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
                                auto target = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getToNodeId()));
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

    if (event->button()==Qt::LeftButton) finishNodeGeometryGesture();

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
            Commands::ChangeConnectionsCommand::Connections removed;
            for(auto cid:toRemove) if(auto connection=m_scene.getConnection(cid)) removed.push_back(connection);
            m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
                &m_scene,std::move(removed),Commands::ChangeConnectionsCommand::Connections{},"Cut Wires"));
            for (const auto &c : removed) {
                auto tNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getToNodeId()));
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

                                if(m_detachedConnection && m_detachedConnection->getFromNodeId()==fromId &&
                                   m_detachedConnection->getFromPortId()==fromPId && m_detachedConnection->getToNodeId()==toId &&
                                   m_detachedConnection->getToPortId()==toPId) {
                                    m_scene.addConnection(m_detachedConnection); m_detachedConnection.reset();
                                    connected = true;
                                    break; // Dropped back on the original input: no graph change.
                                }
                                Commands::ChangeConnectionsCommand::Connections removed,added;
                                if(m_detachedConnection) removed.push_back(m_detachedConnection);
                                bool alreadyConnected=false;
                                for(const auto& [cid,existing]:m_scene.getAllConnections())
                                    if(existing->getToNodeId()==toId && existing->getToPortId()==toPId) {
                                        if(existing->getFromNodeId()==fromId && existing->getFromPortId()==fromPId) alreadyConnected=true;
                                        else removed.push_back(existing);
                                    }
                                if(!alreadyConnected) {
                                    const auto connType=startPort->direction==Canvas::PortDirection::Output?startPort->dataType:targetPort->dataType;
                                    added.push_back(std::make_shared<Canvas::ConnectionEntity>(m_scene.generateConnectionId(),fromId,fromPId,toId,toPId,connType));
                                }
                                if(!removed.empty() || !added.empty()) m_commandHistory.executeCommand(
                                    std::make_unique<Commands::ChangeConnectionsCommand>(&m_scene,std::move(removed),std::move(added),"Connect / Rewire"));
                                auto connectedTarget = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(toId));
                                if (connectedTarget && connectedTarget->getKind() == Canvas::NodeKind::ImageEditor) {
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

void CanvasWidget::finishConnectionGesture() {
    if(m_detachedConnection) {
        m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(&m_scene,
            Commands::ChangeConnectionsCommand::Connections{m_detachedConnection},Commands::ChangeConnectionsCommand::Connections{},"Disconnect Wire"));
        m_detachedConnection.reset();
    }
    m_isConnecting=false;
}

void CanvasWidget::finishNodeGeometryGesture() {
    if(m_isResizingNode) {
        m_imageRenderer->getNodeUiRenderer().setInteractiveResize(0);
        if(auto entity=m_scene.getEntity(m_resizingNodeId)) {
            const auto after=entity->getBounds();
            if(after.width!=m_resizeInitialBounds.width || after.height!=m_resizeInitialBounds.height)
                m_commandHistory.executeCommand(std::make_unique<Commands::ResizeEntityCommand>(&m_scene,m_resizingNodeId,m_resizeInitialBounds,after));
        }
        m_isResizingNode=false; m_resizingNodeId=0;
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

}

bool CanvasWidget::verifyResizePerformance(QString* error) {
    const auto snapshot=Serialization::SceneSerializer::serializeToByteArray(m_scene,m_camera);
    const auto restore=qScopeGuard([&] {
        m_imageRenderer->getNodeUiRenderer().setInteractiveResize(0);
        Serialization::SceneSerializer::deserializeFromByteArray(snapshot,m_scene,m_camera);
    });
    m_scene.clear();m_camera.setPosition(width()*0.5f,height()*0.5f);m_camera.setZoom(1);
    auto node=Canvas::NodeFactory::createImageEditorNode(m_scene.generateId(),20,100);
    m_scene.addEntity(node);
    auto& renderer=m_imageRenderer->getNodeUiRenderer();
    for(bool interactive:{false,true}) {
        renderer.setInteractiveResize(interactive?node->getId():0,float(devicePixelRatioF()));
        onRenderTick(); // Warm shaders/caches before measuring presented frames.
        QElapsedTimer timer;timer.start();
        for(int frame=0;frame<60;++frame) {
            m_scene.updateEntityBounds(node->getId(),{20,100,1040.f+frame*2,700.f+frame});
            onRenderTick();
        }
        const double milliseconds=timer.nsecsElapsed()/60000000.0;
        std::cout<<"D3D11 resize "<<(interactive?"interactive":"4x baseline")<<": "<<milliseconds<<" ms/frame, "<<1000.0/milliseconds<<" presented FPS\n";
    }
    renderer.setInteractiveResize(0);onRenderTick();
    if(renderer.rasterScale(node->getId())!=4.0f) {
        if(error)*error="Resize benchmark did not restore full quality";
        return false;
    }
    return true;
}

bool CanvasWidget::verifyUndoRedoInteractions(QString* error) {
    const auto snapshot=Serialization::SceneSerializer::serializeToByteArray(m_scene,m_camera);
    const auto oldTool=m_baseTool;
    const auto restore=qScopeGuard([&] {
        finishNodeGeometryGesture();finishConnectionGesture();m_commandHistory.clear();
        Serialization::SceneSerializer::deserializeFromByteArray(snapshot,m_scene,m_camera);
        setActiveTool(oldTool);
    });
    auto fail=[&](const char* message){if(error)*error=QString::fromUtf8(message);return false;};
    m_scene.clear();m_commandHistory.clear();m_camera.setPosition(width()*0.5f,height()*0.5f);m_camera.setZoom(1);
    setActiveTool(CanvasTool::Edit);
    auto makeNode=[&](float x,float y) {
        auto node=std::make_shared<Canvas::NodeEntity>(m_scene.generateId(),Canvas::NodeKind::Custom,"Undo fixture",Canvas::Rect{x,y,320,160});
        node->addInputPort("in_data","Input",Canvas::PortDataType::Image);node->addOutputPort("out_data","Output",Canvas::PortDataType::Image);
        m_scene.addEntity(node);return node;
    };
    auto a=makeNode(120,200),b=makeNode(600,400),c=makeNode(600,200);
    auto send=[&](QEvent::Type type,Canvas::Point2D point) {
        QPointF local(point.x,point.y);
        QMouseEvent event(type,local,mapToGlobal(local.toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                          type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        if(type==QEvent::MouseButtonPress)mousePressEvent(&event);
        else if(type==QEvent::MouseMove)mouseMoveEvent(&event);
        else mouseReleaseEvent(&event);
    };
    auto drag=[&](Canvas::Point2D from,Canvas::Point2D to){send(QEvent::MouseButtonPress,from);send(QEvent::MouseMove,to);send(QEvent::MouseButtonRelease,to);};
    auto click=[&](Canvas::Point2D point){send(QEvent::MouseButtonPress,point);send(QEvent::MouseButtonRelease,point);};
    auto headerPoint=[](const std::shared_ptr<Canvas::NodeEntity>& node,int id) {
        const auto c=Canvas::NodeHeaderLayout(node->getBounds().width).button(id).center();
        return Canvas::Point2D{node->getBounds().x+float(c.x()),node->getBounds().y+float(c.y())};
    };
    drag(a->getPortWorldPosition("out_data"),b->getPortWorldPosition("in_data"));
    if(m_scene.getAllConnections().size()!=1 || !m_commandHistory.canUndo())return fail("Mouse connection was not recorded");
    const auto original=m_scene.getAllConnections().begin()->second;
    m_commandHistory.undo();if(!m_scene.getAllConnections().empty() || m_commandHistory.canUndo())return fail("Mouse connection undo is not one step");
    m_commandHistory.redo();m_commandHistory.clear();
    drag(b->getPortWorldPosition("in_data"),c->getPortWorldPosition("in_data"));
    if(m_scene.getAllConnections().size()!=1 || m_scene.getAllConnections().begin()->second->getToNodeId()!=c->getId())return fail("Mouse rewire failed");
    m_commandHistory.undo();if(m_scene.getConnection(original->getId())!=original || m_commandHistory.canUndo())return fail("Mouse rewire undo did not restore original in one step");
    m_commandHistory.redo();m_commandHistory.undo();m_commandHistory.clear();
    drag(b->getPortWorldPosition("in_data"),{950,650});
    if(!m_scene.getAllConnections().empty())return fail("Mouse detach failed");
    m_commandHistory.undo();if(!m_scene.getConnection(original->getId()) || m_commandHistory.canUndo())return fail("Mouse detach undo failed");m_commandHistory.clear();
    click(headerPoint(b,0));
    if(m_scene.getEntity(b->getId()))return fail("Header close failed");
    m_commandHistory.undo();if(m_scene.getEntity(b->getId())!=b || !m_scene.getConnection(original->getId()) || m_commandHistory.canUndo())return fail("Header close undo lost node or wire");
    m_commandHistory.redo();if(m_scene.getEntity(b->getId()))return fail("Header close redo failed");m_commandHistory.undo();m_commandHistory.clear();
    click(headerPoint(a,2));
    if(!m_scene.getAllConnections().empty())return fail("Header disconnect failed");
    m_commandHistory.undo();if(!m_scene.getConnection(original->getId()) || m_commandHistory.canUndo())return fail("Header disconnect undo failed");m_commandHistory.clear();
    const auto before=a->getBounds();
    drag({before.x+145,before.y+25},{before.x+185,before.y+55});
    const auto moved=a->getBounds();if(moved.x==before.x && moved.y==before.y)return fail("Mouse node movement failed");
    m_commandHistory.undo();if(a->getBounds().x!=before.x || a->getBounds().y!=before.y || m_commandHistory.canUndo())return fail("Mouse move undo failed");
    m_commandHistory.redo();if(a->getBounds().x!=moved.x || a->getBounds().y!=moved.y)return fail("Mouse move redo failed");m_commandHistory.undo();m_commandHistory.clear();
    drag({before.right()-4,before.bottom()-4},{before.right()+46,before.bottom()+36});
    if(a->getBounds().width==before.width)return fail("Mouse resize failed");
    if(m_imageRenderer->getNodeUiRenderer().rasterScale(a->getId())!=4.0f)return fail("Mouse resize retained reduced raster quality");
    m_commandHistory.undo();if(a->getBounds().width!=before.width || a->getBounds().height!=before.height || m_commandHistory.canUndo())return fail("Mouse resize undo failed");m_commandHistory.clear();
    click(headerPoint(a,10));
    if(!a->isCollapsed())return fail("Header collapse failed");
    m_commandHistory.undo();if(a->isCollapsed() || a->getBounds().height!=before.height)return fail("Header collapse undo failed");m_commandHistory.clear();
    send(QEvent::MouseButtonPress,{before.x+145,before.y+25});send(QEvent::MouseMove,{before.x+195,before.y+65});
    QFocusEvent focus(QEvent::FocusOut,Qt::OtherFocusReason);focusOutEvent(&focus);
    if(!m_commandHistory.canUndo())return fail("Interrupted mouse drag was not recorded");
    m_commandHistory.undo();if(a->getBounds().x!=before.x || a->getBounds().y!=before.y)return fail("Interrupted drag undo failed");
    m_commandHistory.clear();
    click(headerPoint(a,12));
    if(!a->isHeaderHidden() || a->getHeaderHeight()!=Canvas::NodeHeaderLayout::hiddenHeight || a->getBounds().height!=before.height) return fail("Hide Panel button changed node size or failed");
    m_commandHistory.undo();if(a->isHeaderHidden())return fail("Hide Panel undo failed");
    m_commandHistory.redo();
    m_commandHistory.clear();
    const auto hiddenBounds=a->getBounds();
    drag({hiddenBounds.x+145,hiddenBounds.y+10},{hiddenBounds.x+190,hiddenBounds.y+40});
    if(!a->isHeaderHidden() || a->getBounds().x==hiddenBounds.x || !m_commandHistory.canUndo())return fail("Hidden header drag strip failed");
    m_commandHistory.undo();
    if(a->getBounds().x!=hiddenBounds.x || a->getBounds().y!=hiddenBounds.y)return fail("Hidden header drag undo failed");
    m_commandHistory.clear();
    const auto eye=Canvas::NodeHeaderLayout::restoreButton().center();
    click({a->getBounds().x+float(eye.x()),a->getBounds().y+float(eye.y())});
    if(a->isHeaderHidden())return fail("Show Panel hover button failed");
    m_commandHistory.clear();m_scene.clearSelection();m_scene.select(a->getId());m_scene.select(b->getId(),false);
    QKeyEvent hide(QEvent::KeyPress,Qt::Key_H,Qt::NoModifier);keyPressEvent(&hide);
    if(!a->isHeaderHidden() || !b->isHeaderHidden())return fail("H did not hide selected panels");
    m_commandHistory.undo();if(a->isHeaderHidden() || b->isHeaderHidden() || m_commandHistory.canUndo())return fail("H undo was not a single group step");
    m_commandHistory.redo();keyPressEvent(&hide);
    if(a->isHeaderHidden() || b->isHeaderHidden())return fail("H did not show hidden panels");
    a->setHeaderHidden(true);
    const auto stored=Serialization::SceneSerializer::serializeToByteArray(m_scene,m_camera);
    Canvas::CanvasScene restoredScene;Canvas::CanvasCamera restoredCamera;
    Serialization::SceneSerializer::deserializeFromByteArray(stored,restoredScene,restoredCamera);
    const auto restored=std::dynamic_pointer_cast<Canvas::NodeEntity>(restoredScene.getEntity(a->getId()));
    if(!restored || !restored->isHeaderHidden() || restored->getHeaderHeight()!=Canvas::NodeHeaderLayout::hiddenHeight || restored->getPortWorldPosition("out_data").y!=a->getPortWorldPosition("out_data").y)return fail("Hidden panel state or sockets were lost on restore");
    QTemporaryDir importFixtures;QImage tiny(8,8,QImage::Format_RGBA8888);tiny.fill(Qt::cyan);
    const auto first=importFixtures.filePath("first.png"),second=importFixtures.filePath("second.png");
    if(!tiny.save(first) || !tiny.save(second))return fail("Cannot prepare image import fixtures");
    m_scene.clear();m_commandHistory.clear();importImageFiles({first,second},{0,0});
    if(m_scene.getTotalEntityCount()!=2)return fail("Group image import duplicated nodes");
    for(const auto& [id,entity]:m_scene.getAllEntities()) {
        const auto viewer=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if(!viewer || viewer->getKind()!=Canvas::NodeKind::ImageViewer || !viewer->isHeaderHidden())return fail("Group image import did not hide viewer panels");
    }
    m_commandHistory.undo();if(m_scene.getTotalEntityCount()!=0)return fail("Group image import cannot be undone in one step");
    m_commandHistory.redo();if(m_scene.getTotalEntityCount()!=2)return fail("Group image import redo lost nodes");
    m_scene.clear();m_commandHistory.clear();importImageFiles({first},{0,0});
    const auto single=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getAllEntities().begin()->second);
    if(!single || single->isHeaderHidden())return fail("Single image import unexpectedly hid the panel");
    QByteArray pngBytes;QBuffer pngBuffer(&pngBytes);pngBuffer.open(QIODevice::WriteOnly);tiny.save(&pngBuffer,"PNG");
    const QString dataUrl="data:image/png;base64,"+QString::fromLatin1(pngBytes.toBase64());
    QMimeData htmlDrop;htmlDrop.setUrls({QUrl("https://example.invalid/page")});
    htmlDrop.setHtml("<a href='https://example.invalid/page'><img src='"+dataUrl+"'></a>");
    const auto extracted=Services::ImageDrop::extract(htmlDrop);
    if(extracted.urls.size()!=1 || extracted.urls.front().scheme()!="data")return fail("Browser drop picked the linked webpage instead of the image");
    m_scene.clear();m_commandHistory.clear();
    QDropEvent browserDrop(QPointF(width()/2,height()/2),Qt::CopyAction,&htmlDrop,Qt::LeftButton,Qt::NoModifier);dropEvent(&browserDrop);
    if(!browserDrop.isAccepted() || m_scene.getTotalEntityCount()!=1)return fail("Browser data-image drop did not create a viewer");
    const auto webViewer=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getAllEntities().begin()->second);
    if(!webViewer || QImage(QString::fromStdString(webViewer->getImagePathA())).size()!=tiny.size())return fail("Browser image drop lost pixels");
    const auto importedWebPath=QString::fromStdString(webViewer->getImagePathA());
    m_commandHistory.undo();if(m_scene.getTotalEntityCount()!=0)return fail("Browser drop cannot be undone");
    QFile::remove(importedWebPath);
    QMimeData pixelsDrop;pixelsDrop.setImageData(tiny);
    QStringList pixelPaths;
    Services::ImageDrop::materialize(pixelsDrop,this,[&](QStringList paths){pixelPaths=paths;},[](QString){},importFixtures.path());
    if(pixelPaths.size()!=1 || QImage(pixelPaths.front()).size()!=tiny.size())return fail("Electron bitmap drop failed");
    QMimeData virtualFile;virtualFile.setData("application/x-qt-windows-mime;value=\"FileContents\";index=0",pngBytes);
    if(Services::ImageDrop::extract(virtualFile).bytes!=pngBytes)return fail("Browser virtual image file was ignored");
    const auto unsupportedPath=importFixtures.filePath("unsupported.txt");
    QFile unsupportedFile(unsupportedPath);unsupportedFile.open(QIODevice::WriteOnly);unsupportedFile.write("not an image");unsupportedFile.close();
    QMimeData unsupportedDrop;unsupportedDrop.setUrls({QUrl::fromLocalFile(unsupportedPath)});
    bool unsupportedImported=false;
    Services::ImageDrop::materialize(unsupportedDrop,this,[&](QStringList){unsupportedImported=true;},[](QString){},importFixtures.path());
    if(unsupportedImported)return fail("Unsupported file entered the image drop import loop");
    QTcpServer server;if(!server.listen(QHostAddress::LocalHost,0))return fail("Cannot start image drop HTTP fixture");
    QObject::connect(&server,&QTcpServer::newConnection,&server,[&] {
        auto* socket=server.nextPendingConnection();
        QObject::connect(socket,&QTcpSocket::readyRead,socket,[socket,pngBytes] {
            socket->readAll();socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: "+QByteArray::number(pngBytes.size())+"\r\nConnection: close\r\n\r\n"+pngBytes);socket->disconnectFromHost();
        });
        QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
    });
    QMimeData remoteDrop;remoteDrop.setUrls({QUrl("http://127.0.0.1:"+QString::number(server.serverPort())+"/image-without-extension")});
    QEventLoop downloads;QStringList downloaded;QString downloadError;QObject downloadOwner;
    Services::ImageDrop::materialize(remoteDrop,&downloadOwner,[&](QStringList paths){downloaded=paths;downloads.quit();},[&](QString reason){downloadError=reason;downloads.quit();},importFixtures.path());
    QTimer deadline;deadline.setSingleShot(true);QObject::connect(&deadline,&QTimer::timeout,&downloads,&QEventLoop::quit);deadline.start(3000);downloads.exec();
    if(!downloadError.isEmpty() || downloaded.size()!=1 || QImage(downloaded.front()).size()!=tiny.size())return fail("Asynchronous HTTP image drop failed");
    return true;
}

void CanvasWidget::focusOutEvent(QFocusEvent *event) {
    finishNodeGeometryGesture();
    finishConnectionGesture();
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
    if(auto previous=m_scene.getEntity(property("appearanceHoverNode").toULongLong()))previous->setHovered(false);
    setProperty("appearanceHoverNode",QVariant::fromValue(qulonglong(0)));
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
