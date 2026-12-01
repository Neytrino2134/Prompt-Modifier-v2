#include "modelviewer/GlbViewport.h"
#include "ImageViewerWindow.h"
#include "ExplorerSortOrder.h"
#include "FileAssociations.h"
#include "FolderImageList.h"
#include "ViewerText.h"
#include "ViewerTitleBar.h"
#include "app/ImageViewerCanvas.h"
#include "app/VectorIcons.h"
#include "app/WindowPin.h"
#include <QCursor>
#include <QGuiApplication>
#include <QPropertyAnimation>
#include <QWindow>
#include <QtMath>
#include <QScreen>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QPainter>
#include <QSignalBlocker>
#include <QSizeGrip>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shlobj.h>
#endif

namespace ImageViewerApp {
namespace {
constexpr int ThumbSize=72;
constexpr int PathRole=Qt::UserRole;
constexpr int ThumbRequestedRole=Qt::UserRole+1;
// The zoom slider is logarithmic: equal travel doubles or halves the scale.
constexpr double MinZoom=0.02,MaxZoom=20.0;
int sliderFromZoom(double zoom) {return qRound(1000*std::log(std::clamp(zoom,MinZoom,MaxZoom)/MinZoom)/std::log(MaxZoom/MinZoom));}
double zoomFromSlider(int value) {return MinZoom*std::pow(MaxZoom/MinZoom,value/1000.0);}

// Thumbnails drag out as files, so they can be dropped straight onto the PromptModifier canvas.
class Filmstrip final:public QListWidget {
public:
    using QListWidget::QListWidget;
protected:
    // A short strip sits in the middle of the bar instead of hugging the left edge.
    void centerItems() {
        const int total=count()*gridSize().width(),available=width()-frameWidth()*2;
        const int margin=total<available?(available-total)/2:0;
        setViewportMargins(margin,0,margin,0);
    }
    void resizeEvent(QResizeEvent* event) override {QListWidget::resizeEvent(event);centerItems();}
    void rowsInserted(const QModelIndex& parent,int start,int end) override {QListWidget::rowsInserted(parent,start,end);centerItems();}
    void rowsAboutToBeRemoved(const QModelIndex& parent,int start,int end) override {QListWidget::rowsAboutToBeRemoved(parent,start,end);QTimer::singleShot(0,this,[this]{centerItems();});}
    QStringList mimeTypes() const override {return {"text/uri-list"};}
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        auto* mime=new QMimeData;QList<QUrl> urls;
        for(const auto* item:items)urls<<QUrl::fromLocalFile(item->data(PathRole).toString());
        mime->setUrls(urls);return mime;
    }
};

// Status bar corner grip in the app palette: a triangle of accent dots instead of the native hatching.
class ViewerSizeGrip final:public QSizeGrip {
public:
    explicit ViewerSizeGrip(QWidget* parent):QSizeGrip(parent) {setFixedSize(16,16);}
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        const bool hot=underMouse();
        constexpr int step=4,dot=2;
        for(int row=0;row<3;++row)
            for(int column=2-row;column<3;++column) {
                const bool corner=row==2&&column==2;
                painter.setBrush(QColor(hot||corner?"#38bdf8":"#2f6a96"));
                painter.drawRoundedRect(QRectF(width()-3-(3-column)*step+1,height()-3-(3-row)*step+1,dot,dot),0.6,0.6);
            }
    }
    void enterEvent(QEnterEvent* event) override {QSizeGrip::enterEvent(event);update();}
    void leaveEvent(QEvent* event) override {QSizeGrip::leaveEvent(event);update();}
};

QString targetTitle(const QString& target) {
    if(target==ImageBridge::TargetImageInput)return "Image Input";
    if(target==ImageBridge::TargetImageEditor)return "Image Editor";
    return "Image Viewer";
}
QSettings viewerSettings() {return QSettings("PromptModifier2","ImageViewer");}
}

ImageViewerWindow::ImageViewerWindow(QWidget* parent):QMainWindow(parent) {
    // Same frame model as PromptModifier's MainWindow: our caption, native resize/snap via WM_NCHITTEST.
    setWindowFlags(Qt::FramelessWindowHint|Qt::WindowMinMaxButtonsHint|Qt::WindowSystemMenuHint);
    setAcceptDrops(true);
    setMinimumSize(560,400);
    resize(1280,860);
    buildUi();
    buildActions();
    connect(&m_decoder,&ImageDecodeCache::imageReady,this,[this](const QString& path,const QImage& image,const QString& error) {
        if(path==currentPath())applyImage(image,error);
    });
    connect(&m_decoder,&ImageDecodeCache::thumbnailReady,this,[this](const QString& path,const QImage& image) {
        const auto row=m_rows.constFind(path);
        if(row==m_rows.cend()||image.isNull())return;
        if(auto* item=m_filmstrip->item(*row))item->setIcon(QIcon(QPixmap::fromImage(image)));
    });
    connect(&m_bridge,&PromptModifierBridgeClient::progress,this,[this](const QString& message){showStatus(message,0);});
    m_reloadTimer.setSingleShot(true);m_reloadTimer.setInterval(350);
    connect(&m_reloadTimer,&QTimer::timeout,this,&ImageViewerWindow::reloadFolder);
    connect(&m_watcher,&QFileSystemWatcher::directoryChanged,this,[this]{m_reloadTimer.start();});
    m_thumbnailTimer.setSingleShot(true);m_thumbnailTimer.setInterval(60);
    connect(&m_thumbnailTimer,&QTimer::timeout,this,&ImageViewerWindow::requestVisibleThumbnails);
    m_stripAnimation=new QPropertyAnimation(m_filmstrip,"pos",this);
    m_stripAnimation->setDuration(180);
    connect(m_stripAnimation,&QPropertyAnimation::finished,this,[this]{if(!m_stripShown&&m_filmstripOverlay)m_filmstrip->hide();});
    // Polling the cursor also covers leaving the window and hovering the strip itself.
    m_revealTimer.setInterval(80);
    connect(&m_revealTimer,&QTimer::timeout,this,&ImageViewerWindow::updateFilmstripReveal);
    const auto settings=viewerSettings();
    restoreGeometry(settings.value("window/geometry").toByteArray());
    setFilmstripVisible(settings.value("window/filmstrip",true).toBool());
    m_pinned=settings.value("window/pinned",false).toBool();
    m_sort={SortField(std::clamp(settings.value("sort/field",0).toInt(),0,2)),settings.value("sort/descending",false).toBool()};
    updateSortControls();
    updateInfo();
    updateRegistrationBanner();
}

