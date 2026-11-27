#include "ServicePage.h"
#include "MeshFlowTheme.h"
#include "PackBackupPanel.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/Projects/ProjectStore.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
enum Column {File,Folder,Kind,Size,Modified};
constexpr int EntryRole=Qt::UserRole;     // index into m_files
constexpr int SortRole=Qt::UserRole+1;
class SortItem final : public QTableWidgetItem {
public:
    using QTableWidgetItem::QTableWidgetItem;
    bool operator<(const QTableWidgetItem& other) const override {
        const auto a=data(SortRole),b=other.data(SortRole);
        return a.isValid() && b.isValid()?a.toLongLong()<b.toLongLong():text().compare(other.text(),Qt::CaseInsensitive)<0;
    }
};
QString sizeText(double bytes) {
    if(bytes>=1073741824.0)return QStringLiteral("%1 GB").arg(bytes/1073741824.0,0,'f',2);
    return QStringLiteral("%1 MB").arg(bytes/1048576.0,0,'f',1);
}
// The first folder below the searched one: the pack, when the catalog was searched.
QString groupOf(const QString& root,const QString& path) {
    const QString relative=QDir(root).relativeFilePath(path);
    return relative.contains('/')?relative.section('/',0,0):QStringLiteral(".");
}
QPushButton* makeButton(const QString& text,const QString& icon,QWidget* parent) {
    auto* button=new QPushButton(text,parent);
    if(!icon.isEmpty())button->setIcon(Theme::icon(icon,16));
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    return button;
}
}

