#include "MediaGalleryPage.h"
#include "MotionGalleryPanel.h"
#include <QDateTime>
#include <QLocale>
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/MediaGallery/MediaGallery.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDirIterator>
#include <QImageReader>
#include <QListWidget>
#include <QPainter>
#include <QProcess>
#include <QSplitter>
#include <QTimer>
#include <algorithm>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTime>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QPushButton* actionButton(const QString& text,const QString& icon,QWidget* parent,const char* role=nullptr) {
    auto* button=new QPushButton(text,parent);
    button->setIcon(Theme::icon(icon,16,role && QByteArray(role)=="primary"?"#ffffff":"#c4cbd3"));
    button->setIconSize(QSize(16,16));
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    if(role)UI::Design::role(button,role);
    return button;
}
QLabel* valueLabel(QWidget* parent) {
    auto* label=new QLabel(parent);
    label->setObjectName("cardText");
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);  // long paths never widen the page
    label->setMinimumWidth(80);
    return label;
}
QString filesText(const QJsonObject& stats) {
    const auto files=qint64(stats.value("files").toDouble());
    return QStringLiteral("%1 file%2 · %3").arg(files).arg(files==1?"":"s").arg(Package::formatBytes(qint64(stats.value("bytes").toDouble())));
}
// The last two parts of a path ("TempAssets\!Renders"); the full path is the tooltip.
QString shortPath(const QString& path) {
    const auto parts=QDir::fromNativeSeparators(path).split('/',Qt::SkipEmptyParts);
    return parts.size()<=2?path:QDir::toNativeSeparators(parts.mid(parts.size()-2).join('/'));
}
// "path — 12 files · 3.4 MB", or a muted "missing" text.
void showFolder(QLabel* label,const QJsonObject& stats,const QString& missing,bool shortName=false) {
    const QString folder=stats.value("folder").toString();
    const QString shown=shortName?shortPath(folder):folder;
    const bool exists=!folder.isEmpty() && QFileInfo(folder).isDir();
    label->setText(exists?QStringLiteral("%1  —  %2").arg(shown,filesText(stats)):(folder.isEmpty()?missing:QStringLiteral("%1  —  %2").arg(shown,missing)));
    label->setToolTip(folder);
    label->setStyleSheet(exists?QString():QStringLiteral("color:#7c848e;"));
}
void showFile(QLabel* label,const QString& path) {
    const bool exists=QFileInfo(path).isFile();
    label->setText(exists?shortPath(path):QStringLiteral("%1  —  not found").arg(shortPath(path)));
    label->setToolTip(path);
    label->setStyleSheet(exists?QString():QStringLiteral("color:#f0687a;"));
}
}

MediaGalleryPage::MediaGalleryPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("eye","Media Gallery",
        "Prepares the FAB media gallery of a finished pack: rendered by MeshFlow Motion, or the legacy manual Photoshop flow.",&m_chip));
    setChip(m_chip,"Ready",ChipState::Ready);
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(8);
    bodyLayout->addWidget(createPackBox());
    m_tabs=new QTabWidget(body);
    m_motion=new MotionGalleryPanel(dispatcher,m_tabs);
    connect(m_motion,&MotionGalleryPanel::settingsRequested,this,&MediaGalleryPage::settingsRequested);
    m_tabs->addTab(m_motion,"MeshFlow Motion");
    m_tabs->addTab(createManualTab(),"Manual (Photoshop)");
    m_tabs->setCurrentIndex(qBound(0,QSettings().value("media_gallery/tab",0).toInt(),m_tabs->count()-1));
    connect(m_tabs,&QTabWidget::currentChanged,this,[](int index){QSettings().setValue("media_gallery/tab",index);});
    bodyLayout->addWidget(m_tabs,1);
    layout->addWidget(body,1);

    QSettings s;
    QString pack=s.value("media_gallery/pack_root").toString();
    if(pack.isEmpty())pack=s.value("package_builder/project_root").toString();
    m_pack->setText(QDir::toNativeSeparators(pack));
    m_motion->setPack(packRoot());
    setBusy(false);
}

bool MediaGalleryPage::isBusy() const {return m_call!=nullptr || (m_motion && m_motion->isBusy());}

