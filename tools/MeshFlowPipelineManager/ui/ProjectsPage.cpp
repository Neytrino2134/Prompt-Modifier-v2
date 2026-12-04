#include "ProjectsPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/ToolDispatcher.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Projects/PackCreator.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProductCatalog.h"
#include "modules/Projects/ProjectStore.h"
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QColor statusColor(const QString& status) {
    if(status==QLatin1String("published"))return Theme::ok;
    if(status==QLatin1String("in_review"))return Theme::warning;
    if(status==QLatin1String("rejected"))return Theme::error;
    if(status==QLatin1String("draft"))return Theme::accent;
    return Theme::idle;
}
QPushButton* button(const QString& text,QWidget* parent) {
    auto* b=new QPushButton(text,parent);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    return b;
}
constexpr int RowHeight=52;
const QSize PreviewSize(80,45);
QToolButton* cellButton(const QString& icon,const QString& tip,QWidget* parent) {
    auto* b=new QToolButton(parent);
    b->setIcon(Theme::icon(icon,16));
    b->setIconSize({16,16});
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}
}

ProjectsPage::ProjectsPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("folder","Project Status","Every asset pack of the library: stages, publication state, dates and measured time.",&m_chip));
    auto* body=new QWidget(this);
    auto* column=new QVBoxLayout(body);
    column->setContentsMargins(18,16,18,16);
    column->setSpacing(12);

    auto* top=new QHBoxLayout;
    top->addWidget(new QLabel("Library",body));
    m_library=new QLineEdit(body);
    top->addWidget(m_library,1);
    auto* browse=button("Browse…",body);
    top->addWidget(browse);
    m_refresh=button("Refresh",body);
    top->addWidget(m_refresh);
    column->addLayout(top);
    m_summary=makeMutedLabel({},body);
    column->addWidget(m_summary);

    const QStringList stages=Projects::stageIds();
    QStringList headers{"Pack","Category","Assets"};
    for(const auto& id:stages)headers<<Projects::stageTitle(id);
    headers<<"Publication"<<"Published"<<"Preview"<<"Time";
    m_table=new QTableWidget(0,int(headers.size()),body);
    m_table->setHorizontalHeaderLabels(headers);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->setMinimumHeight(260);
    m_table->verticalHeader()->setDefaultSectionSize(RowHeight);
    m_table->setIconSize(PreviewSize);
    m_table->setToolTip("Double-click a pack to make it the Source");
    column->addWidget(m_table);

    auto* actions=new QHBoxLayout;
    m_open=button("Open Folder",body);
    m_use=button("Use as Source",body);
    m_enqueue=button("Add to Task Queue",body);
    for(auto* b:{m_open,m_use,m_enqueue})actions->addWidget(b);
    actions->addStretch(1);
    actions->addWidget(makeMutedLabel("✓ done  ◐ partly  – not yet",body));
    column->addLayout(actions);

    auto* box=new QGroupBox("Selected Pack",body);
    auto* editor=new QHBoxLayout(box);
    auto* form=new QFormLayout;
    m_selected=new QLabel(box);
    form->addRow("Pack",m_selected);
    m_status=new QComboBox(box);
    m_status->addItem("Automatic (from the upload record)","auto");
    for(const auto& state:Projects::publicationStates())m_status->addItem(Projects::publicationTitle(state),state);
    form->addRow("Publication",m_status);
    m_category=new QComboBox(box);
    m_category->setEditable(true);
    m_category->addItems(Projects::categoryPresets());
    form->addRow("Category",m_category);
    m_submitted=new QLineEdit(box);
    m_submitted->setPlaceholderText("yyyy-MM-dd");
    form->addRow("Submitted",m_submitted);
    m_published=new QLineEdit(box);
    m_published->setPlaceholderText("yyyy-MM-dd");
    form->addRow("Published",m_published);
    m_excluded=new QCheckBox("Do not count in statistics (test pack)",box);
    form->addRow(m_excluded);
    m_notes=new QPlainTextEdit(box);
    m_notes->setPlaceholderText("Notes");
    m_notes->setFixedHeight(64);
    form->addRow("Notes",m_notes);
    m_save=button("Save",box);
    form->addRow(m_save);
    editor->addLayout(form,1);
    m_stageDetails=new QPlainTextEdit(box);
    m_stageDetails->setReadOnly(true);
    m_stageDetails->setObjectName("log");
    m_stageDetails->setMinimumHeight(230);
    editor->addWidget(m_stageDetails,1);
    column->addWidget(box);
    column->addStretch(1);
    layout->addWidget(body,1);

    m_library->setText(QDir::toNativeSeparators(Projects::ProjectStore().library()));
    connect(browse,&QPushButton::clicked,this,[this]{
        const QString folder=QFileDialog::getExistingDirectory(this,"Choose the pack library",m_library->text());
        if(folder.isEmpty())return;
        m_library->setText(QDir::toNativeSeparators(folder));
        scan();
    });
    connect(m_refresh,&QPushButton::clicked,this,&ProjectsPage::scan);
    connect(m_library,&QLineEdit::returnPressed,this,&ProjectsPage::scan);
    connect(m_table,&QTableWidget::itemSelectionChanged,this,&ProjectsPage::showSelected);
    connect(m_save,&QPushButton::clicked,this,&ProjectsPage::saveSelected);
    connect(m_table,&QTableWidget::cellDoubleClicked,this,[this](int row,int){
        const auto* item=m_table->item(row,0);
        if(!item)return;
        const QString root=item->data(Qt::UserRole).toString();
        if(record(root).value("missing").toBool())return;
        emit sourceRequested(root);
        setChip(m_chip,QStringLiteral("Source: %1").arg(record(root).value("pack").toString()),ChipState::Ready);
    });
    connect(m_open,&QPushButton::clicked,this,[this]{
        for(const auto& root:selectedRoots().mid(0,3))QDesktopServices::openUrl(QUrl::fromLocalFile(root));
    });
    connect(m_use,&QPushButton::clicked,this,[this]{if(!selectedRoots().isEmpty())emit sourceRequested(selectedRoots().first());});
    connect(m_enqueue,&QPushButton::clicked,this,[this]{if(!selectedRoots().isEmpty())emit queueRequested(selectedRoots());});
    // Agent calls and the other pages change the same database.
    connect(&m_dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& tool,const ToolResult&){
        if(tool==QLatin1String("projects.scan") || tool==QLatin1String("projects.set_state") || tool==QLatin1String("projects.create_pack") || tool==QLatin1String("service.delete_pack") || tool==QLatin1String("service.restore_pack")
           || tool==QLatin1String("products.save") || tool==QLatin1String("products.remove"))reload();
    });
    reload();
}

void ProjectsPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(!m_scanned)scan();
}

void ProjectsPage::scan() {
    if(m_scanning)return;
    m_scanning=true;
    m_scanned=true;
    m_refresh->setEnabled(false);
    setChip(m_chip,"Scanning…",ChipState::Busy);
    auto* call=m_dispatcher.invokeAsync("projects.scan",{{"folder",QDir::fromNativeSeparators(m_library->text().trimmed())}},Caller::Ui);
    connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_scanning=false;
        m_refresh->setEnabled(true);
        if(!result.ok) {setChip(m_chip,"Scan failed",ChipState::Error);m_summary->setText(result.error);return;}
        reload();
    });
}

void ProjectsPage::reload() {
    const Projects::ProjectStore store;
    const auto keep=selectedRoots();
    m_packs=store.packs();
    const auto stats=Projects::statistics(m_packs);
    QStringList counts;
    for(const auto& value:stats.value("publication").toArray()) {
        const auto s=value.toObject();
        if(s.value("packs").toInt())counts<<QStringLiteral("%1: %2").arg(s.value("title").toString()).arg(s.value("packs").toInt());
    }
    m_summary->setText(m_packs.isEmpty()?QStringLiteral("No packs yet. Choose the library folder and press Refresh.")
        :QStringLiteral("%1 pack(s) counted · %2 unique assets · %3 · scanned %4").arg(stats.value("packs").toInt()).arg(stats.value("assets").toInt())
             .arg(counts.join(", "),store.updatedAt().replace('T',' ')));
    if(!m_scanning)setChip(m_chip,QStringLiteral("%1 packs").arg(m_packs.size()),m_packs.isEmpty()?ChipState::Idle:ChipState::Ready);

    const QSignalBlocker blocker(m_table);
    m_table->setRowCount(int(m_packs.size()));
    const auto stages=Projects::stageIds();
    const auto catalog=Projects::ProductCatalog().products();
    for(int r=0;r<m_packs.size();++r) {
        const auto pack=m_packs.at(r).toObject();
        const bool dim=pack.value("excluded").toBool() || pack.value("missing").toBool();
        int c=0;
        const auto cell=[this,r,&c,dim](const QString& text,const QString& tip={},const QColor& color={},bool centre=false) {
            auto* item=new QTableWidgetItem(text);
            item->setToolTip(tip);
            if(centre)item->setTextAlignment(Qt::AlignCenter);
            if(dim)item->setForeground(Theme::idle);
            else if(color.isValid())item->setForeground(color);
            m_table->setItem(r,c++,item);
            return item;
        };
        QString name=pack.value("pack").toString();
        if(pack.value("missing").toBool())name+=QStringLiteral("  (missing)");
        else if(pack.value("excluded").toBool())name+=QStringLiteral("  (not counted)");
        const bool finished=pack.value("blender_phases").toObject().value("finished").toBool();
        QStringList about{pack.value("title").toString(),pack.value("blender_phases").toObject().value("summary").toString()};
        if(finished)about<<QStringLiteral("Finished · Завершен");
        about.removeAll(QString());
        cell(name,about.join('\n'),finished?Theme::ok:QColor())->setData(Qt::UserRole,pack.value("root").toString());
        const QString category=pack.value("category").toString();
        cell(category.isEmpty()?QStringLiteral("—"):category,category);
        const int assets=pack.value("assets").toInt();
        cell(assets?QString::number(assets):QStringLiteral("—"),pack.value("assets_source").toString(),{},true);
        const auto states=pack.value("stages").toObject();
        for(const auto& id:stages) {
            const auto stage=states.value(id).toObject();
            const QString state=stage.value("state").toString();
            const bool done=state==QLatin1String("done"),partial=state==QLatin1String("partial");
            QStringList tip{Projects::stageTitle(id)};
            if(!stage.value("detail").toString().isEmpty())tip<<stage.value("detail").toString();
            if(stage.value("seconds").isDouble())tip<<Projects::durationText(stage.value("seconds").toDouble());
            if(!stage.value("last_at").toString().isEmpty())tip<<stage.value("last_at").toString().replace('T',' ');
            cell(done?QStringLiteral("✓"):partial?QStringLiteral("◐"):QStringLiteral("–"),tip.join('\n'),done?Theme::ok:partial?Theme::warning:Theme::idle,true);
        }
        const auto publication=pack.value("publication").toObject();
        const QString status=publication.value("status").toString();
        cell(Projects::publicationTitle(status),publication.value("source").toString()==QLatin1String("manual")?QStringLiteral("Set by you"):QStringLiteral("From the upload record"),statusColor(status));
        const QString root=pack.value("root").toString();
        // The item keeps the row selectable; the widget over it carries the mark and the buttons.
        const int published=c;
        cell({});
        m_table->setCellWidget(r,published,publishedCell(root,publication,Projects::productOfPack(catalog,root).value("url").toString()));
        QString image;
        const QIcon preview=thumbnail(root,&image);
        auto* picture=cell(preview.isNull()?QStringLiteral("—"):QString(),
                           preview.isNull()?QStringLiteral("No 01_Thumbnail image in the pack's gallery (Output\\MediaGallery\\FAB or MediaGallery\\FAB)"):QDir::toNativeSeparators(image),{},preview.isNull());
        picture->setIcon(preview);
        const double seconds=pack.value("machine_seconds").toDouble();
        cell(seconds>0?Projects::durationText(seconds):QStringLiteral("—"),"Measured machine time of all stages");
    }
    for(int r=0;r<m_table->rowCount();++r)
        if(keep.contains(m_table->item(r,0)->data(Qt::UserRole).toString()))
            for(int c=0;c<m_table->columnCount();++c)m_table->item(r,c)->setSelected(true);
    // ResizeToContents measures items only; the column of buttons needs the widgets' width.
    m_table->resizeColumnsToContents();
    m_table->setFixedHeight(qBound(160,m_table->horizontalHeader()->sizeHint().height()+m_table->rowCount()*RowHeight+20,520));
    m_editing.clear(); // show the stored values again
    showSelected();
}