ServicePage::ServicePage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    QLabel* chip=nullptr;
    layout->addWidget(makePageHeader("scan","Service",
        "Temporary Blender files in any folder; deleting whole asset packs with backups and restoring them.",&chip,this));
    setChip(chip,QStringLiteral("Ready"),ChipState::Ready);
    auto* tabs=new QTabWidget(this);
    auto* temporary=new QWidget(tabs);
    auto* body=new QVBoxLayout(temporary);
    body->setContentsMargins(0,10,0,0);
    body->setSpacing(12);
    tabs->addTab(temporary,"Temporary files");
    m_packs=new PackBackupPanel(dispatcher,tabs);
    tabs->addTab(m_packs,"Packs and backups");
    auto* frame=new QVBoxLayout;
    frame->setContentsMargins(18,12,18,16);
    frame->addWidget(tabs);
    layout->addLayout(frame,1);

    auto* search=new QGroupBox("Search",this);
    auto* column=new QVBoxLayout(search);
    column->setSpacing(8);
    auto* where=new QHBoxLayout;
    where->addWidget(new QLabel("Folder",search));
    m_folder=new QLineEdit(search);
    m_folder->setPlaceholderText("Folder to search, subfolders included");
    where->addWidget(m_folder,1);
    m_catalog=makeButton("Pack catalog","archive",search);
    m_pack=makeButton("Selected pack","folder",search);
    auto* browseButton=makeButton("Browse…","folder",search);
    for(auto* b:{m_catalog,m_pack,browseButton})where->addWidget(b);
    column->addLayout(where);
    auto* what=new QHBoxLayout;
    what->setSpacing(16);
    m_backups=new QCheckBox("Backup saves *.blendN",search);
    m_autosaves=new QCheckBox("Autosaves *.blendAutosaveN",search);
    m_sources=new QCheckBox("Also search !SourceFiles",search);
    m_backups->setChecked(true);
    m_autosaves->setChecked(true);
    for(auto* c:{m_backups,m_autosaves,m_sources})what->addWidget(c);
    what->addStretch(1);
    m_cancel=makeButton("Cancel","close",search);
    m_scan=makeButton("Scan","scan",search);
    UI::Design::role(m_scan,"primary");
    m_scan->setMinimumWidth(140);
    what->addWidget(m_cancel);
    what->addWidget(m_scan);
    column->addLayout(what);
    m_status=makeMutedLabel("Nothing is deleted by a scan. Links and junctions are not followed.",search);
    column->addWidget(m_status);
    body->addWidget(search);

    auto* results=new QGroupBox("Found files",this);
    auto* list=new QVBoxLayout(results);
    list->setSpacing(8);
    auto* filters=new QHBoxLayout;
    m_group=new QComboBox(results);
    m_group->setMinimumWidth(320);
    m_filter=new QLineEdit(results);
    m_filter->setPlaceholderText("Filter by name or path");
    m_filter->setClearButtonEnabled(true);
    auto* all=makeButton("Check all","",results);
    auto* none=makeButton("Check none","",results);
    filters->addWidget(m_group);
    filters->addWidget(m_filter,1);
    filters->addWidget(all);
    filters->addWidget(none);
    list->addLayout(filters);
    m_table=new QTableWidget(0,5,results);
    m_table->setHorizontalHeaderLabels({"File","Folder","Type","Size","Modified"});
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(File,QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(Folder,QHeaderView::Stretch);
    for(const int c:{int(Kind),int(Size),int(Modified)})m_table->horizontalHeader()->setSectionResizeMode(c,QHeaderView::ResizeToContents);
    m_table->setSortingEnabled(true);
    m_table->setStyleSheet(
        "QTableView::indicator{width:13px;height:13px;border:1px solid #5b7a99;border-radius:3px;}"
        "QTableView::indicator:checked{background:#12a9e0;border-color:#12a9e0;}");
    list->addWidget(m_table,1);
    auto* actions=new QHBoxLayout;
    m_summary=new QLabel("No scan yet",results);
    actions->addWidget(m_summary,1);
    m_open=makeButton("Open folder","folder",results);
    m_permanent=new QCheckBox("Delete permanently",results);
    m_permanent->setToolTip("Off: the files go to the Recycle Bin");
    m_delete=makeButton({},"close",results);
    actions->addWidget(m_open);
    actions->addWidget(m_permanent);
    actions->addWidget(m_delete);
    list->addLayout(actions);
    body->addWidget(results,1);

    const QString library=Projects::ProjectStore().library();
    m_folder->setText(QDir::toNativeSeparators(QSettings().value("service/folder",library).toString()));
    connect(m_catalog,&QPushButton::clicked,this,[this]{m_folder->setText(QDir::toNativeSeparators(Projects::ProjectStore().library()));});
    connect(m_pack,&QPushButton::clicked,this,[this]{m_folder->setText(QDir::toNativeSeparators(m_source));});
    connect(browseButton,&QPushButton::clicked,this,&ServicePage::browse);
    connect(m_scan,&QPushButton::clicked,this,&ServicePage::scan);
    connect(m_folder,&QLineEdit::returnPressed,this,&ServicePage::scan);
    connect(m_cancel,&QPushButton::clicked,this,[this]{if(m_call)m_call->cancel();});
    connect(m_group,&QComboBox::currentIndexChanged,this,&ServicePage::applyFilter);
    connect(m_filter,&QLineEdit::textChanged,this,&ServicePage::applyFilter);
    connect(all,&QPushButton::clicked,this,[this]{checkShown(true);});
    connect(none,&QPushButton::clicked,this,[this]{checkShown(false);});
    connect(m_table,&QTableWidget::itemChanged,this,&ServicePage::updateSummary);
    connect(m_table,&QTableWidget::itemSelectionChanged,this,&ServicePage::updateSummary);
    connect(m_table,&QTableWidget::cellDoubleClicked,this,&ServicePage::openSelected);
    connect(m_open,&QPushButton::clicked,this,&ServicePage::openSelected);
    connect(m_delete,&QPushButton::clicked,this,&ServicePage::remove);
    connect(m_permanent,&QCheckBox::toggled,this,&ServicePage::updateSummary);
    setSource({});
    updateSummary();
}

bool ServicePage::isBusy() const {return m_call!=nullptr || m_packs->isBusy();}

void ServicePage::setSource(const QString& root) {
    m_source=root;
    m_pack->setEnabled(!root.isEmpty());
    m_pack->setToolTip(root.isEmpty()?QStringLiteral("Choose a pack in the window header first"):QDir::toNativeSeparators(root));
}

void ServicePage::browse() {
    const auto folder=QFileDialog::getExistingDirectory(this,"Choose the folder to search",m_folder->text());
    if(!folder.isEmpty())m_folder->setText(QDir::toNativeSeparators(folder));
}

