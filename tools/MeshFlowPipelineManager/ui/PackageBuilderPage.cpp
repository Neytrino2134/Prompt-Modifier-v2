#include "PackageBuilderPage.h"
#include "MeshFlowTheme.h"
#include "SettingsPage.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/PackageBuilder/PackagePresets.h"
#include "modules/PackageBuilder/PackageScanner.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSettings>
#include <QSplitter>
#include <QTableWidget>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
using namespace MeshFlow::Package;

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

PackageBuilderPage::PackageBuilderPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("box","Package Builder",
        "One ZIP per category from a finished project. Every archive is written to a temporary file, verified, and only then given its final name.",
        &m_stateChip));
    setChip(m_stateChip,"Ready",ChipState::Ready);

    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(8);

    m_mainSplitter=new QSplitter(Qt::Vertical,body);
    m_mainSplitter->setChildrenCollapsible(false);
    m_topSplitter=new QSplitter(Qt::Horizontal,m_mainSplitter);
    m_topSplitter->setChildrenCollapsible(false);
    // Left column: Scan above Detected Packages. Right column: Settings over the full height.
    auto* leftColumn=new QWidget(m_topSplitter);
    auto* leftLayout=new QVBoxLayout(leftColumn);
    leftLayout->setContentsMargins(0,0,0,0);
    leftLayout->setSpacing(8);
    leftLayout->addWidget(buildSourceBox());
    leftLayout->addWidget(buildPackagesBox(),1);
    m_topSplitter->addWidget(leftColumn);
    m_topSplitter->addWidget(buildSettingsBox());
    m_topSplitter->setStretchFactor(0,3);
    m_topSplitter->setStretchFactor(1,2);
    auto* lower=new QWidget(m_mainSplitter);
    auto* lowerLayout=new QVBoxLayout(lower);
    lowerLayout->setContentsMargins(0,0,0,0);
    lowerLayout->setSpacing(8);
    lowerLayout->addWidget(buildActionsRow());
    lowerLayout->addWidget(buildProgressBox(),1);
    m_mainSplitter->addWidget(m_topSplitter);
    m_mainSplitter->addWidget(lower);
    m_mainSplitter->setStretchFactor(0,3);
    m_mainSplitter->setStretchFactor(1,2);
    bodyLayout->addWidget(m_mainSplitter,1);
    layout->addWidget(body,1);

    loadSettings();
    setBusy(false);
}

QWidget* PackageBuilderPage::buildSourceBox() {
    auto* box=new QGroupBox("Scan",this);
    auto* row=new QHBoxLayout(box);
    row->setSpacing(8);
    m_root=new QLineEdit(box);
    m_root->setPlaceholderText("Root folder of the finished project, e.g. D:\\Assets\\Desert_Stones");
    m_root->setClearButtonEnabled(true);
    connect(m_root,&QLineEdit::editingFinished,this,[this]{
        if(QDir::cleanPath(m_root->text().trimmed())!=QDir::cleanPath(m_scan.projectRoot))setProjectRoot(m_root->text().trimmed(),false);
    });
    row->addWidget(m_root,1);
    m_browse=actionButton("Browse…","folder",box);
    connect(m_browse,&QPushButton::clicked,this,&PackageBuilderPage::browseRoot);
    row->addWidget(m_browse);
    // The project folder is the pipeline Source in the window header; this page only follows it.
    m_root->hide();
    m_browse->hide();
    m_scanButton=actionButton("Scan Project","scan",box,"primary");
    connect(m_scanButton,&QPushButton::clicked,this,&PackageBuilderPage::scan);
    row->addWidget(m_scanButton);
    row->addStretch(1);
    row->addWidget(new QLabel("Preset",box));
    m_preset=new QComboBox(box);
    for(const auto& preset:presets())m_preset->addItem(preset.title,preset.id);
    m_preset->setToolTip("Categories, naming, compression, exclusions and structure rules");
    connect(m_preset,&QComboBox::currentIndexChanged,this,[this]{applyPreset(m_preset->currentData().toString());});
    row->addWidget(m_preset);
    return box;
}

QWidget* PackageBuilderPage::buildPackagesBox() {
    auto* box=new QGroupBox("Detected Packages",this);
    auto* layout=new QVBoxLayout(box);
    m_table=new QTableWidget(0,7,box);
    m_table->setHorizontalHeaderLabels({"Include","Package Type","Source Folder","File Count","Total Size","Status","Copy"});
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(34);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setWordWrap(false);
    auto* header=m_table->horizontalHeader();
    header->setSectionResizeMode(ColInclude,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColType,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColSource,QHeaderView::Stretch);
    header->setSectionResizeMode(ColFiles,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColSize,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColStatus,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColCopy,QHeaderView::ResizeToContents);
    m_table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(m_table,1);
    m_scanSummary=makeMutedLabel("Choose a project folder and scan it.",box);
    layout->addWidget(m_scanSummary);
    return box;
}

