#include "ImageViewerWindow.h"
#include "FileAssociations.h"
#include "FolderImageList.h"
#include "ViewerText.h"
#include "app/ImageViewerCanvas.h"
#include "app/VectorIcons.h"
#include <QAction>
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
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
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
    QStringList mimeTypes() const override {return {"text/uri-list"};}
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        auto* mime=new QMimeData;QList<QUrl> urls;
        for(const auto* item:items)urls<<QUrl::fromLocalFile(item->data(PathRole).toString());
        mime->setUrls(urls);return mime;
    }
};

QString targetTitle(const QString& target) {
    if(target==ImageBridge::TargetImageInput)return "Image Input";
    if(target==ImageBridge::TargetImageEditor)return "Image Editor";
    return "Image Viewer";
}
QSettings viewerSettings() {return QSettings("PromptModifier2","ImageViewer");}
}

ImageViewerWindow::ImageViewerWindow(QWidget* parent):QMainWindow(parent) {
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
    const auto settings=viewerSettings();
    restoreGeometry(settings.value("window/geometry").toByteArray());
    setFilmstripVisible(settings.value("window/filmstrip",true).toBool());
    updateInfo();
    updateRegistrationBanner();
}

void ImageViewerWindow::buildUi() {
    auto* central=new QWidget(this);
    auto* layout=new QVBoxLayout(central);
    layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
    m_toolbar=buildToolbar();
    layout->addWidget(m_toolbar);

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
    m_stack->addWidget(empty);m_stack->addWidget(m_canvas);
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
    m_filmstrip->viewport()->installEventFilter(this);
    connect(m_filmstrip,&QListWidget::currentRowChanged,this,[this](int row){if(row>=0&&row!=m_index)showIndex(row);});
    connect(m_filmstrip->horizontalScrollBar(),&QScrollBar::valueChanged,this,[this]{m_thumbnailTimer.start();});
    layout->addWidget(m_filmstrip);
    setCentralWidget(central);

    m_dimensionsLabel=new QLabel(this);m_sizeLabel=new QLabel(this);
    statusBar()->addPermanentWidget(m_dimensionsLabel);
    statusBar()->addPermanentWidget(m_sizeLabel);
    statusBar()->setSizeGripEnabled(true);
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
    button(UI::IconType::Minus,L("Zoom out (Ctrl+-)","Уменьшить (Ctrl+-)"),[this]{m_canvas->zoomFromImageCenter(m_canvas->zoom()/1.25);});
    m_zoomSlider=new QSlider(Qt::Horizontal,bar);m_zoomSlider->setRange(0,1000);m_zoomSlider->setFixedWidth(130);m_zoomSlider->setFocusPolicy(Qt::NoFocus);
    connect(m_zoomSlider,&QSlider::valueChanged,this,[this](int value){m_canvas->zoomFromImageCenter(zoomFromSlider(value));});
    layout->addWidget(m_zoomSlider);
    button(UI::IconType::Plus,L("Zoom in (Ctrl++)","Увеличить (Ctrl++)"),[this]{m_canvas->zoomFromImageCenter(m_canvas->zoom()*1.25);});
    m_zoomLabel=new QLabel("100%",bar);m_zoomLabel->setObjectName("zoomLabel");m_zoomLabel->setFixedWidth(56);m_zoomLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_zoomLabel);
    auto* actual=button(UI::IconType::Search,L("Actual size (Ctrl+0)","Реальный размер (Ctrl+0)"),[this]{m_canvas->zoomFromImageCenter(1.0);},"1:1");
    actual->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button(UI::IconType::FullscreenBox,L("Fit to window (F)","Вписать в окно (F)"),[this]{m_canvas->fit();});
    separator();
    button(UI::IconType::Copy,L("Copy image (Ctrl+C)","Копировать изображение (Ctrl+C)"),[this]{copyImage();});
    button(UI::IconType::Crosshair,L("Full screen (F11)","Полный экран (F11)"),[this]{toggleFullScreen();});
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
    action({}, {QKeySequence(Qt::Key_F)},[this]{m_canvas->fit();});
    action({}, {QKeySequence("Ctrl+0")},[this]{m_canvas->zoomFromImageCenter(1.0);});
    action({}, {QKeySequence("Ctrl+="),QKeySequence("Ctrl++"),QKeySequence(Qt::Key_Plus)},[this]{m_canvas->zoomFromImageCenter(m_canvas->zoom()*1.25);});
    action({}, {QKeySequence("Ctrl+-"),QKeySequence(Qt::Key_Minus)},[this]{m_canvas->zoomFromImageCenter(m_canvas->zoom()/1.25);});
    action({}, {QKeySequence(Qt::Key_F5)},[this]{reloadFolder();});
    action({}, {QKeySequence(Qt::Key_Escape)},[this]{if(isFullScreen())toggleFullScreen();else close();});
    m_fullScreenAction=action(L("Full screen","Полный экран"),{QKeySequence(Qt::Key_F11),QKeySequence(Qt::Key_Return)},[this]{toggleFullScreen();});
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
    menu->addActions({m_filmstripAction,m_fullScreenAction});
    menu->addSeparator();
    menu->addActions(sends);
    menu->addAction(sendFolder);
    menu->addSeparator();
    auto* explorer=menu->addMenu(L("Explorer integration","Интеграция с проводником"));
    explorer->addAction(L("Register for image files","Зарегистрировать для изображений"),this,&ImageViewerWindow::registerInExplorer);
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

