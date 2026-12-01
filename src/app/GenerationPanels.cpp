#include "GenerationPanels.h"
#include "GenerationPanelCard.h"
#include "SettingsControls.h"
#include "DialogChrome.h"
#include "AppHeader.h"
#include "../services/BatchMode.h"
#include "HistoryModal.h"
#include "ImageViewerModal.h"
#include "services/GenerationStatistics.h"
#include "services/BatchImageService.h"
#include "services/Batch3DExecutionService.h"
#include "services/PreviewImageCache.h"
#include "services/FrameExport.h"
#include "services/StoragePaths.h"
#include <QTextBrowser>
#include <algorithm>
#include <QImageReader>
#include <QScrollBar>
#include <memory>
#include <QTableWidget>
#include <QHeaderView>
#include <QDateEdit>
#include <QFileDialog>
#include <QSaveFile>
#include <QJsonDocument>
#include <QClipboard>
#include <QDesktopServices>
#include <QMenu>
#include <QMessageBox>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QDrag>
#include <QMimeData>
#include <QWheelEvent>
#include <QScreen>
#include <QSettings>
#include <QFrame>
#include <QTimer>
#include <QThreadPool>
#include <QTime>
#include <QPainter>
#include <cmath>
namespace UI {
namespace {
constexpr int headerButtonSize=32;
class HistoryImageList final:public QListWidget {
public:
    using QListWidget::QListWidget;
protected:
    void startDrag(Qt::DropActions) override {
        QList<QUrl> urls;
        for(auto* item:selectedItems())for(const auto& file:item->data(Qt::UserRole+1).toStringList())
            if(QFileInfo::exists(file)&&!generationCover({file}).isEmpty())urls<<QUrl::fromLocalFile(file);
        if(urls.isEmpty())return;
        auto* mime=new QMimeData;mime->setUrls(urls);
        QDrag drag(this);drag.setMimeData(mime);drag.exec(Qt::CopyAction);
    }
};
QString summary(const QJsonArray& records){
    QMap<QString,QMap<QString,int>> groups;groups["mode"]={{"Normal",0},{"Batch API",0}};groups["category"]={{"Images",0},{"3D Models",0}};int total=0,today=0,week=0,month=0;double seconds=0;
    for(const auto& v:records){auto r=v.toObject();int n=r["units"].toInt(1);total+=n;seconds+=r["seconds"].toDouble();auto date=QDateTime::fromString(r["timestamp"].toString(),Qt::ISODateWithMs).toLocalTime().date();int age=date.daysTo(QDate::currentDate());if(age==0)today+=n;if(age>=0&&age<7)week+=n;if(age>=0&&age<28)month+=n;
        for(auto key:{"mode","category","model","aspectRatio","resolution"})groups[key][r[key].toString("Unknown")]+=n;
        groups["Daily timeline"][date.toString("yyyy-MM-dd")]+=n;
    }
    QString html=QString("<h2>Total generations: %1</h2><p>Today: <b>%2</b> &nbsp; 7 days: <b>%3</b> &nbsp; 28 days: <b>%4</b></p><p>Generation time: %5 s &nbsp; Average: %6 s / request</p>").arg(total).arg(today).arg(week).arg(month).arg(seconds,0,'f',1).arg(records.isEmpty()?0:seconds/records.size(),0,'f',1);
    const QMap<QString,QString> titles{{"mode","Generation Modes"},{"category","Images / 3D Models"},{"model","Breakdown by Model"},{"aspectRatio","Aspect Ratio"},{"resolution","Resolution"},{"Daily timeline","Daily Timeline"}};
    for(auto g=groups.begin();g!=groups.end();++g){html+="<h3>"+titles.value(g.key())+"</h3><table width='100%' cellspacing='5'>";for(auto i=g->begin();i!=g->end();++i)html+=QString("<tr><td>%1</td><td align='right'>%2 (%3%)</td></tr>").arg(i.key().toHtmlEscaped()).arg(i.value()).arg(total?100.*i.value()/total:0,0,'f',1);html+="</table>";}return html;
}
void jsonDialog(QWidget* owner,const QString& title,const QByteArray& bytes){auto* dialog=new QDialog(owner);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle(title);dialog->resize(800,620);auto* root=new QVBoxLayout(dialog);auto* text=new QTextEdit(dialog);text->setReadOnly(true);text->setPlainText(QString::fromUtf8(bytes));root->addWidget(text);installDialogChrome(dialog,root);Design::applyDialog(dialog);dialog->show();}
QStringList paths(const Services::GenerationTask& task){auto result=task.outputs;if(result.isEmpty()&&!task.output.isEmpty())result<<task.output;return result;}
void copyOriginal(const QString& path) {
    auto* app = qApp;
    QThreadPool::globalInstance()->start([app, path] {
        const QImage image(path);
        if (!image.isNull()) QMetaObject::invokeMethod(app, [image] {
            QApplication::clipboard()->setImage(image);
        }, Qt::QueuedConnection);
    });
}
void originals(QWidget* owner,const QStringList& files){while(owner->parentWidget())owner=owner->parentWidget();QStringList images;for(const auto& file:files)if(QImageReader::supportedImageFormats().contains(QFileInfo(file).suffix().toLower().toLatin1()))images<<file;if(!images.isEmpty()){auto* viewer=new ImageViewerModal(images,0,owner);viewer->setAttribute(Qt::WA_DeleteOnClose);viewer->show();}else if(!files.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(files.first()));}
QListWidget* list(QWidget* parent){auto* w = new HistoryImageList(parent);
    w->setSpacing(6);
    w->setUniformItemSizes(true);
    w->setLayoutMode(QListView::Batched);
    w->setBatchSize(64);
    w->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    w->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    w->setItemDelegate(new GenerationCardDelegate(w));
    QObject::connect(&Services::PreviewImageCache::instance(), &Services::PreviewImageCache::panelPreviewReady,
                     w, [w] { if (w->isVisible()) w->viewport()->update(); });
    const auto openMenu = [w](QListWidgetItem* item) {
        if (item && !item->data(CardId).toString().isEmpty())
            emit w->customContextMenuRequested(w->visualItemRect(item).center());
    };
    QObject::connect(w, &QListWidget::itemClicked, w, [w, openMenu](QListWidgetItem* item) {
        const auto position = w->viewport()->mapFromGlobal(QCursor::pos());
        if (GenerationCardDelegate::menuRect(w->visualItemRect(item)).contains(position)) openMenu(item);
    });
    return w;}
}
GenerationPanel::GenerationPanel(bool history,QWidget* parent):ToolPanelSurface(parent,10),m_history(history){
    m_dockParent=parent;
    m_slide.setDuration(190);m_slide.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_slide,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){m_reveal=value.toFloat();updateSlidePosition();});
    connect(&m_slide,&QVariantAnimation::finished,this,[this]{if(!m_expanded){hide();emit closed();}});
    setObjectName(history?"generationHistoryPanel":"taskQueuePanel");setProperty("glassOverlayPriority",100);setMinimumWidth(320);setStyleSheet(Design::content()+Design::buttons()+"QListWidget {background:transparent;border:0;} QListWidget::item {background:#142033;border-radius:8px;padding:10px;} QListWidget::item:selected {background:#075782;} QTabWidget::pane {border:0;background:transparent;} QTabBar::tab {padding:10px 8px;background:#101b2b;color:#95a9c2;} QTabBar::tab:selected {background:#075782;color:#e2ecfa;} QScrollArea {border:0;background:transparent;} QTextBrowser {background:transparent;border:0;}");
    auto* root=new QVBoxLayout(this);root->setContentsMargins(10,10,10,10);root->setSpacing(8);
    m_headerWidget=new QWidget(this);auto* header=new QHBoxLayout(m_headerWidget);header->setContentsMargins(0,0,0,0);
    auto* title=new QLabel(history?"Generation History":"Task Queue",m_headerWidget);title->setStyleSheet("font-weight:600;font-size:14px;");header->addWidget(title,1);
    m_crossButton=new QPushButton(history?"To Tasks":"To History",m_headerWidget);m_crossButton->setFixedHeight(headerButtonSize);
    m_crossButton->setIcon(VectorIcons::get(history?IconType::Lines:IconType::Clock,16,"#b8d2f0","#ffffff","#e3f4ff"));m_crossButton->setIconSize(QSize(16,16));connect(m_crossButton,&QPushButton::clicked,this,&GenerationPanel::switchPanelRequested);header->addWidget(m_crossButton);
    m_detachButton=new QPushButton(this);m_sideButton=new QPushButton(this);
    header->addWidget(m_detachButton);header->addWidget(m_sideButton);
    // Placement changes run after the click has been fully handled (release included).
    connect(m_detachButton,&QPushButton::clicked,this,[this]{QTimer::singleShot(80,this,[this]{if(detached())dockPanel(true);else detachPanel();});});
    connect(m_sideButton,&QPushButton::clicked,this,[this]{QTimer::singleShot(80,this,[this]{dockPanel(detached()?false:!m_left);});});updatePlacementButtons();
    auto* close=new QPushButton(this);Design::iconButton(close,IconType::WinClose,headerButtonSize);connect(close,&QPushButton::clicked,this,[this]{setExpanded(false);emit closed();});header->addWidget(close);root->addWidget(m_headerWidget);
    m_tabs=new QTabWidget(this);m_tabs->setObjectName(history?"historyPanelTabs":"queuePanelTabs");
    if(history){
        auto* page=new QWidget;auto* layout=new QVBoxLayout(page);layout->setContentsMargins(0,0,0,0);auto* tools=new QHBoxLayout;
        m_search=new QLineEdit(page);m_search->setPlaceholderText("Search prompt, model or filename");tools->addWidget(m_search,1);
        auto* select=new QPushButton("Select",page);select->setCheckable(true);tools->addWidget(select);auto* remove=new QPushButton(page);Design::iconButton(remove,IconType::TrashCan,true);tools->addWidget(remove);layout->addLayout(tools);
        auto* limits=new QHBoxLayout;limits->addWidget(new QLabel("Gallery limit",page));m_limit=new QSpinBox(page);m_limit->setRange(10,2000);QSettings settings("PromptModifier2","PromptModifierApp");m_limit->setValue(settings.value("history/gallery_limit",100).toInt());limits->addWidget(m_limit);layout->addLayout(limits);
        m_gallery=list(page);m_gallery->setObjectName("generationGallery");m_gallery->setViewMode(QListView::ListMode);m_gallery->setFlow(QListView::TopToBottom);m_gallery->setWrapping(false);m_gallery->setResizeMode(QListView::Adjust);m_gallery->setContextMenuPolicy(Qt::CustomContextMenu);layout->addWidget(m_gallery,1);m_tabs->addTab(page,"Gallery");
        connect(m_search,&QLineEdit::textChanged,this,[this]{scheduleRefresh();});connect(m_limit,&QSpinBox::valueChanged,this,[this](int n){QSettings s("PromptModifier2","PromptModifierApp");s.setValue("history/gallery_limit",n);scheduleRefresh();});
        connect(select,&QPushButton::toggled,this,[this](bool enabled){m_gallery->setSelectionMode(enabled?QAbstractItemView::ExtendedSelection:QAbstractItemView::SingleSelection);m_gallery->clearSelection();});
        connect(remove,&QPushButton::clicked,this,[this]{auto selected=m_gallery->selectedItems();if(selected.isEmpty())return;if(QMessageBox::question(this,"Remove history","Remove selected entries? Original files and statistics are retained.")!=QMessageBox::Yes)return;QStringList ids;for(auto* item:selected)ids<<item->data(Qt::UserRole).toString();for(const auto& id:ids)Services::GenerationQueue::instance().removeHistory(id);});
        connect(m_gallery,&QListWidget::customContextMenuRequested,this,&GenerationPanel::galleryMenu);connect(m_gallery,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){for(const auto& task:Services::GenerationQueue::instance().history())if(task.id==item->data(Qt::UserRole).toString()){originals(this,paths(task));break;}});
        auto* statsPage=new QWidget;auto* statsLayout=new QVBoxLayout(statsPage);auto* detailed=new QPushButton("Detailed Statistics & Filters",statsPage);detailed->setObjectName("openGenerationStatistics");connect(detailed,&QPushButton::clicked,this,&GenerationPanel::openDetailedStatistics);statsLayout->addWidget(detailed);
        auto* actions=new QHBoxLayout;auto* sync=new QPushButton("Sync history",statsPage);connect(sync,&QPushButton::clicked,this,[]{Services::GenerationStatistics::instance().synchronize(true);});actions->addWidget(sync);auto* reset=new QPushButton("Reset statistics",statsPage);connect(reset,&QPushButton::clicked,this,[this]{if(QMessageBox::question(this,"Reset statistics","Reset accumulated statistics? Generation files and gallery will remain.")==QMessageBox::Yes)Services::GenerationStatistics::instance().clear();});actions->addWidget(reset);statsLayout->addLayout(actions);
        auto* browser=new QTextBrowser(statsPage);browser->setObjectName("generationStatisticsOverview");statsLayout->addWidget(browser,1);m_tabs->addTab(statsPage,"Statistics");
        connect(&Services::GenerationStatistics::instance(),&Services::GenerationStatistics::changed,this,[this]{refresh();});
    }else{
        auto* batchMode=new SwitchSetting("Batch API Mode - 50% cost",this);batchMode->setObjectName("queueBatchMode");root->addWidget(batchMode);
        // One global Normal / Batch state shared with the app header and the generation nodes.
        batchMode->setChecked(Services::BatchMode::instance().enabled());
        connect(batchMode,&QCheckBox::toggled,this,[](bool enabled){Services::BatchMode::instance().set(enabled);});
        connect(&Services::BatchMode::instance(),&Services::BatchMode::changed,batchMode,[batchMode](bool enabled){batchMode->setChecked(enabled);});
        auto* page=new QWidget;auto* layout=new QVBoxLayout(page);layout->setContentsMargins(0,0,0,0);m_summary=new QLabel(page);m_summary->setWordWrap(true);m_summary->setObjectName("queueStatusCounts");layout->addWidget(m_summary);
        auto* filters=new QHBoxLayout;m_state=new QComboBox(page);m_state->addItems({"All","Active","Completed","Failed / Cancelled"});filters->addWidget(m_state);m_type=new QComboBox(page);m_type->addItems({"All types","Images","3D Models"});filters->addWidget(m_type);layout->addLayout(filters);
        auto* options=new QHBoxLayout;options->addWidget(new QLabel("Parallel tasks",page));auto* concurrent=new QSpinBox(page);concurrent->setRange(1,8);concurrent->setValue(Services::GenerationQueue::instance().concurrency());options->addWidget(concurrent);auto* clear=new QPushButton("Clear finished",page);options->addWidget(clear);connect(clear,&QPushButton::clicked,this,[]{Services::GenerationQueue::instance().clearFinished();});connect(concurrent,&QSpinBox::valueChanged,this,[](int n){Services::GenerationQueue::instance().setConcurrency(n);});layout->addLayout(options);
        m_queue=list(page);m_queue->setObjectName("queueTaskCards");layout->addWidget(m_queue,1);m_tabs->addTab(page,"Task Queue");auto* batchPage = new QWidget;
        auto* batchLayout = new QVBoxLayout(batchPage);
        batchLayout->setContentsMargins(0, 0, 0, 0);
        auto& batches = Services::BatchImageService::instance();
        auto* check = new QPushButton("Check server status", batchPage);
        batchLayout->addWidget(check);
        connect(check, &QPushButton::clicked, &batches, &Services::BatchImageService::syncActiveJobs);
        auto* syncMessage = new QLabel(batchPage);
        syncMessage->setWordWrap(true);
        syncMessage->setTextFormat(Qt::PlainText);
        syncMessage->hide();
        batchLayout->addWidget(syncMessage);
        connect(&batches, &Services::BatchImageService::syncStatus, syncMessage, [syncMessage](const QString& text) {
            syncMessage->setText(text);
            syncMessage->show();
        });
        m_batchDevice = new QComboBox(batchPage);
        m_batchDevice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        batchLayout->addWidget(m_batchDevice);
        auto* filtersRow = new QHBoxLayout;
        m_batchStatus = new QComboBox(batchPage);
        m_batchStatus->addItems({"Active", "Finished", "All statuses"});
        m_batchOrder = new QComboBox(batchPage);
        m_batchOrder->addItems({"Newest first", "Oldest first"});
        filtersRow->addWidget(m_batchStatus, 1);
        filtersRow->addWidget(m_batchOrder, 1);
        batchLayout->addLayout(filtersRow);
        m_clearBatch = new QPushButton("Clear finished jobs", batchPage);
        m_clearBatch->setToolTip("Remove finished jobs from the local list. Result files are kept.");
        connect(m_clearBatch, &QPushButton::clicked, &batches, &Services::BatchImageService::clearFinished);
        batchLayout->addWidget(m_clearBatch);
        m_batch = list(batchPage);
        m_batch->setObjectName("batchJobCards");
        m_batch->setSpacing(6);
        batchLayout->addWidget(m_batch, 1);
        m_tabs->addTab(batchPage, "Batch Jobs");
        connect(m_batchOrder, &QComboBox::currentIndexChanged, this, &GenerationPanel::scheduleRefresh);
        connect(m_batchDevice, &QComboBox::currentIndexChanged, this, [this] {
            QSettings("PromptModifier2", "PromptModifierApp").setValue("batch/deviceFilter", m_batchDevice->currentData());
            scheduleRefresh();
        });
        connect(m_batchStatus, &QComboBox::currentIndexChanged, this, [this] {
            QSettings("PromptModifier2", "PromptModifierApp").setValue("batch/statusFilter", m_batchStatus->currentIndex());
            });
        m_models=list(this);m_models->setObjectName("threeDModelCards");m_tabs->addTab(m_models,"3D Models");
        connect(m_state,&QComboBox::currentIndexChanged,this,&GenerationPanel::scheduleRefresh);connect(m_type,&QComboBox::currentIndexChanged,this,&GenerationPanel::scheduleRefresh);connect(m_queue,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* i){showTaskDetails(i->data(Qt::UserRole).toString());});
        m_queue->setContextMenuPolicy(Qt::CustomContextMenu);connect(m_queue,&QListWidget::customContextMenuRequested,this,[this](const QPoint& pos){auto* item=m_queue->itemAt(pos);if(!item)return;const auto id=item->data(Qt::UserRole).toString();QMenu menu(this);menu.addAction("Details",[this,id]{showTaskDetails(id);});menu.addAction("Cancel task",[id]{Services::GenerationQueue::instance().cancel(id);});
            for (const auto& task : Services::GenerationQueue::instance().tasks()) {
                if (task.id != id) continue;
                const auto files = paths(task);
                if (!files.isEmpty()) menu.addAction("View originals", [this, files] { originals(this, files); });
                menu.addAction("Copy prompt", [prompt = task.prompt] { QApplication::clipboard()->setText(prompt); });
                const auto cover = generationCover(files);
                if (!cover.isEmpty()) menu.addAction("Copy image", [cover] { copyOriginal(cover); });
                break;
            }
            menu.exec(m_queue->viewport()->mapToGlobal(pos));});
        m_batch->setContextMenuPolicy(Qt::CustomContextMenu);connect(m_batch,&QListWidget::customContextMenuRequested,this,[this](const QPoint& pos){auto* item=m_batch->itemAt(pos);if(!item)return;const auto id=item->data(Qt::UserRole).toString();for(const auto& job:Services::BatchImageService::instance().jobs())if(job.id==id){QMenu menu(this);if(!Services::BatchImageService::terminal(job.state)){menu.addAction("Check status",[id]{Services::BatchImageService::instance().checkStatus(id);})->setEnabled(!job.remoteName.isEmpty());menu.addAction("Cancel job",[id]{Services::BatchImageService::instance().cancel(id);})->setEnabled(!job.cancelRequested && job.state != "Processing results" && job.state != "Retrieving results");}if(Services::BatchImageService::terminal(job.state))menu.addAction("Remove finished job",[id]{Services::BatchImageService::instance().removeFinished(id);});QStringList outputs;QByteArray jsonl;for(const auto& frame:job.items){if(!frame.output.isEmpty())outputs<<frame.output;jsonl+=QJsonDocument(QJsonObject{{"key",frame.key},{"request",frame.request.recipe()},{"output",frame.output},{"error",frame.error}}).toJson(QJsonDocument::Compact)+'\n';}
            menu.addAction("View originals",[this,outputs]{originals(this,outputs);});menu.addAction("Inspect JSONL",[this,jsonl]{jsonDialog(this,"Batch requests and results",jsonl);});menu.addAction("Export JSONL...",[this,jsonl]{auto path=QFileDialog::getSaveFileName(this,"Export JSONL",{},"JSONL (*.jsonl)");if(path.isEmpty())return;QSaveFile file(path);if(file.open(QIODevice::WriteOnly)&&file.write(jsonl)==jsonl.size())file.commit();});menu.addAction("Export originals ZIP...",[this,outputs]{auto path=QFileDialog::getSaveFileName(this,"Export ZIP",{},"ZIP (*.zip)");if(path.isEmpty())return;QVector<Services::ExportFrame> frames;for(int i=0;i<outputs.size();++i)frames.push_back({i+1,outputs[i]});auto result=Services::exportFramesZip(frames,path);if(!result.error.isEmpty())QMessageBox::warning(this,"Export",result.error);});menu.exec(m_batch->viewport()->mapToGlobal(pos));break;}});
        connect(m_batch,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem*){QMetaObject::invokeMethod(m_batch,"customContextMenuRequested",Q_ARG(QPoint,m_batch->visualItemRect(m_batch->currentItem()).center()));});
        m_models->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_models,&QListWidget::customContextMenuRequested,this,[this](const QPoint& position){
            auto* item=m_models->itemAt(position);if(!item)return;const QString checkpoint=item->data(Qt::UserRole+1).toString();const QString id=item->data(Qt::UserRole).toString();QMenu menu(this);
            if(checkpoint.isEmpty()){
                menu.addAction("Task details",[this,id]{showTaskDetails(id);});menu.addAction("Cancel task",[id]{Services::GenerationQueue::instance().cancel(id);});
                for(const auto& task:Services::GenerationQueue::instance().tasks())if(task.id==id){const auto files=paths(task);menu.addAction("Open model / preview",[this,files]{originals(this,files);});}
            }else{
                QFile file(checkpoint);if(file.open(QIODevice::ReadOnly)){
                    const auto bytes=file.readAll();menu.addAction("Pack details",[this,bytes]{jsonDialog(this,"3D batch packs",bytes);});
                    const auto packs=QJsonDocument::fromJson(bytes).object()["state"].toObject()["packs"].toArray();
                    for(const auto& v:packs){const auto pack=v.toObject();auto* outputs=menu.addMenu(pack["name"].toString(pack["id"].toString()));for(auto key:{"modelUrl","renderedImageUrl","thumbnailUrl"}){const auto url=pack[key].toString();if(!url.isEmpty())outputs->addAction(QString("Open %1").arg(key),[url]{QDesktopServices::openUrl(QUrl::fromUserInput(url));});}}
                    menu.addAction("Open checkpoint folder",[checkpoint]{QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(checkpoint).absolutePath()));});
                    if(Services::Batch3DExecutionService::instance().isRunning())menu.addAction("Cancel active 3D batch",[]{Services::Batch3DExecutionService::instance().cancelBatch();});
                }
            }
            menu.exec(m_models->viewport()->mapToGlobal(position));
        });
        connect(m_models,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){const auto path=item->data(Qt::UserRole+1).toString();if(!path.isEmpty()){QFile file(path);if(file.open(QIODevice::ReadOnly))jsonDialog(this,"3D batch checkpoint",file.readAll());}else showTaskDetails(item->data(Qt::UserRole).toString());});
        connect(&batches, &Services::BatchImageService::changed, this, &GenerationPanel::refreshBatchJobs);
        refreshBatchJobs();
        connect(&Services::Batch3DExecutionService::instance(),&Services::Batch3DExecutionService::batchProgressChanged,this,[this]{m_checkpointScanDirty = true; scheduleRefresh();});
    }
    if(m_gallery){m_gallery->setDragEnabled(true);m_gallery->setDragDropMode(QAbstractItemView::DragOnly);}
    root->addWidget(m_tabs, 1);
    connect(&Services::GenerationQueue::instance(), &Services::GenerationQueue::changed,
            this, &GenerationPanel::scheduleRefresh);
    connect(m_tabs, &QTabWidget::currentChanged, this, &GenerationPanel::scheduleRefresh);
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(24);
    connect(&m_refresh, &QTimer::timeout, this, &GenerationPanel::refresh);
    applyHandCursors();
    hide();
}
void GenerationPanel::updatePlacementButtons(){
    Design::iconButton(m_detachButton,detached()?IconType::ChevronLeft:IconType::WinRestore,headerButtonSize);
    m_detachButton->setToolTip(detached()?"Dock left":"Detach window");
    Design::iconButton(m_sideButton,detached()||m_left?IconType::ChevronRight:IconType::ChevronLeft,headerButtonSize);
    m_sideButton->setToolTip(detached()||m_left?"Dock right":"Dock left");
    // Detached title bar buttons follow the window header size, not the docked panel size.
    if(detached())for(auto* button:{m_detachButton,m_sideButton})HeaderAppearance::button(button);
}
void GenerationPanel::detachPanel(){
    if(detached()||!m_dockParent)return;
    m_slide.stop();m_reveal=1;
    auto* owner=m_dockParent->window();
    // An independent top-level window: owned dialogs of the main window were not receiving mouse input here
    // (no drag, no clicks), so it has no owner/transient parent and is never modal. The title bar moves it by hand.
    auto* dialog=new QDialog(nullptr,Qt::Window);dialog->setWindowTitle(m_history?"Generation History":"Task Queue");
    dialog->setWindowModality(Qt::NonModal);dialog->setAttribute(Qt::WA_QuitOnClose,false);
    connect(owner,&QObject::destroyed,dialog,&QObject::deleteLater);
    m_floatingWindow=dialog;auto* root=new QVBoxLayout(dialog);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
    // Stop the canvas backdrop callback before moving the surface into another window.
    setProperty("generationDetached",true);setProperty("canvasGlassSurface",false);setBackdropRefresh({});setGlassEnabled(false);
    root->addWidget(this);m_headerWidget->hide();
    installDialogChrome(dialog,root);Design::applyDialog(dialog);
    if(auto* titleBar=dialog->findChild<QWidget*>("DialogTitleBar")) {
        // New buttons for the window's title bar. The docked header buttons stay where they are (hidden with
        // their header): the button that was just clicked must not be re-parented into another window.
        auto* row=static_cast<QHBoxLayout*>(titleBar->layout());
        auto* cross=new QPushButton(m_history?"To Tasks":"To History",titleBar);
        cross->setIcon(VectorIcons::get(m_history?IconType::Lines:IconType::Clock,16,"#b8d2f0","#ffffff","#e3f4ff"));cross->setIconSize(QSize(16,16));
        connect(cross,&QPushButton::clicked,this,&GenerationPanel::switchPanelRequested);
        auto* dockLeft=new QPushButton(titleBar);Design::iconButton(dockLeft,IconType::ChevronLeft,headerButtonSize);dockLeft->setToolTip("Dock left");
        connect(dockLeft,&QPushButton::clicked,this,[this]{QTimer::singleShot(80,this,[this]{dockPanel(true);});});
        auto* dockRight=new QPushButton(titleBar);Design::iconButton(dockRight,IconType::ChevronRight,headerButtonSize);dockRight->setToolTip("Dock right");
        connect(dockRight,&QPushButton::clicked,this,[this]{QTimer::singleShot(80,this,[this]{dockPanel(false);});});
        for(auto* button:{cross,dockLeft,dockRight}) {
            row->insertWidget(row->count()-3,button);HeaderAppearance::button(button,button!=cross);button->show();button->setCursor(Qt::PointingHandCursor);
        }
    }
    dialog->resize(540,760);
    if(auto* screen=owner->screen()) {
        const auto area=screen->availableGeometry();dialog->resize(std::min(dialog->width(),area.width()-24),std::min(dialog->height(),area.height()-24));
        dialog->move(area.center()-QPoint(dialog->width()/2,dialog->height()/2));
    }
    connect(dialog,&QDialog::finished,this,[this]{if(detached())setExpanded(false);});
    m_expanded=true;updatePlacementButtons();show();scheduleRefresh();dialog->show();dialog->raise();dialog->activateWindow();emit placementChanged();
}
void GenerationPanel::dockPanel(bool left){
    m_slide.stop();m_left=left;
    if(m_floatingWindow) {
        auto* old=m_floatingWindow.data();m_floatingWindow.clear();
        m_headerWidget->show(); // its own buttons never left it
        setParent(m_dockParent);old->hide();old->deleteLater();
        setProperty("generationDetached",false);setProperty("canvasGlassSurface",true);setGlassEnabled(property("canvasGlassEnabled").toBool());
        const QPointer<QWidget> canvas=m_dockParent;
        setBackdropRefresh([canvas]{if(canvas)QMetaObject::invokeMethod(canvas,"onRenderTick",Qt::DirectConnection);});
    }
    m_expanded=true;m_reveal=1;updatePlacementButtons();show();scheduleRefresh();emit placementChanged();
}
void GenerationPanel::wheelEvent(QWheelEvent* event){event->accept();}
void GenerationPanel::paintEvent(QPaintEvent* event){
    if(!detached()){ToolPanelSurface::paintEvent(event);return;}
    QPainter painter(this);painter.fillRect(rect(),QColor("#0d1725"));
}
void GenerationPanel::updateSlidePosition(){
    if(detached())return;
    if(!m_panelGeometry.isValid())return;
    auto rect=m_panelGeometry;rect.translate(qRound((m_left?-1:1)*(1.f-m_reveal)*(rect.width()+8)),0);setGeometry(rect);
}
void GenerationPanel::setPanelGeometry(const QRect& geometry){if(detached())return;m_panelGeometry=geometry;updateSlidePosition();}
void GenerationPanel::setExpanded(bool expanded){
    if(m_expanded==expanded)return;
    m_expanded=expanded;m_slide.stop();
    if(detached()) {
        m_reveal=expanded?1:0;
        if(expanded){show();scheduleRefresh();m_floatingWindow->show();m_floatingWindow->raise();m_floatingWindow->activateWindow();}
        else {m_floatingWindow->hide();hide();emit closed();}
        return;
    }
    if(expanded){refresh();show();raise();}
    m_slide.setStartValue(m_reveal);m_slide.setEndValue(expanded?1.f:0.f);m_slide.start();
}
void GenerationPanel::applyHandCursors(){
    // Every clickable control, including buttons inside task and history cards, shows the link hand.
    for(auto* button:findChildren<QAbstractButton*>())button->setCursor(Qt::PointingHandCursor);
    for(auto* bar:findChildren<QTabBar*>())bar->setCursor(Qt::PointingHandCursor);
}
void GenerationPanel::scheduleRefresh() {
    if (m_expanded && !m_refresh.isActive()) m_refresh.start();
}

