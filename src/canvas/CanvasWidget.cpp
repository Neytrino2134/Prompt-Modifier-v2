#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "CanvasWidget.h"
#include "NodeFactory.h"
#include "../commands/EntityCommands.h"
#include "../commands/ConnectionCommands.h"
#include "../debug/BenchmarkGenerator.h"
#include "../app/NodeInspectorDialog.h"
#include "../app/ImageViewerModal.h"
#include "../app/ImageEditorModal.h"
#include "../services/AudioService.h"
#include "../serialization/SceneSerializer.h"

#include <QMenu>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QClipboard>
#include <QApplication>
#include <QFileDialog>
#include <QInputDialog>
#include <cmath>
#include <iostream>

namespace UI {

CanvasWidget::CanvasWidget(QWidget* parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_PaintOnScreen, true);
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    setMouseTracking(true);

    m_d3dDevice = std::make_unique<Rendering::D3D11Device>();
    m_shaderManager = std::make_unique<Rendering::ShaderManager>();
    m_textureManager = std::make_unique<Rendering::TextureManager>();
    m_imageRenderer = std::make_unique<Rendering::ImageRenderer>();

    m_fpsTimer.start();
    m_frameTimer.start();

    // 60-120 FPS high performance render loop
    connect(&m_renderTimer, &QTimer::timeout, this, &CanvasWidget::onRenderTick);
    m_renderTimer.start(8); // ~120 Hz timer tick
}

CanvasWidget::~CanvasWidget() {
    m_renderTimer.stop();
    m_imageRenderer->cleanup();
    m_textureManager->cleanup();
    m_shaderManager->cleanup();
    m_d3dDevice->cleanup();
}

void CanvasWidget::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!m_d3dInitialized) {
        initDirect3D();
    }
}

void CanvasWidget::initDirect3D() {
    HWND hwnd = reinterpret_cast<HWND>(winId());
    uint32_t w = static_cast<uint32_t>(std::max(1, width()));
    uint32_t h = static_cast<uint32_t>(std::max(1, height()));

    if (!m_d3dDevice->initialize(hwnd, w, h)) {
        std::cerr << "Failed to initialize Direct3D 11 device!" << std::endl;
        return;
    }

    if (!m_shaderManager->initialize(m_d3dDevice->getDevice())) {
        std::cerr << "Failed to initialize Direct3D 11 shaders!" << std::endl;
        return;
    }

    if (!m_textureManager->initialize(m_d3dDevice->getDevice(), m_d3dDevice->getContext())) {
        std::cerr << "Failed to initialize Direct3D 11 texture manager!" << std::endl;
        return;
    }

    if (!m_imageRenderer->initialize(m_d3dDevice.get(), m_shaderManager.get(), m_textureManager.get())) {
        std::cerr << "Failed to initialize Direct3D 11 image renderer!" << std::endl;
        return;
    }

    m_d3dInitialized = true;
}

void CanvasWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_d3dInitialized && m_d3dDevice) {
        uint32_t w = static_cast<uint32_t>(std::max(1, width()));
        uint32_t h = static_cast<uint32_t>(std::max(1, height()));
        m_d3dDevice->resize(w, h);
    }
}

void CanvasWidget::onRenderTick() {
    // 1. Process asynchronous image loads and upload ready textures to GPU
    m_imageLoader.processReadyImages(m_textureManager.get(), &m_scene);

    // 2. Compute FPS
    calculateFps();

    // 3. Render Direct3D frame
    if (m_d3dInitialized && m_d3dDevice && isVisible()) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());

        m_d3dDevice->beginFrame(0.12f, 0.12f, 0.14f, 1.0f);

        const Canvas::Rect* marqueePtr = m_isMarqueeSelecting ? &m_currentMarqueeWorldRect : nullptr;
        const Canvas::Point2D* wireStartPtr = m_isConnecting ? &m_connectingStartWorldPos : nullptr;
        const Canvas::Point2D* wireEndPtr = m_isConnecting ? &m_connectingCurrentWorldPos : nullptr;
        const DirectX::XMFLOAT4* wireColPtr = m_isConnecting ? &m_connectingColor : nullptr;

        m_imageRenderer->updateFps(m_currentFps, m_currentFrameTimeMs);
        m_imageRenderer->render(
            m_scene,
            m_camera,
            w,
            h,
            marqueePtr,
            wireStartPtr,
            wireEndPtr,
            wireColPtr
        );

        m_d3dDevice->endFrame(true);
    }
}

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static bool isPhysicalModifierDown(int vKey) {
    return (GetAsyncKeyState(vKey) & 0x8000) != 0;
}
#else
static bool isPhysicalModifierDown(int vKey) {
    Q_UNUSED(vKey);
    return false;
}
#endif

static bool ccw(const Canvas::Point2D& A, const Canvas::Point2D& B, const Canvas::Point2D& C) {
    return (C.y - A.y) * (B.x - A.x) > (B.y - A.y) * (C.x - A.x);
}

static bool lineSegmentsIntersect(const Canvas::Point2D& A, const Canvas::Point2D& B, const Canvas::Point2D& C, const Canvas::Point2D& D) {
    return (ccw(A, C, D) != ccw(B, C, D)) && (ccw(A, B, C) != ccw(A, B, D));
}

void CanvasWidget::setActiveTool(CanvasTool tool) {
    if (m_currentTool == tool) return;
    m_currentTool = tool;

    if (tool == CanvasTool::Cutter) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Selection) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Reroute) {
        setCursor(Qt::PointingHandCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    emit toolChanged(tool);
}

void CanvasWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    // Direct3D 11 renders directly to the native HWND swap chain in onRenderTick()
}

