#include "ImageViewerModal.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QScrollBar>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace UI {

ImageViewerModal::ImageViewerModal(const QString& imagePath, QWidget* parent)
    : ImageViewerModal(QStringList{imagePath}, 0, parent) {
}

ImageViewerModal::ImageViewerModal(const QStringList& imageSources, int initialIndex, QWidget* parent)
    : QDialog(parent), m_imageSources(imageSources),
      m_currentIndex(std::clamp(initialIndex, 0, std::max(0, static_cast<int>(imageSources.size()) - 1))) {
    if (!m_imageSources.isEmpty()) {
        m_imagePath = m_imageSources[m_currentIndex];
    }
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowMinMaxButtonsHint);
    setAttribute(Qt::WA_DeleteOnClose, true);
    setModal(false);
    resize(1260, 840);
    setMinimumSize(640, 480);

    setStyleSheet(
        "QDialog {"
        "  background-color: #0b0f19;"
        "  color: #e2e8f0;"
        "  border: 1px solid #28374d;"
        "  border-radius: 10px;"
        "  font-family: 'Segoe UI', sans-serif;"
        "}"
        "QPushButton {"
        "  background-color: #1e293b;"
        "  color: #f8fafc;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 5px 12px;"
        "  font-weight: 600;"
        "  font-size: 11px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #0284c7;"
        "  border-color: #38bdf8;"
        "  color: #ffffff;"
        "}"
        "QPushButton:pressed {"
        "  background-color: #0369a1;"
        "}"
        "QLabel { color: #94a3b8; font-size: 11px; }"
        "QSlider::groove:horizontal { height: 5px; background: #1e293b; border-radius: 2px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 2px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 12px; margin: -4px 0; border-radius: 6px; }"
    );

    if (!m_imagePath.isEmpty()) {
        m_sourceImage.load(m_imagePath);
    }
    setupUi();
}

void ImageViewerModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(1, 1, 1, 1);
    mainLayout->setSpacing(0);

    // 1. App-Styled Custom Header Bar (Unified Dark Slate #111827)
    m_headerBar = new QWidget(this);
    m_headerBar->setFixedHeight(40);
    m_headerBar->setStyleSheet(
        "background-color: #111827;"
        "border-top-left-radius: 9px;"
        "border-top-right-radius: 9px;"
        "border-bottom: 1px solid #1e293b;"
    );

    auto* headerLayout = new QHBoxLayout(m_headerBar);
    headerLayout->setContentsMargins(12, 0, 8, 0);
    headerLayout->setSpacing(10);

    // Icon & Title
    auto* iconLabel = new QLabel("🖼️", m_headerBar);
    iconLabel->setStyleSheet("font-size: 14px;");

    QString fileName = QFileInfo(m_imagePath).fileName();
    m_titleLabel = new QLabel(QString("LIGHTBOX VIEWER — %1").arg(fileName), m_headerBar);
    m_titleLabel->setStyleSheet("color: #f1f5f9; font-size: 11px; font-weight: 700; letter-spacing: 0.5px;");

    m_dimBadge = new QLabel(QString("%1 × %2 px").arg(m_sourceImage.width()).arg(m_sourceImage.height()), m_headerBar);
    m_dimBadge->setStyleSheet("background-color: #1e293b; color: #38bdf8; font-size: 10px; font-family: 'Consolas', monospace; font-weight: bold; padding: 2px 8px; border-radius: 4px; border: 1px solid #334155;");

    qint64 fileBytes = QFileInfo(m_imagePath).size();
    QString sizeStr = fileBytes > 1024 * 1024 ? QString("%1 MB").arg(fileBytes / (1024.0 * 1024.0), 0, 'f', 1) : QString("%1 KB").arg(fileBytes / 1024);
    m_sizeBadge = new QLabel(sizeStr, m_headerBar);
    m_sizeBadge->setStyleSheet("background-color: #1e293b; color: #94a3b8; font-size: 10px; font-family: 'Consolas', monospace; padding: 2px 8px; border-radius: 4px;");

    headerLayout->addWidget(iconLabel);
    headerLayout->addWidget(m_titleLabel);
    headerLayout->addWidget(m_dimBadge);
    headerLayout->addWidget(m_sizeBadge);

    // Gallery navigation controls
    m_prevBtn = new QPushButton("◀", m_headerBar);
    m_prevBtn->setToolTip("Previous Image (Left Arrow)");
    m_prevBtn->setFixedWidth(28);
    connect(m_prevBtn, &QPushButton::clicked, this, &ImageViewerModal::onPreviousImage);

    m_indexBadge = new QLabel(QString("%1 / %2").arg(m_currentIndex + 1).arg(std::max(1, static_cast<int>(m_imageSources.size()))), m_headerBar);
    m_indexBadge->setStyleSheet("background-color: #0f172a; color: #38bdf8; font-size: 10px; font-family: monospace; font-weight: bold; padding: 2px 6px; border-radius: 4px; border: 1px solid #1e293b;");

    m_nextBtn = new QPushButton("▶", m_headerBar);
    m_nextBtn->setToolTip("Next Image (Right Arrow)");
    m_nextBtn->setFixedWidth(28);
    connect(m_nextBtn, &QPushButton::clicked, this, &ImageViewerModal::onNextImage);

    bool hasMulti = m_imageSources.size() > 1;
    m_prevBtn->setVisible(hasMulti);
    m_indexBadge->setVisible(hasMulti);
    m_nextBtn->setVisible(hasMulti);

    headerLayout->addWidget(m_prevBtn);
    headerLayout->addWidget(m_indexBadge);
    headerLayout->addWidget(m_nextBtn);

    headerLayout->addSpacing(16);

    // Center Controls (Zoom slider, reset, fit, copy, save)
    auto* zoomTitle = new QLabel("Zoom:", m_headerBar);
    headerLayout->addWidget(zoomTitle);

    m_zoomSlider = new QSlider(Qt::Horizontal, m_headerBar);
    m_zoomSlider->setRange(10, 500);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(120);
    connect(m_zoomSlider, &QSlider::valueChanged, this, &ImageViewerModal::onZoomChanged);
    headerLayout->addWidget(m_zoomSlider);

    m_zoomLabel = new QLabel("100%", m_headerBar);
    m_zoomLabel->setFixedWidth(38);
    m_zoomLabel->setStyleSheet("color: #00d2ff; font-weight: bold; font-family: monospace;");
    headerLayout->addWidget(m_zoomLabel);

    auto* resetZoomBtn = new QPushButton("1:1", m_headerBar);
    resetZoomBtn->setToolTip("Reset Zoom to 100%");
    connect(resetZoomBtn, &QPushButton::clicked, this, &ImageViewerModal::onResetZoom);
    headerLayout->addWidget(resetZoomBtn);

    auto* fitBtn = new QPushButton("Fit", m_headerBar);
    fitBtn->setToolTip("Fit Image to Window");
    connect(fitBtn, &QPushButton::clicked, this, &ImageViewerModal::onFitToWindow);
    headerLayout->addWidget(fitBtn);

    auto* copyBtn = new QPushButton("📋 Copy", m_headerBar);
    copyBtn->setToolTip("Copy full-res image to clipboard");
    connect(copyBtn, &QPushButton::clicked, this, &ImageViewerModal::onCopyImage);
    headerLayout->addWidget(copyBtn);

    auto* saveBtn = new QPushButton("💾 Save As", m_headerBar);
    saveBtn->setToolTip("Export image to disk");
    connect(saveBtn, &QPushButton::clicked, this, &ImageViewerModal::onDownloadImage);
    headerLayout->addWidget(saveBtn);

    headerLayout->addStretch();

    // Right Window Controls (Minimize, Maximize, Close)
    auto* minBtn = new QPushButton("—", m_headerBar);
    minBtn->setFixedSize(28, 24);
    minBtn->setStyleSheet("QPushButton { background: transparent; color: #94a3b8; border: none; font-size: 11px; } QPushButton:hover { background: #1e293b; color: #ffffff; }");
    connect(minBtn, &QPushButton::clicked, this, &QWidget::showMinimized);
    headerLayout->addWidget(minBtn);

    m_maxBtn = new QPushButton("🗖", m_headerBar);
    m_maxBtn->setFixedSize(28, 24);
    m_maxBtn->setStyleSheet("QPushButton { background: transparent; color: #94a3b8; border: none; font-size: 11px; } QPushButton:hover { background: #1e293b; color: #ffffff; }");
    connect(m_maxBtn, &QPushButton::clicked, this, &ImageViewerModal::onToggleMaximize);
    headerLayout->addWidget(m_maxBtn);

    auto* closeBtn = new QPushButton("✕", m_headerBar);
    closeBtn->setFixedSize(28, 24);
    closeBtn->setStyleSheet("QPushButton { background: transparent; color: #94a3b8; border: none; font-size: 12px; } QPushButton:hover { background: #f43f5e; color: #ffffff; }");
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);
    headerLayout->addWidget(closeBtn);

    mainLayout->addWidget(m_headerBar);

    // 2. Center Image Viewport (Dark Ambient Canvas)
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setStyleSheet(
        "QScrollArea { background-color: #030712; border: none; }"
        "QScrollBar:vertical, QScrollBar:horizontal { background: #0b0f19; width: 10px; height: 10px; margin: 0; }"
        "QScrollBar::handle:vertical, QScrollBar::handle:horizontal { background: #1e293b; border-radius: 5px; min-height: 20px; }"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:horizontal:hover { background: #334155; }"
        "QScrollBar::add-line, QScrollBar::sub-line { height: 0px; width: 0px; }"
    );
    m_scrollArea->setAlignment(Qt::AlignCenter);

    m_imageLabel = new QLabel(m_scrollArea);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setStyleSheet("background: transparent;");
    updateImageTransform();
    m_scrollArea->setWidget(m_imageLabel);
    mainLayout->addWidget(m_scrollArea, 1);

    // 3. Bottom Status Bar (Info & Shortcut Tips)
    auto* bottomBar = new QWidget(this);
    bottomBar->setFixedHeight(28);
    bottomBar->setStyleSheet("background-color: #0d1320; border-top: 1px solid #1e293b; border-bottom-left-radius: 9px; border-bottom-right-radius: 9px;");
    auto* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(12, 0, 12, 0);

    m_infoLabel = new QLabel(QString("Path: %1").arg(m_imagePath), bottomBar);
    m_infoLabel->setStyleSheet("color: #64748b; font-size: 10.5px; font-family: 'Consolas', monospace;");
    bottomLayout->addWidget(m_infoLabel, 1);

    auto* hintsLabel = new QLabel("Mouse Wheel: Zoom | Left-Drag: Pan | Esc: Close", bottomBar);
    hintsLabel->setStyleSheet("color: #475569; font-size: 10px;");
    bottomLayout->addWidget(hintsLabel);

    mainLayout->addWidget(bottomBar);
}

