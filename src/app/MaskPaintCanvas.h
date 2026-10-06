#pragma once
#include <QWidget>
#include <QImage>
#include <QVector>
#include <QRectF>
#include <QColor>
#include <algorithm>

namespace UI {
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

} // namespace UI
