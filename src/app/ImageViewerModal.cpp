#include "ImageViewerModal.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>

namespace UI {

ImageViewerModal::ImageViewerModal(const QString& imagePath, QWidget* parent)
    : QDialog(parent), m_imagePath(imagePath) {
    setWindowTitle(QString("High-Resolution Lightbox Image Viewer — %1").arg(QFileInfo(imagePath).fileName()));
    resize(1200, 800);
    setStyleSheet(
        "QDialog { background-color: rgba(3, 7, 18, 0.98); color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 14px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QLabel { color: #94a3b8; font-size: 12px; }"
        "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 14px; margin: -4px 0; border-radius: 7px; }"
    );

    m_sourceImage.load(m_imagePath);
    setupUi();
}

void ImageViewerModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(10);

    // Top Controls Bar (Zoom, Fit, Copy, Download, Close)
    auto* topBar = new QWidget(this);
    auto* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(12);

    topLayout->addWidget(new QLabel("Zoom:", topBar));
    m_zoomSlider = new QSlider(Qt::Horizontal, topBar);
    m_zoomSlider->setRange(10, 400);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(160);
    connect(m_zoomSlider, &QSlider::valueChanged, this, &ImageViewerModal::onZoomChanged);
    topLayout->addWidget(m_zoomSlider);

    m_zoomLabel = new QLabel("100%", topBar);
    m_zoomLabel->setFixedWidth(45);
    topLayout->addWidget(m_zoomLabel);

    auto* resetZoomBtn = new QPushButton("1:1 Reset", topBar);
    connect(resetZoomBtn, &QPushButton::clicked, this, &ImageViewerModal::onResetZoom);
    topLayout->addWidget(resetZoomBtn);

    topLayout->addStretch();

    auto* copyBtn = new QPushButton("📋 Copy Image", topBar);
    connect(copyBtn, &QPushButton::clicked, this, &ImageViewerModal::onCopyImage);
    topLayout->addWidget(copyBtn);

    auto* saveBtn = new QPushButton("💾 Save As...", topBar);
    connect(saveBtn, &QPushButton::clicked, this, &ImageViewerModal::onDownloadImage);
    topLayout->addWidget(saveBtn);

    auto* closeBtn = new QPushButton("✕ Close", topBar);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    topLayout->addWidget(closeBtn);

    mainLayout->addWidget(topBar);

    // Center Image Viewport
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setStyleSheet("QScrollArea { background-color: #020617; border: 1px solid #1e293b; border-radius: 8px; }");
    m_scrollArea->setAlignment(Qt::AlignCenter);

    m_imageLabel = new QLabel(m_scrollArea);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    updateImageTransform();
    m_scrollArea->setWidget(m_imageLabel);
    mainLayout->addWidget(m_scrollArea, 1);

    // Bottom Info Label
    m_infoLabel = new QLabel(QString("File: %1 | Resolution: %2 × %3 px | Color: ARGB32")
                                .arg(m_imagePath)
                                .arg(m_sourceImage.width())
                                .arg(m_sourceImage.height()), this);
    m_infoLabel->setStyleSheet("color: #64748b; font-size: 11px; font-family: 'Consolas', monospace;");
    mainLayout->addWidget(m_infoLabel);
}

void ImageViewerModal::onZoomChanged(int val) {
    m_zoomScale = val / 100.0f;
    m_zoomLabel->setText(QString("%1%").arg(val));
    updateImageTransform();
}

void ImageViewerModal::onResetZoom() {
    m_zoomSlider->setValue(100);
}

void ImageViewerModal::updateImageTransform() {
    if (m_sourceImage.isNull() || !m_imageLabel) return;
    int targetW = static_cast<int>(m_sourceImage.width() * m_zoomScale);
    int targetH = static_cast<int>(m_sourceImage.height() * m_zoomScale);
    if (targetW <= 0 || targetH <= 0) return;

    QImage scaled = m_sourceImage.scaled(targetW, targetH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_imageLabel->setPixmap(QPixmap::fromImage(scaled));
    m_imageLabel->resize(scaled.size());
}

void ImageViewerModal::onCopyImage() {
    if (!m_sourceImage.isNull()) {
        QGuiApplication::clipboard()->setImage(m_sourceImage);
        QMessageBox::information(this, "Copied", "Image copied to clipboard!");
    }
}

void ImageViewerModal::onDownloadImage() {
    if (m_sourceImage.isNull()) return;
    QString outPath = QFileDialog::getSaveFileName(this, "Save Image", m_imagePath, "PNG (*.png);;JPEG (*.jpg);;WebP (*.webp)");
    if (!outPath.isEmpty()) {
        m_sourceImage.save(outPath);
        QMessageBox::information(this, "Saved", "Image saved successfully!");
    }
}

} // namespace UI