void GenerationPanel::scanCheckpoints() {
    if (m_checkpointScanPending || !m_checkpointScanDirty) return;
    m_checkpointScanPending = true;
    m_checkpointScanDirty = false;
    const auto path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/batch3d-jobs";
    const QPointer<GenerationPanel> panel(this);
    auto* app = QCoreApplication::instance();
    QThreadPool::globalInstance()->start([app, panel, path] {
        QList<QPair<QString, QString>> checkpoints;
        const QDir directory(path);
        for (const auto& name : directory.entryList({"*.json"}, QDir::Files, QDir::Time)) {
            QFile file(directory.filePath(name));
            if (!file.open(QIODevice::ReadOnly)) continue;
            const auto packs = QJsonDocument::fromJson(file.readAll()).object()["state"].toObject()["packs"].toArray();
            int ready = 0;
            for (const auto& pack : packs)
                if (pack.toObject()["status"] == "success") ++ready;
            checkpoints.append({file.fileName(), QString("3D Batch: %1\n%2 / %3 models ready")
                                   .arg(QFileInfo(name).baseName()).arg(ready).arg(packs.size())});
        }
        QMetaObject::invokeMethod(app, [panel, checkpoints = std::move(checkpoints)] {
            if (!panel) return;
            panel->m_checkpoints = checkpoints;
            panel->m_checkpointScanPending = false;
            panel->scheduleRefresh();
        }, Qt::QueuedConnection);
    });
}