void ServicePage::scan() {
    if(m_call)return;
    if(!m_backups->isChecked() && !m_autosaves->isChecked()) {m_status->setText("Check at least one file type.");return;}
    const QString folder=QDir::fromNativeSeparators(m_folder->text().trimmed());
    m_status->setText("Scanning…");
    m_call=m_dispatcher.invokeAsync("service.scan_temp",{{"folder",folder},{"backups",m_backups->isChecked()},
        {"autosaves",m_autosaves->isChecked()},{"include_sources",m_sources->isChecked()}},Caller::Ui);
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){m_status->setText(p.current);});
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_call=nullptr;
        if(result.ok || result.cancelled) {
            if(result.ok)QSettings().setValue("service/folder",result.data.value("folder").toString());
            showResult(result.data);
            m_status->setText(QStringLiteral("%1%2 folder(s) searched in %3").arg(result.cancelled?QStringLiteral("Cancelled: "):QString())
                .arg(result.data.value("folders").toInt()).arg(QDir::toNativeSeparators(result.data.value("folder").toString())));
        } else m_status->setText(result.error);
        updateSummary();
    });
    updateSummary();
}

void ServicePage::showResult(const QJsonObject& data) {
    m_scanned=data.value("folder").toString();
    m_files=data.value("files").toArray();
    const QSignalBlocker blocker(m_table);
    m_table->setSortingEnabled(false);
    m_table->setRowCount(int(m_files.size()));
    QMap<QString,QPair<int,qint64>> groups;
    qint64 total=0;
    for(int i=0;i<m_files.size();++i) {
        const auto file=m_files.at(i).toObject();
        const QString path=file.value("path").toString();
        const qint64 bytes=file.value("bytes").toInteger(),modified=file.value("modified").toInteger();
        auto& group=groups[groupOf(m_scanned,path)];
        ++group.first;
        group.second+=bytes;
        total+=bytes;
        auto* name=new SortItem(QFileInfo(path).fileName());
        name->setData(EntryRole,i);
        name->setCheckState(Qt::Checked);
        name->setToolTip(QDir::toNativeSeparators(path));
        m_table->setItem(i,File,name);
        m_table->setItem(i,Folder,new SortItem(QDir::toNativeSeparators(QDir(m_scanned).relativeFilePath(QFileInfo(path).absolutePath()))));
        m_table->setItem(i,Kind,new SortItem(file.value("kind").toString()==QLatin1String("autosave")?"Autosave":"Backup"));
        auto* size=new SortItem(sizeText(bytes));
        size->setData(SortRole,bytes);
        size->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
        m_table->setItem(i,Size,size);
        auto* time=new SortItem(QDateTime::fromMSecsSinceEpoch(modified).toString("yyyy-MM-dd HH:mm"));
        time->setData(SortRole,modified);
        m_table->setItem(i,Modified,time);
    }
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(Size,Qt::DescendingOrder);
    const QSignalBlocker groupBlocker(m_group);
    m_group->clear();
    m_group->addItem(QStringLiteral("All folders  ·  %1 file(s)  ·  %2").arg(m_files.size()).arg(sizeText(total)),QString());
    QStringList names=groups.keys();
    std::stable_sort(names.begin(),names.end(),[&groups](const QString& a,const QString& b){return groups[a].second>groups[b].second;});
    for(const auto& group:names)
        m_group->addItem(QStringLiteral("%1  ·  %2 file(s)  ·  %3").arg(group==QLatin1String(".")?QStringLiteral("(this folder)"):group)
                             .arg(groups[group].first).arg(sizeText(groups[group].second)),group);
    applyFilter();
}

void ServicePage::applyFilter() {
    const QString group=m_group->currentData().toString(),text=m_filter->text().trimmed();
    for(int row=0;row<m_table->rowCount();++row) {
        const auto* name=m_table->item(row,File);
        if(!name)continue;
        const QString path=m_files.at(name->data(EntryRole).toInt()).toObject().value("path").toString();
        const bool shown=(group.isEmpty() || groupOf(m_scanned,path)==group)
            && (text.isEmpty() || QDir::toNativeSeparators(path).contains(text,Qt::CaseInsensitive) || path.contains(text,Qt::CaseInsensitive));
        m_table->setRowHidden(row,!shown);
    }
    updateSummary();
}

