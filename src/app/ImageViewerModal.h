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
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>

namespace UI {

class ImageViewerModal : public QDialog {
    Q_OBJECT

public:
    explicit ImageViewerModal(const QString& imagePath, QWidget* parent = nullptr);
    ~ImageViewerModal() override = default;

private slots:
    void onZoomChanged(int val);
    void onCopyImage();
    void onDownloadImage();
    void onResetZoom();

private:
    void setupUi();
    void updateImageTransform();

    QString m_imagePath;
    QImage m_sourceImage;
    float m_zoomScale{1.0f};

    QLabel* m_imageLabel{nullptr};
    QScrollArea* m_scrollArea{nullptr};
    QSlider* m_zoomSlider{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QLabel* m_infoLabel{nullptr};
};

} // namespace UI