namespace {
void fillTaskCard(QListWidgetItem* item, const Services::GenerationTask& task, bool history) {
    const auto files = paths(task);
    const auto date = (task.finished.isValid() ? task.finished : task.created).toLocalTime();
    const auto subtitle = date.toString("dd.MM.yyyy HH:mm") + "  ·  " + task.model;
    item->setText(task.node.isEmpty() ? task.model : task.node);
    item->setData(CardId, task.id);
    item->setData(CardFiles, files);
    item->setData(CardImage, generationCover(files));
    item->setData(CardState, history ? subtitle : Services::GenerationQueue::stateName(task.state) + "  ·  " + subtitle);
    item->setData(CardDetails, task.prompt.left(250));
    item->setData(CardError, task.error);
    item->setToolTip(task.prompt.left(1000) + (task.error.isEmpty() ? QString{} : "\n" + task.error));
}
}

void GenerationPanel::refresh() {
    if (!m_expanded) return;
    auto& queue = Services::GenerationQueue::instance();
    const int tab = m_tabs->currentIndex();
    if (m_history) {
        m_tabs->setTabText(0, QString("Gallery (%1)").arg(queue.history().size()));
        if (tab == 1) {
            findChild<QTextBrowser*>("generationStatisticsOverview")->setHtml(summary(Services::GenerationStatistics::instance().records()));
            return;
        }
        QSet<QString> selection;
        for (auto* item : m_gallery->selectedItems()) selection.insert(item->data(CardId).toString());
        const int scroll = m_gallery->verticalScrollBar()->value();
        m_gallery->clear();
        const auto search = m_search->text();
        for (auto i = queue.history().crbegin(); i != queue.history().crend() && m_gallery->count() < m_limit->value(); ++i) {
            const auto& task = *i;
            if (!search.isEmpty() && !task.prompt.contains(search, Qt::CaseInsensitive) &&
                !task.model.contains(search, Qt::CaseInsensitive) && !task.output.contains(search, Qt::CaseInsensitive))
                continue;
            auto* item = new QListWidgetItem(m_gallery);
            fillTaskCard(item, task, true);
            item->setSelected(selection.contains(task.id));
        }
        m_gallery->verticalScrollBar()->setValue(scroll);
        return;
    }

    m_tabs->setTabText(0, QString("Task Queue (%1)").arg(queue.tasks().size()));
    refreshBatchJobs();
    if (tab == 2) scanCheckpoints();
    auto* target = tab == 0 ? m_queue : tab == 2 ? m_models : nullptr;
    const int scroll = target ? target->verticalScrollBar()->value() : 0;
    const auto* currentItem = target ? target->currentItem() : nullptr;
    const auto current = currentItem ? currentItem->data(CardId).toString() : QString{};
    if (target) target->clear();
    int running = 0, queued = 0, completed = 0, failed = 0, models = 0;
    const int state = m_state->currentIndex(), type = m_type->currentIndex();
    for (auto i = queue.tasks().crbegin(); i != queue.tasks().crend(); ++i) {
        const auto& task = *i;
        const bool active = !Services::GenerationQueue::terminal(task.state);
        const bool done = task.state == Services::TaskState::Completed;
        if (task.state == Services::TaskState::Queued) ++queued;
        else if (active) ++running;
        else if (done) ++completed;
        else ++failed;
        const bool three = Services::GenerationStatistics::is3D(task);
        if (three) ++models;
        const bool queueMatch = !(state == 1 && !active) && !(state == 2 && !done) &&
                                !(state == 3 && (active || done)) && !(type == 1 && three) && !(type == 2 && !three);
        if (target && (tab == 0 ? queueMatch : three)) {
            auto* item = new QListWidgetItem(target);
            fillTaskCard(item, task, false);
            if (task.id == current) target->setCurrentItem(item);
        }
    }
    if (tab == 2) {
        for (const auto& [path, title] : m_checkpoints) {
            auto* item = new QListWidgetItem(title.section('\n', 0, 0), target);
            item->setData(CardState, title.section('\n', 1));
            item->setData(CardFiles, path);
        }
    }
    if (target) {
        if (target->count() == 0)
            new QListWidgetItem(tab == 0 ? "No tasks in queue" : "No 3D tasks or batches", target);
        target->verticalScrollBar()->setValue(scroll);
    }
    m_summary->setText(QString("%1 Running   %2 Queued   %3 Completed   %4 Failed")
                           .arg(running).arg(queued).arg(completed).arg(failed));
    m_tabs->setTabText(2, QString("3D Models (%1)").arg(models + m_checkpoints.size()));
}
void GenerationPanel::refreshBatchJobs() {
    auto& service = Services::BatchImageService::instance();
    QSettings settings("PromptModifier2", "PromptModifierApp");
    const auto currentId = service.deviceId();
    const auto currentName = service.deviceName();
    const auto savedDevice = settings.value("batch/deviceFilter", "current").toString();
    const int status = std::clamp(settings.value("batch/statusFilter", 0).toInt(), 0, 2);
    auto jobs = service.jobs();
    jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [&](const auto& job) {
        return !service.canManage(job);
    }), jobs.end());
    std::stable_sort(jobs.begin(), jobs.end(), [](const auto& a, const auto& b) { return a.created > b.created; });
    {
        const QSignalBlocker deviceSignal(m_batchDevice), statusSignal(m_batchStatus);
        m_batchDevice->clear();
        m_batchDevice->addItem(QString("This device (%1)").arg(currentName), "current");
        m_batchDevice->addItem("All devices", "all");
        for (const auto& job : jobs) {
            if (job.deviceId.isEmpty() || job.deviceId == currentId || m_batchDevice->findData(job.deviceId) >= 0)
                continue;
            const auto label = job.deviceName.isEmpty() ? job.deviceId : QString("%1 (%2)").arg(job.deviceName, job.deviceId);
            m_batchDevice->addItem(label, job.deviceId);
        }
        const int index = m_batchDevice->findData(savedDevice);
        m_batchDevice->setCurrentIndex(index < 0 ? 0 : index);
        m_batchStatus->setCurrentIndex(status);
    }
    if (m_batchOrder->currentIndex() == 1) std::reverse(jobs.begin(), jobs.end());
    const auto device = m_batchDevice->currentData().toString();
    const int scroll = m_batch->verticalScrollBar()->value();
    const bool showRows = m_tabs->currentIndex() == 1;
    if (showRows) m_batch->clear();
    int visible = 0;
    for (const auto& job : jobs) {
        const bool current = job.deviceId == currentId || (!job.remoteOnly && job.deviceId.isEmpty());
        if (device == "current" ? !current : device != "all" && device != job.deviceId) continue;
        const bool finished = service.terminal(job.state);
        if ((status == 0 && finished) || (status == 1 && !finished)) continue;
        ++visible;
        if (!showRows) continue;
        auto* item = new QListWidgetItem(job.title, m_batch);
        item->setData(CardId, job.id);
        item->setToolTip(job.remoteName + "\n" + job.error);
        auto state = job.state;
        if (state.startsWith("BATCH_STATE_")) {
            state = state.mid(12).toLower().replace('_', ' ');
            if (!state.isEmpty()) state[0] = state[0].toUpper();
        }
        const auto name = current ? currentName : job.deviceName.isEmpty() ? job.deviceId : job.deviceName;
        item->setData(CardState, state + "  ·  " + name + "  ·  " + job.created.toLocalTime().toString("dd.MM HH:mm"));
        if (job.remoteOnly) {
            item->setData(CardDetails, "Server job · results stay on the originating device");
        } else {
            QStringList outputs;
            int failed = 0;
            for (const auto& frame : job.items) {
                if (!frame.output.isEmpty()) outputs << frame.output;
                if (!frame.error.isEmpty()) ++failed;
            }
            item->setData(CardImage, generationCover(outputs));
            item->setData(CardDetails, QString("%1 / %2 ready · %3 failed").arg(outputs.size()).arg(job.items.size()).arg(failed));
        }
        item->setData(CardError, job.error);
    }
    if (showRows) {
        if (!visible) new QListWidgetItem(status == 1 ? "No finished batch jobs" : "No matching batch jobs", m_batch);
        m_batch->verticalScrollBar()->setValue(scroll);
    }
    m_tabs->setTabText(1, QString("Batch Jobs (%1)").arg(visible));
    m_clearBatch->setEnabled(std::any_of(jobs.cbegin(), jobs.cend(), [](const auto& job) {
        return Services::BatchImageService::terminal(job.state);
    }));
}

