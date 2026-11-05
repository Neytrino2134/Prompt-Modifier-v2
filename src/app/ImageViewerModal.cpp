#include "app/ShortcutRegistry.h"
#include "DialogChrome.h"
#include "services/StoragePaths.h"
#include "ImageViewerModal.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include "VectorIcons.h"
#include <QApplication>
#include <QButtonGroup>
#include <QSettings>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QCloseEvent>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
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
    m_miniHost=parent;
    if(parent)parent->installEventFilter(this);
    if(parent&&parent->window()!=parent)parent->window()->installEventFilter(this);
    setSizeGripEnabled(true);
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
        "  border-color: transparent;"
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
    Design::applyDialog(this);
    new HeaderAppearance::Observer(this,[this] {
        const int size=HeaderAppearance::size();
        m_headerBar->setFixedHeight(size+16);
        for(auto* button:m_headerBar->findChildren<QPushButton*>())HeaderAppearance::button(button);
        m_dimBadge->setFixedHeight(size);m_sizeBadge->setFixedHeight(size);
    });
    new DialogOutline(this);
    const std::array<Qt::Edges,8> edges{Qt::LeftEdge,Qt::RightEdge,Qt::TopEdge,Qt::BottomEdge,
        Qt::LeftEdge|Qt::TopEdge,Qt::RightEdge|Qt::TopEdge,Qt::LeftEdge|Qt::BottomEdge,Qt::RightEdge|Qt::BottomEdge};
    for(size_t i=0;i<edges.size();++i) {
        auto* grip=new QWidget(this);m_resizeGrips[i]=grip;
        grip->setProperty("viewerResizeEdges",int(edges[i]));
        grip->setCursor(i<2?Qt::SizeHorCursor:i<4?Qt::SizeVerCursor:i==4||i==7?Qt::SizeFDiagCursor:Qt::SizeBDiagCursor);
        grip->installEventFilter(this);
    }
    layoutResizeGrips();
    connect(qApp, &QCoreApplication::aboutToQuit, this, &ImageViewerModal::saveWindowGeometry);
}

void ImageViewerModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(1, 1, 1, 1);
    mainLayout->setSpacing(0);

    // 1. App-Styled Custom Header Bar (Unified Dark Slate #111827)
    m_headerBar = new QWidget(this);
    m_headerBar->setFixedHeight(60);
    m_headerBar->setStyleSheet(
        "background-color: #0d1725;"
        "border-top-left-radius: 13px;"
        "border-top-right-radius: 13px;"
        "border-bottom: 1px solid #304962;"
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
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    headerLayout->addWidget(m_titleLabel, 1);
    headerLayout->addWidget(m_dimBadge);
    headerLayout->addWidget(m_sizeBadge);

    iconLabel->setText({});iconLabel->setPixmap(VectorIcons::getPixmap(IconType::Image,28,"#9ad8ff"));
    m_titleLabel->setStyleSheet("color:#e2ecfa;font-size:14px;font-weight:600;");
    // Right Window Controls (Minimize, Maximize, Close)
    auto* minBtn = new QPushButton("—", m_headerBar);
    minBtn->setToolTip("Minimize");
    minBtn->setFixedSize(28, 24);
    minBtn->setStyleSheet("QPushButton { background: transparent; color: #94a3b8; border: none; font-size: 11px; } QPushButton:hover { background: #1e293b; color: #ffffff; }");
    connect(minBtn, &QPushButton::clicked, this, &ImageViewerModal::toggleMini);
    headerLayout->addWidget(minBtn);

    m_maxBtn = new QPushButton("🗖", m_headerBar);
    m_maxBtn->setToolTip("Maximize / Restore");
    m_maxBtn->setFixedSize(28, 24);
    m_maxBtn->setStyleSheet("QPushButton { background: transparent; color: #94a3b8; border: none; font-size: 11px; } QPushButton:hover { background: #1e293b; color: #ffffff; }");
    connect(m_maxBtn, &QPushButton::clicked, this, &ImageViewerModal::onToggleMaximize);
    headerLayout->addWidget(m_maxBtn);

    auto* closeBtn = new QPushButton("✕", m_headerBar);
    closeBtn->setToolTip("Close");
    closeBtn->setFixedSize(28, 24);
    closeBtn->setStyleSheet("QPushButton { background: transparent; color: #94a3b8; border: none; font-size: 12px; } QPushButton:hover { background: #f43f5e; color: #ffffff; }");
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);
    headerLayout->addWidget(closeBtn);

    Design::iconButton(minBtn,IconType::WinMinimize);minBtn->setProperty("designIconOnly",true);
    Design::iconButton(m_maxBtn,IconType::WinMaximize);m_maxBtn->setProperty("designIconOnly",true);
    Design::iconButton(closeBtn,IconType::WinClose);closeBtn->setProperty("designIconOnly",true);Design::role(closeBtn,"danger");
    mainLayout->addWidget(m_headerBar);

    auto* toolbar = new QWidget(this);
    m_toolbar=toolbar;
    auto* tools = new QHBoxLayout(toolbar);
    tools->setContentsMargins(8, 6, 8, 6);
    tools->setSpacing(5);
    auto* group = new QButtonGroup(this);
    group->setExclusive(true);
    auto* hand = new QPushButton(toolbar);
    hand->setObjectName("viewerHand"); hand->setIcon(VectorIcons::get(IconType::Hand, 20));
    hand->setToolTip("Hand (H): drag to pan");
    auto* magnifier = new QPushButton(toolbar);
    magnifier->setObjectName("viewerMagnifier"); magnifier->setIcon(VectorIcons::get(IconType::Search, 20));
    magnifier->setToolTip("Magnifier (Z): drag left/right to zoom at the contact point");
    for (auto* button : {hand, magnifier}) {
        button->setCheckable(true); button->setFixedSize(30, 30);
        button->setStyleSheet("QPushButton { padding:2px; } QPushButton:checked { background:#075985; border-color: transparent; }");
        group->addButton(button); tools->addWidget(button);
    }
    Design::iconButton(hand,IconType::Hand);Design::iconButton(magnifier,IconType::Search);
    hand->setProperty("designIconOnly",true);magnifier->setProperty("designIconOnly",true);
    hand->setChecked(true);
    connect(hand, &QPushButton::clicked, this, [this]{m_canvas->setTool(ImageViewerCanvas::Tool::Hand);});
    connect(magnifier, &QPushButton::clicked, this, [this]{m_canvas->setTool(ImageViewerCanvas::Tool::Magnifier);});
    // Gallery navigation controls
    m_prevBtn = new QPushButton("◀", toolbar);
    m_prevBtn->setToolTip("Previous Image (Left Arrow)");
    m_prevBtn->setFixedWidth(28);
    connect(m_prevBtn, &QPushButton::clicked, this, &ImageViewerModal::onPreviousImage);

    m_indexBadge = new QLabel(QString("%1 / %2").arg(m_currentIndex + 1).arg(std::max(1, static_cast<int>(m_imageSources.size()))), toolbar);
    m_indexBadge->setStyleSheet("background-color: #0f172a; color: #38bdf8; font-size: 10px; font-family: monospace; font-weight: bold; padding: 2px 6px; border-radius: 4px; border: 1px solid #1e293b;");

    m_nextBtn = new QPushButton("▶", toolbar);
    m_nextBtn->setToolTip("Next Image (Right Arrow)");
    m_nextBtn->setFixedWidth(28);
    connect(m_nextBtn, &QPushButton::clicked, this, &ImageViewerModal::onNextImage);

    bool hasMulti = m_imageSources.size() > 1;
    m_prevBtn->setVisible(hasMulti);
    m_indexBadge->setVisible(hasMulti);
    m_nextBtn->setVisible(hasMulti);

    Design::iconButton(m_prevBtn,IconType::ChevronLeft);m_prevBtn->setProperty("designIconOnly",true);
    tools->addWidget(m_prevBtn);
    tools->addWidget(m_indexBadge);
    Design::iconButton(m_nextBtn,IconType::ChevronRight);m_nextBtn->setProperty("designIconOnly",true);
    tools->addWidget(m_nextBtn);



    // Center Controls (Zoom slider, reset, fit, copy, save)


    m_zoomSlider = new QSlider(Qt::Horizontal, toolbar);
    m_zoomSlider->setObjectName("viewerZoom");
    m_zoomSlider->setRange(1, 2000);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setMinimumWidth(40);
    m_zoomSlider->setMaximumWidth(160);
    connect(m_zoomSlider, &QSlider::valueChanged, this, &ImageViewerModal::onZoomChanged);
    tools->addWidget(m_zoomSlider, 1);

    m_zoomLabel = new QLabel("100%", toolbar);
    m_zoomLabel->setFixedWidth(64);
    m_zoomLabel->setStyleSheet("color: #00d2ff; font-weight: bold; font-family: monospace;");
    tools->addWidget(m_zoomLabel);

    auto* resetZoomBtn = new QPushButton("1:1", toolbar);
    resetZoomBtn->setToolTip("Reset Zoom to 100%");
    connect(resetZoomBtn, &QPushButton::clicked, this, &ImageViewerModal::onResetZoom);
    tools->addWidget(resetZoomBtn);

    auto* fitBtn = new QPushButton("Fit", toolbar);
    fitBtn->setToolTip("Fit Image to Window");
    connect(fitBtn, &QPushButton::clicked, this, &ImageViewerModal::onFitToWindow);
    tools->addWidget(fitBtn);

    auto* copyBtn = new QPushButton(toolbar);
    copyBtn->setFixedSize(32,30);
    copyBtn->setStyleSheet("padding:2px;");
    copyBtn->setObjectName("viewerCopy");
    copyBtn->setIcon(VectorIcons::get(IconType::Copy, 18));
    copyBtn->setToolTip("Copy full-res image to clipboard");
    connect(copyBtn, &QPushButton::clicked, this, &ImageViewerModal::onCopyImage);
    Design::iconButton(copyBtn,IconType::Copy);copyBtn->setProperty("designIconOnly",true);
    tools->addWidget(copyBtn);

    auto* saveBtn = new QPushButton(toolbar);
    saveBtn->setFixedSize(32,30);
    saveBtn->setStyleSheet("padding:2px;");
    saveBtn->setObjectName("viewerSave");
    saveBtn->setIcon(VectorIcons::get(IconType::Save, 18));
    saveBtn->setToolTip("Export image to disk");
    connect(saveBtn, &QPushButton::clicked, this, &ImageViewerModal::onDownloadImage);
    Design::iconButton(saveBtn,IconType::Save);saveBtn->setProperty("designIconOnly",true);
    tools->addWidget(saveBtn);

    tools->addStretch();

    mainLayout->addWidget(toolbar);

    // 2. Center Image Viewport (Dark Ambient Canvas)
    m_canvas = new ImageViewerCanvas(this);
    m_canvas->zoomChanged = [this](double zoom) {
        QSignalBlocker block(m_zoomSlider);
        m_zoomSlider->setValue(std::clamp(qRound(zoom*100),1,2000));
        m_zoomLabel->setText(QString::number(zoom*100,'f',zoom<0.1 ? 2 : 1)+"%");
    };
    m_canvas->setImage(m_sourceImage);
    mainLayout->addWidget(m_canvas, 1);

    // 3. Bottom Status Bar (Info & Shortcut Tips)
    auto* bottomBar = new QWidget(this);
    m_bottomBar=bottomBar;
    bottomBar->setMinimumHeight(42);
    bottomBar->setStyleSheet("background-color: #0d1320; border-top: 1px solid #1e293b; border-bottom-left-radius: 9px; border-bottom-right-radius: 9px;");
    auto* bottomLayout = new QVBoxLayout(bottomBar);
    bottomLayout->setSpacing(2);
    bottomLayout->setContentsMargins(12, 0, 12, 0);

    m_infoLabel = new QLabel(QString("Path: %1").arg(m_imagePath), bottomBar);
    m_infoLabel->setStyleSheet("color: #64748b; font-size: 10.5px; font-family: 'Consolas', monospace;");
    m_infoLabel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    bottomLayout->addWidget(m_infoLabel);

    auto* hintsLabel = new QLabel("Wheel: zoom at cursor | Ctrl: horizontal | Alt: vertical | H: hand | Z: magnifier | F: fit", bottomBar);
    hintsLabel->setWordWrap(true);
    hintsLabel->setStyleSheet("color: #475569; font-size: 10px;");
    bottomLayout->addWidget(hintsLabel);

    mainLayout->addWidget(bottomBar);
}

