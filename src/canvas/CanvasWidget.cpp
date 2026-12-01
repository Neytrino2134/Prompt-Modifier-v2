#include "debug/IdleCpuProfiler.h"
#include "services/MediaPlayback.h"
#include "services/PreviewImageCache.h"
#include "modelviewer/GlbPreviewSession.h"
#include "app/Localization.h"
#include "app/GlassAppearance.h"
#include "CanvasWidgetSupport.h"
#include <QSettings>
#include <QApplication>
#include <QScopedValueRollback>
#include <QScopeGuard>
#include "rendering/NodeAppearance.h"
#include "rendering/ToggleAnimationManager.h"

namespace UI {
namespace {
QRect glassVisibleRect(CanvasWidget* canvas, QWidget* surface) {
    if(surface->property("generationDetached").toBool())return {};
    const QPoint position=canvas->mapFromGlobal(surface->mapToGlobal(QPoint()));
    QRect visible=QRect(position,surface->size()).intersected(canvas->rect());
    if (surface->property("glassClipToParent").toBool() && surface->parentWidget()) {
        auto* clip=surface->parentWidget();
        visible=visible.intersected(QRect(canvas->mapFromGlobal(clip->mapToGlobal(QPoint())),clip->size()));
    }
    return visible;
}
}

CanvasWidget::CanvasWidget(QWidget *parent) : QWidget(parent) {
    connect(&ModelViewer::CanvasPreviews::instance(), &ModelViewer::CanvasPreviews::frameReady, this, [this](quint64 id) {
        if (!m_imageRenderer || !m_scene.getEntity(id)) return;
        m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
        requestFrame();
    });
    connect(&Services::PreviewImageCache::instance(), &Services::PreviewImageCache::canvasPreviewReady,
            this, [this] { if (isVisible()) update(); });
    connect(&I18n::Controller::instance(),&I18n::Controller::languageChanged,this,[this] {refreshAllNodes();});
    // Normal / Batch is global: every generation node animates its switch and repaints together.
    connect(&Services::BatchMode::instance(),&Services::BatchMode::changed,this,[this](bool on) {
        for(const auto& [id,entity]:m_scene.getAllEntities()) {
            const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if(!node)continue;
            const bool editor=node->getKind()==Canvas::NodeKind::ImageEditor,output=node->getKind()==Canvas::NodeKind::ImageOutput;
            if(!editor&&!output)continue;
            node->markDirty();
            Rendering::ToggleAnimationManager::instance().animate(id,editor?30:4,on,[this,id=id]{m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();});
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
        }
        update();
    });
    setAttribute(Qt::WA_PaintOnScreen, true);
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setFocusPolicy(Qt::StrongFocus);
    m_commandHistory.setOnHistoryChanged([this]() {
        emit historyAvailabilityChanged(m_commandHistory.canUndo(), m_commandHistory.canRedo());
    });
    setAcceptDrops(true);
    auto mediaUpdate=[this]{auto& player=Services::MediaPlayback::instance();const auto prefix=m_documentId+":";if(!player.owner().startsWith(prefix))return;const auto id=player.owner().mid(prefix.size()).toULongLong();auto active=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id));if(!active){if(!player.files().isEmpty())player.load(player.owner(),{});return;}for(const auto& [nid,entity]:m_scene.getAllEntities())if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);node&&(node->getKind()==Canvas::NodeKind::MediaViewer||node->getKind()==Canvas::NodeKind::DataReader)){const auto flag=nid==id?"1":"0";if(node->getProperty("media_active","0")!=flag){node->setProperty("media_active",flag);m_imageRenderer->getNodeUiRenderer().invalidateNode(nid);}}const auto index=std::to_string(player.index());if(active->getProperty("media_index","0")!=index){active->setProperty("media_index",index);m_readerProjectionDirty=true;}m_imageRenderer->getNodeUiRenderer().invalidateNode(id);update();};
    connect(&Services::MediaPlayback::instance(),&Services::MediaPlayback::changed,this,mediaUpdate);
    connect(&Services::MediaPlayback::instance(),&Services::MediaPlayback::frameReady,this,mediaUpdate);
    m_wireStyle=std::clamp(QSettings("PromptModifier2","PromptModifierApp").value("interface/wire_style",1).toInt(),0,2);
    m_orthogonalWires=m_wireStyle==1;
    m_arrowStyle=static_cast<Canvas::ArrowStyle>(std::clamp(QSettings("PromptModifier2","PromptModifierApp").value("canvas/arrow_style",0).toInt(),0,2));
    setMouseTracking(true);

    connect(&m_textController, &Canvas::CanvasTextController::redrawNeeded, this, [this]() { update(); });
    connect(&m_textController, &Canvas::CanvasTextController::textChanged, this,
            [this](Canvas::EntityId nodeId, const std::string &fieldKey, const QString & /*text*/) {
                m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
                if(fieldKey=="asset_name") {
                    auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
                    if(node) {
                        node->setProperty("input_revision",std::to_string(QString::fromStdString(node->getProperty("input_revision","0")).toULongLong()+1));
                        node->setGeneratedSlicePaths({});
                        scheduleImageInputPreview(node);
                    }
                }
                for (const auto &[cid, c] : m_scene.getAllConnections()) {
                    if (c && c->getFromNodeId() == nodeId && c->getToPortId() == "in_prompt") {
                        auto target = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getToNodeId()));
                        if (target && target->getKind() == Canvas::NodeKind::ImageEditor) {
                            syncEditorPrompts(target);
                        }
                    }
                }
            });
    connect(&m_textController, &Canvas::CanvasTextController::submitRequested, this,
            [this](Canvas::EntityId nodeId, const std::string &fieldKey) {
                if (fieldKey == "chat_input") {
                    sendChatMessageForNode(nodeId);
                }
            });

    m_d3dDevice = std::make_unique<Rendering::D3D11Device>();
    m_shaderManager = std::make_unique<Rendering::ShaderManager>();
    m_textureManager = std::make_unique<Rendering::TextureManager>();
    m_imageRenderer = std::make_unique<Rendering::ImageRenderer>();

    GlassAppearance::load();
    m_glassEnabled = QSettings("PromptModifier2", "PromptModifierApp").value("interface/panel_style", "glass").toString() == "glass";
    const QSettings appearance("PromptModifier2","PromptModifierApp");
    Rendering::NodeAppearance::glowEnabled=appearance.value("interface/node_glow",true).toBool();
    Rendering::NodeAppearance::hoverBringToFront=appearance.value("interface/node_bring_to_front",appearance.value("interface/node_glow",true)).toBool();
    Rendering::NodeAppearance::filledIcons=appearance.value("interface/node_icon_style","outline").toString()=="filled";
    Canvas::NodeVisualGeometry::buttonSize=appearance.value("interface/node_button_size",32).toInt();
    Canvas::NodeVisualGeometry::controlRadius=appearance.value("interface/node_button_radius",7).toFloat();
    Canvas::NodeVisualGeometry::frameRadius=appearance.value("interface/node_frame_radius",15).toFloat();
    m_glassAnimationTimer.start();
    m_frameTimer.start();

    // One queued frame per group of invalidations. Continuous frames are requested
    // only by a visible time-dependent effect; Present still follows monitor refresh.
    m_renderTimer.setObjectName("Canvas.render");
    connect(&m_renderTimer, &QTimer::timeout, this, &CanvasWidget::onRenderTick);
    m_renderTimer.setTimerType(Qt::PreciseTimer);
    m_renderTimer.setSingleShot(true);
    m_renderTimer.setInterval(0);
    m_idleStatsTimer.setSingleShot(true);
    m_idleStatsTimer.setInterval(500);
    m_idleStatsTimer.setObjectName("Canvas.idleStats");
    connect(&m_idleStatsTimer,&QTimer::timeout,this,[this] {
        if(m_currentFps==0.f)return;
        m_currentFps=m_currentFrameTimeMs=m_lastWorstFrameMs=0.f;
        emit frameStatsChanged(0.f,0.f);
    });
    m_imageLoader.setReadyCallback([canvas=QPointer<CanvasWidget>(this)] {
        if(canvas)QMetaObject::invokeMethod(canvas,[canvas]{if(canvas)canvas->update();},Qt::QueuedConnection);
    });
    registerShortcuts();
}

