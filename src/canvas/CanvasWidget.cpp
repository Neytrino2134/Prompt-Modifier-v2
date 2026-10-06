#include "../app/PromptLibraryDialog.h"
#include "../services/FrameExport.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "CanvasWidget.h"
#include "NodeFactory.h"
#include "EditorCanvasPaging.h"
#include "../commands/EntityCommands.h"
#include "../commands/EditorSettingsCommand.h"
#include "../commands/BatchPrepareSettingsCommand.h"
#include "../commands/EditNodeTextCommand.h"
#include "../commands/ConnectionCommands.h"
#include "../debug/BenchmarkGenerator.h"
#include "../app/NodeInspectorDialog.h"
#include "../app/ImageEditorSettingsDialog.h"
#include "../app/ImageViewerModal.h"
#include "../app/ImageEditorModal.h"
#include "../app/ThreeDViewerModal.h"
#include "../app/ComfyWorkflowModal.h"
#include "../app/StyledTooltip.h"
#include "../app/Application.h"
#include "../app/MainWindow.h"
#include "../services/AudioService.h"
#include "../services/GeminiChatService.h"
#include "../services/PromptLibrary.h"
#include "../services/TripoClient.h"
#include "../services/GlbModelLoader.h"
#include "../core/chat/ChatNodeState.h"
#include "../core/text/TextNodeStates.h"
#include "../core/sequence/SequenceNodeStates.h"
#include "../core/batch/BatchPrepareNodeState.h"
#include "../services/Batch3DExecutionService.h"
#include "../serialization/SceneSerializer.h"
#include <QFileDialog>
#include <QBuffer>
#include <QMimeData>
#include <QClipboard>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#endif

#include <QMenu>
#include <QMouseEvent>
#include <QMessageBox>
#include <cmath>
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
#include <QDesktopServices>
#include <QDrag>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QPointer>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <cmath>
#include <iostream>
#include <QPlainTextEdit>
#include "../services/GeminiClient.h"
#include "../services/BatchImageService.h"
#include "../services/ImageEditorPlan.h"
#include "../services/ImageInputService.h"
#include "../services/ComfyWorkflow.h"
#include "../services/ImageExecutionService.h"
#include "../services/GraphExecutionEngine.h"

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

void CanvasWidget::startInNodeTextEdit(
    const std::shared_ptr<Canvas::NodeEntity>& node,
    const std::string& fieldKey,
    const QPointF& clickPosInNode
) {
    if (!node || node->isCollapsed()) return;
    m_textController.startEditing(m_scene, node->getId(), fieldKey, clickPosInNode);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::finishInNodeTextEdit() {
    if (m_textController.isActive()) {
        auto nid = m_textController.getActiveNodeId();
        m_textController.finishEditing(m_scene);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(nid);
        update();
    }
}

void CanvasWidget::startInlineTextEdit(const std::shared_ptr<Canvas::NodeEntity>& node) {
    startInNodeTextEdit(node, "content");
}

void CanvasWidget::finishInlineTextEdit() {
    finishInNodeTextEdit();
}

void CanvasWidget::inputMethodEvent(QInputMethodEvent* event) {
    if (m_textController.handleInputMethod(m_scene, event)) {
        event->accept();
        return;
    }
    QWidget::inputMethodEvent(event);
}

QVariant CanvasWidget::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (m_textController.isActive()) {
        const auto* session = m_textController.getSession();
        if (session) {
            if (query == Qt::ImCursorRectangle) {
                auto ent = m_scene.getEntity(session->nodeId);
                if (ent) {
                    QRectF cr = session->doc.cursorRect(session->cursorPosition);
                    float nodeWorldX = ent->getBounds().x + session->spec.innerRect().left() + cr.left();
                    float nodeWorldY = ent->getBounds().y + session->spec.innerRect().top() + cr.top() - session->scrollY;
                    Canvas::Point2D screenPos = m_camera.worldToScreen(nodeWorldX, nodeWorldY, width(), height());
                    float scaledW = std::max(2.0f, static_cast<float>(cr.width()) * m_camera.getZoom());
                    float scaledH = std::max(14.0f, static_cast<float>(cr.height()) * m_camera.getZoom());
                    return QRectF(screenPos.x, screenPos.y, scaledW, scaledH);
                }
            } else if (query == Qt::ImSurroundingText) {
                return session->doc.toPlainText();
            } else if (query == Qt::ImCursorPosition) {
                return session->cursorPosition;
            } else if (query == Qt::ImAnchorPosition) {
                return session->anchorPosition;
            }
        }
    }
    return QWidget::inputMethodQuery(query);
}

struct ImageModelDef {
    QString id;
    QString label;
};

static const std::vector<ImageModelDef> s_allImageModels = {
    { "imagen-4.0-generate-001", "Imagen 4.0 (Quality)" },
    { "imagen-4.0-ultra-generate-preview-06-06", "Imagen 4.0 Ultra (Preview)" },
    { "imagen-3.0-generate-002", "Imagen 3.0" },
    { "gemini-3-pro-image-preview", "Gemini 3.0 Pro Image (Nano Banana Pro)" },
    { "gemini-3.1-flash-image", "Gemini 3.1 Flash Image (Nano Banana 2)" },
    { "gemini-3.1-flash-image-preview", "Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)" },
    { "gemini-2.5-flash-image", "Gemini 2.5 Flash Image (Nano Banana)" },
    { "gpt-image-2.5-flare", "GPT-Image-2.5 Flare (Fast / Primary)" },
    { "gpt-image-2.5-sunburst", "GPT-Image-2.5 Sunburst (High Precision / Edits)" }
};

void CanvasWidget::showModelSelectionMenu(const std::shared_ptr<Canvas::NodeEntity>& node, const QPoint& screenPos) {
    if (!node) return;
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu {"
        "  background-color: #0f172a;"
        "  color: #f8fafc;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 4px;"
        "  font-size: 13px;"
        "}"
        "QMenu::item {"
        "  padding: 6px 20px 6px 12px;"
        "  border-radius: 4px;"
        "  margin: 1px 2px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "}"
    );

    std::string curModel = node->getModel();
    if (curModel.empty()) curModel = "gemini-2.5-flash-image";

    for (const auto& m : s_allImageModels) {
        QAction* act = menu.addAction(m.label);
        act->setCheckable(true);
        if (m.id.toStdString() == curModel) {
            act->setChecked(true);
        }
        QString mid = m.id;
        QString mlabel = m.label;
        connect(act, &QAction::triggered, this, [this, node, mid, mlabel]() {
            node->setModel(mid.toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected model: " + mlabel);
        });
    }

    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showAspectRatioMenu(const std::shared_ptr<Canvas::NodeEntity>& node, const QPoint& screenPos) {
    if (!node) return;
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu {"
        "  background-color: #0f172a;"
        "  color: #f8fafc;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 4px;"
        "  font-size: 13px;"
        "}"
        "QMenu::item {"
        "  padding: 6px 20px 6px 12px;"
        "  border-radius: 4px;"
        "  margin: 1px 2px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "}"
    );

    QStringList ratios = { "1:1", "16:9", "9:16", "4:3", "3:4" };
    std::string curRatio = node->getAspectRatio();
    if (curRatio.empty()) curRatio = "1:1";

    for (const auto& r : ratios) {
        QAction* act = menu.addAction(r);
        act->setCheckable(true);
        if (r.toStdString() == curRatio) {
            act->setChecked(true);
        }
        connect(act, &QAction::triggered, this, [this, node, r]() {
            node->setAspectRatio(r.toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Aspect Ratio: " + r);
        });
    }

    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showQualityMenu(const std::shared_ptr<Canvas::NodeEntity>& node, const QPoint& screenPos) {
    if (!node) return;
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu {"
        "  background-color: #0f172a;"
        "  color: #f8fafc;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 4px;"
        "  font-size: 13px;"
        "}"
        "QMenu::item {"
        "  padding: 6px 20px 6px 12px;"
        "  border-radius: 4px;"
        "  margin: 1px 2px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "}"
    );

    QStringList qualities = { "Low", "Standard", "High", "Ultra" };
    std::string curQ = node->getQuality();
    if (curQ.empty()) curQ = "high";

    for (const auto& q : qualities) {
        QAction* act = menu.addAction(q);
        act->setCheckable(true);
        if (q.toLower().toStdString() == curQ) {
            act->setChecked(true);
        }
        connect(act, &QAction::triggered, this, [this, node, q]() {
            node->setQuality(q.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Quality: " + q);
        });
    }

    menu.addSeparator();
    QMenu* fmtSub = menu.addMenu("Output Format");
    fmtSub->setStyleSheet(menu.styleSheet());
    QStringList fmts = { "PNG", "JPEG", "WebP" };
    std::string curF = node->getOutputFormat();
    if (curF.empty()) curF = "png";
    for (const auto& f : fmts) {
        QAction* fact = fmtSub->addAction(f);
        fact->setCheckable(true);
        if (f.toLower().toStdString() == curF) fact->setChecked(true);
        connect(fact, &QAction::triggered, this, [this, node, f]() {
            node->setOutputFormat(f.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Output Format: " + f);
        });
    }

    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showFormatMenu(const std::shared_ptr<Canvas::NodeEntity>& node, const QPoint& screenPos) {
    if (!node) return;
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #0f172a; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 4px; font-size: 13px; }"
        "QMenu::item { padding: 6px 20px 6px 12px; border-radius: 4px; margin: 1px 2px; }"
        "QMenu::item:selected { background-color: #0284c7; color: #ffffff; }"
    );
    QStringList fmts = { "PNG", "JPEG", "WebP" };
    std::string curF = node->getOutputFormat();
    if (curF.empty()) curF = "png";
    for (const auto& f : fmts) {
        QAction* fact = menu.addAction(f);
        fact->setCheckable(true);
        if (f.toLower().toStdString() == curF) fact->setChecked(true);
        connect(fact, &QAction::triggered, this, [this, node, f]() {
            node->setOutputFormat(f.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Output Format: " + f);
        });
    }
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::expandImageOutputRatio(const std::shared_ptr<Canvas::NodeEntity>& node, const QString& targetRatio) {
    if (!node) return;
    node->setAspectRatio(targetRatio.toStdString());
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(QString("Aspect ratio expanded to %1").arg(targetRatio));
}

void CanvasWidget::sendImageInputSingleCropToNote(const std::shared_ptr<Canvas::NodeEntity>& node) {
    sendImageInputToNote(node,1);
}
void CanvasWidget::sendImageInputFramesToNote(const std::shared_ptr<Canvas::NodeEntity>& node) {
    sendImageInputToNote(node,2);
}
void CanvasWidget::sendImageInputToNote(const std::shared_ptr<Canvas::NodeEntity>& node,int mode) {
    if(!node)return;
    auto config=*node;config.setImageInputMode(mode);
    const auto result=Services::ImageInputService::prepare(config,QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/input-assets");
    if(!result.error.isEmpty()){emit statusMessageChanged(result.error);return;}
    auto note=Canvas::NodeFactory::createNoteNode(m_scene.generateId(),node->getBounds().x+node->getBounds().width+40,node->getBounds().y);
    Core::Text::NoteNodeState state;state.text="Images from "+node->getTitle();state.activeTab="reference";
    for(const auto& frame:result.frames){Core::Text::NoteReferenceItem item;item.id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();item.image=frame.path.toStdString();item.caption=QString("Frame #%1").arg(frame.frame).toStdString();state.references.push_back(item);}
    state.saveToNode(*note);m_scene.addEntity(note);m_scene.select(note->getId());update();
    emit statusMessageChanged(QString("Sent %1 original-resolution images to Note").arg(result.frames.size()));
}

void CanvasWidget::generateImageForNode(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    if (m_textController.isActive()) {
        m_textController.flushToNode(m_scene);
    }
    if (node->isGenerating()) {
        const auto ids = QString::fromStdString(node->getProperty("active_task_ids", "")).split(';', Qt::SkipEmptyParts);
        for (const auto& id : ids) Services::GenerationQueue::instance().cancel(id);
        node->setGenerating(false);
        node->setProperty("active_task_ids", "");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Cancelled image generation");
        return;
    }

    // Find upstream prompt or own prompt / custom prompt
    QString prompt;
    for (const auto& [cid, conn] : m_scene.getAllConnections()) {
        if (conn->getToNodeId() == node->getId()) {
            auto srcEntity = m_scene.getEntity(conn->getFromNodeId());
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEntity);
            if (srcNode && !srcNode->getContentText().empty()) {
                prompt = QString::fromStdString(srcNode->getContentText());
                break;
            }
        }
    }
    if (prompt.isEmpty() && !node->getCustomPrompt().empty()) {
        prompt = QString::fromStdString(node->getCustomPrompt());
    }
    if (prompt.isEmpty() && !node->getContentText().empty()) {
        prompt = QString::fromStdString(node->getContentText());
    }
    if (prompt.isEmpty()) {
        prompt = "cyberpunk samurai with glowing katana, neon city rain reflections, 8k resolution, cinematic lighting";
    }

    node->setGenerating(true);
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Generating image with model " + QString::fromStdString(node->getModel()) + "...");

    QString model = QString::fromStdString(node->getModel().empty() ? "gemini-2.5-flash-image" : node->getModel());
    QString ar = QString::fromStdString(node->getAspectRatio().empty() ? "1:1" : node->getAspectRatio());
    QString res = QString::fromStdString(node->getResolution().empty() ? "1K" : node->getResolution());

    const auto origin = m_documentId, token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token", token.toStdString());
    Services::ImageRequest request;
    request.prompt = prompt;
    request.model = model;
    request.aspectRatio = ar;
    request.resolution = res;
    request.provider = QString::fromStdString(node->getProperty("provider", "gemini"));
    request.quality = QString::fromStdString(node->getQuality());
    request.outputFormat = QString::fromStdString(node->getOutputFormat());
    request.owner = origin + ":" + QString::number(node->getId());
    request.nodeTitle = QString::fromStdString(node->getTitle());
    request.generationToken = token;
    if(request.provider=="comfy-local") {
        QString error;
        if(!Services::ComfyWorkflow::prepareNode(&request,*node,&error)) {
            node->setGenerating(false);node->setProperty("active_task_ids","");
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
            emit statusMessageChanged(error);return;
        }
    }
    const auto taskId = Services::ImageExecutionService::instance().submit(request,
        [guard = QPointer<CanvasWidget>(this), node, origin, token](bool success, const QString& savedPath, const QString& errorMsg) {
            if (QString::fromStdString(node->getProperty("generation_token", "")) != token) return;
            node->setProperty("active_task_ids", "");
            if (guard && success) emit guard->imageResultReady(origin, node->getId(), 0, savedPath, token);
            if (!guard || guard->m_scene.getEntity(node->getId()) != node) { node->setGenerating(false); return; }
            auto* self = guard.data();
            node->setGenerating(false);
            if (success && !savedPath.isEmpty()) {
                node->setImagePathA(savedPath.toStdString());
                node->setOutputImagePath(savedPath.toStdString());
                node->addHistoryOutput(savedPath.toStdString());
                emit self->statusMessageChanged("Image generated successfully!");
            } else {
                emit self->statusMessageChanged("Image generation failed: " + errorMsg);
            }
            node->markDirty();
            self->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            self->update();
        }
    );
    node->setProperty("active_task_ids", taskId.toStdString());
}

void CanvasWidget::generateImageEditorForNode(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if(!node) return;
    if (m_textController.isActive()) {
        m_textController.flushToNode(m_scene);
    }
    auto& queue=Services::GenerationQueue::instance();
    if(node->isGenerating()) {
        const auto batch=QString::fromStdString(node->getProperty("active_batch_id",""));
        if(!batch.isEmpty()) { Services::BatchImageService::instance().cancel(batch); return; }
        const auto ids=QString::fromStdString(node->getProperty("active_task_ids", "")).split(';',Qt::SkipEmptyParts);
        for(const auto& id:ids) queue.cancel(id);
        return;
    }
    Services::EditorInputs gathered; auto& imagesA=gathered.imagesA; auto& imagesB=gathered.imagesB;
    std::vector<std::shared_ptr<Canvas::ConnectionEntity>> inputs;
    for(const auto& [id,c]:m_scene.getAllConnections()) if(c && c->getToNodeId()==node->getId()) inputs.push_back(c);
    std::sort(inputs.begin(),inputs.end(),[](const auto& a,const auto& b){ return a->getId()<b->getId(); });
    for(const auto& c:inputs) {
        auto source=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
        if(!source) continue;
        if(c->getDataType()==Canvas::PortDataType::Text || c->getDataType()==Canvas::PortDataType::Prompt) {
            const QString text=QString::fromStdString(source->getContentText());
            Services::ImageEditorPlan::addPromptInput(gathered,text);
        } else if(c->getDataType()==Canvas::PortDataType::Image) {
            QStringList paths;
            if(source->getKind()==Canvas::NodeKind::ImageEditor) for(const auto& p:source->getEditorOutputImages()) paths<<QString::fromStdString(p);
            if(paths.isEmpty()) for(const auto& p:source->getGeneratedSlicePaths()) paths<<QString::fromStdString(p);
            if(paths.isEmpty()) paths<<QString::fromStdString(source->getOutputImagePath().empty()?source->getImagePathA():source->getOutputImagePath());
            auto& dest=c->getToPortId()=="in_image_b"?imagesB:imagesA;
            for(const auto& p:paths) if(c->getToPortId()!="in_image_b" || !p.isEmpty()) dest<<p;
        }
    }
    const auto plan=Services::ImageEditorPlan::build(*node,std::move(gathered),m_documentId);
    if(!plan.error.isEmpty()) {emit statusMessageChanged(plan.error);return;}
    const auto& frames=plan.frames;
    if(node->isBatchApiMode()) {
        QVector<Services::BatchImageItem> items;
        for(const auto& frame:frames) { Services::BatchImageItem item;item.key=QString("frame-%1").arg(frame.index);item.frame=frame.index;item.request=frame.request;items.push_back(item); }
        auto& service=Services::BatchImageService::instance();
        const QString origin=m_documentId,token=QUuid::createUuid().toString(QUuid::WithoutBraces);
        node->setProperty("generation_token",token.toStdString());
        const auto id=service.submit(items,QString::fromStdString(node->getTitle()),origin,node->getId(),token);
        node->setGenerating(true);node->setProperty("active_batch_id",id.toStdString());
        QPointer<CanvasWidget> guard(this);
        auto connection=std::make_shared<QMetaObject::Connection>();
        *connection=connect(&service,&Services::BatchImageService::itemFinished,this,[guard,node,id,origin,token](const QString& job,int frame,const QString& path,const QString& error) {
            if(job!=id) return;
            if(guard && !path.isEmpty()) emit guard->imageResultReady(origin,node->getId(),frame,path,token);
            if(!path.isEmpty()) { auto outputs=node->getEditorOutputImages();if(frame>=int(outputs.size())) outputs.resize(frame+1);outputs[frame]=path.toStdString();node->setEditorOutputImages(outputs);node->setOutputImagePath(path.toStdString()); }
            node->setProperty("frame_error_"+std::to_string(frame),error.toStdString());node->markDirty();
            if(guard && guard->m_scene.getEntity(node->getId())==node) { guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());guard->update(); }
        });
        auto finishConnection=std::make_shared<QMetaObject::Connection>();
        *finishConnection=connect(&service,&Services::BatchImageService::jobFinished,this,[guard,node,id,connection,finishConnection](const QString& job,bool ok) {
            if(job!=id) return; QObject::disconnect(*connection);QObject::disconnect(*finishConnection);
            node->setGenerating(false);node->setProperty("active_batch_id","");
            if(guard) { guard->update();emit guard->statusMessageChanged(ok?"Batch images ready.":"Batch failed; see Task Queue / Batch Jobs."); }
        });
        update(); return;
    }
    const QString origin=m_documentId, token=QUuid::createUuid().toString(QUuid::WithoutBraces);
    node->setProperty("generation_token",token.toStdString());
    node->setGenerating(true);
    QPointer<CanvasWidget> guard(this);
    for(const auto& frame:frames)node->setProperty("frame_status_"+std::to_string(frame.index),"queued");
    const auto ids=Services::ImageExecutionService::instance().submitFrames(frames,token,
            [guard,node,origin,token](int index,bool ok,const QString& path,const QString& error) {
                if(QString::fromStdString(node->getProperty("generation_token",""))!=token)return;
                node->setProperty("frame_status_"+std::to_string(index),ok?"done":(error=="Cancelled"?"cancelled":"failed"));
                node->setProperty("frame_error_"+std::to_string(index),error.toStdString());
                if(ok) {
                    auto outputs=node->getEditorOutputImages(); if(index>=int(outputs.size())) outputs.resize(index+1);
                    outputs[index]=path.toStdString(); node->setEditorOutputImages(outputs);
                    node->setOutputImagePath(path.toStdString()); node->addHistoryOutput(path.toStdString());
                }
                node->markDirty();
                if(guard && ok) emit guard->imageResultReady(origin,node->getId(),index,path,token);
                if(!guard || guard->m_scene.getEntity(node->getId())!=node) return;
                guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId()); guard->update();
            },[guard,node,token](const Services::FrameRunSummary& summary) {
                if(QString::fromStdString(node->getProperty("generation_token",""))!=token)return;
                node->setGenerating(false);node->setProperty("active_task_ids","");node->markDirty();
                if(guard && guard->m_scene.getEntity(node->getId())==node){guard->m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());guard->update();emit guard->statusMessageChanged(QString("Editor finished: %1 failed or cancelled.").arg(summary.failed+summary.cancelled));}
            });
    node->setProperty("active_task_ids",ids.join(';').toStdString());
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId()); update();
}
void CanvasWidget::executeChainForNode(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    finishInNodeTextEdit();
    emit statusMessageChanged("Executing AI chain...");
    Services::GraphExecutionEngine::instance().executeGraph(
        m_scene,
        [guard=QPointer<CanvasWidget>(this)](bool success, const QString& message) {
            if(!guard)return;
            emit guard->statusMessageChanged(success ? "Chain execution finished" : "Chain failed: " + message);
            guard->update();
        }, m_documentId,node->getId()
    );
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

static float distanceToSegment(const Canvas::Point2D& p, const Canvas::Point2D& a, const Canvas::Point2D& b) {
    float l2 = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
    if (l2 < 1e-6f) {
        float dx = p.x - a.x;
        float dy = p.y - a.y;
        return std::sqrt(dx * dx + dy * dy);
    }
    float t = std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / l2, 0.0f, 1.0f);
    Canvas::Point2D proj{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
    float dx = p.x - proj.x;
    float dy = p.y - proj.y;
    return std::sqrt(dx * dx + dy * dy);
}

std::shared_ptr<Canvas::ConnectionEntity> CanvasWidget::hitTestConnection(const Canvas::Point2D& worldPos, float hitThreshold) const {
    std::shared_ptr<Canvas::ConnectionEntity> bestConn = nullptr;
    float minDistance = hitThreshold;

    for (const auto& [cid, conn] : m_scene.getAllConnections()) {
        auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getFromNodeId()));
        auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getToNodeId()));
        if (!fromNode || !toNode) continue;

        Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
        Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());

        // Fast bounding box check
        Canvas::Rect connBounds{
            std::min(p0.x, p3.x) - hitThreshold - 20.0f,
            std::min(p0.y, p3.y) - hitThreshold - 20.0f,
            std::abs(p3.x - p0.x) + (hitThreshold + 20.0f) * 2.0f,
            std::abs(p3.y - p0.y) + (hitThreshold + 20.0f) * 2.0f
        };
        if (!connBounds.contains(worldPos.x, worldPos.y)) continue;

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
                if (segDist < d) d = segDist;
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
                    u*u*u * p0.x + 3.0f*u*u*t * p1.x + 3.0f*u*t*t * p2.x + t*t*t * p3.x,
                    u*u*u * p0.y + 3.0f*u*u*t * p1.y + 3.0f*u*t*t * p2.y + t*t*t * p3.y
                };
                float segDist = distanceToSegment(worldPos, prevPt, pt);
                if (segDist < d) d = segDist;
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

