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
#include <QPoint>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>

namespace UI {

class ImageViewerModal : public QDialog {
    Q_OBJECT

public:
    explicit ImageViewerModal(const QString& imagePath, QWidget* parent = nullptr);
    explicit ImageViewerModal(const QStringList& imageSources, int initialIndex = 0, QWidget* parent = nullptr);
    ~ImageViewerModal() override = default;

    void setSources(const QStringList& sources, int initialIndex = 0);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onZoomChanged(int val);
    void onCopyImage();
    void onDownloadImage();
    void onResetZoom();
    void onFitToWindow();
    void onToggleMaximize();
    void onPreviousImage();
    void onNextImage();

private:
    void setupUi();
    void updateImageTransform();
    void updateMaximizeIcon();
    void loadCurrentSource();

    QString m_imagePath;
    QImage m_sourceImage;
    float m_zoomScale{1.0f};

    // Header & Window State
    QWidget* m_headerBar{nullptr};
    QPushButton* m_maxBtn{nullptr};
    bool m_isDraggingHeader{false};
    QPoint m_dragPosition;

    // Viewport & Pan State
    bool m_isPanning{false};
    QPoint m_panStartMousePos;
    QPoint m_panStartScrollPos;

    QLabel* m_imageLabel{nullptr};
    QScrollArea* m_scrollArea{nullptr};
    QSlider* m_zoomSlider{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QLabel* m_dimBadge{nullptr};
    QLabel* m_sizeBadge{nullptr};
    QLabel* m_infoLabel{nullptr};
    QLabel* m_titleLabel{nullptr};

    // Gallery Support
    QStringList m_imageSources;
    int m_currentIndex{0};
    QPushButton* m_prevBtn{nullptr};
    QPushButton* m_nextBtn{nullptr};
    QLabel* m_indexBadge{nullptr};
};

} // namespace UI