void CanvasWidget::undoAction() {
    finishInNodeTextEdit();
    finishNodeGeometryGesture();
    finishConnectionGesture();
    m_commandHistory.undo();
    update();
}

void CanvasWidget::redoAction() {
    finishInNodeTextEdit();
    finishNodeGeometryGesture();
    finishConnectionGesture();
    m_commandHistory.redo();
    update();
}

CanvasWidget::~CanvasWidget() {
    // Child widgets may move/hide while QWidget tears down the native window.
    // They must not refresh glass after the renderer or surface list is gone.
    for (const auto& effect : m_glassSurfaces) {
        if (!effect || !effect->widget) continue;
        effect->widget->removeEventFilter(this);
        effect->setBackdropRefresh({});
        if (auto* panel = dynamic_cast<ToolPanelSurface*>(effect->widget.data()))
            panel->setBackdropRefresh({});
    }
    if (!m_activeBatchPrepareNode.expired())
        Services::Batch3DExecutionService::instance().cancelBatch();
    m_renderTimer.stop();
    closeHostWindows(); // Their swap chains belong to this device.
    m_imageLoader.setReadyCallback({});
    m_imageRenderer->cleanup();
    m_textureManager->cleanup();
    m_shaderManager->cleanup();
    m_d3dDevice->cleanup();
}

void CanvasWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!m_d3dInitialized) {
        initDirect3D();
    }
    update();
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
    m_imageRenderer->getNodeUiRenderer().setPreviewRequestHandler([this](const auto& path,const auto& key,int size,bool oriented) {
        m_imageLoader.queuePreview(path,key,size,oriented);
    });
    m_imageRenderer->setWireStyle(m_wireStyle);

    m_frameTimer.restart();
    m_presentedFrames.reset(0);
    m_d3dInitialized = true;
}

void CanvasWidget::resizeEvent(QResizeEvent *event) {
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

        // The top-level window renders after all overlay geometries are settled.
        update();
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
    setWireStyle(orthogonal?1:0);
}
void CanvasWidget::setWireStyle(int style) {
    style=std::clamp(style,0,2);
    if(m_wireStyle==style)return;
    m_wireStyle=style;m_orthogonalWires=style==1;
    QSettings("PromptModifier2","PromptModifierApp").setValue("interface/wire_style",style);
    if(m_imageRenderer)m_imageRenderer->setWireStyle(style);
    emit wireStyleChanged(style);
    emit wireStyleToggled(m_orthogonalWires);
    update();
}

void CanvasWidget::onRenderTick() {
    PM_CPU_SCOPE("CanvasWidget::onRenderTick");
    if(m_rendering)return;
    QScopedValueRollback<bool> rendering(m_rendering,true);
    // A menu opened from a docked node runs its event loop inside that node's camera scope;
    // frames rendered meanwhile still show the canvas through its own camera.
    std::optional<Canvas::CanvasCamera> hostedCamera;
    if(m_hostScopeId){hostedCamera=m_camera;m_camera=m_hostCanvasCamera;}
    const auto restoreHostedCamera=qScopeGuard([&]{if(hostedCamera){m_camera=*hostedCamera;Canvas::NodePresentation::zoom=1.f;}});
    Canvas::NodePresentation::zoom=m_camera.getZoom();
    layoutHostedNodes();
    const bool simple=Canvas::NodePresentation::simple();
    const float headerScale=simple?Canvas::NodePresentation::titleScale():1.f;
    if(property("simpleNodePresentation").toBool()!=simple || property("simpleNodeHeaderScale").toFloat()!=headerScale) {
        setProperty("simpleNodePresentation",simple);
        setProperty("simpleNodeHeaderScale",headerScale);
        for(const auto& [id,entity]:m_scene.getAllEntities())
            if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity))node->updatePortLayout();
    }
    if(m_textController.isActive()) {
        const auto edited=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_textController.getActiveNodeId()));
        QScopedValueRollback<float> zoom(Canvas::NodePresentation::zoom);
        if(edited&&edited->isHosted())Canvas::NodePresentation::zoom=1.f; // hosted nodes lay out at 100%
        m_textController.refreshFieldLayout(m_scene);
    }
    m_renderTimer.stop();
    // 1. Process asynchronous image loads and upload ready textures to GPU
    m_imageLoader.processReadyImages(m_textureManager.get(), &m_scene);

    if(m_readerProjectionDirty) {
        m_readerProjectionDirty=false;refreshMediaViewers();refreshImageInputSources();refreshPromptProcessorSources();refreshDataReaders();refreshImageOutputInputs();refreshIconConverters();
        for(const auto& [id,entity]:m_scene.getAllEntities())if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);node&&node->getKind()==Canvas::NodeKind::ImageEditor)syncEditorImages(node);
    }

    // Hidden windows do not render or contribute timer ticks to FPS.
    const bool active = isVisible() && !window()->isMinimized();
    if(active&&!property("editorLoadingTickPending").toBool()){
        for(const auto& [id,entity]:m_scene.getAllEntities())
            if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);node&&(node->getKind()==Canvas::NodeKind::ImageEditor||node->getKind()==Canvas::NodeKind::ImageOutput)&&node->isGenerating()){
                setProperty("editorLoadingTickPending",true);
                QTimer::singleShot(0,this,[this]{setProperty("editorLoadingTickPending",false);update();});break; // paced by the swap chain, not a fixed 20 Hz tick
            }
    }
    if (!active) m_presentedFrames.reset(m_frameTimer.nsecsElapsed());

    // 3. Render Direct3D frame
    if (m_d3dInitialized && m_d3dDevice && active) {
        // Do not draw a new viewport into an old-sized buffer after a failed resize.
        if(!m_d3dDevice->resize(uint32_t(std::max(1,width())),uint32_t(std::max(1,height())))) {
            update();return;
        }
        QElapsedTimer profileFrame;profileFrame.start();
        const auto now=m_frameTimer.nsecsElapsed();
        if(now-m_lastPresentedTime>500000000)m_presentedFrames.reset(now);
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());

        m_d3dDevice->beginFrame(0.12f, 0.12f, 0.14f, 1.0f);

        const Canvas::Rect *marqueePtr = m_isMarqueeSelecting ? &m_currentMarqueeWorldRect : nullptr;
        const Canvas::Point2D *wireStartPtr = m_isConnecting ? &m_connectingStartWorldPos : nullptr;
        const Canvas::Point2D *wireEndPtr = m_isConnecting ? &m_connectingCurrentWorldPos : nullptr;
        const DirectX::XMFLOAT4 *wireColPtr = m_isConnecting ? &m_connectingColor : nullptr;
        const std::vector<Rendering::SmartGuide> *guidesPtr =
            (!m_activeSmartGuides.empty()) ? &m_activeSmartGuides : nullptr;
        m_imageRenderer->getNodeUiRenderer().beginFrame(m_camera.getZoom(),float(devicePixelRatioF()));
        m_imageRenderer->updateFps(m_currentFps, m_currentFrameTimeMs);
        auto hosted=buildHostedFrame();
        std::vector<Rendering::HostedSprite> movingPanels;
        addMovingToolPanels(movingPanels);
        addGroupVisuals(hosted);
        addImageBarVisuals(hosted);
        addArrowBarVisuals(hosted);
        addRectangleBarVisuals(hosted);
        const auto glass = glassOverlaysForFrame(&hosted);
        const auto* glassPtr = glass.empty() ? nullptr : &glass;
        m_imageRenderer->render(m_scene, m_camera, w, h, marqueePtr, wireStartPtr, wireEndPtr, wireColPtr,
                                m_hoveredNodeId, m_hoveredPortId, guidesPtr, glassPtr, &m_textController, &hosted);

        // The animated controls are foreground, so they must not be copied into Qt's panel backdrops.
        if (!movingPanels.empty()) {
            captureGlassSurfaces();
            m_imageRenderer->renderScreenSprites(movingPanels, w, h);
        }
        if(m_notificationProvider) m_imageRenderer->renderNotifications(m_notificationProvider(),float(width()),float(height()),m_glassEnabled,float(m_glassAnimationTimer.elapsed()%600000)/1000.f);
        if (movingPanels.empty()) captureGlassSurfaces();
        if(m_captureGpuFrameRequested) readGpuFrame();
        calculateFps(m_d3dDevice->endFrame(true));
        if(Debug::IdleCpu::active&&Debug::IdleCpu::frameObserver)
            Debug::IdleCpu::frameObserver(profileFrame.nsecsElapsed()/1000000.);
        if(std::any_of(glass.begin(),glass.end(),[](const auto& overlay){return overlay.shimmerStrength>0.f;}))
            if(!m_renderTimer.isActive())m_renderTimer.start();
        if(m_imageLoader.hasReadyImages()||m_imageRenderer->getNodeUiRenderer().hasDeferredWork())update();
    }
    if(m_d3dInitialized && !m_hostWindows.empty()) {
        if(!active)m_imageRenderer->getNodeUiRenderer().beginFrame(m_camera.getZoom(),float(devicePixelRatioF()));
        renderHostWindows();
    }
    // Scrolling button text animates every frame, but only the button's area of the card is
    // re-rastered and uploaded (see NodeUiRenderer::markScrollRegionsDirty).
    if(active&&m_imageRenderer&&m_imageRenderer->getNodeUiRenderer().hasScrollingText()&&!QApplication::activePopupWidget()){
        m_imageRenderer->getNodeUiRenderer().markScrollRegionsDirty();
        requestFrame();
    }
}