void ImageViewerWindow::buildUi() {
    auto* central=new QWidget(this);
    auto* layout=new QVBoxLayout(central);
    layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
    // One header panel: caption row and viewer toolbar share a background and a single bottom border.
    m_header=new QWidget(central);m_header->setObjectName("viewerHeader");m_header->setAttribute(Qt::WA_StyledBackground);
    auto* header=new QVBoxLayout(m_header);header->setContentsMargins(0,0,0,0);header->setSpacing(0);
    m_titleBar=new ViewerTitleBar(m_header);
    header->addWidget(m_titleBar);
    m_toolbar=buildToolbar();
    header->addWidget(m_toolbar);
    layout->addWidget(m_header);
    m_titleBar->installEventFilter(this);
    m_toolbar->installEventFilter(this);
    connect(m_titleBar,&ViewerTitleBar::screenshotRequested,this,[this]{sendCommand(ImageBridge::ActionScreenshot);});
    connect(m_titleBar,&ViewerTitleBar::clipboardHubRequested,this,[this]{sendCommand(ImageBridge::ActionClipboardHub);});
    connect(m_titleBar,&ViewerTitleBar::pinToggled,this,&ImageViewerWindow::setPinned);
    connect(m_titleBar,&ViewerTitleBar::sizeCycleRequested,this,&ImageViewerWindow::cycleWindowSize);
    connect(m_titleBar,&ViewerTitleBar::placementRequested,this,&ImageViewerWindow::stepWindowPlacement);
    connect(m_titleBar,&ViewerTitleBar::fullScreenRequested,this,&ImageViewerWindow::toggleFullScreen);
    connect(m_titleBar,&ViewerTitleBar::cleanViewToggled,this,&ImageViewerWindow::setCleanView);
    connect(m_titleBar,&ViewerTitleBar::minimizeRequested,this,&QWidget::showMinimized);
    connect(m_titleBar,&ViewerTitleBar::maximizeRequested,this,&ImageViewerWindow::toggleMaximized);
    connect(m_titleBar,&ViewerTitleBar::closeRequested,this,&QWidget::close);

    m_banner=new QFrame(central);m_banner->setObjectName("registrationBanner");
    auto* banner=new QHBoxLayout(m_banner);banner->setContentsMargins(12,6,8,6);
    auto* bannerText=new QLabel(L("Add PromptModifier Image Viewer to Explorer's \"Open with\" menu for images?",
                                  "Добавить PromptModifier Image Viewer в меню проводника «Открыть с помощью» для изображений?"),m_banner);
    bannerText->setWordWrap(true);
    auto* registerButton=new QPushButton(L("Register","Зарегистрировать"),m_banner);
    auto* laterButton=new QPushButton(L("Not now","Не сейчас"),m_banner);
    registerButton->setObjectName("accentButton");
    connect(registerButton,&QPushButton::clicked,this,&ImageViewerWindow::registerInExplorer);
    connect(laterButton,&QPushButton::clicked,this,[this]{viewerSettings().setValue("explorer/banner_dismissed",true);updateRegistrationBanner();});
    banner->addWidget(bannerText,1);banner->addWidget(registerButton);banner->addWidget(laterButton);
    layout->addWidget(m_banner);

    m_stack=new QStackedWidget(central);
    auto* empty=new QWidget(m_stack);empty->setObjectName("emptyPage");
    auto* emptyLayout=new QVBoxLayout(empty);emptyLayout->addStretch();
    auto* emptyIcon=new QLabel(empty);emptyIcon->setPixmap(UI::VectorIcons::getPixmap(UI::IconType::Image,64,"#3b5675"));emptyIcon->setAlignment(Qt::AlignCenter);
    auto* emptyText=new QLabel(L("Drop an image or a folder here","Перетащите сюда изображение или папку"),empty);
    emptyText->setObjectName("emptyText");emptyText->setAlignment(Qt::AlignCenter);
    auto* openButton=new QPushButton(UI::VectorIcons::get(UI::IconType::Folder,18),L("Open...","Открыть..."),empty);
    connect(openButton,&QPushButton::clicked,this,&ImageViewerWindow::openFileDialog);
    emptyLayout->addWidget(emptyIcon);emptyLayout->addWidget(emptyText);
    emptyLayout->addWidget(openButton,0,Qt::AlignHCenter);emptyLayout->addStretch();
    m_canvas=new UI::ImageViewerCanvas(m_stack);
    m_canvas->zoomChanged=[this](double zoom){updateZoom(zoom);};
    m_canvas->installEventFilter(this);
    m_modelViewport = new ModelViewer::GlbViewport(m_stack);
    connect(m_modelViewport, &ModelViewer::GlbViewport::zoomChanged, this, &ImageViewerWindow::updateZoom);
    m_stack->addWidget(empty);m_stack->addWidget(m_canvas);m_stack->addWidget(m_modelViewport);
    layout->addWidget(m_stack,1);

    m_filmstrip=new Filmstrip(central);m_filmstrip->setObjectName("filmstrip");
    m_filmstrip->setViewMode(QListView::IconMode);
    m_filmstrip->setFlow(QListView::LeftToRight);
    m_filmstrip->setWrapping(false);
    m_filmstrip->setMovement(QListView::Static);
    m_filmstrip->setUniformItemSizes(true);
    m_filmstrip->setIconSize(QSize(ThumbSize,ThumbSize));
    m_filmstrip->setGridSize(QSize(ThumbSize+12,ThumbSize+12));
    m_filmstrip->setFixedHeight(ThumbSize+30);
    m_filmstrip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_filmstrip->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_filmstrip->setSelectionMode(QAbstractItemView::SingleSelection);
    m_filmstrip->setDragEnabled(true);
    m_filmstrip->setDragDropMode(QAbstractItemView::DragOnly);
    m_filmstrip->setDefaultDropAction(Qt::CopyAction);
    // Arrow keys belong to the window's navigation actions, not to the list.
    m_filmstrip->setFocusPolicy(Qt::NoFocus);
    // The wheel pages images over the whole strip: the viewport, the side margins of a centered
    // short strip (they belong to the list itself) and the scroll bar.
    m_filmstrip->viewport()->installEventFilter(this);
    m_filmstrip->installEventFilter(this);
    m_filmstrip->horizontalScrollBar()->installEventFilter(this);
    connect(m_filmstrip,&QListWidget::currentRowChanged,this,[this](int row){if(row>=0&&row!=m_index)showIndex(row);});
    connect(m_filmstrip->horizontalScrollBar(),&QScrollBar::valueChanged,this,[this]{m_thumbnailTimer.start();});
    layout->addWidget(m_filmstrip);
    setCentralWidget(central);

    m_dimensionsLabel=new QLabel(this);m_sizeLabel=new QLabel(this);
    const auto statusSeparator=[this] {
        auto* line=new QFrame(this);line->setObjectName("statusSeparator");line->setFixedSize(1,14);
        statusBar()->addPermanentWidget(line);
    };
    statusSeparator();
    statusBar()->addPermanentWidget(m_dimensionsLabel);
    statusSeparator();
    statusBar()->addPermanentWidget(m_sizeLabel);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addPermanentWidget(new ViewerSizeGrip(this));
}

