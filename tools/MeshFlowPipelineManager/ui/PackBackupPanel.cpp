#include "PackBackupPanel.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/ToolDispatcher.h"
#include "modules/Cleanup/PackBackup.h"
#include "modules/Projects/PackInspector.h"
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStorageInfo>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QString sizeText(double bytes) {
    if(bytes>=1073741824.0)return QStringLiteral("%1 GB").arg(bytes/1073741824.0,0,'f',2);
    return QStringLiteral("%1 MB").arg(bytes/1048576.0,0,'f',1);
}
QPushButton* makeButton(const QString& text,const QString& icon,QWidget* parent) {
    auto* button=new QPushButton(text,parent);
    if(!icon.isEmpty())button->setIcon(Theme::icon(icon,16));
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    return button;
}
QTableWidget* makeTable(const QStringList& headers,int stretch,QWidget* parent) {
    auto* table=new QTableWidget(0,int(headers.size()),parent);
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    for(int c=0;c<headers.size();++c)
        table->horizontalHeader()->setSectionResizeMode(c,c==stretch?QHeaderView::Stretch:QHeaderView::ResizeToContents);
    table->setMinimumHeight(150);
    return table;
}
void setCell(QTableWidget* table,int row,int column,const QString& text,const QColor& color={}) {
    auto* item=new QTableWidgetItem(text);
    item->setToolTip(text);
    if(color.isValid())item->setForeground(color);
    table->setItem(row,column,item);
}
}

PackBackupPanel::PackBackupPanel(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,10,0,0);
    layout->setSpacing(12);

    auto* packs=new QGroupBox("Asset packs",this);
    auto* packLayout=new QVBoxLayout(packs);
    packLayout->addWidget(makeMutedLabel("Deletes the whole pack folder and removes it from the statistics. With a backup it can be restored below.",packs));
    m_packTable=makeTable({"Pack","Assets","Listing","Files","Size"},0,packs);
    // Unchecked boxes must be visible on the dark table.
    m_packTable->setStyleSheet(
        "QTableView::indicator{width:13px;height:13px;border:1px solid #5b7a99;border-radius:3px;}"
        "QTableView::indicator:checked{background:#12a9e0;border-color:#12a9e0;}");
    packLayout->addWidget(m_packTable,1);
    auto* packButtons=new QHBoxLayout;
    m_refresh=makeButton("Refresh","reload",packs);
    m_openPack=makeButton("Open folder","folder",packs);
    m_delete=makeButton("Delete checked packs…","close",packs);
    m_delete->setStyleSheet("QPushButton:enabled{color:#f0687a;}");
    packButtons->addWidget(m_refresh);
    packButtons->addWidget(m_openPack);
    packButtons->addStretch(1);
    packButtons->addWidget(m_delete);
    packLayout->addLayout(packButtons);
    layout->addWidget(packs,3);

    auto* settings=new QGroupBox("Backup settings",this);
    auto* settingsLayout=new QVBoxLayout(settings);
    auto* where=new QHBoxLayout;
    where->addWidget(new QLabel("Backup folder",settings));
    m_folder=new QLineEdit(settings);
    where->addWidget(m_folder,1);
    auto* browse=makeButton("Browse…","folder",settings);
    auto* reset=makeButton("Default","reload",settings);
    reset->setToolTip(QDir::toNativeSeparators(Cleanup::BackupSettings::defaultFolder()));
    auto* open=makeButton("Open backups folder","folder",settings);
    for(auto* b:{browse,reset,open})where->addWidget(b);
    settingsLayout->addLayout(where);
    auto* options=new QHBoxLayout;
    m_enabled=new QCheckBox("Back a pack up before deleting it",settings);
    options->addWidget(m_enabled);
    options->addStretch(1);
    m_space=makeMutedLabel({},settings);
    m_space->setWordWrap(false);
    options->addWidget(m_space);
    settingsLayout->addLayout(options);
    layout->addWidget(settings);

    auto* deleted=new QGroupBox("Deleted packs",this);
    auto* deletedLayout=new QVBoxLayout(deleted);
    m_backupTable=makeTable({"Pack","Deleted","Size","Original folder","State"},3,deleted);
    deletedLayout->addWidget(m_backupTable,1);
    auto* backupButtons=new QHBoxLayout;
    m_status=makeMutedLabel({},deleted);
    backupButtons->addWidget(m_status,1);
    m_cancel=makeButton("Cancel","close",deleted);
    m_restore=makeButton("Restore pack","reload",deleted);
    m_remove=makeButton("Delete backup…","close",deleted);
    for(auto* b:{m_cancel,m_restore,m_remove})backupButtons->addWidget(b);
    deletedLayout->addLayout(backupButtons);
    layout->addWidget(deleted,2);

    const auto saved=Cleanup::BackupSettings::load();
    m_folder->setText(QDir::toNativeSeparators(saved.folder));
    m_enabled->setChecked(saved.enabled);
    connect(m_folder,&QLineEdit::editingFinished,this,[this]{saveSettings();reload();});
    connect(m_enabled,&QCheckBox::toggled,this,&PackBackupPanel::saveSettings);
    connect(browse,&QPushButton::clicked,this,&PackBackupPanel::chooseFolder);
    connect(reset,&QPushButton::clicked,this,[this]{
        m_folder->setText(QDir::toNativeSeparators(Cleanup::BackupSettings::defaultFolder()));
        saveSettings();
        reload();
    });
    connect(open,&QPushButton::clicked,this,&PackBackupPanel::openBackups);
    connect(m_refresh,&QPushButton::clicked,this,&PackBackupPanel::reload);
    connect(m_openPack,&QPushButton::clicked,this,[this]{
        const int row=m_packTable->currentRow();
        if(row>=0 && row<m_packs.size())QDesktopServices::openUrl(QUrl::fromLocalFile(m_packs.at(row).toObject().value("root").toString()));
    });
    connect(m_delete,&QPushButton::clicked,this,&PackBackupPanel::deletePacks);
    connect(m_restore,&QPushButton::clicked,this,&PackBackupPanel::restore);
    connect(m_remove,&QPushButton::clicked,this,&PackBackupPanel::deleteBackup);
    connect(m_cancel,&QPushButton::clicked,this,[this]{m_pending.clear();if(m_call)m_call->cancel();});
    connect(m_packTable,&QTableWidget::itemChanged,this,&PackBackupPanel::updateButtons);
    connect(m_packTable,&QTableWidget::itemSelectionChanged,this,&PackBackupPanel::updateButtons);
    connect(m_backupTable,&QTableWidget::itemSelectionChanged,this,&PackBackupPanel::updateButtons);
    saveSettings();
}

void PackBackupPanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(!m_listed && !m_call)reload();
}

void PackBackupPanel::saveSettings() {
    Cleanup::BackupSettings settings;
    settings.folder=QDir::fromNativeSeparators(m_folder->text().trimmed());
    if(settings.folder.isEmpty()) {
        settings.folder=Cleanup::BackupSettings::defaultFolder();
        m_folder->setText(QDir::toNativeSeparators(settings.folder));
    }
    settings.enabled=m_enabled->isChecked();
    settings.save();
    QString existing=settings.folder;
    while(!existing.isEmpty() && !QDir(existing).exists() && QDir(existing).absolutePath()!=QFileInfo(existing).absolutePath())
        existing=QFileInfo(existing).absolutePath();
    const QStorageInfo drive(existing);
    m_space->setText(drive.isValid()?QStringLiteral("%1 free on %2").arg(sizeText(double(drive.bytesAvailable())),QDir::toNativeSeparators(drive.rootPath()))
                                    :QString());
    updateButtons();
}

void PackBackupPanel::chooseFolder() {
    const auto folder=QFileDialog::getExistingDirectory(this,"Choose the backup folder",m_folder->text());
    if(folder.isEmpty())return;
    m_folder->setText(QDir::toNativeSeparators(folder));
    saveSettings();
    reload();
}