void CanvasWidget::update() {
    m_readerProjectionDirty=true;
    requestFrame();
}

void CanvasWidget::requestFrame() {
    // Mini-app windows keep rendering while the main window is minimized.
    if(((isVisible()&&!window()->isMinimized())||!m_hostWindows.empty())&&!m_renderTimer.isActive())m_renderTimer.start();
}

QImage CanvasWidget::captureGpuFrame() {
    m_capturedGpuFrame={};m_captureGpuFrameRequested=true;
    onRenderTick();m_captureGpuFrameRequested=false;
    return m_capturedGpuFrame;
}

void CanvasWidget::readGpuFrame() {
    Rendering::ComPtr<ID3D11Texture2D> buffer,staging;
    if(FAILED(m_d3dDevice->getSwapChain()->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))))return;
    D3D11_TEXTURE2D_DESC desc{};buffer->GetDesc(&desc);
    desc.BindFlags=desc.MiscFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(m_d3dDevice->getDevice()->CreateTexture2D(&desc,nullptr,&staging)))return;
    auto* ctx=m_d3dDevice->getContext();ctx->OMSetRenderTargets(0,nullptr,nullptr);
    ctx->CopyResource(staging.Get(),buffer.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped))) {
        m_capturedGpuFrame=QImage(static_cast<const uchar*>(mapped.pData),int(desc.Width),int(desc.Height),int(mapped.RowPitch),QImage::Format_ARGB32).copy();
        ctx->Unmap(staging.Get(),0);
    }
    auto* target=m_d3dDevice->getRenderTargetView();ctx->OMSetRenderTargets(1,&target,nullptr);
}

