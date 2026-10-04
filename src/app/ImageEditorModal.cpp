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
#include <QTimer>
#include <cmath>

namespace UI {

// Mask data stays in source pixels; zoom and pan only change the viewport.
MaskPaintCanvas::MaskPaintCanvas(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    updateCursor();
}
void MaskPaintCanvas::setImage(const QImage& img) {
    finishGesture(true);
    m_sourceImage=img;m_undo.clear();m_redo.clear();m_maskImage={};
    m_zoom=1.0;m_viewOffset={};m_hovering=false;
    if(!img.isNull()) {
        m_maskImage=QImage(img.size(),QImage::Format_ARGB32_Premultiplied);
        m_maskImage.fill(Qt::transparent);
    }
    notifyHistory();emit viewChanged(m_zoom);update();
}
void MaskPaintCanvas::setTool(Tool tool) {finishGesture();m_tool=tool;updateCursor();update();}
void MaskPaintCanvas::setBrushSize(int size) {m_brushSize=std::clamp(size,1,500);emit brushSizeChanged(m_brushSize);update();}
void MaskPaintCanvas::updateCursor() {
    setCursor(m_isPanning?Qt::ClosedHandCursor:(m_tool==Tool::Hand || m_spaceHeld)?Qt::OpenHandCursor:m_tool==Tool::Zoom?Qt::SizeAllCursor:Qt::CrossCursor);
}
QPointF MaskPaintCanvas::imagePosition(const QPointF& point) const {return (point-m_viewOffset)/m_zoom;}
QPointF MaskPaintCanvas::viewportPosition(const QPointF& point) const {return point*m_zoom+m_viewOffset;}
void MaskPaintCanvas::zoomAt(double value,const QPointF& anchor) {
    if(m_sourceImage.isNull() || !std::isfinite(value))return;
    finishGesture();const auto imageAnchor=imagePosition(anchor);
    m_zoom=std::clamp(value,0.05,8.0);m_viewOffset=anchor-imageAnchor*m_zoom;
    emit viewChanged(m_zoom);update();
}
void MaskPaintCanvas::fitView() {
    if(m_sourceImage.isNull() || width()<=0 || height()<=0)return;
    finishGesture();m_zoom=std::clamp(std::min(double(width())/m_sourceImage.width(),double(height())/m_sourceImage.height()),0.05,8.0);
    m_viewOffset=QPointF((width()-m_sourceImage.width()*m_zoom)/2,(height()-m_sourceImage.height()*m_zoom)/2);
    emit viewChanged(m_zoom);update();
}
void MaskPaintCanvas::actualSize() {zoomAt(1.0,QPointF(width()/2.0,height()/2.0));}
void MaskPaintCanvas::notifyHistory() {emit historyChanged(canUndo(),canRedo());}
void MaskPaintCanvas::clearMask() {
    finishGesture();if(m_maskImage.isNull())return;
    rememberMask();m_maskImage.fill(Qt::transparent);notifyHistory();update();
}
void MaskPaintCanvas::trimHistory() {
    const qint64 size=m_maskImage.sizeInBytes();
    const int count=size>0?std::clamp(int((128LL*1024*1024)/size),1,12):12;
    while(m_undo.size()+m_redo.size()>count) {if(m_undo.size()>1)m_undo.removeFirst();else if(!m_redo.isEmpty())m_redo.removeFirst();else break;}
}
void MaskPaintCanvas::rememberMask() {m_redo.clear();m_undo.push_back(m_maskImage);trimHistory();notifyHistory();}
void MaskPaintCanvas::undoMask() {finishGesture();if(m_undo.isEmpty())return;m_redo.push_back(m_maskImage);m_maskImage=m_undo.takeLast();notifyHistory();update();}
void MaskPaintCanvas::redoMask() {finishGesture();if(m_redo.isEmpty())return;m_undo.push_back(m_maskImage);m_maskImage=m_redo.takeLast();notifyHistory();update();}
void MaskPaintCanvas::setMask(const QImage& mask) {
    if(mask.isNull() || mask.size()!=m_sourceImage.size())return;
    finishGesture(true);m_maskImage=QImage(mask.size(),QImage::Format_ARGB32_Premultiplied);
    const auto rgb=mask.convertToFormat(QImage::Format_RGB32);
    for(int y=0;y<rgb.height();++y) {
        const auto* source=reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        auto* target=reinterpret_cast<QRgb*>(m_maskImage.scanLine(y));
        for(int x=0;x<rgb.width();++x){const int alpha=qGray(source[x]);target[x]=qPremultiply(qRgba(0,210,255,alpha));}
    }
    m_undo.clear();m_redo.clear();notifyHistory();update();
}
QImage MaskPaintCanvas::getMask() const {
    if(m_maskImage.isNull())return {};
    QImage mask(m_maskImage.size(),QImage::Format_RGB32);
    for(int y=0;y<mask.height();++y) {
        const auto* source=reinterpret_cast<const QRgb*>(m_maskImage.constScanLine(y));
        auto* row=reinterpret_cast<QRgb*>(mask.scanLine(y));
        for(int x=0;x<mask.width();++x){const int a=qAlpha(source[x]);row[x]=qRgb(a,a,a);}
    }
    return mask;
}
QImage MaskPaintCanvas::getCompositeImage() const {
    if(m_sourceImage.isNull())return {};
    QImage composite=m_sourceImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&composite);p.drawImage(0,0,m_maskImage);return composite;
}
void MaskPaintCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);p.fillRect(rect(),QColor("#030712"));
    p.setRenderHint(QPainter::SmoothPixmapTransform,m_zoom<1.0);p.setRenderHint(QPainter::Antialiasing);
    p.translate(m_viewOffset);p.scale(m_zoom,m_zoom);
    const QRectF imageRect(QPointF{},m_sourceImage.size());
    p.fillRect(imageRect,QColor("#334155"));p.drawImage(0,0,m_sourceImage);p.drawImage(0,0,m_maskImage);
    p.save();p.setClipRect(imageRect);
    if(m_isDrawing && m_tool==Tool::Rectangle) {
        p.setPen(QPen(m_isEraser?QColor("#ffffff"):QColor(0,210,255,int(m_brushOpacity*255)),m_brushSize));
        p.setBrush(Qt::NoBrush);p.drawRect(QRectF(m_startPos,m_lastPos).normalized());
    }
    p.restore();
    if(m_hovering && !m_isPanning && !m_spaceHeld && (m_tool==Tool::Brush || m_tool==Tool::Rectangle)) {
        QPen pen(m_isEraser?Qt::white:Qt::cyan);pen.setCosmetic(true);p.setPen(pen);p.setBrush(Qt::NoBrush);
        p.drawEllipse(imagePosition(m_hoverPos),m_brushSize/2.0,m_brushSize/2.0);
    }
}
void MaskPaintCanvas::paintBrushLine(const QPointF& from,const QPointF& to) {
    QPainter p(&m_maskImage);p.setRenderHint(QPainter::Antialiasing);
    if(m_isEraser)p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.setPen(QPen(QColor(0,210,255,int(m_brushOpacity*255)),m_brushSize,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawLine(from,to);update();
}
void MaskPaintCanvas::paintBrushStroke(const QPointF& pos) {
    QPainter p(&m_maskImage);p.setRenderHint(QPainter::Antialiasing);
    if(m_isEraser)p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.setBrush(QColor(0,210,255,int(m_brushOpacity*255)));p.setPen(Qt::NoPen);
    p.drawEllipse(pos,m_brushSize/2.0,m_brushSize/2.0);update();
}
void MaskPaintCanvas::finishGesture(bool cancel) {
    if(m_isDrawing) {
        if(cancel)m_maskImage=m_gestureBefore;
        else if(m_tool==Tool::Rectangle) {
            QPainter p(&m_maskImage);p.setRenderHint(QPainter::Antialiasing);
            if(m_isEraser)p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(QPen(QColor(0,210,255,int(m_brushOpacity*255)),m_brushSize));p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(m_startPos,m_lastPos).normalized());
        }
    }
    if(m_isDrawing && !cancel){m_redo.clear();m_undo.push_back(m_gestureBefore);trimHistory();}
    m_gestureBefore={};m_isDrawing=false;m_isPanning=false;notifyHistory();updateCursor();update();
}
void MaskPaintCanvas::mousePressEvent(QMouseEvent* event) {
    if(m_sourceImage.isNull())return;setFocus();
    if(event->button()==Qt::MiddleButton || (event->button()==Qt::LeftButton && (m_tool==Tool::Hand || m_spaceHeld))) {
        finishGesture();m_isPanning=true;m_panStart=event->position();m_panOrigin=m_viewOffset;updateCursor();event->accept();return;
    }
    if(event->button()!=Qt::LeftButton)return;
    if(m_tool==Tool::Zoom){zoomAt(m_zoom*((event->modifiers()&Qt::AltModifier)?0.8:1.25),event->position());return;}
    const auto point=imagePosition(event->position());if(!QRectF(QPointF{},m_sourceImage.size()).contains(point))return;
    m_gestureBefore=m_maskImage;m_isDrawing=true;m_startPos=m_lastPos=point;
    if(m_tool==Tool::Brush)paintBrushStroke(point);event->accept();
}
void MaskPaintCanvas::mouseMoveEvent(QMouseEvent* event) {
    m_hovering=true;m_hoverPos=event->position();
    if(m_isPanning){m_viewOffset=m_panOrigin+event->position()-m_panStart;update();return;}
    if(m_isDrawing && (event->buttons()&Qt::LeftButton)) {
        const auto point=imagePosition(event->position());
        if(m_tool==Tool::Brush)paintBrushLine(m_lastPos,point);m_lastPos=point;
    }
    update();
}
void MaskPaintCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if(m_isDrawing && event->button()==Qt::LeftButton) {
        const auto point=imagePosition(event->position());
        if(m_tool==Tool::Brush && point!=m_lastPos)paintBrushLine(m_lastPos,point);
        m_lastPos=point;finishGesture();
    }else if(m_isPanning && (event->button()==Qt::MiddleButton || event->button()==Qt::LeftButton)){m_viewOffset=m_panOrigin+event->position()-m_panStart;finishGesture();}
}
void MaskPaintCanvas::wheelEvent(QWheelEvent* event) {
    const double delta=event->pixelDelta().isNull()?event->angleDelta().y():event->pixelDelta().y();
    zoomAt(m_zoom*std::pow(1.0015,delta),event->position());event->accept();
}
void MaskPaintCanvas::keyPressEvent(QKeyEvent* event) {
    if(event->key()==Qt::Key_Escape && (m_isDrawing || m_isPanning)){finishGesture(true);event->accept();return;}
    if(event->matches(QKeySequence::Undo)){undoMask();return;}if(event->matches(QKeySequence::Redo)){redoMask();return;}
    if(event->key()==Qt::Key_Space){if(!event->isAutoRepeat()){finishGesture();m_spaceHeld=true;updateCursor();}return;}
    if(event->key()==Qt::Key_BracketLeft){setBrushSize(m_brushSize-5);return;}
    if(event->key()==Qt::Key_BracketRight){setBrushSize(m_brushSize+5);return;}
    if(event->key()==Qt::Key_F){fitView();return;}
    QWidget::keyPressEvent(event);
}
void MaskPaintCanvas::keyReleaseEvent(QKeyEvent* event) {
    if(event->key()==Qt::Key_Space){if(!event->isAutoRepeat()){m_spaceHeld=false;updateCursor();}return;}
    QWidget::keyReleaseEvent(event);
}
void MaskPaintCanvas::leaveEvent(QEvent* event){m_hovering=false;update();QWidget::leaveEvent(event);}
void MaskPaintCanvas::focusOutEvent(QFocusEvent* event){finishGesture();m_spaceHeld=false;updateCursor();QWidget::focusOutEvent(event);}
void ImageEditorModal::setInitialMask(const QString& path){if(m_paintCanvas)m_paintCanvas->setMask(QImage(path));}
void ImageEditorModal::setInitialPrompt(const QString& prompt){if(m_promptEdit)m_promptEdit->setText(prompt);}
void ImageEditorModal::setGenerationSettings(const QString& model,const QString& ratio,const QString& resolution){m_model=model;m_ratio=ratio;m_resolution=resolution;}
ImageEditorModal::~ImageEditorModal(){if(!m_taskId.isEmpty())Services::GenerationQueue::instance().cancel(m_taskId);}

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
        "QPushButton:disabled { color: #64748b; background-color: #172033; border-color: #263449; }"
        "QComboBox { background-color: #1e293b; color: #e2e8f0; border: 1px solid #334155; padding: 5px; min-width: 130px; }"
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
    auto* topControls = new QWidget(this);m_toolsPanel=topControls;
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
    undo->setToolTip("Ctrl+Z when canvas is focused");redo->setToolTip("Ctrl+Y when canvas is focused");
    connect(undo,&QPushButton::clicked,this,[this]{m_paintCanvas->undoMask();});connect(redo,&QPushButton::clicked,this,[this]{m_paintCanvas->redoMask();});
    topLayout->addWidget(undo);topLayout->addWidget(redo);
    // Brush Size Slider
    topLayout->addWidget(new QLabel("Size:", topControls));
    m_brushSizeSlider = new QSlider(Qt::Horizontal, topControls);
    m_brushSizeSlider->setRange(1, 500);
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

    m_navigationPanel=new QWidget(this);
    auto* navigation=new QHBoxLayout(m_navigationPanel);navigation->setContentsMargins(0,0,0,0);
    m_toolSelect=new QComboBox(this);m_toolSelect->addItems({"Brush", "Rectangle outline", "Hand / Pan", "Zoom"});
    navigation->addWidget(m_toolSelect);
    auto* fit=new QPushButton("Fit view",this);auto* actual=new QPushButton("100%",this);
    auto* zoomOut=new QPushButton("−",this);auto* zoomIn=new QPushButton("+",this);
    navigation->addWidget(fit);navigation->addWidget(actual);navigation->addWidget(zoomOut);navigation->addWidget(zoomIn);
    m_zoomLabel=new QLabel("100%",this);navigation->addWidget(m_zoomLabel);
    navigation->addStretch();navigation->addWidget(new QLabel("Wheel: zoom · Space / middle drag: pan · [ ]: brush size",this));
    mainLayout->addWidget(m_navigationPanel);
    m_paintCanvas=new MaskPaintCanvas(this);m_paintCanvas->setMinimumSize(320,240);
    m_paintCanvas->setImage(m_sourceImage);mainLayout->addWidget(m_paintCanvas,1);
    connect(m_toolSelect,&QComboBox::currentIndexChanged,this,[this](int index){m_paintCanvas->setTool(static_cast<MaskPaintCanvas::Tool>(index));});
    connect(fit,&QPushButton::clicked,m_paintCanvas,&MaskPaintCanvas::fitView);
    connect(actual,&QPushButton::clicked,m_paintCanvas,&MaskPaintCanvas::actualSize);
    auto zoom=[this](double factor){m_paintCanvas->zoomAt(m_paintCanvas->zoom()*factor,QPointF(m_paintCanvas->width()/2.0,m_paintCanvas->height()/2.0));};
    connect(zoomOut,&QPushButton::clicked,this,[zoom]{zoom(0.8);});connect(zoomIn,&QPushButton::clicked,this,[zoom]{zoom(1.25);});
    connect(m_paintCanvas,&MaskPaintCanvas::viewChanged,this,[this](double value){m_zoomLabel->setText(QString("%1%").arg(qRound(value*100)));});
    connect(m_paintCanvas,&MaskPaintCanvas::historyChanged,this,[undo,redo](bool u,bool r){undo->setEnabled(u);redo->setEnabled(r);});
    connect(m_paintCanvas,&MaskPaintCanvas::brushSizeChanged,m_brushSizeSlider,&QSlider::setValue);
    undo->setEnabled(false);redo->setEnabled(false);
    QTimer::singleShot(0,m_paintCanvas,&MaskPaintCanvas::fitView);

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
    if(m_sourceImage.isNull()){m_statusLabel->setText("Cannot load source image.");m_runInpaintBtn->setEnabled(false);m_applyBtn->setEnabled(false);}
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
    if (m_paintCanvas) {m_paintCanvas->setEraser(isEraser);m_paintCanvas->setTool(MaskPaintCanvas::Tool::Brush);}
    if(m_toolSelect)m_toolSelect->setCurrentIndex(0);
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

    m_paintCanvas->commitStroke();
    const QString dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/masks";
    QDir().mkpath(dir);
    m_maskPath=dir+"/mask_"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".png";
    if(!m_paintCanvas->getMask().save(m_maskPath,"PNG")) {
        m_statusLabel->setText("Cannot save selection mask."); m_runInpaintBtn->setEnabled(true); return;
    }
    m_paintCanvas->setEnabled(false);m_toolsPanel->setEnabled(false);m_navigationPanel->setEnabled(false);
    Services::ImageRequest request;
    request.images<<m_sourcePath; request.maskPath=m_maskPath; request.prompt=p;
    request.model=m_model; request.aspectRatio=m_ratio; request.resolution=m_resolution; request.nodeTitle="Mask Editor";
    QPointer<ImageEditorModal> guard(this);
    m_taskId=Services::GeminiClient::instance().submitImage(request,
        [guard](bool success,const QString& path,const QString& error) {
            if(!guard) return;
            guard->m_taskId.clear(); guard->m_runInpaintBtn->setEnabled(true);guard->m_paintCanvas->setEnabled(true);guard->m_toolsPanel->setEnabled(true);guard->m_navigationPanel->setEnabled(true);
            guard->m_statusLabel->setText(success?"Image edited: "+path:"Editing failed: "+error);
            if(success) {
                guard->m_outputPath=path; guard->m_sourcePath=path; guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);guard->m_paintCanvas->fitView(); guard->m_maskPath.clear(); guard->m_applied=true;
            }
        });
}
void ImageEditorModal::onApplyAndClose() {
    if(!m_taskId.isEmpty()) {m_statusLabel->setText("Wait for generation or cancel before applying.");return;}
    m_paintCanvas->commitStroke();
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
