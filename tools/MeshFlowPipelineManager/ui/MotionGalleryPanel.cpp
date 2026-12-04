#include "MotionGalleryPanel.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include <QCheckBox>
#include <QCollator>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTime>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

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
}

MotionGalleryPanel::MotionGalleryPanel(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,6,0,0);
    layout->setSpacing(8);

    auto* statusRow=new QHBoxLayout;
    m_status=new QLabel(this);
    m_status->setObjectName("cardText");
    m_status->setWordWrap(true);
    statusRow->addWidget(m_status,1);
    m_settings=actionButton("Settings…","gear",this);
    connect(m_settings,&QPushButton::clicked,this,&MotionGalleryPanel::settingsRequested);
    statusRow->addWidget(m_settings);
    layout->addLayout(statusRow);

    auto* box=new QGroupBox("MeshFlow Motion gallery",this);
    auto* boxLayout=new QVBoxLayout(box);
    boxLayout->setSpacing(6);
    auto* options=new QHBoxLayout;
    options->addWidget(new QLabel("Design",box));
    m_design=new QComboBox(box);
    m_design->addItem("Pack setting",QString());
    m_design->addItem("V1","v1");
    m_design->addItem("V2","v2");
    m_design->setToolTip("Pack setting: the design stored in the pack's MeshFlowMotion settings");
    m_design->setCurrentIndex(qMax(0,m_design->findData(QSettings().value("media_gallery/motion_design").toString())));
    connect(m_design,&QComboBox::activated,this,[this]{QSettings().setValue("media_gallery/motion_design",m_design->currentData());refresh();});
    options->addWidget(m_design);
    m_force=new QCheckBox("Render all again",box);
    m_force->setToolTip("Re-render every slide, even those that are up to date");
    options->addWidget(m_force);
    options->addStretch(1);
    boxLayout->addLayout(options);
    m_summary=new QLabel(box);
    m_summary->setObjectName("cardText");
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::RichText);
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    boxLayout->addWidget(m_summary);
    auto* buttons=new QHBoxLayout;
    m_render=actionButton("Render with Motion","play",box,"primary");
    connect(m_render,&QPushButton::clicked,this,&MotionGalleryPanel::render);
    buttons->addWidget(m_render);
    m_cancel=actionButton("Cancel","stop",box,"danger");
    connect(m_cancel,&QPushButton::clicked,this,[this]{if(m_call){m_call->cancel();m_cancel->setEnabled(false);appendLog(LogLevel::Warning,"Cancelling…");}});
    buttons->addWidget(m_cancel);
    m_openMotion=actionButton("Open in Motion","eye",box);
    connect(m_openMotion,&QPushButton::clicked,this,[this]{
        const auto result=m_dispatcher.invokeSync("motion.open_pack",{{"pack_root",m_pack}},Caller::Ui);
        if(!result.ok)appendLog(LogLevel::Error,result.error);
    });
    buttons->addWidget(m_openMotion);
    m_openFolder=actionButton("Open folder","folder",box);
    connect(m_openFolder,&QPushButton::clicked,this,[this]{
        if(m_outDir.isEmpty() || !QFileInfo(m_outDir).isDir()) {QMessageBox::information(this,"Media Gallery","The Motion gallery has not been rendered yet.");return;}
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_outDir));
    });
    buttons->addWidget(m_openFolder);
    buttons->addStretch(1);
    boxLayout->addLayout(buttons);
    layout->addWidget(box);

    auto* progressBox=new QGroupBox("Progress",this);
    auto* progressLayout=new QVBoxLayout(progressBox);
    progressLayout->setSpacing(6);
    m_progress=new QProgressBar(progressBox);
    m_progress->setRange(0,1000);
    progressLayout->addWidget(m_progress);
    m_current=new QLabel(progressBox);
    m_current->setObjectName("cardText");
    progressLayout->addWidget(m_current);
    m_log=new QPlainTextEdit(progressBox);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(3000);
    m_log->setMinimumHeight(60);
    m_log->setMaximumHeight(130);
    progressLayout->addWidget(m_log);
    layout->addWidget(progressBox);

    auto* gridBox=new QGroupBox("Gallery",this);
    auto* gridLayout=new QVBoxLayout(gridBox);
    gridLayout->setSpacing(6);
    m_gridInfo=new QLabel(gridBox);
    m_gridInfo->setObjectName("cardText");
    gridLayout->addWidget(m_gridInfo);
    m_grid=new QListWidget(gridBox);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setIconSize(QSize(160,100));
    m_grid->setGridSize(QSize(176,138));
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(true);
    m_grid->setWordWrap(true);
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    m_grid->setToolTip("Double-click to open the image");
    connect(m_grid,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){
        const QString path=item->data(Qt::UserRole).toString();
        if(QFileInfo(path).isFile())QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    gridLayout->addWidget(m_grid,1);
    layout->addWidget(gridBox,1);
    setBusy(false);
    refreshStatus();
}