void CanvasWidget::applyGlassSurface(QWidget* surface, float cornerRadius) {
    if (!surface || surface->property("canvasGlassSurface").toBool()) return;
    surface->setProperty("canvasGlassSurface", true);
    surface->installEventFilter(this);
    // A glass container inside a popup moves with its window, which sends no Move to the child.
    if (auto* top = surface->window(); top != surface && top != window()) {
        top->setProperty("glassSurfaceWindow", true);
        top->installEventFilter(this);
    }
    surface->setAutoFillBackground(false);
    if (qobject_cast<QMenu*>(surface)) cornerRadius = UnifiedMenuStyle::radius;
    auto* effect = new GlassSurfaceEffect(surface, cornerRadius);
    const QPointer<CanvasWidget> canvas(this);
    effect->setBackdropRefresh([canvas] { if (canvas) canvas->onRenderTick(); });
    if (auto* panel=dynamic_cast<ToolPanelSurface*>(surface)) {
        panel->setBackdropRefresh([canvas] {if(canvas)canvas->onRenderTick();});
    }
    if (!qobject_cast<QMenu*>(surface) && !dynamic_cast<GlassPanel*>(surface) && !dynamic_cast<ToolPanelSurface*>(surface))
        surface->setGraphicsEffect(effect); // Replaces the opaque drop-shadow backing layer.
    m_glassSurfaces.emplace_back(effect);
    effect->setGlassEnabled(m_glassEnabled);
}

void CanvasWidget::refreshGlassSurface(QWidget* surface) {
    for (const auto& effect : m_glassSurfaces)
        if (effect && effect->widget == surface) {
            effect->ensureCurrentBackdrop();
            return;
        }
}

void CanvasWidget::repaintGlassSurfaces() {
    const auto surfaces=m_glassSurfaces; // repaint() may add or drop surfaces.
    for (const auto& effect : surfaces)
        if (effect && effect->widget && effect->widget->isVisible() && effect->widget->window()==window())
            effect->widget->repaint();
}

void CanvasWidget::refreshTheme() {
    if(m_isConnecting) {
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_connectingStartNodeId));
        if(node)if(const auto* port=node->findPort(m_connectingStartPortId))m_connectingColor=port->getColor();
    }
    setGlassEnabled(m_glassEnabled);update();
}

void CanvasWidget::setGlassEnabled(bool enabled) {
    m_glassEnabled = enabled;
    for (const auto& effect : m_glassSurfaces) if (effect) effect->setGlassEnabled(enabled);
    // Opaque tool panels retain the same GPU edge/capture path; only blur stops.
    update();
}