QWidget* ImageViewerWindow::buildToolbar() {
    auto* bar=new QWidget(this);bar->setObjectName("viewerToolbar");
    auto* layout=new QHBoxLayout(bar);
    layout->setContentsMargins(8,6,8,6);layout->setSpacing(4);
    const auto button=[&](UI::IconType icon,const QString& tip,auto&& slot,const QString& text={}) {
        auto* tool=new QToolButton(bar);
        tool->setIcon(UI::VectorIcons::get(icon,18));tool->setToolTip(tip);tool->setAutoRaise(true);
        tool->setFocusPolicy(Qt::NoFocus);
        if(!text.isEmpty()){tool->setText(text);tool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);}
        connect(tool,&QToolButton::clicked,this,std::forward<decltype(slot)>(slot));
        layout->addWidget(tool);return tool;
    };
    const auto separator=[&] {
        auto* line=new QFrame(bar);line->setObjectName("toolbarSeparator");line->setFixedSize(1,22);layout->addWidget(line);
    };
    button(UI::IconType::Folder,L("Open image or folder (Ctrl+O)","Открыть изображение или папку (Ctrl+O)"),[this]{openFileDialog();});
    separator();
    button(UI::IconType::ChevronLeft,L("Previous (Left)","Предыдущее (←)"),[this]{step(-1);});
    m_indexLabel=new QLabel(bar);m_indexLabel->setObjectName("indexBadge");m_indexLabel->setAlignment(Qt::AlignCenter);m_indexLabel->setMinimumWidth(64);
    layout->addWidget(m_indexLabel);
    button(UI::IconType::ChevronRight,L("Next (Right)","Следующее (→)"),[this]{step(1);});
    separator();
    button(UI::IconType::Minus,L("Zoom out (Ctrl+-)","Уменьшить (Ctrl+-)"),[this]{setViewZoom(viewZoom()/1.25);});
    m_zoomSlider=new QSlider(Qt::Horizontal,bar);m_zoomSlider->setRange(0,1000);m_zoomSlider->setFixedWidth(130);m_zoomSlider->setFocusPolicy(Qt::NoFocus);
    connect(m_zoomSlider,&QSlider::valueChanged,this,[this](int value){setViewZoom(zoomFromSlider(value));});
    layout->addWidget(m_zoomSlider);
    button(UI::IconType::Plus,L("Zoom in (Ctrl++)","Увеличить (Ctrl++)"),[this]{setViewZoom(viewZoom()*1.25);});
    m_zoomLabel=new QLabel("100%",bar);m_zoomLabel->setObjectName("zoomLabel");m_zoomLabel->setFixedWidth(56);m_zoomLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_zoomLabel);
    auto* actual=button(UI::IconType::Search,L("Actual size (Ctrl+0)","Реальный размер (Ctrl+0)"),[this]{setViewZoom(1.0);},"1:1");
    actual->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button(UI::IconType::FullscreenBox,L("Fit to window (F)","Вписать в окно (F)"),[this]{fitView();});
    separator();
    button(UI::IconType::Copy,L("Copy image (Ctrl+C)","Копировать изображение (Ctrl+C)"),[this]{copyImage();});
    separator();
    // Sort: the field buttons share their checkable actions with the "More" menu, so both show the current choice.
    auto* fieldGroup=new QActionGroup(this);
    const struct {SortField field;UI::IconType icon;QString menuText;} fields[]={
        {SortField::Name,UI::IconType::TextFile,L("By name","По имени")},
        {SortField::Date,UI::IconType::SortDate,L("By date modified","По дате изменения")},
        {SortField::Type,UI::IconType::SortType,L("By file type","По типу файла")}};
    for(const auto& field:fields) {
        auto* sortAction=new QAction(UI::VectorIcons::get(field.icon,18),field.menuText,this);
        sortAction->setToolTip(L("Sort ","Сортировать ")+field.menuText.toLower());
        sortAction->setCheckable(true);fieldGroup->addAction(sortAction);
        connect(sortAction,&QAction::triggered,this,[this,value=field.field]{setSortOrder({value,m_sort.descending},true);});
        m_sortFieldActions<<sortAction;
        auto* tool=new QToolButton(bar);tool->setDefaultAction(sortAction);
        tool->setAutoRaise(true);tool->setFocusPolicy(Qt::NoFocus);tool->setToolButtonStyle(Qt::ToolButtonIconOnly);
        layout->addWidget(tool);
    }
    auto* directionGroup=new QActionGroup(this);
    m_sortAscendingAction=new QAction(L("Ascending","По возрастанию"),this);
    m_sortDescendingAction=new QAction(L("Descending","По убыванию"),this);
    for(auto* direction:{m_sortAscendingAction,m_sortDescendingAction}) {
        direction->setCheckable(true);directionGroup->addAction(direction);
        connect(direction,&QAction::triggered,this,[this,descending=direction==m_sortDescendingAction]{setSortOrder({m_sort.field,descending},true);});
    }
    m_sortDirectionButton=new QToolButton(bar);
    m_sortDirectionButton->setAutoRaise(true);m_sortDirectionButton->setFocusPolicy(Qt::NoFocus);
    m_sortDirectionButton->setObjectName("sortDirectionButton");
    connect(m_sortDirectionButton,&QToolButton::clicked,this,[this]{setSortOrder({m_sort.field,!m_sort.descending},true);});
    layout->addWidget(m_sortDirectionButton);
    layout->addStretch(1);

    auto* sendLabel=new QLabel(L("To PromptModifier canvas:","На холст PromptModifier:"),bar);sendLabel->setObjectName("sendLabel");
    layout->addWidget(sendLabel);
    const struct {UI::IconType icon;QString target;QString tip;} targets[]={
        {UI::IconType::Eye,ImageBridge::TargetImageViewer,L("Create an Image Viewer node (Ctrl+1)","Создать ноду Image Viewer (Ctrl+1)")},
        {UI::IconType::Image,ImageBridge::TargetImageInput,L("Create an Image Input node (Ctrl+2)","Создать ноду Image Input (Ctrl+2)")},
        {UI::IconType::CropPen,ImageBridge::TargetImageEditor,L("Create an Image Editor node (Ctrl+3)","Создать ноду Image Editor (Ctrl+3)")}};
    for(const auto& target:targets) {
        auto* send=button(target.icon,target.tip,[this,id=target.target]{sendToPromptModifier(id);},targetTitle(target.target));
        send->setObjectName("sendButton");send->setAutoRaise(false);
        m_sendButtons<<send;
    }
    separator();
    auto* more=new QToolButton(bar);more->setObjectName("moreButton");
    more->setIcon(UI::VectorIcons::get(UI::IconType::MoreDots,18));more->setAutoRaise(true);more->setFocusPolicy(Qt::NoFocus);
    more->setPopupMode(QToolButton::InstantPopup);more->setToolTip(L("More","Ещё"));
    more->setMenu(new QMenu(more));
    layout->addWidget(more);
    return bar;
}