void PackBackupPanel::openBackups() {
    const QString folder=Cleanup::BackupSettings::load().folder;
    if(!QDir().mkpath(folder) || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
        QMessageBox::warning(this,"Backups",QStringLiteral("The folder cannot be opened: %1").arg(QDir::toNativeSeparators(folder)));
}

void PackBackupPanel::run(const QString& tool,const QJsonObject& args,const QString& status,std::function<void(const ToolResult&)> done) {
    m_status->setText(status);
    m_call=m_dispatcher.invokeAsync(tool,args,Caller::Ui);
    connect(m_call,&ToolCall::progress,this,[this,status](const ToolProgress& p){
        m_status->setText(p.overall>0?QStringLiteral("%1 %2 % · %3").arg(status).arg(int(p.overall*100)).arg(p.current)
                                     :QStringLiteral("%1 %2").arg(status,p.current));
    });
    connect(m_call,&ToolCall::finished,this,[this,done](const ToolResult& result){
        m_call=nullptr;
        done(result);
        updateButtons();
    });
    updateButtons();
}

void PackBackupPanel::reload() {
    if(m_call)return;
    m_listed=true;
    showBackups(Cleanup::listBackups(Cleanup::BackupSettings::load().folder));
    run("service.list_packs",{},"Reading the packs…",[this](const ToolResult& result){
        if(result.ok)showPacks(result.data.value("packs").toArray());
        m_status->setText(result.ok?QString():result.error);
    });
}

void PackBackupPanel::showPacks(const QJsonArray& packs) {
    // Checks never survive a reload: what is deleted is always chosen anew.
    m_listed=true;
    m_packs=packs;
    const QSignalBlocker blocker(m_packTable);
    m_packTable->setRowCount(int(packs.size()));
    for(int r=0;r<packs.size();++r) {
        const auto pack=packs.at(r).toObject();
        setCell(m_packTable,r,0,pack.value("pack").toString());
        m_packTable->item(r,0)->setCheckState(Qt::Unchecked);
        m_packTable->item(r,0)->setToolTip(QDir::toNativeSeparators(pack.value("root").toString()));
        const int assets=pack.value("assets").toInt();
        setCell(m_packTable,r,1,assets?QString::number(assets):QStringLiteral("—"));
        const QString state=pack.value("publication").toString();
        setCell(m_packTable,r,2,Projects::publicationTitle(state),state==QLatin1String("published")?Theme::ok
                :state==QLatin1String("in_review")?Theme::warning:Theme::idle);
        setCell(m_packTable,r,3,QString::number(pack.value("files").toInteger()));
        setCell(m_packTable,r,4,sizeText(pack.value("bytes").toDouble()));
    }
    updateButtons();
}

void PackBackupPanel::showBackups(const QJsonArray& backups) {
    m_backups=backups;
    const QSignalBlocker blocker(m_backupTable);
    m_backupTable->clearSelection();
    m_backupTable->setRowCount(int(backups.size()));
    for(int r=0;r<backups.size();++r) {
        const auto entry=backups.at(r).toObject();
        setCell(m_backupTable,r,0,entry.value("pack").toString());
        setCell(m_backupTable,r,1,entry.value("deleted_at").toString().left(16).replace('T',' '));
        setCell(m_backupTable,r,2,sizeText(entry.value("bytes").toDouble()));
        setCell(m_backupTable,r,3,QDir::toNativeSeparators(entry.value("root").toString()));
        const bool ok=entry.value("restorable").toBool();
        setCell(m_backupTable,r,4,ok?QStringLiteral("Can be restored"):entry.value("why").toString(),ok?Theme::ok:Theme::warning);
    }
    updateButtons();
}

QJsonArray PackBackupPanel::checkedPacks() const {
    QJsonArray list;
    for(int r=0;r<m_packTable->rowCount() && r<m_packs.size();++r)
        if(m_packTable->item(r,0) && m_packTable->item(r,0)->checkState()==Qt::Checked)list.append(m_packs.at(r));
    return list;
}
QJsonObject PackBackupPanel::selectedBackup() const {
    const auto rows=m_backupTable->selectionModel()->selectedRows();
    return rows.isEmpty() || rows.first().row()>=m_backups.size()?QJsonObject():m_backups.at(rows.first().row()).toObject();
}

void PackBackupPanel::updateButtons() {
    const bool idle=!m_call;
    const auto backup=selectedBackup();
    m_refresh->setEnabled(idle);
    m_openPack->setEnabled(m_packTable->currentRow()>=0);
    m_delete->setEnabled(idle && !checkedPacks().isEmpty());
    m_restore->setEnabled(idle && backup.value("restorable").toBool());
    m_remove->setEnabled(idle && !backup.isEmpty());
    m_cancel->setVisible(!idle);
}

void PackBackupPanel::deletePacks() {
    const auto chosen=checkedPacks();
    if(m_call || chosen.isEmpty())return;
    saveSettings();
    const auto settings=Cleanup::BackupSettings::load();
    QStringList lines,listed;
    double bytes=0;
    for(const auto& value:chosen) {
        const auto pack=value.toObject();
        bytes+=pack.value("bytes").toDouble();
        const QString state=pack.value("publication").toString();
        lines<<QStringLiteral("%1  ·  %2  ·  %3 asset(s)").arg(pack.value("pack").toString(),sizeText(pack.value("bytes").toDouble()))
                   .arg(pack.value("assets").toInt());
        if(state==QLatin1String("published") || state==QLatin1String("in_review"))
            listed<<QStringLiteral("%1 is %2.").arg(pack.value("pack").toString(),Projects::publicationTitle(state).toLower());
    }
    QString text=QStringLiteral("Delete %1 pack folder(s), %2?\n\n%3\n\n").arg(chosen.size()).arg(sizeText(bytes),lines.join('\n'));
    text+=settings.enabled?QStringLiteral("A backup is kept in %1 and can be restored.").arg(QDir::toNativeSeparators(settings.folder))
                          :QStringLiteral("NO BACKUP: the files cannot be restored.");
    if(!listed.isEmpty())text+=QStringLiteral("\n\n")+listed.join('\n');
    text+=QStringLiteral("\n\nThe pack(s) leave the statistics. Close Blender and Unreal windows that use them.");
    if(QMessageBox::warning(this,"Delete packs",text,QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    // Without a backup, or for a listed pack, the word has to be typed.
    if(!settings.enabled || !listed.isEmpty()) {
        bool ok=false;
        const QString typed=QInputDialog::getText(this,"Confirm deletion","Type DELETE to remove the pack folder(s):",QLineEdit::Normal,{},&ok);
        if(!ok || typed.trimmed()!=QLatin1String("DELETE")) {m_status->setText("Nothing was deleted.");return;}
    }
    m_pending.clear();
    m_done.clear();
    m_failed.clear();
    m_withBackup=settings.enabled;
    for(const auto& value:chosen)m_pending<<value.toObject().value("root").toString();
    deleteNext();
}

void PackBackupPanel::deleteNext() {
    if(m_pending.isEmpty()) {
        const QString summary=QStringLiteral("%1 pack(s) deleted%2%3").arg(m_done.size())
            .arg(m_withBackup && !m_done.isEmpty()?QStringLiteral(", backups kept"):QString(),
                 m_failed.isEmpty()?QString():QStringLiteral("; failed: ")+m_failed.join("; "));
        if(!m_failed.isEmpty())QMessageBox::warning(this,"Delete packs",summary);
        reload();
        if(m_call)connect(m_call,&ToolCall::finished,this,[this,summary](const ToolResult&){m_status->setText(summary);});
        return;
    }
    const QString root=m_pending.takeFirst(),name=QFileInfo(root).fileName();
    run("service.delete_pack",{{"pack_root",root},{"backup",m_withBackup}},QStringLiteral("Deleting %1…").arg(name),
        [this,name](const ToolResult& result){
            if(result.ok)m_done<<name;
            else if(!result.cancelled)m_failed<<QStringLiteral("%1: %2").arg(name,result.error);
            deleteNext();
        });
}

void PackBackupPanel::restore() {
    const auto backup=selectedBackup();
    if(m_call || !backup.value("restorable").toBool())return;
    const QString name=backup.value("pack").toString();
    if(QMessageBox::question(this,"Restore pack",QStringLiteral("Restore %1 to %2?").arg(name,
           QDir::toNativeSeparators(backup.value("root").toString())))!=QMessageBox::Yes)return;
    run("service.restore_pack",{{"id",backup.value("id")}},QStringLiteral("Restoring %1…").arg(name),[this,name](const ToolResult& result){
        const QString text=result.ok?QStringLiteral("%1 restored.").arg(name):result.error;
        if(!result.ok)QMessageBox::warning(this,"Restore pack",result.error);
        reload();
        if(m_call)connect(m_call,&ToolCall::finished,this,[this,text](const ToolResult&){m_status->setText(text);});
    });
}

void PackBackupPanel::deleteBackup() {
    const auto backup=selectedBackup();
    if(m_call || backup.isEmpty())return;
    const QString name=backup.value("pack").toString();
    if(QMessageBox::warning(this,"Delete backup",QStringLiteral("Permanently delete the backup of %1 from %2 (%3)? It cannot be restored afterwards.")
           .arg(name,backup.value("deleted_at").toString().left(16).replace('T',' '),sizeText(backup.value("bytes").toDouble())),
           QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    run("service.delete_backup",{{"id",backup.value("id")}},QStringLiteral("Deleting the backup of %1…").arg(name),[this](const ToolResult& result){
        m_status->setText(result.ok?QStringLiteral("Backup deleted."):result.error);
        showBackups(Cleanup::listBackups(Cleanup::BackupSettings::load().folder));
    });
}
}