void CanvasWidget::captureGlassSurfaces() {
    PM_CPU_SCOPE("CanvasWidget::captureGlassSurfaces");

    QElapsedTimer cost; cost.start();
    m_glassReadbackBytes=0;
    // Pack only visible panel rectangles into one staging atlas, then map once.
    // Use the current presented frame so moving panels never freeze on discarded snapshots.
    std::vector<GlassCaptureRegion> regions;
    int atlasWidth = 0, atlasHeight = 0;
    for (const auto& effect : m_glassSurfaces) {
        if (!effect || !effect->widget || !effect->widget->isVisible()) continue;
        if(!m_glassEnabled && !dynamic_cast<ToolPanelSurface*>(effect->widget.data()) && !(GlassAppearance::shimmerEnabled && effect->widget->property("flatShimmer").toBool()))continue;
        const QPoint pos = mapFromGlobal(effect->widget->mapToGlobal(QPoint()));
        const QRect clipped = glassVisibleRect(this,effect->widget);
        // Surfaces in their own top-level window (popups and their glass containers).
        if (effect->widget->window() != window()) {
            effect->widget->setProperty("glassPassthrough",true);
            effect->setPassthrough(clipped.isEmpty()?QRect():clipped.translated(-pos));
            continue;
        }
        if (clipped.isEmpty()) continue;
        regions.push_back({effect, clipped, clipped.topLeft()-pos, atlasHeight});
        atlasWidth = std::max(atlasWidth, clipped.width());
        atlasHeight += clipped.height();
    }
    if (regions.empty()) return;
    Rendering::ComPtr<ID3D11Texture2D> buffer;
    if (FAILED(m_d3dDevice->getSwapChain()->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf())))) return;
    D3D11_TEXTURE2D_DESC desc{}, old{};
    buffer->GetDesc(&desc);
    desc.Width = atlasWidth; desc.Height = atlasHeight;
    if (m_glassReadback) m_glassReadback->GetDesc(&old);
    // Retain capacity while panels move/show/hide to avoid reallocations during dragging.
    if (!m_glassReadback || old.Width < desc.Width || old.Height < desc.Height || old.Format != desc.Format) {
        m_glassReadback.Reset();
        desc.BindFlags = desc.MiscFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(m_d3dDevice->getDevice()->CreateTexture2D(&desc, nullptr, &m_glassReadback))) return;
    }
    auto* ctx = m_d3dDevice->getContext();
    ctx->OMSetRenderTargets(0,nullptr,nullptr);
    for (const auto& region : regions) {
        const auto& r = region.source;
        D3D11_BOX box{UINT(r.left()), UINT(r.top()), 0, UINT(r.right()+1), UINT(r.bottom()+1), 1};
        ctx->CopySubresourceRegion(m_glassReadback.Get(),0,0,region.row,0,buffer.Get(),0,&box);
        m_glassReadbackBytes += quint64(r.width()) * r.height() * 4;
    }
    auto* target = m_d3dDevice->getRenderTargetView();
    ctx->OMSetRenderTargets(1,&target,nullptr);
    // Qt surfaces must show the same scene as this frame's GPU glass. Reading an
    // older atlas makes the scene slip beneath menus and the header during pan,
    // zoom and node movement, even when the surface geometry has not changed.
    auto* readback=m_glassReadback.Get();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT mappedResult;
    {
        PM_CPU_SCOPE("Glass::mapReadback");
        mappedResult=ctx->Map(readback,0,D3D11_MAP_READ,0,&mapped);
    }
    if(FAILED(mappedResult)) {
        Debug::IdleCpu::count("glass_readback_not_ready");
        Debug::IdleCpu::count("glass_map_error_"+QString::number(quint32(mappedResult),16));
        ctx->Flush();
        m_glassCaptureTimeMs=float(cost.nsecsElapsed())/1000000.f;
        return;
    }
    Debug::IdleCpu::count("glass_completed_readbacks");
    for (const auto& region : regions) {
        if (!region.effect || !region.effect->widget || !region.effect->widget->isVisible()) continue;
        auto* surface=region.effect->widget.data();
        const auto* pixels=static_cast<const uchar*>(mapped.pData)+region.row*mapped.RowPitch;
        const QImage image(pixels,region.source.width(),region.source.height(),int(mapped.RowPitch),QImage::Format_ARGB32);
        if (region.offset.isNull() && region.source.size()==surface->size()) region.effect->setBackdrop(image.copy());
        else {
            QImage crop(surface->size(),QImage::Format_ARGB32_Premultiplied);
            crop.fill(QColor(22,32,48));
            QPainter painter(&crop); painter.drawImage(region.offset,image); painter.end();
            region.effect->setBackdrop(crop);
        }
    }
    ctx->Unmap(readback,0);
    m_glassCaptureTimeMs = float(cost.nsecsElapsed()) / 1000000.0f;
}

Canvas::Rect CanvasWidget::glassTestRect() const {
    const float w = std::min(680.0f, std::max(1.0f, float(width()) - 32.0f));
    const float h = std::min(260.0f, std::max(1.0f, float(height()) - 32.0f));
    return {std::clamp(float(m_glassTestPosition.x()), 0.0f, std::max(0.0f, width()-w)),
            std::clamp(float(m_glassTestPosition.y()), 0.0f, std::max(0.0f, height()-h)), w, h};
}

void CanvasWidget::setGlassTestPanelVisible(bool visible) {
    m_glassTestVisible = visible;
    if (m_glassTestDragging) { m_glassTestDragging = false; unsetCursor(); }
    update();
}

