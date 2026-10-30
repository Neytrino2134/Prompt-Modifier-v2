#pragma once
#include <QDialog>
#include <QImage>

class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;

namespace UI {
class IconPixelCanvas;

// Small pixel editor for one icon size: hand, zoom, pencil, eyedropper and alpha
// eraser on the left; colour, palette, image loading and a final-size preview on
// the right. Dropping or loading an image converts it to this exact size.
class IconPixelEditor final : public QDialog {
public:
    IconPixelEditor(int size, const QImage& initial, QWidget* parent);
    QImage result() const;
protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
private:
    void loadFile(const QString& path);
    void refreshPreview();
    void setColor(const QColor& color);
    int m_size;
    IconPixelCanvas* m_canvas = nullptr;
    QLabel* m_previewDark = nullptr;
    QLabel* m_previewLight = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_swatch = nullptr;
    QLineEdit* m_hex = nullptr;
    QSlider* m_alpha = nullptr;
    QColor m_color{255, 255, 255, 255};
};
}