void CanvasWidget::calculateFps() {
    m_frameCount++;
    qint64 elapsedMs = m_fpsTimer.elapsed();
    if (elapsedMs >= 500) {
        m_currentFps = static_cast<float>(m_frameCount) * 1000.0f / static_cast<float>(elapsedMs);
        m_currentFrameTimeMs = 1000.0f / (m_currentFps > 0.1f ? m_currentFps : 1.0f);
        m_frameCount = 0;
        m_fpsTimer.restart();
    }
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    m_lastMousePos = event->pos();
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

    // 1. Right Click -> Context Menu (Add Node Palette)
    if (event->button() == Qt::RightButton) {
        showContextMenu(event->pos(), worldPos);
        return;
    }

    // 2. Space / Alt or Middle Mouse Button -> Pan
    if (event->button() == Qt::MiddleButton || m_isSpacePanning || (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier))) {
        m_isPanning = true;
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    // 3. Left Mouse Button -> Tool Actions
    if (event->button() == Qt::LeftButton) {
        // Cutter Tool: Start laser slice
        if (m_currentTool == CanvasTool::Cutter) {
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

        // Edit Tool: Check port connection wire dragging
        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 30.0f, worldPos.y - 30.0f, 60.0f, 60.0f});
        for (const auto& ent : nearby) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (node) {
                const auto* hitPort = node->hitTestPort(worldPos.x, worldPos.y, 18.0f);
                if (hitPort) {
                    m_isConnecting = true;
                    m_connectingStartNodeId = node->getId();
                    m_connectingStartPortId = hitPort->id;
                    m_connectingStartWorldPos = node->getPortWorldPosition(hitPort->id);
                    m_connectingCurrentWorldPos = worldPos;
                    m_connectingColor = hitPort->getColor();
                    return;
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

            // In-node UI Interactive Sub-zone clicks
            auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (hitNode && !isCtrl && !isShift) {
                float localX = worldPos.x - hitNode->getBounds().x;
                float localY = worldPos.y - hitNode->getBounds().y;
                float nw = hitNode->getBounds().width;
                float nh = hitNode->getBounds().height;
                float hdrH = 28.0f;

                // 1. Header Controls Click Detection (localY <= hdrH)
                if (localY >= 2.0f && localY <= hdrH) {
                    // Left side: Collapse Chevron (x: 6..20)
                    if (localX >= 6.0f && localX <= 20.0f) {
                        hitNode->setCollapsed(!hitNode->isCollapsed());
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged(hitNode->isCollapsed() ? "Node collapsed" : "Node expanded");
                        return;
                    }
                    // Left side: Pin Button (x: 22..36)
                    if (localX >= 22.0f && localX <= 36.0f) {
                        hitNode->setPinned(!hitNode->isPinned());
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged(hitNode->isPinned() ? "Node pinned to top" : "Node unpinned");
                        return;
                    }

                    // Right side: 10 Action Buttons
                    for (int i = 0; i < 10; ++i) {
                        float btnCx = nw - 14.0f - (i * 18.0f);
                        if (std::abs(localX - btnCx) <= 8.0f) {
                            switch (i) {
                                case 0: { // Close ✕
                                    Canvas::EntityId nid = hitNode->getId();
                                    m_scene.removeEntity(nid);
                                    emit statusMessageChanged("Node closed");
                                    return;
                                }
                                case 1: { // Detach / Mini-App ↗
                                    openNodeInspector(hitNode);
                                    return;
                                }
                                case 2: { // Cut Connections ✂
                                    m_scene.removeConnectionsForNode(hitNode->getId());
                                    emit statusMessageChanged(QString("Severed connections for %1").arg(QString::fromStdString(hitNode->getTitle())));
                                    return;
                                }
                                case 3: { // Duplicate Node 🔲
                                    Canvas::EntityId newId = m_scene.generateId();
                                    auto cloned = Canvas::NodeFactory::createNode(hitNode->getKind(), newId, hitNode->getBounds().x + 30.0f, hitNode->getBounds().y + 30.0f, hitNode->getTitle());
                                    if (cloned) {
                                        m_scene.clearSelection();
                                        cloned->setSelected(true);
                                        std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { cloned };
                                        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
                                        emit statusMessageChanged("Duplicated node");
                                    }
                                    return;
                                }
                                case 4: { // Duplicate with Content ➕
                                    Canvas::EntityId newId = m_scene.generateId();
                                    auto cloned = Canvas::NodeFactory::createNode(hitNode->getKind(), newId, hitNode->getBounds().x + 30.0f, hitNode->getBounds().y + 30.0f, hitNode->getTitle());
                                    if (cloned) {
                                        cloned->setContentText(hitNode->getContentText());
                                        cloned->setImagePathA(hitNode->getImagePathA());
                                        cloned->setImagePathB(hitNode->getImagePathB());
                                        cloned->setOutputImagePath(hitNode->getOutputImagePath());
                                        m_scene.clearSelection();
                                        cloned->setSelected(true);
                                        std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { cloned };
                                        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
                                        emit statusMessageChanged("Duplicated node with content");
                                    }
                                    return;
                                }
                                case 5: { // Copy 📄
                                    QString textToCopy = QString::fromStdString(hitNode->getContentText());
                                    if (textToCopy.isEmpty()) textToCopy = QString::fromStdString(hitNode->getTitle());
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
                                        this,
                                        "Rename Node",
                                        "Enter new title for node:",
                                        QLineEdit::Normal,
                                        QString::fromStdString(hitNode->getTitle()),
                                        &ok
                                    );
                                    if (ok && !newTitle.isEmpty()) {
                                        hitNode->setTitle(newTitle.toStdString());
                                        hitNode->markDirty();
                                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                        emit statusMessageChanged("Renamed node to: " + newTitle);
                                    }
                                    return;
                                }
                                case 9: { // Help ?
                                    emit statusMessageChanged(QString("Node: %1 (%2)").arg(
                                        QString::fromStdString(hitNode->getTitle()),
                                        QString::fromStdString(Canvas::NodeEntity::getNodeKindName(hitNode->getKind()))
                                    ));
                                    return;
                                }
                            }
                        }
                    }
                }

                float contentY = 2 + hdrH + 6.0f;
                float contentW = nw - 20.0f;
                float contentH = nh - hdrH - 16.0f;

                if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
                    float slotW = (contentW - 32.0f) * 0.5f;
                    float slotH = 90.0f;
                    QRectF slotARect(20, contentY + 12, slotW, slotH);
                    QRectF slotBRect(20 + slotW + 12, contentY + 12, slotW, slotH);
                    float promptY = contentY + slotH + 20.0f;
                    float badgeY = promptY + 52.0f;
                    float btnY = badgeY + 26.0f;
                    QRectF editBtn(20, btnY, contentW - 16, 36);

                    if (slotARect.contains(localX, localY)) {
                        QString selFile = QFileDialog::getOpenFileName(this, "Select Image for Slot A (Source)", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                        if (!selFile.isEmpty()) {
                            hitNode->setImagePathA(selFile.toStdString());
                            hitNode->markDirty();
                            emit statusMessageChanged("Loaded source image into Slot A");
                            return;
                        }
                    } else if (slotBRect.contains(localX, localY)) {
                        QString selFile = QFileDialog::getOpenFileName(this, "Select Image for Slot B (Blend/Style)", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                        if (!selFile.isEmpty()) {
                            hitNode->setImagePathB(selFile.toStdString());
                            hitNode->markDirty();
                            emit statusMessageChanged("Loaded style image into Slot B");
                            return;
                        }
                    } else if (editBtn.contains(localX, localY)) {
                        openImageEditorForNode(hitNode);
                        return;
                    }
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageInput) {
                    QRectF dropZone(12, contentY, contentW, contentH);
                    if (dropZone.contains(localX, localY)) {
                        QString selFile = QFileDialog::getOpenFileName(this, "Select Input Image", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                        if (!selFile.isEmpty()) {
                            hitNode->setImagePathA(selFile.toStdString());
                            hitNode->markDirty();
                            emit statusMessageChanged("Loaded input image");
                            return;
                        }
                    }
                }
            }

            // Prepare for dragging
            m_isDraggingEntities = true;
            m_dragStartWorldPos = worldPos;
            m_draggingInitialPositions.clear();

            auto selected = m_scene.getSelectedEntities();
            for (const auto& ent : selected) {
                m_draggingInitialPositions.push_back({
                    ent->getId(),
                    Canvas::Point2D{ent->getBounds().x, ent->getBounds().y}
                });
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

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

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

    if (m_isConnecting) {
        m_connectingCurrentWorldPos = worldPos;
        return;
    }

    if (m_isDraggingEntities) {
        float dx = worldPos.x - m_dragStartWorldPos.x;
        float dy = worldPos.y - m_dragStartWorldPos.y;

        for (const auto& item : m_draggingInitialPositions) {
            auto entity = m_scene.getEntity(item.id);
            if (entity) {
                Canvas::Rect b = entity->getBounds();
                b.x = item.initialPos.x + dx;
                b.y = item.initialPos.y + dy;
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

        m_currentMarqueeWorldRect = Canvas::Rect{
            std::min(startX, currX),
            std::min(startY, currY),
            std::abs(currX - startX),
            std::abs(currY - startY)
        };

        bool isAdditive = (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
        m_scene.selectInRect(m_currentMarqueeWorldRect, isAdditive);
        return;
    }

    m_lastMousePos = event->pos();
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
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
        Canvas::Point2D endWorld = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);
        Canvas::Point2D startWorld = m_cutStartWorldPos;

        // Check intersections with all connections
        std::vector<Canvas::ConnectionId> toRemove;
        for (const auto& [cid, conn] : m_scene.getAllConnections()) {
            auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getFromNodeId()));
            auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getToNodeId()));
            if (!fromNode || !toNode) continue;

            Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
            Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());
            float dist = std::abs(p3.x - p0.x) * 0.5f;
            Canvas::Point2D p1{p0.x + dist, p0.y};
            Canvas::Point2D p2{p3.x - dist, p3.y};

            bool hit = false;
            Canvas::Point2D prevPt = p0;
            for (int i = 1; i <= 8; ++i) {
                float t = static_cast<float>(i) / 8.0f;
                float omt = 1.0f - t;
                Canvas::Point2D pt{
                    omt*omt*omt * p0.x + 3*omt*omt*t * p1.x + 3*omt*t*t * p2.x + t*t*t * p3.x,
                    omt*omt*omt * p0.y + 3*omt*omt*t * p1.y + 3*omt*t*t * p2.y + t*t*t * p3.y
                };
                if (lineSegmentsIntersect(startWorld, endWorld, prevPt, pt)) {
                    hit = true;
                    break;
                }
                prevPt = pt;
            }

            if (hit) {
                toRemove.push_back(cid);
            }
        }

        if (!toRemove.empty()) {
            for (auto cid : toRemove) {
                auto conn = m_scene.getConnection(cid);
                if (conn) {
                    m_commandHistory.executeCommand(std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, conn));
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
        Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 30.0f, worldPos.y - 30.0f, 60.0f, 60.0f});
        for (const auto& targetEntity : nearby) {
            if (targetEntity && targetEntity->getId() != m_connectingStartNodeId) {
                auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(targetEntity);
                if (targetNode) {
                    const auto* targetPort = targetNode->hitTestPort(worldPos.x, worldPos.y, 22.0f);
                    if (targetPort) {
                        auto startEntity = m_scene.getEntity(m_connectingStartNodeId);
                        auto startNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(startEntity);
                        if (startNode) {
                            const auto* startPort = startNode->findPort(m_connectingStartPortId);
                            if (startPort && m_scene.canConnect(startNode->getId(), startPort->id, targetNode->getId(), targetPort->id)) {
                                // Ensure from is output and to is input
                                Canvas::EntityId fromId = (startPort->direction == Canvas::PortDirection::Output) ? startNode->getId() : targetNode->getId();
                                std::string fromPId = (startPort->direction == Canvas::PortDirection::Output) ? startPort->id : targetPort->id;
                                Canvas::EntityId toId = (startPort->direction == Canvas::PortDirection::Output) ? targetNode->getId() : startNode->getId();
                                std::string toPId = (startPort->direction == Canvas::PortDirection::Output) ? targetPort->id : startPort->id;

                                auto conn = m_scene.addConnection(fromId, fromPId, toId, toPId, startPort->dataType);
                                m_commandHistory.executeCommand(std::make_unique<Commands::AddConnectionCommand>(&m_scene, conn));
                                Services::AudioService::instance().playSound(Services::SoundEffect::WireConnect);
                                emit statusMessageChanged(QString("Connected %1 to %2").arg(QString::fromStdString(fromPId)).arg(QString::fromStdString(toPId)));
                                break;
                            }
                        }
                    }
                }
            }
        }

        m_isConnecting = false;
    }

    if (m_isDraggingEntities) {
        m_isDraggingEntities = false;

        // Record a single MoveEntitiesCommand for undo/redo
        std::vector<Commands::EntityMoveDelta> moves;
        for (const auto& item : m_draggingInitialPositions) {
            auto entity = m_scene.getEntity(item.id);
            if (entity) {
                Canvas::Point2D endPos{entity->getBounds().x, entity->getBounds().y};
                if (std::abs(endPos.x - item.initialPos.x) > 0.1f || std::abs(endPos.y - item.initialPos.y) > 0.1f) {
                    moves.push_back({item.id, item.initialPos, endPos});
                }
            }
        }

        if (!moves.empty()) {
            m_commandHistory.executeCommand(std::make_unique<Commands::MoveEntitiesCommand>(&m_scene, std::move(moves)));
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

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (node) {
                if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    openImageEditorForNode(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                    std::string outImg = !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
                    if (!outImg.empty() && QFile::exists(QString::fromStdString(outImg))) {
                        openImageViewerForNode(node);
                        return;
                    }
                } else if (node->getKind() == Canvas::NodeKind::ImageInput || node->getKind() == Canvas::NodeKind::MediaViewer) {
                    if (!node->getImagePathA().empty() && QFile::exists(QString::fromStdString(node->getImagePathA()))) {
                        openImageViewerForNode(node);
                        return;
                    }
                }
                openNodeInspector(node);
                return;
            }

            auto img = std::dynamic_pointer_cast<Canvas::ImageEntity>(hitEntity);
            if (img && !img->getFilePath().empty()) {
                ImageViewerModal dlg(QString::fromStdString(img->getFilePath()), this);
                dlg.exec();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void CanvasWidget::openImageEditorForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    QString imgPath = QString::fromStdString(node->getImagePathA());
    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        imgPath = QFileDialog::getOpenFileName(this, "Select Base Image for Inpainting", "", "Image Files (*.png *.jpg *.jpeg *.webp)");
        if (imgPath.isEmpty()) return;
        node->setImagePathA(imgPath.toStdString());
        node->markDirty();
    }

    ImageEditorModal dlg(imgPath, this);
    if (dlg.exec() == QDialog::Accepted) {
        emit statusMessageChanged(QString("Inpainting mask applied to: %1").arg(QString::fromStdString(node->getTitle())));
    }
}

void CanvasWidget::openImageViewerForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    std::string path = !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
    if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
        ImageViewerModal dlg(QString::fromStdString(path), this);
        dlg.exec();
    }
}

