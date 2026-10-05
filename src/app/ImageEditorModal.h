#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QImage>
#include <QPixmap>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QComboBox>
#include <QLineEdit>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QMouseEvent>
#include <QPainter>
#include <QVector>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QTransform>
#include <QColorDialog>
#include <QCheckBox>
#include <memory>
#include <functional>
#include <algorithm>

namespace UI {

class ColorPickerWidget : public QWidget {
    Q_OBJECT

public:
    explicit ColorPickerWidget(QWidget* parent = nullptr);
    ~ColorPickerWidget() override = default;

    QColor color() const { return m_color; }
    void setColor(const QColor& c);

signals:
    void colorChanged(const QColor& c);

private slots:
    void onHexEdited();
    void onPickCustom();

private:
    void updateUiFromColor();

    QColor m_color{QColor("#ef4444")};
    QFrame* m_previewSwatch{nullptr};
    QLineEdit* m_hexInput{nullptr};
    QLabel* m_rgbLabel{nullptr};
    QVector<QPushButton*> m_presetBtns;
};

class MaskPaintCanvas : public QWidget {
    Q_OBJECT

public:
    enum class Tool {
        Brush,
        Rectangle,
        Hand,
        Zoom,
        Transform,
        Pencil,
        ColorRectangle,
        Eyedropper
    };

    enum class TransformHandle {
        None,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight,
        Body
    };

    struct Snapshot {
        QImage mask;
        QImage rasterEdits;
        QRectF imageState;
        bool isFlipped{false};
        QSize canvasSize;
        QString backgroundType;
    };

    explicit MaskPaintCanvas(QWidget* parent = nullptr);
    ~MaskPaintCanvas() override = default;

    void setImage(const QImage& img);
    QImage sourceImage() const { return m_sourceImage; }
    QImage getMask() const;
    QImage getRasterEdits() const { return m_rasterEdits; }
    QImage getCompositeImage() const;
    QImage renderComposite() const;

    void clearMask();
    void clearRasterEdits();
    void setMask(const QImage& mask);
    void setRasterEdits(const QImage& edits);

    void undo();
    void redo();
    void undoMask() { undo(); }
    void redoMask() { redo(); }

    void setBrushSize(int sz);
    int brushSize() const { return m_brushSize; }

    void setEraser(bool isEraser) { m_isEraser = isEraser; }
    bool isEraser() const { return m_isEraser; }

    void setBrushOpacity(float op) { m_brushOpacity = std::clamp(op, 0.0f, 1.0f); }
    float brushOpacity() const { return m_brushOpacity; }

    void setDrawColor(const QColor& c) { m_drawColor = c; update(); }
    QColor drawColor() const { return m_drawColor; }

    void setTool(Tool tool);
    Tool tool() const { return m_tool; }

    double zoom() const { return m_zoom; }
    QPointF viewOffset() const { return m_viewOffset; }

    QPointF imagePosition(const QPointF& viewportPoint) const;
    QPointF viewportPosition(const QPointF& imagePoint) const;

    void zoomAt(double value, const QPointF& anchor);
    void fitView();
    void actualSize();
    void commitStroke() { finishGesture(); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

    // Canvas resolution, aspect ratio and background
    QSize canvasSize() const { return m_canvasSize; }
    void setCanvasSize(const QSize& sz);

    QString resolution() const { return m_resolution; }
    void setResolution(const QString& res);

    QString aspectRatio() const { return m_aspectRatio; }
    void setAspectRatio(const QString& ratio);

    QString backgroundType() const { return m_backgroundType; }
    void setBackgroundType(const QString& bg);

    // Image Transform & Orientation
    bool isFlipped() const { return m_isFlipped; }
    void setFlipped(bool flipped);
    void toggleFlip() { setFlipped(!m_isFlipped); }

    QRectF imageState() const { return m_imageState; }
    void setImageState(const QRectF& state);

    bool isSnappingEnabled() const { return m_isSnappingEnabled; }
    void setSnappingEnabled(bool enable) { m_isSnappingEnabled = enable; }

    bool isFreeAspect() const { return m_isFreeAspect; }
    void setFreeAspect(bool free) { m_isFreeAspect = free; }

    void fitImageToCanvas();
    void fillImageToCanvas();
    void resetCanvas();

signals:
    void viewChanged(double zoom);
    void historyChanged(bool undo, bool redo);
    void brushSizeChanged(int size);
    void canvasSizeChanged(const QSize& size);
    void colorPicked(const QColor& color);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    void paintBrushStroke(const QPointF& imgPos);
    void paintBrushLine(const QPointF& from, const QPointF& to);
    void paintPencilStroke(const QPointF& imgPos);
    void paintPencilLine(const QPointF& from, const QPointF& to);

    void finishGesture(bool cancel = false);
    void notifyHistory();
    void updateCursor();
    void rememberSnapshot();
    void trimHistory();
    Snapshot takeSnapshot() const;
    void applySnapshot(const Snapshot& s);

    void recalculateCanvasSize();
    TransformHandle hitTestHandle(const QPointF& boardPos) const;
    QRectF computeImageBoardRect() const;

    QVector<Snapshot> m_undo;
    QVector<Snapshot> m_redo;
    Snapshot m_gestureBefore;

    QImage m_sourceImage;
    QImage m_maskImage;
    QImage m_rasterEdits;

    QSize m_canvasSize{1024, 1024};
    QString m_resolution{"auto"};
    QString m_aspectRatio{"free"};
    QString m_backgroundType{"checkerboard"};

    QRectF m_imageState{0, 0, 1024, 1024}; // width, height and center offset (x, y) relative to board center
    bool m_isFlipped{false};
    bool m_isSnappingEnabled{true};
    bool m_isFreeAspect{false};

    int m_brushSize{35};
    bool m_isEraser{false};
    float m_brushOpacity{0.8f};
    QColor m_drawColor{QColor("#ef4444")};

    Tool m_tool{Tool::Brush};
    double m_zoom{1.0};
    QPointF m_viewOffset;

    bool m_isDrawing{false};
    bool m_isPanning{false};
    bool m_isTransforming{false};
    bool m_spaceHeld{false};
    bool m_hovering{false};

    TransformHandle m_activeHandle{TransformHandle::None};
    QPointF m_lastPos, m_startPos, m_hoverPos, m_panStart, m_panOrigin;
    QPointF m_transformStartMouse;
    QRectF m_transformStartRect;
    double m_transformStartAspect{1.0};
};

class ImageEditorModal : public QDialog {
    Q_OBJECT

public:
    explicit ImageEditorModal(const QString& sourceImagePath, QWidget* parent = nullptr);
    ~ImageEditorModal() override;