void ImageViewerWindow::openPath(const QString& path) {
    const QFileInfo info(path);
    if(info.isDir())setFolder(info.absoluteFilePath(),{});
    else if(info.isFile())setFolder(info.absolutePath(),info.absoluteFilePath());
    else showStatus(L("File not found: ","Файл не найден: ")+QDir::toNativeSeparators(path),8000);
}

void ImageViewerWindow::setFolder(const QString& folder,const QString& select) {
    if(!m_folder.isEmpty())m_watcher.removePath(m_folder);
    m_folder=folder;
    m_watcher.addPath(folder);
    m_files=listFolderImages(folder);
    int index=0;
    if(!select.isEmpty()) {
        const auto found=std::find_if(m_files.cbegin(),m_files.cend(),[&](const QString& file){return file.compare(select,Qt::CaseInsensitive)==0;});
        if(found!=m_files.cend())index=int(found-m_files.cbegin());
        else {
            // Hidden files and unusual extensions are still shown when opened explicitly.
            const auto position=std::lower_bound(m_files.begin(),m_files.end(),select,[](const QString& a,const QString& b) {
                return compareNatural(QFileInfo(a).fileName(),QFileInfo(b).fileName())<0;
            });
            index=int(position-m_files.begin());m_files.insert(index,select);
        }
    }
    rebuildFilmstrip();
    m_index=-1;
    showIndex(m_files.isEmpty()?-1:index);
    if(m_files.isEmpty())showStatus(L("No images in this folder","В папке нет изображений"));
}

void ImageViewerWindow::rebuildFilmstrip() {
    const QSignalBlocker block(m_filmstrip);
    m_filmstrip->clear();m_rows.clear();
    const QIcon placeholder(UI::VectorIcons::getPixmap(UI::IconType::Image,ThumbSize/2,"#2b3e55"));
    for(int i=0;i<m_files.size();++i) {
        auto* item=new QListWidgetItem(placeholder,{},m_filmstrip);
        item->setData(PathRole,m_files[i]);item->setToolTip(QFileInfo(m_files[i]).fileName());
        item->setSizeHint(m_filmstrip->gridSize());
        m_rows.insert(m_files[i],i);
    }
}

QString ImageViewerWindow::currentPath() const {
    return m_index>=0&&m_index<m_files.size()?m_files[m_index]:QString();
}

void ImageViewerWindow::showIndex(int index) {
    if(m_files.isEmpty()||index<0) {
        m_index=-1;m_image={};m_error.clear();m_canvas->setImage({});m_stack->setCurrentIndex(0);updateInfo();return;
    }
    m_index=std::clamp(index,0,int(m_files.size())-1);
    m_stack->setCurrentIndex(1);
    {
        const QSignalBlocker block(m_filmstrip);
        m_filmstrip->setCurrentRow(m_index);
    }
    m_filmstrip->scrollToItem(m_filmstrip->item(m_index),QAbstractItemView::PositionAtCenter);
    const auto path=currentPath();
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
        if(!keep.contains(path)){keep<<path;m_decoder.request(path);}
    }
    m_decoder.retain(keep);
}