QWidget* PackageBuilderPage::buildSettingsBox() {
    auto* box=new QGroupBox("Settings",this);
    box->setMinimumWidth(300);
    box->setMaximumWidth(400);
    auto* form=new QFormLayout(box);
    form->setLabelAlignment(Qt::AlignLeft);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(6);
    m_namePrefix=new QLineEdit(box);
    m_namePrefix->setPlaceholderText("Pack");
    m_namePrefix->setToolTip("First part of the package name, e.g. Pack. Leave empty for no prefix.");
    form->addRow("Name Prefix",m_namePrefix);
    m_packageIndex=new QLineEdit(box);
    m_packageIndex->setPlaceholderText("01");
    m_packageIndex->setToolTip("Package number, e.g. 01. Taken from the folder name (01_Desert_Rocks) when a project is chosen.");
    m_packageIndex->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral(R"(\d{0,4})")),m_packageIndex));
    form->addRow("Package Index",m_packageIndex);
    m_packageName=new QLineEdit(box);
    m_packageName->setPlaceholderText("Project folder name");
    m_packageName->setToolTip("Name part, e.g. Desert_Rocks. Defaults to the folder name without its leading index.");
    form->addRow("Package Name",m_packageName);
    m_fullName=new QLabel(box);
    m_fullName->setObjectName("cardText");
    m_fullName->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_fullName->setToolTip("Prefix_Index_Name — the {project_name} value of the archive name");
    form->addRow("Full Name",m_fullName);
    for(auto* edit:{m_root,m_namePrefix,m_packageIndex,m_packageName})connect(edit,&QLineEdit::textChanged,this,&PackageBuilderPage::updateFullName);
    auto* outputRow=new QHBoxLayout;
    m_output=new QLineEdit(box);
    m_output->setPlaceholderText("<project>\\Output");
    outputRow->addWidget(m_output,1);
    auto* outputBrowse=new QToolButton(box);
    outputBrowse->setIcon(Theme::icon("folder",16));
    outputBrowse->setToolTip("Choose the output folder");
    connect(outputBrowse,&QToolButton::clicked,this,&PackageBuilderPage::browseOutput);
    outputRow->addWidget(outputBrowse);
    form->addRow("Output Directory",outputRow);
    connect(m_output,&QLineEdit::editingFinished,this,&PackageBuilderPage::grantFolders);
    m_template=new QLineEdit(box);
    m_template->setToolTip("Placeholders: {project_name} (full name), {name_prefix}, {package_index}, {name}, {format}, {date}");
    form->addRow("Archive Name",m_template);
    m_compression=new QComboBox(box);
    m_compression->addItem("Store (0)",0);
    m_compression->addItem("Fast (1)",1);
    m_compression->addItem("Normal (6)",6);
    m_compression->addItem("Maximum (9)",9);
    form->addRow("Compression Level",m_compression);
    m_preserve=new QCheckBox("Preserve Folder Structure",box);
    m_preserve->setToolTip("Keep the category folder (e.g. FBX/) as the root folder inside the archive. Sub-folders are always kept.");
    m_overwrite=new QCheckBox("Overwrite Existing",box);
    m_overwrite->setToolTip("Replace archives that already exist in the output folder");
    m_excludeTemp=new QCheckBox("Exclude Temporary Files",box);
    m_excludeTemp->setToolTip("Apply the exclusion list below. The output folder and MeshFlow's own partial files are always excluded.");
    m_clearMeshTemp=new QCheckBox("Clear Mesh Temp Folder",box);
    m_clearMeshTemp->setToolTip("MeshFlow pack: !ZBrush/Mesh holds the intermediate meshes of the ZTL export. After a build without failures, "
                                "and only when !ZBrush/ZTL has .ztl files, it is moved to the Recycle Bin. It is never packed.");
    m_clearMeshTemp->setEnabled(false);
    form->addRow(m_preserve);
    form->addRow(m_overwrite);
    form->addRow(m_excludeTemp);
    form->addRow(m_clearMeshTemp);
    m_exclusions=new QPlainTextEdit(box);
    m_exclusions->setPlaceholderText("One pattern per line: Saved/  *.tmp");
    m_exclusions->setToolTip("Folder rules end with '/', file rules use wildcards. In Unreal projects only folder rules apply, "
                             "and Content, Config, Plugins, Source and the .uproject are never excluded.");
    m_exclusions->setMinimumHeight(70);
    form->addRow("Exclusions",m_exclusions);
    for(auto* edit:{m_template})connect(edit,&QLineEdit::textEdited,this,&PackageBuilderPage::markCustom);
    connect(m_compression,&QComboBox::activated,this,&PackageBuilderPage::markCustom);
    connect(m_preserve,&QCheckBox::clicked,this,&PackageBuilderPage::markCustom);
    connect(m_exclusions,&QPlainTextEdit::textChanged,this,&PackageBuilderPage::markCustom);
    return box;
}