    QString getPrompt() const;
    QImage getGeneratedMask() const;
    bool isApplied() const { return m_applied; }
    QString outputPath() const { return m_outputPath; }
    QString sourcePath() const { return m_sourcePath; }
    QString maskPath() const { return m_maskPath; }
    void setGenerationSettings(const QString& model, const QString& aspectRatio, const QString& resolution);
    void setInitialMask(const QString& path);
    void setInitialPrompt(const QString& prompt);

signals:
    void inpaintRequested(const QString& prompt, const QImage& baseImg, const QImage& maskImg);

private slots:
    void onBrushSizeChanged(int val);
    void onOpacityChanged(int val);
    void onToggleEraser(bool checked);
    void onClearMask();
    void onRunInpaint();
    void onApplyAndClose();

    // React ImageEditorModal Parity Slots
    void onResolutionChanged(int index);
    void onAspectRatioChanged(int index);
    void onBackgroundButtonClicked(const QString& bg);
    void onPickCustomBackground();
    void onRemoveObject();
    void onRemoveBackground();
    void onRequestModification();
    void onFitImage();
    void onFillImage();
    void onFlipImage();
    void onResetCanvas();
    void onColorPickedFromCanvas(const QColor& c);
    void onColorChanged(const QColor& c);
    void onToolButtonClicked(MaskPaintCanvas::Tool tool);

private:
    void setupUi();
    void updateCanvasSizeDisplay();
    void updateToolButtonsState();

    QString m_sourcePath;
    QString m_outputPath;
    QString m_maskPath;
    QString m_taskId;
    QString m_model{"gemini-2.5-flash-image"};
    QString m_ratio{"1:1"};
    QString m_resolution{"1K"};
    QImage m_sourceImage;
    bool m_applied{false};
    bool m_isProcessing{false};

    // UI Widgets
    MaskPaintCanvas* m_paintCanvas{nullptr};
    ColorPickerWidget* m_colorPicker{nullptr};

    // Left Sidebar
    QComboBox* m_resCombo{nullptr};
    QLabel* m_canvasDimLabel{nullptr};
    QComboBox* m_ratioCombo{nullptr};
    QVector<QPushButton*> m_bgButtons;
    QCheckBox* m_snapCheck{nullptr};
    QCheckBox* m_freeAspectCheck{nullptr};

    QSlider* m_brushSizeSlider{nullptr};
    QLabel* m_brushSizeLabel{nullptr};
    QSlider* m_opacitySlider{nullptr};
    QLabel* m_opacityLabel{nullptr};

    QLineEdit* m_promptEdit{nullptr};
    QPushButton* m_sendModificationBtn{nullptr};
    QPushButton* m_removeObjectBtn{nullptr};
    QPushButton* m_removeBgBtn{nullptr};
    QPushButton* m_runInpaintBtn{nullptr};

    // Floating Toolbars
    QVector<QPushButton*> m_toolButtons;
    QPushButton* m_brushBtn{nullptr};
    QPushButton* m_eraserBtn{nullptr};
    QPushButton* m_clearMaskBtn{nullptr};
    QPushButton* m_pencilBtn{nullptr};
    QPushButton* m_colorRectBtn{nullptr};
    QPushButton* m_transformBtn{nullptr};
    QPushButton* m_handBtn{nullptr};
    QPushButton* m_zoomBtn{nullptr};
    QPushButton* m_eyedropperBtn{nullptr};

    // Footer
    QPushButton* m_undoBtn{nullptr};
    QPushButton* m_redoBtn{nullptr};
    QPushButton* m_resetBtn{nullptr};
    QPushButton* m_fitBtn{nullptr};
    QPushButton* m_actualBtn{nullptr};
    QSlider* m_zoomSlider{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QPushButton* m_applyBtn{nullptr};
    QPushButton* m_cancelBtn{nullptr};
    QLabel* m_statusLabel{nullptr};

    QWidget* m_toolsPanel{nullptr};
    QWidget* m_navigationPanel{nullptr};
    QComboBox* m_toolSelect{nullptr};
};

} // namespace UI
