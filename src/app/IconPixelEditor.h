#pragma once
#include <QDialog>
#include <QImage>
#include <QMap>
#include <functional>
#include "core/icon/IconEncoder.h"

class QCheckBox;
class QFrame;
class QHBoxLayout;

class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QToolButton;

namespace UI {
class IconPixelCanvas;

// Small pixel editor for one icon size: hand, zoom, pencil, eyedropper and alpha
// eraser on the left; colour, palette, image loading and a final-size preview on
// the right. Dropping or loading an image converts it to this exact size.
class IconPixelEditor final : public QDialog {
public:
    IconPixelEditor(int size, const QImage& initial, QWidget* parent);
    ~IconPixelEditor() override;
    QImage result() const;
    // Shows the conversion panel (main colour, priority, threshold, smoothing) for re-reducing `source`
    // to this size. Only meaningful for sizes up to 48 px; otherwise the call does nothing.
    void setConversion(const QImage& source, const Core::Icon::ReduceOptions& options);
    // Output smoothing of this size: applied to the preview and, by the caller, to the saved icon.
    void setOutputSmoothing(bool on, int strength);
    bool outputSmoothingOn() const { return m_aaOn; }
    int outputSmoothingStrength() const { return m_aaStrength; }
    bool hasConversion() const { return !m_source.isNull(); }
    Core::Icon::ReduceOptions options() const { return m_options; }
protected:
    void showEvent(QShowEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
private:
    void loadFile(const QString& path);
    void refreshPreview();
    void setColor(const QColor& color);
    void reconvert();
    void syncConversionControls();
    int m_size;
    QImage m_source;
    Core::Icon::ReduceOptions m_options;
    QFrame* m_convPanel = nullptr;
    QLabel* m_sourceView = nullptr;
    QPushButton* m_mainSwatch = nullptr;
    QSlider* m_prioritySlider = nullptr;
    QSlider* m_thresholdSlider = nullptr;
    QSlider* m_smoothSlider = nullptr;
    QLabel* m_priorityValue = nullptr;
    QLabel* m_thresholdValue = nullptr;
    QLabel* m_smoothValue = nullptr;
    QHBoxLayout* m_rowLayout = nullptr;
    bool m_aaOn = false;
    int m_aaStrength = 40;
    QCheckBox* m_aaCheck = nullptr;
    QSlider* m_aaSlider = nullptr;
    QLabel* m_aaValue = nullptr;
    std::function<void(int)> m_toolOptions;   // shows the option widgets of a tool in the bar above the canvas
    IconPixelCanvas* m_canvas = nullptr;
    QLabel* m_preview = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_swatch = nullptr;
    QLineEdit* m_hex = nullptr;
    QSlider* m_alpha = nullptr;
    QColor m_color{255, 255, 255, 255};
    QMap<int, QToolButton*> m_toolButtons;
};
}