void ImageViewerModal::onZoomChanged(int val) { m_canvas->zoomFromImageCenter(val / 100.0); }
void ImageViewerModal::onResetZoom() { m_canvas->zoomFromImageCenter(1.0); }
void ImageViewerModal::onFitToWindow() { m_canvas->fit(); }
void ImageViewerModal::saveWindowGeometry() {
    if(m_mini)return;
    QSettings().setValue("image_viewer/window_geometry", saveGeometry());
}
void ImageViewerModal::closeEvent(QCloseEvent* event) {
    saveWindowGeometry(); QDialog::closeEvent(event);
}
void ImageViewerModal::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    if (m_firstShow) { m_firstShow = false; QTimer::singleShot(0, this, &ImageViewerModal::sizeForImage); }
}

void ImageViewerModal::sizeForImage() {
    if(m_mini||isFullScreen()||m_sourceImage.isNull())return;
    ensurePolished();layout()->activate();
    QRect available=m_miniHost?QRect(m_miniHost->mapToGlobal(QPoint()),m_miniHost->size()):screen()->availableGeometry();
    available=available.adjusted(16,16,-16,-16);
    const QSize chrome(width()-m_canvas->width()+32,height()-m_canvas->height()+32);
    const QSize wanted=m_sourceImage.size()+chrome;
    const bool oneToOne=wanted.width()<=available.width()&&wanted.height()<=available.height();
    const int side=std::min(available.width(),available.height());
    setMinimumSize(std::min(640,available.width()),std::min(480,available.height()));
    const QSize target=oneToOne?wanted:QSize(side,side);
    resize(std::clamp(target.width(),minimumWidth(),available.width()),
           std::clamp(target.height(),minimumHeight(),available.height()));
    move(available.center()-QPoint(width()/2,height()/2));
    layout()->activate();m_canvas->fit();
    if(oneToOne)m_canvas->zoomFromImageCenter(1.0);
}

