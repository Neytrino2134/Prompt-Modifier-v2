#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "CanvasWidget.h"
#include "NodeFactory.h"
#include "../commands/EntityCommands.h"
#include "../commands/ConnectionCommands.h"
#include "../debug/BenchmarkGenerator.h"

#include <QMenu>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QPainter>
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

        // Update Qt painting for HUD and node typography overlay
        update();
    }
}

void CanvasWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Rect visibleBounds = m_camera.getVisibleWorldBounds(w, h);
    auto visibleEntities = m_scene.queryVisible(visibleBounds);

    // Draw typography & socket titles for visible nodes
    for (const auto& entity : visibleEntities) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node) continue;

        Canvas::Point2D sTopLeft = m_camera.worldToScreen(node->getBounds().x, node->getBounds().y, w, h);
        float sWidth = node->getBounds().width * m_camera.getZoom();
        float sHeight = node->getBounds().height * m_camera.getZoom();
        float sHdrHeight = node->getHeaderHeight() * m_camera.getZoom();

        if (m_camera.getZoom() >= 0.25f) {
            // Node Header Title
            QFont titleFont = painter.font();
            titleFont.setPixelSize(static_cast<int>(std::clamp(12.0f * m_camera.getZoom(), 8.0f, 16.0f)));
            titleFont.setBold(true);
            painter.setFont(titleFont);
            painter.setPen(QColor(255, 255, 255));
            QRectF titleRect(sTopLeft.x + 8.0f * m_camera.getZoom(), sTopLeft.y, sWidth - 16.0f * m_camera.getZoom(), sHdrHeight);
            painter.drawText(titleRect, Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node->getTitle()));

            // Node content text preview (if any)
            if (!node->getContentText().empty() && !node->isCollapsed() && m_camera.getZoom() >= 0.4f) {
                QFont contentFont = painter.font();
                contentFont.setPixelSize(static_cast<int>(std::clamp(11.0f * m_camera.getZoom(), 8.0f, 13.0f)));
                contentFont.setBold(false);
                painter.setFont(contentFont);
                painter.setPen(QColor(180, 190, 205));

                QRectF textRect(
                    sTopLeft.x + 14.0f * m_camera.getZoom(),
                    sTopLeft.y + sHdrHeight + 10.0f * m_camera.getZoom(),
                    sWidth - 28.0f * m_camera.getZoom(),
                    sHeight - sHdrHeight - 20.0f * m_camera.getZoom()
                );
                painter.drawText(textRect, Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, QString::fromStdString(node->getContentText()));
            }

            // Port Names (when zoomed in)
            if (m_camera.getZoom() >= 0.65f) {
                QFont portFont = painter.font();
                portFont.setPixelSize(static_cast<int>(std::clamp(10.0f * m_camera.getZoom(), 7.0f, 12.0f)));
                portFont.setBold(false);
                painter.setFont(portFont);

                // Input port names
                for (const auto& port : node->getInputPorts()) {
                    Canvas::Point2D portScreen = m_camera.worldToScreen(node->getBounds().x + port.localPos.x, node->getBounds().y + port.localPos.y, w, h);
                    painter.setPen(QColor(190, 200, 215));
                    painter.drawText(QPointF(portScreen.x + 12.0f * m_camera.getZoom(), portScreen.y + 4.0f * m_camera.getZoom()), QString::fromStdString(port.name));
                }

                // Output port names
                for (const auto& port : node->getOutputPorts()) {
                    Canvas::Point2D portScreen = m_camera.worldToScreen(node->getBounds().x + port.localPos.x, node->getBounds().y + port.localPos.y, w, h);
                    QString pName = QString::fromStdString(port.name);
                    float txtW = painter.fontMetrics().horizontalAdvance(pName);
                    painter.setPen(QColor(190, 200, 215));
                    painter.drawText(QPointF(portScreen.x - txtW - 12.0f * m_camera.getZoom(), portScreen.y + 4.0f * m_camera.getZoom()), pName);
                }
            }
        }
    }

    // Render debug HUD overlay on top
    if (m_perfOverlay.isVisible()) {
        m_perfOverlay.render(
            painter,
            m_imageRenderer->getStats(),
            m_imageLoader.getPendingCount(),
            width(),
            height()
        );
    }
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

    // 2. Middle Mouse Button -> Pan
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier))) {
        m_isPanning = true;
        setCursor(Qt::ClosedHandCursor);
        return;
    }

    // 3. Left Mouse Button -> Port Connection, Selection & Dragging
    if (event->button() == Qt::LeftButton) {
        // First check if user clicked on any node port socket to start dragging a wire
        auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (hitEntity) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
            if (node) {
                const auto* hitPort = node->hitTestPort(worldPos.x, worldPos.y, 14.0f);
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

        if (hitEntity) {
            bool isCtrl = (event->modifiers() & Qt::ControlModifier);

            if (isCtrl) {
                m_scene.toggleSelect(hitEntity->getId());
            } else {
                if (!hitEntity->isSelected()) {
                    m_scene.select(hitEntity->getId(), true);
                }
                m_scene.bringToFront(hitEntity->getId());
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
            if (!(event->modifiers() & Qt::ControlModifier)) {
                m_scene.clearSelection();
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

        bool isCtrl = (event->modifiers() & Qt::ControlModifier);
        m_scene.selectInRect(m_currentMarqueeWorldRect, isCtrl);
        return;
    }

    m_lastMousePos = event->pos();
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isPanning) {
        m_isPanning = false;
        unsetCursor();
    }

    if (m_isConnecting) {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

        auto targetEntity = m_scene.hitTest(worldPos.x, worldPos.y);
        if (targetEntity && targetEntity->getId() != m_connectingStartNodeId) {
            auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(targetEntity);
            if (targetNode) {
                const auto* targetPort = targetNode->hitTestPort(worldPos.x, worldPos.y, 16.0f);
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
                            emit statusMessageChanged(QString("Connected %1 to %2").arg(QString::fromStdString(fromPId)).arg(QString::fromStdString(toPId)));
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
    }
}

void CanvasWidget::spawnNode(Canvas::NodeKind kind, const Canvas::Point2D& worldPos) {
    Canvas::EntityId id = m_scene.generateId();
    auto node = Canvas::NodeFactory::createNode(kind, id, worldPos.x, worldPos.y);
    m_scene.clearSelection();
    node->setSelected(true);

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { node };
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
    emit statusMessageChanged(QString("Added %1 node").arg(QString::fromStdString(Canvas::NodeEntity::getNodeKindName(kind))));
}

void CanvasWidget::showContextMenu(const QPoint& screenPos, const Canvas::Point2D& worldPos) {
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #1e222b; color: #d0d4dc; border: 1px solid #333842; font-size: 13px; padding: 4px; }"
        "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
        "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
        "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }"
    );

    QMenu* addNodeMenu = menu.addMenu("➕ Add Node");
    addNodeMenu->setStyleSheet(menu.styleSheet());

    addNodeMenu->addAction("📝 Text Input", [this, worldPos]() { spawnNode(Canvas::NodeKind::TextInput, worldPos); });
    addNodeMenu->addAction("🖼️ Image Input", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageInput, worldPos); });
    addNodeMenu->addAction("⚙️ Prompt Processor", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptProcessor, worldPos); });
    addNodeMenu->addAction("🎨 Image Output", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageOutput, worldPos); });
    addNodeMenu->addSeparator();
    addNodeMenu->addAction("👤 Character Card", [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterCard, worldPos); });
    addNodeMenu->addAction("🔍 Image Analyzer", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageAnalyzer, worldPos); });
    addNodeMenu->addAction("🌐 Translator", [this, worldPos]() { spawnNode(Canvas::NodeKind::Translator, worldPos); });
    addNodeMenu->addAction("💬 Gemini Chat", [this, worldPos]() { spawnNode(Canvas::NodeKind::GeminiChat, worldPos); });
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

void CanvasWidget::keyPressEvent(QKeyEvent* event) {
    // Delete selection
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        deleteSelected();
        return;
    }

    // Toggle stats overlay
    if (event->key() == Qt::Key_F3) {
        toggleDebugOverlay();
        return;
    }

    // Frame selection or all
    if (event->key() == Qt::Key_F || event->key() == Qt::Key_Space) {
        frameSelectionOrAll();
        return;
    }

    // Ctrl + Key shortcuts
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->key() == Qt::Key_Z) {
            if (event->modifiers() & Qt::ShiftModifier) {
                m_commandHistory.redo();
            } else {
                m_commandHistory.undo();
            }
            return;
        }

        if (event->key() == Qt::Key_Y) {
            m_commandHistory.redo();
            return;
        }

        if (event->key() == Qt::Key_V) {
            pasteFromClipboard();
            return;
        }

        if (event->key() == Qt::Key_A) {
            m_scene.selectAll();
            return;
        }

        if (event->key() == Qt::Key_B) {
            spawnBenchmarkGrid(500);
            return;
        }
    }

    QWidget::keyPressEvent(event);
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

void CanvasWidget::pasteFromClipboard() {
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

} // namespace UI
