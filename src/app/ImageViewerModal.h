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
#include "ImageViewerCanvas.h"
#include <QPoint>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QPointer>
#include <array>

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
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* object,QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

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
    void saveWindowGeometry();
    void updateMaximizeIcon();
    void loadCurrentSource();
    void toggleMini();
    void restoreFromMini();
    void sizeForImage();
    void layoutResizeGrips();
    std::array<QWidget*,8> m_resizeGrips{};
    Qt::Edges m_resizeEdges{};
    QPoint m_resizeStart;
    QRect m_resizeGeometry;

    QString m_imagePath;
    QImage m_sourceImage;
    bool m_firstShow{true};

    // Header & Window State
    QWidget* m_headerBar{nullptr};
    QPushButton* m_maxBtn{nullptr};
    bool m_isDraggingHeader{false};
    QPoint m_dragPosition;
    QPointer<QWidget> m_miniHost;
    QRect m_restoreGeometry;
    bool m_mini{false},m_miniMoved{false};
    QWidget* m_toolbar{nullptr};
    QWidget* m_bottomBar{nullptr};

    ImageViewerCanvas* m_canvas{nullptr};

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