void CanvasWidget::openNodeInspector(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;

    NodeInspectorDialog dlg(node, this);
    if (dlg.exec() == QDialog::Accepted) {
        emit statusMessageChanged(QString("Updated node: %1").arg(QString::fromStdString(node->getTitle())));
    }
}

void CanvasWidget::spawnNode(Canvas::NodeKind kind, const Canvas::Point2D& worldPos) {
    Canvas::EntityId id = m_scene.generateId();
    auto node = Canvas::NodeFactory::createNode(kind, id, worldPos.x, worldPos.y);
    m_scene.clearSelection();
    node->setSelected(true);

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { node };
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
    Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
    emit statusMessageChanged(QString("Added %1 node").arg(QString::fromStdString(Canvas::NodeEntity::getNodeKindName(kind))));
}

void CanvasWidget::showContextMenu(const QPoint& screenPos, const Canvas::Point2D& worldPos) {
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; font-size: 13px; padding: 4px; }"
        "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
        "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
        "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }"
    );

    auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
    auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);

    if (hitNode) {
        if (!hitNode->isSelected()) {
            m_scene.clearSelection();
            hitNode->setSelected(true);
        }

        menu.addAction("✏️ Edit Properties (Double Click)", [this, hitNode]() {
            openNodeInspector(hitNode);
        });

        menu.addAction("📋 Duplicate Node", [this, hitNode, worldPos]() {
            spawnNode(hitNode->getKind(), Canvas::Point2D{worldPos.x + 40.0f, worldPos.y + 40.0f});
        });

        menu.addAction("🗑️ Delete Node (Del)", [this]() {
            deleteSelected();
        });

        menu.addSeparator();
    }

    menu.addAction("⚡ Quick Search Node... (Tab / Shift+A)", [this, screenPos, worldPos]() {
        emit quickSearchRequested(screenPos, worldPos);
    });

    QMenu* addNodeMenu = menu.addMenu("➕ Add Node Category");
    addNodeMenu->setStyleSheet(menu.styleSheet());

    addNodeMenu->addAction("⚡ AI Image Editor", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageEditor, worldPos); });
    addNodeMenu->addSeparator();

    // Input
    QMenu* inSub = addNodeMenu->addMenu("📥 Input Nodes");
    inSub->setStyleSheet(menu.styleSheet());
    inSub->addAction("📝 Text Input", [this, worldPos]() { spawnNode(Canvas::NodeKind::TextInput, worldPos); });
    inSub->addAction("🖼️ Image Input", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageInput, worldPos); });
    inSub->addAction("🎬 Media Viewer", [this, worldPos]() { spawnNode(Canvas::NodeKind::MediaViewer, worldPos); });
    inSub->addAction("📜 Prompt Sequence Editor", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptSequenceEditor, worldPos); });

    // Processing
    QMenu* procSub = addNodeMenu->addMenu("⚡ Processing & Analysis");
    procSub->setStyleSheet(menu.styleSheet());
    procSub->addAction("⚙️ Prompt Processor", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptProcessor, worldPos); });
    procSub->addAction("📽️ Video Prompt Processor", [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoPromptProcessor, worldPos); });
    procSub->addAction("🔍 Image Analyzer", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageAnalyzer, worldPos); });
    procSub->addAction("📊 Prompt Analyzer", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptAnalyzer, worldPos); });

    // Character
    QMenu* charSub = addNodeMenu->addMenu("👤 Character Studio");
    charSub->setStyleSheet(menu.styleSheet());
    charSub->addAction("👤 Character Card", [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterCard, worldPos); });
    charSub->addAction("🧙 Character Generator", [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterGenerator, worldPos); });
    charSub->addAction("🔎 Character Analyzer", [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterAnalyzer, worldPos); });
    charSub->addAction("🧍 Pose Creator (OpenPose)", [this, worldPos]() { spawnNode(Canvas::NodeKind::PoseCreator, worldPos); });

    // Output
    QMenu* outSub = addNodeMenu->addMenu("🎨 Output & Generation");
    outSub->setStyleSheet(menu.styleSheet());
    outSub->addAction("🎨 Image Output", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageOutput, worldPos); });
    outSub->addAction("🎥 Video Output", [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoOutput, worldPos); });
    outSub->addAction("🎞️ Image Sequence Generator", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageSequenceGenerator, worldPos); });

    // AI & Advanced Tools
    QMenu* aiSub = addNodeMenu->addMenu("🤖 AI & Creative Tools");
    aiSub->setStyleSheet(menu.styleSheet());
    aiSub->addAction("🌐 Translator", [this, worldPos]() { spawnNode(Canvas::NodeKind::Translator, worldPos); });
    aiSub->addAction("💬 Gemini Chat", [this, worldPos]() { spawnNode(Canvas::NodeKind::GeminiChat, worldPos); });
    aiSub->addAction("📜 Script Generator", [this, worldPos]() { spawnNode(Canvas::NodeKind::ScriptGenerator, worldPos); });
    aiSub->addAction("📄 Script Viewer", [this, worldPos]() { spawnNode(Canvas::NodeKind::ScriptViewer, worldPos); });
    aiSub->addAction("✂️ Video Editor", [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoEditor, worldPos); });
    aiSub->addAction("🧊 3D Generation", [this, worldPos]() { spawnNode(Canvas::NodeKind::ThreeDGenerator, worldPos); });
    aiSub->addAction("👁️ Data Reader", [this, worldPos]() { spawnNode(Canvas::NodeKind::DataReader, worldPos); });

    addNodeMenu->addSeparator();
    addNodeMenu->addAction("📌 Note", [this, worldPos]() { spawnNode(Canvas::NodeKind::Note, worldPos); });
    addNodeMenu->addAction("• Reroute Dot", [this, worldPos]() { spawnNode(Canvas::NodeKind::RerouteDot, worldPos); });

    menu.addSeparator();
    menu.addAction("📋 Paste from Clipboard (Ctrl+V)", [this]() { pasteFromClipboard(); });
    menu.addAction("🔍 Frame View (F)", [this]() { frameSelectionOrAll(); });
    menu.addAction("⚡ Spawn 500 Benchmark Items", [this]() { spawnBenchmarkGrid(500); });

    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::wheelEvent(QWheelEvent* event) {
    float delta = event->angleDelta().y();
    if (std::abs(delta) < 1.0f) return;

    // Smooth exponential zoom factor
    float zoomFactor = (delta > 0) ? 1.15f : (1.0f / 1.15f);

    float screenX = static_cast<float>(event->position().x());
    float screenY = static_cast<float>(event->position().y());
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());

    m_camera.zoomAt(screenX, screenY, zoomFactor, w, h);
    emit zoomChanged(m_camera.getZoom());
}