QWidget* PackageBuilderPage::buildActionsRow() {
    auto* row=new QWidget(this);
    auto* layout=new QHBoxLayout(row);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(8);
    m_scanAction=actionButton("Scan","scan",row);
    connect(m_scanAction,&QPushButton::clicked,this,&PackageBuilderPage::scan);
    m_buildButton=actionButton("Build Selected","play",row,"primary");
    connect(m_buildButton,&QPushButton::clicked,this,&PackageBuilderPage::build);
    m_cancelButton=actionButton("Cancel","stop",row,"danger");
    connect(m_cancelButton,&QPushButton::clicked,this,&PackageBuilderPage::cancelRunning);
    m_openOutput=actionButton("Open Output Folder","folder",row);
    connect(m_openOutput,&QPushButton::clicked,this,&PackageBuilderPage::openOutput);
    layout->addWidget(m_scanAction);
    layout->addWidget(m_buildButton);
    layout->addWidget(m_cancelButton);
    layout->addStretch(1);
    layout->addWidget(m_openOutput);
    return row;
}

QWidget* PackageBuilderPage::buildProgressBox() {
    auto* box=new QGroupBox("Progress",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1000);
    m_progress->setFormat("%p%");
    layout->addWidget(m_progress);
    auto* info=new QHBoxLayout;
    m_current=new QLabel(box);
    m_current->setObjectName("cardText");
    m_files=new QLabel(box);
    m_files->setObjectName("cardText");
    info->addWidget(m_current,1);
    info->addWidget(m_files);
    m_warningChip=makeChip({},ChipState::Idle,box);
    m_errorChip=makeChip({},ChipState::Idle,box);
    info->addWidget(m_warningChip);
    info->addWidget(m_errorChip);
    layout->addLayout(info);
    m_log=new QPlainTextEdit(box);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(5000);
    layout->addWidget(m_log,1);
    resetProgress();
    return box;
}

void PackageBuilderPage::loadSettings() {
    QSettings s;
    s.beginGroup("package_builder");
    m_applyingPreset=true;
    const auto presetId=s.value("preset","meshflow_standard").toString();
    const int presetIndex=m_preset->findData(presetId);
    m_preset->setCurrentIndex(presetIndex<0?0:presetIndex);
    const auto* standard=preset("meshflow_standard");
    m_template->setText(s.value("name_template",standard->nameTemplate).toString());
    const int compression=m_compression->findData(s.value("compression",standard->compressionLevel).toInt());
    m_compression->setCurrentIndex(compression<0?2:compression);
    m_preserve->setChecked(s.value("preserve_structure",true).toBool());
    m_overwrite->setChecked(s.value("overwrite_existing",false).toBool());
    m_excludeTemp->setChecked(s.value("exclude_temporary",true).toBool());
    m_clearMeshTemp->setChecked(s.value("clear_mesh_temp",false).toBool());
    m_exclusions->setPlainText(s.value("exclusions",standard->exclusions).toStringList().join('\n'));
    const auto root=s.value("project_root").toString();
    m_namePrefix->setText(s.value("name_prefix","Pack").toString());
    m_packageName->setText(s.value("package_name").toString());
    if(s.contains("package_index"))m_packageIndex->setText(s.value("package_index").toString());
    else if(!root.isEmpty()) {
        // First start with the index field: take it from the remembered project folder.
        const auto parts=splitFolderName(QFileInfo(root).fileName());
        m_packageIndex->setText(parts.index);
        if(m_packageName->text().trimmed().isEmpty() || m_packageName->text().trimmed()==QFileInfo(root).fileName())m_packageName->setText(parts.name);
    }
    m_output->setText(s.value("output_dir").toString());
    m_applyingPreset=false;
    updateFullName();
    if(m_topSplitter)m_topSplitter->restoreState(s.value("top_splitter").toByteArray());
    if(m_mainSplitter)m_mainSplitter->restoreState(s.value("main_splitter").toByteArray());
    s.endGroup();
    if(!root.isEmpty() && QFileInfo(root).isDir()) {
        m_root->setText(QDir::toNativeSeparators(root));
        m_scan.projectRoot=QDir::cleanPath(root);
        grantFolders();
        // Scanning only reads; refresh the table for the remembered project right away.
        QTimer::singleShot(0,this,&PackageBuilderPage::scan);
    }
}
void PackageBuilderPage::saveSettings() const {
    QSettings s;
    s.beginGroup("package_builder");
    s.setValue("preset",m_preset->currentData());
    s.setValue("project_root",QDir::cleanPath(m_root->text().trimmed()));
    s.setValue("name_prefix",m_namePrefix->text().trimmed());
    s.setValue("package_index",m_packageIndex->text().trimmed());
    s.setValue("package_name",m_packageName->text().trimmed());
    s.setValue("output_dir",m_output->text().trimmed());
    s.setValue("name_template",m_template->text().trimmed());
    s.setValue("compression",m_compression->currentData());
    s.setValue("preserve_structure",m_preserve->isChecked());
    s.setValue("overwrite_existing",m_overwrite->isChecked());
    s.setValue("exclude_temporary",m_excludeTemp->isChecked());
    s.setValue("clear_mesh_temp",m_clearMeshTemp->isChecked());
    s.setValue("exclusions",m_exclusions->toPlainText().split('\n',Qt::SkipEmptyParts));
    s.setValue("top_splitter",m_topSplitter->saveState());
    s.setValue("main_splitter",m_mainSplitter->saveState());
    s.endGroup();
}