QWidget* ProjectsPage::publishedCell(const QString& root,const QJsonObject& publication,const QString& link) {
    auto* cell=new QWidget(m_table);
    auto* row=new QHBoxLayout(cell);
    row->setContentsMargins(6,0,6,0);
    row->setSpacing(2);
    const bool done=publication.value("status").toString()==QLatin1String("published");
    const QString date=publication.value("published_at").toString().left(10);
    auto* mark=new QLabel(done?QStringLiteral("✓"):QStringLiteral("–"),cell);
    mark->setFixedWidth(18);
    mark->setAlignment(Qt::AlignCenter);
    mark->setStyleSheet(QStringLiteral("color:%1;font-size:15px;font-weight:700;background:transparent;").arg((done?Theme::ok:Theme::idle).name()));
    mark->setToolTip(!done?QStringLiteral("Not published"):date.isEmpty()?QStringLiteral("Published"):QStringLiteral("Published %1").arg(date));
    row->addWidget(mark);
    const QString none=QStringLiteral("No store link yet: add it in Statistics → Products");
    auto* copy=cellButton("copy",link.isEmpty()?none:QStringLiteral("Copy link\n%1").arg(link),cell);
    auto* browser=cellButton("link",link.isEmpty()?none:QStringLiteral("Open in browser\n%1").arg(link),cell);
    auto* folder=cellButton("folder",QStringLiteral("Open the pack folder in Explorer"),cell);
    copy->setEnabled(!link.isEmpty());
    browser->setEnabled(!link.isEmpty());
    folder->setEnabled(QFileInfo(root).isDir());
    for(auto* b:{copy,browser,folder})row->addWidget(b);
    connect(copy,&QToolButton::clicked,this,[this,copy,link]{
        QGuiApplication::clipboard()->setText(link);
        QToolTip::showText(copy->mapToGlobal(QPoint(0,copy->height())),QStringLiteral("Link copied"),copy);
        setChip(m_chip,"Link copied",ChipState::Ready);
    });
    connect(browser,&QToolButton::clicked,this,[this,link]{
        if(!QDesktopServices::openUrl(QUrl(link)))setChip(m_chip,"The browser could not be opened",ChipState::Error);
    });
    connect(folder,&QToolButton::clicked,this,[this,root]{
        if(!QDesktopServices::openUrl(QUrl::fromLocalFile(root)))setChip(m_chip,"The folder could not be opened",ChipState::Error);
    });
    return cell;
}