void ImageViewerModal::onZoomChanged(int val) {
    m_zoomScale = val / 100.0f;
    m_zoomLabel->setText(QString("%1%").arg(val));
    updateImageTransform();
}

void ImageViewerModal::onResetZoom() {
    m_zoomSlider->setValue(100);
}

void ImageViewerModal::onFitToWindow() {
    if (m_sourceImage.isNull() || !m_scrollArea) return;
    int availW = m_scrollArea->viewport()->width() - 32;
    int availH = m_scrollArea->viewport()->height() - 32;
    if (availW <= 0 || availH <= 0) return;

    float scaleW = static_cast<float>(availW) / m_sourceImage.width();
    float scaleH = static_cast<float>(availH) / m_sourceImage.height();
    float fitScale = std::min(scaleW, scaleH);
    int pct = static_cast<int>(std::round(fitScale * 100.0f));
    pct = std::clamp(pct, 10, 500);
    m_zoomSlider->setValue(pct);
}

void ImageViewerModal::onToggleMaximize() {
    if (isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }
    updateMaximizeIcon();
}

void ImageViewerModal::updateMaximizeIcon() {
    if (m_maxBtn) {
        m_maxBtn->setText(isMaximized() ? "🗗" : "🗖");
    }
}

void ImageViewerModal::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange) {
        updateMaximizeIcon();
    }
    QDialog::changeEvent(event);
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

void ImageViewerModal::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        // Dragging on header bar moves the frameless window
        if (m_headerBar && m_headerBar->geometry().contains(event->pos())) {
            m_isDraggingHeader = true;
            m_dragPosition = event->globalPosition().toPoint() - frameGeometry().topLeft();
            event->accept();
            return;
        }

        // Dragging in viewport pans the image
        if (m_scrollArea && m_scrollArea->geometry().contains(event->pos())) {
            m_isPanning = true;
            m_panStartMousePos = event->pos();
            m_panStartScrollPos = QPoint(m_scrollArea->horizontalScrollBar()->value(), m_scrollArea->verticalScrollBar()->value());
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
    }
    QDialog::mousePressEvent(event);
}

void ImageViewerModal::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDraggingHeader && (event->buttons() & Qt::LeftButton)) {
        if (!isMaximized()) {
            move(event->globalPosition().toPoint() - m_dragPosition);
        }
        event->accept();
        return;
    }

    if (m_isPanning && (event->buttons() & Qt::LeftButton)) {
        QPoint delta = event->pos() - m_panStartMousePos;
        m_scrollArea->horizontalScrollBar()->setValue(m_panStartScrollPos.x() - delta.x());
        m_scrollArea->verticalScrollBar()->setValue(m_panStartScrollPos.y() - delta.y());
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void ImageViewerModal::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isDraggingHeader) {
        m_isDraggingHeader = false;
    }
    if (m_isPanning) {
        m_isPanning = false;
        setCursor(Qt::ArrowCursor);
    }
    QDialog::mouseReleaseEvent(event);
}