void PackageBuilderPage::browseRoot() {
    const auto start=m_root->text().trimmed().isEmpty()?QDir::homePath():m_root->text().trimmed();
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the project root folder",start);
    if(!dir.isEmpty())setProjectRoot(dir,true);
}
void PackageBuilderPage::browseOutput() {
    const auto start=outputDirectory().isEmpty()?m_root->text():outputDirectory();
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the output folder",start);
    if(dir.isEmpty())return;
    m_output->setText(QDir::toNativeSeparators(dir));
    grantFolders();
}
void PackageBuilderPage::setProjectRoot(const QString& root,bool runScan) {
    const QString previousDefault=m_scan.projectRoot.isEmpty()?QString():PackageScanner::defaultOutputDirectory(m_scan.projectRoot);
    const QString clean=QDir::cleanPath(root);
    m_root->setText(QDir::toNativeSeparators(clean));
    // Follow the new project unless the user picked an output folder of their own.
    if(m_output->text().trimmed().isEmpty() || QDir::cleanPath(m_output->text().trimmed()).compare(previousDefault,Qt::CaseInsensitive)==0)
        m_output->clear();
    // Index and name follow the folder ("01_Desert_Rocks") unless the user typed their own.
    const auto previous=splitFolderName(QFileInfo(m_scan.projectRoot).fileName());
    const auto next=splitFolderName(QFileInfo(clean).fileName());
    const QString name=m_packageName->text().trimmed();
    if(name.isEmpty() || name==previous.name || name==QFileInfo(m_scan.projectRoot).fileName())m_packageName->setText(next.name);
    const QString index=m_packageIndex->text().trimmed();
    if(index.isEmpty() || index==previous.index)m_packageIndex->setText(next.index);
    m_overrides.clear();
    m_scan=ScanResult{};
    m_scan.projectRoot=clean;
    m_table->setRowCount(0);
    grantFolders();
    emit projectRootChanged(clean);
    if(runScan)scan();
}
void PackageBuilderPage::setSourceRoot(const QString& root) {
    const QString clean=QDir::cleanPath(root.trimmed());
    if(clean.isEmpty() || clean.compare(m_scan.projectRoot,Qt::CaseInsensitive)==0)return;
    setProjectRoot(clean,true);
}
void PackageBuilderPage::grantFolders() {
    // The folders the user picked here are the only ones an agent may touch.
    auto& policy=m_dispatcher.pathPolicy();
    policy.revokeAll();
    const QString root=m_root->text().trimmed();
    if(!root.isEmpty())policy.allow(root);
    if(!outputDirectory().isEmpty())policy.allow(outputDirectory());
    for(const auto& folder:std::as_const(m_overrides))policy.allow(folder);
    emit grantedFoldersChanged();
}
QString PackageBuilderPage::outputDirectory() const {
    const QString output=m_output->text().trimmed();
    if(!output.isEmpty())return QDir::cleanPath(output);
    const QString root=m_root->text().trimmed();
    return root.isEmpty()?QString():PackageScanner::defaultOutputDirectory(QDir::cleanPath(root));
}

void PackageBuilderPage::applyPreset(const QString& id) {
    if(m_applyingPreset)return;
    const auto* p=preset(id);
    if(!p || p->custom)return;
    m_applyingPreset=true;
    m_template->setText(p->nameTemplate);
    const int index=m_compression->findData(p->compressionLevel);
    if(index>=0)m_compression->setCurrentIndex(index);
    m_preserve->setChecked(p->preserveFolderStructure);
    m_exclusions->setPlainText(p->exclusions.join('\n'));
    m_excludeTemp->setChecked(true);
    for(int row=0;row<m_table->rowCount();++row) {
        auto* item=m_table->item(row,ColInclude);
        if(item && (item->flags() & Qt::ItemIsEnabled))
            item->setCheckState(p->categories.contains(item->data(Qt::UserRole).toString())?Qt::Checked:Qt::Unchecked);
    }
    m_applyingPreset=false;
}
void PackageBuilderPage::markCustom() {
    if(m_applyingPreset)return;
    const int custom=m_preset->findData("custom");
    if(m_preset->currentIndex()==custom)return;
    m_applyingPreset=true;
    m_preset->setCurrentIndex(custom);
    m_applyingPreset=false;
}
void PackageBuilderPage::updateFullName() {
    if(!m_fullName)return;
    BuildSettings settings;
    settings.namePrefix=m_namePrefix->text();
    settings.packageIndex=m_packageIndex->text();
    settings.packageName=m_packageName->text().trimmed().isEmpty()
        ?splitFolderName(QFileInfo(m_root->text().trimmed()).fileName()).name:m_packageName->text();
    m_fullName->setText(fullPackageName(settings));
}
QStringList PackageBuilderPage::presetCategories() const {
    const auto* p=preset(m_preset->currentData().toString());
    if(p && !p->custom)return p->categories;
    QStringList checked;
    for(int row=0;row<m_table->rowCount();++row)
        if(auto* item=m_table->item(row,ColInclude);item && item->checkState()==Qt::Checked)checked<<item->data(Qt::UserRole).toString();
    return checked;
}

