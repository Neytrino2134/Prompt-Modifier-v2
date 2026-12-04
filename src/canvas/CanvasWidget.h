#pragma once
#include "../rendering/PresentedFrameStatistics.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <memory>
#include <vector>
#include <optional>
#include <unordered_map>

class QMenu;

#include "../app/GlassSurfaceEffect.h"
#include "CanvasCamera.h"
#include "CanvasScene.h"
#include "CanvasSelectionActions.h"
#include "CanvasTextController.h"
#include "NodeLayout.h"
#include "../app/LeftToolsPanel.h"
#include "../rendering/D3D11Device.h"
#include "../rendering/ShaderManager.h"
#include "../rendering/TextureManager.h"
#include "../rendering/ImageRenderer.h"
#include "../rendering/HostedNodeFrame.h"
#include "../rendering/NotificationOverlay.h"
#include "../services/ImageLoader.h"
#include "../services/ClipboardService.h"
#include "../commands/CommandHistory.h"
#include "../debug/PerformanceOverlay.h"

namespace Canvas { struct IconConverterLayout; }
namespace UI {
struct BatchPreparePressContext;
class NodeHostWindow;

class CanvasWidget : public QWidget {
    Q_OBJECT

  public:
    explicit CanvasWidget(QWidget *parent = nullptr);
    ~CanvasWidget() override;
    bool rendererReady() const { return m_d3dDevice && m_d3dDevice->isInitialized(); }
    // Coalesce scene invalidations; Qt owns the blocking event wait between frames.
    void update();
    // Schedules a frame for a purely visual change (hover, highlight) without re-projecting
    // connected reader/editor/output data the way update() does.
    void requestFrame();
    void setDocumentId(const QString &id) {
        if (id != m_documentId)
            finishInNodeTextEdit();
        m_documentId = id;
    }

    Canvas::CanvasScene &getScene() { return m_scene; }
    const Canvas::CanvasScene &getScene() const { return m_scene; }

    Canvas::CanvasCamera &getCamera() { return m_camera; }
    const Canvas::CanvasCamera &getCamera() const { return m_camera; }

    Commands::CommandHistory &getCommandHistory() { return m_commandHistory; }
    void undoAction();
    void redoAction();
    using NodeAlignMode = Canvas::NodeAlignMode;

    Canvas::CanvasTextController &getTextController() { return m_textController; }
    const Canvas::CanvasTextController &getTextController() const { return m_textController; }

    void startInNodeTextEdit(const std::shared_ptr<Canvas::NodeEntity> &node,
                             const std::string &fieldKey = "content",
                             const QPointF &clickPosInNode = QPointF(-1, -1));
    void finishInNodeTextEdit();
    void refreshImageInputSources();
    void embedConnectedImages(const std::shared_ptr<Canvas::NodeEntity>& node,bool bankB=false);
    void clearNodeTextField(const std::shared_ptr<Canvas::NodeEntity>& node);