void ImageViewerWindow::buildActions() {
    const auto action=[this](const QString& text,const QList<QKeySequence>& keys,auto&& slot) {
        auto* item=new QAction(text,this);item->setShortcuts(keys);
        connect(item,&QAction::triggered,this,std::forward<decltype(slot)>(slot));
        addAction(item);return item;
    };
    auto* open=action(L("Open...","Открыть..."),{QKeySequence::Open},[this]{openFileDialog();});
    auto* reveal=action(L("Show in Explorer","Показать в проводнике"),{QKeySequence("Ctrl+E")},[this]{revealInExplorer();});
    auto* copy=action(L("Copy image","Копировать изображение"),{QKeySequence::Copy},[this]{copyImage();});
    auto* copyPathAction=action(L("Copy path","Копировать путь"),{QKeySequence("Ctrl+Shift+C")},[this]{copyPath();});
    action({}, {QKeySequence(Qt::Key_Left),QKeySequence(Qt::Key_PageUp),QKeySequence(Qt::Key_Backspace)},[this]{step(-1);});
    action({}, {QKeySequence(Qt::Key_Right),QKeySequence(Qt::Key_PageDown),QKeySequence(Qt::Key_Space)},[this]{step(1);});
    action({}, {QKeySequence(Qt::Key_Home)},[this]{if(!m_files.isEmpty()){m_lastStep=1;showIndex(0);}});
    action({}, {QKeySequence(Qt::Key_End)},[this]{if(!m_files.isEmpty()){m_lastStep=-1;showIndex(int(m_files.size())-1);}});
    action({}, {QKeySequence(Qt::Key_F)},[this]{fitView();});
    action({}, {QKeySequence("Ctrl+0")},[this]{setViewZoom(1.0);});
    action({}, {QKeySequence("Ctrl+="),QKeySequence("Ctrl++"),QKeySequence(Qt::Key_Plus)},[this]{setViewZoom(viewZoom()*1.25);});
    action({}, {QKeySequence("Ctrl+-"),QKeySequence(Qt::Key_Minus)},[this]{setViewZoom(viewZoom()/1.25);});
    action({}, {QKeySequence(Qt::Key_F5)},[this]{reloadFolder();});
    action({}, {QKeySequence(Qt::Key_Escape)},[this]{if(isFullScreen())toggleFullScreen();else if(m_cleanView)setCleanView(false);else close();});
    m_fullScreenAction=action(L("Full screen","Полный экран"),{QKeySequence(Qt::Key_F11),QKeySequence(Qt::Key_Return)},[this]{toggleFullScreen();});
    auto* cleanView=action(L("Hide panels — image only","Скрыть панели — только изображение"),{QKeySequence(Qt::Key_Tab)},[this]{setCleanView(!m_cleanView);});
    auto* screenshot=action(L("Region screenshot (PromptModifier)","Скриншот области (PromptModifier)"),{},[this]{sendCommand(ImageBridge::ActionScreenshot);});
    auto* clipboardHub=action(L("Clipboard HUB (PromptModifier)","Центр буфера обмена (PromptModifier)"),{},[this]{sendCommand(ImageBridge::ActionClipboardHub);});
    m_filmstripAction=action(L("Thumbnail strip","Лента миниатюр"),{QKeySequence(Qt::Key_T)},[this](bool on){setFilmstripVisible(on);});
    m_filmstripAction->setCheckable(true);m_filmstripAction->setChecked(m_filmstripVisible);
    QList<QAction*> sends;
    const QString targets[]={ImageBridge::TargetImageViewer,ImageBridge::TargetImageInput,ImageBridge::TargetImageEditor};
    for(int i=0;i<3;++i)
        sends<<action(L("Send to canvas as ","Отправить на холст как ")+targetTitle(targets[i]),{QKeySequence(QString("Ctrl+%1").arg(i+1))},[this,target=targets[i]]{sendToPromptModifier(target);});
    auto* sendFolder=action(L("Send whole folder to Image Input","Отправить всю папку в Image Input"),{QKeySequence("Ctrl+Shift+2")},
                            [this]{sendToPromptModifier(ImageBridge::TargetImageInput,true);});

    auto* menu=findChild<QToolButton*>("moreButton")->menu();
    menu->addActions({open,reveal,copy,copyPathAction});
    menu->addSeparator();
    menu->addActions({m_filmstripAction,cleanView,m_fullScreenAction});
    auto* sortMenu=menu->addMenu(L("Sort","Сортировка"));
    sortMenu->addActions(m_sortFieldActions);
    sortMenu->addSeparator();
    sortMenu->addActions({m_sortAscendingAction,m_sortDescendingAction});
    menu->addSeparator();
    menu->addActions({screenshot,clipboardHub});
    menu->addSeparator();
    menu->addActions(sends);
    menu->addAction(sendFolder);
    menu->addSeparator();
    auto* explorer=menu->addMenu(L("Explorer integration","Интеграция с проводником"));
    explorer->addAction(L("Register / refresh file icons","Зарегистрировать / обновить иконки файлов"),this,&ImageViewerWindow::registerInExplorer);
    explorer->addAction(L("Choose as default app...","Сделать приложением по умолчанию..."),this,[]{FileAssociations::openDefaultAppsSettings();});
    explorer->addAction(L("Remove registration","Удалить регистрацию"),this,&ImageViewerWindow::unregisterFromExplorer);
    m_canvas->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_canvas,&QWidget::customContextMenuRequested,this,[this,sends,sendFolder,copy,copyPathAction,reveal](QPoint position) {
        if(m_files.isEmpty())return;
        QMenu context(this);
        context.addActions(sends);context.addAction(sendFolder);context.addSeparator();
        context.addActions({copy,copyPathAction,reveal});
        context.exec(m_canvas->mapToGlobal(position));
    });
}

void ImageViewerWindow::openPath(const QString& path,bool fromShell) {
    const QFileInfo info(path);
    if(fromShell&&info.exists()) {
        // Explorer's order for the folder wins; otherwise the user's last choice (Name ascending by default).
        const auto settings=viewerSettings();
        SortOrder order{SortField(std::clamp(settings.value("sort/field",0).toInt(),0,2)),settings.value("sort/descending",false).toBool()};
        if(const auto explorer=explorerSortOrder(info.isDir()?info.absoluteFilePath():info.absolutePath()))order=*explorer;
        m_sort=order;
        updateSortControls();
    }
    if(info.isDir())setFolder(info.absoluteFilePath(),{});
    else if(info.isFile())setFolder(info.absolutePath(),info.absoluteFilePath());
    else showStatus(L("File not found: ","Файл не найден: ")+QDir::toNativeSeparators(path),8000);
}

void ImageViewerWindow::setFolder(const QString& folder,const QString& select) {
    if(!m_folder.isEmpty())m_watcher.removePath(m_folder);
    m_folder=folder;
    m_watcher.addPath(folder);
    m_files=listFolderImages(folder,m_sort);
    int index=0;
    if(!select.isEmpty()) {
        const auto found=std::find_if(m_files.cbegin(),m_files.cend(),[&](const QString& file){return file.compare(select,Qt::CaseInsensitive)==0;});
        if(found!=m_files.cend())index=int(found-m_files.cbegin());
        else {
            // Hidden files and unusual extensions are still shown when opened explicitly.
            const auto position=std::lower_bound(m_files.begin(),m_files.end(),select,[this](const QString& a,const QString& b) {
                return sortsBefore(a,b,m_sort);
            });
            index=int(position-m_files.begin());m_files.insert(index,select);
        }
    }
    rebuildFilmstrip();
    m_index=-1;
    showIndex(m_files.isEmpty()?-1:index);
    if(m_files.isEmpty())showStatus(L("No images or GLB files in this folder","В папке нет изображений или GLB"));
}

void ImageViewerWindow::setSortOrder(SortOrder order,bool persist) {
    if(persist) {
        auto settings=viewerSettings();
        settings.setValue("sort/field",int(order.field));
        settings.setValue("sort/descending",order.descending);
    }
    const bool changed=!(order==m_sort);
    m_sort=order;
    updateSortControls();
    if(!changed||m_files.isEmpty())return;
    const auto current=currentPath();
    sortImages(m_files,m_sort);
    rebuildFilmstrip();
    m_index=-1;
    showIndex(std::max(0,int(m_files.indexOf(current))));
}

void ImageViewerWindow::updateSortControls() {
    if(const int field=int(m_sort.field);field<m_sortFieldActions.size())m_sortFieldActions[field]->setChecked(true);
    (m_sort.descending?m_sortDescendingAction:m_sortAscendingAction)->setChecked(true);
    m_sortDirectionButton->setText(m_sort.descending?QString::fromUtf8("↓"):QString::fromUtf8("↑"));
    m_sortDirectionButton->setToolTip(m_sort.descending?L("Descending — click for ascending","По убыванию — нажмите для возрастания")
                                                       :L("Ascending — click for descending","По возрастанию — нажмите для убывания"));
}

