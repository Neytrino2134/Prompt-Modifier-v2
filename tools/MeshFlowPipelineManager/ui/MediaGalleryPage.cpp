#include "MediaGalleryPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/MediaGallery/MediaGallery.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QCheckBox>
#include <QDesktopServices>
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
        "Prepares the FAB media gallery of a finished pack: renders into the Photoshop templates, manual gallery work, "
        "and the exported gallery back into the pack.",&m_chip));
    setChip(m_chip,"Ready",ChipState::Ready);
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(8);
    bodyLayout->addWidget(createPackBox());
    auto* middle=new QHBoxLayout;
    middle->setSpacing(8);
    middle->addWidget(createStepsBox(),3);
    middle->addWidget(createEnvironmentBox(),2);
    bodyLayout->addLayout(middle);
    bodyLayout->addWidget(createProgressBox(),1);
    layout->addWidget(body,1);

    QSettings s;
    QString pack=s.value("media_gallery/pack_root").toString();
    if(pack.isEmpty())pack=s.value("package_builder/project_root").toString();
    m_pack->setText(QDir::toNativeSeparators(pack));
    setBusy(false);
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
    auto* refresh=actionButton("Refresh","reload",box);
    connect(refresh,&QPushButton::clicked,this,&MediaGalleryPage::refresh);
    grid->addWidget(refresh,0,3);
    m_renders=valueLabel(box);
    m_unrealRenders=valueLabel(box);
    m_galleryFolder=valueLabel(box);
    grid->addWidget(new QLabel("!Renders",box),1,0);
    grid->addWidget(m_renders,1,1,1,3);
    grid->addWidget(new QLabel("Unreal renders",box),2,0);
    grid->addWidget(m_unrealRenders,2,1,1,3);
    grid->addWidget(new QLabel("MediaGallery\\FAB",box),3,0);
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
    m_copyAssets=actionButton("Copy Assets","play",box,"primary");
    connect(m_copyAssets,&QPushButton::clicked,this,[this]{runStep("media.copy_assets","Copying assets");});
    addStep("2",m_copyAssets,"!Renders → TempAssets\\!Renders, the newest Unreal export's renders → TempAssets\\!UnrealRenders. Files of the same name are replaced.");
    m_openTemplates=actionButton("Open PSD Templates","play",box);
    connect(m_openTemplates,&QPushButton::clicked,this,[this]{runStep("media.open_templates","Starting Photoshop");});
    addStep("3",m_openTemplates,"Photoshop opens the gallery template and the all-assets template.");
    auto* manual=new QLabel("Manual work",box);
    manual->setStyleSheet("color:#f5b84b;");
    m_openResults=actionButton("Open Export Folder","folder",box);
    connect(m_openResults,&QPushButton::clicked,this,[this]{
        openFolder(Media::GalleryConfig::load().resultsDir,"The gallery export folder does not exist yet.");
    });
    addStep("4",manual,"Prepare and check the gallery in Photoshop, then export it to the gallery export folder.",m_openResults);
    m_collect=actionButton("Copy Results to Pack","play",box,"primary");
    connect(m_collect,&QPushButton::clicked,this,[this]{runStep("media.collect_results","Copying the gallery");});
    m_openGallery=actionButton("Open MediaGallery","folder",box);
    connect(m_openGallery,&QPushButton::clicked,this,[this]{
        openFolder(Media::packGalleryFolder(packRoot()),"MediaGallery\\FAB is created by Copy Results to Pack.");
    });
    addStep("5",m_collect,"The gallery export → <pack>\\MediaGallery\\FAB (next to Output), ready for Marketplace Publishing.",m_openGallery);
    m_removeStale=new QCheckBox("Move files the source does not have to the Recycle Bin",box);
    m_removeStale->setToolTip("Off: files are only added and replaced. On: the target ends up with exactly the source's files; "
                              "extra files go to the Recycle Bin (only after every file was copied).");
    m_removeStale->setChecked(QSettings().value("media_gallery/remove_stale",false).toBool());
    connect(m_removeStale,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("media_gallery/remove_stale",on);});
    grid->addWidget(m_removeStale,row,1,1,3);
    grid->setColumnStretch(2,1);
    return box;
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
    m_log->setMinimumHeight(120);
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
    refresh();
}
void MediaGalleryPage::choosePack() {
    const QString start=packRoot().isEmpty()?QDir::homePath():packRoot();
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the finished asset pack",start);
    if(!dir.isEmpty())setPack(dir);
}
void MediaGalleryPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(!isBusy())refresh();
}

void MediaGalleryPage::refresh() {
    if(isBusy())return;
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
    showFolder(m_galleryFolder,m_state.value("gallery_folder").toObject(),"not created yet");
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
    setBusy(false);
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