QWidget* MediaGalleryPage::createManualTab() {
    auto* tab=new QWidget(this);
    auto* layout=new QVBoxLayout(tab);
    layout->setContentsMargins(0,6,0,0);
    layout->setSpacing(8);
    auto* note=makeMutedLabel("Legacy flow. Fab uploads the MeshFlow Motion gallery (Output\\MediaGallery\\FAB) when it exists, otherwise this Photoshop gallery.",tab);
    note->setWordWrap(true);
    layout->addWidget(note);
    // Steps | Environment, then the results preview across the page, then progress at the bottom.
    auto* columns=new QHBoxLayout;
    columns->setSpacing(8);
    columns->addWidget(createStepsBox(),3);
    columns->addWidget(createEnvironmentBox(),2);
    layout->addLayout(columns);
    layout->addWidget(createResultsBox());
    layout->addWidget(createProgressBox(),1);
    return tab;
}

QWidget* MediaGalleryPage::createPackBox() {
    auto* box=new QGroupBox("1 · Asset Pack",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    m_pack=new QLineEdit(box);
    m_pack->setPlaceholderText("Finished pack, e.g. D:\\Work\\3D Stocks\\3D Asset Packs\\!FinalAssetPacks\\01_Desert_Rocks");
    m_pack->setToolTip("Follows the project chosen in Package Builder; Browse picks another pack.");
    m_pack->setClearButtonEnabled(true);
    connect(m_pack,&QLineEdit::editingFinished,this,[this]{setPack(m_pack->text());});
    grid->addWidget(m_pack,0,0,1,2);
    m_browse=actionButton("Browse…","folder",box);
    connect(m_browse,&QPushButton::clicked,this,&MediaGalleryPage::choosePack);
    grid->addWidget(m_browse,0,2);
    // The pack folder is the pipeline Source in the window header; this page only follows it.
    m_pack->hide();
    m_browse->hide();
    auto* refresh=actionButton("Refresh","reload",box);
    connect(refresh,&QPushButton::clicked,this,[this]{m_gridFolder.clear();this->refresh();});
    pinToTitle(box,refresh);
    m_renders=valueLabel(box);
    m_unrealRenders=valueLabel(box);
    m_galleryFolder=valueLabel(box);
    grid->addWidget(new QLabel("!Renders",box),1,0);
    grid->addWidget(m_renders,1,1,1,3);
    grid->addWidget(new QLabel("Unreal renders",box),2,0);
    grid->addWidget(m_unrealRenders,2,1,1,3);
    grid->addWidget(new QLabel("Fab gallery",box),3,0);
    grid->addWidget(m_galleryFolder,3,1,1,3);
    grid->setColumnStretch(1,1);
    return box;
}

QWidget* MediaGalleryPage::createEnvironmentBox() {
    auto* box=new QGroupBox("Environment",this);
    auto* form=new QFormLayout(box);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(6);
    m_photoshop=valueLabel(box);
    m_galleryTemplate=valueLabel(box);
    m_assetsTemplate=valueLabel(box);
    m_tempRenders=valueLabel(box);
    m_tempUnreal=valueLabel(box);
    m_results=valueLabel(box);
    form->addRow("Photoshop",m_photoshop);
    form->addRow("Gallery template",m_galleryTemplate);
    form->addRow("Assets template",m_assetsTemplate);
    form->addRow("!Renders",m_tempRenders);
    form->addRow("!UnrealRenders",m_tempUnreal);
    form->addRow("Gallery export",m_results);
    m_problems=new QLabel(box);
    m_problems->setWordWrap(true);
    m_problems->setStyleSheet("color:#f0687a;");
    m_problems->hide();
    form->addRow(m_problems);
    auto* change=actionButton("Change in Settings","gear",box);
    connect(change,&QPushButton::clicked,this,&MediaGalleryPage::settingsRequested);
    form->addRow(change);
    return box;
}

QWidget* MediaGalleryPage::createStepsBox() {
    auto* box=new QGroupBox("Steps",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    int row=0;
    const auto addStep=[&](const QString& number,QWidget* action,const QString& text,QWidget* extra=nullptr) {
        auto* index=new QLabel(number,box);
        index->setStyleSheet("color:#00d2ff;font-weight:600;");
        grid->addWidget(index,row,0,Qt::AlignTop);
        grid->addWidget(action,row,1,Qt::AlignTop);
        auto* description=makeMutedLabel(text,box);
        description->setWordWrap(true);
        grid->addWidget(description,row,2);
        if(extra)grid->addWidget(extra,row,3,Qt::AlignTop);
        ++row;
    };
    // Step buttons share one width with icon and text on the left, so the play triangles line up.
    const auto stepButton=[box](QPushButton* button){
        button->setMinimumWidth(190);
        button->setStyleSheet("QPushButton{text-align:left;padding-left:12px;}");
        return button;
    };
    m_copyAssets=stepButton(actionButton("Copy Assets","play",box,"primary"));
    connect(m_copyAssets,&QPushButton::clicked,this,[this]{runStep("media.copy_assets","Copying assets");});
    m_copyAssets->setToolTip("!Renders → TempAssets\\!Renders, the newest Unreal export's renders → TempAssets\\!UnrealRenders. Files of the same name are replaced.");
    addStep("2",m_copyAssets,"!Renders and the newest Unreal renders → TempAssets, same names replaced.");
    m_openTemplates=stepButton(actionButton("Open PSD Templates","play",box,"primary"));
    connect(m_openTemplates,&QPushButton::clicked,this,[this]{runStep("media.open_templates","Starting Photoshop");});
    addStep("3",m_openTemplates,"Photoshop opens both PSD templates.");
    // Not a command: shown as a greyed-out button so the step column reads the same.
    auto* manual=stepButton(actionButton("Manual Work","document",box));
    manual->setEnabled(false);
    manual->setToolTip("Done by hand in Photoshop");
    m_openResults=actionButton("Open Export Folder","folder",box);
    connect(m_openResults,&QPushButton::clicked,this,[this]{
        openFolder(Media::GalleryConfig::load().resultsDir,"The gallery export folder does not exist yet.");
    });
    addStep("4",manual,"Prepare the gallery in Photoshop and export it.",m_openResults);
    m_collect=stepButton(actionButton("Copy Results to Pack","play",box,"primary"));
    connect(m_collect,&QPushButton::clicked,this,[this]{runStep("media.collect_results","Copying the gallery");});
    m_openGallery=actionButton("Open MediaGallery","folder",box);
    connect(m_openGallery,&QPushButton::clicked,this,[this]{
        openFolder(Media::packGalleryFolder(packRoot()),"MediaGallery\\FAB is created by Copy Results to Pack.");
    });
    addStep("5",m_collect,"Export → <pack>\\MediaGallery\\FAB, ready for publishing.",m_openGallery);
    m_removeStale=new QCheckBox("Move files the source does not have to the Recycle Bin",box);
    m_removeStale->setToolTip("Off: files are only added and replaced. On: the target ends up with exactly the source's files; "
                              "extra files go to the Recycle Bin (only after every file was copied).");
    m_removeStale->setChecked(QSettings().value("media_gallery/remove_stale",false).toBool());
    connect(m_removeStale,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("media_gallery/remove_stale",on);});
    grid->addWidget(m_removeStale,row,1,1,3);
    grid->setColumnStretch(2,1);
    return box;
}

QWidget* MediaGalleryPage::createResultsBox() {
    auto* box=new QGroupBox("Results",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    auto* row=new QHBoxLayout;
    m_resultsSource=new QComboBox(box);
    m_resultsSource->addItem("Pack · MediaGallery\\FAB","pack");
    m_resultsSource->addItem("Gallery export (Photoshop)","export");
    m_resultsSource->setToolTip("Which folder the preview shows");
    connect(m_resultsSource,&QComboBox::activated,this,[this]{
        QSettings().setValue("media_gallery/preview_source",m_resultsSource->currentData());
        reloadResults();
    });
    row->addWidget(m_resultsSource);
    m_gridInfo=new QLabel(box);
    m_gridInfo->setObjectName("cardText");
    row->addWidget(m_gridInfo,1);
    m_showSubfolders=new QCheckBox("Show Included Folders",box);
    m_showSubfolders->setToolTip("Also show images from sub-folders such as Cards and MultiViews");
    m_showSubfolders->setChecked(QSettings().value("media_gallery/show_subfolders",true).toBool());
    connect(m_showSubfolders,&QCheckBox::toggled,this,[this](bool on){
        QSettings().setValue("media_gallery/show_subfolders",on);
        reloadResults();
    });
    row->addWidget(m_showSubfolders);
    layout->addLayout(row);
    m_meshInfo=new QLabel(box);
    m_meshInfo->setObjectName("cardText");
    m_meshInfo->setWordWrap(true);
    m_meshInfo->setTextFormat(Qt::RichText);
    m_meshInfo->setToolTip("MeshInfo_FBX.json next to the gallery assets: the LOD data the Photoshop templates fill the previews with");
    layout->addWidget(m_meshInfo);
    m_grid=new QListWidget(box);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setIconSize(QSize(160,100));
    m_grid->setGridSize(QSize(176,138));
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(true);
    m_grid->setWordWrap(true);
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    // Two rows of thumbnails; more rows scroll.
    m_grid->setFixedHeight(2*m_grid->gridSize().height()+2*m_grid->frameWidth()+6);
    m_grid->setToolTip("Double-click to open in the Prompt Modifier image viewer");
    connect(m_grid,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){openImage(item->data(Qt::UserRole).toString());});
    layout->addWidget(m_grid);
    return box;
}

QString MediaGalleryPage::resultsFolder() const {
    if(m_resultsSource->currentData().toString()==QLatin1String("export"))return Media::GalleryConfig::load().resultsDir;
    return Media::packGalleryFolder(packRoot());
}

void MediaGalleryPage::reloadResults() {
    const QString folder=QDir::cleanPath(resultsFolder());
    ++m_thumbGeneration;
    m_thumbQueue.clear();
    m_grid->clear();
    m_gridFolder=folder;
    if(folder.isEmpty() || !QFileInfo(folder).isDir()) {
        m_gridInfo->setText(folder.isEmpty()?QStringLiteral("Choose a pack"):QStringLiteral("%1 — not created yet").arg(QDir::toNativeSeparators(folder)));
        return;
    }
    static const QStringList filters{"*.jpg","*.jpeg","*.png","*.webp","*.bmp","*.tif","*.tiff","*.gif"};
    QStringList files;
    const bool subfolders=m_showSubfolders->isChecked();
    QDirIterator it(folder,filters,QDir::Files|QDir::NoSymLinks,subfolders?QDirIterator::Subdirectories:QDirIterator::NoIteratorFlags);
    while(it.hasNext())files<<it.next();
    // Top-level files first, then sub-folders (Cards, MultiViews), each in name order.
    std::sort(files.begin(),files.end(),[&folder](const QString& a,const QString& b){
        const QString ra=QDir(folder).relativeFilePath(a),rb=QDir(folder).relativeFilePath(b);
        const bool da=ra.contains('/'),db=rb.contains('/');
        if(da!=db)return !da;
        return QString::compare(ra,rb,Qt::CaseInsensitive)<0;
    });
    QPixmap placeholder(m_grid->iconSize());
    placeholder.fill(QColor("#101826"));
    for(const auto& file:files) {
        auto* item=new QListWidgetItem(QIcon(placeholder),QDir(folder).relativeFilePath(file),m_grid);
        item->setData(Qt::UserRole,file);
        item->setToolTip(QDir::toNativeSeparators(file));
        item->setSizeHint(m_grid->gridSize());
    }
    m_grid->scrollToTop();
    m_thumbQueue=files;
    m_gridInfo->setText(QStringLiteral("%1  —  %2 image%3%4").arg(QDir::toNativeSeparators(folder)).arg(files.size()).arg(files.size()==1?"":"s")
                            .arg(subfolders?QString():QStringLiteral(" (top level only)")));
    m_gridInfo->setToolTip(QDir::toNativeSeparators(folder));
    const int generation=m_thumbGeneration;
    QTimer::singleShot(0,this,[this,generation]{if(generation==m_thumbGeneration)loadNextThumbnails();});
}

void MediaGalleryPage::loadNextThumbnails() {
    // A few scaled decodes per event-loop turn keep the page responsive.
    const QSize box=m_grid->iconSize();
    for(int n=0;n<4 && !m_thumbQueue.isEmpty();++n) {
        const QString file=m_thumbQueue.takeFirst();
        QImageReader reader(file);
        reader.setAutoTransform(true);
        const QSize size=reader.size();
        if(size.isValid())reader.setScaledSize(size.scaled(box,Qt::KeepAspectRatio));
        const QImage image=reader.read();
        for(int row=0;row<m_grid->count();++row) {
            auto* item=m_grid->item(row);
            if(item->data(Qt::UserRole).toString()!=file)continue;
            if(image.isNull()) {item->setToolTip(item->toolTip()+QStringLiteral("\nPreview unavailable: ")+reader.errorString());break;}
            QPixmap canvas(box);
            canvas.fill(Qt::transparent);
            QPainter painter(&canvas);
            painter.drawImage(QPoint((box.width()-image.width())/2,(box.height()-image.height())/2),image);
            painter.end();
            item->setIcon(QIcon(canvas));
            break;
        }
    }
    if(m_thumbQueue.isEmpty())return;
    const int generation=m_thumbGeneration;
    QTimer::singleShot(0,this,[this,generation]{if(generation==m_thumbGeneration)loadNextThumbnails();});
}

void MediaGalleryPage::openImage(const QString& path) {
    if(path.isEmpty() || !QFileInfo(path).isFile())return;
    // Prompt Modifier's image viewer is deployed next to MeshFlow; it opens the whole folder for browsing.
    const QString viewer=QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("PromptModifierImageViewer.exe"));
    if(QFileInfo(viewer).isFile() && QProcess::startDetached(viewer,{QDir::toNativeSeparators(path)},QFileInfo(path).absolutePath()))return;
    appendLog(LogLevel::Warning,QStringLiteral("PromptModifierImageViewer.exe not found next to MeshFlow; opening with the default program."));
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QWidget* MediaGalleryPage::createProgressBox() {
    auto* box=new QGroupBox("Progress",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    auto* row=new QHBoxLayout;
    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1000);
    m_progress->setValue(0);
    row->addWidget(m_progress,1);
    m_cancel=actionButton("Cancel","stop",box,"danger");
    connect(m_cancel,&QPushButton::clicked,this,[this]{if(m_call){m_call->cancel();m_cancel->setEnabled(false);appendLog(LogLevel::Warning,"Cancelling…");}});
    row->addWidget(m_cancel);
    layout->addLayout(row);
    m_current=new QLabel(box);
    m_current->setObjectName("cardText");
    layout->addWidget(m_current);
    m_log=new QPlainTextEdit(box);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(3000);
    m_log->setMinimumHeight(80);
    layout->addWidget(m_log,1);
    return box;
}

QString MediaGalleryPage::packRoot() const {
    const QString text=m_pack->text().trimmed();
    return text.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(text));
}
void MediaGalleryPage::followPackageBuilder(const QString& root) {
    if(root.trimmed().isEmpty() || isBusy())return;
    if(QDir::cleanPath(root).compare(packRoot(),Qt::CaseInsensitive)==0)return;
    setPack(root);
}
void MediaGalleryPage::setPack(const QString& root) {
    m_pack->setText(QDir::toNativeSeparators(QDir::cleanPath(root.trimmed())));
    QSettings().setValue("media_gallery/pack_root",packRoot());
    m_motion->setPack(packRoot());
    refresh();
}
void MediaGalleryPage::choosePack() {
    emit packFolderRequested();
}
void MediaGalleryPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(!m_call)refresh();
}