QIcon ProjectsPage::thumbnail(const QString& root,QString* file) {
    const auto found=QDir(Market::fabGallery(root).path).entryInfoList({"01_Thumbnail*.jpg","01_Thumbnail*.jpeg","01_Thumbnail*.png"},QDir::Files,QDir::Name);
    if(found.isEmpty())return {};
    *file=found.first().absoluteFilePath();
    const QString key=*file+'|'+QString::number(found.first().lastModified().toMSecsSinceEpoch());
    if(const auto cached=m_thumbnails.constFind(key);cached!=m_thumbnails.cend())return *cached;
    QImageReader reader(*file);
    reader.setAutoTransform(true);
    const QSize size=reader.size();
    // Decoded small: the gallery images are large. Twice the cell size stays sharp on scaled screens.
    if(size.isValid())reader.setScaledSize(size.scaled(PreviewSize*2,Qt::KeepAspectRatio));
    const QImage image=reader.read();
    if(image.isNull())return {};
    QIcon icon;
    const QPixmap pixmap=QPixmap::fromImage(image);
    // The same picture when the row is selected, without the highlight tint.
    for(const auto mode:{QIcon::Normal,QIcon::Selected,QIcon::Disabled})icon.addPixmap(pixmap,mode);
    m_thumbnails.insert(key,icon);
    return icon;
}