static int getNormalizedKey(const QKeyEvent* event) {
    quint32 vk = event->nativeVirtualKey();
    if (vk >= 'A' && vk <= 'Z') {
        return Qt::Key_A + (vk - 'A');
    }
    if (vk >= '0' && vk <= '9') {
        return Qt::Key_0 + (vk - '0');
    }
    switch (vk) {
        case 0x20: return Qt::Key_Space;
        case 0x09: return Qt::Key_Tab;
        case 0x08: return Qt::Key_Backspace;
        case 0x2E: return Qt::Key_Delete;
        case 0x10: return Qt::Key_Shift;
        case 0x11: return Qt::Key_Control;
        case 0x12: return Qt::Key_Alt;
        case 0x70: return Qt::Key_F1;
        case 0x71: return Qt::Key_F2;
        case 0x72: return Qt::Key_F3;
        case 0x73: return Qt::Key_F4;
        case 0x74: return Qt::Key_F5;
        default: break;
    }
    return event->key();
}

void CanvasWidget::keyPressEvent(QKeyEvent* event) {
    int key = getNormalizedKey(event);
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D cursorWorld = m_camera.screenToWorld(static_cast<float>(m_lastMousePos.x()), static_cast<float>(m_lastMousePos.y()), w, h);

    // 1. Temporary modifier tool switching: Shift -> Selection, Ctrl -> Cutter, Ctrl+Alt -> Reroute, Space/Alt -> Pan
    if (!event->isAutoRepeat()) {
        bool ctrlDown = isPhysicalModifierDown(VK_CONTROL) || (event->modifiers() & Qt::ControlModifier) || key == Qt::Key_Control;
        bool altDown = isPhysicalModifierDown(VK_MENU) || (event->modifiers() & Qt::AltModifier) || key == Qt::Key_Alt;
        bool shiftDown = isPhysicalModifierDown(VK_SHIFT) || (event->modifiers() & Qt::ShiftModifier) || key == Qt::Key_Shift;

        if (ctrlDown && altDown) {
            setActiveTool(CanvasTool::Reroute);
            return;
        }

        if (key == Qt::Key_Shift || shiftDown) {
            setActiveTool(CanvasTool::Selection);
            return;
        }

        if (key == Qt::Key_Control || ctrlDown) {
            setActiveTool(CanvasTool::Cutter);
            return;
        }

        if (key == Qt::Key_Alt || key == Qt::Key_Space) {
            m_isSpacePanning = true;
            setCursor(Qt::OpenHandCursor);
            return;
        }
    }

    // 2. Delete Selection
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
        deleteSelected();
        return;
    }

    // 3. Quick Search Overlay (Tab or Shift+A)
    if (key == Qt::Key_Tab || (key == Qt::Key_A && (event->modifiers() & Qt::ShiftModifier) && !(event->modifiers() & Qt::ControlModifier))) {
        emit quickSearchRequested(mapToGlobal(m_lastMousePos), cursorWorld);
        return;
    }

    // 4. Toggle Performance HUD
    if (key == Qt::Key_F3) {
        toggleDebugOverlay();
        return;
    }

    // 5. Multi-Selection (>= 2 entities selected) Alignment & Distribution Shortcuts
    if (m_scene.getSelectedCount() >= 2) {
        if (event->modifiers() == Qt::NoModifier) {
            if (key == Qt::Key_F) { alignSelectedNodes(NodeAlignMode::Left); return; }
            if (key == Qt::Key_E) { alignSelectedNodes(NodeAlignMode::CenterHorizontal); return; }
            if (key == Qt::Key_R) { alignSelectedNodes(NodeAlignMode::Right); return; }
            if (key == Qt::Key_T) { alignSelectedNodes(NodeAlignMode::Top); return; }
            if (key == Qt::Key_D) { alignSelectedNodes(NodeAlignMode::CenterVertical); return; }
            if (key == Qt::Key_B) { alignSelectedNodes(NodeAlignMode::Bottom); return; }
            if (key == Qt::Key_G) { emit statusMessageChanged("Grouped selected entities"); return; }
        } else if (event->modifiers() == Qt::ControlModifier) {
            if (key == Qt::Key_D) { alignSelectedNodes(NodeAlignMode::DistributeHorizontally); return; }
            if (key == Qt::Key_E) { alignSelectedNodes(NodeAlignMode::DistributeVertically); return; }
        }
    }

    // 6. Ctrl + Shift + Key Shortcuts (Character studio nodes)
    if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)) {
        if (key == Qt::Key_C) {
            spawnNode(Canvas::NodeKind::CharacterCard, cursorWorld);
            return;
        }
        if (key == Qt::Key_A) {
            spawnNode(Canvas::NodeKind::CharacterAnalyzer, cursorWorld);
            return;
        }
        if (key == Qt::Key_Z) {
            m_commandHistory.redo();
            return;
        }
    }

    // 7. Ctrl + Key Standard Commands
    if (event->modifiers() == Qt::ControlModifier) {
        if (key == Qt::Key_Z) { m_commandHistory.undo(); return; }
        if (key == Qt::Key_Y) { m_commandHistory.redo(); return; }
        if (key == Qt::Key_C) { copySelectionToClipboard(); return; }
        if (key == Qt::Key_D) { duplicateSelected(); return; }
        if (key == Qt::Key_V) { pasteFromClipboard(); return; }
        if (key == Qt::Key_A) { m_scene.selectAll(); return; }
        if (key == Qt::Key_B) { spawnBenchmarkGrid(500); return; }
    }

    // 8. Shift + Key Node Creation Shortcuts
    if (event->modifiers() == Qt::ShiftModifier) {
        if (key == Qt::Key_I) { spawnNode(Canvas::NodeKind::ImageEditor, cursorWorld); return; }
        if (key == Qt::Key_A) { spawnNode(Canvas::NodeKind::ImageAnalyzer, cursorWorld); return; }
        if (key == Qt::Key_C) { spawnNode(Canvas::NodeKind::CharacterGenerator, cursorWorld); return; }
        if (key == Qt::Key_R) { spawnNode(Canvas::NodeKind::DataReader, cursorWorld); return; }
        if (key == Qt::Key_V) { spawnNode(Canvas::NodeKind::ScriptViewer, cursorWorld); return; }
        if (key == Qt::Key_Q) { spawnNode(Canvas::NodeKind::PromptSequenceEditor, cursorWorld); return; }
        if (key == Qt::Key_T) { spawnNode(Canvas::NodeKind::ThreeDGenerator, cursorWorld); return; }
        if (key == Qt::Key_P) { spawnNode(Canvas::NodeKind::VideoPromptProcessor, cursorWorld); return; }
        if (key == Qt::Key_O) { spawnNode(Canvas::NodeKind::VideoOutput, cursorWorld); return; }
    }

    // 9. Single Key Actions & Tool Selection (when no modifiers pressed)
    if (event->modifiers() == Qt::NoModifier) {
        // Frame View
        if (key == Qt::Key_F) {
            frameSelectionOrAll();
            return;
        }

        // Tools (Sets base tool)
        if (key == Qt::Key_V) { m_baseTool = CanvasTool::Edit; setActiveTool(CanvasTool::Edit); return; }
        if (key == Qt::Key_C) { m_baseTool = CanvasTool::Cutter; setActiveTool(CanvasTool::Cutter); return; }
        if (key == Qt::Key_S) { m_baseTool = CanvasTool::Selection; setActiveTool(CanvasTool::Selection); return; }
        if (key == Qt::Key_R) { m_baseTool = CanvasTool::Reroute; setActiveTool(CanvasTool::Reroute); return; }
        if (key == Qt::Key_Z) { m_camera.setZoom(1.0f); emit zoomChanged(1.0f); return; }

        // Direct Node Creation Single Keys (Russian and English keyboard layout independent!)
        if (key == Qt::Key_T) { spawnNode(Canvas::NodeKind::TextInput, cursorWorld); return; }
        if (key == Qt::Key_I) { spawnNode(Canvas::NodeKind::ImageInput, cursorWorld); return; }
        if (key == Qt::Key_P) { spawnNode(Canvas::NodeKind::PromptProcessor, cursorWorld); return; }
        if (key == Qt::Key_O) { spawnNode(Canvas::NodeKind::ImageOutput, cursorWorld); return; }
        if (key == Qt::Key_A) { spawnNode(Canvas::NodeKind::PromptAnalyzer, cursorWorld); return; }
        if (key == Qt::Key_M) { spawnNode(Canvas::NodeKind::MediaViewer, cursorWorld); return; }
        if (key == Qt::Key_L) { spawnNode(Canvas::NodeKind::Translator, cursorWorld); return; }
        if (key == Qt::Key_N) { spawnNode(Canvas::NodeKind::Note, cursorWorld); return; }
        if (key == Qt::Key_Q) { spawnNode(Canvas::NodeKind::PromptSequenceEditor, cursorWorld); return; }
        if (key == Qt::Key_E) { spawnNode(Canvas::NodeKind::VideoEditor, cursorWorld); return; }
        if (key == Qt::Key_G) { spawnNode(Canvas::NodeKind::GeminiChat, cursorWorld); return; }
    }

    QWidget::keyPressEvent(event);
}