QJsonObject PackageBuilderPage::settingsArguments() const {
    BuildSettings settings;
    settings.projectRoot=QDir::cleanPath(m_root->text().trimmed());
    settings.namePrefix=m_namePrefix->text().trimmed();
    settings.packageIndex=m_packageIndex->text().trimmed();
    settings.packageName=m_packageName->text().trimmed();
    if(settings.packageName.isEmpty()) {
        const auto parts=splitFolderName(QFileInfo(settings.projectRoot).fileName());
        settings.packageName=parts.name;
        if(settings.packageIndex.isEmpty())settings.packageIndex=parts.index;
    }
    settings.outputDirectory=outputDirectory();
    settings.nameTemplate=m_template->text().trimmed();
    settings.compressionLevel=m_compression->currentData().toInt();
    settings.preserveFolderStructure=m_preserve->isChecked();
    settings.overwriteExisting=m_overwrite->isChecked();
    settings.excludeTemporaryFiles=m_excludeTemp->isChecked();
    settings.exclusions=m_exclusions->toPlainText().split('\n',Qt::SkipEmptyParts);
    settings.largeArchiveBytes=SettingsPage::largeArchiveBytes();
    settings.clearMeshTemp=m_clearMeshTemp->isChecked() && m_clearMeshTemp->isEnabled();
    return settings.toJson();
}

void PackageBuilderPage::scan() {
    if(isBusy())return;
    if(m_root->text().trimmed().isEmpty()) {browseRoot();return;}
    auto args=settingsArguments();
    QJsonObject overrides;
    for(auto it=m_overrides.cbegin();it!=m_overrides.cend();++it)overrides.insert(it.key(),it.value());
    args.insert("overrides",overrides);
    const auto categories=presetCategories();
    if(!categories.isEmpty() || m_table->rowCount()>0)args.insert("categories",QJsonArray::fromStringList(categories));
    resetProgress();
    setBusy(true,"Scanning");
    m_call=m_dispatcher.invokeAsync("package.scan_project",args,Caller::Ui);
    connect(m_call,&ToolCall::logMessage,this,&PackageBuilderPage::appendLog);
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        setBusy(false);
        if(result.cancelled) {appendLog(LogLevel::Warning,"Scan cancelled.");return;}
        if(!result.ok) {appendLog(LogLevel::Error,result.error);setChip(m_stateChip,"Scan failed",ChipState::Error);}
        fillTable(ScanResult::fromJson(result.data));
    });
}