void ImageViewerModal::wheelEvent(QWheelEvent* event) {
    if (m_scrollArea && m_scrollArea->geometry().contains(event->position().toPoint())) {
        int delta = event->angleDelta().y();
        int step = (delta > 0) ? 15 : -15;
        int currentVal = m_zoomSlider->value();
        m_zoomSlider->setValue(std::clamp(currentVal + step, 10, 500));
        event->accept();
        return;
    }
    QDialog::wheelEvent(event);
}

void ImageViewerModal::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    } else if (event->key() == Qt::Key_0 && (event->modifiers() & Qt::ControlModifier)) {
        onResetZoom();
        return;
    } else if (event->key() == Qt::Key_F) {
        onFitToWindow();
        return;
    } else if (event->key() == Qt::Key_Left) {
        onPreviousImage();
        return;
    } else if (event->key() == Qt::Key_Right) {
        onNextImage();
        return;
    }
    QDialog::keyPressEvent(event);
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
        if(m_sourceImage.save(outPath))QMessageBox::information(this, "Saved", "Image saved successfully!");
        else QMessageBox::warning(this,"Save failed","Cannot write the selected image format or destination.");
    }
}

void ImageViewerModal::onPreviousImage() {
    if (m_imageSources.size() > 1) {
        m_currentIndex = (m_currentIndex - 1 + static_cast<int>(m_imageSources.size())) % static_cast<int>(m_imageSources.size());
        loadCurrentSource();
    }
}

void ImageViewerModal::onNextImage() {
    if (m_imageSources.size() > 1) {
        m_currentIndex = (m_currentIndex + 1) % static_cast<int>(m_imageSources.size());
        loadCurrentSource();
    }
}

void ImageViewerModal::loadCurrentSource() {
    if(m_currentIndex<0 || m_currentIndex>=m_imageSources.size()) {
        m_imagePath.clear();m_sourceImage=QImage();
        if(m_imageLabel){m_imageLabel->clear();m_imageLabel->setText("No image selected");}
        if(m_infoLabel)m_infoLabel->clear();
        if(m_dimBadge)m_dimBadge->setText("0 × 0 px");
        if(m_sizeBadge)m_sizeBadge->setText("0 KB");
        if(m_titleLabel)m_titleLabel->setText("LIGHTBOX VIEWER");
        return;
    }
    if (m_currentIndex >= 0 && m_currentIndex < m_imageSources.size()) {
        m_imagePath = m_imageSources[m_currentIndex];
        m_sourceImage.load(m_imagePath);
        if(m_infoLabel)m_infoLabel->setText("Path: "+m_imagePath);
        if(m_sourceImage.isNull() && m_imageLabel){m_imageLabel->clear();m_imageLabel->setText("Image unavailable: "+QFileInfo(m_imagePath).fileName());}
        if (m_titleLabel) {
            QString fileName = QFileInfo(m_imagePath).fileName();
            m_titleLabel->setText(QString("LIGHTBOX VIEWER — %1").arg(fileName));
        }
        if (m_dimBadge) {
            m_dimBadge->setText(QString("%1 × %2 px").arg(m_sourceImage.width()).arg(m_sourceImage.height()));
        }
        if (m_sizeBadge) {
            qint64 fileBytes = QFileInfo(m_imagePath).size();
            QString sizeStr = fileBytes > 1024 * 1024 ? QString("%1 MB").arg(fileBytes / (1024.0 * 1024.0), 0, 'f', 1) : QString("%1 KB").arg(fileBytes / 1024);
            m_sizeBadge->setText(sizeStr);
        }
        if (m_indexBadge) {
            m_indexBadge->setText(QString("%1 / %2").arg(m_currentIndex + 1).arg(m_imageSources.size()));
        }
        updateImageTransform();
    }
}

void ImageViewerModal::setSources(const QStringList& sources, int initialIndex) {
    m_imageSources = sources;
    m_currentIndex = std::clamp(initialIndex, 0, std::max(0, static_cast<int>(sources.size()) - 1));
    bool hasMulti = m_imageSources.size() > 1;
    if (m_prevBtn) m_prevBtn->setVisible(hasMulti);
    if (m_nextBtn) m_nextBtn->setVisible(hasMulti);
    if (m_indexBadge) m_indexBadge->setVisible(hasMulti);
    loadCurrentSource();
}

} // namespace UI
