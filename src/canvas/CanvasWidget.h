#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <memory>
#include <vector>
#include <optional>

#include "CanvasCamera.h"
#include "CanvasScene.h"
#include "../app/LeftToolsPanel.h"
#include "../rendering/D3D11Device.h"
#include "../rendering/ShaderManager.h"
#include "../rendering/TextureManager.h"
#include "../rendering/ImageRenderer.h"
#include "../services/ImageLoader.h"
#include "../services/ClipboardService.h"
#include "../commands/CommandHistory.h"
#include "../debug/PerformanceOverlay.h"

namespace UI {

class CanvasWidget : public QWidget {
    Q_OBJECT

public:
    explicit CanvasWidget(QWidget* parent = nullptr);
    ~CanvasWidget() override;

    Canvas::CanvasScene& getScene() { return m_scene; }
    const Canvas::CanvasScene& getScene() const { return m_scene; }

    Canvas::CanvasCamera& getCamera() { return m_camera; }
    const Canvas::CanvasCamera& getCamera() const { return m_camera; }

    Commands::CommandHistory& getCommandHistory() { return m_commandHistory; }
    enum class NodeAlignMode {
        Left,
        CenterHorizontal,
        Right,
        Top,
        CenterVertical,
        Bottom,
        DistributeHorizontally,
        DistributeVertically
    };

    void alignSelectedNodes(NodeAlignMode mode);
    void importImageFiles(const QStringList& filePaths, const Canvas::Point2D& centerWorldPos);
    void copySelectionToClipboard();
    void pasteFromClipboard();
    void duplicateSelected();
    void exportCanvasToImage(const QString& filePath);
    void frameSelectionOrAll();
    void deleteSelected();
    void toggleDebugOverlay();
    void spawnBenchmarkGrid(int count = 500);

    float getCurrentFps() const { return m_currentFps; }
    float getCurrentFrameTimeMs() const { return m_currentFrameTimeMs; }

    void setActiveTool(CanvasTool tool);
    CanvasTool getActiveTool() const { return m_currentTool; }

    void spawnNode(Canvas::NodeKind kind, const Canvas::Point2D& worldPos);
    void showContextMenu(const QPoint& screenPos, const Canvas::Point2D& worldPos);
    void openNodeInspector(std::shared_ptr<Canvas::NodeEntity> node);
    void openImageEditorForNode(std::shared_ptr<Canvas::NodeEntity> node);
    void openImageViewerForNode(std::shared_ptr<Canvas::NodeEntity> node);

signals:
    void statusMessageChanged(const QString& msg);
    void zoomChanged(float zoom);
    void toolChanged(CanvasTool tool);
    void quickSearchRequested(const QPoint& screenPos, const Canvas::Point2D& worldPos);

protected:
    QPaintEngine* paintEngine() const override { return nullptr; } // Direct3D 11 handles painting
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onRenderTick();

private:
    void initDirect3D();
    void calculateFps();

    // Core Canvas components
    Canvas::CanvasCamera m_camera;
    Canvas::CanvasScene m_scene;
    Commands::CommandHistory m_commandHistory;

    // Rendering subsystems
    std::unique_ptr<Rendering::D3D11Device> m_d3dDevice;
    std::unique_ptr<Rendering::ShaderManager> m_shaderManager;
    std::unique_ptr<Rendering::TextureManager> m_textureManager;
    std::unique_ptr<Rendering::ImageRenderer> m_imageRenderer;

    // Services
    Services::ImageLoader m_imageLoader;
    Services::ClipboardService m_clipboardService;
    Debug::PerformanceOverlay m_perfOverlay;

    // Render loop timer
    QTimer m_renderTimer;
    QElapsedTimer m_frameTimer;
    QElapsedTimer m_fpsTimer;
    int m_frameCount{0};
    float m_currentFps{60.0f};
    float m_currentFrameTimeMs{16.6f};

    // Interaction states
    bool m_isPanning{false};
    QPoint m_lastMousePos;

    bool m_isDraggingEntities{false};
    Canvas::Point2D m_dragStartWorldPos;
    struct EntityInitialPos {
        Canvas::EntityId id;
        Canvas::Point2D initialPos;
    };
    std::vector<EntityInitialPos> m_draggingInitialPositions;

    bool m_isMarqueeSelecting{false};
    Canvas::Point2D m_marqueeStartWorldPos;
    Canvas::Rect m_currentMarqueeWorldRect;

    // Interactive connection wire dragging
    bool m_isConnecting{false};
    Canvas::EntityId m_connectingStartNodeId{0};
    std::string m_connectingStartPortId;
    Canvas::Point2D m_connectingStartWorldPos;
    Canvas::Point2D m_connectingCurrentWorldPos;
    DirectX::XMFLOAT4 m_connectingColor{0.0f, 0.82f, 1.0f, 1.0f};

    CanvasTool m_baseTool{CanvasTool::Edit};
    CanvasTool m_currentTool{CanvasTool::Edit};
    std::optional<CanvasTool> m_savedTool;
    bool m_isSpacePanning{false};
    bool m_isCutting{false};
    Canvas::Point2D m_cutStartWorldPos{0, 0};
    Canvas::Point2D m_cutEndWorldPos{0, 0};
    std::vector<QPoint> m_cutScreenTrail;
    bool m_d3dInitialized{false};
};

} // namespace UI