void CanvasWidget::keyReleaseEvent(QKeyEvent* event) {
    if (event->isAutoRepeat()) {
        QWidget::keyReleaseEvent(event);
        return;
    }

    int key = getNormalizedKey(event);
    quint32 vk = event->nativeVirtualKey();

    bool shiftDown = isPhysicalModifierDown(VK_SHIFT);
    bool ctrlDown = isPhysicalModifierDown(VK_CONTROL);
    bool altDown = isPhysicalModifierDown(VK_MENU);
    bool spaceDown = isPhysicalModifierDown(VK_SPACE);

    if (key == Qt::Key_Shift || vk == VK_SHIFT || vk == 0xA0 || vk == 0xA1) shiftDown = false;
    if (key == Qt::Key_Control || vk == VK_CONTROL || vk == 0xA2 || vk == 0xA3) ctrlDown = false;
    if (key == Qt::Key_Alt || vk == VK_MENU || vk == 0xA4 || vk == 0xA5) altDown = false;
    if (key == Qt::Key_Space || vk == VK_SPACE) spaceDown = false;

    if (!spaceDown && !altDown) {
        m_isSpacePanning = false;
    }

    if (ctrlDown && altDown) {
        setActiveTool(CanvasTool::Reroute);
    } else if (ctrlDown) {
        setActiveTool(CanvasTool::Cutter);
    } else if (shiftDown) {
        setActiveTool(CanvasTool::Selection);
    } else {
        // All modifier keys released -> ALWAYS revert to base tool (Edit tool V)!
        setActiveTool(m_baseTool);
    }

    QWidget::keyReleaseEvent(event);
}