QString MotionGalleryPanel::design() const {return m_design->currentData().toString();}

void MotionGalleryPanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
}

void MotionGalleryPanel::setPack(const QString& packRoot) {
    const QString clean=packRoot.trimmed().isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(packRoot.trimmed()));
    if(clean==m_pack)return;
    m_pack=clean;
    m_outDir.clear();
    m_gridFolder.clear();
    if(isVisible())refresh();
}

void MotionGalleryPanel::refreshStatus() {
    const auto status=m_dispatcher.invokeSync("motion.status",{},Caller::Ui).data;
    m_available=status.value("available").toBool();
    if(m_available) {
        m_status->setText(QStringLiteral("MeshFlow Motion: %1").arg(QDir::toNativeSeparators(status.value("executable").toString())));
        m_status->setStyleSheet(QString());
    } else {
        m_status->setText(QStringLiteral("MeshFlow Motion is not available: %1").arg(status.value("reason").toString(QStringLiteral("not found"))));
        m_status->setStyleSheet("color:#f5b84b;");
    }
    m_settings->setVisible(!m_available);
    setBusy(isBusy());
}

void MotionGalleryPanel::refresh() {
    refreshStatus();
    ++m_inspectGeneration;
    if(m_inspect)m_inspect->cancel();
    const bool hasPack=!m_pack.isEmpty() && QFileInfo(m_pack).isDir();
    if(!hasPack || !m_available) {
        m_summary->setText(hasPack?QString():QStringLiteral("Choose a pack."));
        reloadGrid(hasPack?QDir(m_pack).filePath("Output/MediaGallery/FAB"):QString());
        return;
    }
    m_summary->setText("Reading the gallery state…");
    QJsonObject args{{"pack_root",m_pack}};
    if(!design().isEmpty())args.insert("design",design());
    const int generation=m_inspectGeneration;
    m_inspect=m_dispatcher.invokeAsync("motion.inspect_pack",args,Caller::Ui);
    connect(m_inspect,&ToolCall::finished,this,[this,generation](const ToolResult& result){
        if(generation!=m_inspectGeneration)return;   // the pack or design changed meanwhile
        showSummary(result.ok?result.data:QJsonObject(),result.ok?QString():result.error);
    });
}

void MotionGalleryPanel::showSummary(const QJsonObject& inspect,const QString& error) {
    if(!error.isEmpty()) {
        m_summary->setText(QStringLiteral("<span style='color:#f0687a'>%1</span>").arg(error.toHtmlEscaped()));
        m_slideStatus={};
        reloadGrid(QDir(m_pack).filePath("Output/MediaGallery/FAB"));
        return;
    }
    const auto gallery=inspect.value("gallery").toObject();
    m_outDir=QDir::cleanPath(gallery.value("out_dir").toString());
    m_slideStatus={};
    const auto slides=gallery.value("slides").toArray();
    for(const auto& s:slides)m_slideStatus.insert(QFileInfo(s.toObject().value("file").toString()).fileName(),s.toObject().value("status").toString());
    QStringList lines;
    const QString title=inspect.value("title").toString();
    lines<<QStringLiteral("<b>%1</b> · design <b>%2</b>").arg(title.isEmpty()?QFileInfo(m_pack).fileName().toHtmlEscaped():title.toHtmlEscaped(),
        gallery.value("design").toString(QStringLiteral("?")).toUpper().toHtmlEscaped());
    QString counts=QStringLiteral("%1 slides · <span style='color:#56d364'>fresh %2</span> · <span style='color:#f5b84b'>stale %3</span> · <span style='color:#f0687a'>missing %4</span>")
        .arg(slides.size()).arg(gallery.value("fresh").toInt()).arg(gallery.value("stale").toInt()).arg(gallery.value("missing").toInt());
    const qint64 bytes=qint64(gallery.value("total_bytes").toDouble());
    if(bytes>0)counts+=QStringLiteral(" · %1").arg(Package::formatBytes(bytes));
    const auto generated=QDateTime::fromString(gallery.value("generated_at").toString(),Qt::ISODate);
    if(generated.isValid())counts+=QStringLiteral(" · generated %1").arg(generated.toLocalTime().toString("yyyy-MM-dd HH:mm"));
    else counts+=QStringLiteral(" · not rendered yet");
    lines<<counts;
    QStringList skipped;
    for(const auto& s:gallery.value("skipped").toArray())skipped<<QStringLiteral("%1: %2").arg(s.toObject().value("name").toString(),s.toObject().value("reason").toString());
    if(!skipped.isEmpty())lines<<QStringLiteral("<span style='color:#f5b84b'>Skipped: %1</span>").arg(skipped.join(QStringLiteral("; ")).toHtmlEscaped());
    for(const auto& w:inspect.value("warnings").toArray())lines<<QStringLiteral("<span style='color:#f5b84b'>⚠ %1</span>").arg(w.toString().toHtmlEscaped());
    m_summary->setText(lines.join("<br>"));
    reloadGrid(m_outDir.isEmpty()?QDir(m_pack).filePath("Output/MediaGallery/FAB"):m_outDir);
}