void PackageBuilderPage::fillTable(const ScanResult& result) {
    m_scan=result;
    m_table->setRowCount(int(result.packages.size()));
    int found=0;
    qint64 files=0,bytes=0;
    for(int row=0;row<result.packages.size();++row) {
        const auto& p=result.packages[row];
        auto* include=new QTableWidgetItem;
        include->setData(Qt::UserRole,p.category);
        include->setFlags(p.found && p.fileCount>0?(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable):Qt::ItemIsUserCheckable);
        include->setCheckState(p.include?Qt::Checked:Qt::Unchecked);
        m_table->setItem(row,ColInclude,include);
        const auto* info=category(p.category);
        const bool blend=p.category=="Blender" || p.category.startsWith(QLatin1String("Blend_"));
        const bool copy=info && info->copiesZip();
        auto* type=new QTableWidgetItem(Theme::icon(p.category=="Unreal" || copy?"gamepad":p.category=="Previews"?"eye":blend?"stack":"cube",16),info?info->title:p.category);
        type->setToolTip(copy?QStringLiteral("Archive format name: %1. The ZIP of the newest %2 export in !Unreal/FinalProject is copied as it is.")
                                  .arg(p.category,info->latestExport)
                             :QStringLiteral("Archive format name: %1").arg(p.category));
        m_table->setItem(row,ColType,type);

        auto* sourceCell=new QWidget(m_table);
        auto* sourceRow=new QHBoxLayout(sourceCell);
        sourceRow->setContentsMargins(6,0,4,0);
        sourceRow->setSpacing(4);
        QString shown=p.sourceFolder.isEmpty()?QStringLiteral("—"):QDir::toNativeSeparators(
            p.sourceFolder.startsWith(result.projectRoot+'/',Qt::CaseInsensitive)?p.sourceFolder.mid(result.projectRoot.size()+1):p.sourceFolder);
        if(copy && !p.sourceFolder.isEmpty() && !p.manual)shown=QFileInfo(p.sourceFolder).fileName();  // the export's date is in its name
        if(p.manual)shown+=QStringLiteral("  (manual)");
        auto* path=new QLabel(shown,sourceCell);
        path->setToolTip(QDir::toNativeSeparators(p.sourceFolder));
        if(!p.found)path->setStyleSheet("color:#7c848e;");
        sourceRow->addWidget(path,1);
        auto* change=new QToolButton(sourceCell);
        change->setIcon(Theme::icon("folder",14));
        change->setToolTip(QStringLiteral("Choose the %1 source folder").arg(p.category));
        change->setCursor(Qt::PointingHandCursor);
        const QString category=p.category;
        connect(change,&QToolButton::clicked,this,[this,category]{reassignSource(category);});
        sourceRow->addWidget(change);
        if(p.manual) {
            auto* reset=new QToolButton(sourceCell);
            reset->setIcon(Theme::icon("reload",14));
            reset->setToolTip("Back to the detected folder");
            connect(reset,&QToolButton::clicked,this,[this,category]{resetSource(category);});
            sourceRow->addWidget(reset);
        }
        m_table->setCellWidget(row,ColSource,sourceCell);

        auto* count=new QTableWidgetItem(p.found?QString::number(p.fileCount):QString());
        count->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
        if(p.excludedCount>0)count->setToolTip(QStringLiteral("%1 excluded").arg(p.excludedCount));
        m_table->setItem(row,ColFiles,count);
        auto* size=new QTableWidgetItem(p.found?formatBytes(p.totalBytes):QString());
        size->setTextAlignment(Qt::AlignRight|Qt::AlignVCenter);
        m_table->setItem(row,ColSize,size);
        QString statusText=p.status;
        if(!p.warnings.isEmpty())statusText+=QStringLiteral(" · %1 warning%2").arg(p.warnings.size()).arg(p.warnings.size()>1?"s":"");
        auto* status=new QTableWidgetItem(statusText);
        status->setForeground(!p.found?Theme::idle:p.status!=QLatin1String("Ready")?Theme::warning:p.warnings.isEmpty()?Theme::ok:Theme::warning);
        status->setToolTip(p.warnings.join('\n'));
        m_table->setItem(row,ColStatus,status);
        // Copies this format's built ZIP (path + file) for Fab's file chooser or Explorer.
        auto* copyCell=new QWidget(m_table);
        auto* copyRow=new QHBoxLayout(copyCell);
        copyRow->setContentsMargins(4,0,4,0);
        auto* copyButton=new QToolButton(copyCell);
        copyButton->setIcon(Theme::icon("play",14));
        copyButton->setEnabled(p.found && p.fileCount>0);
        const QString target=archiveNameFor(BuildSettings::fromJson(settingsArguments()),p.category,p.sourceFolder);
        copyButton->setToolTip(copy?QStringLiteral("Copy the newest %1 export ZIP to Output now, replacing %2").arg(info->latestExport,target)
                                   :QStringLiteral("Build only %1 into Output now, replacing %2").arg(p.category,target));
        copyButton->setCursor(Qt::PointingHandCursor);
        connect(copyButton,&QToolButton::clicked,this,[this,category]{copyArchive(category);});
        copyRow->addWidget(copyButton,0,Qt::AlignCenter);
        m_table->setCellWidget(row,ColCopy,copyCell);
        for(const auto& w:p.warnings)appendLog(LogLevel::Warning,QStringLiteral("%1: %2").arg(p.category,w));
        if(p.found){++found;files+=p.fileCount;bytes+=p.totalBytes;}
    }
    m_scanSummary->setText(result.packages.isEmpty()?QStringLiteral("Nothing scanned."):
        QStringLiteral("%1%2 of %3 categories found · %4 files · %5 · output: %6")
            .arg(result.layout==Layout::MeshFlow?QStringLiteral("MeshFlow pack · "):QString()).arg(found).arg(result.packages.size())
            .arg(files).arg(formatBytes(bytes),QDir::toNativeSeparators(outputDirectory())));
    const bool meshTemp=!result.meshTempFolder.isEmpty();
    m_clearMeshTemp->setEnabled(meshTemp);
    m_clearMeshTemp->setText(meshTemp?QStringLiteral("Clear Mesh Temp Folder (%1)").arg(formatBytes(result.meshTempBytes)):QStringLiteral("Clear Mesh Temp Folder"));
    if(!result.packages.isEmpty())setChip(m_stateChip,QStringLiteral("%1 packages found").arg(found),found?ChipState::Ready:ChipState::Warning);
}

