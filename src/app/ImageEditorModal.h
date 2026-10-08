#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "ColorPickerWidget.h"
#include "MaskPaintCanvas.h"
#include <QDialog>
#include <QPointer>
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

namespace QuickCanvas { class MainWindow; class CaptureOverlayWidget; }
class QTabWidget;

namespace UI {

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
    void openImage(const QImage& image, const QString& title = "Screenshot");
    void startScreenCapture();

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
    void setupRasterEditor();
    void startCapture(bool fullScreen);
    void sendRasterToAi();
    void sendAiToRaster();
    void applyRasterAndClose();
    QWidget* m_aiPage{nullptr};
    QTabWidget* m_editorTabs{nullptr};
    QuickCanvas::MainWindow* m_rasterEditor{nullptr};
    std::unique_ptr<QuickCanvas::CaptureOverlayWidget> m_screenCapture;
    QVector<QPointer<QWidget>> m_captureWindows;
    bool m_captureInProgress{false};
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
