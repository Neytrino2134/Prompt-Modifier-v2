#include "ImageEditorModal.h"
#include "../services/GeminiClient.h"
#include <QPainterPath>
#include <QColor>
#include <QMessageBox>
#include <QBuffer>
#include <QDir>
#include <QPointer>
#include <QUuid>
#include <QStandardPaths>

namespace UI {

// ---------------- MaskPaintCanvas Implementation ----------------

MaskPaintCanvas::MaskPaintCanvas(QWidget* parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
}

void MaskPaintCanvas::setImage(const QImage& img) {
    m_sourceImage = img;
    m_undo.clear();m_redo.clear();m_maskImage={};
    if (!m_sourceImage.isNull()) {
        m_maskImage = QImage(m_sourceImage.size(), QImage::Format_ARGB32_Premultiplied);
        m_maskImage.fill(Qt::transparent);
        setFixedSize(m_sourceImage.size());
    }
    update();
}

void MaskPaintCanvas::clearMask() {
    if (!m_maskImage.isNull()) {
        rememberMask();
        m_maskImage.fill(Qt::transparent);
        update();
    }
}

void MaskPaintCanvas::trimHistory() {
    const qint64 size=m_maskImage.sizeInBytes();
    const int count=size>0?std::clamp(int((128LL*1024*1024)/size),1,12):12;
    while(m_undo.size()+m_redo.size()>count) {if(m_undo.size()>1)m_undo.removeFirst();else if(!m_redo.isEmpty())m_redo.removeFirst();else break;}
}
void MaskPaintCanvas::rememberMask() {m_redo.clear();m_undo.push_back(m_maskImage);trimHistory();}
void MaskPaintCanvas::undoMask() {if(m_undo.isEmpty())return;m_redo.push_back(m_maskImage);m_maskImage=m_undo.takeLast();update();}
void MaskPaintCanvas::redoMask() {if(m_redo.isEmpty())return;m_undo.push_back(m_maskImage);m_maskImage=m_redo.takeLast();update();}
void MaskPaintCanvas::setMask(const QImage& mask) {
    if(mask.isNull() || mask.size()!=m_sourceImage.size())return;
    m_maskImage=QImage(mask.size(),QImage::Format_ARGB32_Premultiplied);
    for(int y=0;y<mask.height();++y)for(int x=0;x<mask.width();++x)m_maskImage.setPixelColor(x,y,QColor(0,210,255,qGray(mask.pixel(x,y))));
    m_undo.clear();m_redo.clear();update();
}
void ImageEditorModal::setInitialMask(const QString& path) {if(m_paintCanvas)m_paintCanvas->setMask(QImage(path));}
void ImageEditorModal::setInitialPrompt(const QString& prompt) {if(m_promptEdit)m_promptEdit->setText(prompt);}
QImage MaskPaintCanvas::getMask() const {
    if(m_maskImage.isNull()) return {};
    QImage mask(m_maskImage.size(),QImage::Format_RGB32);
    for(int y=0;y<mask.height();++y) {
        auto* row=reinterpret_cast<QRgb*>(mask.scanLine(y));
        for(int x=0;x<mask.width();++x) { const int a=qAlpha(m_maskImage.pixel(x,y)); row[x]=qRgb(a,a,a); }
    }
    return mask;
}

void ImageEditorModal::setGenerationSettings(const QString& model,const QString& ratio,const QString& resolution) {
    m_model=model; m_ratio=ratio; m_resolution=resolution;
}

ImageEditorModal::~ImageEditorModal() {
    if(!m_taskId.isEmpty()) Services::GenerationQueue::instance().cancel(m_taskId);
}

QImage MaskPaintCanvas::getCompositeImage() const {
    if (m_sourceImage.isNull()) return QImage();
    QImage composite = m_sourceImage.copy();
    QPainter p(&composite);
    p.drawImage(0, 0, m_maskImage);
    return composite;
}

void MaskPaintCanvas::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    if (!m_sourceImage.isNull()) {
        p.drawImage(0, 0, m_sourceImage);
    }

    if (!m_maskImage.isNull()) {
        p.drawImage(0, 0, m_maskImage);
    }
}

void MaskPaintCanvas::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && !m_maskImage.isNull()) {
        rememberMask();
        m_isDrawing = true;
        m_lastPos = event->pos();
        paintBrushStroke(event->pos());
    }
}

