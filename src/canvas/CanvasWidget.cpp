#include "CanvasWidgetSupport.h"

namespace UI {

CanvasWidget::CanvasWidget(QWidget* parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_PaintOnScreen, true);
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    setMouseTracking(true);

    connect(&m_textController, &Canvas::CanvasTextController::redrawNeeded, this, [this]() {
        update();
    });
    connect(&m_textController, &Canvas::CanvasTextController::textChanged, this, [this](Canvas::EntityId nodeId, const std::string& /*fieldKey*/, const QString& /*text*/) {
        m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
    });
    connect(&m_textController, &Canvas::CanvasTextController::submitRequested, this, [this](Canvas::EntityId nodeId, const std::string& fieldKey) {
        if (fieldKey == "chat_input") {
            sendChatMessageForNode(nodeId);
        }
    });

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
    if(!m_activeBatchPrepareNode.expired())Services::Batch3DExecutionService::instance().cancelBatch();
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
    m_imageRenderer->setWireStyleOrthogonal(m_orthogonalWires);

    m_d3dInitialized = true;
}

void CanvasWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_d3dInitialized && m_d3dDevice) {
        uint32_t w = static_cast<uint32_t>(std::max(1, width()));
        uint32_t h = static_cast<uint32_t>(std::max(1, height()));
        m_d3dDevice->resize(w, h);

        if (event->oldSize().isValid() && event->oldSize().width() > 0 && event->oldSize().height() > 0) {
            float deltaW = static_cast<float>(event->size().width() - event->oldSize().width());
            float deltaH = static_cast<float>(event->size().height() - event->oldSize().height());
            float zoom = m_camera.getZoom();
            if (zoom > 0.0001f) {
                // Keep the canvas content statically pinned in screen coordinates relative to top-left
                m_camera.pan(-deltaW * 0.5f, -deltaH * 0.5f);
            }
        }

        // Live render without vsync blocking for rock-solid silky smooth resizing
        float fw = static_cast<float>(w);
        float fh = static_cast<float>(h);
        m_d3dDevice->beginFrame(0.12f, 0.12f, 0.14f, 1.0f);
        m_imageRenderer->updateFps(m_currentFps, m_currentFrameTimeMs);
        m_imageRenderer->render(
            m_scene,
            m_camera,
            fw,
            fh,
            m_isMarqueeSelecting ? &m_currentMarqueeWorldRect : nullptr,
            m_isConnecting ? &m_connectingStartWorldPos : nullptr,
            m_isConnecting ? &m_connectingCurrentWorldPos : nullptr,
            m_isConnecting ? &m_connectingColor : nullptr,
            m_hoveredNodeId,
            m_hoveredPortId,
            (!m_activeSmartGuides.empty()) ? &m_activeSmartGuides : nullptr,
            (!m_glassOverlays.empty()) ? &m_glassOverlays : nullptr,
            &m_textController
        );
        m_d3dDevice->endFrame(false);
    }
}

void CanvasWidget::setSnapToGrid(bool enabled) {
    if (m_snapToGrid != enabled) {
        m_snapToGrid = enabled;
        emit snapToGridToggled(m_snapToGrid);
    }
}

void CanvasWidget::setSmartGuidesEnabled(bool enabled) {
    if (m_smartGuidesEnabled != enabled) {
        m_smartGuidesEnabled = enabled;
        if (!m_smartGuidesEnabled) {
            m_activeSmartGuides.clear();
        }
        emit smartGuidesToggled(m_smartGuidesEnabled);
    }
}

void CanvasWidget::setOrthogonalWires(bool orthogonal) {
    if (m_orthogonalWires != orthogonal) {
        m_orthogonalWires = orthogonal;
        if (m_imageRenderer) {
            m_imageRenderer->setWireStyleOrthogonal(m_orthogonalWires);
        }
        emit wireStyleToggled(m_orthogonalWires);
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
        const std::vector<Rendering::SmartGuide>* guidesPtr = (!m_activeSmartGuides.empty()) ? &m_activeSmartGuides : nullptr;
        const std::vector<Rendering::GlassOverlay>* glassPtr = (!m_glassOverlays.empty()) ? &m_glassOverlays : nullptr;

        m_imageRenderer->updateFps(m_currentFps, m_currentFrameTimeMs);
        m_imageRenderer->render(
            m_scene,
            m_camera,
            w,
            h,
            marqueePtr,
            wireStartPtr,
            wireEndPtr,
            wireColPtr,
            m_hoveredNodeId,
            m_hoveredPortId,
            guidesPtr,
            glassPtr,
            &m_textController
        );

        m_d3dDevice->endFrame(true);
    }
}

void CanvasWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    onRenderTick();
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

void CanvasWidget::toggleDebugOverlay() {
    m_perfOverlay.toggleVisible();
}

} // namespace UI