void GenerationPanel::showTaskDetails(const QString& id){for(const auto& task:Services::GenerationQueue::instance().tasks())if(task.id==id){QJsonObject detail=task.requestSnapshot;detail["id"]=task.id;detail["status"]=Services::GenerationQueue::stateName(task.state);detail["prompt"]=task.prompt;detail["error"]=task.error;detail["outputs"]=QJsonArray::fromStringList(paths(task));detail["artifacts"]=task.artifacts;jsonDialog(this,"Generation task details",QJsonDocument(detail).toJson());break;}}
void GenerationPanel::galleryMenu(const QPoint& point){auto* item=m_gallery->itemAt(point);if(!item)return;for(const auto& t:Services::GenerationQueue::instance().history())if(t.id==item->data(Qt::UserRole).toString()){const auto task=t;QMenu menu(this);auto files=paths(task);menu.addAction("View originals",[this,files]{originals(this,files);});menu.addAction("Copy prompt",[task]{QApplication::clipboard()->setText(task.prompt);});const auto cover = generationCover(files);if(!cover.isEmpty())menu.addAction("Copy image",[cover]{copyOriginal(cover);});for(const auto& file:files)menu.addAction("Restore "+QFileInfo(file).fileName()+" to canvas",[this,task,file]{emit restoreRequested(file,task.prompt,task.requestSnapshot);});menu.addAction("Request details",[this,task]{jsonDialog(this,"Generation recipe",QJsonDocument(task.requestSnapshot).toJson());});menu.addAction("Open output folder",[files]{if(!files.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(files.first()).absolutePath()));});menu.exec(m_gallery->viewport()->mapToGlobal(point));break;}}
void GenerationPanel::openDetailedStatistics(){
    auto* dialog=new QDialog(window());dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle("Detailed Generation Statistics & Filters");dialog->setModal(true);dialog->resize(1100,800);auto* root=new QVBoxLayout(dialog);auto* filters=new QGridLayout;auto* search=new QLineEdit(dialog);search->setPlaceholderText("Search prompts / models");filters->addWidget(search,0,0,1,3);
    auto* from=new QDateEdit(QDate::currentDate().addDays(-28),dialog);auto* to=new QDateEdit(QDate::currentDate(),dialog);from->setCalendarPopup(true);to->setCalendarPopup(true);filters->addWidget(from,0,3);filters->addWidget(to,0,4);
    QList<QComboBox*> choices;const QStringList keys{"mode","category","model","aspectRatio","resolution"};for(int i=0;i<keys.size();++i){auto* combo=new QComboBox(dialog);combo->addItem("All "+keys[i],QString());QSet<QString> values;for(const auto& v:Services::GenerationStatistics::instance().records())values.insert(v.toObject()[keys[i]].toString());auto sorted=values.values();sorted.sort();for(const auto& value:sorted)combo->addItem(value,value);choices<<combo;filters->addWidget(combo,1,i);}auto* all=new QPushButton("All time",dialog);filters->addWidget(all,2,0);connect(all,&QPushButton::clicked,from,[from]{from->setDate(QDate(1970,1,1));});root->addLayout(filters);
    auto* tabs=new QTabWidget(dialog);auto* overview=new QTextBrowser(dialog);tabs->addTab(overview,"Overview & Breakdowns");auto* table=new QTableWidget(dialog);table->setColumnCount(8);table->setHorizontalHeaderLabels({"Date","Model","Mode","Category","Ratio","Resolution","Outputs","Seconds"});table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);table->setEditTriggers(QAbstractItemView::NoEditTriggers);tabs->addTab(table,"Generation Records");root->addWidget(tabs,1);
    auto filtered=std::make_shared<QJsonArray>();auto update=[=]{*filtered={};for(const auto& v:Services::GenerationStatistics::instance().records()){auto r=v.toObject();auto date=QDateTime::fromString(r["timestamp"].toString(),Qt::ISODateWithMs).toLocalTime().date();if(date<from->date()||date>to->date())continue;if(!(r["prompt"].toString()+r["model"].toString()).contains(search->text(),Qt::CaseInsensitive))continue;bool matches=true;for(int i=0;i<choices.size();++i)if(!choices[i]->currentData().toString().isEmpty()&&r[keys[i]].toString()!=choices[i]->currentData().toString())matches=false;if(matches)filtered->append(r);}overview->setHtml(summary(*filtered));table->setRowCount(filtered->size());int row=0;for(const auto& v:*filtered){auto r=v.toObject();QStringList values{r["timestamp"].toString(),r["model"].toString(),r["mode"].toString(),r["category"].toString(),r["aspectRatio"].toString(),r["resolution"].toString(),QString::number(r["units"].toInt()),QString::number(r["seconds"].toDouble(),'f',1)};for(int col=0;col<values.size();++col)table->setItem(row,col,new QTableWidgetItem(values[col]));++row;}};
    connect(search,&QLineEdit::textChanged,dialog,[update]{update();});connect(from,&QDateEdit::dateChanged,dialog,[update]{update();});connect(to,&QDateEdit::dateChanged,dialog,[update]{update();});for(auto* combo:choices)connect(combo,&QComboBox::currentIndexChanged,dialog,[update]{update();});connect(&Services::GenerationStatistics::instance(),&Services::GenerationStatistics::changed,dialog,[update]{update();});
    auto* actions=new QHBoxLayout;for(bool csv:{false,true}){auto* exportButton=new QPushButton(csv?"Export CSV":"Export JSON",dialog);actions->addWidget(exportButton);connect(exportButton,&QPushButton::clicked,dialog,[=]{auto path=QFileDialog::getSaveFileName(dialog,"Export statistics",{},csv?"CSV (*.csv)":"JSON (*.json)");if(path.isEmpty())return;QByteArray data=QJsonDocument(*filtered).toJson();if(csv){data="date,model,mode,category,ratio,resolution,outputs,seconds,prompt\r\n";for(const auto& v:*filtered){auto r=v.toObject();QStringList line;for(auto key:{"timestamp","model","mode","category","aspectRatio","resolution","units","seconds","prompt"}){auto value=r[key].isString()?r[key].toString():QString::number(r[key].toDouble());value.replace('"',"\"\"");line<<"\""+value+"\"";}data+=line.join(',').toUtf8()+"\r\n";}}QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())QMessageBox::warning(dialog,"Export",file.errorString());});}root->addLayout(actions);update();installDialogChrome(dialog,root);Design::applyDialog(dialog);dialog->show();
}
}
