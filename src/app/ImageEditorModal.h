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
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QMouseEvent>
#include <QPainter>
#include <memory>
#include <functional>
#include <QVector>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QTransform>
#include <algorithm>

namespace UI {

class MaskPaintCanvas : public QWidget {
    Q_OBJECT

public:
    enum class Tool { Brush, Rectangle, Hand, Zoom };
    explicit MaskPaintCanvas(QWidget* parent = nullptr);
    ~MaskPaintCanvas() override = default;

    void setImage(const QImage& img);
    QImage getMask() const;
    QImage getCompositeImage() const;
    void clearMask();
    void setMask(const QImage& mask);
    void undoMask();
    void redoMask();
    void setBrushSize(int sz);
    void setEraser(bool isEraser) { m_isEraser = isEraser; }
    void setBrushOpacity(float op) { m_brushOpacity = std::clamp(op, 0.0f, 1.0f); }
    void setTool(Tool tool);
    Tool tool() const { return m_tool; }
    double zoom() const { return m_zoom; }
    QPointF imagePosition(const QPointF& viewportPoint) const;
    QPointF viewportPosition(const QPointF& imagePoint) const;
    void zoomAt(double value, const QPointF& anchor);
    void fitView();
    void actualSize();
    void commitStroke() { finishGesture(); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

signals:
    void viewChanged(double zoom);
    void historyChanged(bool undo, bool redo);
    void brushSizeChanged(int size);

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
    void paintBrushStroke(const QPointF& pos);
    void paintBrushLine(const QPointF& from, const QPointF& to);
    void finishGesture(bool cancel = false);
    void notifyHistory();
    void updateCursor();
    void rememberMask();
    void trimHistory();
    QVector<QImage> m_undo, m_redo;

    QImage m_sourceImage;
    QImage m_maskImage;
    QImage m_gestureBefore;
    int m_brushSize{35};
    bool m_isEraser{false};
    float m_brushOpacity{0.8f};
    bool m_isDrawing{false};
    QPointF m_lastPos, m_startPos, m_hoverPos, m_panStart, m_panOrigin;
    QPointF m_viewOffset;
    double m_zoom{1.0};
    Tool m_tool{Tool::Brush};
    bool m_isPanning{false}, m_spaceHeld{false}, m_hovering{false};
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

private:
    void setupUi();

    QString m_sourcePath;
    QString m_outputPath, m_maskPath, m_taskId;
    QString m_model{"gemini-2.5-flash-image"}, m_ratio{"1:1"}, m_resolution{"1K"};
    QImage m_sourceImage;
    bool m_applied{false};

    MaskPaintCanvas* m_paintCanvas{nullptr};
    QSlider* m_brushSizeSlider{nullptr};
    QLabel* m_brushSizeLabel{nullptr};
    QSlider* m_opacitySlider{nullptr};
    QLabel* m_opacityLabel{nullptr};
    QPushButton* m_brushBtn{nullptr};
    QPushButton* m_eraserBtn{nullptr};
    QPushButton* m_clearMaskBtn{nullptr};
    QLineEdit* m_promptEdit{nullptr};
    QPushButton* m_runInpaintBtn{nullptr};
    QPushButton* m_applyBtn{nullptr};
    QPushButton* m_cancelBtn{nullptr};
    QLabel* m_statusLabel{nullptr};
    QWidget* m_toolsPanel{nullptr};
    QWidget* m_navigationPanel{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QComboBox* m_toolSelect{nullptr};
};

} // namespace UI