void MaskPaintCanvas::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDrawing && (event->buttons() & Qt::LeftButton)) {
        QPainter p(&m_maskImage);
        p.setRenderHint(QPainter::Antialiasing, true);
        
        QColor brushColor(0, 210, 255, static_cast<int>(m_brushOpacity * 255));
        if (m_isEraser) {
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(QPen(Qt::black, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        } else {
            p.setCompositionMode(QPainter::CompositionMode_SourceOver);
            p.setPen(QPen(brushColor, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        }

        p.drawLine(m_lastPos, event->pos());
        m_lastPos = event->pos();
        update();
    }
}

void MaskPaintCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_isDrawing = false;
    }
}

void MaskPaintCanvas::paintBrushStroke(const QPoint& pos) {
    if (m_maskImage.isNull()) return;
    QPainter p(&m_maskImage);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor brushColor(0, 210, 255, static_cast<int>(m_brushOpacity * 255));
    if (m_isEraser) {
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.setBrush(Qt::transparent);
        p.setPen(Qt::NoPen);
        p.drawEllipse(pos, m_brushSize / 2, m_brushSize / 2);
    } else {
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setBrush(brushColor);
        p.setPen(Qt::NoPen);
        p.drawEllipse(pos, m_brushSize / 2, m_brushSize / 2);
    }
    update();
}


// ---------------- ImageEditorModal Implementation ----------------

ImageEditorModal::ImageEditorModal(const QString& sourceImagePath, QWidget* parent)
    : QDialog(parent), m_sourcePath(sourceImagePath) {
    setWindowTitle("Inpainting Mask & AI Image Editor — Precision Canvas");
    resize(1100, 750);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 14px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton#primaryBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #06b6d4); color: #ffffff; border: none; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background-color: #0ea5e9; }"
        "QLineEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 8px 12px; font-size: 13px; }"
        "QLineEdit:focus { border-color: #00d2ff; }"
        "QLabel { color: #94a3b8; font-size: 12px; }"
        "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 14px; margin: -4px 0; border-radius: 7px; }"
    );

    m_sourceImage.load(m_sourcePath);
    setupUi();
}

void ImageEditorModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Top Controls Bar (Brush size, Opacity, Eraser, Clear)
    auto* topControls = new QWidget(this);
    auto* topLayout = new QHBoxLayout(topControls);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(14);

    // Brush Tool Button
    m_brushBtn = new QPushButton("🖌️ Brush", topControls);
    m_brushBtn->setStyleSheet("background: #0284c7; color: white; border-color: #38bdf8;");
    connect(m_brushBtn, &QPushButton::clicked, this, [this]() {
        onToggleEraser(false);
    });
    topLayout->addWidget(m_brushBtn);

    // Eraser Tool Button
    m_eraserBtn = new QPushButton("🧹 Eraser", topControls);
    connect(m_eraserBtn, &QPushButton::clicked, this, [this]() {
        onToggleEraser(true);
    });
    topLayout->addWidget(m_eraserBtn);

    auto* undo=new QPushButton("Undo",topControls);auto* redo=new QPushButton("Redo",topControls);
    undo->setShortcut(QKeySequence::Undo);redo->setShortcut(QKeySequence::Redo);
    connect(undo,&QPushButton::clicked,this,[this]{m_paintCanvas->undoMask();});connect(redo,&QPushButton::clicked,this,[this]{m_paintCanvas->redoMask();});
    topLayout->addWidget(undo);topLayout->addWidget(redo);
    // Brush Size Slider
    topLayout->addWidget(new QLabel("Size:", topControls));
    m_brushSizeSlider = new QSlider(Qt::Horizontal, topControls);
    m_brushSizeSlider->setRange(5, 150);
    m_brushSizeSlider->setValue(35);
    m_brushSizeSlider->setFixedWidth(140);
    connect(m_brushSizeSlider, &QSlider::valueChanged, this, &ImageEditorModal::onBrushSizeChanged);
    topLayout->addWidget(m_brushSizeSlider);

    m_brushSizeLabel = new QLabel("35px", topControls);
    m_brushSizeLabel->setFixedWidth(40);
    topLayout->addWidget(m_brushSizeLabel);

    // Opacity Slider
    topLayout->addWidget(new QLabel("Opacity:", topControls));
    m_opacitySlider = new QSlider(Qt::Horizontal, topControls);
    m_opacitySlider->setRange(10, 100);
    m_opacitySlider->setValue(80);
    m_opacitySlider->setFixedWidth(120);
    connect(m_opacitySlider, &QSlider::valueChanged, this, &ImageEditorModal::onOpacityChanged);
    topLayout->addWidget(m_opacitySlider);

    m_opacityLabel = new QLabel("80%", topControls);
    m_opacityLabel->setFixedWidth(36);
    topLayout->addWidget(m_opacityLabel);

    // Clear Mask
    m_clearMaskBtn = new QPushButton("Clear Mask", topControls);
    connect(m_clearMaskBtn, &QPushButton::clicked, this, &ImageEditorModal::onClearMask);
    topLayout->addWidget(m_clearMaskBtn);

    topLayout->addStretch();
    mainLayout->addWidget(topControls);

    // Center Paint Canvas in ScrollArea
    auto* scrollArea = new QScrollArea(this);
    scrollArea->setStyleSheet("QScrollArea { background-color: #030712; border: 1px solid #1e293b; border-radius: 8px; }");
    scrollArea->setAlignment(Qt::AlignCenter);

    m_paintCanvas = new MaskPaintCanvas(scrollArea);
    if (!m_sourceImage.isNull()) {
        m_paintCanvas->setImage(m_sourceImage);
    }
    scrollArea->setWidget(m_paintCanvas);
    mainLayout->addWidget(scrollArea, 1);

    // Bottom Action Bar (Prompt, Inpaint Button, Save/Close)
    auto* bottomControls = new QWidget(this);
    auto* bottomLayout = new QHBoxLayout(bottomControls);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(10);

    bottomLayout->addWidget(new QLabel("Inpaint Prompt:", bottomControls));
    m_promptEdit = new QLineEdit(bottomControls);
    m_promptEdit->setPlaceholderText("Describe changes for the masked area (e.g., 'cybernetic glowing mechanical arm')...");
    bottomLayout->addWidget(m_promptEdit, 1);

    m_runInpaintBtn = new QPushButton("⚡ RUN INPAINT (Gemini Image)", bottomControls);
    m_runInpaintBtn->setObjectName("primaryBtn");
    connect(m_runInpaintBtn, &QPushButton::clicked, this, &ImageEditorModal::onRunInpaint);
    bottomLayout->addWidget(m_runInpaintBtn);

    m_applyBtn = new QPushButton("Apply Mask", bottomControls);
    connect(m_applyBtn, &QPushButton::clicked, this, &ImageEditorModal::onApplyAndClose);
    bottomLayout->addWidget(m_applyBtn);

    m_cancelBtn = new QPushButton("Cancel", bottomControls);
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomLayout->addWidget(m_cancelBtn);

    mainLayout->addWidget(bottomControls);

    m_statusLabel = new QLabel("Ready. Paint over areas you want AI to replace or modify.", this);
    m_statusLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    mainLayout->addWidget(m_statusLabel);
}