void PackageBuilderPage::reassignSource(const QString& category) {
    if(isBusy())return;
    QString start=m_root->text().trimmed();
    for(const auto& p:std::as_const(m_scan.packages))if(p.category==category && !p.sourceFolder.isEmpty())start=p.sourceFolder;
    const auto dir=QFileDialog::getExistingDirectory(this,QStringLiteral("Choose the %1 source folder").arg(category),start);
    if(dir.isEmpty())return;
    if(PackageScanner::isInside(dir,outputDirectory())) {
        QMessageBox::warning(this,"Package Builder","The output folder cannot be packed. Choose another folder.");
        return;
    }
    m_overrides.insert(category,QDir::cleanPath(dir));
    grantFolders();
    scan();
}
void PackageBuilderPage::resetSource(const QString& category) {
    if(isBusy())return;
    m_overrides.remove(category);
    grantFolders();
    scan();
}

void PackageBuilderPage::copyArchive(const QString& category) {buildPackages({category});}

void PackageBuilderPage::build() {buildPackages({});}

// all empty: the checked rows. Otherwise exactly the named formats, replacing their archives in Output
// (the old archive is replaced only after the new one passes validation).
void PackageBuilderPage::buildPackages(const QStringList& only) {
    if(isBusy())return;
    QJsonArray packages;
    QStringList existing;
    auto args=settingsArguments();
    if(!only.isEmpty()) {
        args.insert("overwrite_existing",true);
        args.insert("clear_mesh_temp",false);
    }
    const auto settings=BuildSettings::fromJson(args);
    for(int row=0;row<m_table->rowCount();++row) {
        auto* item=m_table->item(row,ColInclude);
        if(!item || row>=m_scan.packages.size())continue;
        const auto& p=m_scan.packages[row];
        if(only.isEmpty()?item->checkState()!=Qt::Checked:!only.contains(p.category))continue;
        if(!p.found) {appendLog(LogLevel::Warning,QStringLiteral("%1: no source found, nothing to build.").arg(p.category));continue;}
        packages.append(QJsonObject{{"category",p.category},{"source_folder",p.sourceFolder}});
        const QString archive=QDir(settings.outputDirectory).filePath(archiveNameFor(settings,p.category,p.sourceFolder));
        if(QFileInfo::exists(archive))existing<<QFileInfo(archive).fileName();
    }
    if(packages.isEmpty()) {
        if(only.isEmpty())QMessageBox::information(this,"Package Builder",m_scan.packages.isEmpty()?"Scan a project first.":"Select at least one package to build.");
        return;
    }
    if(!only.isEmpty() && !existing.isEmpty())
        appendLog(LogLevel::Info,QStringLiteral("Replacing %1 after the new archive is verified.").arg(existing.join(", ")));
    if(!existing.isEmpty() && !settings.overwriteExisting) {
        QMessageBox box(QMessageBox::Question,"Package Builder",
            QStringLiteral("These archives already exist in the output folder:\n\n%1\n\nReplace them? The old archives are replaced only after the new ones pass validation.")
                .arg(existing.join('\n')),QMessageBox::NoButton,this);
        auto* replace=box.addButton("Replace",QMessageBox::AcceptRole);
        auto* skip=box.addButton("Skip Existing",QMessageBox::RejectRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if(box.clickedButton()==replace) args.insert("overwrite_existing",true);
        else if(box.clickedButton()==skip) {
            QJsonArray remaining;
            for(const auto& value:std::as_const(packages)) {
                const auto name=archiveNameFor(settings,value.toObject().value("category").toString(),value.toObject().value("source_folder").toString());
                if(!existing.contains(name))remaining.append(value);
            }
            packages=remaining;
            if(packages.isEmpty())return;
        } else return;
    }
    if(settings.clearMeshTemp) {
        const auto answer=QMessageBox::question(this,"Clear Mesh Temp Folder",
            QStringLiteral("After the build, %1 (%2 files, %3) will be moved to the Recycle Bin.\n\n"
                           "It happens only if every archive is built and verified and !ZBrush/ZTL has .ztl files. "
                           "Windows may delete a folder this large permanently if it does not fit in the Recycle Bin.\n\nContinue?")
                .arg(QDir::toNativeSeparators(m_scan.meshTempFolder)).arg(m_scan.meshTempFiles).arg(formatBytes(m_scan.meshTempBytes)));
        if(answer!=QMessageBox::Yes)return;
    }
    args.insert("packages",packages);
    resetProgress();
    setBusy(true,"Building");
    appendLog(LogLevel::Info,QStringLiteral("Building %1 package(s) into %2").arg(packages.size()).arg(QDir::toNativeSeparators(settings.outputDirectory)));
    m_call=m_dispatcher.invokeAsync("package.build_archives",args,Caller::Ui);
    connect(m_call,&ToolCall::logMessage,this,&PackageBuilderPage::appendLog);
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){
        m_progress->setValue(int(p.overall*1000));
        if(!p.current.isEmpty())m_current->setText(QStringLiteral("Current archive: %1").arg(p.current));
        m_files->setText(QStringLiteral("%1 / %2 files · %3 / %4").arg(p.filesDone).arg(p.filesTotal).arg(formatBytes(p.bytesDone),formatBytes(p.bytesTotal)));
    });
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        setBusy(false);
        updateRowStatuses(result.data);
        const int built=result.data.value("built").toInt();
        if(result.cancelled) {
            appendLog(LogLevel::Warning,QStringLiteral("Cancelled. %1 archive(s) finished before the cancel are kept; partial files were removed.").arg(built));
            setChip(m_stateChip,"Cancelled",ChipState::Warning);
            return;
        }
        if(result.ok) {
            m_progress->setValue(1000);
            appendLog(LogLevel::Info,QStringLiteral("Done: %1 archive(s) built and verified.").arg(built));
            setChip(m_stateChip,QStringLiteral("%1 archives built").arg(built),ChipState::Ready);
        } else {
            appendLog(LogLevel::Error,result.error);
            setChip(m_stateChip,built?QStringLiteral("%1 built, some failed").arg(built):QStringLiteral("Build failed"),ChipState::Error);
        }
    });
}