    void alignSelectedNodes(NodeAlignMode mode);
    // Wraps the selected canvas entities in a new group (undoable).
    void groupSelectedNodes();
    void ungroup(uint64_t groupId, bool withContent = false);
    void toggleGroupCollapse(uint64_t groupId);
    void toggleGroupGrouping(uint64_t groupId);
    void toggleGroupLock(uint64_t groupId);
    void toggleGroupPalette(uint64_t groupId);
    void setGroupColor(uint64_t groupId, int paletteIndex);
    int groupPaletteAt(const Canvas::Point2D &worldPos, uint64_t *groupId) const;
    void alignGroupMembers(uint64_t groupId, int tool);
    int groupToolbarAt(const Canvas::Point2D &worldPos, uint64_t *groupId) const;
    void renameGroup(uint64_t groupId);
    void copyGroup(uint64_t groupId);
    void duplicateGroup(uint64_t groupId);
    void saveGroupToCatalog(uint64_t groupId);
    void saveGroupToDisk(uint64_t groupId);
    // Adds a group payload (copy / catalog / disk JSON) as a new group, centred on `center` or
    // 50px below-right of where it was copied from. Undoable as one step.
    bool insertGroupPayload(const QByteArray &payload, std::optional<Canvas::Point2D> center = std::nullopt);
    static bool isGroupPayload(const QByteArray &payload);
    void importImageFiles(const QStringList &filePaths, const Canvas::Point2D &centerWorldPos);
    // Plain image entities (no node chrome); used by "detach to canvas" and the Shift drop menu.
    void importImagesAsEntities(const QStringList &filePaths, const Canvas::Point2D &centerWorldPos);
    // A plain bordered text rectangle without a node (an ImageEntity flagged as a text frame).
    std::shared_ptr<Canvas::ImageEntity> createTextFrame(const QString &text, const Canvas::Rect &bounds);
    // In-place editing: a borderless text editor sits exactly over the frame until it loses focus.
    void editTextFrame(const std::shared_ptr<Canvas::ImageEntity> &frame);
    void syncTextFrameEditor();
    void wheelZoom(float screenX, float screenY, float factor); // eased when Settings → Smooth zoom is on
    int textFramePosition(const std::shared_ptr<Canvas::ImageEntity> &frame, const Canvas::Point2D &world) const;
    bool textFrameEditPointer(QMouseEvent *event, int phase); // 0 press, 1 move, 2 release, 3 double click
    // Ctrl+Shift+V: clipboard images / image files become plain canvas images at the cursor.
    void pasteImagesWithoutNodes();
    // Edge/corner resize grips of plain image entities: bit mask 1=L 2=R 4=T 8=B, 0 = none.
    int imageResizeHandleAt(const Canvas::Point2D &worldPos, Canvas::EntityId *entityId = nullptr) const;
    static Qt::CursorShape imageResizeCursor(int handle);
    void showImageDropMenu(const QStringList& files,const Canvas::Point2D& position);
    void createDroppedImageNodes(const QStringList& files,const Canvas::Point2D& position,Canvas::NodeKind kind);
    void updateImageDropHover(QPoint position,Qt::KeyboardModifiers modifiers);
    void stopImageDropHover();
    void copySelectionToClipboard();
    void pasteFromClipboard(const std::optional<Canvas::Point2D> &targetPos = std::nullopt);
    bool pasteIntoImageEditor(const std::shared_ptr<Canvas::NodeEntity>& node, bool imagesOnly = false);
    void duplicateSelected();
    void duplicateSelectedNodes();
    void dockSelectedNodes(Canvas::DockSlot slot);
    void exportCanvasToImage(const QString &filePath);
    void frameSelectionOrAll();
    void deleteSelected();
    bool verifyTextInputInteractions(QString *error);
    bool verifyUndoRedoInteractions(QString *error);
    bool verifyResizePerformance(QString *error);
    void startImageZoomProfile(const QString& output,const QString& directory,int count);
    void startPanelCropProfile(const QString& output,const QString& directory);
    void toggleDebugOverlay();
    void spawnBenchmarkGrid(int count = 500);

    float getCurrentFps() const { return m_currentFps; }
    float getCurrentFrameTimeMs() const { return m_currentFrameTimeMs; }

    void setActiveTool(CanvasTool tool);
    void selectTool(CanvasTool tool);
    CanvasTool getActiveTool() const { return m_currentTool; }

    void setSnapToGrid(bool enabled);
    bool isSnapToGrid() const { return m_snapToGrid; }
    void setSmartGuidesEnabled(bool enabled);
    bool isSmartGuidesEnabled() const { return m_smartGuidesEnabled; }
    void setOrthogonalWires(bool orthogonal);
    void setWireStyle(int style);
    int wireStyle() const { return m_wireStyle; }
    bool isOrthogonalWires() const { return m_orthogonalWires; }

    void setGlassOverlays(const std::vector<Rendering::GlassOverlay> &overlays) {
        m_glassOverlays = overlays;
        update();
    }

    void applyGlassSurface(QWidget *surface, float cornerRadius = 10.0f);
    void refreshGlassSurface(QWidget *surface);
    void repaintGlassSurfaces();
    void setGlassEnabled(bool enabled);
    void refreshTheme();
    void setNotificationProvider(std::function<std::vector<Rendering::NotificationOverlay>()> provider) {
        m_notificationProvider = std::move(provider);
    }
    QImage captureGpuFrame();
    bool isGlassEnabled() const { return m_glassEnabled; }
    float worstFrameTimeMs() const { return m_lastWorstFrameMs; }
    float glassCaptureTimeMs() const { return m_glassCaptureTimeMs; }
    quint64 glassReadbackBytes() const { return m_glassReadbackBytes; }
    void setGlassTestPanelVisible(bool visible);
    bool isGlassTestPanelVisible() const { return m_glassTestVisible; }