void ImageEditorModal::onBrushSizeChanged(int val) {
    m_brushSizeLabel->setText(QString("%1px").arg(val));
    if (m_paintCanvas) m_paintCanvas->setBrushSize(val);
}

void ImageEditorModal::onOpacityChanged(int val) {
    m_opacityLabel->setText(QString("%1%").arg(val));
    if (m_paintCanvas) m_paintCanvas->setBrushOpacity(val / 100.0f);
}

void ImageEditorModal::onToggleEraser(bool isEraser) {
    if (m_paintCanvas) m_paintCanvas->setEraser(isEraser);
    if (isEraser) {
        m_eraserBtn->setStyleSheet("background: #ef4444; color: white; border-color: #f87171;");
        m_brushBtn->setStyleSheet("");
    } else {
        m_brushBtn->setStyleSheet("background: #0284c7; color: white; border-color: #38bdf8;");
        m_eraserBtn->setStyleSheet("");
    }
}

void ImageEditorModal::onClearMask() {
    if (m_paintCanvas) m_paintCanvas->clearMask();
}

void ImageEditorModal::onRunInpaint() {
    QString p = m_promptEdit->text().trimmed();
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter an inpainting prompt.");
        return;
    }

    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending base image + painted mask to Gemini Image Inpainting engine...");
    m_runInpaintBtn->setEnabled(false);

    const QString dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/masks";
    QDir().mkpath(dir);
    m_maskPath=dir+"/mask_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
    if(!m_paintCanvas->getMask().save(m_maskPath,"PNG")) {
        m_statusLabel->setText("Cannot save selection mask."); m_runInpaintBtn->setEnabled(true); return;
    }
    Services::ImageRequest request;
    request.images<<m_sourcePath; request.maskPath=m_maskPath; request.prompt=p;
    request.model=m_model; request.aspectRatio=m_ratio; request.resolution=m_resolution; request.nodeTitle="Mask Editor";
    QPointer<ImageEditorModal> guard(this);
    m_taskId=Services::GeminiClient::instance().submitImage(request,
        [guard](bool success,const QString& path,const QString& error) {
            if(!guard) return;
            guard->m_taskId.clear(); guard->m_runInpaintBtn->setEnabled(true);
            guard->m_statusLabel->setText(success?"Image edited: "+path:"Editing failed: "+error);
            if(success) {
                guard->m_outputPath=path; guard->m_sourcePath=path; guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage); guard->m_maskPath.clear(); guard->m_applied=true;
            }
        });
}
void ImageEditorModal::onApplyAndClose() {
    if(!m_taskId.isEmpty()) {m_statusLabel->setText("Wait for generation or cancel before applying.");return;}
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/masks";
        QDir().mkpath(dir);m_maskPath=dir+"/mask_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
        if(!getGeneratedMask().save(m_maskPath,"PNG")) {m_statusLabel->setText("Cannot save mask.");return;}
    }
    m_applied = true;
    accept();
}

QString ImageEditorModal::getPrompt() const {
    return m_promptEdit ? m_promptEdit->text().trimmed() : "";
}

QImage ImageEditorModal::getGeneratedMask() const {
    return m_paintCanvas ? m_paintCanvas->getMask() : QImage();
}

} // namespace UI