void ImageViewerModal::layoutResizeGrips() {
    const int edge=5,corner=12;
    const std::array<QRect,8> rects{QRect(0,corner,edge,std::max(0,height()-2*corner)),
        QRect(width()-edge,corner,edge,std::max(0,height()-2*corner)),
        QRect(corner,0,std::max(0,width()-2*corner),edge),QRect(corner,height()-edge,std::max(0,width()-2*corner),edge),
        QRect(0,0,corner,corner),QRect(width()-corner,0,corner,corner),
        QRect(0,height()-corner,corner,corner),QRect(width()-corner,height()-corner,corner,corner)};
    for(size_t i=0;i<m_resizeGrips.size();++i)if(auto* grip=m_resizeGrips[i]) {
        grip->setGeometry(rects[i]);grip->setVisible(!isFullScreen()&&!isMaximized());grip->raise();
    }
}

void ImageViewerModal::resizeEvent(QResizeEvent* event) {
    QDialog::resizeEvent(event);layoutResizeGrips();
}

void ImageViewerModal::onToggleMaximize() {
    if(m_mini)restoreFromMini();
    if (isFullScreen() || isMaximized()) {
        showNormal();
    } else {
        showFullScreen();
    }
    updateMaximizeIcon();
}

void ImageViewerModal::toggleMini() {
    if(m_mini){restoreFromMini();return;}
    if(!m_miniHost)return;
    m_restoreGeometry=(isFullScreen()||isMaximized())?normalGeometry():geometry();
    showNormal();hide();
    m_mini=true;m_miniMoved=false;
    setWindowModality(Qt::NonModal);
    // Keep the viewer's backing store separate from the native D3D canvas and
    // its glass overlays. Reparenting it as a child widget promotes/mixes their
    // native surfaces and leaves stale pixels when the viewer moves.
    setParent(m_miniHost,Qt::Tool|Qt::FramelessWindowHint);
    setMinimumSize(320,220);
    m_toolbar->hide();m_bottomBar->hide();m_dimBadge->hide();m_sizeBadge->hide();
    resize(std::min(480,m_miniHost->width()),std::min(340,m_miniHost->height()));
    const auto origin=m_miniHost->mapToGlobal(QPoint());
    setProperty("miniHostOrigin",origin);
    move(origin+QPoint(std::max(0,m_miniHost->width()-width()-16),std::max(0,m_miniHost->height()-height()-16)));
    show();raise();layout()->activate();m_canvas->fit();
}