void MediaGalleryPage::refresh() {
    if(m_call)return;
    const auto result=m_dispatcher.invokeSync("media.inspect_pack",{{"pack_root",packRoot()}},Caller::Ui);
    m_state=result.data;
    const auto config=m_state.value("config").toObject();
    const bool hasPack=!packRoot().isEmpty() && QFileInfo(packRoot()).isDir();
    showFolder(m_renders,m_state.value("renders").toObject(),hasPack?"no !Renders folder":"choose a pack");
    auto unreal=m_state.value("unreal_renders").toObject();
    showFolder(m_unrealRenders,unreal,hasPack?"no Unreal export with renders in !Unreal\\FinalProject":"choose a pack");
    if(!unreal.value("folder").toString().isEmpty())
        m_unrealRenders->setText(QStringLiteral("%1  —  %2").arg(QFileInfo(m_state.value("unreal_export").toString()).fileName()+"\\"+
                                                                QFileInfo(unreal.value("folder").toString()).fileName(),filesText(unreal)));
    // The gallery Fab gets: Motion's Output\MediaGallery\FAB (with its manifest), else the Photoshop one.
    if(hasPack) {
        const auto gallery=Market::fabGallery(packRoot());
        const auto s=Media::folderStats(gallery.path);
        showFolder(m_galleryFolder,{{"folder",QDir::toNativeSeparators(gallery.path)},{"files",double(s.files)},{"bytes",double(s.bytes)}},
                   "no gallery yet: Render with Motion");
        if(QFileInfo(gallery.path).isDir())
            m_galleryFolder->setText(m_galleryFolder->text()+(gallery.motion?QStringLiteral("  ·  MeshFlow Motion"):QStringLiteral("  ·  Photoshop (manual)")));
    } else showFolder(m_galleryFolder,{},"choose a pack");
    showFile(m_photoshop,config.value("photoshop").toString());
    showFile(m_galleryTemplate,config.value("gallery_template").toString());
    showFile(m_assetsTemplate,config.value("assets_template").toString());
    showFolder(m_tempRenders,m_state.value("temp_renders").toObject(),"not created yet",true);
    showFolder(m_tempUnreal,m_state.value("temp_unreal_renders").toObject(),"not created yet",true);
    showFolder(m_results,m_state.value("results").toObject(),"not created yet",true);
    QStringList problems;
    for(const auto& p:m_state.value("config_problems").toArray())problems<<p.toString();
    m_problems->setText(problems.join('\n'));
    m_problems->setVisible(!problems.isEmpty());
    {
        // The LOD data the previews are made from: preset, LOD count and triangles per LOD.
        const auto info=m_state.value("assets_mesh_info").toObject();
        QStringList issues;
        for(const auto& issue:m_state.value("mesh_info_issues").toArray())issues<<issue.toString();
        QString text;
        if(!info.value("exists").toBool())text=QStringLiteral("<b>MeshInfo</b>: none next to the assets yet — Copy Assets copies the pack's MeshInfo_FBX.json.");
        else {
            QStringList budgets;
            for(const auto& v:info.value("lod_triangles_per_asset").toArray())budgets<<QLocale(QLocale::English).toString(v.toInt());
            const QString preset=info.value("preset").toString();
            text=QStringLiteral("<b>MeshInfo</b> %1 · preset <b>%2</b> · <b>%3</b>%4 · %5 assets · %6")
                     .arg(info.value("pack").toString().toHtmlEscaped(),
                          preset.isEmpty()?QStringLiteral("none (older export)"):preset.toHtmlEscaped(),
                          info.value("lod_wording").toString(QStringLiteral("no LODs")).toHtmlEscaped(),
                          budgets.isEmpty()?QString():QStringLiteral(" · tris %1").arg(budgets.join(QStringLiteral(" / "))))
                     .arg(info.value("assets").toInt())
                     .arg(QDateTime::fromString(info.value("modified").toString(),Qt::ISODate).toString("yyyy-MM-dd HH:mm"));
        }
        if(!issues.isEmpty())text+=QStringLiteral("<br><span style='color:#e3b341'>⚠ %1</span>").arg(issues.join(QStringLiteral("; ")).toHtmlEscaped());
        else if(info.value("exists").toBool())text+=QStringLiteral("  <span style='color:#56d364'>✔ matches the pack</span>");
        m_meshInfo->setText(text);
    }
    setBusy(false);
    // Preview: the remembered folder, else the pack's MediaGallery\FAB once it has files, else the export.
    QString source=QSettings().value("media_gallery/preview_source").toString();
    if(source.isEmpty())source=m_state.value("gallery_folder").toObject().value("files").toDouble()>0?QStringLiteral("pack"):QStringLiteral("export");
    m_resultsSource->setCurrentIndex(qMax(0,m_resultsSource->findData(source)));
    if(QDir::cleanPath(resultsFolder())!=m_gridFolder)reloadResults();
}