void CanvasWidget::focusOutEvent(QFocusEvent* event) {
    m_isSpacePanning = false;
    m_isPanning = false;
    m_isCutting = false;
    m_isMarqueeSelecting = false;
    m_isConnecting = false;
    m_isDraggingEntities = false;
    setActiveTool(m_baseTool);
    QWidget::focusOutEvent(event);
}

void CanvasWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void CanvasWidget::dragMoveEvent(QDragMoveEvent* event) {
    event->acceptProposedAction();
}

void CanvasWidget::dropEvent(QDropEvent* event) {
    const QMimeData* mimeData = event->mimeData();
    if (!mimeData || !mimeData->hasUrls()) return;

    QStringList files;
    for (const QUrl& url : mimeData->urls()) {
        QString localFile = url.toLocalFile();
        QFileInfo fi(localFile);
        QString ext = fi.suffix().toLower();
        if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
            files.append(localFile);
        }
    }

    if (!files.isEmpty()) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D dropWorld = m_camera.screenToWorld(
            static_cast<float>(event->position().x()),
            static_cast<float>(event->position().y()),
            w, h
        );

        importImageFiles(files, dropWorld);
        event->acceptProposedAction();
    }
}

void CanvasWidget::importImageFiles(const QStringList& filePaths, const Canvas::Point2D& centerWorldPos) {
    if (filePaths.isEmpty()) return;

    int count = filePaths.size();
    int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
    float defaultW = 350.0f;
    float defaultH = 250.0f;
    float spacing = 30.0f;

    float gridTotalW = cols * defaultW + (cols - 1) * spacing;
    int rows = (count + cols - 1) / cols;
    float gridTotalH = rows * defaultH + (rows - 1) * spacing;

    float startX = centerWorldPos.x - gridTotalW * 0.5f;
    float startY = centerWorldPos.y - gridTotalH * 0.5f;

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> newEntities;
    newEntities.reserve(count);

    m_scene.clearSelection();

    for (int i = 0; i < count; ++i) {
        int r = i / cols;
        int c = i % cols;
        float x = startX + c * (defaultW + spacing);
        float y = startY + r * (defaultH + spacing);

        Canvas::EntityId id = m_scene.generateId();
        std::string pathStd = filePaths[i].toStdString();

        auto entity = std::make_shared<Canvas::ImageEntity>(
            id,
            pathStd,
            Canvas::Rect{x, y, defaultW, defaultH}
        );
        entity->setSelected(true);
        entity->setTitle(QFileInfo(filePaths[i]).fileName().toStdString());

        // Queue async decoding
        m_imageLoader.queueLoad(id, pathStd, true);

        newEntities.push_back(entity);
    }

    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(newEntities)));
    emit statusMessageChanged(QString("Imported %1 images").arg(count));
}