void MotionGalleryPanel::reloadGrid(const QString& folderIn) {
    const QString folder=folderIn.isEmpty()?QString():QDir::cleanPath(folderIn);
    ++m_thumbGeneration;
    m_thumbQueue.clear();
    m_grid->clear();
    m_gridFolder=folder;
    if(folder.isEmpty() || !QFileInfo(folder).isDir()) {
        m_gridInfo->setText(folder.isEmpty()?QStringLiteral("Choose a pack"):QStringLiteral("%1 — not rendered yet").arg(QDir::toNativeSeparators(folder)));
        return;
    }
    QFileInfoList infos=QDir(folder).entryInfoList({"*.jpg","*.jpeg","*.png"},QDir::Files|QDir::NoSymLinks);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(infos.begin(),infos.end(),[&collator](const QFileInfo& a,const QFileInfo& b){return collator.compare(a.fileName(),b.fileName())<0;});
    QPixmap placeholder(m_grid->iconSize());
    placeholder.fill(QColor("#101826"));
    QStringList files;
    for(const auto& info:infos) {
        const QString status=m_slideStatus.value(info.fileName()).toString();
        auto* item=new QListWidgetItem(QIcon(placeholder),status.isEmpty()?info.fileName():QStringLiteral("%1\n%2").arg(info.fileName(),status),m_grid);
        item->setData(Qt::UserRole,info.absoluteFilePath());
        item->setToolTip(QDir::toNativeSeparators(info.absoluteFilePath())+(status.isEmpty()?QString():QStringLiteral("\nSlide is %1").arg(status)));
        item->setSizeHint(m_grid->gridSize());
        if(status==QLatin1String("stale"))item->setForeground(QColor("#f5b84b"));
        else if(status==QLatin1String("missing"))item->setForeground(QColor("#f0687a"));
        files<<info.absoluteFilePath();
    }
    m_thumbQueue=files;
    m_gridInfo->setText(QStringLiteral("%1  —  %2 image%3").arg(QDir::toNativeSeparators(folder)).arg(files.size()).arg(files.size()==1?"":"s"));
    m_gridInfo->setToolTip(QDir::toNativeSeparators(folder));
    const int generation=m_thumbGeneration;
    QTimer::singleShot(0,this,[this,generation]{if(generation==m_thumbGeneration)loadNextThumbnails();});
}

void MotionGalleryPanel::loadNextThumbnails() {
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

void MotionGalleryPanel::render() {
    if(isBusy() || !m_available || m_pack.isEmpty() || !QFileInfo(m_pack).isDir())return;
    QJsonObject args{{"pack_root",m_pack},{"force",m_force->isChecked()}};
    if(!design().isEmpty())args.insert("design",design());
    m_progress->setValue(0);
    m_current->clear();
    ++m_inspectGeneration;   // the summary being read is outdated once rendering starts
    m_call=m_dispatcher.invokeAsync("motion.gallery_render",args,Caller::Ui);
    setBusy(true);
    appendLog(LogLevel::Info,QStringLiteral("Rendering the gallery%1…").arg(m_force->isChecked()?QStringLiteral(" (all slides)"):QString()));
    connect(m_call,&ToolCall::logMessage,this,&MotionGalleryPanel::appendLog);
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){
        m_progress->setValue(int(p.overall*1000));
        m_current->setText(p.current);
    });
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_call=nullptr;
        if(result.cancelled)appendLog(LogLevel::Warning,"Cancelled.");
        else if(result.ok) {
            m_progress->setValue(1000);
            appendLog(LogLevel::Info,QStringLiteral("Done: %1 rendered, %2 reused.").arg(result.data.value("rendered").toInt()).arg(result.data.value("reused").toInt()));
        } else appendLog(LogLevel::Error,result.error);
        setBusy(false);
        refresh();
    });
}

void MotionGalleryPanel::setBusy(bool busy) {
    const bool hasPack=!m_pack.isEmpty() && QFileInfo(m_pack).isDir();
    m_render->setEnabled(!busy && m_available && hasPack);
    m_cancel->setEnabled(busy);
    m_design->setEnabled(!busy);
    m_force->setEnabled(!busy);
    m_openMotion->setEnabled(m_available && hasPack);
    m_openFolder->setEnabled(hasPack);
}

void MotionGalleryPanel::appendLog(LogLevel level,const QString& message) {
    const char* color=level==LogLevel::Error?"#f0687a":level==LogLevel::Warning?"#f5b84b":"#aeb6c0";
    m_log->appendHtml(QStringLiteral("<span style='color:#5c646e'>%1</span>&nbsp;&nbsp;<span style='color:%2'>%3</span>")
        .arg(QTime::currentTime().toString("HH:mm:ss"),QLatin1String(color),message.toHtmlEscaped()));
}
}