void MediaGalleryPage::runStep(const QString& toolId,const QString& title) {
    if(isBusy())return;
    if(toolId!=QLatin1String("media.open_templates") && (packRoot().isEmpty() || !QFileInfo(packRoot()).isDir())) {choosePack();return;}
    QJsonObject args{{"pack_root",packRoot()},{"remove_stale",m_removeStale->isChecked()}};
    if(m_removeStale->isChecked() && toolId!=QLatin1String("media.open_templates")) {
        const auto config=Media::GalleryConfig::load();
        const QString targets=toolId==QLatin1String("media.copy_assets")
            ?QDir::toNativeSeparators(config.rendersDir)+"\n"+QDir::toNativeSeparators(config.unrealRendersDir)
            :QDir::toNativeSeparators(Media::packGalleryFolder(packRoot()));
        if(QMessageBox::question(this,"Media Gallery",QStringLiteral("After copying, files that the source does not have are moved to the Recycle Bin in:\n\n%1\n\nContinue?").arg(targets))!=QMessageBox::Yes)
            return;
    }
    m_progress->setValue(0);
    m_current->clear();
    setChip(m_chip,title+QStringLiteral("…"),ChipState::Busy);
    m_call=m_dispatcher.invokeAsync(toolId,args,Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&MediaGalleryPage::appendLog);
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){
        m_progress->setValue(int(p.overall*1000));
        m_current->setText(QStringLiteral("%1 / %2 files · %3 / %4%5").arg(p.filesDone).arg(p.filesTotal)
            .arg(Package::formatBytes(p.bytesDone),Package::formatBytes(p.bytesTotal),p.current.isEmpty()?QString():QStringLiteral(" · ")+p.current));
    });
    connect(m_call,&ToolCall::finished,this,[this,title](const ToolResult& result){
        m_call=nullptr;
        if(result.cancelled) {
            appendLog(LogLevel::Warning,"Cancelled. Files copied so far stay in place; no partial file is left.");
            setChip(m_chip,"Cancelled",ChipState::Warning);
        } else if(result.ok) {
            m_progress->setValue(1000);
            appendLog(LogLevel::Info,title+QStringLiteral(": done."));
            setChip(m_chip,title.section(' ',0,0)==QLatin1String("Starting")?QStringLiteral("Photoshop started"):QStringLiteral("Done"),ChipState::Ready);
        } else {
            appendLog(LogLevel::Error,result.error);
            setChip(m_chip,"Failed",ChipState::Error);
        }
        m_gridFolder.clear();  // the copied files are new: rebuild the preview
        refresh();
    });
}