void CanvasWidget::copySelectionToClipboard() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty()) return;

    QByteArray data = Serialization::SceneSerializer::serializeSelected(m_scene);
    if (!data.isEmpty()) {
        QApplication::clipboard()->setText(QString::fromUtf8(data));
        emit statusMessageChanged(QString("Copied %1 entities to clipboard").arg(selected.size()));
    }
}

void CanvasWidget::duplicateSelected() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty()) return;

    QByteArray data = Serialization::SceneSerializer::serializeSelected(m_scene);
    if (data.isEmpty()) return;

    auto created = Serialization::SceneSerializer::pasteFromByteArray(data, m_scene, 50.0f, 50.0f);
    if (!created.empty()) {
        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(created)));
        emit statusMessageChanged(QString("Duplicated %1 entities").arg(selected.size()));
    }
}

void CanvasWidget::pasteFromClipboard() {
    // 1. Check if clipboard has serialized node graph JSON
    QString text = QApplication::clipboard()->text().trimmed();
    if (text.startsWith("{") && text.contains("\"entities\"")) {
        auto created = Serialization::SceneSerializer::pasteFromByteArray(text.toUtf8(), m_scene, 40.0f, 40.0f);
        if (!created.empty()) {
            m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(created)));
            emit statusMessageChanged("Pasted nodes from clipboard");
            return;
        }
    }

    // 2. Fallback to image data or image file paths
    auto items = m_clipboardService.extractClipboardItems();
    if (items.empty()) return;

    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    QPoint localMouse = mapFromGlobal(QCursor::pos());
    Canvas::Point2D dropPos = m_camera.screenToWorld(
        static_cast<float>(std::clamp(localMouse.x(), 0, width())),
        static_cast<float>(std::clamp(localMouse.y(), 0, height())),
        w, h
    );

    QStringList fileList;
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> newEntities;

    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].type == Services::ClipboardItem::Type::FilePath) {
            fileList.append(QString::fromStdString(items[i].filePath));
        } else if (items[i].type == Services::ClipboardItem::Type::ImageData) {
            const QImage& img = items[i].image;
            if (!img.isNull()) {
                Canvas::EntityId id = m_scene.generateId();
                std::string key = "clipboard_img_" + std::to_string(id);

                float entityW = static_cast<float>(img.width());
                float entityH = static_cast<float>(img.height());
                // Scale down huge screenshots to reasonable canvas dimensions
                if (entityW > 800.0f) {
                    float ratio = 800.0f / entityW;
                    entityW *= ratio;
                    entityH *= ratio;
                }

                auto entity = std::make_shared<Canvas::ImageEntity>(
                    id,
                    key,
                    Canvas::Rect{dropPos.x + static_cast<float>(i * 30), dropPos.y + static_cast<float>(i * 30), entityW, entityH},
                    img.width(),
                    img.height()
                );
                entity->setTextureKey(key);
                entity->setTitle("Clipboard Image");

                // Send pixels to image loader
                std::vector<uint8_t> pixels(img.sizeInBytes());
                memcpy(pixels.data(), img.constBits(), img.sizeInBytes());
                m_imageLoader.queueInlineData(id, key, pixels, img.width(), img.height());

                newEntities.push_back(entity);
            }
        }
    }

    if (!fileList.isEmpty()) {
        importImageFiles(fileList, dropPos);
    } else if (!newEntities.empty()) {
        m_scene.clearSelection();
        for (auto& ent : newEntities) {
            ent->setSelected(true);
        }
        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(newEntities)));
        emit statusMessageChanged("Pasted image from clipboard");
    }
}