// Controls of the tool panels that are sliding or collapsing, drawn over their glass (see ToolPanelSurface::beginMotion).
void CanvasWidget::addMovingToolPanels(std::vector<Rendering::HostedSprite> &sprites) {
    static std::unordered_map<const void*, std::pair<std::string, quint64>> uploaded;
    QElapsedTimer frameClock;
    frameClock.start();
    for (const auto& effect : m_glassSurfaces) {
        auto* panel = effect ? dynamic_cast<ToolPanelSurface*>(effect->widget.data()) : nullptr;
        if (!panel) continue;
        const auto found = uploaded.find(panel);
        if (!panel->paintsMotion() || !panel->parentWidget()) {
            if (found != uploaded.end()) { m_textureManager->removeTexture(found->second.first); uploaded.erase(found); }
            continue;
        }
        // Progress is read from the panel's clock here, so each presented frame shows its own moment.
        if (panel->stepMotion(frameClock)) requestFrame();
        const auto key = "tool_panel_motion_" + std::to_string(reinterpret_cast<quintptr>(panel));
        if (found == uploaded.end() || found->second.second != panel->motionSerial() || !m_textureManager->getTextureSRV(key)) {
            const auto image = panel->motionImage().convertToFormat(QImage::Format_RGBA8888);
            if (image.isNull()) continue;
            m_textureManager->createTextureRGBA(key, image.constBits(), uint32_t(image.width()), uint32_t(image.height()), false, false);
            uploaded[panel] = {key, panel->motionSerial()};
        }
        const QRect r = panel->motionRect();
        const QPoint at = mapFromGlobal(panel->parentWidget()->mapToGlobal(r.topLeft()));
        sprites.push_back({{float(at.x()), float(at.y()), float(r.width()), float(r.height())}, key, float(panel->motionOpacity())});
    }
}

std::vector<Rendering::GlassOverlay> CanvasWidget::glassOverlaysForFrame(const Rendering::HostedNodeFrame *hosted) {
    PM_CPU_SCOPE("CanvasWidget::glassOverlaysForFrame");
    const float frameTime=float(m_glassAnimationTimer.elapsed()%600000)/1000.0f;
    auto overlays = m_glassOverlays;
    std::erase_if(m_glassSurfaces, [](const auto& effect) { return effect.isNull(); });
    auto orderedSurfaces=m_glassSurfaces;
    std::stable_sort(orderedSurfaces.begin(),orderedSurfaces.end(),[](const auto& a,const auto& b){
        return (a && a->widget ? a->widget->property("glassOverlayPriority").toInt():0) <
               (b && b->widget ? b->widget->property("glassOverlayPriority").toInt():0);
    });
    for (const auto& effect : orderedSurfaces) {
        if(!m_glassEnabled && !dynamic_cast<ToolPanelSurface*>(effect->widget.data()) && !(GlassAppearance::shimmerEnabled && effect->widget && effect->widget->property("flatShimmer").toBool()))continue;
        if (!effect->widget) continue;
        // The glass follows the snapshot even when the live Qt controls are hidden.
        auto* moving=dynamic_cast<ToolPanelSurface*>(effect->widget.data());
        if(moving&&(!moving->paintsMotion()||!moving->parentWidget()))moving=nullptr;
        if(!moving && !effect->widget->isVisible())continue;
        const QRect motion=moving?QRect(mapFromGlobal(moving->parentWidget()->mapToGlobal(moving->motionRect().topLeft())),moving->motionRect().size()):QRect();
        const QPoint pos = moving?motion.topLeft():mapFromGlobal(effect->widget->mapToGlobal(QPoint()));
        const QSize size = moving?motion.size():effect->widget->size();
        Rendering::GlassOverlay glass;
        glass.rect = {float(pos.x()),float(pos.y()),float(size.width()),float(size.height())};
        const auto customRect=effect->widget->property("glassSurfaceRect").toRectF();
        if(customRect.isValid()&&!moving)glass.rect={float(pos.x()+customRect.x()),float(pos.y()+customRect.y()),float(customRect.width()),float(customRect.height())};
        const QRect visible=moving?motion.intersected(rect()):glassVisibleRect(this,effect->widget);
        if (visible.isEmpty()) continue;
        if (effect->widget->property("glassClipToParent").toBool())
            glass.clipRect={float(visible.x()),float(visible.y()),float(visible.width()),float(visible.height())};
        glass.cornerRadius = effect->cornerRadius;
        glass.topColor = {0.12f,0.19f,0.29f,0.38f};
        glass.bottomColor = {0.05f,0.09f,0.16f,0.48f};
        glass.borderColor = {0.65f,0.78f,0.95f,0.24f};
        glass.topSpecular = 0.08f;
        if (effect->widget->property("glassBorderless").toBool()) {
            glass.borderColor.w = 0.0f;
            glass.topSpecular = 0.0f;
        }
        glass.blurRadius = 18.0f;
        if(effect->widget->property("testPanelGlass").toBool())
            glass=Rendering::testPanelGlass(glass.rect,effect->cornerRadius,float(m_glassAnimationTimer.elapsed()%600000)/1000.0f);
        if(moving) {
            if(moving->motionOpacity()<=0.01)continue;
            glass.opacity=float(moving->motionOpacity());
        }
        overlays.push_back(glass);
    }
    // Dock target panels share the tool panels' material, border and glass/flat setting.
    if (hosted) for (const auto& panel : hosted->glassPanels) {
        Rendering::GlassOverlay glass;
        glass.rect = panel.rect;
        glass.cornerRadius = panel.radius;
        glass.opacity = panel.opacity;
        glass.topColor = {0.12f,0.19f,0.29f,0.38f};
        glass.bottomColor = {0.05f,0.09f,0.16f,0.48f};
        glass.borderColor = {0.65f,0.78f,0.95f,0.24f};
        glass.blurRadius = 18.0f;
        overlays.push_back(glass);
    }
    if (m_glassTestVisible) {
        overlays.push_back(Rendering::testPanelGlass(glassTestRect(),24.0f,
            float(m_glassAnimationTimer.elapsed()%600000)/1000.0f));
    }
    for(auto& glass:overlays) {
        const auto& color=GlassAppearance::borderColor;
        glass.borderColor.x=float(color.redF());glass.borderColor.y=float(color.greenF());glass.borderColor.z=float(color.blueF());
        if(!GlassAppearance::borderEnabled)glass.borderColor.w=0.0f;
        glass.topSpecular=0.0f;
        glass.timeSeconds=frameTime;
        glass.shimmerStrength=GlassAppearance::shimmerEnabled?0.12f:0.0f;
    }
    if (!m_glassEnabled) for (auto& glass : overlays) {
        glass.topColor={28.f/255,40.f/255,58.f/255,1.f};glass.bottomColor={15.f/255,23.f/255,37.f/255,1.f};
        glass.blurRadius = glass.topSpecular = 0.0f; // the shared shimmer stays available on flat and gradient panels
        if(GlassAppearance::flatPanels) { // Flat style: one solid tone, no gradient
            const auto flat=GlassAppearance::flatPanelColor();
            glass.topColor=glass.bottomColor={float(flat.redF()),float(flat.greenF()),float(flat.blueF()),1.f};
        }
    }
    return overlays;
}