void PackageBuilderPage::updateRowStatuses(const QJsonObject& buildData) {
    for(const auto& value:buildData.value("archives").toArray()) {
        const auto archive=value.toObject();
        for(int row=0;row<m_table->rowCount();++row) {
            auto* include=m_table->item(row,ColInclude);
            if(!include || include->data(Qt::UserRole).toString()!=archive.value("category").toString())continue;
            const auto status=archive.value("status").toString();
            QStringList notes;
            for(const auto& e:archive.value("errors").toArray())notes<<e.toString();
            for(const auto& w:archive.value("warnings").toArray())notes<<w.toString();
            QString text=status;
            if(status==QLatin1String("Built"))text=QStringLiteral("Built · %1").arg(formatBytes(qint64(archive.value("archive_bytes").toDouble())));
            auto* item=new QTableWidgetItem(text);
            item->setForeground(status==QLatin1String("Built")?(notes.isEmpty()?Theme::ok:Theme::warning):status==QLatin1String("Cancelled")?Theme::warning:Theme::error);
            item->setToolTip(QDir::toNativeSeparators(archive.value("archive").toString())+(notes.isEmpty()?QString():"\n"+notes.join('\n')));
            m_table->setItem(row,ColStatus,item);
        }
    }
}

void PackageBuilderPage::cancelRunning() {
    if(!m_call)return;
    m_call->cancel();
    m_cancelButton->setEnabled(false);
    appendLog(LogLevel::Warning,"Cancelling…");
}
void PackageBuilderPage::openOutput() {
    const QString output=outputDirectory();
    if(output.isEmpty() || !QFileInfo(output).isDir()) {
        QMessageBox::information(this,"Package Builder","The output folder does not exist yet. It is created by the first build.");
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(output));
}

void PackageBuilderPage::setBusy(bool busy,const QString& what) {
    for(QWidget* w:std::initializer_list<QWidget*>{m_root,m_browse,m_scanButton,m_scanAction,m_buildButton,m_preset,m_namePrefix,m_packageIndex,m_packageName,m_output,
                                                  m_template,m_compression,m_preserve,m_overwrite,m_excludeTemp,m_exclusions,m_table})
        w->setEnabled(!busy);
    m_cancelButton->setEnabled(busy);
    if(busy)setChip(m_stateChip,what+QStringLiteral("…"),ChipState::Busy);
}
void PackageBuilderPage::resetProgress() {
    m_progress->setValue(0);
    m_current->setText("Current archive: —");
    m_files->clear();
    m_errors=m_warnings=0;
    setChip(m_warningChip,"0 warnings",ChipState::Idle);
    setChip(m_errorChip,"0 errors",ChipState::Idle);
}
void PackageBuilderPage::appendLog(LogLevel level,const QString& message) {
    const char* color=level==LogLevel::Error?"#f0687a":level==LogLevel::Warning?"#f5b84b":"#aeb6c0";
    m_log->appendHtml(QStringLiteral("<span style='color:#5c646e'>%1</span>&nbsp;&nbsp;<span style='color:%2'>%3</span>")
        .arg(QTime::currentTime().toString("HH:mm:ss"),QLatin1String(color),message.toHtmlEscaped()));
    if(level==LogLevel::Warning)setChip(m_warningChip,QStringLiteral("%1 warning%2").arg(++m_warnings).arg(m_warnings==1?"":"s"),ChipState::Warning);
    if(level==LogLevel::Error)setChip(m_errorChip,QStringLiteral("%1 error%2").arg(++m_errors).arg(m_errors==1?"":"s"),ChipState::Error);
}
}