void CanvasWidget::exportCanvasToImage(const QString& filePath) {
    Canvas::Rect b = m_scene.computeTotalBounds();
    if (b.width <= 10.0f || b.height <= 10.0f) {
        emit statusMessageChanged("Canvas is empty. Nothing to export.");
        return;
    }

    b.x -= 40.0f;
    b.y -= 40.0f;
    b.width += 80.0f;
    b.height += 80.0f;

    float maxDim = 4096.0f;
    float scale = 1.0f;
    if (b.width > maxDim || b.height > maxDim) {
        scale = maxDim / std::max(b.width, b.height);
    }

    int imgW = static_cast<int>(b.width * scale);
    int imgH = static_cast<int>(b.height * scale);

    QImage exportImg(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
    exportImg.fill(QColor(20, 22, 26));

    QPainter p(&exportImg);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);
    p.translate(-b.x, -b.y);

    // Draw background grid
    p.setPen(QPen(QColor(35, 40, 50), 1.0));
    for (float x = std::floor(b.x / 50.0f) * 50.0f; x < b.x + b.width; x += 50.0f) {
        p.drawLine(QPointF(x, b.y), QPointF(x, b.y + b.height));
    }
    for (float y = std::floor(b.y / 50.0f) * 50.0f; y < b.y + b.height; y += 50.0f) {
        p.drawLine(QPointF(b.x, y), QPointF(b.x + b.width, y));
    }

    // Draw connection spline wires
    for (const auto& [cid, conn] : m_scene.getAllConnections()) {
        auto fromEntity = m_scene.getEntity(conn->getFromNodeId());
        auto toEntity = m_scene.getEntity(conn->getToNodeId());
        auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(fromEntity);
        auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(toEntity);
        if (fromNode && toNode) {
            Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
            Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());
            float dist = std::abs(p3.x - p0.x) * 0.5f;
            QPainterPath path;
            path.moveTo(p0.x, p0.y);
            path.cubicTo(p0.x + dist, p0.y, p3.x - dist, p3.y, p3.x, p3.y);
            p.setPen(QPen(QColor(0, 180, 255, 200), 3.0));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
    }

    // Draw entities
    for (const auto& [id, ent] : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            Rendering::NodeUiRenderer uiRenderer;
            QImage nodeImg = uiRenderer.renderNodeImage(*node, false, false);
            p.drawImage(QRectF(node->getBounds().x, node->getBounds().y, node->getBounds().width, node->getBounds().height), nodeImg);
        } else {
            auto img = std::dynamic_pointer_cast<Canvas::ImageEntity>(ent);
            if (img && !img->getFilePath().empty()) {
                QImage imgFile(QString::fromStdString(img->getFilePath()));
                if (!imgFile.isNull()) {
                    p.drawImage(QRectF(img->getBounds().x, img->getBounds().y, img->getBounds().width, img->getBounds().height), imgFile);
                }
            }
        }
    }

    p.end();

    if (exportImg.save(filePath)) {
        emit statusMessageChanged("Exported canvas image to: " + filePath);
    } else {
        emit statusMessageChanged("Failed to export canvas image.");
    }
}

void CanvasWidget::frameSelectionOrAll() {
    auto selected = m_scene.getSelectedEntities();
    Canvas::Rect bounds;

    if (!selected.empty()) {
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (const auto& ent : selected) {
            const Canvas::Rect& b = ent->getBounds();
            minX = std::min(minX, b.left());
            minY = std::min(minY, b.top());
            maxX = std::max(maxX, b.right());
            maxY = std::max(maxY, b.bottom());
        }
        bounds = Canvas::Rect{minX, minY, maxX - minX, maxY - minY};
    } else {
        bounds = m_scene.computeTotalBounds();
    }

    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    m_camera.frameRect(bounds, w, h, 0.15f);
    emit zoomChanged(m_camera.getZoom());
}

void CanvasWidget::deleteSelected() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty()) return;

    size_t count = selected.size();
    m_commandHistory.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(&m_scene, std::move(selected)));
    Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
    emit statusMessageChanged(QString("Deleted %1 entities").arg(count));
}

void CanvasWidget::toggleDebugOverlay() {
    m_perfOverlay.toggleVisible();
}

void CanvasWidget::spawnBenchmarkGrid(int count) {
    m_scene.clearSelection();
    Debug::BenchmarkGenerator::generateBenchmarkGrid(m_scene, m_imageLoader, count, 0.0f, 0.0f);
    frameSelectionOrAll();
    emit statusMessageChanged(QString("Spawned benchmark grid with %1 entities").arg(count));
}

void CanvasWidget::alignSelectedNodes(NodeAlignMode mode) {
    auto selected = m_scene.getSelectedEntities();
    if (selected.size() < 2) {
        emit statusMessageChanged("Select at least 2 entities to align");
        return;
    }

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const auto& ent : selected) {
        const auto& b = ent->getBounds();
        minX = std::min(minX, b.left());
        minY = std::min(minY, b.top());
        maxX = std::max(maxX, b.right());
        maxY = std::max(maxY, b.bottom());
    }

    std::vector<Commands::EntityMoveDelta> moves;

    if (mode == NodeAlignMode::Left) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{minX, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            m_scene.updateEntityBounds(ent->getId(), b);
        }
        emit statusMessageChanged("Aligned nodes: Left");
    } else if (mode == NodeAlignMode::Right) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{maxX - ent->getBounds().width, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            m_scene.updateEntityBounds(ent->getId(), b);
        }
        emit statusMessageChanged("Aligned nodes: Right");
    } else if (mode == NodeAlignMode::CenterHorizontal) {
        float centerX = (minX + maxX) * 0.5f;
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{centerX - ent->getBounds().width * 0.5f, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            m_scene.updateEntityBounds(ent->getId(), b);
        }
        emit statusMessageChanged("Aligned nodes: Center Horizontal");
    } else if (mode == NodeAlignMode::Top) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, minY};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            m_scene.updateEntityBounds(ent->getId(), b);
        }
        emit statusMessageChanged("Aligned nodes: Top");
    } else if (mode == NodeAlignMode::Bottom) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, maxY - ent->getBounds().height};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            m_scene.updateEntityBounds(ent->getId(), b);
        }
        emit statusMessageChanged("Aligned nodes: Bottom");
    } else if (mode == NodeAlignMode::CenterVertical) {
        float centerY = (minY + maxY) * 0.5f;
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, centerY - ent->getBounds().height * 0.5f};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            m_scene.updateEntityBounds(ent->getId(), b);
        }
        emit statusMessageChanged("Aligned nodes: Center Vertical");
    } else if (mode == NodeAlignMode::DistributeHorizontally) {
        auto sorted = selected;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            return a->getBounds().x < b->getBounds().x;
        });
        float totalW = 0.0f;
        for (const auto& ent : sorted) totalW += ent->getBounds().width;
        float spacing = (maxX - minX - totalW) / std::max(1, static_cast<int>(sorted.size() - 1));
        float curX = minX;
        for (const auto& ent : sorted) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{curX, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            m_scene.updateEntityBounds(ent->getId(), b);
            curX += ent->getBounds().width + spacing;
        }
        emit statusMessageChanged("Distributed nodes: Horizontally");
    } else if (mode == NodeAlignMode::DistributeVertically) {
        auto sorted = selected;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            return a->getBounds().y < b->getBounds().y;
        });
        float totalH = 0.0f;
        for (const auto& ent : sorted) totalH += ent->getBounds().height;
        float spacing = (maxY - minY - totalH) / std::max(1, static_cast<int>(sorted.size() - 1));
        float curY = minY;
        for (const auto& ent : sorted) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, curY};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            m_scene.updateEntityBounds(ent->getId(), b);
            curY += ent->getBounds().height + spacing;
        }
        emit statusMessageChanged("Distributed nodes: Vertically");
    }

    if (!moves.empty()) {
        m_commandHistory.executeCommand(std::make_unique<Commands::MoveEntitiesCommand>(&m_scene, std::move(moves)));
    }
}

} // namespace UI