void ImageViewerWindow::openFromAnotherInstance(const QString& path) {
    if(!path.isEmpty())openPath(path,true);
#ifdef _WIN32
    const HWND hwnd=reinterpret_cast<HWND>(winId());
    // SW_RESTORE brings a minimized window back to its previous normal or maximized state.
    if(IsIconic(hwnd))ShowWindow(hwnd,SW_RESTORE);
    show();raise();activateWindow();
    SetForegroundWindow(hwnd);
#else
    if(isMinimized())setWindowState(windowState()&~Qt::WindowMinimized);
    show();raise();activateWindow();
#endif
}

void ImageViewerWindow::rebuildFilmstrip() {
    const QSignalBlocker block(m_filmstrip);
    m_filmstrip->clear();m_rows.clear();
    const QIcon placeholder(UI::VectorIcons::getPixmap(UI::IconType::Image,ThumbSize/2,"#2b3e55"));
    for(int i=0;i<m_files.size();++i) {
        auto* item=new QListWidgetItem(placeholder,{},m_filmstrip);
        item->setData(PathRole,m_files[i]);item->setToolTip(QFileInfo(m_files[i]).fileName());
        if (isModelFile(m_files[i])) {
            item->setText("GLB");
            item->setData(ThumbRequestedRole,true);
        }
        item->setSizeHint(m_filmstrip->gridSize());
        m_rows.insert(m_files[i],i);
    }
}

QString ImageViewerWindow::currentPath() const {
    return m_index>=0&&m_index<m_files.size()?m_files[m_index]:QString();
}

void ImageViewerWindow::showIndex(int index) {
    if(m_files.isEmpty()||index<0) {
        m_index=-1;m_image={};m_error.clear();m_canvas->setImage({});m_modelViewport->setSource({});m_stack->setCurrentIndex(0);updateInfo();return;
    }
    m_index=std::clamp(index,0,int(m_files.size())-1);
    {
        const QSignalBlocker block(m_filmstrip);
        m_filmstrip->setCurrentRow(m_index);
    }
    m_filmstrip->scrollToItem(m_filmstrip->item(m_index),QAbstractItemView::PositionAtCenter);
    const auto path=currentPath();
    if (isModelFile(path)) {
        m_image = {};
        m_error.clear();
        m_canvas->setImage({});
        m_modelViewport->setSource(path);
        m_stack->setCurrentWidget(m_modelViewport);
        updateZoom(m_modelViewport->zoom());
        updateInfo();
        m_thumbnailTimer.start();
        return;
    }
    m_modelViewport->setSource({});
    m_stack->setCurrentWidget(m_canvas);
    if(const auto cached=m_decoder.cached(path);!cached.isNull())applyImage(cached,{});
    else {
        // Keep the previous picture on screen until the new one is decoded: no flash.
        m_image={};m_error.clear();
        m_decoder.request(path);
    }
    updateInfo();
    prefetch();
    m_thumbnailTimer.start();
}

void ImageViewerWindow::step(int delta) {
    const int count=int(m_files.size());
    if(count==0)return;
    m_lastStep=delta<0?-1:1;
    showIndex(((m_index+delta)%count+count)%count);
}

void ImageViewerWindow::prefetch() {
    const int count=int(m_files.size());
    if(count==0||m_index<0)return;
    QStringList keep{currentPath()};
    for(const int offset:{m_lastStep,-m_lastStep,2*m_lastStep}) {
        const auto path=m_files[((m_index+offset)%count+count)%count];
        if(!keep.contains(path) && !isModelFile(path)){keep<<path;m_decoder.request(path);}
    }
    m_decoder.retain(keep);
}

void ImageViewerWindow::applyImage(const QImage& image,const QString& error) {
    m_image=image;m_error=error;
    m_canvas->setImage(image, UI::ImageViewerCanvas::FitMode::ActualSizeOrFit);
    if(image.isNull())showStatus(L("Cannot open image: ","Не удалось открыть изображение: ")+error,8000);
    updateInfo();
}

void ImageViewerWindow::requestVisibleThumbnails() {
    const int count=int(m_files.size());
    if(!m_filmstripVisible||count==0)return;
    const int cell=m_filmstrip->gridSize().width();
    const int scroll=m_filmstrip->horizontalScrollBar()->value();
    const int first=std::max(0,scroll/cell-6);
    const int last=std::min(count-1,(scroll+m_filmstrip->viewport()->width())/cell+6);
    const int size=qRound(ThumbSize*devicePixelRatioF());
    for(int i=first;i<=last;++i) {
        auto* item=m_filmstrip->item(i);
        if(!item||item->data(ThumbRequestedRole).toBool())continue;
        item->setData(ThumbRequestedRole,true);
        m_decoder.requestThumbnail(m_files[i],size);
    }
}

double ImageViewerWindow::viewZoom() const {
    return isModelFile(currentPath()) ? m_modelViewport->zoom() : m_canvas->zoom();
}

void ImageViewerWindow::setViewZoom(double zoom) {
    if (isModelFile(currentPath())) m_modelViewport->setZoom(zoom);
    else m_canvas->zoomFromImageCenter(zoom);
}

void ImageViewerWindow::fitView() {
    if (isModelFile(currentPath())) m_modelViewport->resetView();
    else m_canvas->fit();
}

void ImageViewerWindow::updateZoom(double zoom) {
    const QSignalBlocker block(m_zoomSlider);
    m_zoomSlider->setValue(sliderFromZoom(zoom));
    m_zoomLabel->setText(QString::number(zoom*100,'f',zoom<0.1?1:0)+"%");
}

void ImageViewerWindow::updateInfo() {
    const auto path=currentPath();
    const QFileInfo file(path);
    setWindowTitle(path.isEmpty()?QString("PromptModifier Image Viewer"):file.fileName()+" — PromptModifier Image Viewer");
    setWindowFilePath(path);
    m_titleBar->setFileName(path.isEmpty()?QString():file.fileName());
    m_indexLabel->setText(m_files.isEmpty()?QString("0 / 0"):QString("%1 / %2").arg(m_index+1).arg(m_files.size()));
    // A crowded toolbar must not squeeze the counter of a large folder.
    m_indexLabel->setMinimumWidth(std::max(64,m_indexLabel->sizeHint().width()));
    m_dimensionsLabel->setText(isModelFile(path) ? QString("GLB") : m_image.isNull()?QString():QString("%1 × %2 px").arg(m_image.width()).arg(m_image.height()));
    m_sizeLabel->setText(path.isEmpty()?QString():QLocale().formattedDataSize(file.size(),1,QLocale::DataSizeTraditionalFormat));
    for(auto* send:m_sendButtons)send->setEnabled(!path.isEmpty()&&!isModelFile(path)&&!m_bridge.busy());
}

void ImageViewerWindow::reloadFolder() {
    if(m_folder.isEmpty())return;
    const auto current=currentPath();
    auto files=listFolderImages(m_folder,m_sort);
    if(!current.isEmpty()&&QFileInfo::exists(current)&&!files.contains(current)) {
        // Keep an explicitly opened hidden/unsupported file in the list.
        files.insert(std::min<qsizetype>(std::max(0,m_index),files.size()),current);
    }
    if(files==m_files) {
        // Same names: the current file may still have been rewritten by an editor.
        if (isModelFile(current)) m_modelViewport->setSource(current, true);
        else if(!current.isEmpty()&&m_decoder.cached(current).isNull())m_decoder.request(current);
        return;
    }
    int index=int(files.indexOf(current));
    if(index<0)index=std::min(std::max(0,m_index),int(files.size())-1);
    m_files=files;
    rebuildFilmstrip();
    m_index=-1;
    showIndex(m_files.isEmpty()?-1:index);
}