void ImageViewerModal::restoreFromMini() {
    if(!m_mini)return;
    hide();m_mini=false;
    setParent(m_miniHost,Qt::Window|Qt::FramelessWindowHint|Qt::WindowMinMaxButtonsHint);
    setMinimumSize(640,480);
    m_toolbar->show();m_bottomBar->show();m_dimBadge->show();m_sizeBadge->show();
    setGeometry(m_restoreGeometry);show();raise();layout()->activate();m_canvas->fit();
}

bool ImageViewerModal::eventFilter(QObject* object,QEvent* event) {
    if(object->property("viewerResizeEdges").isValid()&&!isFullScreen()&&!isMaximized()) {
        if(event->type()==QEvent::MouseButtonPress) {
            auto* mouse=static_cast<QMouseEvent*>(event);
            if(mouse->button()==Qt::LeftButton) {
                m_resizeEdges=Qt::Edges(object->property("viewerResizeEdges").toInt());
                m_resizeStart=mouse->globalPosition().toPoint();m_resizeGeometry=geometry();return true;
            }
        } else if(event->type()==QEvent::MouseMove&&m_resizeEdges) {
            const auto delta=static_cast<QMouseEvent*>(event)->globalPosition().toPoint()-m_resizeStart;
            auto rect=m_resizeGeometry;
            if(m_resizeEdges.testFlag(Qt::LeftEdge))rect.setLeft(std::min(rect.right()-minimumWidth()+1,rect.left()+delta.x()));
            if(m_resizeEdges.testFlag(Qt::RightEdge))rect.setRight(std::max(rect.left()+minimumWidth()-1,rect.right()+delta.x()));
            if(m_resizeEdges.testFlag(Qt::TopEdge))rect.setTop(std::min(rect.bottom()-minimumHeight()+1,rect.top()+delta.y()));
            if(m_resizeEdges.testFlag(Qt::BottomEdge))rect.setBottom(std::max(rect.top()+minimumHeight()-1,rect.bottom()+delta.y()));
            setGeometry(rect);if(m_mini)m_miniMoved=true;return true;
        } else if(event->type()==QEvent::MouseButtonRelease&&m_resizeEdges) {
            m_resizeEdges={};return true;
        }
    }
    if(m_miniHost && m_mini && (object==m_miniHost || object==m_miniHost->window()) &&
       (event->type()==QEvent::Resize || event->type()==QEvent::Move)) {
        const auto origin=m_miniHost->mapToGlobal(QPoint());
        const auto previous=property("miniHostOrigin").toPoint();
        setProperty("miniHostOrigin",origin);
        const int right=origin.x()+std::max(0,m_miniHost->width()-width()-16);
        const int bottom=origin.y()+std::max(0,m_miniHost->height()-height()-16);
        const auto target=pos()+origin-previous;
        move(m_miniMoved?QPoint(std::clamp(target.x(),origin.x(),right),std::clamp(target.y(),origin.y(),bottom)):QPoint(right,bottom));
        raise();
    }
    return QDialog::eventFilter(object,event);
}