void CanvasWidget::setActiveTool(CanvasTool tool) {
    if (m_currentTool == tool) return;

    if (m_currentTool == CanvasTool::Cutter && tool != CanvasTool::Cutter) {
        if (m_hoveredConnectionId != 0) {
            for (const auto& [cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(false);
            }
            m_hoveredConnectionId = 0;
        }
    }

    m_currentTool = tool;

    if (tool == CanvasTool::Cutter) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Selection) {
        setCursor(Qt::CrossCursor);
    } else if (tool == CanvasTool::Reroute) {
        setCursor(Qt::PointingHandCursor);
    } else if (tool == CanvasTool::DollyZoom) {
        setCursor(Qt::SizeHorCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }

    emit toolChanged(tool);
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

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    StyledTooltip::hideTooltip();
    m_lastMousePos = event->pos();
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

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
        auto batch=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.hitTest(worldPos.x,worldPos.y));
        if(batch && batch->getKind()==Canvas::NodeKind::BatchPrepare){showBatchPrepareMenu(batch,event->globalPosition().toPoint());return;}
        showContextMenu(event->pos(), worldPos);
        return;
    }

    // 2. Space / Alt or Middle Mouse Button -> Pan
    if (event->button() == Qt::MiddleButton || m_isSpacePanning || (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier))) {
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
                m_commandHistory.executeCommand(std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, hitConn));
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
        for (const auto& ent : m_scene.getAllEntities()) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent.second);
            if (node && !node->isCollapsed() && node->getKind() != Canvas::NodeKind::RerouteDot) {
                float rx = node->getBounds().x + node->getBounds().width;
                float ry = node->getBounds().y + node->getBounds().height;
                if (worldPos.x >= rx - 18.0f && worldPos.x <= rx + 6.0f &&
                    worldPos.y >= ry - 18.0f && worldPos.y <= ry + 6.0f) {
                    m_isResizingNode = true;
                    m_resizingNodeId = node->getId();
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
        for (const auto& ent : nearby) {
            auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (node && !node->isCollapsed()) {
                const auto* hitPort = node->hitTestPort(worldPos.x, worldPos.y, 18.0f);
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
                        for (const auto& [cid, conn] : m_scene.getAllConnections()) {
                            if (conn->getToNodeId() == node->getId() && conn->getToPortId() == hitPort->id) {
                                connToDisconnect = conn;
                                break;
                            }
                        }

                        if (connToDisconnect) {
                            Canvas::EntityId fromNodeId = connToDisconnect->getFromNodeId();
                            std::string fromPortId = connToDisconnect->getFromPortId();
                            auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(fromNodeId));

                            // Disconnect the wire and re-route dragging from its source output port
                            m_commandHistory.executeCommand(std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, connToDisconnect));
                            Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
                            emit statusMessageChanged("Disconnected wire from " + QString::fromStdString(hitPort->id));

                            if (fromNode) {
                                const auto* fromPort = fromNode->findPort(fromPortId);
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

                // 1. Header Controls & Dragging (localY <= hdrH)
                if (localY <= hdrH) {
                    finishInNodeTextEdit();
                    float chevCx = 21.0f;
                    float pinCx = 43.0f;
                    float rightMargin = 22.0f;

                    // Left side: Collapse Chevron
                    if (std::abs(localX - chevCx) <= 10.0f) {
                        hitNode->setCollapsed(!hitNode->isCollapsed());
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged(hitNode->isCollapsed() ? "Node collapsed" : "Node expanded");
                        return;
                    }
                    // Left side: Pin Button
                    if (std::abs(localX - pinCx) <= 10.0f) {
                        hitNode->setPinned(!hitNode->isPinned());
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged(hitNode->isPinned() ? "Node pinned to top" : "Node unpinned");
                        return;
                    }

                    // Header Status Pills for ImageEditor (Auto-insert, Download)
                    if (hitNode->getKind() == Canvas::NodeKind::ImageEditor && nw > 600.0f) {
                        float pillY = (hdrH - 22.0f) * 0.5f;
                        float pillH = 22.0f;
                        float titleX = pinCx + 18.0f;
                        float pill1X = titleX + 145.0f;
                        float pill1W = 155.0f;
                        float pill3X = pill1X + pill1W + 8.0f + 90.0f + 8.0f;
                        float pill3W = 96.0f;

                        if (localY >= pillY && localY <= pillY + pillH) {
                            if (localX >= pill1X && localX <= pill1X + pill1W) {
                                hitNode->setAutoInsertIntoNode(!hitNode->isAutoInsertIntoNode());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged(hitNode->isAutoInsertIntoNode() ? "Auto-insert into node: ON" : "Auto-insert into node: OFF");
                                return;
                            } else if (localX >= pill3X && localX <= pill3X + pill3W) {
                                exportEditorImages(hitNode, true);
                                return;
                            }
                        }
                    }

                    // Right side: 10 Action Buttons (20px pitch)
                    for (int i = 0; i < 10; ++i) {
                        float btnCx = nw - rightMargin - (i * 20.0f);
                        if (std::abs(localX - btnCx) <= 10.0f) {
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

                    // Clicking on header drag area -> initiate dragging
                    m_isDraggingEntities = true;
                    m_dragStartWorldPos = worldPos;
                    m_draggingInitialPositions.clear();

                    auto selected = m_scene.getSelectedEntities();
                    for (const auto& sEnt : selected) {
                        m_draggingInitialPositions.push_back({
                            sEnt->getId(),
                            Canvas::Point2D{sEnt->getBounds().x, sEnt->getBounds().y}
                        });
                    }
                    return;
                }

                // 2. Node Body Interactions (localY > hdrH)
                // Check floating image action pill buttons
                if (hitNode->isImageAreaHovered() && hitNode->getHoveredImageActionBtn() >= 0) {
                    int btn = hitNode->getHoveredImageActionBtn();
                    std::string imgPath = !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
                    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                        if (btn == 0) { // Download / Save
                            QString defName = QFileInfo(QString::fromStdString(imgPath)).fileName();
                            QString savePath = QFileDialog::getSaveFileName(this, "Save Image", defName, "Images (*.png *.jpg *.webp *.bmp);;All Files (*.*)");
                            if (!savePath.isEmpty()) {
                                if (QFile::exists(savePath)) QFile::remove(savePath);
                                if (QFile::copy(QString::fromStdString(imgPath), savePath)) {
                                    emit statusMessageChanged(QString("Saved image to: %1").arg(savePath));
                                } else {
                                    emit statusMessageChanged("Failed to save image");
                                }
                            }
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
                std::string currImg = !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
                if (!currImg.empty() && QFile::exists(QString::fromStdString(currImg))) {
                    m_dragImageStartPos = event->pos();
                    m_dragImageCandidateNodeId = hitNode->getId();
                }

                if (hitNode->getKind() == Canvas::NodeKind::TextInput) {
                    float contentW = nw - 20.0f;
                    float btnW = 24.0f;
                    float btnGap = 4.0f;
                    float rightButtonsW = 3 * btnW + 2 * btnGap;
                    float libW = std::max(80.0f, contentW - rightButtonsW - 8.0f);
                    float libH = 26.0f;

                    if (localY >= hdrH + 6.0f && localY <= hdrH + 6.0f + libH) {
                        // 1. Library Dropdown Button (left)
                        if (localX >= 10.0f && localX <= 10.0f + libW) {
                            showLibraryDropdownMenu(hitNode, event->pos());
                            return;
                        }

                        // 2. Right Action Buttons: [+] [🗘] [🎤]
                        float btnStartX = 10.0f + contentW - rightButtonsW;
                        // (1) [+] Add to Library
                        if (localX >= btnStartX && localX <= btnStartX + btnW) {
                            openPromptLibrary(hitNode);
                            return;
                        }
                        // (2) [🗘] Shuffle / Random Keyword
                        float randX = btnStartX + btnW + btnGap;
                        if (localX >= randX && localX <= randX + btnW) {
                            static const std::vector<std::string> keywords = {
                                "cyberpunk samurai", "neon city rain reflections", "8k resolution", "cinematic lighting",
                                "octane render", "photorealistic", "volumetric fog", "dramatic lighting", "hyperdetailed",
                                "unreal engine 5", "concept art", "matte painting", "masterpiece"
                            };
                            static size_t kwIdx = 0;
                            std::string kw = keywords[kwIdx % keywords.size()];
                            kwIdx++;

                            std::string cur = hitNode->getContentText();
                            if (!cur.empty()) cur += ", ";
                            cur += kw;
                            hitNode->setContentText(cur);
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged("Added creative keyword: " + QString::fromStdString(kw));
                            return;
                        }
                        // (3) [🎤] Dictate / Mic
                        float micX = randX + btnW + btnGap;
                        if (localX >= micX && localX <= micX + btnW) {
                            emit statusMessageChanged("Dictation recording started...");
                            return;
                        }
                    } else {
                        // Single click on Text Area -> Start in-node text editing!
                        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
                        return;
                    }
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
                    float nh = hitNode->getBounds().height;
                    float leftW = 380.0f;
                    float leftX = 10.0f;
                    float rightX = leftX + leftW + 12.0f;
                    float rightW = nw - rightX - 10.0f;
                    float contentY = hdrH + 6.0f;
                    float contentH = nh - hdrH - 16.0f;

                    // ==========================================
                    // 1. LEFT PANE INTERACTIONS
                    // ==========================================
                    if (localX >= leftX && localX <= leftX + leftW) {
                        // (A) Input Images Header Icons
                        float inHdrY = contentY;
                        float inHdrH = 26.0f;
                        if (localY >= inHdrY && localY <= inHdrY + inHdrH) {
                            const QPointF local(localX,localY);
                            if(Canvas::EditorCanvasPaging::bank(inHdrY).contains(local)) {
                                hitNode->setProperty("editor_source_bank",Canvas::EditorCanvasPaging::sourceB(*hitNode)?"A":"B");update();return;
                            }
                            if(Canvas::EditorCanvasPaging::previous(leftX+136,inHdrY).contains(local) || Canvas::EditorCanvasPaging::next(leftX+136,inHdrY).contains(local)) {
                                Canvas::EditorCanvasPaging::turn(*hitNode,false,Canvas::EditorCanvasPaging::next(leftX+136,inHdrY).contains(local)?1:-1);update();return;
                            }
                            if(hitNode->isGenerating())return;
                            float iconX = leftX + leftW - 20.0f;
                            if (localX >= iconX - 44.0f && localX <= iconX - 24.0f) {
                                // Add/Paste images from files
                                QStringList files = QFileDialog::getOpenFileNames(this, "Select Images for Input Grid", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                                if (!files.isEmpty()) {
                                    auto curImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
                                    for (const auto& f : files) {
                                        if (curImgs.size() < Canvas::EditorCanvasPaging::limit) {if(!Canvas::EditorCanvasPaging::sourceB(*hitNode))hitNode->setEditorInputChecked(int(curImgs.size()),true);curImgs.push_back(f.toStdString());}
                                    }
                                    if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB(curImgs);if(!curImgs.empty())hitNode->setImagePathB(curImgs[0]);}
                                    else {hitNode->setEditorInputImages(curImgs);if(!curImgs.empty())hitNode->setImagePathA(curImgs[0]);}
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                    emit statusMessageChanged(QString("Added %1 input images").arg(files.size()));
                                }
                                return;
                            } else if (localX >= iconX - 22.0f && localX <= iconX - 4.0f) {
                                openNodeInspector(hitNode);
                                return;
                            } else if (localX >= iconX && localX <= iconX + 18.0f) {
                                if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB({});hitNode->setImagePathB("");}
                                else {hitNode->clearEditorInputImages();hitNode->setImagePathA("");for(int i=0;i<64;++i)hitNode->setEditorInputChecked(i,true);}
                                hitNode->setProperty(Canvas::EditorCanvasPaging::key(*hitNode,false),"0");
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Cleared all input images");
                                return;
                            }
                        }

                        // (B) Input Grid (4x3 slots)
                        float inGridY = inHdrY + inHdrH + 6.0f;
                        int inCols = 4;
                        int inRows = 3;
                        float slotGap = 4.0f;
                        float slotW = (leftW - (inCols - 1) * slotGap) / static_cast<float>(inCols);
                        float slotH = 58.0f;
                        float inGridH = inRows * slotH + (inRows - 1) * slotGap;

                        if (localY >= inGridY && localY <= inGridY + inGridH) {
                            int c = std::clamp(static_cast<int>((localX - leftX) / (slotW + slotGap)), 0, inCols - 1);
                            int r = std::clamp(static_cast<int>((localY - inGridY) / (slotH + slotGap)), 0, inRows - 1);
                            int slotIdx = Canvas::EditorCanvasPaging::inputCell(*hitNode,QPointF(localX,localY));
                            if(slotIdx<0 || slotIdx>=Canvas::EditorCanvasPaging::limit || hitNode->isGenerating())return;
                            float sx = leftX + c * (slotW + slotGap);
                            float sy = inGridY + r * (slotH + slotGap);

                            // Checkbox click (top-left 16x16)
                            if (!Canvas::EditorCanvasPaging::sourceB(*hitNode) && localX <= sx + 18.0f && localY <= sy + 18.0f) {
                                hitNode->setEditorInputChecked(slotIdx, !hitNode->isEditorInputChecked(slotIdx));
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }

                            // Slot Body Click: if empty browse, if filled select or prepare drag
                            auto inImgs = Canvas::EditorCanvasPaging::editableInputs(*hitNode);
                            std::string existingPath = (slotIdx < static_cast<int>(inImgs.size())) ? inImgs[slotIdx] : "";
                            if (existingPath.empty() && slotIdx == 0) existingPath = Canvas::EditorCanvasPaging::fallback(*hitNode);

                            if (!existingPath.empty() && QFile::exists(QString::fromStdString(existingPath))) {
                                if(Canvas::EditorCanvasPaging::sourceB(*hitNode))hitNode->setProperty("editor_selected_b_index",std::to_string(slotIdx));
                                else hitNode->setSelectedSourceFrameIndex(slotIdx);
                                hitNode->setProperty("editor_drag_source",Canvas::EditorCanvasPaging::sourceB(*hitNode)?"B":"A");
                                m_dragImageStartPos = event->pos();
                                m_dragImageCandidateNodeId = hitNode->getId();
                                emit statusMessageChanged(QString("Selected input slot #%1").arg(slotIdx + 1));
                            } else {
                                QString selFile = QFileDialog::getOpenFileName(this, QString("Select Image for Slot #%1").arg(slotIdx + 1), "", "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
                                if (!selFile.isEmpty()) {
                                    if (slotIdx >= static_cast<int>(inImgs.size())) {
                                        inImgs.resize(slotIdx + 1);
                                    }
                                    inImgs[slotIdx] = selFile.toStdString();
                                    if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB(inImgs);if(slotIdx==0)hitNode->setImagePathB(selFile.toStdString());}
                                    else {hitNode->setEditorInputImages(inImgs);hitNode->setEditorInputChecked(slotIdx,true);if(slotIdx==0)hitNode->setImagePathA(selFile.toStdString());}
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                    emit statusMessageChanged(QString("Loaded image into slot #%1").arg(slotIdx + 1));
                                }
                            }
                            return;
                        }

                        // (C) Batch API Mode Box
                        float batchBoxY = inGridY + inGridH + 8.0f;
                        float batchBoxH = 40.0f;
                        if (localY >= batchBoxY && localY <= batchBoxY + batchBoxH) {
                            hitNode->setBatchApiMode(!hitNode->isBatchApiMode());
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged(hitNode->isBatchApiMode() ? "Batch API Mode enabled (-50% cost)" : "Batch API Mode disabled (Standard)");
                            return;
                        }

                        // (D) Sequence Mode Box
                        float seqBoxY = batchBoxY + batchBoxH + 8.0f;
                        float seqBoxH = hitNode->isSequenceMode() ? 112.0f : 52.0f;
                        if (localY >= seqBoxY && localY <= seqBoxY + seqBoxH) {
                            if (hitNode->isGenerating()) return;
                            if (localY <= seqBoxY + 28.0f) {
                                // Toggle Sequence Mode switch
                                hitNode->setSequenceMode(!hitNode->isSequenceMode());
                                emit statusMessageChanged(hitNode->isSequenceMode() ? "Sequence Mode enabled" : "Sequence Mode disabled");
                            } else if (hitNode->isSequenceMode()) {
                                float optY = seqBoxY + 30.0f;
                                if (localY >= optY && localY < optY + 24.0f) {
                                    hitNode->setSequentialCombinationMode(!hitNode->isSequentialCombinationMode());
                                } else if (localY >= optY + 24.0f && localY < optY + 48.0f) {
                                    hitNode->setSequentialPromptMode(!hitNode->isSequentialPromptMode());
                                } else if (localY >= optY + 48.0f && localY <= optY + 72.0f) {
                                    hitNode->setSequentialEditingWithPrompts(!hitNode->isSequentialEditingWithPrompts());
                                }
                            }
                            if (hitNode->isSequentialEditingWithPrompts()) {
                                hitNode->setSequentialCombinationMode(false);
                                hitNode->setSequentialPromptMode(true);
                            }
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            return;
                        }

                        // (E) Prompt Box & Library
                        float promptHdrY = seqBoxY + seqBoxH + 8.0f;
                        float promptHdrH = 24.0f;
                        if (localY >= promptHdrY && localY <= promptHdrY + promptHdrH) {
                            if (localX >= leftX + leftW - 24.0f) {
                                // Clear prompt
                                m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode, ""));
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Cleared prompt");
                                return;
                            } else if (localX <= leftX + 90.0f) {
                                openPromptLibrary(hitNode);
                                return;
                            }
                        }

                        // Multiline text area click -> start in-node edit
                        float promptInputY = promptHdrY + promptHdrH + 4.0f;
                        if (localY >= promptInputY) {
                            startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
                            return;
                        }
                    }

                    // ==========================================
                    // 2. RIGHT PANE INTERACTIONS
                    // ==========================================
                    if (localX >= rightX && localX <= rightX + rightW) {
                        // (A) Output Header Bar
                        float outHdrY = contentY;
                        float outHdrH = 26.0f;
                        if (localY >= outHdrY && localY <= outHdrY + outHdrH) {
                            const QPointF local(localX,localY);
                            if(Canvas::EditorCanvasPaging::previous(rightX+340,outHdrY).contains(local) || Canvas::EditorCanvasPaging::next(rightX+340,outHdrY).contains(local)) {
                                Canvas::EditorCanvasPaging::turn(*hitNode,true,Canvas::EditorCanvasPaging::next(rightX+340,outHdrY).contains(local)?1:-1);update();return;
                            }
                            if (localX >= rightX + rightW - 86.0f) {
                                hitNode->clearEditorOutputImages();
                                hitNode->setOutputImagePath("");
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Cleared output images state");
                                return;
                            }
                        }

                        // (B) Toolbar (Range selector & action buttons)
                        float toolY = outHdrY + outHdrH + 6.0f;
                        float toolH = 28.0f;
                        if (localY >= toolY && localY <= toolY + toolH) {
                            // Left range steppers
                            float rX = rightX + 6.0f;
                            if (localX >= rX && localX <= rX + 44.0f) {
                                // Range Start ⇅
                                int curStart = hitNode->getEditorRangeStart();
                                hitNode->setEditorRangeStart(curStart >= 12 ? 1 : curStart + 1);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                            rX += 64.0f;
                            if (localX >= rX && localX <= rX + 44.0f) {
                                // Range End ⇅
                                int curEnd = hitNode->getEditorRangeEnd();
                                hitNode->setEditorRangeEnd(curEnd >= 12 ? 1 : curEnd + 1);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                            rX += 48.0f;
                            if (localX >= rX && localX <= rX + 24.0f) {
                                // Apply range check
                                int rS = hitNode->getEditorRangeStart();
                                int rE = hitNode->getEditorRangeEnd();
                                int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);
                                for (int i = 0; i < totalFrames; ++i) {
                                    hitNode->setEditorOutputChecked(i, (i + 1 >= rS && i + 1 <= rE));
                                }
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged(QString("Selected range %1 to %2").arg(rS).arg(rE));
                                return;
                            }

                            // Right Action Buttons: [✓] [⊘] [⇄] [▶] [⬇] [📁] [🗑️] [🔄]
                            float tBtnW = 24.0f;
                            float tBtnGap = 4.0f;
                            float tStartX = rightX + rightW - (8 * (tBtnW + tBtnGap)) - 4.0f;
                            if (localX >= tStartX) {
                                int tIdx = static_cast<int>((localX - tStartX) / (tBtnW + tBtnGap));
                                int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);
                                switch (tIdx) {
                                    case 0: { // Select all [✓]
                                        for (int i = 0; i < totalFrames; ++i) hitNode->setEditorOutputChecked(i, true);
                                        emit statusMessageChanged("Selected all output frames");
                                        break;
                                    }
                                    case 1: { // Deselect all [⊘]
                                        for (int i = 0; i < totalFrames; ++i) hitNode->setEditorOutputChecked(i, false);
                                        emit statusMessageChanged("Deselected all output frames");
                                        break;
                                    }
                                    case 2: { // Invert selection [⇄]
                                        for (int i = 0; i < totalFrames; ++i) hitNode->setEditorOutputChecked(i, !hitNode->isEditorOutputChecked(i));
                                        emit statusMessageChanged("Inverted frame selection");
                                        break;
                                    }
                                    case 3: { // Run Selected [▶]
                                        generateImageEditorForNode(hitNode);
                                        return;
                                    }
                                    case 4: { // Download Selected [⬇]
                                        exportEditorImages(hitNode, false);
                                        break;
                                    }
                                    case 5: { // Export Selected as ZIP [📦]
                                        exportEditorImagesZip(hitNode, false);
                                        break;
                                    }
                                    case 6: { // Send Outputs to Note [📝]
                                        sendEditorOutputsToNote(hitNode);
                                        break;
                                    }
                                    case 7: { // Sync Prompts from Sequence / Refresh [🔄]
                                        syncEditorPrompts(hitNode);
                                        break;
                                    }
                                }
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                        }

                        // (C) Bottom Controls Row
                        float botCtrlH = 40.0f;
                        float botCtrlY = contentY + contentH - botCtrlH;
                        if (localY >= botCtrlY && localY <= botCtrlY + botCtrlH) {
                            float bx = rightX + 6.0f;
                            if (localX >= bx && localX <= bx + 20.0f) {
                                // Cycle previous model <
                                std::string curModel = hitNode->getModel();
                                int curIdx = 0;
                                for (size_t i = 0; i < s_allImageModels.size(); ++i) {
                                    if (s_allImageModels[i].id.toStdString() == curModel) { curIdx = static_cast<int>(i); break; }
                                }
                                int newIdx = (curIdx - 1 + static_cast<int>(s_allImageModels.size())) % static_cast<int>(s_allImageModels.size());
                                hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
                                return;
                            }
                            bx += 24.0f;
                            if (localX >= bx && localX <= bx + 20.0f) {
                                // Cycle next model >
                                std::string curModel = hitNode->getModel();
                                int curIdx = 0;
                                for (size_t i = 0; i < s_allImageModels.size(); ++i) {
                                    if (s_allImageModels[i].id.toStdString() == curModel) { curIdx = static_cast<int>(i); break; }
                                }
                                int newIdx = (curIdx + 1) % static_cast<int>(s_allImageModels.size());
                                hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
                                return;
                            }
                            bx += 26.0f;
                            float modelPillW = 160.0f;
                            if (localX >= bx && localX <= bx + modelPillW) {
                                showModelSelectionMenu(hitNode, event->pos());
                                return;
                            }
                            bx += modelPillW + 6.0f;
                            float arPillW = 68.0f;
                            if (localX >= bx && localX <= bx + arPillW) {
                                static const std::vector<QString> ratios = { "1:1", "16:9", "9:16", "4:3", "3:4" };
                                std::string curRatio = hitNode->getAspectRatio();
                                int curIdx = 0;
                                for (size_t i = 0; i < ratios.size(); ++i) {
                                    if (ratios[i].toStdString() == curRatio) { curIdx = static_cast<int>(i); break; }
                                }
                                int newIdx = (curIdx + 1) % static_cast<int>(ratios.size());
                                hitNode->setAspectRatio(ratios[newIdx].toStdString());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Selected Aspect Ratio: " + ratios[newIdx]);
                                return;
                            }
                            bx += arPillW + 6.0f;
                            float resPillW = 58.0f;
                            if (localX >= bx && localX <= bx + resPillW) {
                                static const std::vector<QString> ress = { "1K", "2K", "4K" };
                                std::string curRes = hitNode->getResolution();
                                int curIdx = 0;
                                for (size_t i = 0; i < ress.size(); ++i) {
                                    if (ress[i].toStdString() == curRes) { curIdx = static_cast<int>(i); break; }
                                }
                                int newIdx = (curIdx + 1) % static_cast<int>(ress.size());
                                hitNode->setResolution(ress[newIdx].toStdString());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Selected Resolution: " + ress[newIdx]);
                                return;
                            }
                            bx += resPillW + 6.0f;
                            float provPillW = 84.0f;
                            if (localX >= bx && localX <= bx + provPillW) {
                                showProviderMenu(hitNode, event->pos());
                                return;
                            }
                            // Run Selected Button
                            float runBtnW = 120.0f;
                            float runBtnX = rightX + rightW - runBtnW - 36.0f;
                            if (localX >= runBtnX && localX <= runBtnX + runBtnW) {
                                generateImageEditorForNode(hitNode);
                                return;
                            }
                            // Trash Button
                            if (localX >= rightX + rightW - 30.0f && localX <= rightX + rightW - 6.0f) {
                                hitNode->clearEditorOutputImages();
                                hitNode->setOutputImagePath("");
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Cleared output images");
                                return;
                            }
                        }

                        // (D) Output Cards Grid (6x2)
                        float outGridY = toolY + toolH + 6.0f;
                        float outGridH = botCtrlY - outGridY - 6.0f;
                        int outCols = 6;
                        int outRows = 2;
                        float outGap = 6.0f;
                        float cardW = (rightW - (outCols - 1) * outGap) / static_cast<float>(outCols);
                        float cardH = (outGridH - (outRows - 1) * outGap) / static_cast<float>(outRows);
                        int totalFrames = Canvas::EditorCanvasPaging::outputCount(*hitNode);

                        if (localY >= outGridY && localY <= outGridY + outGridH) {
                            int c = std::clamp(static_cast<int>((localX - rightX) / (cardW + outGap)), 0, outCols - 1);
                            int r = std::clamp(static_cast<int>((localY - outGridY) / (cardH + outGap)), 0, outRows - 1);
                            int cardIdx = Canvas::EditorCanvasPaging::index(*hitNode,true,r * outCols + c);
                            if (cardIdx < totalFrames) {
                                float cx = rightX + c * (cardW + outGap);
                                float cy = outGridY + r * (cardH + outGap);

                                // Checkbox click top-left (18x18)
                                if (localX <= cx + 20.0f && localY <= cy + 20.0f) {
                                    hitNode->setEditorOutputChecked(cardIdx, !hitNode->isEditorOutputChecked(cardIdx));
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                    return;
                                }

                                // Card body click: select card and prepare drag or view
                                hitNode->setEditorSelectedOutputIndex(cardIdx);
                                hitNode->setProperty("editor_drag_source","output");
                                const auto& outs = hitNode->getEditorOutputImages();
                                std::string cardImg = (cardIdx < static_cast<int>(outs.size())) ? outs[cardIdx] : "";
                                if (cardImg.empty() && cardIdx == 0) cardImg = hitNode->getOutputImagePath();

                                if (!cardImg.empty() && QFile::exists(QString::fromStdString(cardImg))) {
                                    m_dragImageStartPos = event->pos();
                                    m_dragImageCandidateNodeId = hitNode->getId();
                                    emit statusMessageChanged(QString("Selected output frame #%1").arg(cardIdx + 1));
                                } else {
                                    emit statusMessageChanged(QString("Selected empty frame #%1; use Run to generate selected frames.").arg(cardIdx+1));
                                }
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                        }
                    }
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageInput) {
                    float nw = hitNode->getBounds().width;
                    float nh = hitNode->getBounds().height;
                    float contentW = nw - 20.0f;
                    int curMode = hitNode->getImageInputMode();
                    int rows = hitNode->getGridRows();
                    int cols = hitNode->getGridCols();

                    float tabsY = hdrH + 6.0f;
                    float tabsH = 26.0f;

                    // 1. Check Mode Tabs Click
                    if (localY >= tabsY && localY <= tabsY + tabsH) {
                        float tabCurX = 10.0f;
                        struct ModeTab { int id; float width; };
                        std::vector<ModeTab> tabs = {
                            {0, 62.0f}, {1, 90.0f}, {2, 108.0f}, {3, 94.0f}, {4, 64.0f}
                        };
                        for (const auto& t : tabs) {
                            if (localX >= tabCurX && localX <= tabCurX + t.width) {
                                hitNode->setImageInputMode(t.id);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged(QString("Switched ImageInput to mode %1").arg(t.id));
                                return;
                            }
                            tabCurX += t.width + 4.0f;
                        }
                    }

                    // 2. Check Control Toolstrip Click
                    float ctrlY = tabsY + tabsH + 6.0f;
                    float ctrlH = (curMode == 3) ? 78.0f : ((curMode == 2) ? 76.0f : ((curMode == 4) ? 54.0f : ((curMode > 0) ? 28.0f : 0.0f)));

                    if (curMode == 3 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
                        float row1Y = ctrlY + 5.0f;
                        float row2Y = ctrlY + 28.0f;
                        float row3Y = ctrlY + 52.0f;

                        // Row 1: Steppers [-] N [+]
                        if (localY >= row1Y && localY <= row1Y + 20.0f) {
                            // Rows [-] (88, 18), [+] (130, 18)
                            if (localX >= 88 && localX <= 106) {
                                hitNode->setGridRows(std::max(1, rows - 1));
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            } else if (localX >= 130 && localX <= 148) {
                                hitNode->setGridRows(std::min(10, rows + 1));
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                            // Cols [-] (238, 18), [+] (280, 18)
                            if (localX >= 238 && localX <= 256) {
                                hitNode->setGridCols(std::max(1, cols - 1));
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            } else if (localX >= 280 && localX <= 298) {
                                hitNode->setGridCols(std::min(10, cols + 1));
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                        }

                        // Row 2: Presets
                        if (localY >= row2Y && localY <= row2Y + 20.0f) {
                            struct PresetItem { int r; int c; float w; };
                            std::vector<PresetItem> presets = {
                                {1, 2, 28.0f}, {1, 3, 28.0f}, {2, 1, 28.0f}, {2, 2, 28.0f},
                                {3, 3, 28.0f}, {3, 4, 28.0f}, {4, 3, 28.0f}, {4, 4, 28.0f},
                                {4, 5, 28.0f}, {5, 4, 28.0f}, {5, 5, 28.0f}, {0, 0, 76.0f}
                            };
                            float px = 16.0f;
                            for (const auto& pr : presets) {
                                if (localX >= px && localX <= px + pr.w) {
                                    if (pr.r == 0) {
                                        hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
                                        emit statusMessageChanged("Reset grid crop bounds");
                                    } else {
                                        hitNode->setGridRows(pr.r);
                                        hitNode->setGridCols(pr.c);
                                        emit statusMessageChanged(QString("Applied %1x%2 grid preset").arg(pr.c).arg(pr.r));
                                    }
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                    return;
                                }
                                px += pr.w + 3.0f;
                            }
                        }

                        // Row 3: Checkboxes
                        if (localY >= row3Y && localY <= row3Y + 20.0f) {
                            if (localX >= 16 && localX <= 140) {
                                const bool enabled=!hitNode->isBorderThicknessEnabled();
                                if(enabled){bool ok=false;const int width=QInputDialog::getInt(this,"Grid gutters","Gutter width in original-image pixels:",QString::fromStdString(hitNode->getImageInputSetting("grid_border_width","2")).toInt(),0,200,1,&ok);if(!ok)return;hitNode->setImageInputSetting("grid_border_width",std::to_string(width));}
                                hitNode->setBorderThicknessEnabled(enabled);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                            if (localX >= 150 && localX <= 330) {
                                const bool enabled=!hitNode->isCustomDividersEnabled();
                                if(enabled) {
                                    QJsonObject values;
                                    for(const auto& [key,count]:std::vector<std::pair<QString,int>>{{"grid_col_dividers",hitNode->getGridCols()-1},{"grid_row_dividers",hitNode->getGridRows()-1}}) {
                                        if(count==0){values[key]=QJsonArray{};continue;}
                                        QStringList defaults;for(int i=1;i<=count;++i)defaults<<QString::number(double(i)/(count+1),'f',3);
                                        bool ok=false;const auto text=QInputDialog::getText(this,"Custom grid dividers",QString("%1: enter %2 split positions between 0 and 1, separated by commas").arg(key=="grid_col_dividers"?"Columns":"Rows").arg(count),QLineEdit::Normal,defaults.join(", "),&ok);if(!ok)return;
                                        const auto parts=text.split(',',Qt::SkipEmptyParts);QJsonArray cuts;double previous=0;
                                        if(parts.size()!=count){emit statusMessageChanged("Divider count does not match the grid.");return;}
                                        for(const auto& part:parts){bool valid=false;const auto value=part.trimmed().toDouble(&valid);if(!valid || value<=previous || value>=1){emit statusMessageChanged("Divider positions must increase and lie between 0 and 1.");return;}cuts.append(value);previous=value;}
                                        values[key]=cuts;
                                    }
                                    for(auto i=values.begin();i!=values.end();++i)hitNode->setImageInputSetting(i.key().toStdString(),QJsonDocument(i.value().toArray()).toJson(QJsonDocument::Compact).toStdString());
                                }
                                hitNode->setCustomDividersEnabled(enabled);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }
                        }
                    } else if (curMode == 1 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
                        // Single Crop Presets
                        if (localX >= 16 && localX <= 50) { hitNode->setCropBounds(0.1f, 0.1f, 0.8f, 0.8f); }
                        else if (localX >= 54 && localX <= 92) { hitNode->setCropBounds(0.05f, 0.2f, 0.9f, 0.506f); }
                        else if (localX >= 96 && localX <= 134) { hitNode->setCropBounds(0.2f, 0.05f, 0.506f, 0.9f); }
                        else if (localX >= 138 && localX <= 172) { hitNode->setCropBounds(0.05f, 0.15f, 0.9f, 0.675f); }
                        else if (localX >= 176 && localX <= 210) { hitNode->setCropBounds(0.15f, 0.05f, 0.675f, 0.9f); }
                        else if (localX >= 214 && localX <= 282) { /* Free */ }
                        else if (localX >= 286 && localX <= 338) { hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f); }
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        update();
                        return;
                    } else if (curMode == 2 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
                        // Multiple Frames Controls (3 Rows)
                        float row1Y = ctrlY + 4.0f;
                        float row2Y = ctrlY + 28.0f;
                        float row3Y = ctrlY + 52.0f;

                        if (localY >= row1Y && localY <= row1Y + 22.0f) {
                            // Row 1: Actions & Layout Presets
                            if (localX >= 14 && localX <= 99) {
                                hitNode->addFrame(QRectF(0.2f, 0.2f, 0.6f, 0.6f));
                                emit statusMessageChanged(QString("Added frame (%1 total)").arg(hitNode->getFrameItems().size()));
                            } else if (localX >= 103 && localX <= 178) {
                                hitNode->duplicateSelectedFrame();
                                emit statusMessageChanged("Duplicated selected frame");
                            } else if (localX >= 182 && localX <= 242) {
                                hitNode->deleteSelectedFrame();
                                emit statusMessageChanged("Deleted frame");
                            } else if (localX >= 246 && localX <= 296) {
                                hitNode->clearAllFrames();
                                emit statusMessageChanged("Cleared all frames");
                            } else if (localX >= 350 && localX <= 372) {
                                hitNode->applyFramesPresetLayout(1, 2);
                                emit statusMessageChanged("Applied 1×2 frames layout");
                            } else if (localX >= 374 && localX <= 396) {
                                hitNode->applyFramesPresetLayout(1, 3);
                                emit statusMessageChanged("Applied 1×3 frames layout");
                            } else if (localX >= 398 && localX <= 420) {
                                hitNode->applyFramesPresetLayout(2, 1);
                                emit statusMessageChanged("Applied 2×1 frames layout");
                            } else if (localX >= 422 && localX <= 444) {
                                hitNode->applyFramesPresetLayout(2, 2);
                                emit statusMessageChanged("Applied 2×2 frames layout");
                            }
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            return;
                        } else if (localY >= row2Y && localY <= row2Y + 22.0f) {
                            // Row 2: Selected Frame Dimensions & Aspect Ratios
                            auto fItems = hitNode->getFrameItems();
                            int sIdx = hitNode->getSelectedFrameIndex();
                            if (sIdx >= 0 && sIdx < static_cast<int>(fItems.size())) {
                                float curW = fItems[sIdx].rect.width();
                                float curH = fItems[sIdx].rect.height();
                                if (localX >= 86 && localX <= 102) {
                                    hitNode->updateSelectedFrameDimensions(curW - 0.05f, curH);
                                } else if (localX >= 128 && localX <= 144) {
                                    hitNode->updateSelectedFrameDimensions(curW + 0.05f, curH);
                                } else if (localX >= 148 && localX <= 164) {
                                    hitNode->updateSelectedFrameDimensions(curW, curH - 0.05f);
                                } else if (localX >= 190 && localX <= 206) {
                                    hitNode->updateSelectedFrameDimensions(curW, curH + 0.05f);
                                } else if (localX >= 212 && localX <= 238) {
                                    hitNode->applyAspectToSelectedFrame("1:1");
                                } else if (localX >= 241 && localX <= 271) {
                                    hitNode->applyAspectToSelectedFrame("16:9");
                                } else if (localX >= 274 && localX <= 304) {
                                    hitNode->applyAspectToSelectedFrame("9:16");
                                } else if (localX >= 307 && localX <= 333) {
                                    hitNode->applyAspectToSelectedFrame("4:3");
                                } else if (localX >= 336 && localX <= 362) {
                                    hitNode->applyAspectToSelectedFrame("3:4");
                                } else if (localX >= 365 && localX <= 401) {
                                    hitNode->applyAspectToSelectedFrame("full");
                                }
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                            }
                            return;
                        } else if (localY >= row3Y && localY <= row3Y + 22.0f) {
                            // Row 3: Sub-Grid Division for Selected Frame
                            auto fItems = hitNode->getFrameItems();
                            int sIdx = hitNode->getSelectedFrameIndex();
                            if (sIdx >= 0 && sIdx < static_cast<int>(fItems.size())) {
                                int curCols = fItems[sIdx].cols;
                                int curRows = fItems[sIdx].rows;
                                if (localX >= 130 && localX <= 146) {
                                    hitNode->updateSelectedFrameGrid(std::max(1, curCols - 1), curRows);
                                } else if (localX >= 168 && localX <= 184) {
                                    hitNode->updateSelectedFrameGrid(std::min(20, curCols + 1), curRows);
                                } else if (localX >= 236 && localX <= 252) {
                                    hitNode->updateSelectedFrameGrid(curCols, std::max(1, curRows - 1));
                                } else if (localX >= 274 && localX <= 290) {
                                    hitNode->updateSelectedFrameGrid(curCols, std::min(20, curRows + 1));
                                } else if (localX >= 374 && localX <= 442) {
                                    hitNode->updateSelectedFrameGrid(1, 1);
                                }
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                            }
                            return;
                        }
                    } else if (curMode == 4 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
                        // Batch Controls
                        if (localY <= ctrlY + 26.0f) {
                            // Row 1: Submode & Add / Clear
                            if (localX >= 16 && localX <= 101) {
                                hitNode->setBatchSubMode(0);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            } else if (localX >= 105 && localX <= 190) {
                                hitNode->setBatchSubMode(1);
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            } else if (localX >= 200 && localX <= 315) {
                                QStringList files = QFileDialog::getOpenFileNames(this, "Select Batch Images", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)");
                                if (!files.isEmpty()) {
                                    for (const auto& f : files) {
                                        hitNode->addBatchFile(f.toStdString());
                                    }
                                    if (hitNode->getImagePathA().empty() && !files.isEmpty()) {
                                        hitNode->setImagePathA(files[0].toStdString());
                                        m_imageLoader.queueLoad(hitNode->getId(), files[0].toStdString(), true);
                                    }
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                    emit statusMessageChanged(QString("Added %1 batch files").arg(files.size()));
                                }
                                return;
                            } else if (localX >= 321 && localX <= 406) {
                                hitNode->clearBatchFiles();
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Cleared batch files");
                                return;
                            }
                        } else {
                            // Row 2: Navigation & Individual Grid
                            if (localX >= 16 && localX <= 40) {
                                auto bFiles = hitNode->getBatchFiles();
                                if (!bFiles.empty()) {
                                    int cur = hitNode->getSelectedBatchIndex();
                                    int prev = std::max(0, cur - 1);
                                    hitNode->setSelectedBatchIndex(prev);
                                    hitNode->setImagePathA(bFiles[prev]);
                                    m_imageLoader.queueLoad(hitNode->getId(), bFiles[prev], true);
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                }
                                return;
                            } else if (localX >= 102 && localX <= 126) {
                                auto bFiles = hitNode->getBatchFiles();
                                if (!bFiles.empty()) {
                                    int cur = hitNode->getSelectedBatchIndex();
                                    int nxt = std::min(static_cast<int>(bFiles.size()) - 1, cur + 1);
                                    hitNode->setSelectedBatchIndex(nxt);
                                    hitNode->setImagePathA(bFiles[nxt]);
                                    m_imageLoader.queueLoad(hitNode->getId(), bFiles[nxt], true);
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    update();
                                }
                                return;
                            } else if (localX >= 135 && localX <= 265) {
                                hitNode->setIndividualGridSettings(!hitNode->isIndividualGridSettings());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged(hitNode->isIndividualGridSettings() ? "Individual grid enabled" : "Individual grid disabled");
                                return;
                            } else if (localX >= 276 && localX <= 386) {
                                hitNode->applyCurrentGridToAll();
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Applied current grid settings to all batch images");
                                return;
                            } else if (localX >= 392 && localX <= 472) {
                                hitNode->resetGridForCurrent();
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                emit statusMessageChanged("Reset grid for current image");
                                return;
                            }
                        }
                    }

                    // 3. Bottom Slices Drawer Clicks
                    bool drawerExpanded = hitNode->isSlicesDrawerExpanded();
                    float drawerH = drawerExpanded ? 136.0f : 28.0f;
                    float drawerY = nh - drawerH - 8.0f;

                    if (localY >= drawerY) {
                        float assetNameX = 10 + contentW - 180.0f;
                        if (localY <= drawerY + 20.0f && localX >= assetNameX + 75.0f && localX <= assetNameX + 180.0f) {
                            bool ok = false;
                            QString curName = QString::fromStdString(hitNode->getAssetName());
                            QString newName = QInputDialog::getText(this, "Asset Name", "Enter asset name prefix:", QLineEdit::Normal, curName, &ok);
                            if (ok && !newName.trimmed().isEmpty()) {
                                hitNode->setAssetName(newName.trimmed().toStdString());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                            }
                            return;
                        }

                        if (drawerExpanded) {
                            float btnRowY = drawerY + 22.0f;
                            // [✓] Include original checkbox
                            if (localY >= btnRowY && localY <= btnRowY + 22.0f && localX >= 10 && localX <= 150) {
                                hitNode->setIncludeOriginal(!hitNode->isIncludeOriginal());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                update();
                                return;
                            }

                            // [ ⬇ Скачать все (ZIP) ]
                            if (localY >= btnRowY && localY <= btnRowY + 22.0f && localX >= 165 && localX <= 295) {
                                std::string imgP = hitNode->getImagePathA();
                                if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
                                    QString defZip = QString("assets_%1.zip").arg(hitNode->getId());
                                    QString zipDest = QFileDialog::getSaveFileName(this, "Export Slices ZIP", defZip, "ZIP archive (*.zip)");
                                    if (!zipDest.isEmpty()) {
                                        const auto prepared=Services::ImageInputService::prepare(*hitNode,QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/input-assets");
                                        if(!prepared.error.isEmpty()){emit statusMessageChanged(prepared.error);return;}
                                        const auto res=Services::exportFramesZip(prepared.frames,zipDest);
                                        emit statusMessageChanged(res.error.isEmpty()
                                            ? QString("Exported %1 slices to ZIP: %2").arg(res.count).arg(zipDest)
                                            : QString("Exported %1 slices. %2").arg(res.count).arg(res.error));
                                    }
                                }
                                return;
                            }

                            // [ 📋 Отправить в заметку ]
                            if (localY >= btnRowY && localY <= btnRowY + 22.0f && localX >= 302 && localX <= 442) {
                                if (curMode == 1) {
                                    sendImageInputSingleCropToNote(hitNode);
                                } else if (curMode == 2) {
                                    sendImageInputFramesToNote(hitNode);
                                } else {
                                    QString aName = QString::fromStdString(hitNode->getAssetName());
                                    auto slices = hitNode->computeGridSliceRects();
                                    Canvas::EntityId noteId = m_scene.generateId();
                                    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, hitNode->getBounds().x + hitNode->getBounds().width + 40.0f, hitNode->getBounds().y);

                                    Core::Text::NoteNodeState noteState;
                                    noteState.text = QString("# Asset Pack: %1\n- Grid Size: %2x%3 (%4 slices)\n- Include Original: %5\n")
                                        .arg(aName).arg(cols).arg(rows).arg(slices.size()).arg(hitNode->isIncludeOriginal() ? "Yes" : "No").toStdString();
                                    noteState.activeTab = "reference";

                                    std::string imgP = hitNode->getImagePathA();
                                    if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
                                        QImage srcImg(QString::fromStdString(imgP));
                                        QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
                                        for (size_t i = 0; i < slices.size(); ++i) {
                                            QRectF normR = slices[i].first;
                                            int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                                            int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                                            int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                                            int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);
                                            QImage sub = srcImg.copy(sx, sy, sw, sh);
                                            QString sPath = tmpDir + QString("/slice_%1_%2.png").arg(hitNode->getId()).arg(i + 1);
                                            sub.save(sPath, "PNG");

                                            Core::Text::NoteReferenceItem item;
                                            item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
                                            item.image = sPath.toStdString();
                                            item.caption = slices[i].second.toStdString();
                                            noteState.references.push_back(item);
                                        }
                                    }

                                    noteState.saveToNode(*noteNode);
                                    m_scene.addEntity(noteNode);
                                    m_scene.clearSelection();
                                    noteNode->setSelected(true);
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
                                    update();
                                    emit statusMessageChanged(QString("Created Note node with %1 grid slice references").arg(noteState.references.size()));
                                }
                                return;
                            }

                            // Check click/drag on Thumbnail Cards
                            float stripY = drawerY + 46.0f;
                            if (localY >= stripY + 6.0f && localY <= stripY + 74.0f) {
                                float cardX = 16.0f;
                                float cardW = 56.0f;
                                auto slices = hitNode->computeGridSliceRects();
                                for (size_t i = 0; i < slices.size(); ++i) {
                                    if (localX >= cardX && localX <= cardX + cardW) {
                                        std::string imgP = hitNode->getImagePathA();
                                        if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
                                            QImage srcImg(QString::fromStdString(imgP));
                                            QRectF normR = slices[i].first;
                                            int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                                            int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                                            int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                                            int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);
                                            QImage sub = srcImg.copy(sx, sy, sw, sh);

                                            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
                                            QString tmpSlice = tmpDir + QString("/slice_%1_%2.png").arg(hitNode->getId()).arg(i + 1);
                                            sub.save(tmpSlice, "PNG");

                                            m_dragImageStartPos = event->pos();
                                            m_dragImageCandidateNodeId = hitNode->getId();
                                            hitNode->setImagePathB(tmpSlice.toStdString());
                                        }
                                        return;
                                    }
                                    cardX += cardW + 8.0f;
                                }
                            }
                        }
                    }

                    // 4. Central Image Box & Interactive Live Crop Dragging
                    float imageBoxY = ctrlY + (ctrlH > 0 ? (ctrlH + 6.0f) : 0.0f);
                    float imageBoxH = std::max(60.0f, drawerY - imageBoxY - 8.0f);
                    QRectF dropZone(10, imageBoxY, contentW, imageBoxH);

                    // Check Floating action pill at bottom-right
                    float pillX = dropZone.right() - 94.0f;
                    float pillY = dropZone.bottom() - 26.0f;
                    if (localX >= pillX && localX <= pillX + 86.0f && localY >= pillY && localY <= pillY + 20.0f) {
                        float relPx = localX - pillX;
                        if (relPx < 21) {
                            std::string imgP = hitNode->getImagePathA();
                            if (!imgP.empty()) {
                                QImage img(QString::fromStdString(imgP));
                                if (!img.isNull()) QApplication::clipboard()->setImage(img);
                                emit statusMessageChanged("Image copied to clipboard");
                            }
                        } else if (relPx < 42) {
                            openImageEditorForNode(hitNode);
                        } else if (relPx < 63) {
                            emit statusMessageChanged("AI Image Analysis started...");
                        } else {
                            hitNode->setSlicesDrawerExpanded(!hitNode->isSlicesDrawerExpanded());
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                        }
                        return;
                    }

                    // If no image loaded yet -> click to browse image file
                    std::string imgPath = hitNode->getImagePathA();
                    if (imgPath.empty() || !QFile::exists(QString::fromStdString(imgPath))) {
                        if (dropZone.contains(localX, localY)) {
                            QString selFile = QFileDialog::getOpenFileName(this, "Select Image", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)");
                            if (!selFile.isEmpty()) {
                                hitNode->setImagePathA(selFile.toStdString());
                                hitNode->setTitle(QFileInfo(selFile).fileName().toStdString());
                                hitNode->markDirty();
                                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                m_imageLoader.queueLoad(hitNode->getId(), selFile.toStdString(), true);
                                update();
                                emit statusMessageChanged(QString("Loaded image: %1").arg(QFileInfo(selFile).fileName()));
                            }
                            return;
                        }
                    }

                    // Interactive Live Crop Dragging / Frame Selection hit test
                    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                        QImage imgFile(QString::fromStdString(imgPath));
                        if (!imgFile.isNull()) {
                            QImage scaled = imgFile.scaled(dropZone.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                            QRectF tr(
                                dropZone.x() + (dropZone.width() - scaled.width()) * 0.5f,
                                dropZone.y() + (dropZone.height() - scaled.height()) * 0.5f,
                                scaled.width(), scaled.height()
                            );

                            if (curMode == 2) {
                                auto frames = hitNode->getFrames();
                                int sIdx = hitNode->getSelectedFrameIndex();
                                const float handleDist = 12.0f;

                                // Check handles of selected frame first
                                if (sIdx >= 0 && sIdx < static_cast<int>(frames.size())) {
                                    QRectF curF = frames[sIdx];
                                    float cx = tr.x() + curF.x() * tr.width();
                                    float cy = tr.y() + curF.y() * tr.height();
                                    float cw = curF.width() * tr.width();
                                    float ch = curF.height() * tr.height();
                                    int handle = -1;
                                    if (std::abs(localX - cx) <= handleDist && std::abs(localY - cy) <= handleDist) handle = 0;
                                    else if (std::abs(localX - (cx + cw)) <= handleDist && std::abs(localY - cy) <= handleDist) handle = 1;
                                    else if (std::abs(localX - (cx + cw)) <= handleDist && std::abs(localY - (cy + ch)) <= handleDist) handle = 2;
                                    else if (std::abs(localX - cx) <= handleDist && std::abs(localY - (cy + ch)) <= handleDist) handle = 3;
                                    else if (std::abs(localY - cy) <= handleDist && localX >= cx && localX <= cx + cw) handle = 4;
                                    else if (std::abs(localY - (cy + ch)) <= handleDist && localX >= cx && localX <= cx + cw) handle = 5;
                                    else if (std::abs(localX - cx) <= handleDist && localY >= cy && localY <= cy + ch) handle = 6;
                                    else if (std::abs(localX - (cx + cw)) <= handleDist && localY >= cy && localY <= cy + ch) handle = 7;
                                    else if (localX >= cx && localX <= cx + cw && localY >= cy && localY <= cy + ch) handle = 8;

                                    if (handle >= 0) {
                                        m_draggingCropNodeId = hitNode->getId();
                                        m_draggingCropHandle = handle;
                                        m_cropDragStartWorldPos = worldPos;
                                        m_cropInitialBounds = curF;
                                        return;
                                    }
                                }

                                // Check click to select another frame
                                for (size_t i = 0; i < frames.size(); ++i) {
                                    QRectF curF = frames[i];
                                    float fx = tr.x() + curF.x() * tr.width();
                                    float fy = tr.y() + curF.y() * tr.height();
                                    float fw = curF.width() * tr.width();
                                    float fh = curF.height() * tr.height();
                                    if (localX >= fx && localX <= fx + fw && localY >= fy && localY <= fy + fh) {
                                        hitNode->setSelectedFrameIndex(static_cast<int>(i));
                                        m_draggingCropNodeId = hitNode->getId();
                                        m_draggingCropHandle = 8; // Move
                                        m_cropDragStartWorldPos = worldPos;
                                        m_cropInitialBounds = curF;
                                        hitNode->markDirty();
                                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                        update();
                                        return;
                                    }
                                }
                            } else {
                                if (curMode == 3) {
                                    const auto cells = hitNode->computeGridSliceRects();
                                    for (size_t i = 0; i < cells.size(); ++i) {
                                        const auto& cell = cells[i].first;
                                        QRectF sc(tr.x() + cell.x() * tr.width(), tr.y() + cell.y() * tr.height(), cell.width() * tr.width(), cell.height() * tr.height());
                                        QRectF badge(sc.left() + 4, sc.top() + 4, 24, 16);
                                        if (badge.contains(localX, localY) || ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) && sc.contains(localX, localY))) {
                                            hitNode->toggleGridCellSelected(static_cast<int>(i));
                                            hitNode->markDirty();
                                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                            update();
                                            emit statusMessageChanged(QString("Toggled cell #%1 selection").arg(i + 1));
                                            return;
                                        }
                                    }
                                }
                                float cx = tr.x() + hitNode->getCropX() * tr.width();
                                float cy = tr.y() + hitNode->getCropY() * tr.height();
                                float cw = hitNode->getCropW() * tr.width();
                                float ch = hitNode->getCropH() * tr.height();

                                const float handleDist = 12.0f;
                                int handle = -1;
                                if (std::abs(localX - cx) <= handleDist && std::abs(localY - cy) <= handleDist) handle = 0;
                                else if (std::abs(localX - (cx + cw)) <= handleDist && std::abs(localY - cy) <= handleDist) handle = 1;
                                else if (std::abs(localX - (cx + cw)) <= handleDist && std::abs(localY - (cy + ch)) <= handleDist) handle = 2;
                                else if (std::abs(localX - cx) <= handleDist && std::abs(localY - (cy + ch)) <= handleDist) handle = 3;
                                else if (std::abs(localY - cy) <= handleDist && localX >= cx && localX <= cx + cw) handle = 4;
                                else if (std::abs(localY - (cy + ch)) <= handleDist && localX >= cx && localX <= cx + cw) handle = 5;
                                else if (std::abs(localX - cx) <= handleDist && localY >= cy && localY <= cy + ch) handle = 6;
                                else if (std::abs(localX - (cx + cw)) <= handleDist && localY >= cy && localY <= cy + ch) handle = 7;
                                else if (localX >= cx && localX <= cx + cw && localY >= cy && localY <= cy + ch) handle = 8;

                                if (handle >= 0) {
                                    m_draggingCropNodeId = hitNode->getId();
                                    m_draggingCropHandle = handle;
                                    m_cropDragStartWorldPos = worldPos;
                                    m_cropInitialBounds = QRectF(hitNode->getCropX(), hitNode->getCropY(), hitNode->getCropW(), hitNode->getCropH());
                                    return;
                                }
                            }
                        }
                    }
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageOutput) {
                    float nw = hitNode->getBounds().width;
                    float contentW = nw - 20.0f;
                    float contentH = hitNode->getBounds().height - hdrH - 16.0f;
                    float actionRowH = 34.0f;
                    float actionRowY = hdrH + 6.0f + contentH - actionRowH;
                    float batchBoxH = 42.0f;
                    float batchBoxY = actionRowY - batchBoxH - 8.0f;
                    float autoDownloadH = 18.0f;
                    float autoDownloadY = batchBoxY - autoDownloadH - 6.0f;
                    float aspectBoxH = 30.0f;
                    float aspectLabelH = 14.0f;
                    float aspectBoxY = autoDownloadY - aspectBoxH - 6.0f;
                    float aspectLabelY = aspectBoxY - aspectLabelH - 2.0f;
                    float modelBoxH = 30.0f;
                    float modelLabelH = 14.0f;
                    float modelBoxY = aspectLabelY - modelBoxH - 6.0f;
                    float modelLabelY = modelBoxY - modelLabelH - 2.0f;
                    float promptBoxH = 44.0f;
                    float promptBoxY = modelLabelY - promptBoxH - 8.0f;

                    // Top Bar (Provider & Quality/Format Pills)
                    float topBarY = hdrH + 6.0f;
                    float topBarH = 24.0f;
                    float imageBoxY = topBarY + topBarH + 6.0f;
                    float imageBoxH = std::max(60.0f, promptBoxY - imageBoxY - 8.0f);

                    if (localY >= topBarY && localY <= topBarY + topBarH) {
                        if (localX >= 10.0f && localX <= 96.0f) {
                            showProviderMenu(hitNode, event->pos());
                            return;
                        } else if (localX >= 10.0f + contentW - 96.0f && localX <= 10.0f + contentW) {
                            showQualityMenu(hitNode, event->pos());
                            return;
                        }
                    }

                    // 1. Click / Drag on Image Preview Box & Ratio Expands
                    if (localY >= imageBoxY && localY < imageBoxY + imageBoxH) {
                        if (hitNode->isGenerating()) {
                            generateImageForNode(hitNode); // Cancels generation
                            return;
                        }

                        std::string curImg = !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
                        if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
                            // Check Large Copy & Save Centered Buttons
                            float cx = 10.0f + contentW * 0.5f;
                            float cy = imageBoxY + imageBoxH * 0.5f;
                            QRectF bigCopy(cx - 36, cy - 16, 32, 32);
                            QRectF bigSave(cx + 4, cy - 16, 32, 32);

                            if (bigCopy.contains(localX, localY)) {
                                QImage img(QString::fromStdString(curImg));
                                if (!img.isNull()) QApplication::clipboard()->setImage(img);
                                emit statusMessageChanged("Image copied to clipboard");
                                return;
                            }
                            if (bigSave.contains(localX, localY)) {
                                QString defName = QFileInfo(QString::fromStdString(curImg)).fileName();
                                QString savePath = QFileDialog::getSaveFileName(this, "Save Image", defName, "Images (*.png *.jpg *.webp *.bmp);;All Files (*.*)");
                                if (!savePath.isEmpty()) {
                                    if (QFile::exists(savePath)) QFile::remove(savePath);
                                    if (QFile::copy(QString::fromStdString(curImg), savePath)) {
                                        emit statusMessageChanged(QString("Saved image to: %1").arg(savePath));
                                    }
                                }
                                return;
                            }

                            // Ratio expand pills at bottom right
                            float exY = imageBoxY + imageBoxH - 24.0f;
                            QRectF exp169(10.0f + contentW - 86.0f, exY, 38.0f, 18.0f);
                            QRectF exp916(10.0f + contentW - 44.0f, exY, 38.0f, 18.0f);
                            if (exp169.contains(localX, localY)) {
                                expandImageOutputRatio(hitNode, "16:9");
                                return;
                            }
                            if (exp916.contains(localX, localY)) {
                                expandImageOutputRatio(hitNode, "9:16");
                                return;
                            }
                        }

                        m_clickCandidateImageBox = true;
                        m_clickCandidateNodeId = hitNode->getId();
                        m_clickCandidateMousePos = event->pos();
                        if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
                            m_dragImageStartPos = event->pos();
                            m_dragImageCandidateNodeId = hitNode->getId();
                        }
                        return;
                    }

                    // 2. Click on Prompt Box -> in-node edit
                    if (localY >= promptBoxY && localY < promptBoxY + promptBoxH) {
                        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
                        return;
                    }

                    // 3. Click on Generation Model Select Box / Left / Right arrows
                    if (localY >= modelBoxY && localY < modelBoxY + modelBoxH) {
                        float leftArrowW = 28.0f;
                        float rightArrowW = 28.0f;
                        std::string curModel = hitNode->getModel();
                        if (curModel.empty()) curModel = "gemini-2.5-flash-image";

                        int curIdx = 0;
                        for (size_t i = 0; i < s_allImageModels.size(); ++i) {
                            if (s_allImageModels[i].id.toStdString() == curModel) {
                                curIdx = static_cast<int>(i);
                                break;
                            }
                        }

                        if (localX <= 10.0f + leftArrowW) {
                            int newIdx = (curIdx - 1 + static_cast<int>(s_allImageModels.size())) % static_cast<int>(s_allImageModels.size());
                            hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
                            return;
                        } else if (localX >= 10.0f + contentW - rightArrowW) {
                            int newIdx = (curIdx + 1) % static_cast<int>(s_allImageModels.size());
                            hitNode->setModel(s_allImageModels[newIdx].id.toStdString());
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged("Selected model: " + s_allImageModels[newIdx].label);
                            return;
                        } else {
                            showModelSelectionMenu(hitNode, event->pos());
                            return;
                        }
                    }

                    // 4. Click on Aspect Ratio Select Box / Left / Right arrows
                    if (localY >= aspectBoxY && localY < aspectBoxY + aspectBoxH) {
                        float leftArrowW = 28.0f;
                        float rightArrowW = 28.0f;
                        static const std::vector<QString> ratios = { "1:1", "16:9", "9:16", "4:3", "3:4" };
                        std::string curRatio = hitNode->getAspectRatio();
                        if (curRatio.empty()) curRatio = "1:1";

                        int curIdx = 0;
                        for (size_t i = 0; i < ratios.size(); ++i) {
                            if (ratios[i].toStdString() == curRatio) {
                                curIdx = static_cast<int>(i);
                                break;
                            }
                        }

                        if (localX <= 10.0f + leftArrowW) {
                            int newIdx = (curIdx - 1 + static_cast<int>(ratios.size())) % static_cast<int>(ratios.size());
                            hitNode->setAspectRatio(ratios[newIdx].toStdString());
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged("Selected Aspect Ratio: " + ratios[newIdx]);
                            return;
                        } else if (localX >= 10.0f + contentW - rightArrowW) {
                            int newIdx = (curIdx + 1) % static_cast<int>(ratios.size());
                            hitNode->setAspectRatio(ratios[newIdx].toStdString());
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged("Selected Aspect Ratio: " + ratios[newIdx]);
                            return;
                        } else {
                            showAspectRatioMenu(hitNode, event->pos());
                            return;
                        }
                    }

                    // 5. Click on Auto Download Checkbox
                    if (localY >= autoDownloadY && localY < autoDownloadY + autoDownloadH) {
                        hitNode->setAutoDownload(!hitNode->isAutoDownload());
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        update();
                        emit statusMessageChanged(hitNode->isAutoDownload() ? "Auto Download enabled" : "Auto Download disabled");
                        return;
                    }

                    // 6. Click on Batch API Mode Box
                    if (localY >= batchBoxY && localY < batchBoxY + batchBoxH) {
                        hitNode->setBatchApiMode(!hitNode->isBatchApiMode());
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        update();
                        emit statusMessageChanged(hitNode->isBatchApiMode() ? "Batch API Mode enabled (-50% cost)" : "Batch API Mode disabled (Real-time)");
                        return;
                    }

                    // 7. Click on Bottom Action Row
                    if (localY >= actionRowY && localY <= actionRowY + actionRowH) {
                        if (localX >= 10.0f && localX < 10.0f + contentW - 40.0f) {
                            generateImageForNode(hitNode);
                            return;
                        } else if (localX >= 10.0f + contentW - 34.0f && localX <= 10.0f + contentW) {
                            executeChainForNode(hitNode);
                            return;
                        }
                    }
                } else if (hitNode->getKind() == Canvas::NodeKind::ImageViewer || hitNode->getKind() == Canvas::NodeKind::ImageInput) {
                    float nw = hitNode->getBounds().width;
                    float nh = hitNode->getBounds().height;
                    QRectF imgBox(10, hdrH + 6.0f, nw - 20.0f, nh - (hdrH + 6.0f) - 10.0f);

                    if (hitNode->getKind() == Canvas::NodeKind::ImageViewer) {
                        auto gallery = hitNode->getGallerySources();
                        if (gallery.size() > 1) {
                            float pillW = 86.0f;
                            float pillH = 20.0f;
                            QRectF gPill(imgBox.right() - pillW - 8.0f, imgBox.bottom() - pillH - 8.0f, pillW, pillH);
                            if (gPill.contains(localX, localY)) {
                                if (localX <= gPill.left() + 22.0f) {
                                    hitNode->cycleGallery(-1);
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    m_imageLoader.queueLoad(hitNode->getId(), hitNode->getImagePathA(), true);
                                    update();
                                    emit statusMessageChanged(QString("Gallery %1 / %2").arg(hitNode->getGalleryIndex() + 1).arg(gallery.size()));
                                    return;
                                } else if (localX >= gPill.left() + 64.0f) {
                                    hitNode->cycleGallery(1);
                                    hitNode->markDirty();
                                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                                    m_imageLoader.queueLoad(hitNode->getId(), hitNode->getImagePathA(), true);
                                    update();
                                    emit statusMessageChanged(QString("Gallery %1 / %2").arg(hitNode->getGalleryIndex() + 1).arg(gallery.size()));
                                    return;
                                }
                            }
                        }
                    }

                    if (imgBox.contains(localX, localY)) {
                        m_clickCandidateImageBox = true;
                        m_clickCandidateNodeId = hitNode->getId();
                        m_clickCandidateMousePos = event->pos();
                        std::string curImg = !hitNode->getOutputImagePath().empty() ? hitNode->getOutputImagePath() : hitNode->getImagePathA();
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
                for (const auto& sEnt : selected) {
                    m_draggingInitialPositions.push_back({
                        sEnt->getId(),
                        Canvas::Point2D{sEnt->getBounds().x, sEnt->getBounds().y}
                    });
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

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);

    if (m_isOrbiting3D && (event->buttons() & Qt::LeftButton)) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_orbitingNodeId));
        if (node) {
            QPoint diff = event->pos() - m_orbitStartMousePos;
            float newYaw = m_orbitInitialYaw + static_cast<float>(diff.x()) * 0.75f;
            float newPitch = std::clamp(m_orbitInitialPitch + static_cast<float>(diff.y()) * 0.75f, -85.0f, 85.0f);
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
                std::string imgPath = !candNode->getOutputImagePath().empty() ? candNode->getOutputImagePath() : candNode->getImagePathA();
                if(candNode->getKind()==Canvas::NodeKind::ImageEditor) {
                    const auto bank=candNode->getProperty("editor_drag_source","output");
                    const auto& images=bank=="output"?candNode->getEditorOutputImages():(bank=="B"?candNode->getEditorInputImagesB():candNode->getEditorInputImages());
                    const int index=bank=="output"?candNode->getEditorSelectedOutputIndex():(bank=="B"?QString::fromStdString(candNode->getProperty("editor_selected_b_index","0")).toInt():candNode->getSelectedSourceFrameIndex());
                    imgPath=index>=0 && index<int(images.size())?images[index]:"";
                    if(imgPath.empty() && index==0)imgPath=bank=="output"?candNode->getOutputImagePath():(bank=="B"?candNode->getImagePathB():candNode->getImagePathA());
                }
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    auto* drag = new QDrag(this);
                    auto* mimeData = new QMimeData();

                    QList<QUrl> urls;
                    urls.append(QUrl::fromLocalFile(QString::fromStdString(imgPath)));
                    mimeData->setUrls(urls);
                    mimeData->setText(QString::fromStdString(imgPath));

                    QImage fullImg(QString::fromStdString(imgPath));
                    if (!fullImg.isNull()) {
                        mimeData->setImageData(fullImg);
                        QImage preview = fullImg.scaled(100, 100, Qt::KeepAspectRatio, Qt::SmoothTransformation);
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

    if (m_isDraggingEntities && (event->pos() - m_clickCandidateMousePos).manhattanLength() >= QApplication::startDragDistance()) {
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
            for (const auto& [cid, conn] : m_scene.getAllConnections()) {
                conn->setHovered(cid == hitCid);
            }
            m_hoveredConnectionId = hitCid;
        }

        if (hitCid != 0) {
            StyledTooltip::showTooltip("Sever Connection", event->globalPosition().toPoint(), TooltipPlacement::AboveCursor, "Click to Cut");
            setCursor(Qt::PointingHandCursor);
        } else {
            StyledTooltip::hideCanvasTooltip();
            setCursor(Qt::CrossCursor);
        }
        m_lastMousePos = event->pos();
        return;
    } else if (m_hoveredConnectionId != 0) {
        for (const auto& [cid, conn] : m_scene.getAllConnections()) {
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
        const auto* startPort = startNode ? startNode->findPort(m_connectingStartPortId) : nullptr;

        // Find candidate compatible input port under cursor to highlight and magnetic-snap
        auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 40.0f, worldPos.y - 40.0f, 80.0f, 80.0f});
        for (const auto& ent : nearby) {
            if (ent && ent->getId() != m_connectingStartNodeId) {
                auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
                if (targetNode && !targetNode->isCollapsed()) {
                    const auto* targetPort = targetNode->hitTestPort(worldPos.x, worldPos.y, 22.0f);
                    if (targetPort && targetPort->direction == Canvas::PortDirection::Input) {
                        // Strict type compatibility check
                        if (startPort && m_scene.canConnect(startNode->getId(), startPort->id, targetNode->getId(), targetPort->id)) {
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
            float minW = (node->getKind() == Canvas::NodeKind::TextInput) ? 380.0f : ((node->getKind() == Canvas::NodeKind::ImageOutput) ? 360.0f : 220.0f);
            float minH = (node->getKind() == Canvas::NodeKind::TextInput) ? 240.0f : ((node->getKind() == Canvas::NodeKind::ImageOutput) ? 460.0f : (node->getHeaderHeight() + 70.0f));
            if(node->getKind()==Canvas::NodeKind::ImageEditor) {minW=1040.0f;minH=700.0f;}
            float newW = std::max(minW, m_resizeInitialBounds.width + dx);
            float newH = std::max(minH, m_resizeInitialBounds.height + dy);

            if (m_snapToGrid) {
                newW = std::max(minW, std::round(newW / 20.0f) * 20.0f);
                newH = std::max(minH, std::round(newH / 20.0f) * 20.0f);
            }

            node->setBounds(Canvas::Rect{m_resizeInitialBounds.x, m_resizeInitialBounds.y, newW, newH});
            node->updatePortLayout();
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
                if (m_draggingCropHandle == 0 || m_draggingCropHandle == 3 || m_draggingCropHandle == 6) { // Left (NW, SW, W)
                    float newX = std::clamp(nx + dx, 0.0f, nx + nw - 0.05f);
                    nw += nx - newX;
                    nx = newX;
                }
                if (m_draggingCropHandle == 1 || m_draggingCropHandle == 2 || m_draggingCropHandle == 7) { // Right (NE, SE, E)
                    nw = std::clamp(nw + dx, 0.05f, 1.0f - nx);
                }
                if (m_draggingCropHandle == 0 || m_draggingCropHandle == 1 || m_draggingCropHandle == 4) { // Top (NW, NE, N)
                    float newY = std::clamp(ny + dy, 0.0f, ny + nh - 0.05f);
                    nh += ny - newY;
                    ny = newY;
                }
                if (m_draggingCropHandle == 2 || m_draggingCropHandle == 3 || m_draggingCropHandle == 5) { // Bottom (SE, SW, S)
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

                    float myPointsX[3] = { curTargetX, curTargetX + targetW * 0.5f, curTargetX + targetW };
                    float myPointsY[3] = { curTargetY, curTargetY + targetH * 0.5f, curTargetY + targetH };

                    for (const auto& [otherId, otherEnt] : m_scene.getAllEntities()) {
                        if (otherId == draggedEnt->getId() || !otherEnt) continue;
                        const Canvas::Rect& ob = otherEnt->getBounds();

                        float otherPointsX[3] = { ob.x, ob.x + ob.width * 0.5f, ob.x + ob.width };
                        float otherPointsY[3] = { ob.y, ob.y + ob.height * 0.5f, ob.y + ob.height };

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
                                    bestGuideX = { true, guidePos, yStart, yEnd };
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
                                    bestGuideY = { false, guidePos, xStart, xEnd };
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
                        float finalX = std::round((m_draggingInitialPositions[0].initialPos.x + effectiveDx) / 20.0f) * 20.0f;
                        effectiveDx = finalX - m_draggingInitialPositions[0].initialPos.x;
                    }
                    if (!snappedY) {
                        float finalY = std::round((m_draggingInitialPositions[0].initialPos.y + effectiveDy) / 20.0f) * 20.0f;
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

        for (const auto& item : m_draggingInitialPositions) {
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

    if (window() && !window()->isMaximized() && !window()->isFullScreen()) {
        QPoint winLocal = window()->mapFromGlobal(event->globalPosition().toPoint());
        const int border = 10;
        if (winLocal.x() <= border || winLocal.x() >= window()->width() - border ||
            winLocal.y() <= border || winLocal.y() >= window()->height() - border) {
            m_lastMousePos = event->pos();
            return;
        }
    }

    // Dynamic Hover Cursor and Socket Highlights when no buttons are pressed
    auto nearby = m_scene.queryInRect(Canvas::Rect{worldPos.x - 40.0f, worldPos.y - 40.0f, 80.0f, 80.0f});

    // 1. Check Ports
    Canvas::EntityId hitPortNodeId = 0;
    std::string hitPortId = "";
    for (const auto& ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            const auto* hp = node->hitTestPort(worldPos.x, worldPos.y, 14.0f);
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
            const auto* p = targetNode->findPort(hitPortId);
            if (p) {
                QString typeStr = (p->dataType == Canvas::PortDataType::Image || p->dataType == Canvas::PortDataType::Control) ? "Image" : "Text";
                QString dirStr = (p->direction == Canvas::PortDirection::Output) ? "Output Port" : "Input Port";
                QString hintStr = (p->direction == Canvas::PortDirection::Output) ? "Drag to Connect" : (p->isConnected ? "Drag to Disconnect" : "Accepts " + typeStr);
                StyledTooltip::showTooltip(
                    QString("%1: %2 (%3)").arg(dirStr, QString::fromStdString(p->name), typeStr),
                    event->globalPosition().toPoint(),
                    TooltipPlacement::AboveCursor,
                    hintStr
                );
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
    for (const auto& ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node && !node->isCollapsed() && node->getKind() != Canvas::NodeKind::RerouteDot) {
            float rx = node->getBounds().x + node->getBounds().width;
            float ry = node->getBounds().y + node->getBounds().height;
            if (worldPos.x >= rx - 18.0f && worldPos.x <= rx + 4.0f &&
                worldPos.y >= ry - 18.0f && worldPos.y <= ry + 4.0f) {
                hitResizeId = node->getId();
                break;
            }
        }
    }

    if (m_hoveredResizeNodeId != hitResizeId) {
        if (m_hoveredResizeNodeId != 0) {
            auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
            if (prevNode) {
                prevNode->setResizeGripHovered(false);
            }
        }
        m_hoveredResizeNodeId = hitResizeId;
        if (m_hoveredResizeNodeId != 0) {
            auto currNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
            if (currNode) {
                currNode->setResizeGripHovered(true);
            }
        }
        update();
    }

    if (hitResizeId != 0) {
        StyledTooltip::showTooltip("Resize Node", event->globalPosition().toPoint(), TooltipPlacement::AboveCursor, "Drag Corner");
        setCursor(Qt::SizeFDiagCursor); // Resize diagonal cursor
        m_lastMousePos = event->pos();
        return;
    }

    // 3. Check Entity Hover & Header Button Hover
    Canvas::EntityId hitHeaderNodeId = 0;
    int hitHeaderBtn = -1;

    auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
    if (hitEntity) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (node) {
            float localX = worldPos.x - node->getBounds().x;
            float localY = worldPos.y - node->getBounds().y;
            float nw = node->getBounds().width;
            float hdrH = node->getHeaderHeight();

            if (localY <= hdrH) {
                float chevCx = 21.0f;
                float pinCx = 43.0f;
                float rightMargin = 22.0f;

                // Check Left Controls: Collapse Chevron
                if (std::abs(localX - chevCx) <= 10.0f) {
                    hitHeaderNodeId = node->getId();
                    hitHeaderBtn = 10;
                    setCursor(Qt::PointingHandCursor);
                }
                // Pin Button
                else if (std::abs(localX - pinCx) <= 10.0f) {
                    hitHeaderNodeId = node->getId();
                    hitHeaderBtn = 11;
                    setCursor(Qt::PointingHandCursor);
                }
                else {
                    // Check Right Action Buttons (0..9) (20px pitch)
                    bool foundBtn = false;
                    for (int i = 0; i < 10; ++i) {
                        float btnCx = nw - rightMargin - (i * 20.0f);
                        if (std::abs(localX - btnCx) <= 10.0f) {
                            hitHeaderNodeId = node->getId();
                            hitHeaderBtn = i;
                            foundBtn = true;
                            setCursor(Qt::PointingHandCursor);
                            break;
                        }
                    }
                    if (!foundBtn) {
                        setCursor(Qt::ArrowCursor);
                    }
                }
            } else {
                // Body: Buttons / Links vs Text input
                if (node->getKind() == Canvas::NodeKind::TextInput) {
                    if (localY <= hdrH + 34.0f) {
                        setCursor(Qt::PointingHandCursor); // Library toolbar
                    } else {
                        setCursor(Qt::IBeamCursor); // Text edit
                    }
                } else if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    if (localY >= node->getBounds().height - 46.0f || localY <= hdrH + 100.0f) {
                        setCursor(Qt::PointingHandCursor);
                    } else {
                        setCursor(Qt::IBeamCursor);
                    }
                } else if (node->getKind() == Canvas::NodeKind::ImageOutput || node->getKind() == Canvas::NodeKind::ImageViewer || node->getKind() == Canvas::NodeKind::ImageInput) {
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

    if (hitEntity) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (node && !node->isCollapsed()) {
            float localX = worldPos.x - node->getBounds().x;
            float localY = worldPos.y - node->getBounds().y;
            float nw = node->getBounds().width;
            float nh = node->getBounds().height;
            float hdrH = node->getHeaderHeight();

            if (localY > hdrH) {
                std::string imgPath = !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    QRectF imgBox;
                    if (node->getKind() == Canvas::NodeKind::ImageViewer || node->getKind() == Canvas::NodeKind::ImageInput) {
                        imgBox = QRectF(10, hdrH + 6.0f, nw - 20.0f, nh - (hdrH + 6.0f) - 10.0f);
                    } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                        float contentH = nh - hdrH - 16.0f;
                        float actionRowH = 34.0f;
                        float actionRowY = hdrH + 6.0f + contentH - actionRowH;
                        float batchBoxH = 42.0f;
                        float batchBoxY = actionRowY - batchBoxH - 8.0f;
                        float autoDownloadH = 18.0f;
                        float autoDownloadY = batchBoxY - autoDownloadH - 6.0f;
                        float aspectBoxH = 30.0f;
                        float aspectLabelH = 14.0f;
                        float aspectBoxY = autoDownloadY - aspectBoxH - 6.0f;
                        float aspectLabelY = aspectBoxY - aspectLabelH - 2.0f;
                        float modelBoxH = 30.0f;
                        float modelLabelH = 14.0f;
                        float modelBoxY = aspectLabelY - modelBoxH - 6.0f;
                        float modelLabelY = modelBoxY - modelLabelH - 2.0f;
                        float promptBoxH = 44.0f;
                        float promptBoxY = modelLabelY - promptBoxH - 8.0f;
                        float imageBoxY = hdrH + 6.0f;
                        float imageBoxH = std::max(60.0f, promptBoxY - imageBoxY - 8.0f);
                        imgBox = QRectF(10, imageBoxY, nw - 20.0f, imageBoxH);
                    }

                    if (imgBox.isValid() && imgBox.contains(localX, localY)) {
                        hitImageNodeId = node->getId();
                        float pillW = 76.0f;
                        float pillH = 26.0f;
                        float pillX = imgBox.right() - pillW - 6.0f;
                        float pillY = imgBox.top() + 6.0f;
                        QRectF pillRect(pillX, pillY, pillW, pillH);

                        if (pillRect.contains(localX, localY)) {
                            int bIdx = static_cast<int>((localX - (pillX + 4.0f)) / 23.0f);
                            hitImageBtn = std::clamp(bIdx, 0, 2);
                            setCursor(Qt::PointingHandCursor);
                        } else {
                            setCursor(Qt::OpenHandCursor);
                        }
                    }
                }
            }
        }
    }

    // Update Hovered Image Action Bar across nodes
    if (m_hoveredImageNodeId != hitImageNodeId || m_hoveredImageActionBtn != hitImageBtn) {
        if (m_hoveredImageNodeId != 0) {
            auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
            if (prevNode) {
                prevNode->setImageAreaHovered(false);
                prevNode->setHoveredImageActionBtn(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
            }
        }
        m_hoveredImageNodeId = hitImageNodeId;
        m_hoveredImageActionBtn = hitImageBtn;
        if (m_hoveredImageNodeId != 0) {
            auto currNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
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
            auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
            if (prevNode) {
                prevNode->setHoveredHeaderButton(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
            }
        }
        m_hoveredHeaderNodeId = hitHeaderNodeId;
        m_hoveredHeaderButton = hitHeaderBtn;
        if (m_hoveredHeaderNodeId != 0) {
            auto currNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
            if (currNode) {
                currNode->setHoveredHeaderButton(hitHeaderBtn);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(currNode->getId());
            }
        }
        update();
    }

    if (hitImageBtn >= 0) {
        QPoint gp = event->globalPosition().toPoint();
        switch (hitImageBtn) {
            case 0: StyledTooltip::showTooltip("Download Image", gp, TooltipPlacement::AboveCursor, "Save", "Save image to disk"); break;
            case 1: StyledTooltip::showTooltip("Copy Image", gp, TooltipPlacement::AboveCursor, "Ctrl+C", "Copy image to clipboard"); break;
            case 2: StyledTooltip::showTooltip("Clear Image", gp, TooltipPlacement::AboveCursor, "Delete", "Remove image from node"); break;
        }
    } else if (hitHeaderBtn >= 0) {
        QPoint gp = event->globalPosition().toPoint();
        switch (hitHeaderBtn) {
            case 10: StyledTooltip::showTooltip("Collapse / Expand Node", gp, TooltipPlacement::AboveCursor, "Click"); break;
            case 11: StyledTooltip::showTooltip("Pin Node (Always on Top)", gp, TooltipPlacement::AboveCursor, "Click"); break;
            case 0: StyledTooltip::showTooltip("Close Node", gp, TooltipPlacement::AboveCursor, "Delete", "Remove node from canvas"); break;
            case 1: StyledTooltip::showTooltip("Detach Mini-App Inspector", gp, TooltipPlacement::AboveCursor, "Popout", "Open node in standalone dialog"); break;
            case 2: StyledTooltip::showTooltip("Sever All Connections", gp, TooltipPlacement::AboveCursor, "Cut", "Disconnect all wires"); break;
            case 3: StyledTooltip::showTooltip("Duplicate Node", gp, TooltipPlacement::AboveCursor, "Ctrl+D", "Create copy of node"); break;
            case 4: StyledTooltip::showTooltip("Duplicate with Content", gp, TooltipPlacement::AboveCursor, "+", "Clone node including prompt and outputs"); break;
            case 5: StyledTooltip::showTooltip("Copy Node Content", gp, TooltipPlacement::AboveCursor, "Ctrl+C", "Copy prompt/image to clipboard"); break;
            case 6: StyledTooltip::showTooltip("Paste Clipboard Content", gp, TooltipPlacement::AboveCursor, "Ctrl+V", "Paste text/image into node"); break;
            case 7: StyledTooltip::showTooltip("Clear Node Content", gp, TooltipPlacement::AboveCursor, "Trash", "Reset prompt and generated images"); break;
            case 8: StyledTooltip::showTooltip("Rename Node", gp, TooltipPlacement::AboveCursor, "F2", "Edit node title"); break;
            case 9: StyledTooltip::showTooltip("Node Help & Presets", gp, TooltipPlacement::AboveCursor, "?", "Show parameters and guidance"); break;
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

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_textController.isActive()) {
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float w = static_cast<float>(width());
            float h = static_cast<float>(height());
            Canvas::Point2D worldPos = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            m_textController.handleMouseRelease(QPointF(localX, localY), event->button());
        }
    }

    m_dragImageCandidateNodeId = 0;
    m_isOrbiting3D = false;
    m_orbitingNodeId = 0;

    if (m_clickCandidateImageBox && m_clickCandidateNodeId != 0) {
        bool wasClick = (event->pos() - m_clickCandidateMousePos).manhattanLength() < QApplication::startDragDistance();
        Canvas::EntityId candId = m_clickCandidateNodeId;
        m_clickCandidateImageBox = false;
        m_clickCandidateNodeId = 0;

        if (wasClick && event->button() == Qt::LeftButton) {
            auto candNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(candId));
            if (candNode) {
                std::string curImg = !candNode->getOutputImagePath().empty() ? candNode->getOutputImagePath() : candNode->getImagePathA();
                if (!curImg.empty() && QFile::exists(QString::fromStdString(curImg))) {
                    openImageViewerForNode(candNode);
                } else {
                    QString selFile = QFileDialog::getOpenFileName(this, "Select Image", "", "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tiff)");
                    if (!selFile.isEmpty()) {
                        candNode->setImagePathA(selFile.toStdString());
                        if (candNode->getKind() == Canvas::NodeKind::ImageViewer || candNode->getKind() == Canvas::NodeKind::ImageInput) {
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
        Canvas::Point2D endWorld = m_camera.screenToWorld(static_cast<float>(event->pos().x()), static_cast<float>(event->pos().y()), w, h);
        Canvas::Point2D startWorld = m_cutStartWorldPos;

        // Check intersections with all connections (orthogonal & bezier)
        std::vector<Canvas::ConnectionId> toRemove;
        for (const auto& [cid, conn] : m_scene.getAllConnections()) {
            auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getFromNodeId()));
            auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(conn->getToNodeId()));
            if (!fromNode || !toNode) continue;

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
                if (targetNode && !targetNode->isCollapsed()) {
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

                                // If target input already has a connection, disconnect existing first
                                for (const auto& [cid, existingConn] : m_scene.getAllConnections()) {
                                    if (existingConn->getToNodeId() == toId && existingConn->getToPortId() == toPId) {
                                        m_commandHistory.executeCommand(std::make_unique<Commands::DeleteConnectionCommand>(&m_scene, existingConn));
                                        break;
                                    }
                                }

                                Canvas::PortDataType connType = (startPort->direction == Canvas::PortDirection::Output) ? startPort->dataType : targetPort->dataType;
                                auto conn = m_scene.addConnection(fromId, fromPId, toId, toPId, connType);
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
        setCursor(Qt::ArrowCursor);
    }

    if (m_isDraggingEntities) {
        m_isDraggingEntities = false;
        m_activeSmartGuides.clear();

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
                float localX = worldPos.x - node->getBounds().x;
                float localY = worldPos.y - node->getBounds().y;
                float hdrH = node->getHeaderHeight();
                float nw = node->getBounds().width;

                if (localY <= hdrH) {
                    float chevCx = 21.0f;
                    float pinCx = 43.0f;
                    float rightMargin = 22.0f;

                    // Check if double-click hit any of the header buttons
                    bool hitBtn = (std::abs(localX - chevCx) <= 10.0f) || (std::abs(localX - pinCx) <= 10.0f);
                    if (!hitBtn) {
                        for (int i = 0; i < 10; ++i) {
                            float btnCx = nw - rightMargin - (i * 20.0f);
                            if (std::abs(localX - btnCx) <= 10.0f) {
                                hitBtn = true;
                                break;
                            }
                        }
                    }

                    // Only toggle collapse when double-clicking FREE header space (not buttons)
                    if (!hitBtn) {
                        node->setCollapsed(!node->isCollapsed());
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        emit statusMessageChanged(node->isCollapsed() ? "Node collapsed" : "Node expanded");
                    }
                    return;
                }

                auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
                if (hitField) {
                    if (!m_textController.isActive() || m_textController.getActiveNodeId() != node->getId() || m_textController.getActiveFieldKey() != hitField->fieldKey) {
                        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
                    }
                    m_textController.handleMouseDoubleClick(QPointF(localX, localY));
                    return;
                }

                // If double-clicking body of text/note node -> activate inline editor
                if (node->getKind() == Canvas::NodeKind::TextInput || node->getKind() == Canvas::NodeKind::Note) {
                    startInlineTextEdit(node);
                    return;
                }

                if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    if(localX>=402) {
                        const auto& images=node->getEditorOutputImages();const int frame=node->getEditorSelectedOutputIndex();
                        const auto path=QString::fromStdString(frame>=0 && frame<int(images.size())?images[frame]:(frame==0?node->getOutputImagePath():""));
                        if(!path.isEmpty()){auto* viewer=new ImageViewerModal(path,this);viewer->setAttribute(Qt::WA_DeleteOnClose);viewer->show();}
                    } else if(Canvas::EditorCanvasPaging::inputCell(*node,QPointF(localX,localY))>=0) {
                        if(Canvas::EditorCanvasPaging::sourceB(*node)) {
                            const int index=Canvas::EditorCanvasPaging::inputCell(*node,QPointF(localX,localY));const auto& inputs=Canvas::EditorCanvasPaging::inputs(*node);
                            const auto path=QString::fromStdString(index<int(inputs.size())?inputs[index]:(index==0?node->getImagePathB():""));
                            if(!path.isEmpty()){auto* viewer=new ImageViewerModal(path,this);viewer->setAttribute(Qt::WA_DeleteOnClose);viewer->show();}
                        } else openImageEditorForNode(node);
                    } else openNodeInspector(node);
                    return;
                } else if (node->getKind() == Canvas::NodeKind::ImageViewer || node->getKind() == Canvas::NodeKind::ImageInput || node->getKind() == Canvas::NodeKind::MediaViewer) {
                    if (!node->getImagePathA().empty() && QFile::exists(QString::fromStdString(node->getImagePathA()))) {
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
                auto* dlg = new ImageViewerModal(QString::fromStdString(img->getFilePath()), this);
                dlg->show();
                dlg->raise();
                dlg->activateWindow();
                return;
            }
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void CanvasWidget::openImageEditorForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    if(node->isGenerating()) {emit statusMessageChanged("Stop node generation before editing its mask.");return;}
    const int frame=std::clamp(node->getSelectedSourceFrameIndex(),0,63);
    const auto& sources=node->getEditorInputImages();
    QString imgPath=QString::fromStdString(frame<int(sources.size())?sources[frame]:(frame==0?node->getImagePathA():""));
    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        imgPath = QFileDialog::getOpenFileName(this, "Select Base Image for Inpainting", "", "Image Files (*.png *.jpg *.jpeg *.webp)");
        if (imgPath.isEmpty()) return;
    }

    auto* dlg = new ImageEditorModal(imgPath, this);
    dlg->setGenerationSettings(QString::fromStdString(node->getModel()),QString::fromStdString(node->getAspectRatio()),QString::fromStdString(node->getResolution()));
    dlg->setInitialPrompt(QString::fromStdString(node->getContentText()));
    if(node->getProperty("editor_mask_source","")==imgPath.toStdString())dlg->setInitialMask(QString::fromStdString(node->getProperty("editor_mask_path","")));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    connect(dlg, &QDialog::accepted, this, [this, node, dlg, frame, imgPath]() {
        if (dlg->isApplied()) {
            if(node->isGenerating())return;
            auto inputs=node->getEditorInputImages();if(frame>=int(inputs.size()))inputs.resize(frame+1);inputs[frame]=dlg->sourcePath().toStdString();node->setEditorInputImages(inputs);if(frame==0)node->setImagePathA(dlg->sourcePath().toStdString());
            node->setProperty("editor_mask_path",dlg->maskPath().toStdString());
            node->setProperty("editor_mask_frame",std::to_string(frame));node->setProperty("editor_mask_source",dlg->sourcePath().toStdString());
            if(!dlg->getPrompt().isEmpty())node->setContentText(dlg->getPrompt().toStdString());
            if(!dlg->outputPath().isEmpty()) {auto outputs=node->getEditorOutputImages();if(frame>=int(outputs.size()))outputs.resize(frame+1);outputs[frame]=dlg->outputPath().toStdString();node->setEditorOutputImages(outputs);node->setOutputImagePath(dlg->outputPath().toStdString());node->addHistoryOutput(dlg->outputPath().toStdString());}
            if(m_scene.getEntity(node->getId())==node) { node->markDirty(); m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId()); update(); }
            emit statusMessageChanged(QString("Inpainting mask applied to: %1").arg(QString::fromStdString(node->getTitle())));
        }
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void CanvasWidget::openImageViewerForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    QStringList sources;
    int initialIdx = 0;

    // 1. Check if node has multiple gallery sources
    auto gallery = node->getGallerySources();
    if (!gallery.empty()) {
        for (const auto& g : gallery) {
            if (QFile::exists(QString::fromStdString(g))) {
                sources << QString::fromStdString(g);
            }
        }
        initialIdx = std::clamp(node->getGalleryIndex(), 0, std::max(0, static_cast<int>(sources.size() - 1)));
    }

    // 2. Check if node has output images collection (e.g. ImageOutput or AI Image Editor)
    if (sources.isEmpty()) {
        auto outImgs = node->getEditorOutputImages();
        for (const auto& oi : outImgs) {
            if (QFile::exists(QString::fromStdString(oi))) {
                sources << QString::fromStdString(oi);
            }
        }
        initialIdx = 0;
    }

    // 3. Check batch files if ImageInput in batch mode
    if (sources.isEmpty() && node->getImageInputMode() == 4) {
        auto bFiles = node->getBatchFiles();
        for (const auto& bf : bFiles) {
            if (QFile::exists(QString::fromStdString(bf))) {
                sources << QString::fromStdString(bf);
            }
        }
        initialIdx = std::clamp(node->getSelectedBatchIndex(), 0, std::max(0, static_cast<int>(sources.size() - 1)));
    }

    // 4. Fallback to single primary image path
    if (sources.isEmpty()) {
        std::string path = !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
        if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
            sources << QString::fromStdString(path);
            initialIdx = 0;
        }
    }

    if (!sources.isEmpty()) {
        auto* dlg = new ImageViewerModal(sources, initialIdx, this);
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    }
}

void CanvasWidget::openThreeDViewerForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    QString modelUrl = QString::fromStdString(node->getProperty("threed_model_url", ""));
    if (modelUrl.isEmpty()) {
        modelUrl = QString::fromStdString(node->getProperty("output_mesh_path", ""));
    }
    QString previewPath = QString::fromStdString(node->getOutputImagePath());
    if (previewPath.isEmpty()) {
        previewPath = QString::fromStdString(node->getImagePathA());
    }
    auto* dlg = new UI::ThreeDViewerModal(modelUrl, previewPath, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void CanvasWidget::openComfyWorkflowModalForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;
    auto* dlg = new UI::ComfyWorkflowModal(node, this, m_documentId+":"+QString::number(node->getId()));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &QDialog::accepted, this, [this, node]() {
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void CanvasWidget::handleGeminiChatMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float hdrH = node->getHeaderHeight();
    float contentW = nw - 20.0f;

    float subHeaderY = hdrH + 6.0f;
    float subHeaderH = 30.0f;
    float modelW = 64.0f;
    float tabsW = contentW - modelW - 8.0f;
    QRectF tabsRect(10.0f, subHeaderY, tabsW, subHeaderH);
    QRectF modelRect(tabsRect.right() + 8.0f, subHeaderY, modelW, subHeaderH);

    float composerH = 92.0f;
    float composerY = nh - composerH - 12.0f;
    QRectF composerRect(10.0f, composerY, contentW, composerH);

    // 1. Clicks on persona tabs
    if (tabsRect.contains(localX, localY)) {
        const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
        float tabItemW = tabsW / std::max(1.0f, static_cast<float>(personas.size()));
        int idx = static_cast<int>((localX - tabsRect.left()) / tabItemW);
        if (idx >= 0 && idx < static_cast<int>(personas.size())) {
            state.style = personas[idx].id;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return;
    }

    // 2. Clicks on model switch
    if (modelRect.contains(localX, localY)) {
        if (localX < modelRect.left() + modelRect.width() * 0.5f) {
            state.model = "flash";
        } else {
            state.model = "pro";
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // 3. Clicks on composer area or its buttons
    if (composerRect.contains(localX, localY)) {
        float btnW = 28.0f;
        float btnColX = composerRect.right() - btnW - 6.0f;
        float btnYStart = composerRect.top() + 4.0f;
        float btnH = 18.0f;
        float btnGap = 3.0f;

        QRectF pasteBtn(btnColX, btnYStart, btnW, btnH);
        QRectF attachBtn(btnColX, btnYStart + (btnH + btnGap), btnW, btnH);
        QRectF searchBtn(btnColX, btnYStart + (btnH + btnGap) * 2.0f, btnW, btnH);
        QRectF sendBtn(btnColX, btnYStart + (btnH + btnGap) * 3.0f, btnW, btnH);

        if (pasteBtn.contains(localX, localY)) {
            const QClipboard* clipboard = QGuiApplication::clipboard();
            const QMimeData* mimeData = clipboard ? clipboard->mimeData() : nullptr;
            if (mimeData) {
                if (mimeData->hasImage()) {
                    QImage img = qvariant_cast<QImage>(mimeData->imageData());
                    if (!img.isNull()) {
                        QByteArray bytes;
                        QBuffer buf(&bytes);
                        buf.open(QIODevice::WriteOnly);
                        img.save(&buf, "PNG");
                        Core::Chat::ChatAttachment att;
                        att.name = "clipboard_image.png";
                        att.type = "image/png";
                        att.data = "data:image/png;base64," + QString::fromLatin1(bytes.toBase64()).toStdString();
                        state.attachments.push_back(att);
                        state.saveToNode(*node);
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        update();
                        return;
                    }
                } else if (mimeData->hasText()) {
                    state.currentInput += mimeData->text().toStdString();
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
            }
            return;
        }

        if (attachBtn.contains(localX, localY)) {
            QString path = QFileDialog::getOpenFileName(this, "Attach Image", QString(), "Images (*.png *.jpg *.jpeg *.webp);;All Files (*.*)");
            if (!path.isEmpty()) {
                Core::Chat::ChatAttachment att;
                att.name = QFileInfo(path).fileName().toStdString();
                att.type = (path.endsWith(".jpg", Qt::CaseInsensitive) || path.endsWith(".jpeg", Qt::CaseInsensitive)) ? "image/jpeg" : "image/png";
                att.data = path.toStdString();
                state.attachments.push_back(att);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
            }
            return;
        }

        if (searchBtn.contains(localX, localY)) {
            state.useSearch = !state.useSearch;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }

        if (sendBtn.contains(localX, localY)) {
            finishInNodeTextEdit();
            sendChatMessageForNode(node->getId());
            return;
        }

        // Inside text field area
        startInNodeTextEdit(node, "chat_input", QPointF(localX, localY));
        return;
    }
}

void CanvasWidget::sendChatMessageForNode(Canvas::EntityId nodeId) {
    auto ent = m_scene.getEntity(nodeId);
    auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
    if (!node || node->isGenerating()) return;

    Core::Chat::ChatNodeState state = Core::Chat::ChatNodeState::fromNode(*node);
    if (state.currentInput.empty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == nodeId && conn->getToPortId() == "in_query") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    state.currentInput = srcNode->getContentText();
                    break;
                }
            }
        }
    }

    if (state.currentInput.empty() && state.attachments.empty()) {
        emit statusMessageChanged("Cannot send empty chat message.");
        return;
    }

    Core::Chat::ChatMessage userMsg;
    userMsg.role = "user";
    userMsg.content = state.currentInput;
    for (const auto& att : state.attachments) {
        if (!att.data.empty()) userMsg.images.push_back(att.data);
    }
    state.messages.push_back(userMsg);
    state.currentInput.clear();
    state.attachments.clear();

    node->setGenerating(true);
    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
    update();

    Services::GeminiChatService::instance().sendChatTurn(
        state,
        [this, nodeId, token = m_scene.lifetime()](bool success, const Core::Chat::ChatNodeState& newState, const QString& errorMsg) {
            if (token.expired()) return;
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setGenerating(false);
            if (success) {
                newState.saveToNode(*n);
                emit statusMessageChanged("Gemini response received");
            } else {
                emit statusMessageChanged("Gemini chat error: " + errorMsg);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handlePromptProcessorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF inputRect, outputRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") inputRect = f.bounds;
        else if (f.fieldKey == "instructions") outputRect = f.bounds;
    }

    // 1. Input section buttons: Random Word (nw - 54) and Paste (nw - 32)
    QRectF randomBtnRect(nw - 54.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
    if (randomBtnRect.contains(localX, localY)) {
        std::string word = Core::Text::PromptProcessorNodeState::getRandomWord("en");
        if (!state.inputPrompt.empty()) {
            state.inputPrompt += ", " + word;
        } else {
            state.inputPrompt = word;
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        emit statusMessageChanged("Added random words to prompt");
        update();
        return;
    }

    QRectF pasteBtnRect(nw - 32.0f, inputRect.top() - 19.0f, 18.0f, 18.0f);
    if (pasteBtnRect.contains(localX, localY)) {
        QString text = QApplication::clipboard()->text();
        if (!text.isEmpty()) {
            if (!state.inputPrompt.empty()) {
                state.inputPrompt += ", " + text.toStdString();
            } else {
                state.inputPrompt = text.toStdString();
            }
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            emit statusMessageChanged("Pasted from clipboard");
            update();
        }
        return;
    }

    // 2. Input textfield
    if (inputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }

    // 3. Output section buttons: Copy (nw - 54) and Save (nw - 32)
    QRectF copyBtnRect(nw - 54.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.prompt.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.prompt));
            emit statusMessageChanged("Copied enhanced prompt to clipboard");
        }
        return;
    }

    QRectF saveBtnRect(nw - 32.0f, outputRect.top() - 19.0f, 18.0f, 18.0f);
    if (saveBtnRect.contains(localX, localY)) {
        if (!state.prompt.empty()) {
            Services::PromptLibrary::instance().add("Enhanced Prompt", QString::fromStdString(state.prompt));
            emit statusMessageChanged("Saved prompt to library");
        }
        return;
    }

    // 4. Output textfield
    if (outputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "instructions", QPointF(localX, localY));
        return;
    }

    // 5. Checkboxes row (Safe Prompt & Technical Details)
    float chkY = outputRect.bottom() + 6.0f;
    QRectF safeChkRect(12.0f, chkY, 100.0f, 16.0f);
    if (safeChkRect.contains(localX, localY)) {
        state.safePrompt = !state.safePrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    QRectF techChkRect(125.0f, chkY, 120.0f, 16.0f);
    if (techChkRect.contains(localX, localY)) {
        state.technicalPrompt = !state.technicalPrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // 6. Bottom action bar (Model toggle, Enhance button, Chain button)
    float barY = nh - 42.0f;
    float barH = 32.0f;
    QRectF modelRect(12.0f, barY, 80.0f, barH);
    if (modelRect.contains(localX, localY)) {
        if (localX < modelRect.left() + modelRect.width() * 0.5f) {
            state.model = "flash";
        } else {
            state.model = "pro";
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    float chainBtnW = 32.0f;
    float enhBtnX = modelRect.right() + 6.0f;
    float enhBtnW = nw - enhBtnX - chainBtnW - 18.0f;
    QRectF enhBtnRect(enhBtnX, barY, enhBtnW, barH);
    if (enhBtnRect.contains(localX, localY)) {
        triggerPromptProcessorEnhance(node);
        return;
    }

    QRectF chainBtnRect(nw - chainBtnW - 12.0f, barY, chainBtnW, barH);
    if (chainBtnRect.contains(localX, localY)) {
        executeChainForNode(node);
        return;
    }
}

void CanvasWidget::triggerPromptProcessorEnhance(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_enhancing", "false") == "true") return;

    auto state = Core::Text::PromptProcessorNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.inputPrompt);

    if (promptText.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_prompt") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    promptText = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (promptText.trimmed().isEmpty()) {
        emit statusMessageChanged("Input prompt is empty. Type a prompt or connect a node.");
        return;
    }

    node->setProperty("is_enhancing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Enhancing prompt with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().enhancePrompt(
        promptText,
        state.technicalPrompt,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_enhancing", "false");
            if (success) {
                auto s = Core::Text::PromptProcessorNodeState::fromNode(*n);
                s.prompt = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Enhanced prompt generated successfully");
            } else {
                emit statusMessageChanged("Enhancement failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handleTranslatorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::TranslatorNodeState::fromNode(*node);
    float nw = node->getBounds().width;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF inputRect, outputRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") inputRect = f.bounds;
        else if (f.fieldKey == "translated_text") outputRect = f.bounds;
    }

    // Top action bar (y = 40, h = 28)
    float barY = 40.0f;
    float barH = 28.0f;
    QRectF langRect(12.0f, barY, 82.0f, barH);
    if (langRect.contains(localX, localY)) {
        state.targetLanguage = Core::Text::TranslatorNodeState::getNextLanguageCode(state.targetLanguage);
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        const auto* l = Core::Text::TranslatorNodeState::findLanguage(state.targetLanguage);
        emit statusMessageChanged(QString("Target language: %1").arg(l ? QString::fromStdString(l->name) : QString::fromStdString(state.targetLanguage)));
        update();
        return;
    }

    QRectF modelRect(langRect.right() + 6.0f, barY, 80.0f, barH);
    if (modelRect.contains(localX, localY)) {
        if (localX < modelRect.left() + modelRect.width() * 0.5f) {
            state.model = "flash";
        } else {
            state.model = "pro";
        }
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    QRectF pasteBtnRect(modelRect.right() + 6.0f, barY, 28.0f, barH);
    if (pasteBtnRect.contains(localX, localY)) {
        QString text = QApplication::clipboard()->text();
        if (!text.isEmpty()) {
            state.inputText = text.toStdString();
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            emit statusMessageChanged("Pasted text into translator");
            update();
        }
        return;
    }

    float transBtnX = pasteBtnRect.right() + 6.0f;
    float transBtnW = nw - transBtnX - 12.0f;
    QRectF transBtnRect(transBtnX, barY, transBtnW, barH);
    if (transBtnRect.contains(localX, localY)) {
        triggerTranslatorRun(node);
        return;
    }

    // Clear input button [✖]
    QRectF clearBtnRect(nw - 30.0f, inputRect.top() - 18.0f, 18.0f, 18.0f);
    if (clearBtnRect.contains(localX, localY)) {
        state.inputText.clear();
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        emit statusMessageChanged("Cleared translator input");
        update();
        return;
    }

    if (inputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }

    // Copy translated button [📋]
    QRectF copyBtnRect(nw - 30.0f, outputRect.top() - 18.0f, 18.0f, 18.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.translatedText.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.translatedText));
            emit statusMessageChanged("Copied translation to clipboard");
        }
        return;
    }

    if (outputRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "translated_text", QPointF(localX, localY));
        return;
    }
}

void CanvasWidget::triggerTranslatorRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_translating", "false") == "true") return;

    auto state = Core::Text::TranslatorNodeState::fromNode(*node);
    QString textToTranslate = QString::fromStdString(state.inputText);

    if (textToTranslate.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_source") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    textToTranslate = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (textToTranslate.trimmed().isEmpty()) {
        emit statusMessageChanged("Translator input is empty. Type a prompt or connect a node.");
        return;
    }

    node->setProperty("is_translating", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Translating prompt with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    QString targetLang = QString::fromStdString(state.targetLanguage.empty() ? "ru" : state.targetLanguage);
    Services::GeminiClient::instance().translateToPrompt(
        textToTranslate,
        targetLang,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_translating", "false");
            if (success) {
                auto s = Core::Text::TranslatorNodeState::fromNode(*n);
                s.translatedText = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Prompt translated successfully");
            } else {
                emit statusMessageChanged("Translation failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handlePromptSanitizerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF boxRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") boxRect = f.bounds;
    }

    // Copy button
    QRectF copyBtnRect(nw - 32.0f, boxRect.top() + 4.0f, 18.0f, 18.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.sanitizedPrompt.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.sanitizedPrompt));
            emit statusMessageChanged("Copied sanitized prompt to clipboard");
        }
        return;
    }

    // Sanitize button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF sanBtnRect(12.0f, btnY, nw - 24.0f, btnH);
    if (sanBtnRect.contains(localX, localY)) {
        triggerPromptSanitizerRun(node);
        return;
    }

    if (boxRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }
}

void CanvasWidget::triggerPromptSanitizerRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_sanitizing", "false") == "true") return;

    auto state = Core::Text::PromptSanitizerNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.sanitizedPrompt);

    if (promptText.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_prompt") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    promptText = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (promptText.trimmed().isEmpty()) {
        emit statusMessageChanged("No prompt to sanitize. Connect a node or enter text.");
        return;
    }

    node->setProperty("is_sanitizing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Sanitizing prompt with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().sanitizePrompt(
        promptText,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_sanitizing", "false");
            if (success) {
                auto s = Core::Text::PromptSanitizerNodeState::fromNode(*n);
                s.sanitizedPrompt = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Prompt sanitized successfully");
            } else {
                emit statusMessageChanged("Sanitization failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handlePromptAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    const char* keys[] = {"environment", "characters", "action", "emotion", "style"};

    for (size_t i = 0; i < 5 && i < fields.size(); ++i) {
        const auto& f = fields[i];
        // Copy button: [📋]
        QRectF copyBtnRect(nw - 48.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        if (copyBtnRect.contains(localX, localY)) {
            std::string textToCopy;
            if (i == 0) textToCopy = state.environment;
            else if (i == 1) textToCopy = state.characters.empty() ? "" : state.characters[0];
            else if (i == 2) textToCopy = state.action;
            else if (i == 3) textToCopy = state.emotion;
            else if (i == 4) textToCopy = state.style;

            if (!textToCopy.empty()) {
                QApplication::clipboard()->setText(QString::fromStdString(textToCopy));
                emit statusMessageChanged(QString("Copied %1 to clipboard").arg(keys[i]));
            }
            return;
        }

        // Save button: [💾]
        QRectF saveBtnRect(nw - 28.0f, f.bounds.top() - 17.0f, 16.0f, 15.0f);
        if (saveBtnRect.contains(localX, localY)) {
            std::string textToSave;
            if (i == 0) textToSave = state.environment;
            else if (i == 1) textToSave = state.characters.empty() ? "" : state.characters[0];
            else if (i == 2) textToSave = state.action;
            else if (i == 3) textToSave = state.emotion;
            else if (i == 4) textToSave = state.style;

            if (!textToSave.empty()) {
                Services::PromptLibrary::instance().add(QString("Analyzer %1").arg(keys[i]), QString::fromStdString(textToSave));
                emit statusMessageChanged(QString("Saved %1 to library").arg(keys[i]));
            }
            return;
        }

        // Field click
        if (f.bounds.contains(localX, localY)) {
            startInNodeTextEdit(node, f.fieldKey, QPointF(localX, localY));
            return;
        }
    }

    // Soft Prompt Checkbox
    float chkY = nh - 68.0f;
    QRectF softChkRect(12.0f, chkY, 180.0f, 16.0f);
    if (softChkRect.contains(localX, localY)) {
        state.softPrompt = !state.softPrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Analyze Button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF anzBtnRect(12.0f, btnY, nw - 24.0f, btnH);
    if (anzBtnRect.contains(localX, localY)) {
        triggerPromptAnalyzerRun(node);
        return;
    }
}

void CanvasWidget::triggerPromptAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_analyzing", "false") == "true") return;

    auto state = Core::Text::PromptAnalyzerNodeState::fromNode(*node);
    QString promptText = QString::fromStdString(state.getCombinedPrompt());

    if (promptText.trimmed().isEmpty()) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_prompt") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode && !srcNode->getContentText().empty()) {
                    promptText = QString::fromStdString(srcNode->getContentText());
                    break;
                }
            }
        }
    }

    if (promptText.trimmed().isEmpty()) {
        promptText = QString::fromStdString(node->getContentText());
    }

    if (promptText.trimmed().isEmpty()) {
        emit statusMessageChanged("No prompt to analyze. Connect a node or enter prompt elements.");
        return;
    }

    node->setProperty("is_analyzing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged("Analyzing prompt structure with Gemini AI...");
    update();

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().analyzePromptStructure(
        promptText,
        state.softPrompt,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_analyzing", "false");
            if (success) {
                auto s = Core::Text::PromptAnalyzerNodeState::fromJsonString(result.toStdString());
                s.saveToNode(*n);
                emit statusMessageChanged("Prompt analyzed successfully into structured components");
            } else {
                emit statusMessageChanged("Analysis failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handleImageAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;

    auto fields = Canvas::NodeLayout::getTextFields(*node);
    QRectF descRect;
    for (const auto& f : fields) {
        if (f.fieldKey == "content") descRect = f.bounds;
    }

    float imgY = contentY;
    float imgH = 130.0f;
    QRectF imgBox(12.0f, imgY, nw - 24.0f, imgH);

    // Copy Image button: [📋]
    QRectF copyImgBtn(imgBox.right() - 44.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
    if (!state.imagePath.empty() && copyImgBtn.contains(localX, localY)) {
        if (QFile::exists(QString::fromStdString(state.imagePath))) {
            QImage img(QString::fromStdString(state.imagePath));
            if (!img.isNull()) {
                QApplication::clipboard()->setImage(img);
                emit statusMessageChanged("Copied image to clipboard");
            }
        }
        return;
    }

    // Clear Image button: [✖]
    QRectF clearImgBtn(imgBox.right() - 22.0f, imgBox.top() + 6.0f, 18.0f, 18.0f);
    if (!state.imagePath.empty() && clearImgBtn.contains(localX, localY)) {
        state.imagePath.clear();
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        emit statusMessageChanged("Cleared analyzer image");
        update();
        return;
    }

    // Click on image box (open file dialog if empty)
    if (imgBox.contains(localX, localY)) {
        QString file = QFileDialog::getOpenFileName(
            this,
            "Select Image to Analyze",
            QString(),
            "Image Files (*.png *.jpg *.jpeg *.webp *.bmp)"
        );
        if (!file.isEmpty()) {
            state.imagePath = file.toStdString();
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            emit statusMessageChanged("Loaded image: " + QFileInfo(file).fileName());
            update();
        }
        return;
    }

    // Action buttons
    float btnRowY = imgBox.bottom() + 6.0f;
    float btnRowH = 26.0f;
    float btnW = (nw - 30.0f) * 0.5f;

    QRectF anzBtnRect(12.0f, btnRowY, btnW, btnRowH);
    if (anzBtnRect.contains(localX, localY)) {
        triggerImageAnalyzerRun(node, false);
        return;
    }

    QRectF ocrBtnRect(anzBtnRect.right() + 6.0f, btnRowY, btnW, btnRowH);
    if (ocrBtnRect.contains(localX, localY)) {
        triggerImageAnalyzerRun(node, true);
        return;
    }

    // Copy text button [📋]
    QRectF copyBtnRect(nw - 48.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
    if (copyBtnRect.contains(localX, localY)) {
        if (!state.description.empty()) {
            QApplication::clipboard()->setText(QString::fromStdString(state.description));
            emit statusMessageChanged("Copied prompt description to clipboard");
        }
        return;
    }

    // Save text button [💾]
    QRectF saveBtnRect(nw - 28.0f, descRect.top() - 17.0f, 16.0f, 15.0f);
    if (saveBtnRect.contains(localX, localY)) {
        if (!state.description.empty()) {
            Services::PromptLibrary::instance().add("Image Analyzer Prompt", QString::fromStdString(state.description));
            emit statusMessageChanged("Saved prompt description to library");
        }
        return;
    }

    // Description textfield
    if (descRect.contains(localX, localY)) {
        startInNodeTextEdit(node, "content", QPointF(localX, localY));
        return;
    }

    // Soft Prompt Checkbox
    float chkY = nh - 66.0f;
    QRectF softChkRect(12.0f, chkY, 180.0f, 16.0f);
    if (softChkRect.contains(localX, localY)) {
        state.softPrompt = !state.softPrompt;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Chain button: "➔ Analyze Prompt (Chain)"
    float chainY = nh - 40.0f;
    float chainH = 30.0f;
    QRectF chainBtnRect(12.0f, chainY, nw - 24.0f, chainH);
    if (chainBtnRect.contains(localX, localY)) {
        if (state.description.empty()) {
            emit statusMessageChanged("Analyze an image first before chaining to Prompt Analyzer");
            return;
        }

        // Check if there is already a connected PromptAnalyzer
        std::shared_ptr<Canvas::NodeEntity> targetPromptAnalyzer;
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getFromNodeId() == node->getId()) {
                auto targetEnt = m_scene.getEntity(conn->getToNodeId());
                auto tNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(targetEnt);
                if (tNode && tNode->getKind() == Canvas::NodeKind::PromptAnalyzer) {
                    targetPromptAnalyzer = tNode;
                    break;
                }
            }
        }

        if (!targetPromptAnalyzer) {
            float spawnX = node->getBounds().x + node->getBounds().width + 60.0f;
            float spawnY = node->getBounds().y;
            Canvas::EntityId id = m_scene.generateId();
            targetPromptAnalyzer = Canvas::NodeFactory::createPromptAnalyzerNode(id, spawnX, spawnY);
            if (targetPromptAnalyzer) {
                std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { targetPromptAnalyzer };
                m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
                m_scene.addConnection(node->getId(), "out_description", targetPromptAnalyzer->getId(), "in_prompt");
            }
        }

        if (targetPromptAnalyzer) {
            targetPromptAnalyzer->setContentText(state.description);
            targetPromptAnalyzer->markDirty();
            triggerPromptAnalyzerRun(targetPromptAnalyzer);
            emit statusMessageChanged("Chained description to Prompt Analyzer");
        }
        return;
    }
}

void CanvasWidget::triggerImageAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity>& node, bool isImageToText) {
    if (!node || node->getProperty("is_analyzing", "false") == "true") return;

    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*node);
    QString imgPath = QString::fromStdString(state.imagePath);

    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        for (const auto& [connId, conn] : m_scene.getAllConnections()) {
            if (conn && conn->getToNodeId() == node->getId() && conn->getToPortId() == "in_image") {
                auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
                auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
                if (srcNode) {
                    if (!srcNode->getImagePathA().empty()) {
                        imgPath = QString::fromStdString(srcNode->getImagePathA());
                        break;
                    }
                }
            }
        }
    }

    if (imgPath.isEmpty() || !QFile::exists(imgPath)) {
        emit statusMessageChanged("Please select or connect an image to analyze.");
        return;
    }

    node->setProperty("is_analyzing", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(isImageToText ? "Extracting text from image..." : "Analyzing image with Gemini Vision...");
    update();

    QString instruction = isImageToText
        ? "Transcribe all text found in this image, followed by a concise 1-sentence caption of the visual content."
        : "Analyze this image in detail and produce a comprehensive generative prompt describing the subjects, clothing, environment, lighting, art style, and composition.";

    Canvas::EntityId nodeId = node->getId();
    Services::GeminiClient::instance().analyzeImage(
        imgPath,
        instruction,
        [this, nodeId](bool success, const QString& result) {
            auto ent = m_scene.getEntity(nodeId);
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            if (!n) return;

            n->setProperty("is_analyzing", "false");
            if (success) {
                auto s = Core::Text::ImageAnalyzerNodeState::fromNode(*n);
                s.description = result.toStdString();
                s.saveToNode(*n);
                emit statusMessageChanged("Image analysis completed successfully");
            } else {
                emit statusMessageChanged("Image analysis failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
        }
    );
}

void CanvasWidget::handleDataReaderMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::DataReaderNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;

    QRectF mediaBox(12.0f, contentY, nw - 24.0f, 165.0f);

    // Check thumbnail carousel clicks
    float thumbY = mediaBox.bottom() - 44.0f;
    float thumbX = mediaBox.left() + 6.0f;
    for (size_t i = 0; i < state.images.size() && i < 6; ++i) {
        QRectF tr(thumbX, thumbY, 36.0f, 36.0f);
        if (tr.contains(localX, localY)) {
            state.selectedImageIndex = static_cast<int>(i);
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
        thumbX += 40.0f;
    }

    // Read Data Button
    float btnY = nh - 42.0f;
    float btnH = 32.0f;
    QRectF readBtnRect(12.0f, btnY, nw - 24.0f, btnH);
    if (readBtnRect.contains(localX, localY)) {
        triggerDataReaderRun(node);
        return;
    }

    // Content text field
    auto fields = Canvas::NodeLayout::getTextFields(*node);
    for (const auto& f : fields) {
        if (f.fieldKey == "content" && f.bounds.contains(localX, localY)) {
            startInNodeTextEdit(node, "content", QPointF(localX, localY));
            return;
        }
    }
}

void CanvasWidget::triggerDataReaderRun(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;

    auto state = Core::Text::DataReaderNodeState::fromNode(*node);
    state.images.clear();
    state.text.clear();

    for (const auto& [connId, conn] : m_scene.getAllConnections()) {
        if (conn && conn->getToNodeId() == node->getId()) {
            auto srcEnt = m_scene.getEntity(conn->getFromNodeId());
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(srcEnt);
            if (srcNode) {
                if (!srcNode->getImagePathA().empty()) {
                    state.images.push_back(srcNode->getImagePathA());
                }
                const auto& slices = srcNode->getGeneratedSlicePaths();
                for (const auto& sp : slices) {
                    state.images.push_back(sp);
                }
                if (!srcNode->getContentText().empty()) {
                    if (!state.text.empty()) state.text += "\n---\n";
                    state.text += srcNode->getContentText();
                }
            }
        }
    }

    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    emit statusMessageChanged(QString("Read %1 images and %2 chars of data").arg(state.images.size()).arg(state.text.length()));
    update();
}

void CanvasWidget::handleNoteMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Text::NoteNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float contentW = nw - 20.0f;
    float contentY = node->getHeaderHeight() + 6.0f;

    // 1. Top Tabs
    float tabY = contentY;
    float tabH = 26.0f;
    float tabW = (contentW - 6.0f) * 0.5f;
    QRectF noteTabRect(10.0f, tabY, tabW, tabH);
    QRectF refTabRect(noteTabRect.right() + 6.0f, tabY, tabW, tabH);

    if (noteTabRect.contains(localX, localY)) {
        state.activeTab = "note";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (refTabRect.contains(localX, localY)) {
        state.activeTab = "reference";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (state.activeTab != "reference") {
        // 2. Library Dropdown Button
        float libY = tabY + tabH + 4.0f;
        float libH = 24.0f;
        QRectF libRect(10.0f, libY, contentW, libH);
        if (libRect.contains(localX, localY)) {
            showLibraryDropdownMenu(node, mapFromGlobal(QCursor::pos()));
            return;
        }

        // 3. Formatting Toolbar
        float fmtY = libY + libH + 4.0f;
        float fmtH = 24.0f;
        QRectF fmtRect(10.0f, fmtY, contentW, fmtH);
        if (fmtRect.contains(localX, localY)) {
            // (a) Font Size: [- 14 +]
            float curFmtX = 14.0f;
            QRectF decBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
            curFmtX += 18.0f;
            QRectF szLbl(curFmtX, fmtY + 3.0f, 20.0f, 18.0f);
            curFmtX += 22.0f;
            QRectF incBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);

            if (decBtn.contains(localX, localY)) {
                state.style.fontSize = std::max(10, state.style.fontSize - 2);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            if (incBtn.contains(localX, localY)) {
                state.style.fontSize = std::min(72, state.style.fontSize + 2);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }

            // (b) Bold [B] & Italic [I]
            curFmtX += 25.0f;
            QRectF boldBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
            curFmtX += 21.0f;
            QRectF italicBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);

            if (boldBtn.contains(localX, localY)) {
                state.style.isBold = !state.style.isBold;
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            if (italicBtn.contains(localX, localY)) {
                state.style.isItalic = !state.style.isItalic;
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }

            // (c) Alignment: [L] [C] [R]
            curFmtX += 27.0f;
            const char* aligns[] = {"left", "center", "right"};
            for (int a = 0; a < 3; ++a) {
                QRectF alBtn(curFmtX, fmtY + 3.0f, 17.0f, 18.0f);
                if (alBtn.contains(localX, localY)) {
                    state.style.textAlign = aligns[a];
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
                curFmtX += 19.0f;
            }

            // (d) Color Swatches (9 dots)
            curFmtX += 8.0f;
            static const std::vector<const char*> noteColors = {
                "#ffffff", "#9ca3af", "#ef4444", "#f97316", "#facc15",
                "#22d3ee", "#3b82f6", "#a855f7", "#10b981"
            };
            for (size_t c = 0; c < noteColors.size() && curFmtX + 12.0f <= fmtRect.right() - 2.0f; ++c) {
                QRectF dotR(curFmtX, fmtY + 6.0f, 11.0f, 11.0f);
                if (dotR.contains(localX, localY)) {
                    state.style.color = noteColors[c];
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
                curFmtX += 14.0f;
            }
            return;
        }

        // 4. Hit test text field
        auto fields = Canvas::NodeLayout::getTextFields(*node);
        for (const auto& f : fields) {
            if (f.fieldKey == "content" && f.bounds.contains(localX, localY)) {
                startInNodeTextEdit(node, "content", QPointF(localX, localY));
                return;
            }
        }
    }
}

void CanvasWidget::handlePromptSequenceEditorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float padX = 12.0f;
    float boxW = nw - 24.0f;

    // 1. Model pill
    QRectF modelPill(padX, contentY + 4.0f, 80.0f, 26.0f);
    if (modelPill.contains(localX, localY)) {
        state.model = (state.model == "flash") ? "pro" : "flash";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Switched model to %1").arg(QString::fromStdString(state.model)));
        return;
    }

    // 2. Add Scene pill
    QRectF addScenePill(nw - padX - 86.0f, contentY + 4.0f, 86.0f, 26.0f);
    if (addScenePill.contains(localX, localY)) {
        int nextScene = static_cast<int>(state.sourcePrompts.size()) + 1;
        state.addSourcePrompt(nextScene, "Scene " + std::to_string(nextScene) + " new prompt");
        state.selectedFrameIndex = static_cast<int>(state.sourcePrompts.size()) - 1;
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Added Scene %1").arg(nextScene));
        return;
    }

    // 3. Middle scenes list rows
    float scenesY = contentY + 34.0f + 46.0f + 8.0f;
    float rowH = 26.0f;
    int numScenes = static_cast<int>(state.sourcePrompts.size());
    for (int i = 0; i < std::min(numScenes, 3); ++i) {
        QRectF rowRect(padX + 4.0f, scenesY + 4.0f + i * (rowH + 3.0f), boxW - 8.0f, rowH);
        if (rowRect.contains(localX, localY)) {
            state.selectedFrameIndex = i;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 4. Modify button
    QRectF modifyBtn(padX, nh - 40.0f, boxW - 84.0f, 32.0f);
    if (modifyBtn.contains(localX, localY)) {
        triggerPromptSequenceModify(node);
        return;
    }

    // 5. Copy button
    QRectF copyBtn(nw - padX - 78.0f, nh - 40.0f, 78.0f, 32.0f);
    if (copyBtn.contains(localX, localY)) {
        std::string text = state.getCombinedSourcePrompts();
        QApplication::clipboard()->setText(QString::fromStdString(text));
        emit statusMessageChanged("Copied prompt sequence to clipboard");
        return;
    }

    // 6. Hit test text fields
    auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
    if (hitField) {
        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
    }
}

void CanvasWidget::triggerPromptSequenceModify(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_modifying", "false") == "true") return;
    auto state = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
    if (state.sourcePrompts.empty()) return;

    node->setProperty("is_modifying", "true");
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Modifying sequence prompts with Gemini...");

    QString basePrompt = QString::fromStdString(state.getCombinedSourcePrompts());
    QString instruction = QString::fromStdString(state.instruction);
    QString fullRequest = QString("Instructions: %1\n\nSequence Prompts to Modify:\n%2")
        .arg(instruction.isEmpty() ? "Refine and harmonize atmospheric continuity across scenes." : instruction)
        .arg(basePrompt);

    Services::GeminiClient::instance().enhancePrompt(
        fullRequest,
        false,
        [this, node](bool success, const QString& result) {
            node->setProperty("is_modifying", "false");
            if (success) {
                auto s = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*node);
                QStringList lines = result.split('\n', Qt::SkipEmptyParts);
                s.modifiedPrompts.clear();
                int fNum = 1;
                for (const auto& line : lines) {
                    QString clean = line.trimmed();
                    if (clean.isEmpty()) continue;
                    Core::Sequence::PromptSequenceItem item;
                    item.frameNumber = fNum++;
                    item.sceneNumber = item.frameNumber;
                    item.prompt = clean.toStdString();
                    s.modifiedPrompts.push_back(item);
                }
                if (s.modifiedPrompts.empty()) {
                    Core::Sequence::PromptSequenceItem item;
                    item.frameNumber = 1;
                    item.sceneNumber = 1;
                    item.prompt = result.toStdString();
                    s.modifiedPrompts.push_back(item);
                }
                s.saveToNode(*node);
                emit statusMessageChanged("Prompt sequence modified successfully!");
            } else {
                emit statusMessageChanged("Sequence modification failed: " + result);
            }
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
    );
}

void CanvasWidget::handleImageSequenceGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY) {
    if (!node || node->isCollapsed()) return;
    auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float padX = 12.0f;
    float boxW = nw - 24.0f;

    // 1. Scrubber chips
    float scrubY = contentY + 4.0f + 150.0f + 6.0f;
    float chipW = 28.0f;
    float chipH = 24.0f;
    int maxChips = std::min(static_cast<int>(state.frames.size()), 8);
    for (int i = 0; i < maxChips; ++i) {
        QRectF chip(padX + 6.0f + i * (chipW + 5.0f), scrubY + 5.0f, chipW, chipH);
        if (chip.contains(localX, localY)) {
            state.selectedFrameIndex = i;
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 2. Generate button
    QRectF genBtn(padX, nh - 40.0f, boxW - 84.0f, 32.0f);
    if (genBtn.contains(localX, localY)) {
        triggerImageSequenceGenerate(node);
        return;
    }

    // 3. Clear button
    QRectF clearBtn(nw - padX - 78.0f, nh - 40.0f, 78.0f, 32.0f);
    if (clearBtn.contains(localX, localY)) {
        state.clearImages();
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Cleared sequence images");
        return;
    }

    // 4. Hit test text fields
    auto hitField = Canvas::NodeLayout::hitTestTextField(*node, QPointF(localX, localY));
    if (hitField) {
        startInNodeTextEdit(node, hitField->fieldKey, QPointF(localX, localY));
    }
}

void CanvasWidget::triggerImageSequenceGenerate(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node || node->getProperty("is_generating", "false") == "true") return;
    auto state = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
    if (state.frames.empty()) return;

    int idx = state.selectedFrameIndex;
    if (idx < 0 || idx >= static_cast<int>(state.frames.size())) return;

    node->setProperty("is_generating", "true");
    state.frames[idx].status = "generating";
    state.saveToNode(*node);
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(QString("Generating Frame %1 with %2...").arg(idx + 1).arg(QString::fromStdString(state.model)));

    Services::ImageRequest req;
    req.prompt = QString::fromStdString(state.frames[idx].prompt);
    req.model = QString::fromStdString(state.model);
    req.aspectRatio = QString::fromStdString(state.aspectRatio);
    req.resolution = QString::fromStdString(state.resolution);
    req.owner = QString("seq_%1").arg(node->getId());

    Services::ImageExecutionService::instance().submit(
        req,
        [this, node, idx](bool success, const QString& savedPath, const QString& error) {
            node->setProperty("is_generating", "false");
            auto s = Core::Sequence::ImageSequenceGeneratorNodeState::fromNode(*node);
            if (idx >= 0 && idx < static_cast<int>(s.frames.size())) {
                if (success) {
                    s.frames[idx].imagePath = savedPath.toStdString();
                    s.frames[idx].status = "completed";
                    s.frames[idx].errorMessage.clear();
                    emit statusMessageChanged(QString("Frame %1 generated successfully!").arg(idx + 1));
                } else {
                    s.frames[idx].status = "error";
                    s.frames[idx].errorMessage = error.toStdString();
                    emit statusMessageChanged(QString("Frame %1 failed: %2").arg(idx + 1).arg(error));
                }
            }
            s.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
    );
}

void CanvasWidget::refreshAllNodes() {
    for (const auto& [id, ent] : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            node->markDirty();
        }
    }
    update();
}

void CanvasWidget::openPromptLibrary(std::shared_ptr<Canvas::NodeEntity> node) {
    UI::PromptLibraryDialog dialog(QString::fromStdString(node->getContentText()),[this,node](QString text){
        if(m_scene.getEntity(node->getId())!=node)return;
        auto current=QString::fromStdString(node->getContentText()).trimmed();
        if(!current.isEmpty())text=current+", "+text;
        m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(node,text.toStdString()));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
    },this);dialog.exec();
}

void CanvasWidget::showLibraryDropdownMenu(const std::shared_ptr<Canvas::NodeEntity>& node, const QPoint& screenPos) {
    if (!node) return;

    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; font-size: 12px; padding: 4px; }"
        "QMenu::item { padding: 6px 20px 6px 10px; border-radius: 4px; }"
        "QMenu::item:selected { background-color: #0891b2; color: #ffffff; }"
        "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }"
    );

    auto& lib = Services::PromptLibrary::instance();
    auto allItems = lib.items();

    auto insertTextIntoNode = [this, node](const QString& snippet) {
        if (m_scene.getEntity(node->getId()) != node) return;
        if (m_textController.isFieldActive(node->getId(), "content")) {
            m_textController.pasteFromClipboard(m_scene); // or direct insertion
        }
        auto cur = QString::fromStdString(node->getContentText()).trimmed();
        QString nextText = cur.isEmpty() ? snippet : cur + ", " + snippet;
        m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(node, nextText.toStdString()));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Inserted prompt: " + snippet.left(30) + "...");
    };

    // Recursive helper to populate folder submenus
    std::function<void(QMenu*, const QString&)> buildMenuLevel = [&](QMenu* parentMenu, const QString& parentId) {
        auto childItems = lib.children(parentId);
        // Sort folders first, then items
        std::sort(childItems.begin(), childItems.end(), [](const Services::PromptLibraryItem& a, const Services::PromptLibraryItem& b) {
            if (a.folder != b.folder) return a.folder > b.folder;
            return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
        });

        for (const auto& item : childItems) {
            if (item.folder) {
                QMenu* sub = parentMenu->addMenu("📁 " + item.name);
                sub->setStyleSheet(parentMenu->styleSheet());
                buildMenuLevel(sub, item.id);
            } else {
                QString snippet = item.content.isEmpty() ? item.name : item.content;
                parentMenu->addAction("📝 " + item.name, [insertTextIntoNode, snippet]() {
                    insertTextIntoNode(snippet);
                });
            }
        }
    };

    buildMenuLevel(&menu, QString());

    if (allItems.isEmpty()) {
        auto* act = menu.addAction("(Library is empty)");
        act->setEnabled(false);
    }

    menu.addSeparator();
    menu.addAction("📚 Open Full Library Manager...", [this, node]() {
        openPromptLibrary(node);
    });

    menu.exec(mapToGlobal(screenPos));
}
void CanvasWidget::exportEditorImages(std::shared_ptr<Canvas::NodeEntity> node,bool all) {
    const auto frames=Services::exportFrames(*node,all);
    if(frames.isEmpty()){emit statusMessageChanged("No generated frames selected");return;}
    const bool zip=node->getProperty("editor_create_zip","0")=="1";
    const auto destination=zip?QFileDialog::getSaveFileName(this,"Export frames ZIP","frames.zip","ZIP archive (*.zip)"):QFileDialog::getExistingDirectory(this,"Export frames");
    if(destination.isEmpty())return;
    const auto result=zip?Services::exportFramesZip(frames,destination):Services::exportFramesFolder(frames,destination);
    emit statusMessageChanged(result.error.isEmpty()?QString("Exported %1 frames to %2").arg(result.count).arg(destination):QString("Exported %1 frames. %2").arg(result.count).arg(result.error));
}

void CanvasWidget::exportEditorImagesZip(std::shared_ptr<Canvas::NodeEntity> node, bool all) {
    if (!node) return;
    const auto frames = Services::exportFrames(*node, all);
    if (frames.isEmpty()) {
        emit statusMessageChanged("No generated frames selected for ZIP export");
        return;
    }
    QString defaultName = QString("frames_%1.zip").arg(node->getId());
    QString destination = QFileDialog::getSaveFileName(this, "Export frames ZIP", defaultName, "ZIP archive (*.zip)");
    if (destination.isEmpty()) return;
    const auto result = Services::exportFramesZip(frames, destination);
    emit statusMessageChanged(result.error.isEmpty()
        ? QString("Exported %1 frames to ZIP: %2").arg(result.count).arg(destination)
        : QString("Exported %1 frames. %2").arg(result.count).arg(result.error));
}

void CanvasWidget::sendEditorInputsToNote(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    auto imgs = node->getEditorInputImages();
    if (imgs.empty() && !node->getImagePathA().empty()) imgs.push_back(node->getImagePathA());
    if (imgs.empty()) {
        emit statusMessageChanged("No input images to send to Note");
        return;
    }

    Canvas::EntityId noteId = m_scene.generateId();
    float nx = node->getBounds().x + node->getBounds().width + 40.0f;
    float ny = node->getBounds().y;
    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, nx, ny);

    Core::Text::NoteNodeState noteState;
    noteState.text = QString("References from %1 (Inputs)").arg(QString::fromStdString(node->getTitle())).toStdString();
    noteState.activeTab = "reference";

    int idx = 1;
    for (const auto& img : imgs) {
        if (img.empty() || !QFile::exists(QString::fromStdString(img))) continue;
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = img;
        item.caption = QString("Input Image #%1").arg(idx++).toStdString();
        noteState.references.push_back(item);
    }

    noteState.saveToNode(*noteNode);
    m_scene.addEntity(noteNode);
    m_scene.clearSelection();
    noteNode->setSelected(true);

    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
    update();
    emit statusMessageChanged(QString("Created Note node with %1 input references").arg(noteState.references.size()));
}

void CanvasWidget::sendEditorOutputsToNote(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    const auto& imgs = node->getEditorOutputImages();
    std::vector<std::string> validImgs;
    for (const auto& img : imgs) {
        if (!img.empty() && QFile::exists(QString::fromStdString(img))) {
            validImgs.push_back(img);
        }
    }
    if (validImgs.empty() && !node->getOutputImagePath().empty() && QFile::exists(QString::fromStdString(node->getOutputImagePath()))) {
        validImgs.push_back(node->getOutputImagePath());
    }
    if (validImgs.empty()) {
        emit statusMessageChanged("No output images to send to Note");
        return;
    }

    Canvas::EntityId noteId = m_scene.generateId();
    float nx = node->getBounds().x + node->getBounds().width + 40.0f;
    float ny = node->getBounds().y;
    auto noteNode = Canvas::NodeFactory::createNoteNode(noteId, nx, ny);

    Core::Text::NoteNodeState noteState;
    noteState.text = QString("References from %1 (Generated Outputs)").arg(QString::fromStdString(node->getTitle())).toStdString();
    noteState.activeTab = "reference";

    int idx = 1;
    for (const auto& img : validImgs) {
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = img;
        item.caption = QString("Frame #%1").arg(idx++).toStdString();
        noteState.references.push_back(item);
    }

    noteState.saveToNode(*noteNode);
    m_scene.addEntity(noteNode);
    m_scene.clearSelection();
    noteNode->setSelected(true);

    m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
    update();
    emit statusMessageChanged(QString("Created Note node with %1 output frame references").arg(noteState.references.size()));
}

void CanvasWidget::syncEditorPrompts(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    Services::EditorInputs gathered;
    for (const auto& [id, c] : m_scene.getAllConnections()) {
        if (c && c->getToNodeId() == node->getId()) {
            auto srcNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
            if (srcNode) {
                if (c->getDataType() == Canvas::PortDataType::Text || c->getDataType() == Canvas::PortDataType::Prompt || c->getDataType() == Canvas::PortDataType::Any) {
                    QString text = QString::fromStdString(srcNode->getContentText());
                    Services::ImageEditorPlan::addPromptInput(gathered, text);
                    if (srcNode->getKind() == Canvas::NodeKind::PromptSequenceEditor) {
                        auto seqState = Core::Sequence::PromptSequenceEditorNodeState::fromNode(*srcNode);
                        int pIdx = 0;
                        for (const auto& p : seqState.sourcePrompts) {
                            if (!p.prompt.empty()) gathered.framePrompts[pIdx] = QString::fromStdString(p.prompt);
                            pIdx++;
                        }
                    }
                }
            }
        }
    }

    if (!gathered.framePrompts.isEmpty()) {
        QJsonObject localObj;
        for (auto it = gathered.framePrompts.begin(); it != gathered.framePrompts.end(); ++it) {
            localObj[QString::number(it.key())] = it.value();
        }
        node->setProperty("editor_frame_prompts", QJsonDocument(localObj).toJson(QJsonDocument::Compact).toStdString());
        node->setSequentialPromptMode(true);
        node->setSequenceMode(true);
        if (!gathered.framePrompts.value(0).isEmpty()) {
            node->setContentText(gathered.framePrompts.value(0).toStdString());
        }
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Synced %1 frame prompts from upstream sequence").arg(gathered.framePrompts.size()));
    } else if (!gathered.text.isEmpty()) {
        node->setContentText(gathered.text.join(", ").toStdString());
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Synced prompt from upstream text");
    } else {
        emit statusMessageChanged("No upstream sequence prompts found to sync");
    }
}

void CanvasWidget::moveSelectedInputToB(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;
    auto inImgs = node->getEditorInputImages();
    int selIdx = node->getSelectedSourceFrameIndex();
    if (selIdx >= 0 && selIdx < static_cast<int>(inImgs.size())) {
        std::string imgPath = inImgs[selIdx];
        if (!imgPath.empty()) {
            auto bImgs = node->getEditorInputImagesB();
            bImgs.push_back(imgPath);
            node->setEditorInputImagesB(bImgs);
            if (bImgs.size() == 1) node->setImagePathB(imgPath);

            inImgs.erase(inImgs.begin() + selIdx);
            node->setEditorInputImages(inImgs);
            if (!inImgs.empty()) node->setImagePathA(inImgs[0]);
            else node->setImagePathA("");
            node->setSelectedSourceFrameIndex(std::max(0, std::min(selIdx, static_cast<int>(inImgs.size()) - 1)));

            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Moved input image to Slot B");
            return;
        }
    }
    emit statusMessageChanged("No valid input image selected in Slot A to move to B");
}

void CanvasWidget::handleThreeDGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY, QMouseEvent* event) {
    if (!node || node->isCollapsed()) return;

    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float contentW = nw - 20.0f;

    // 1. Top Controls Bar: Mode Pills & Model Version Pill
    float topBarH = 26.0f;
    float modeW = 90.0f;
    QRectF multiRect(10, contentY, modeW, topBarH);
    QRectF singleRect(multiRect.right() + 4.0f, contentY, 74.0f, topBarH);
    float verW = 60.0f;
    QRectF verRect(10 + contentW - verW, contentY, verW, topBarH);

    if (multiRect.contains(localX, localY)) {
        node->setProperty("threed_mode", "multiview_to_3d");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    if (singleRect.contains(localX, localY)) {
        node->setProperty("threed_mode", "image_to_3d");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    if (verRect.contains(localX, localY)) {
        std::string curVer = node->getProperty("threed_model_version", "v2.5-20250123");
        std::string nextVer = (curVer.find("2.5") != std::string::npos) ? "v2.0-20240919" : "v2.5-20250123";
        node->setProperty("threed_model_version", nextVer);
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // 2. Navigation Tabs (preview3d / rendered / settings)
    float tabY = contentY + topBarH + 6.0f;
    float tabH = 24.0f;
    float tabW = (contentW - 8.0f) / 3.0f;

    const char* tabs[3] = {"preview3d", "rendered", "settings"};
    for (int t = 0; t < 3; ++t) {
        QRectF tr(10 + t * (tabW + 4.0f), tabY, tabW, tabH);
        if (tr.contains(localX, localY)) {
            node->setProperty("threed_tab", tabs[t]);
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 3. Tab Body
    std::string activeTab = node->getProperty("threed_tab", "preview3d");
    float bodyY = tabY + tabH + 6.0f;
    float bottomH = 76.0f;
    bool isMulti = (node->getProperty("threed_mode", "multiview_to_3d") == "multiview_to_3d");

    if (activeTab == "preview3d") {
        float slotsH = 150.0f;
        if (isMulti) {
            float slotW = (contentW - 6.0f) * 0.5f;
            float slotH = (slotsH - 6.0f) * 0.5f;
            const char* slotKeys[4] = {"front", "left", "back", "right"};
            int rows[4] = {0, 0, 1, 1};
            int cols[4] = {0, 1, 0, 1};

            for (int i = 0; i < 4; ++i) {
                float sx = 10 + cols[i] * (slotW + 6.0f);
                float sy = bodyY + rows[i] * (slotH + 6.0f);
                QRectF sr(sx, sy, slotW, slotH);

                if (sr.contains(localX, localY)) {
                    // Check clear button [x]
                    QRectF clrR(sx + slotW - 16.0f, sy + 3.0f, 13.0f, 13.0f);
                    if (clrR.contains(localX, localY)) {
                        node->setProperty(std::string("threed_") + slotKeys[i] + "_path", "");
                        if (i == 0) node->setImagePathA("");
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        update();
                        return;
                    }
                    // Choose image file
                    QString file = QFileDialog::getOpenFileName(this, QString("Select %1 View Image").arg(slotKeys[i]), QString(), "Images (*.png *.jpg *.jpeg *.webp)");
                    if (!file.isEmpty()) {
                        node->setProperty(std::string("threed_") + slotKeys[i] + "_path", file.toStdString());
                        if (i == 0) node->setImagePathA(file.toStdString());
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        update();
                    }
                    return;
                }
            }
        } else {
            // Single slot
            QRectF singleSlot(10, bodyY, contentW, slotsH);
            if (singleSlot.contains(localX, localY)) {
                QString file = QFileDialog::getOpenFileName(this, "Select Image for 3D Generation", QString(), "Images (*.png *.jpg *.jpeg *.webp)");
                if (!file.isEmpty()) {
                    node->setProperty("threed_front_path", file.toStdString());
                    node->setImagePathA(file.toStdString());
                    node->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                }
                return;
            }
        }

        // Prompt box
        float promptY = bodyY + slotsH + 6.0f;
        float promptH = 44.0f;
        QRectF promptBox(10, promptY, contentW, promptH);
        if (promptBox.contains(localX, localY)) {
            startInNodeTextEdit(node, "threed_prompt", QPointF(localX, localY));
            return;
        }
    } else if (activeTab == "settings") {
        float rowY = bodyY + 8.0f;
        float rowH = 22.0f;
        float marginX = 18.0f;

        // Texture toggle
        QRectF texPill(marginX, rowY, 110, rowH);
        if (texPill.contains(localX, localY)) {
            bool cur = (node->getProperty("threed_texture", "true") == "true");
            node->setProperty("threed_texture", cur ? "false" : "true");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }

        // PBR toggle
        QRectF pbrPill(texPill.right() + 8.0f, rowY, 110, rowH);
        if (pbrPill.contains(localX, localY)) {
            bool cur = (node->getProperty("threed_pbr", "true") == "true");
            node->setProperty("threed_pbr", cur ? "false" : "true");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }

        // Quality
        rowY += rowH + 8.0f;
        float qx = marginX + 85.0f;
        for (const auto& q : {std::string("standard"), std::string("detailed")}) {
            QRectF qr(qx, rowY, 70, rowH);
            if (qr.contains(localX, localY)) {
                node->setProperty("threed_texture_quality", q);
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            qx += 74.0f;
        }

        // Quad Mesh
        rowY += rowH + 8.0f;
        QRectF quadPill(marginX, rowY, 110, rowH);
        if (quadPill.contains(localX, localY)) {
            bool cur = (node->getProperty("threed_quad_mesh", "false") == "true");
            node->setProperty("threed_quad_mesh", cur ? "false" : "true");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 4. Bottom Controls: Generate / Cancel / 3D Inspector
    float btmY = nh - bottomH - 8.0f;
    float progH = 18.0f;
    float btnY = btmY + progH + 6.0f;
    float btnH = 28.0f;

    std::string modelUrl = node->getProperty("threed_model_url", "");
    float genW = modelUrl.empty() ? contentW : (contentW - 8.0f) * 0.5f;
    QRectF genBtn(10, btnY, genW, btnH);

    if (genBtn.contains(localX, localY)) {
        std::string status = node->getProperty("threed_status", "idle");
        if (status == "uploading" || status == "queued" || status == "running") {
            std::string taskId = node->getProperty("threed_task_id", "");
            if (!taskId.empty()) {
                Services::TripoClient::instance().cancelTask(QString::fromStdString(taskId));
            }
            node->setProperty("threed_status", "cancelled");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("3D generation cancelled");
        } else {
            triggerThreeDGenerate(node);
        }
        return;
    }

    if (!modelUrl.empty()) {
        float inspectW = contentW - genW - 8.0f;
        QRectF inspectBtn(genBtn.right() + 8.0f, btnY, inspectW, btnH);
        if (inspectBtn.contains(localX, localY)) {
            auto* modal = new UI::ThreeDViewerModal(
                QString::fromStdString(modelUrl),
                QString::fromStdString(node->getOutputImagePath()),
                this
            );
            modal->show();
            return;
        }
    }
}

void CanvasWidget::triggerThreeDGenerate(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;

    Services::TripoGenerateRequest req;
    req.mode = QString::fromStdString(node->getProperty("threed_mode", "multiview_to_3d"));
    req.frontImagePath = QString::fromStdString(node->getProperty("threed_front_path", node->getImagePathA()));
    req.leftImagePath = QString::fromStdString(node->getProperty("threed_left_path", ""));
    req.backImagePath = QString::fromStdString(node->getProperty("threed_back_path", ""));
    req.rightImagePath = QString::fromStdString(node->getProperty("threed_right_path", ""));
    req.modelVersion = QString::fromStdString(node->getProperty("threed_model_version", "v2.5-20250123"));
    req.texture = (node->getProperty("threed_texture", "true") == "true");
    req.pbr = (node->getProperty("threed_pbr", "true") == "true");
    req.textureQuality = QString::fromStdString(node->getProperty("threed_texture_quality", "standard"));
    req.textureAlignment = QString::fromStdString(node->getProperty("threed_texture_alignment", "original_image"));
    req.quadMesh = (node->getProperty("threed_quad_mesh", "false") == "true");

    std::string prompt = node->getProperty("threed_prompt", "");
    if (prompt.empty()) prompt = node->getContentText();
    req.prompt = QString::fromStdString(prompt);

    if (req.mode == "multiview_to_3d" && req.frontImagePath.isEmpty()) {
        emit statusMessageChanged("Error: Front view image is required for Multiview 3D generation");
        return;
    }
    if (req.mode == "image_to_3d" && req.frontImagePath.isEmpty()) {
        emit statusMessageChanged("Error: Input image is required for Image to 3D generation");
        return;
    }

    node->setProperty("threed_status", "uploading");
    node->setProperty("threed_progress", "5");
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Uploading images to Tripo AI for 3D generation...");

    Canvas::EntityId nodeId = node->getId();
    Services::TripoClient::instance().startGeneration(
        req,
        [this, nodeId](int progress, const QString& statusMsg) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
            if (!n) return;
            n->setProperty("threed_status", statusMsg.toLower().toStdString());
            n->setProperty("threed_progress", std::to_string(progress));
            n->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
            emit statusMessageChanged(QString("3D Generation: %1 (%2%)").arg(statusMsg).arg(progress));
        },
        [this, nodeId](bool success, const Services::TripoTaskResult& result) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
            if (!n) return;
            if (success && !result.output.modelUrl.isEmpty()) {
                n->setProperty("threed_status", "success");
                n->setProperty("threed_progress", "100");
                n->setProperty("threed_model_url", result.output.modelUrl.toStdString());
                n->setProperty("threed_task_id", result.taskId.toStdString());
                if (!result.output.renderedImageUrl.isEmpty()) {
                    n->setOutputImagePath(result.output.renderedImageUrl.toStdString());
                }
                n->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
                update();
                emit statusMessageChanged("3D Generation completed successfully!");
            } else {
                n->setProperty("threed_status", "failed");
                n->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
                update();
                emit statusMessageChanged(QString("3D Generation failed: %1").arg(result.errorMessage));
            }
        }
    );
}

void CanvasWidget::handleThreeDViewerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node, float localX, float localY, QMouseEvent* event) {
    if (!node || node->isCollapsed()) return;

    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float contentW = nw - 20.0f;

    // 1. Top Toolbar Buttons
    float barH = 26.0f;
    float curX = 10.0f;

    QRectF openBtn(curX, contentY, 80, barH);
    curX += 84.0f;
    QRectF samplesBtn(curX, contentY, 74, barH);
    curX += 78.0f;
    QRectF autoBtn(curX, contentY, 32, barH);
    curX += 36.0f;
    QRectF resetBtn(curX, contentY, 32, barH);
    curX += 36.0f;
    QRectF snapBtn(curX, contentY, 32, barH);

    if (openBtn.contains(localX, localY)) {
        QString file = QFileDialog::getOpenFileName(this, "Open 3D Model File", QString(), "3D Models (*.glb *.gltf)");
        if (!file.isEmpty()) {
            node->setProperty("threed_model_url", file.toStdString());
            node->setProperty("threed_file_name", QFileInfo(file).fileName().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged(QString("Loaded 3D Model: %1").arg(QFileInfo(file).fileName()));
        }
        return;
    }

    if (samplesBtn.contains(localX, localY)) {
        QMenu menu(this);
        menu.setStyleSheet("QMenu { background-color: #1e293b; color: #f8fafc; border: 1px solid #475569; } QMenu::item:selected { background-color: #0284c7; }");
        menu.addAction("💎 Procedural Diamond (Built-in)", [this, node]() {
            node->setProperty("threed_model_url", "gem");
            node->setProperty("threed_file_name", "Diamond.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addAction("📦 Procedural Cube (Built-in)", [this, node]() {
            node->setProperty("threed_model_url", "cube");
            node->setProperty("threed_file_name", "Cube.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addSeparator();
        menu.addAction("🧑‍🚀 Astronaut (Khronos)", [this, node]() {
            node->setProperty("threed_model_url", "https://modelviewer.dev/shared-assets/models/Astronaut.glb");
            node->setProperty("threed_file_name", "Astronaut.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addAction("🤖 Robot Expressive", [this, node]() {
            node->setProperty("threed_model_url", "https://modelviewer.dev/shared-assets/models/RobotExpressive.glb");
            node->setProperty("threed_file_name", "RobotExpressive.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addAction("🛸 Drone Quadcopter", [this, node]() {
            node->setProperty("threed_model_url", "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Models/master/2.0/Drone/glTF-Binary/Drone.glb");
            node->setProperty("threed_file_name", "Drone.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.exec(mapToGlobal(event->pos()));
        return;
    }

    if (autoBtn.contains(localX, localY)) {
        bool cur = (node->getProperty("threed_auto_rotate", "true") == "true");
        node->setProperty("threed_auto_rotate", cur ? "false" : "true");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (resetBtn.contains(localX, localY)) {
        node->setProperty("threed_yaw", "30");
        node->setProperty("threed_pitch", "20");
        node->setProperty("threed_distance", "2.5");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("3D camera view reset");
        return;
    }

    if (snapBtn.contains(localX, localY)) {
        triggerThreeDViewerSnapshot(node);
        return;
    }

    // 2. Viewport Box Area (start orbit drag)
    float vpY = contentY + barH + 6.0f;
    float bottomRowH = 32.0f;
    float vpH = nh - vpY - bottomRowH - 12.0f;
    QRectF vpRect(10, vpY, contentW, vpH);

    if (vpRect.contains(localX, localY)) {
        m_isOrbiting3D = true;
        m_orbitingNodeId = node->getId();
        m_orbitStartMousePos = event->pos();
        m_orbitInitialYaw = static_cast<float>(std::atof(node->getProperty("threed_yaw", "30").c_str()));
        m_orbitInitialPitch = static_cast<float>(std::atof(node->getProperty("threed_pitch", "20").c_str()));
        return;
    }

    // 3. Bottom Bar: Swatches, Wireframe, Inspector
    float btmY = vpRect.bottom() + 6.0f;
    float swatchX = 14.0f;
    const char* colors[] = {"#1e293b", "#0f172a", "#000000", "#374151", "#f8fafc"};
    for (const char* c : colors) {
        QRectF sw(swatchX, btmY + 4.0f, 18.0f, 18.0f);
        if (sw.contains(localX, localY)) {
            node->setProperty("threed_bg", c);
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
        swatchX += 24.0f;
    }

    QRectF wireR(swatchX + 6.0f, btmY + 2.0f, 76.0f, 22.0f);
    if (wireR.contains(localX, localY)) {
        bool cur = (node->getProperty("threed_wireframe", "false") == "true");
        node->setProperty("threed_wireframe", cur ? "false" : "true");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    float modalW = 86.0f;
    QRectF modalBtn(10 + contentW - modalW, btmY + 2.0f, modalW, 22.0f);
    if (modalBtn.contains(localX, localY)) {
        auto* modal = new UI::ThreeDViewerModal(
            QString::fromStdString(node->getProperty("threed_model_url", "")),
            QString::fromStdString(node->getOutputImagePath()),
            this
        );
        modal->show();
        return;
    }
}

void CanvasWidget::triggerThreeDViewerSnapshot(const std::shared_ptr<Canvas::NodeEntity>& node) {
    if (!node) return;

    std::string modelUrl = node->getProperty("threed_model_url", "");
    auto mesh = Services::GlbModelLoader::instance().loadModel(QString::fromStdString(modelUrl));
    if (!mesh || mesh->vertices.empty()) {
        emit statusMessageChanged("No 3D model loaded to take snapshot");
        return;
    }

    Services::GlbRenderOptions opt;
    opt.width = 800;
    opt.height = 600;
    opt.yaw = static_cast<float>(std::atof(node->getProperty("threed_yaw", "30").c_str()));
    opt.pitch = static_cast<float>(std::atof(node->getProperty("threed_pitch", "20").c_str()));
    opt.distance = static_cast<float>(std::atof(node->getProperty("threed_distance", "2.5").c_str()));
    opt.exposure = static_cast<float>(std::atof(node->getProperty("threed_exposure", "1.0").c_str()));
    opt.backgroundColor = QColor(QString::fromStdString(node->getProperty("threed_bg", "#1e293b")));
    opt.wireframe = (node->getProperty("threed_wireframe", "false") == "true");
    opt.meshColor = QColor(0, 210, 255);

    QImage snapshot = Services::GlbModelLoader::renderMesh(*mesh, opt);
    if (snapshot.isNull()) return;

    // Copy to clipboard
    QGuiApplication::clipboard()->setImage(snapshot);

    // Save to temp image file
    QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/snapshots";
    QDir().mkpath(folder);
    QString filePath = folder + QString("/3d_snap_%1.png").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    snapshot.save(filePath, "PNG");

    node->setOutputImagePath(filePath.toStdString());
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged(QString("3D Snapshot captured and copied to clipboard: %1").arg(filePath));
}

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

void CanvasWidget::showProviderMenu(const std::shared_ptr<Canvas::NodeEntity>& node, const QPoint& screenPos) {
    if (!node) return;
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; font-size: 13px; padding: 4px; }"
        "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
        "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
    );

    std::string curProvider = node->getProperty("provider", "gemini");
    menu.addAction(curProvider == "gemini" ? "✓ ✨ Gemini Cloud API" : "✨ Gemini Cloud API", [this, node]() {
        node->setProperty("provider", "gemini");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Switched Image Editor provider to Gemini Cloud API");
    });

    menu.addAction(curProvider == "comfy-local" ? "✓ ⚡ ComfyUI (Local / Remote)" : "⚡ ComfyUI (Local / Remote)", [this, node]() {
        node->setProperty("provider", "comfy-local");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Switched Image Editor provider to ComfyUI");
    });
    menu.addSeparator();
    menu.addAction("Configure Comfy workflow and bindings...", [this,node]() {
        openComfyWorkflowModalForNode(node);
    });

    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::openNodeInspector(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node) return;

    QDialog* dlg = node->getKind() == Canvas::NodeKind::ImageEditor
        ? static_cast<QDialog*>(new UI::ImageEditorSettingsDialog(node, this, [this,node](const Commands::EditorSettingsState& state){
            if(m_scene.getEntity(node->getId())!=node || node->isGenerating())return false;
            if(Commands::EditorSettingsState::capture(*node)==state)return true;
            m_commandHistory.executeCommand(std::make_unique<Commands::EditorSettingsCommand>(node,state));return true;
        }))
        : static_cast<QDialog*>(new NodeInspectorDialog(node, this));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    connect(dlg, &QDialog::accepted, this, [this, node]() {
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Updated node: %1").arg(QString::fromStdString(node->getTitle())));
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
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
        float localX = worldPos.x - hitNode->getBounds().x;
        float localY = worldPos.y - hitNode->getBounds().y;
        auto hitField = Canvas::NodeLayout::hitTestTextField(*hitNode, QPointF(localX, localY));

        if (hitField) {
            // Ensure this text field is active
            if (!m_textController.isFieldActive(hitNode->getId(), hitField->fieldKey)) {
                startInNodeTextEdit(hitNode, hitField->fieldKey, QPointF(localX, localY));
            }

            menu.addAction("✂️ Cut", [this]() {
                m_textController.cutSelection(m_scene);
            }, QKeySequence::Cut);

            menu.addAction("📄 Copy", [this]() {
                m_textController.copySelection();
            }, QKeySequence::Copy);

            menu.addAction("📋 Paste", [this]() {
                m_textController.pasteFromClipboard(m_scene);
            }, QKeySequence::Paste);

            menu.addAction("Select All", [this]() {
                m_textController.selectAll();
            }, QKeySequence::SelectAll);

            menu.addSeparator();
        }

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

        if (hitNode->getKind() == Canvas::NodeKind::ComfyWorkflow) {
            menu.addAction("⚡ Open ComfyUI Inspector (Double Click)", [this, hitNode]() {
                openComfyWorkflowModalForNode(hitNode);
            });
            menu.addAction("▶️ Run ComfyUI Workflow", [this, hitNode]() {
                executeChainForNode(hitNode);
            });
        }

        if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
            menu.addAction("▶️ Generate Images (Run Selected)", [this, hitNode]() {
                generateImageEditorForNode(hitNode);
            });
            menu.addAction("📝 Send Inputs to Note", [this, hitNode]() {
                sendEditorInputsToNote(hitNode);
            });
            menu.addAction("📝 Send Outputs to Note", [this, hitNode]() {
                sendEditorOutputsToNote(hitNode);
            });
            menu.addAction("🔄 Sync Prompts with Sequence", [this, hitNode]() {
                syncEditorPrompts(hitNode);
            });
            menu.addAction("⇄ Move Selected Input to B", [this, hitNode]() {
                moveSelectedInputToB(hitNode);
            });
            menu.addAction("📦 Export Frames as ZIP", [this, hitNode]() {
                exportEditorImagesZip(hitNode, false);
            });
            menu.addAction("⚡ Select Provider (Gemini / ComfyUI)", [this, hitNode, screenPos]() {
                showProviderMenu(hitNode, screenPos);
            });
        }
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
    inSub->addAction("📝 Text Input (T)", [this, worldPos]() { spawnNode(Canvas::NodeKind::TextInput, worldPos); });
    inSub->addAction("🖼️ Image Viewer (W)", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageViewer, worldPos); });
    inSub->addAction("📥 Image Input (I)", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageInput, worldPos); });
    inSub->addAction("🎬 Media Viewer", [this, worldPos]() { spawnNode(Canvas::NodeKind::MediaViewer, worldPos); });
    inSub->addAction("📜 Prompt Sequence Editor", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptSequenceEditor, worldPos); });

    // Processing
    QMenu* procSub = addNodeMenu->addMenu("⚡ Processing & Analysis");
    procSub->setStyleSheet(menu.styleSheet());
    procSub->addAction("⚙️ Prompt Processor", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptProcessor, worldPos); });
    procSub->addAction("📽️ Video Prompt Processor", [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoPromptProcessor, worldPos); });
    procSub->addAction("🔍 Image Analyzer", [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageAnalyzer, worldPos); });
    procSub->addAction("📊 Prompt Analyzer", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptAnalyzer, worldPos); });
    procSub->addAction("🛡️ Prompt Sanitizer", [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptSanitizer, worldPos); });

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
    aiSub->addAction("📦 3D Viewer", [this, worldPos]() { spawnNode(Canvas::NodeKind::ThreeDViewer, worldPos); });
    aiSub->addAction("🗂️ Batch Prepare", [this, worldPos]() { spawnNode(Canvas::NodeKind::BatchPrepare, worldPos); });
    aiSub->addAction("👁️ Data Reader", [this, worldPos]() { spawnNode(Canvas::NodeKind::DataReader, worldPos); });
    aiSub->addAction("⚡ ComfyUI Workflow", [this, worldPos]() { spawnNode(Canvas::NodeKind::ComfyWorkflow, worldPos); });

    addNodeMenu->addSeparator();
    addNodeMenu->addAction("📌 Note", [this, worldPos]() { spawnNode(Canvas::NodeKind::Note, worldPos); });
    addNodeMenu->addAction("• Reroute Dot", [this, worldPos]() { spawnNode(Canvas::NodeKind::RerouteDot, worldPos); });

    menu.addSeparator();
    menu.addAction("📋 Paste from Clipboard (Ctrl+V)", [this, worldPos]() { pasteFromClipboard(worldPos); });
    menu.addAction("🔍 Frame View (F)", [this]() { frameSelectionOrAll(); });
    menu.addAction("⚡ Spawn 500 Benchmark Items", [this]() { spawnBenchmarkGrid(500); });

    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::wheelEvent(QWheelEvent* event) {
    StyledTooltip::hideTooltip();
    float delta = event->angleDelta().y();
    if (std::abs(delta) < 1.0f) return;

    // Smooth exponential zoom factor
    float zoomFactor = (delta > 0) ? 1.15f : (1.0f / 1.15f);

    float screenX = static_cast<float>(event->position().x());
    float screenY = static_cast<float>(event->position().y());
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());

    if (m_textController.isActive()) {
        Canvas::Point2D worldPos = m_camera.screenToWorld(screenX, screenY, w, h);
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            if (m_textController.handleWheel(m_textController.getActiveNodeId(), QPointF(localX, localY), delta)) {
                return;
            }
        }
    }

    Canvas::Point2D hoverWorldPos = m_camera.screenToWorld(screenX, screenY, w, h);
    auto hitEntity = m_scene.hitTest(hoverWorldPos.x, hoverWorldPos.y);
    auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
    if(hitNode && hitNode->getKind()==Canvas::NodeKind::BatchPrepare && !hitNode->isCollapsed()){
        const auto state=Core::Batch::BatchPrepareNodeState::fromNode(*hitNode);const float x=hoverWorldPos.x-hitNode->getBounds().x;
        const int column=int(x/(hitNode->getBounds().width/4));
        const auto key=column==3?"batch_pack_scroll":column==1?"batch_slice_scroll":"batch_input_scroll";
        const int limit=std::max(0,column==3?int(state.packs.size())-6:column==1?int(state.slicedImages.size())-4:int(state.inputImages.size())-4);
        int value=QString::fromStdString(hitNode->getProperty(key,"0")).toInt();value=std::clamp(value+(delta<0?1:-1),0,limit);
        hitNode->setProperty(key,std::to_string(value));m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());update();return;
    }
    if (hitNode && hitNode->getKind() == Canvas::NodeKind::GeminiChat && !hitNode->isCollapsed()) {
        float localX = hoverWorldPos.x - hitNode->getBounds().x;
        float localY = hoverWorldPos.y - hitNode->getBounds().y;
        float hdrH = hitNode->getHeaderHeight();
        float subHeaderY = hdrH + 6.0f;
        float subHeaderH = 30.0f;
        float composerH = 92.0f;
        float composerY = hitNode->getBounds().height - composerH - 12.0f;
        float msgListY = subHeaderY + subHeaderH + 6.0f;
        float msgListH = composerY - msgListY - 6.0f;
        QRectF msgListRect(10.0f, msgListY, hitNode->getBounds().width - 20.0f, msgListH);
        if (msgListRect.contains(localX, localY)) {
            auto state = Core::Chat::ChatNodeState::fromNode(*hitNode);
            state.scrollOffsetY = std::max(0.0f, state.scrollOffsetY - delta * 0.5f);
            state.saveToNode(*hitNode);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return;
        }
    }

    if (hitNode && (hitNode->getKind() == Canvas::NodeKind::ThreeDViewer || hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) && !hitNode->isCollapsed()) {
        float localX = hoverWorldPos.x - hitNode->getBounds().x;
        float localY = hoverWorldPos.y - hitNode->getBounds().y;
        float nw = hitNode->getBounds().width;
        float nh = hitNode->getBounds().height;
        float vpY = hitNode->getHeaderHeight() + 32.0f;
        float vpH = nh - vpY - 40.0f;
        QRectF vpRect(10, vpY, nw - 20.0f, vpH);
        if (vpRect.contains(localX, localY)) {
            float dist = static_cast<float>(std::atof(hitNode->getProperty("threed_distance", "2.5").c_str()));
            float step = delta > 0 ? -0.2f : 0.2f;
            dist = std::clamp(dist + step, 0.6f, 10.0f);
            hitNode->setProperty("threed_distance", std::to_string(dist));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return;
        }
    }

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
    if (m_textController.isActive()) {
        if (m_textController.handleKeyPress(m_scene, event)) {
            event->accept();
            return;
        }
    }

    int key = getNormalizedKey(event);
    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    Canvas::Point2D cursorWorld = m_camera.screenToWorld(static_cast<float>(m_lastMousePos.x()), static_cast<float>(m_lastMousePos.y()), w, h);

    // 1. Temporary modifier tool switching ONLY when the modifier key itself is pressed
    if (!event->isAutoRepeat()) {
        bool ctrlDown = isPhysicalModifierDown(VK_CONTROL) || (event->modifiers() & Qt::ControlModifier);
        bool altDown = isPhysicalModifierDown(VK_MENU) || (event->modifiers() & Qt::AltModifier);
        bool shiftDown = isPhysicalModifierDown(VK_SHIFT) || (event->modifiers() & Qt::ShiftModifier);

        if (key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Shift || key == Qt::Key_Space) {
            if (ctrlDown && altDown) {
                setActiveTool(CanvasTool::Reroute);
                return;
            }
            if (key == Qt::Key_Shift || (shiftDown && !ctrlDown && !altDown)) {
                setActiveTool(CanvasTool::Selection);
                return;
            }
            if (key == Qt::Key_Control || (ctrlDown && !altDown && !shiftDown)) {
                setActiveTool(CanvasTool::Cutter);
                return;
            }
            if (key == Qt::Key_Alt || key == Qt::Key_Space) {
                m_isSpacePanning = true;
                setCursor(Qt::OpenHandCursor);
                return;
            }
        }
    }

    // 2. Delete / Close Selection (Delete, Backspace, or X)
    if (key == Qt::Key_Delete || key == Qt::Key_Backspace || (key == Qt::Key_X && event->modifiers() == Qt::NoModifier)) {
        deleteSelected();
        return;
    }

    // 3. Quick Search Overlay (Tab or Shift+A)
    if (key == Qt::Key_Tab || (key == Qt::Key_A && (event->modifiers() & Qt::ShiftModifier) && !(event->modifiers() & Qt::ControlModifier))) {
        emit quickSearchRequested(mapToGlobal(m_lastMousePos), cursorWorld);
        return;
    }

    // 4. Toggle Performance HUD & Fullscreen Shortcuts
    if (key == Qt::Key_F3) {
        toggleDebugOverlay();
        return;
    }
    if (key == Qt::Key_F11) {
        auto* mw = qobject_cast<App::MainWindow*>(window());
        if (mw) {
            mw->toggleFullScreenMode();
        } else if (window()) {
            if (window()->isFullScreen()) {
                window()->showNormal();
            } else {
                window()->showFullScreen();
            }
        }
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
        } else if (event->modifiers() & Qt::ControlModifier || isPhysicalModifierDown(VK_CONTROL)) {
            if (key == Qt::Key_D) { alignSelectedNodes(NodeAlignMode::DistributeHorizontally); return; }
            if (key == Qt::Key_E) { alignSelectedNodes(NodeAlignMode::DistributeVertically); return; }
        }
    }

    // 6. Ctrl + Shift + Key Shortcuts (Character studio nodes)
    if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier) ||
        (isPhysicalModifierDown(VK_CONTROL) && isPhysicalModifierDown(VK_SHIFT))) {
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
    if (event->modifiers() & Qt::ControlModifier || isPhysicalModifierDown(VK_CONTROL)) {
        if (key == Qt::Key_F) {
            auto* mw = qobject_cast<App::MainWindow*>(window());
            if (mw) {
                mw->toggleFullScreenMode();
            } else if (window()) {
                if (window()->isFullScreen()) {
                    window()->showNormal();
                } else {
                    window()->showFullScreen();
                }
            }
            return;
        }
        if (key == Qt::Key_Z) { m_commandHistory.undo(); return; }
        if (key == Qt::Key_Y) { m_commandHistory.redo(); return; }
        if (key == Qt::Key_X) { copySelectionToClipboard(); deleteSelected(); return; }
        if (key == Qt::Key_C) { copySelectionToClipboard(); return; }
        if (key == Qt::Key_D) { duplicateSelected(); return; }
        if (key == Qt::Key_V) { pasteFromClipboard(cursorWorld); return; }
        if (key == Qt::Key_A) { m_scene.selectAll(); return; }
        if (key == Qt::Key_B) { spawnBenchmarkGrid(500); return; }
    }

    // 8. Shift + Key Node Creation and Toggle Shortcuts
    if (event->modifiers() == Qt::ShiftModifier) {
        if (key == Qt::Key_W) {
            setSnapToGrid(!m_snapToGrid);
            emit statusMessageChanged(m_snapToGrid ? "Snap to Grid: ON (20px) (Shift+W)" : "Snap to Grid: OFF (Shift+W)");
            return;
        }
        if (key == Qt::Key_L) {
            setSmartGuidesEnabled(!m_smartGuidesEnabled);
            emit statusMessageChanged(m_smartGuidesEnabled ? "Smart Guides (Magnet): ON (Shift+L)" : "Smart Guides (Magnet): OFF (Shift+L)");
            return;
        }
        if (key == Qt::Key_E) {
            setOrthogonalWires(!m_orthogonalWires);
            emit statusMessageChanged(m_orthogonalWires ? "Wire Style: Orthogonal (Shift+E)" : "Wire Style: Spaghetti (Shift+E)");
            return;
        }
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
        if (key == Qt::Key_Z) {
            m_isZPressed = true;
            setActiveTool(CanvasTool::DollyZoom);
            setCursor(Qt::SizeHorCursor);
            return;
        }

        // Direct Node Creation Single Keys (Russian and English keyboard layout independent!)
        if (key == Qt::Key_T) { spawnNode(Canvas::NodeKind::TextInput, cursorWorld); return; }
        if (key == Qt::Key_W) { spawnNode(Canvas::NodeKind::ImageViewer, cursorWorld); return; }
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

    if (key == Qt::Key_Z) {
        m_isZPressed = false;
        if (!m_isDollyZooming && m_baseTool != CanvasTool::DollyZoom) {
            setActiveTool(m_baseTool);
        }
    }

    if (ctrlDown && altDown) {
        setActiveTool(CanvasTool::Reroute);
    } else if (ctrlDown) {
        setActiveTool(CanvasTool::Cutter);
    } else if (shiftDown) {
        setActiveTool(CanvasTool::Selection);
    } else if (!m_isZPressed) {
        // All modifier keys released -> revert to base tool (Edit tool V)!
        setActiveTool(m_baseTool);
    }

    QWidget::keyReleaseEvent(event);
}

void CanvasWidget::focusOutEvent(QFocusEvent* event) {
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
        auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
        if (prevNode) {
            prevNode->setResizeGripHovered(false);
        }
        m_hoveredResizeNodeId = 0;
        update();
    }
    if (m_hoveredImageNodeId != 0) {
        auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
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

void CanvasWidget::leaveEvent(QEvent* event) {
    m_dragImageCandidateNodeId = 0;
    m_clickCandidateImageBox = false;
    m_clickCandidateNodeId = 0;
    if (m_hoveredResizeNodeId != 0) {
        auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
        if (prevNode) {
            prevNode->setResizeGripHovered(false);
        }
        m_hoveredResizeNodeId = 0;
        update();
    }
    if (m_hoveredHeaderNodeId != 0) {
        auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
        if (prevNode) {
            prevNode->setHoveredHeaderButton(-1);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
        }
        m_hoveredHeaderNodeId = 0;
        m_hoveredHeaderButton = -1;
        update();
    }
    if (m_hoveredImageNodeId != 0) {
        auto prevNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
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

void CanvasWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls() || event->mimeData()->hasImage() || event->mimeData()->hasText()) {
        event->acceptProposedAction();
    }
}

void CanvasWidget::dragMoveEvent(QDragMoveEvent* event) {
    event->acceptProposedAction();
}

void CanvasWidget::dropEvent(QDropEvent* event) {
    const QMimeData* mimeData = event->mimeData();
    if (!mimeData) return;

    QStringList files;
    if (mimeData->hasUrls()) {
        for (const QUrl& url : mimeData->urls()) {
            QString localFile = url.toLocalFile();
            QFileInfo fi(localFile);
            QString ext = fi.suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                files.append(localFile);
            }
        }
    } else if (mimeData->hasText()) {
        QString txt = mimeData->text().trimmed();
        if (txt.startsWith("file:///", Qt::CaseInsensitive)) {
            txt = QUrl(txt).toLocalFile();
        }
        if (QFile::exists(txt)) {
            QFileInfo fi(txt);
            QString ext = fi.suffix().toLower();
            if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "bmp" || ext == "gif" || ext == "tiff") {
                files.append(txt);
            }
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

        auto hitEnt = m_scene.hitTest(dropWorld.x, dropWorld.y);
        auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEnt);

        if (hitNode) {
            QString firstFile = files.first();
            std::string pathStd = firstFile.toStdString();

            if (hitNode->getKind() == Canvas::NodeKind::ImageViewer || hitNode->getKind() == Canvas::NodeKind::ImageInput || hitNode->getKind() == Canvas::NodeKind::ImageAnalyzer) {
                hitNode->setImagePathA(pathStd);
                if (hitNode->getKind() == Canvas::NodeKind::ImageAnalyzer) {
                    auto state = Core::Text::ImageAnalyzerNodeState::fromNode(*hitNode);
                    state.imagePath = pathStd;
                    state.saveToNode(*hitNode);
                }
                hitNode->setTitle(QFileInfo(firstFile).fileName().toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), pathStd, true);
                emit statusMessageChanged(QString("Assigned image to %1").arg(QString::fromStdString(hitNode->getTitle())));
                update();
                event->acceptProposedAction();
                return;
            } else if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
                if(hitNode->isGenerating()) {event->ignore();return;}
                const QPointF local(dropWorld.x-hitNode->getBounds().x,dropWorld.y-hitNode->getBounds().y);
                int slot=Canvas::EditorCanvasPaging::inputCell(*hitNode,local);
                if(slot<0) {event->ignore();return;}
                auto images=Canvas::EditorCanvasPaging::editableInputs(*hitNode);
                int added=0;
                for(const auto& file:files) {
                    if(slot>=Canvas::EditorCanvasPaging::limit)break;
                    if(slot>=int(images.size()))images.resize(slot+1);
                    if(!Canvas::EditorCanvasPaging::sourceB(*hitNode))hitNode->setEditorInputChecked(slot,true);
                    images[slot++]=file.toStdString();++added;
                }
                if(Canvas::EditorCanvasPaging::sourceB(*hitNode)) {hitNode->setEditorInputImagesB(images);if(!images.empty())hitNode->setImagePathB(images.front());}
                else {hitNode->setEditorInputImages(images);if(!images.empty())hitNode->setImagePathA(images.front());}
                update();emit statusMessageChanged(QString("Loaded %1 images into source %2").arg(added).arg(Canvas::EditorCanvasPaging::sourceB(*hitNode)?"B":"A"));
                event->acceptProposedAction();return;
            } else if (hitNode->getKind() == Canvas::NodeKind::ImageOutput) {
                hitNode->setImagePathA(pathStd);
                hitNode->setOutputImagePath(pathStd);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), pathStd, true);
                emit statusMessageChanged("Assigned image to Image Output node");
                update();
                event->acceptProposedAction();
                return;
            } else if (hitNode->getKind() == Canvas::NodeKind::CharacterCard ||
                       hitNode->getKind() == Canvas::NodeKind::CharacterAnalyzer ||
                       hitNode->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                hitNode->setImagePathA(pathStd);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), pathStd, true);
                emit statusMessageChanged(QString("Assigned reference image to %1").arg(QString::fromStdString(hitNode->getTitle())));
                update();
                event->acceptProposedAction();
                return;
            }
        }

        importImageFiles(files, dropWorld);
        event->acceptProposedAction();
    }
}

void CanvasWidget::importImageFiles(const QStringList& filePaths, const Canvas::Point2D& centerWorldPos) {
    if (filePaths.isEmpty()) return;

    int count = filePaths.size();
    int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
    float defaultW = 320.0f;
    float defaultH = 260.0f;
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

        auto node = Canvas::NodeFactory::createImageViewerNode(id, x, y, pathStd);
        node->setSelected(true);

        // Queue async decoding for GPU texture cache
        m_imageLoader.queueLoad(id, pathStd, true);

        m_scene.addEntity(node);
        newEntities.push_back(node);
    }

    if (!newEntities.empty()) {
        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(newEntities)));
        Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
        emit statusMessageChanged(QString("Imported %1 image(s) as Image Viewer node(s)").arg(count));
    }

    update();
}

void CanvasWidget::copySelectionToClipboard() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty()) return;

    QByteArray serializedData = Serialization::SceneSerializer::serializeSelected(m_scene);
    if (!serializedData.isEmpty()) {
        QApplication::clipboard()->setText(QString::fromUtf8(serializedData));
        emit statusMessageChanged(QString("Copied %1 entities to clipboard").arg(selected.size()));
    }
}

void CanvasWidget::duplicateSelected() {
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty()) return;

    QByteArray serializedData = Serialization::SceneSerializer::serializeSelected(m_scene);
    if (serializedData.isEmpty()) return;

    auto created = Serialization::SceneSerializer::pasteFromByteArray(serializedData, m_scene, 50.0f, 50.0f);
    if (!created.empty()) {
        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(created)));
        emit statusMessageChanged(QString("Duplicated %1 entities").arg(selected.size()));
    }
}

void CanvasWidget::pasteFromClipboard(const std::optional<Canvas::Point2D>& targetPos) {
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

    // 2. Extract image data or image file paths from clipboard
    auto items = m_clipboardService.extractClipboardItems();

    // 3. Determine world position where paste should occur
    Canvas::Point2D dropPos;
    if (targetPos.has_value()) {
        dropPos = *targetPos;
    } else {
        float w = static_cast<float>(width());
        float h = static_cast<float>(height());
        QPoint localMouse = mapFromGlobal(QCursor::pos());
        QPoint targetScreenPos;
        if (rect().contains(localMouse)) {
            targetScreenPos = localMouse;
        } else if (rect().contains(m_lastMousePos)) {
            targetScreenPos = m_lastMousePos;
        } else {
            targetScreenPos = QPoint(width() / 2, height() / 2);
        }
        dropPos = m_camera.screenToWorld(
            static_cast<float>(targetScreenPos.x()),
            static_cast<float>(targetScreenPos.y()),
            w, h
        );
    }

    // 4. Check if a single node is currently selected
    auto selected = m_scene.getSelectedEntities();
    std::shared_ptr<Canvas::NodeEntity> selNode = nullptr;
    if (selected.size() == 1) {
        selNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(selected[0]);
    }

    // If an image-compatible node is selected and we have an image in clipboard:
    if (selNode && !items.empty()) {
        std::string finalPath;
        if (items[0].type == Services::ClipboardItem::Type::FilePath) {
            finalPath = items[0].filePath;
        } else if (items[0].type == Services::ClipboardItem::Type::ImageData) {
            const QImage& img = items[0].image;
            if (!img.isNull()) {
                QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/pasted";
                QDir().mkpath(cacheDir);
                QString filePath = QString("%1/pasted_%2_%3.png")
                    .arg(cacheDir)
                    .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"))
                    .arg(selNode->getId());
                img.save(filePath, "PNG");
                finalPath = filePath.toStdString();
            }
        }

        if (!finalPath.empty()) {
            if (selNode->getKind() == Canvas::NodeKind::ImageOutput) {
                selNode->setImagePathA(finalPath);
                selNode->setOutputImagePath(finalPath);
            } else {
                selNode->setImagePathA(finalPath);
                if (selNode->getKind() == Canvas::NodeKind::ImageViewer || selNode->getKind() == Canvas::NodeKind::ImageInput) {
                    selNode->setTitle(QFileInfo(QString::fromStdString(finalPath)).fileName().toStdString());
                }
            }
            selNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(selNode->getId());
            m_imageLoader.queueLoad(selNode->getId(), finalPath, true);
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged(QString("Pasted image into %1").arg(QString::fromStdString(selNode->getTitle())));
            update();
            return;
        }
    }

    // 5. If no selected node (or couldn't paste into selected): spawn new ImageViewer node(s)
    if (!items.empty()) {
        QStringList fileList;
        std::vector<std::shared_ptr<Canvas::CanvasEntity>> newEntities;

        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].type == Services::ClipboardItem::Type::FilePath) {
                fileList.append(QString::fromStdString(items[i].filePath));
            } else if (items[i].type == Services::ClipboardItem::Type::ImageData) {
                const QImage& img = items[i].image;
                if (!img.isNull()) {
                    Canvas::EntityId id = m_scene.generateId();
                    QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/pasted";
                    QDir().mkpath(cacheDir);
                    QString filePath = QString("%1/pasted_%2_%3.png")
                        .arg(cacheDir)
                        .arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"))
                        .arg(id);
                    img.save(filePath, "PNG");

                    float nodeW = 320.0f;
                    float nodeH = 260.0f;
                    float spawnX = dropPos.x - (nodeW * 0.5f) + static_cast<float>(i * 30);
                    float spawnY = dropPos.y - (nodeH * 0.5f) + static_cast<float>(i * 30);

                    auto node = Canvas::NodeFactory::createImageViewerNode(
                        id,
                        spawnX,
                        spawnY,
                        filePath.toStdString()
                    );
                    node->setSelected(true);
                    m_imageLoader.queueLoad(id, filePath.toStdString(), true);
                    m_scene.addEntity(node);
                    newEntities.push_back(node);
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
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged("Pasted image into Image Viewer node");
            update();
        }
        return;
    }

    // 6. Plain text fallback: if text copied and text node selected, or spawn TextInput node
    if (!text.isEmpty()) {
        if (selNode && (selNode->getKind() == Canvas::NodeKind::TextInput || selNode->getKind() == Canvas::NodeKind::Note || selNode->getKind() == Canvas::NodeKind::PromptProcessor)) {
            selNode->setContentText(text.toStdString());
            selNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(selNode->getId());
            Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
            emit statusMessageChanged("Pasted text into selected node");
            update();
            return;
        }

        Canvas::EntityId id = m_scene.generateId();
        auto textNode = Canvas::NodeFactory::createTextInputNode(id, dropPos.x - 160.0f, dropPos.y - 90.0f, text.toStdString());
        m_scene.clearSelection();
        textNode->setSelected(true);
        std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = { textNode };
        m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
        Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
        emit statusMessageChanged("Pasted text into new Text Input node");
        update();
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

bool CanvasWidget::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef _WIN32
    if (eventType == "windows_generic_MSG") {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCHITTEST) {
            QWidget* topWin = window();
            if (topWin && !topWin->isMaximized() && !topWin->isFullScreen()) {
                int x = GET_X_LPARAM(msg->lParam);
                int y = GET_Y_LPARAM(msg->lParam);
                QPoint winLocal = topWin->mapFromGlobal(QPoint(x, y));
                const int border = 8;
                if (winLocal.x() <= border || winLocal.x() >= topWin->width() - border ||
                    winLocal.y() >= topWin->height() - border) {
                    *result = HTTRANSPARENT;
                    return true;
                }
            }
        }
    }
#endif
    return QWidget::nativeEvent(eventType, message, result);
}

} // namespace UI