void ImageViewerWindow::sendToPromptModifier(const QString& target,bool wholeFolder) {
    if(m_files.isEmpty()||m_bridge.busy()||isModelFile(currentPath()))return;
    auto files = wholeFolder ? m_files : QStringList{currentPath()};
    files.removeIf([](const QString& path) { return isModelFile(path); });
    const ImageBridge::Request request{target,files.mid(0,ImageBridge::MaxFiles)};
    setSending(true);
    showStatus(L("Sending to PromptModifier...","Отправка в PromptModifier..."),0);
    m_bridge.send(request,[this,title=targetTitle(target)](const PromptModifierBridgeClient::Result& result) {
        setSending(false);
        if(!result.ok){showStatus(L("Not sent: ","Не отправлено: ")+result.error,10000);return;}
        if(result.queued)showStatus(L("PromptModifier is starting: %1 image(s) will appear on the canvas once the workspace is open",
                                      "PromptModifier запускается: изображений — %1, они появятся на холсте после открытия рабочей области").arg(result.count),10000);
        else showStatus(L("Sent to PromptModifier as %2: %1 image(s)","Отправлено в PromptModifier как %2: изображений — %1").arg(result.count).arg(title),6000);
    });
}

void ImageViewerWindow::setSending(bool sending) {
    for(auto* send:m_sendButtons)send->setEnabled(!sending&&!m_files.isEmpty()&&!isModelFile(currentPath()));
    if(sending)QApplication::setOverrideCursor(Qt::BusyCursor);else QApplication::restoreOverrideCursor();
}

void ImageViewerWindow::sendCommand(const QString& action) {
    if(m_bridge.busy())return;
    const bool screenshot=action==ImageBridge::ActionScreenshot;
    showStatus(screenshot?L("Starting a screenshot in PromptModifier...","Запуск скриншота в PromptModifier...")
                         :L("Opening the clipboard hub in PromptModifier...","Открытие центра буфера обмена в PromptModifier..."),0);
    m_bridge.send(ImageBridge::commandRequest(action),[this,screenshot](const PromptModifierBridgeClient::Result& result) {
        if(!result.ok){showStatus(L("PromptModifier is unavailable: ","PromptModifier недоступен: ")+result.error,10000);return;}
        if(result.queued)showStatus(L("PromptModifier is starting: the command runs once the workspace is open",
                                      "PromptModifier запускается: команда выполнится после открытия рабочей области"),10000);
        else showStatus(screenshot?L("Select an area on screen","Выделите область на экране")
                                  :L("Clipboard hub opened","Центр буфера обмена открыт"),4000);
    });
}

// Single source of truth for the chrome: full screen hides everything, clean view keeps the caption.
void ImageViewerWindow::applyPanelVisibility() {
    const bool full=isFullScreen();
    m_header->setVisible(!full);
    m_toolbar->setVisible(!m_cleanView);
    setFilmstripOverlay(full);
    if(!full)m_filmstrip->setVisible(m_filmstripVisible&&!m_cleanView);
    statusBar()->setVisible(!m_cleanView&&!full);
    updateRegistrationBanner();
    m_titleBar->setWindowStates(isMaximized(),m_pinned,m_cleanView);
}

void ImageViewerWindow::toggleFullScreen() {
    if(isFullScreen()) {
        if(m_wasMaximized)showMaximized();else showNormal();
    } else {
        m_wasMaximized=isMaximized();
        showFullScreen();
    }
    applyPanelVisibility();
}

void ImageViewerWindow::toggleMaximized() {
    if(isMaximized()||isFullScreen())showNormal();else showMaximized();
    applyPanelVisibility();
}

void ImageViewerWindow::setFilmstripOverlay(bool overlay) {
    if(m_filmstripOverlay==overlay)return;
    m_filmstripOverlay=overlay;m_stripShown=false;
    m_stripAnimation->stop();
    auto* layout=static_cast<QVBoxLayout*>(centralWidget()->layout());
    if(overlay) {
        layout->removeWidget(m_filmstrip);
        m_filmstrip->hide();
        m_revealTimer.start();
    } else {
        m_revealTimer.stop();
        layout->insertWidget(layout->indexOf(m_stack)+1,m_filmstrip);
    }
    m_filmstrip->setProperty("overlay",overlay);
    m_filmstrip->style()->unpolish(m_filmstrip);m_filmstrip->style()->polish(m_filmstrip);
}

void ImageViewerWindow::revealFilmstrip(bool show) {
    if(!m_filmstripOverlay||m_files.isEmpty()||show==m_stripShown)return;
    m_stripShown=show;
    auto* central=centralWidget();
    const QPoint hidden(0,central->height()),shown(0,central->height()-m_filmstrip->height());
    m_stripAnimation->stop();
    if(show) {
        if(!m_filmstrip->isVisible())m_filmstrip->move(hidden);
        m_filmstrip->resize(central->width(),m_filmstrip->height());
        m_filmstrip->show();m_filmstrip->raise();
        if(m_index>=0)m_filmstrip->scrollToItem(m_filmstrip->item(m_index),QAbstractItemView::PositionAtCenter);
        m_thumbnailTimer.start();
    }
    m_stripAnimation->setEasingCurve(show?QEasingCurve::OutCubic:QEasingCurve::InCubic);
    m_stripAnimation->setStartValue(m_filmstrip->pos());
    m_stripAnimation->setEndValue(show?shown:hidden);
    m_stripAnimation->start();
}

void ImageViewerWindow::updateFilmstripReveal() {
    auto* central=centralWidget();
    const QPoint cursor=central->mapFromGlobal(QCursor::pos());
    const bool inside=central->rect().contains(cursor);
    // A thin trigger zone opens the strip; once open it stays while the cursor is over it.
    const int trigger=m_stripShown?m_filmstrip->height()+24:36;
    revealFilmstrip(inside&&isActiveWindow()&&cursor.y()>=central->height()-trigger);
    if(m_stripShown&&m_stripAnimation->state()!=QAbstractAnimation::Running&&m_filmstrip->width()!=central->width())
        m_filmstrip->setGeometry(0,central->height()-m_filmstrip->height(),central->width(),m_filmstrip->height());
}

void ImageViewerWindow::setCleanView(bool clean) {
    m_cleanView=clean;
    applyPanelVisibility();
    if(clean)showStatus({});
}

void ImageViewerWindow::setPinned(bool pinned) {
    if(UI::WindowPin::apply(this,pinned))m_pinned=pinned;
    m_titleBar->setWindowStates(isMaximized(),m_pinned,m_cleanView);
}

// Same presets and screen-half stepping as PromptModifier's window controls.
void ImageViewerWindow::cycleWindowSize() {
    const QSize sizes[]={QSize(1024,768),QSize(1920,1080),QSize(960,1080)};
    const int index=m_sizePreset%3;
    m_sizePreset=(index+1)%3;
    if(isMaximized()||isFullScreen()||isMinimized())showNormal();
    if(auto* target=screen()) {
        const auto area=target->availableGeometry();
        resize(sizes[index].boundedTo(area.size()));
        move(area.x()+std::max(0,(area.width()-width())/2),area.y()+std::max(0,(area.height()-height())/2));
    } else resize(sizes[index]);
    applyPanelVisibility();
}