void CanvasWidget::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    update();
}

bool CanvasWidget::eventFilter(QObject* watched,QEvent* event) {
    if(event->type()==QEvent::Move && watched->property("glassSurfaceWindow").toBool()) {
        onRenderTick(); // Redraw the live glass under the moved popup now, not on the next timer tick.
        return QWidget::eventFilter(watched,event);
    }
    if(watched->property("canvasGlassSurface").toBool()) {
        auto* toolPanel=dynamic_cast<ToolPanelSurface*>(watched);
        switch(event->type()) {
        case QEvent::Paint:
            if(!toolPanel || (!toolPanel->isSnapshotting() && !toolPanel->inMotion()))
                refreshGlassSurface(qobject_cast<QWidget*>(watched));
            break;
        case QEvent::Hide:
            for (const auto& effect : m_glassSurfaces)
                if (effect && effect->widget == watched) effect->setBackdrop({});
            update();break;
        case QEvent::Move:case QEvent::Resize:
            // Native popup movement need not trigger a Qt paint immediately.
            // Replace its crop now instead of carrying it to the next timer tick.
            // A tool panel may be moving offscreen or returning alongside another panel.
            // Refresh its crop on paint after the whole layout change has completed.
            if(!toolPanel)refreshGlassSurface(qobject_cast<QWidget*>(watched));
            update();break;
        case QEvent::Show:
            update();break;
        default:break;
        }
    }
    return QWidget::eventFilter(watched,event);
}

void CanvasWidget::calculateFps(bool presented) {
    if(presented)Debug::IdleCpu::count("presented_frames");
    if(presented){m_lastPresentedTime=m_frameTimer.nsecsElapsed();m_idleStatsTimer.start();}
    if (m_presentedFrames.record(m_frameTimer.nsecsElapsed(),presented)) {
        m_currentFps = m_presentedFrames.fps;
        m_currentFrameTimeMs = m_presentedFrames.averageMs;
        m_lastWorstFrameMs = m_presentedFrames.worstMs;
        emit frameStatsChanged(m_currentFps, m_currentFrameTimeMs);
    }
}

void CanvasWidget::toggleDebugOverlay() {
    m_perfOverlay.toggleVisible();
}

} // namespace UI