void ImageViewerWindow::applyImage(const QImage& image,const QString& error) {
    m_image=image;m_error=error;
    m_canvas->setImage(image);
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
    m_indexLabel->setText(m_files.isEmpty()?QString("0 / 0"):QString("%1 / %2").arg(m_index+1).arg(m_files.size()));
    m_dimensionsLabel->setText(m_image.isNull()?QString():QString("%1 × %2 px").arg(m_image.width()).arg(m_image.height()));
    m_sizeLabel->setText(path.isEmpty()?QString():QLocale().formattedDataSize(file.size(),1,QLocale::DataSizeTraditionalFormat));
    for(auto* send:m_sendButtons)send->setEnabled(!path.isEmpty()&&!m_bridge.busy());
}

void ImageViewerWindow::reloadFolder() {
    if(m_folder.isEmpty())return;
    const auto current=currentPath();
    auto files=listFolderImages(m_folder);
    if(!current.isEmpty()&&QFileInfo::exists(current)&&!files.contains(current)) {
        // Keep an explicitly opened hidden/unsupported file in the list.
        files.insert(std::min<qsizetype>(std::max(0,m_index),files.size()),current);
    }
    if(files==m_files) {
        // Same names: the current file may still have been rewritten by an editor.
        if(!current.isEmpty()&&m_decoder.cached(current).isNull())m_decoder.request(current);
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
    if(m_files.isEmpty()||m_bridge.busy())return;
    const ImageBridge::Request request{target,wholeFolder?m_files.mid(0,ImageBridge::MaxFiles):QStringList{currentPath()}};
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
    for(auto* send:m_sendButtons)send->setEnabled(!sending&&!m_files.isEmpty());
    if(sending)QApplication::setOverrideCursor(Qt::BusyCursor);else QApplication::restoreOverrideCursor();
}

void ImageViewerWindow::toggleFullScreen() {
    if(isFullScreen()) {
        m_toolbar->show();statusBar()->show();m_filmstrip->setVisible(m_filmstripVisible);
        if(m_wasMaximized)showMaximized();else showNormal();
        updateRegistrationBanner();
    } else {
        m_wasMaximized=isMaximized();
        m_toolbar->hide();statusBar()->hide();m_filmstrip->hide();m_banner->hide();
        showFullScreen();
    }
}

void ImageViewerWindow::setFilmstripVisible(bool visible) {
    m_filmstripVisible=visible;
    m_filmstrip->setVisible(visible&&!isFullScreen());
    if(m_filmstripAction)m_filmstripAction->setChecked(visible);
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
        L("Images","Изображения")+" ("+patterns.join(' ')+");;"+L("All files","Все файлы")+" (*.*)");
    if(!file.isEmpty())openPath(file);
}

void ImageViewerWindow::registerInExplorer() {
    QString error;
    if(!FileAssociations::registerViewer(QCoreApplication::applicationFilePath(),&error)) {
        QMessageBox::warning(this,L("Registration failed","Ошибка регистрации"),error);return;
    }
    updateRegistrationBanner();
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
    const bool show=!isFullScreen()&&!viewerSettings().value("explorer/banner_dismissed",false).toBool()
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
    QMainWindow::closeEvent(event);
}

void ImageViewerWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
#ifdef _WIN32
    // Match the dark client area with a dark native caption (Windows 10 2004+).
    const BOOL dark=TRUE;
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()),20,&dark,sizeof(dark));
#endif
    m_thumbnailTimer.start();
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

bool ImageViewerWindow::eventFilter(QObject* object,QEvent* event) {
    if(object==m_canvas) {
        if(event->type()==QEvent::MouseButtonDblClick&&static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton){toggleFullScreen();return true;}
        if(event->type()==QEvent::MouseButtonPress) {
            const auto button=static_cast<QMouseEvent*>(event)->button();
            if(button==Qt::BackButton){step(-1);return true;}
            if(button==Qt::ForwardButton){step(1);return true;}
        }
    } else if(object==m_filmstrip->viewport()) {
        if(event->type()==QEvent::Resize)m_thumbnailTimer.start();
        if(event->type()==QEvent::Wheel) {
            const auto* wheel=static_cast<QWheelEvent*>(event);
            const int delta=wheel->angleDelta().y()?wheel->angleDelta().y():wheel->angleDelta().x();
            auto* bar=m_filmstrip->horizontalScrollBar();
            bar->setValue(bar->value()-delta);
            return true;
        }
    }
    return QMainWindow::eventFilter(object,event);
}
}