void ImageViewerWindow::stepWindowPlacement(int direction) {
    auto screens=QGuiApplication::screens();
    if(screens.isEmpty())return;
    std::sort(screens.begin(),screens.end(),[](QScreen* a,QScreen* b) {
        const auto ga=a->geometry(),gb=b->geometry();
        return ga.x()!=gb.x()?ga.x()<gb.x():ga.y()<gb.y();
    });
    QList<QRect> halves;
    int currentScreen=0;
    for(auto* display:screens) {
        if(display==screen())currentScreen=int(halves.size())/2;
        const auto area=display->availableGeometry();
        const int leftWidth=area.width()/2;
        halves.append(QRect(area.x(),area.y(),leftWidth,area.height()));
        halves.append(QRect(area.x()+leftWidth,area.y(),area.width()-leftWidth,area.height()));
    }
    int index=(!isMaximized()&&!isFullScreen())?int(halves.indexOf(geometry())):-1;
    index=index<0?currentScreen*2+(direction>0?1:0):(index+direction+int(halves.size()))%int(halves.size());
    if(isMaximized()||isFullScreen()||isMinimized())showNormal();
    setGeometry(halves[index]);
    applyPanelVisibility();
}

void ImageViewerWindow::setFilmstripVisible(bool visible) {
    m_filmstripVisible=visible;
    if(m_filmstripAction)m_filmstripAction->setChecked(visible);
    if(m_titleBar)applyPanelVisibility();
    if(visible){m_thumbnailTimer.start();if(m_index>=0)m_filmstrip->scrollToItem(m_filmstrip->item(m_index),QAbstractItemView::PositionAtCenter);}
}

void ImageViewerWindow::copyImage() {
    if(m_image.isNull())return;
    auto* mime=new QMimeData;
    mime->setImageData(m_image);
    mime->setUrls({QUrl::fromLocalFile(currentPath())});
    QApplication::clipboard()->setMimeData(mime);
    showStatus(L("Image copied","Изображение скопировано"),2500);
}

void ImageViewerWindow::copyPath() {
    if(currentPath().isEmpty())return;
    QApplication::clipboard()->setText(QDir::toNativeSeparators(currentPath()));
    showStatus(L("Path copied","Путь скопирован"),2500);
}

void ImageViewerWindow::revealInExplorer() {
    if(currentPath().isEmpty())return;
#ifdef _WIN32
    const auto native=QDir::toNativeSeparators(currentPath()).toStdWString();
    if(auto* item=ILCreateFromPathW(native.c_str())) {
        SHOpenFolderAndSelectItems(item,0,nullptr,0);
        ILFree(item);
    }
#endif
}

void ImageViewerWindow::openFileDialog() {
    QStringList patterns;for(const auto& extension:associatedExtensions())patterns<<"*."+extension;
    const auto file=QFileDialog::getOpenFileName(this,L("Open image","Открыть изображение"),m_folder,
        L("Images and GLB","Изображения и GLB")+" ("+patterns.join(' ')+" *.glb);;"+L("All files","Все файлы")+" (*.*)");
    if(!file.isEmpty())openPath(file);
}

void ImageViewerWindow::registerInExplorer() {
    QString error;
    const bool wasRegistered=FileAssociations::isRegistered(QCoreApplication::applicationFilePath());
    if(!FileAssociations::registerViewer(QCoreApplication::applicationFilePath(),&error)) {
        QMessageBox::warning(this,L("Registration failed","Ошибка регистрации"),error);return;
    }
    updateRegistrationBanner();
    if(wasRegistered) {  // re-registering only refreshes the entries and file icons
        showStatus(L("Registration and file icons refreshed","Регистрация и иконки файлов обновлены"));return;
    }
    const auto answer=QMessageBox::question(this,"PromptModifier Image Viewer",
        L("PromptModifier Image Viewer is now listed in Explorer's \"Open with\" menu for images.\n\nOpen Windows settings to make it the default image viewer?",
          "PromptModifier Image Viewer добавлен в меню проводника «Открыть с помощью» для изображений.\n\nОткрыть параметры Windows, чтобы сделать его просмотрщиком по умолчанию?"));
    if(answer==QMessageBox::Yes)FileAssociations::openDefaultAppsSettings();
}

void ImageViewerWindow::unregisterFromExplorer() {
    QString error;
    if(FileAssociations::unregisterViewer(&error))showStatus(L("Explorer registration removed","Регистрация в проводнике удалена"));
    else QMessageBox::warning(this,L("Registration","Регистрация"),error);
    updateRegistrationBanner();
}

void ImageViewerWindow::updateRegistrationBanner() {
    const bool show=!isFullScreen()&&!m_cleanView&&!viewerSettings().value("explorer/banner_dismissed",false).toBool()
        &&!FileAssociations::isRegistered(QCoreApplication::applicationFilePath());
    m_banner->setVisible(show);
}

void ImageViewerWindow::showStatus(const QString& message,int timeout) {
    statusBar()->showMessage(message,timeout);
}

void ImageViewerWindow::closeEvent(QCloseEvent* event) {
    auto settings=viewerSettings();
    if(isFullScreen())showNormal();
    settings.setValue("window/geometry",saveGeometry());
    settings.setValue("window/filmstrip",m_filmstripVisible);
    settings.setValue("window/pinned",m_pinned);
    QMainWindow::closeEvent(event);
}

void ImageViewerWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
#ifdef _WIN32
    // Rounded corners and the PromptModifier border colour for the frameless window (Windows 11).
    const HWND hwnd=reinterpret_cast<HWND>(winId());
    const int corners=2;  // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd,33 /* DWMWA_WINDOW_CORNER_PREFERENCE */,&corners,sizeof(corners));
    const COLORREF border=RGB(0x28,0x37,0x4d);
    DwmSetWindowAttribute(hwnd,34 /* DWMWA_BORDER_COLOR */,&border,sizeof(border));
#endif
    UI::WindowPin::apply(this,m_pinned);
    applyPanelVisibility();
    m_thumbnailTimer.start();
}

void ImageViewerWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if(event->type()==QEvent::WindowStateChange&&m_titleBar)
        m_titleBar->setWindowStates(isMaximized(),m_pinned,m_cleanView);
}