void ImageViewerModal::updateMaximizeIcon() {
    if (m_maxBtn) {
        m_maxBtn->setIcon(VectorIcons::get((isFullScreen()||isMaximized())?IconType::WinRestore:IconType::WinMaximize,HeaderAppearance::iconSize()));
    }
}

void ImageViewerModal::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowStateChange) {
        updateMaximizeIcon();
        layoutResizeGrips();
    }
    QDialog::changeEvent(event);
}

void ImageViewerModal::mousePressEvent(QMouseEvent* event) {
    if (event->button()==Qt::LeftButton && m_headerBar->geometry().contains(event->pos())) {
        m_isDraggingHeader=true;
        m_dragPosition=event->globalPosition().toPoint()-mapToGlobal(QPoint());
        event->accept(); return;
    }
    QDialog::mousePressEvent(event);
}
void ImageViewerModal::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDraggingHeader && (event->buttons() & Qt::LeftButton)) {
        if (!isMaximized()&&!isFullScreen()) {
            const auto target=event->globalPosition().toPoint()-m_dragPosition;
            move(target);
            if(m_mini)m_miniMoved=true;
        }
        event->accept(); return;
    }
    QDialog::mouseMoveEvent(event);
}
void ImageViewerModal::mouseReleaseEvent(QMouseEvent* event) {
    m_isDraggingHeader=false; QDialog::mouseReleaseEvent(event);
}

void ImageViewerModal::keyPressEvent(QKeyEvent* event) {
    auto& registry=UI::ShortcutRegistry::instance();
    registry.add("UI::ImageViewerModal.close","Просмотр изображения","Закрыть",{QKeySequence("Esc")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Esc")[0].key(),QKeySequence("Esc")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::ImageViewerModal.reset","Просмотр изображения","Масштаб 100%",{QKeySequence("Ctrl+0")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Ctrl+0")[0].key(),QKeySequence("Ctrl+0")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::ImageViewerModal.hand","Просмотр изображения","Рука",{QKeySequence("H")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("H")[0].key(),QKeySequence("H")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::ImageViewerModal.zoom","Просмотр изображения","Лупа",{QKeySequence("Z")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Z")[0].key(),QKeySequence("Z")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::ImageViewerModal.fit","Просмотр изображения","Вписать в окно",{QKeySequence("F")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("F")[0].key(),QKeySequence("F")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::ImageViewerModal.previous","Просмотр изображения","Предыдущее",{QKeySequence("Left")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Left")[0].key(),QKeySequence("Left")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::ImageViewerModal.next","Просмотр изображения","Следующее",{QKeySequence("Right")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Right")[0].key(),QKeySequence("Right")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    bool blocked=false;const auto input=UI::ShortcutRegistry::normalized(event);const auto translated=property("shortcutBypass").toBool()?input:registry.translate({"Просмотр изображения"},input,&blocked);if(blocked){event->accept();return;}QKeyEvent mapped(event->type(),translated[0].key(),translated[0].keyboardModifiers());if(translated!=QKeySequence(event->keyCombination()))event=&mapped;

    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    } else if (event->key() == Qt::Key_0 && (event->modifiers() & Qt::ControlModifier)) {
        onResetZoom();
        return;
    } else if (event->key() == Qt::Key_H) {
        findChild<QPushButton*>("viewerHand")->click(); return;
    } else if (event->key() == Qt::Key_Z) {
        findChild<QPushButton*>("viewerMagnifier")->click(); return;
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

    }
}

void ImageViewerModal::onDownloadImage() {
    if (m_sourceImage.isNull()) return;
    QString error;
    const auto outPath = QFileInfo(m_imagePath).isFile()
        ? Services::StoragePaths::copyFile(m_imagePath, Services::StoragePaths::Category::Images, &error, "Image")
        : Services::StoragePaths::saveImage(m_sourceImage, Services::StoragePaths::Category::Images, "image.png", &error, "Image");
    if (outPath.isEmpty()) QMessageBox::warning(this, "Save failed", error);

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
        m_canvas->setImage(QImage());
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
        m_canvas->setImage(m_sourceImage);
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
    if (isVisible()) { layout()->activate(); m_canvas->fit(); }
}

} // namespace UI