void MediaGalleryPage::setBusy(bool busy) {
    const bool hasPack=!packRoot().isEmpty() && QFileInfo(packRoot()).isDir();
    const bool hasSources=m_state.value("renders").toObject().value("files").toDouble()>0
                          || m_state.value("unreal_renders").toObject().value("files").toDouble()>0;
    const bool hasResults=m_state.value("results").toObject().value("files").toDouble()>0;
    m_pack->setEnabled(!busy);
    m_browse->setEnabled(!busy);
    m_removeStale->setEnabled(!busy);
    m_copyAssets->setEnabled(!busy && hasPack && hasSources);
    m_openTemplates->setEnabled(!busy && m_state.value("config_problems").toArray().isEmpty());
    m_collect->setEnabled(!busy && hasPack && hasResults);
    m_cancel->setEnabled(busy);
    m_copyAssets->setToolTip(hasSources?QString():QStringLiteral("The pack has neither !Renders nor Unreal renders."));
    m_collect->setToolTip(hasResults?QString():QStringLiteral("Export the gallery from Photoshop first."));
}

void MediaGalleryPage::appendLog(LogLevel level,const QString& message) {
    const char* color=level==LogLevel::Error?"#f0687a":level==LogLevel::Warning?"#f5b84b":"#aeb6c0";
    m_log->appendHtml(QStringLiteral("<span style='color:#5c646e'>%1</span>&nbsp;&nbsp;<span style='color:%2'>%3</span>")
        .arg(QTime::currentTime().toString("HH:mm:ss"),QLatin1String(color),message.toHtmlEscaped()));
}
void MediaGalleryPage::openFolder(const QString& folder,const QString& missingText) {
    if(folder.isEmpty() || !QFileInfo(folder).isDir()) {QMessageBox::information(this,"Media Gallery",missingText);return;}
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}
}