void ServicePage::checkShown(bool checked) {
    {
        const QSignalBlocker blocker(m_table);
        for(int row=0;row<m_table->rowCount();++row)
            if(!m_table->isRowHidden(row))m_table->item(row,File)->setCheckState(checked?Qt::Checked:Qt::Unchecked);
    }
    m_table->viewport()->update();
    updateSummary();
}

// Only what is both checked and on screen is ever deleted.
QJsonArray ServicePage::checkedShown() const {
    QJsonArray files;
    for(int row=0;row<m_table->rowCount();++row) {
        const auto* name=m_table->item(row,File);
        if(name && !m_table->isRowHidden(row) && name->checkState()==Qt::Checked)files.append(m_files.at(name->data(EntryRole).toInt()));
    }
    return files;
}

void ServicePage::updateSummary() {
    const auto chosen=checkedShown();
    double bytes=0;
    for(const auto& file:chosen)bytes+=file.toObject().value("bytes").toDouble();
    if(m_scanned.isEmpty())m_summary->setText("No scan yet");
    else if(m_files.isEmpty())m_summary->setText("No temporary files found.");
    else m_summary->setText(QStringLiteral("Checked and shown: %1 file(s), %2").arg(chosen.size()).arg(sizeText(bytes)));
    m_delete->setText(m_permanent->isChecked()?QStringLiteral("Delete checked"):QStringLiteral("Move checked to Recycle Bin"));
    m_delete->setEnabled(!m_call && !chosen.isEmpty());
    m_open->setEnabled(!m_table->selectedItems().isEmpty());
    m_scan->setEnabled(!m_call);
    m_cancel->setVisible(m_call);
}

void ServicePage::openSelected() {
    const int row=m_table->currentRow();
    if(row<0 || !m_table->item(row,File))return;
    const QString path=m_files.at(m_table->item(row,File)->data(EntryRole).toInt()).toObject().value("path").toString();
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}

void ServicePage::remove() {
    const auto chosen=checkedShown();
    if(m_call || chosen.isEmpty())return;
    const bool permanent=m_permanent->isChecked();
    double bytes=0;
    for(const auto& file:chosen)bytes+=file.toObject().value("bytes").toDouble();
    const auto answer=QMessageBox::warning(this,"Service",
        QStringLiteral("%1 %2 temporary file(s), %3, found in %4?\n\n%5 Close Blender if it has one of these files open.")
            .arg(permanent?QStringLiteral("Permanently delete"):QStringLiteral("Move to the Recycle Bin")).arg(chosen.size())
            .arg(sizeText(bytes),QDir::toNativeSeparators(m_scanned),
                 permanent?QStringLiteral("They cannot be restored."):QStringLiteral("They can be restored from the Recycle Bin.")),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel);
    if(answer!=QMessageBox::Yes)return;
    m_status->setText("Removing…");
    m_call=m_dispatcher.invokeAsync("service.delete_temp",{{"files",chosen},{"recycle_bin",!permanent}},Caller::Ui);
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){m_status->setText(QStringLiteral("Removing %1").arg(p.current));});
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_call=nullptr;
        const auto errors=result.data.value("errors").toArray();
        const QString done=result.ok || result.cancelled
            ?QStringLiteral("%1 file(s), %2 removed%3").arg(result.data.value("deleted").toInt())
                 .arg(sizeText(result.data.value("deleted_bytes").toDouble()),
                      errors.isEmpty()?QString():QStringLiteral("; %1 not removed: %2").arg(errors.size()).arg(errors.first().toString()))
            :result.error;
        // The list is read again so it shows what is really left.
        const QString folder=m_scanned;
        m_folder->setText(QDir::toNativeSeparators(folder));
        scan();
        if(m_call)connect(m_call,&ToolCall::finished,this,[this,done](const ToolResult&){m_status->setText(done);});
    });
    updateSummary();
}
}