    void spawnNode(Canvas::NodeKind kind, const Canvas::Point2D &worldPos, bool centerOnHeader = true);
    void showContextMenu(const QPoint &screenPos, const Canvas::Point2D &worldPos);
    void showConnectionQuickAddMenu(const QPoint &screenPos, const Canvas::Point2D &worldPos,
                                    Canvas::EntityId fromNodeId, const std::string &fromPortId,
                                    Canvas::PortDataType fromType);
    void addNodeAndConnect(Canvas::NodeKind kind, const Canvas::Point2D &worldPos,
                           Canvas::EntityId fromNodeId, const std::string &fromPortId);
    void openNodeInspector(std::shared_ptr<Canvas::NodeEntity> node);
    void openPromptLibrary(std::shared_ptr<Canvas::NodeEntity> node);
    void showLibraryDropdownMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void showPromptCatalogMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    // Opens the catalog under a node control (node-local rect), left edges aligned.
    void showPromptCatalogMenuUnder(const std::shared_ptr<Canvas::NodeEntity> &node, const QRectF &control);
    void exportEditorImages(std::shared_ptr<Canvas::NodeEntity> node, bool all);
    void exportEditorImagesZip(std::shared_ptr<Canvas::NodeEntity> node, bool all);
    void sendEditorInputsToNote(const std::shared_ptr<Canvas::NodeEntity> &node);
    void sendEditorOutputsToNote(const std::shared_ptr<Canvas::NodeEntity> &node);
    void toggleEditorHistory(const std::shared_ptr<Canvas::NodeEntity> &node);
    void sendHistoryToImageInput(const std::shared_ptr<Canvas::NodeEntity> &node,const std::vector<std::string> &paths);
    void syncEditorPrompts(const std::shared_ptr<Canvas::NodeEntity> &node);
    void syncEditorImages(const std::shared_ptr<Canvas::NodeEntity> &node);
    void syncEditorConnections(const std::shared_ptr<Canvas::NodeEntity> &node);
    void syncAllEditorNodes();
    void moveSelectedInputToB(const std::shared_ptr<Canvas::NodeEntity> &node);
    void showProviderMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void showQualityMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void showFormatMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void expandImageOutputRatio(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &targetRatio);
    void appendImageInputFiles(const std::shared_ptr<Canvas::NodeEntity>& node, const QStringList& files);
    void pasteImageInputFiles(const std::shared_ptr<Canvas::NodeEntity>& node);
    void scheduleImageInputPreview(const std::shared_ptr<Canvas::NodeEntity>& node);
    void prepareImageInputAssets(const std::shared_ptr<Canvas::NodeEntity>& node, int action = 0, int modeOverride = -1);
    void sendImageInputToNote(const std::shared_ptr<Canvas::NodeEntity> &node, int mode);
    void sendImageInputSingleCropToNote(const std::shared_ptr<Canvas::NodeEntity> &node);
    void sendImageInputFramesToNote(const std::shared_ptr<Canvas::NodeEntity> &node);
    void openImageEditorForNode(std::shared_ptr<Canvas::NodeEntity> node);
    void openImageViewerForNode(std::shared_ptr<Canvas::NodeEntity> node);
    void openThreeDViewerForNode(std::shared_ptr<Canvas::NodeEntity> node);
    void openIconConverterModalForNode(std::shared_ptr<Canvas::NodeEntity> node);
    void saveIconForNode(const std::shared_ptr<Canvas::NodeEntity> &node);
    bool handleIconConverterMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY, QMouseEvent *event = nullptr);
    void imageToTextForViewer(const std::shared_ptr<Canvas::NodeEntity> &node);
    bool loadIcoIntoNode(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &path);
    void setIconSmoothStrengthFromX(const std::shared_ptr<Canvas::NodeEntity> &node, float localX);
    void showIconSmoothMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const Canvas::IconConverterLayout &layout);
    void openIconPixelEditor(const std::shared_ptr<Canvas::NodeEntity> &node, int size);
    void dropIconConverterFiles(const std::shared_ptr<Canvas::NodeEntity> &node, const QStringList &files, QPointF local, bool nameFromFile = true);
    void openComfyWorkflowModalForNode(std::shared_ptr<Canvas::NodeEntity> node);
    void refreshAllNodes();

    // Node docking: a docked node is pinned over the canvas, a detached one lives in its own
    // window; both leave a ghost card with the node's ports on the canvas.
    void dockNode(const std::shared_ptr<Canvas::NodeEntity> &node, Canvas::DockSlot slot);
    void detachNodeToWindow(const std::shared_ptr<Canvas::NodeEntity> &node);
    void returnNodeToCanvas(const std::shared_ptr<Canvas::NodeEntity> &node);
    // Mini-app window controls: 0 cycles the window size, 1/2 step it to the previous/next screen half.
    void hostWindowCommand(const std::shared_ptr<Canvas::NodeEntity> &node, int command);
    // Dock panel controls: 0/1 move left/right through the quarters, 2/3 left/right half, 4 maximize/restore.
    void dockPanelCommand(const std::shared_ptr<Canvas::NodeEntity> &node, int command);
    // Full Screen Focus: the window goes full screen, its chrome hides and the node fills the whole window.
    void enterNodeFocus(const std::shared_ptr<Canvas::NodeEntity> &node);
    void exitNodeFocus(bool restoreSlot = true);
    Canvas::EntityId m_focusNodeId{0};
    QString m_focusFromSlot; // slot key the node came from; empty = the canvas
    void routeHostWindowEvent(NodeHostWindow *window, QEvent *event);
    // Drag and drop over a node's own window: handled as a drop on that node.
    void routeHostWindowDrag(NodeHostWindow *window, QEvent *event);
    QVariant hostWindowInputQuery(NodeHostWindow *window, Qt::InputMethodQuery query) const;
    // Live resize of a mini-app window: redraw only the windows, with the node rastered at screen
    // scale until the resize settles (then once more at full quality).
    void hostWindowResized(NodeHostWindow *window, bool settled);

  signals:
    void historyAvailabilityChanged(bool canUndo, bool canRedo);
    void frameStatsChanged(float fps, float frameTimeMs);
    void imageResultReady(const QString &document, quint64 nodeId, int frame, const QString &path,
                          const QString &token);
    void statusMessageChanged(const QString &msg);
    // Items dragged out of the catalog window and dropped here (JSON array, drop position in canvas pixels).
    void catalogItemsDropped(const QByteArray &payload, const QPointF &screenPos);
    void zoomChanged(float zoom);
    void toolChanged(CanvasTool tool);
    void snapToGridToggled(bool enabled);
    void smartGuidesToggled(bool enabled);
    void wireStyleToggled(bool orthogonal);
    void wireStyleChanged(int style);
    void quickSearchRequested(const QPoint &screenPos, const Canvas::Point2D &worldPos);
    void nodePieMenuRequested(const QPoint &screenPos, const Canvas::Point2D &worldPos);

  protected:
    QPaintEngine *paintEngine() const override { return nullptr; } // Direct3D 11 handles painting
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool focusNextPrevChild(bool) override { return false; } // Tab belongs to Quick Search, not focus travel.
    void registerShortcuts();
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void leaveEvent(QEvent *event) override;

    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

  private slots:
    void onRenderTick();

  private:
    void updatePointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool updateNodeMoveGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool updateNodeResizeCropGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool updateConnectionGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool updateViewportGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool updateMediaDragGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool handleNodePointerPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, QMouseEvent *event,
                                const Canvas::Point2D &worldPos);
    bool handleNodeHeaderPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX, float localY,
                               QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool beginConnectionOrResize(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool beginToolGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    // Mind-map arrows (CanvasArrowTool.cpp).
    bool beginArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool updateArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool finishArrowGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool selectArrowAt(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool showArrowMenu(const QPoint &globalPos, const Canvas::Point2D &worldPos);
    bool deleteSelectedArrows();
    void refreshArrowOverlay();
    void cancelArrowGestures(); // drops an arrow / scissors / text-frame drag in progress, restores a dragged end
    // Edit tool: drag an arrow's start dot or tip to detach it and attach it to another object.
    std::shared_ptr<Canvas::CanvasArrow> arrowEndAt(const Canvas::Point2D &worldPos, bool &tip) const;
    bool beginArrowEndDrag(QMouseEvent *event, const Canvas::Point2D &worldPos);
    struct ArrowEndDrag {
        std::shared_ptr<Canvas::CanvasArrow> arrow;
        bool tip{false};
        Canvas::CanvasArrow before;
    };
    std::optional<ArrowEndDrag> m_arrowEndDrag;
    // Edit tool: drag an arrow by its line; free ends move with it, attached objects are carried along.
    bool beginArrowLineDrag(QMouseEvent *event, const Canvas::Point2D &worldPos);
    struct ArrowLineDrag {
        std::shared_ptr<Canvas::CanvasArrow> arrow;
        Canvas::Point2D grab;
        Canvas::CanvasArrow before;
        std::vector<std::pair<Canvas::EntityId, Canvas::Point2D>> objects; // attached objects and their start positions
        Canvas::Point2D delta;
    };
    std::optional<ArrowLineDrag> m_arrowLineDrag;
    // GPU-drawn panel above the selected arrows; right to left: close, reverse, colour swatches.
    struct ArrowBar {
        Canvas::Rect pill;
        std::vector<Canvas::Rect> buttons; // 0 close, 1 reverse, 2.. swatches
    };
    std::optional<ArrowBar> arrowBar() const;
    int arrowBarHit(QPointF pos) const; // -1 none, button index, or buttons.size() for the background
    bool arrowBarPointerHover(QMouseEvent *event);
    bool arrowBarPress(QMouseEvent *event);
    void addArrowBarVisuals(Rendering::HostedNodeFrame &frame);
    int m_arrowBarHover{-1};
    // Rectangle marks (CanvasRectangleTool.cpp): the tool draws them, a palette + close panel sits above the selected ones.
    bool m_isDrawingRectangle{false}; // dragging out a mark; the corners are m_textFrameStart / m_textFrameEnd
    bool beginRectangleGesture(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool finishRectangleGesture(const Canvas::Point2D &worldPos);
    std::vector<std::shared_ptr<Canvas::RectangleEntity>> selectedRectangles() const;
    struct RectangleBar {
        Canvas::Rect pill;
        std::vector<Canvas::Rect> buttons; // 0 close, 1.. colour swatches
    };
    std::optional<RectangleBar> rectangleBar() const;
    int rectangleBarHit(QPointF pos) const;
    bool rectangleBarPointerHover(QMouseEvent *event);
    bool rectangleBarPress(QMouseEvent *event);
    void addRectangleBarVisuals(Rendering::HostedNodeFrame &frame);
    int m_rectangleBarHover{-1};
    bool handleSelectionKeys(QKeyEvent *event, int key);
    bool handleCreationKeys(QKeyEvent *event, int key, const Canvas::Point2D &cursorWorld);
    bool handleControlKeys(QKeyEvent *event, int key, const Canvas::Point2D &cursorWorld);
    void finishPolygonDraft(const std::shared_ptr<Canvas::NodeEntity> &node);
    bool finishPendingPolygon(bool cancel); // Space / Enter finish, Esc cancels the N-gon under construction
    bool handleImageInputPreviewPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                      float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool handleImageInputSettingsPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                       float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool handleEditorOutputPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                 float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool handleEditorInputPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);

    bool handleBatchPacksPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY,
                               QMouseEvent *event, BatchPreparePressContext &context);
    bool handleBatchViewsPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY,
                               QMouseEvent *event, BatchPreparePressContext &context);
    bool handleBatchSlicePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY,
                               QMouseEvent *event, BatchPreparePressContext &context);
    bool handleBatchInputsPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY,
                                QMouseEvent *event, BatchPreparePressContext &context);
    bool handleTextInputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY,
                                  QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool handleImageEditorBodyPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                    float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool handleImageInputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                   float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool navigateImageInput(const std::shared_ptr<Canvas::NodeEntity> &node, int delta);
    bool handleImageOutputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                    float localY, QMouseEvent *event, const Canvas::Point2D &worldPos);
    QString m_documentId{"tab_main"};
    void initDirect3D();
    void calculateFps(bool presented);
    void handleGeminiChatMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                    float localY);
    void sendChatMessageForNode(Canvas::EntityId nodeId);
    // AI Chat: choose a mode (persona index) and / or the model (0 Flash, 1 Pro); -1 keeps it. The highlight slides.
    void chooseChatMode(const std::shared_ptr<Canvas::NodeEntity> &node, int persona, int model);
    void handlePromptProcessorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                         float localY);
    void triggerPromptProcessorEnhance(const std::shared_ptr<Canvas::NodeEntity> &node);
    void setPromptProcessorImage(const std::shared_ptr<Canvas::NodeEntity> &node, const std::string &path);
    void pastePromptProcessorImage(const std::shared_ptr<Canvas::NodeEntity> &node);
    void refreshPromptProcessorSources();
    void handleTranslatorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                    float localY);
    void triggerTranslatorRun(const std::shared_ptr<Canvas::NodeEntity> &node);
    void handlePromptSanitizerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                         float localY);
    void triggerPromptSanitizerRun(const std::shared_ptr<Canvas::NodeEntity> &node);
    void handlePromptAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                        float localY);
    void triggerPromptAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity> &node);
    void handleImageAnalyzerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                       float localY);
    void triggerImageAnalyzerRun(const std::shared_ptr<Canvas::NodeEntity> &node, bool isImageToText = false);
    void handleDataReaderMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                    float localY);
    void refreshDataReaders();
    void refreshMediaViewers();
    void appendMediaFiles(const std::shared_ptr<Canvas::NodeEntity>& node,const QStringList& files);
    void handleMediaViewerMousePress(const std::shared_ptr<Canvas::NodeEntity>& node,float x,float y);
    bool m_readerProjectionDirty{true};
    void triggerDataReaderRun(const std::shared_ptr<Canvas::NodeEntity> &node);
    void handleNoteMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX, float localY);
    void appendNoteImages(const std::shared_ptr<Canvas::NodeEntity>& node,const QStringList& paths);
    void syncNoteImageConnections(const std::shared_ptr<Canvas::NodeEntity>& node);
    void handlePromptSequenceEditorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                              float localY);
    void triggerPromptSequenceModify(const std::shared_ptr<Canvas::NodeEntity> &node);
    void handleImageSequenceGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                                float localY);
    void triggerImageSequenceGenerate(const std::shared_ptr<Canvas::NodeEntity> &node);
    void handleThreeDGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                         float localY, QMouseEvent *event);
    void triggerThreeDGenerate(const std::shared_ptr<Canvas::NodeEntity> &node);
    void refreshThreeDNode(const std::shared_ptr<Canvas::NodeEntity> &node);
    void setThreeDSlotImage(const std::shared_ptr<Canvas::NodeEntity> &node, int slot, const QString &path);
    void startThreeDMonitoring(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &remoteTaskId);
    void applyThreeDResult(Canvas::EntityId nodeId, bool success, const QString &status, const QString &taskId,
                           const QString &modelUrl, const QString &renderUrl, const QString &error);
    void handleThreeDViewerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                      float localY, QMouseEvent *event);
    void triggerThreeDViewerSnapshot(const std::shared_ptr<Canvas::NodeEntity> &node);
    std::weak_ptr<Canvas::NodeEntity> m_activeBatchPrepareNode;
    void showBatchPrepareMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void handleBatchPrepareMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                      float localY, QMouseEvent *event);
    void triggerBatchPrepareSlice(const std::shared_ptr<Canvas::NodeEntity> &node, bool sliceAll = false);
    void triggerBatchPrepare3DBatch(const std::shared_ptr<Canvas::NodeEntity> &node);
    void triggerBatchPrepareZip(const std::shared_ptr<Canvas::NodeEntity> &node);

    // Core Canvas components
    Canvas::CanvasCamera m_camera;
    Canvas::CanvasScene m_scene;
    Canvas::CanvasTextController m_textController;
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
    bool m_rendering{false};
    QTimer m_idleStatsTimer;
    qint64 m_lastPresentedTime{0};
    QElapsedTimer m_frameTimer;
    float m_currentFps{0.0f};
    float m_currentFrameTimeMs{0.0f};

    // Interaction states
    bool m_isPanning{false};
    QPoint m_lastMousePos;
    // Tab: a short press opens Quick Search, holding it opens the node pie menu.
    QTimer *m_tabHoldTimer{nullptr};
    QPoint m_tabHoldScreenPos;
    Canvas::Point2D m_tabHoldWorldPos;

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
    std::shared_ptr<Canvas::ConnectionEntity> m_detachedConnection;
    void finishConnectionGesture();
    void finishNodeGeometryGesture();
    Canvas::EntityId m_connectingStartNodeId{0};
    std::string m_connectingStartPortId;
    Canvas::Point2D m_connectingStartWorldPos;
    Canvas::Point2D m_connectingCurrentWorldPos;
    DirectX::XMFLOAT4 m_connectingColor{0.0f, 0.82f, 1.0f, 1.0f};
    // Dynamic hover states for sockets & connections & headers
    Canvas::EntityId m_hoveredNodeId{0};
    std::string m_hoveredPortId;
    Canvas::EntityId m_hoveredResizeNodeId{0};
    Canvas::EntityId m_hoveredHeaderNodeId{0};
    int m_hoveredHeaderButton{-1};
    Canvas::EntityId m_hoveredImageNodeId{0};
    int m_hoveredImageActionBtn{-1};
    QPoint m_dragImageStartPos;
    Canvas::EntityId m_dragImageCandidateNodeId{0};
    bool m_clickCandidateImageBox{false};
    Canvas::EntityId m_clickCandidateNodeId{0};
    QPoint m_clickCandidateMousePos;
    Canvas::ConnectionId m_hoveredConnectionId{0};
    std::shared_ptr<Canvas::ConnectionEntity> hitTestConnection(const Canvas::Point2D &worldPos,
                                                                float hitThreshold = 14.0f) const;

    // Node Resizing
    bool m_isResizingNode{false};
    Canvas::EntityId m_resizingNodeId{0};
    int m_imageResizeHandle{0};
    Canvas::Point2D m_resizeStartWorldPos{0.0f, 0.0f};
    Canvas::Rect m_resizeInitialBounds{0.0f, 0.0f, 0.0f, 0.0f};

    // Crop / Grid Overlay Dragging
    Canvas::EntityId m_draggingCropNodeId{0};
    int m_draggingCropHandle{-1};
    Canvas::Point2D m_cropDragStartWorldPos{0.0f, 0.0f};
    QRectF m_cropImageRect;
    QRectF m_cropInitialBounds{0.0f, 0.0f, 1.0f, 1.0f};
    std::vector<QPointF> m_cropInitialPolygon; // N-gon being moved

    // 3D Viewport Orbiting
    bool m_isOrbiting3D{false};
    Canvas::EntityId m_orbitingNodeId{0};
    QPoint m_orbitStartMousePos;
    float m_orbitInitialYaw{0.0f};
    float m_orbitInitialPitch{0.0f};

    // In-node text editing methods
    void startInlineTextEdit(const std::shared_ptr<Canvas::NodeEntity> &node);
    void finishInlineTextEdit();

    // Node interactive menus & actions
    void showModelSelectionMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void applyEditorModel(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &modelId);
    void showAspectRatioMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void showResolutionMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos);
    void refreshImageOutputInputs();
    void refreshIconConverters();
    void generateImageForNode(const std::shared_ptr<Canvas::NodeEntity> &node);
    void generateImageEditorForNode(const std::shared_ptr<Canvas::NodeEntity> &node);
    void executeChainForNode(const std::shared_ptr<Canvas::NodeEntity> &node);

    CanvasTool m_baseTool{CanvasTool::Edit};
    CanvasTool m_currentTool{CanvasTool::Edit};
    std::optional<CanvasTool> m_savedTool;
    bool m_isSpacePanning{false};
    bool m_isCutting{false};
    // Arrow tool: drawing an arrow, or with Ctrl a scissors stroke that cuts arrows.
    bool m_isDrawingArrow{false};
    bool m_isDrawingTextFrame{false}; // Text tool: dragging out a new text frame
    Canvas::Point2D m_textFrameStart, m_textFrameEnd;
    bool m_isArrowCutting{false};
    Canvas::EntityId m_arrowStartEntity{0};
    Canvas::Point2D m_arrowStartPos{0, 0};
    Canvas::Point2D m_arrowEndPos{0, 0};
    std::vector<Canvas::Point2D> m_arrowScissors;
    Canvas::ArrowStyle m_arrowStyle{Canvas::ArrowStyle::Straight};
    Canvas::Point2D m_cutStartWorldPos{0, 0};
    Canvas::Point2D m_cutEndWorldPos{0, 0};
    std::vector<QPoint> m_cutScreenTrail;

    // Dolly Zoom state
    bool m_isDollyZooming{false};
    QPoint m_dollyStartScreenPos;
    Canvas::Point2D m_dollyStartWorldPos{0, 0};
    float m_dollyInitialZoom{1.0f};
    bool m_isZPressed{false};

    // Grid snapping & Smart alignment guides & Wire style
    bool m_snapToGrid{false};
    bool m_smartGuidesEnabled{false};
    bool m_orthogonalWires{true};
    int m_wireStyle{1};
    std::vector<Rendering::SmartGuide> m_activeSmartGuides;
    bool m_captureGpuFrameRequested = false;
    QImage m_capturedGpuFrame;
    void readGpuFrame();
    std::function<std::vector<Rendering::NotificationOverlay>()> m_notificationProvider;
    std::vector<Rendering::GlassOverlay> m_glassOverlays;

    std::vector<Rendering::GlassOverlay> glassOverlaysForFrame(const Rendering::HostedNodeFrame *hosted = nullptr);
    void addMovingToolPanels(std::vector<Rendering::HostedSprite> &sprites);
    Canvas::Rect glassTestRect() const;
    QPoint m_glassTestPosition{160, 100};
    QPoint m_glassDragOffset;
    QElapsedTimer m_glassAnimationTimer;
    std::vector<QPointer<GlassSurfaceEffect>> m_glassSurfaces;
    struct GlassCaptureRegion {
        QPointer<GlassSurfaceEffect> effect;
        QRect source;
        QPoint offset;
        int row;
    };
    Rendering::ComPtr<ID3D11Texture2D> m_glassReadback;
    bool m_glassEnabled{true};
    float m_glassCaptureTimeMs{0};
    quint64 m_glassReadbackBytes{0};
    Rendering::PresentedFrameStatistics m_presentedFrames;
    float m_lastWorstFrameMs{0};
    void captureGlassSurfaces();
    bool m_glassTestVisible{false};
    bool m_glassTestDragging{false};

    // Node docking and detached windows (CanvasNodeHosting*.cpp)
    struct HostScope;
    struct DockTargetPanel {
        int side; // 0 top strip, 1 left, 2 right
        Canvas::Rect rect;
        float opacity;
        std::vector<std::pair<Canvas::DockSlot, Canvas::Rect>> buttons; // panel-local
    };
    bool hostedMousePress(QMouseEvent *event);
    bool hostedMouseMove(QMouseEvent *event);
    bool hostedMouseRelease(QMouseEvent *event);
    bool hostedDoubleClick(QMouseEvent *event);
    bool hostedWheel(QWheelEvent *event);
    bool hostedKey(QKeyEvent *event);
    bool hostedInputMethod(QInputMethodEvent *event);
    void layoutHostedNodes();
    Rendering::HostedNodeFrame buildHostedFrame();
    void renderHostWindows();
    void closeHostWindows();
    std::vector<std::shared_ptr<Canvas::NodeEntity>> hostedNodes() const;
    std::shared_ptr<Canvas::NodeEntity> dockedNodeAt(QPointF canvasPos) const;
    std::shared_ptr<Canvas::NodeEntity> ghostAt(const Canvas::Point2D &world) const;
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> queryWithGhosts(const Canvas::Rect &rect) const;
    Canvas::Rect dockArea() const;
    Canvas::Rect dockedScreenRect(const Canvas::NodeEntity &node) const;
    Canvas::Rect dockTargetRect(const Canvas::NodeEntity &node) const;
    Qt::Edges dockResizeEdges(const Canvas::NodeEntity &node, QPointF canvasPos) const;
    std::shared_ptr<Canvas::NodeEntity> dockResizeAt(QPointF canvasPos, Qt::Edges *edges) const;
    QPointF hostOrigin(const Canvas::NodeEntity &node) const;
    Canvas::CanvasCamera hostCamera(const Canvas::NodeEntity &node, QPointF origin) const;
    Canvas::CanvasCamera cameraForNode(const Canvas::NodeEntity &node) const;
    NodeHostWindow *hostWindowFor(Canvas::EntityId id) const;
    void updateDockTargets(QPoint pos);
    void clearDockTargets();
    std::vector<DockTargetPanel> dockTargetPanels() const;
    void addHostingActions(QMenu &menu, const std::shared_ptr<Canvas::NodeEntity> &node);
    void dispatchHostedPress(const std::shared_ptr<Canvas::NodeEntity> &node, QPointF origin, QMouseEvent *event);
    void showGhostMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &globalPos);

    Canvas::EntityId m_hostScopeId{0};
    Canvas::CanvasCamera m_hostCanvasCamera;
    Canvas::EntityId m_hostCaptureId{0};
    bool m_hostTearPending{false};
    QPoint m_hostPressPos;
    QPointF m_hostPressLocal;
    bool m_hostWindowDrag{false};
    QPoint m_hostWindowDragOffset;
    bool m_hostHovering{false};
    std::unordered_map<Canvas::EntityId, int> m_hostSlots;
    std::vector<NodeHostWindow *> m_hostWindows;
    Canvas::EntityId m_dockDragNodeId{0};
    Canvas::DockSlot m_dockHoverSlot{Canvas::DockSlot::None};
    bool m_dockPanelShown[3]{};
    QElapsedTimer m_dockPanelClock[3];
    Canvas::EntityId m_ghostDragId{0};
    Canvas::Point2D m_ghostDragStartWorld;
    Canvas::Point2D m_ghostDragStartPos;
    Canvas::EntityId m_ghostHoverId{0};
    Canvas::EntityId m_dockResizeId{0};
    Qt::Edges m_dockResizeEdges;
    QPoint m_dockResizeStart;
    QSizeF m_dockResizeStartSize;

    // Node groups and the multi-selection panel (CanvasNodeGroups.cpp). The panel is drawn on
    // the GPU in canvas pixels above the selection: [Create Group (N)] [undo redo | 6 align].
    struct SelectionPanel {
        Canvas::Rect create, toolbar;
        Canvas::Rect buttons[13]; // undo, redo, align left/center/right/top/middle/bottom, distribute X, pack X, distribute Y, pack Y, optimize
    };
    std::optional<SelectionPanel> selectionPanel() const;
    int selectionPanelHit(QPointF pos) const; // -1 none, 0 create, 1 undo, 2 redo, 3..8 align
    bool selectionPanelPress(QMouseEvent *event);
    bool groupPointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos);
    const Canvas::NodeGroup *groupHeaderAt(const Canvas::Point2D &worldPos) const;
    bool groupHeaderPress(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool groupButtonPress(QMouseEvent *event, const Canvas::Point2D &worldPos);
    uint64_t m_activeGroupId{0}; // last group grabbed by its header: Ctrl+C copies it
    bool groupHeaderDoubleClick(const Canvas::Point2D &worldPos);
    bool groupDetachPress(QMouseEvent *event, const Canvas::Point2D &worldPos);
    void updateGroupDropTarget(const Canvas::Point2D &worldPos);
    std::unique_ptr<Commands::ICommand> takeGroupGestureCommand(bool moved);
    void resetGroupGesture();
    void addGroupVisuals(Rendering::HostedNodeFrame &frame);
    // Hover action bar of plain image entities (CanvasImageEntityBar.cpp): close, embed in Viewer or Input, copy, download, 100 %.
    struct ImageBar {
        Canvas::EntityId id{0};
        Canvas::Rect pill;
        Canvas::Rect buttons[6];
    };
    // Font controls at the bottom right of a text frame: A-, A+, bold, italic, left, centre, right, colour.
    struct TextStyleBar {
        Canvas::Rect pill;
        Canvas::Rect buttons[8];
    };
    std::optional<TextStyleBar> textStyleBar() const;
    std::shared_ptr<Canvas::ImageEntity> hoveredImageEntity() const;
    std::optional<ImageBar> imageEntityBar() const;
    int imageBarHit(QPointF pos) const; // -1 none, 0..5 button, 6 background
    bool imageBarPointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos);
    bool imageBarPress(QMouseEvent *event);
    void addImageBarVisuals(Rendering::HostedNodeFrame &frame);
    Canvas::EntityId m_imageBarEntity{0};
    int m_imageBarButton{-1};
    QByteArray groupPayload(const Canvas::NodeGroup &group) const;
    void groupHeaderButton(uint64_t groupId, int button, bool shift = false);
    int m_selectionPanelHover{-1};
    uint64_t m_groupDragId{0};
    uint64_t m_groupDropTargetId{0};
    uint64_t m_groupHoverId{0}; // group whose header button m_groupHoverButton is hovered
    int m_groupHoverButton{-1};
    std::optional<std::vector<Canvas::NodeGroup>> m_groupsBeforeGesture; // Ctrl+Alt pull-out in progress

    bool m_d3dInitialized{false};
    QElapsedTimer m_textDoubleClickClock;
    QPoint m_textDoubleClickPosition;
    Canvas::EntityId m_textDoubleClickNode{0};
    std::string m_textDoubleClickField;
};

} // namespace UI