bool ImageViewerWindow::nativeEvent(const QByteArray& eventType,void* message,qintptr* result) {
#ifdef _WIN32
    if(eventType=="windows_generic_MSG") {
        auto* msg=static_cast<MSG*>(message);
        if(msg->message==WM_GETMINMAXINFO) {
            auto* info=reinterpret_cast<MINMAXINFO*>(msg->lParam);
            const qreal scale=devicePixelRatioF();
            info->ptMinTrackSize.x=LONG(minimumWidth()*scale);
            info->ptMinTrackSize.y=LONG(minimumHeight()*scale);
            *result=0;return true;
        }
        // Border band: the hit test gives Windows the resize cursors over our own widgets...
        if(msg->message==WM_NCHITTEST&&!isFullScreen()&&!isMaximized()) {
            // lParam is in physical screen pixels: make it window-relative first, then scale to Qt's logical pixels.
            RECT frame{};GetWindowRect(msg->hwnd,&frame);
            const qreal scale=devicePixelRatioF();
            const QPoint local(qFloor((GET_X_LPARAM(msg->lParam)-frame.left)/scale),qFloor((GET_Y_LPARAM(msg->lParam)-frame.top)/scale));
            const int edge=12,corner=24;
            const bool nearLeft=local.x()<corner,nearRight=local.x()>=width()-corner,nearTop=local.y()<corner,nearBottom=local.y()>=height()-corner;
            const bool left=local.x()<edge,right=local.x()>=width()-edge,top=local.y()<edge,bottom=local.y()>=height()-edge;
            if((top&&nearLeft)||(left&&nearTop)){*result=HTTOPLEFT;return true;}
            if((top&&nearRight)||(right&&nearTop)){*result=HTTOPRIGHT;return true;}
            if((bottom&&nearLeft)||(left&&nearBottom)){*result=HTBOTTOMLEFT;return true;}
            if((bottom&&nearRight)||(right&&nearBottom)){*result=HTBOTTOMRIGHT;return true;}
            if(left){*result=HTLEFT;return true;}
            if(right){*result=HTRIGHT;return true;}
            if(top){*result=HTTOP;return true;}
            if(bottom){*result=HTBOTTOM;return true;}
        }
        // A popup window without WS_THICKFRAME gets no sizing arrows from DefWindowProc either.
        if(msg->message==WM_SETCURSOR&&LOWORD(msg->lParam)>=HTLEFT&&LOWORD(msg->lParam)<=HTBOTTOMRIGHT) {
            LPCWSTR shape=IDC_SIZEWE;
            switch(LOWORD(msg->lParam)) {
            case HTTOP: case HTBOTTOM: shape=IDC_SIZENS;break;
            case HTTOPLEFT: case HTBOTTOMRIGHT: shape=IDC_SIZENWSE;break;
            case HTTOPRIGHT: case HTBOTTOMLEFT: shape=IDC_SIZENESW;break;
            default: break;
            }
            SetCursor(LoadCursorW(nullptr,shape));
            *result=TRUE;return true;
        }
        // ...and no sizing loop, so enter it here,
        // synchronously while the button is down (QWindow::startSystemResize posts it and loses fast drags).
        // HTLEFT..HTBOTTOMRIGHT (10..17) map onto WMSZ_LEFT..WMSZ_BOTTOMRIGHT (1..8).
        if(msg->message==WM_NCLBUTTONDOWN&&msg->wParam>=HTLEFT&&msg->wParam<=HTBOTTOMRIGHT) {
            SendMessageW(msg->hwnd,WM_SYSCOMMAND,SC_SIZE|WPARAM(msg->wParam-HTLEFT+1),msg->lParam);
            *result=0;return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType,message,result);
}

void ImageViewerWindow::dragEnterEvent(QDragEnterEvent* event) {
    if(event->source()==m_filmstrip)return;
    for(const auto& url:event->mimeData()->urls())
        if(url.isLocalFile()){event->setDropAction(Qt::CopyAction);event->accept();return;}
}

void ImageViewerWindow::dropEvent(QDropEvent* event) {
    for(const auto& url:event->mimeData()->urls())
        if(url.isLocalFile()){openPath(url.toLocalFile());event->setDropAction(Qt::CopyAction);event->accept();return;}
}

bool ImageViewerWindow::isDragArea(QWidget* area,QPoint local) const {
    if(area==m_titleBar)return m_titleBar->isCaption(local);
    // Toolbar: free space between controls and passive labels/separators, never a control.
    const auto* child=area->childAt(local);
    return !child||qobject_cast<const QLabel*>(child)||child->objectName()=="toolbarSeparator";
}

bool ImageViewerWindow::handleWindowDrag(QWidget* area,QEvent* event) {
    if(isFullScreen())return false;
    switch(event->type()) {
    case QEvent::MouseButtonPress: {
        auto* mouse=static_cast<QMouseEvent*>(event);
        if(mouse->button()!=Qt::LeftButton||!isDragArea(area,mouse->position().toPoint()))return false;
        m_dragArmed=true;m_dragPressGlobal=mouse->globalPosition().toPoint();
        return true;
    }
    case QEvent::MouseMove: {
        auto* mouse=static_cast<QMouseEvent*>(event);
        if(!m_dragArmed||!(mouse->buttons()&Qt::LeftButton))return false;
        const QPoint global=mouse->globalPosition().toPoint();
        if((global-m_dragPressGlobal).manhattanLength()<QApplication::startDragDistance())return true;
        m_dragArmed=false;
        if(isMaximized()) {
            // Like a native caption: restore under the cursor, keeping its relative spot on the bar.
            const QRect maximized=frameGeometry();
            const double ratio=std::clamp(double(m_dragPressGlobal.x()-maximized.x())/std::max(1,maximized.width()),0.0,1.0);
            const int grabY=m_dragPressGlobal.y()-maximized.y();
            // Right after showNormal() Qt still reports the maximized frame, so size from normalGeometry().
            const QSize normal=normalGeometry().isValid()?normalGeometry().size():QSize(1280,860);
            showNormal();
            setGeometry(QRect(QPoint(global.x()-qRound(ratio*normal.width()),global.y()-grabY),normal));
            applyPanelVisibility();
        } else {
            // The move loop tracks the cursor from where it is now; catch up the drag threshold first.
            move(pos()+(global-m_dragPressGlobal));
        }
#ifdef _WIN32
        // Synchronous move loop (Aero snap included); Qt's startSystemMove posts it and drops quick drags.
        ReleaseCapture();
        SendMessageW(reinterpret_cast<HWND>(winId()),WM_SYSCOMMAND,SC_MOVE|HTCAPTION,0);
#else
        if(auto* handle=windowHandle())handle->startSystemMove();
#endif
        return true;
    }
    case QEvent::MouseButtonRelease:
        if(!m_dragArmed)return false;
        m_dragArmed=false;return true;
    case QEvent::MouseButtonDblClick: {
        auto* mouse=static_cast<QMouseEvent*>(event);
        if(mouse->button()!=Qt::LeftButton||!isDragArea(area,mouse->position().toPoint()))return false;
        m_dragArmed=false;toggleMaximized();return true;
    }
    default:
        return false;
    }
}

bool ImageViewerWindow::eventFilter(QObject* object,QEvent* event) {
    if(object==m_titleBar||object==m_toolbar) {
        if(handleWindowDrag(static_cast<QWidget*>(object),event))return true;
    } else if(object==m_canvas) {
        if(event->type()==QEvent::MouseButtonDblClick&&static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton){toggleFullScreen();return true;}
        if(event->type()==QEvent::MouseButtonPress) {
            const auto button=static_cast<QMouseEvent*>(event)->button();
            if(button==Qt::BackButton){step(-1);return true;}
            if(button==Qt::ForwardButton){step(1);return true;}
        }
    } else if(object==m_filmstrip||object==m_filmstrip->viewport()||object==m_filmstrip->horizontalScrollBar()) {
        if(event->type()==QEvent::Resize&&object==m_filmstrip->viewport())m_thumbnailTimer.start();
        if(event->type()==QEvent::Wheel) {
            // Over the strip the wheel pages images: up = next, down = previous.
            const auto* wheel=static_cast<QWheelEvent*>(event);
            m_wheelAccumulator+=wheel->angleDelta().y()?wheel->angleDelta().y():wheel->angleDelta().x();
            while(m_wheelAccumulator>=120){m_wheelAccumulator-=120;step(1);}
            while(m_wheelAccumulator<=-120){m_wheelAccumulator+=120;step(-1);}
            return true;
        }
    }
    return QMainWindow::eventFilter(object,event);
}
}