QStringList ProjectsPage::selectedRoots() const {
    QStringList roots;
    if(!m_table->selectionModel())return roots;
    for(const auto& index:m_table->selectionModel()->selectedRows())
        if(auto* item=m_table->item(index.row(),0))roots<<item->data(Qt::UserRole).toString();
    return roots;
}
QJsonObject ProjectsPage::record(const QString& root) const {
    for(const auto& value:m_packs)if(value.toObject().value("root").toString()==root)return value.toObject();
    return {};
}

void ProjectsPage::showSelected() {
    const auto roots=selectedRoots();
    const bool one=roots.size()==1;
    for(auto* b:{m_open,m_use,m_enqueue})b->setEnabled(!roots.isEmpty());
    const auto pack=one?record(roots.first()):QJsonObject();
    const bool editable=one && !pack.value("missing").toBool();
    for(QWidget* w:std::initializer_list<QWidget*>{m_status,m_category,m_submitted,m_published,m_excluded,m_notes,m_save})w->setEnabled(editable);
    if(one && roots.first()==m_editing)return;
    m_editing=one?roots.first():QString();
    m_selected->setText(one?pack.value("pack").toString():roots.isEmpty()?QStringLiteral("Select a pack"):QStringLiteral("%1 packs selected").arg(roots.size()));
    const auto publication=pack.value("publication").toObject();
    const bool manual=publication.value("source").toString()==QLatin1String("manual");
    m_status->setCurrentIndex(manual?qMax(0,m_status->findData(publication.value("status").toString())):0);
    m_submitted->setText(publication.value("submitted_at").toString().left(10));
    m_published->setText(publication.value("published_at").toString().left(10));
    m_excluded->setChecked(pack.value("excluded").toBool());
    m_notes->setPlainText(pack.value("notes").toString());
    m_category->setEditText(pack.value("category").toString());
    QStringList lines;
    if(one) {
        lines<<QDir::toNativeSeparators(pack.value("root").toString());
        if(!pack.value("title").toString().isEmpty())lines<<pack.value("title").toString();
        lines<<QStringLiteral("Unique assets: %1 (%2) · meshes: %3").arg(pack.value("assets").toInt()).arg(pack.value("assets_source").toString()).arg(pack.value("meshes").toInt());
        lines<<QStringLiteral("First activity: %1").arg(pack.value("first_activity").toString().replace('T',' '))
             <<QStringLiteral("Last activity:  %1").arg(pack.value("last_activity").toString().replace('T',' '))<<QString();
        const auto states=pack.value("stages").toObject();
        for(const auto& id:Projects::stageIds()) {
            const auto stage=states.value(id).toObject();
            const auto seconds=stage.value("seconds");
            lines<<QStringLiteral("%1  %2  %3  %4").arg(Projects::stageTitle(id),-10).arg(stage.value("state").toString(),-8)
                       .arg(seconds.isDouble()?Projects::durationText(seconds.toDouble()):QStringLiteral("no data"),-14).arg(stage.value("detail").toString());
        }
    }
    m_stageDetails->setPlainText(lines.join('\n'));
}

void ProjectsPage::saveSelected() {
    if(m_editing.isEmpty())return;
    const auto publication=record(m_editing).value("publication").toObject();
    QJsonObject args{{"pack_root",m_editing},{"status",m_status->currentData().toString()},{"excluded",m_excluded->isChecked()},
                     {"notes",m_notes->toPlainText().trimmed()},{"category",m_category->currentText().trimmed()},{"stamp",false}};
    // An automatic submit date stays automatic unless it was edited.
    if(m_submitted->text().trimmed()!=publication.value("submitted_at").toString().left(10))args.insert("submitted_at",m_submitted->text().trimmed());
    args.insert("published_at",m_published->text().trimmed());
    auto* call=m_dispatcher.invokeAsync("projects.set_state",args,Caller::Ui);
    connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
        if(!result.ok)QMessageBox::warning(this,"Project Status",result.error);
    });
}
}
