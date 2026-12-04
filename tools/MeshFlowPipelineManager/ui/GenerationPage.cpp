#include "GenerationPage.h"
#include "MeshFlowTheme.h"
#include "SourceAssetPreview.h"
#include "TripoViewTile.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "modelviewer/GlbViewport.h"
#include "modules/Tripo/TripoPack.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QPushButton* actionButton(const QString& text,const QString& icon,QWidget* parent,const char* role=nullptr) {
    auto* button=new QPushButton(text,parent);
    if(!icon.isEmpty()) {
        button->setIcon(Theme::icon(icon,16,role && QByteArray(role)=="primary"?"#ffffff":"#c4cbd3"));
        button->setIconSize(QSize(16,16));
    }
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    if(role)UI::Design::role(button,role);
    return button;
}
QString statusLabel(const QString& status) {
    if(status=="ready")return "Not submitted";
    if(status=="submitting")return "Check Studio";
    if(status=="submitted")return "In Studio";
    if(status=="generated")return "Generated";
    if(status=="exported")return "Downloaded";
    return "Check views";
}
QColor statusColor(const QString& status) {
    if(status=="exported")return QColor("#4fd18b");
    if(status=="generated" || status=="submitted")return QColor("#38bdf8");
    if(status=="submitting" || status=="missing_files")return QColor("#f5b84b");
    return QColor("#8ea6c0");
}
QGridLayout* tileGrid(QWidget* parent,QMap<QString,TripoViewTile*>& tiles,const QString& group) {
    auto* grid=new QGridLayout;
    grid->setSpacing(8);
    // The panel's order: front, back, left, right.
    for(int i=0;i<Tripo::views().size();++i) {
        const QString view=Tripo::views().at(i);
        auto* tile=new TripoViewTile(view,group,parent);
        tiles.insert(view,tile);
        grid->addWidget(tile,0,i);
        grid->setColumnStretch(i,1);
    }
    return grid;
}
}

GenerationPage::GenerationPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("cube","AI 3D Generation",
        "Tripo Studio through the FAB Publisher Assistant extension: the pack's preset and views, single and queued generation, "
        "models saved into their asset folders. Generation spends paid Tripo credits and always asks first.",&m_chip));
    setChip(m_chip,"Not checked",ChipState::Idle);
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(8);
    bodyLayout->addWidget(createToolbar());
    auto* split=new QSplitter(Qt::Horizontal,body);
    split->setChildrenCollapsible(false);
    m_tabs=new QTabWidget(split);
    m_tabs->addTab(createQueueTab(),"Generation queue");
    m_tabs->addTab(createSingleTab(),"Single generation");
    split->addWidget(m_tabs);
    split->addWidget(createPreview());
    split->setStretchFactor(0,3);
    split->setStretchFactor(1,2);
    split->setSizes({760,420});
    split->setMinimumHeight(620);
    bodyLayout->addWidget(split,1);
    bodyLayout->addWidget(createProgress());
    // Generation | 3D media: the same asset viewer as Blender Processing's Source assets tab
    // (asset folders of !SourceFiles with their views, covers and generated GLB models).
    auto* sections=new QTabWidget(this);
    sections->addTab(body,tr("Generation"));
    m_media=new SourceAssetPreview(sections);
    m_media->setMinimumHeight(620);
    sections->addTab(m_media,tr("3D media"));
    layout->addWidget(sections,1);

    QSettings s;
    m_model->setCurrentText(s.value("generation/model","H3.1").toString());
    m_credits->setValue(s.value("generation/max_credits",60).toInt());
    m_count->setValue(s.value("generation/count",2).toInt());
    connect(m_model,&QComboBox::currentTextChanged,this,[](const QString& v){QSettings().setValue("generation/model",v);});
    connect(m_credits,&QSpinBox::valueChanged,this,[](int v){QSettings().setValue("generation/max_credits",v);});
    connect(m_count,&QSpinBox::valueChanged,this,[](int v){QSettings().setValue("generation/count",v);});
    connect(m_autoExport,&QCheckBox::toggled,this,[this]{updateButtons();});
    updateSingle();
    updateButtons();

    // Agent calls run in this core without dialogs: show their progress and what they changed.
    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        if(call->caller()!=Caller::Agent || !call->toolId().startsWith(QLatin1String("tripo.")) || call->toolId()=="tripo.preset_get")return;
        const auto descriptor=m_dispatcher.registry().descriptor(call->toolId());
        mirror(call,QStringLiteral("Agent: %1").arg(descriptor?descriptor->title:call->toolId()));
    });
}

QWidget* GenerationPage::createToolbar() {
    auto* box=new QGroupBox("Publisher Assistant",this);
    auto* column=new QVBoxLayout(box);
    auto* row=new QHBoxLayout;
    m_check=actionButton("Check connection","link",box);
    m_check->setToolTip("Finds the bridge and the side panel, reads the queue and imports finished downloads");
    m_load=actionButton("Load into panel","play",box);
    m_load->setToolTip("Sends this pack's preset and images to the panel's Generation queue; no folder picker is needed");
    m_rescan=actionButton("Rescan folders","scan",box);
    m_import=actionButton("Import downloads","archive",box);
    m_import->setToolTip("Moves exported models from Downloads into their asset folders");
    m_open=actionButton("Open asset folder","folder",box);
    for(auto* button:{m_check,m_load,m_rescan,m_import,m_open})row->addWidget(button);
    row->addStretch(1);
    column->addLayout(row);
    auto* settings=new QHBoxLayout;
    settings->addWidget(new QLabel("AI model",box));
    m_model=new QComboBox(box);
    m_model->addItems(Tripo::models());
    settings->addWidget(m_model);
    settings->addSpacing(12);
    settings->addWidget(new QLabel("Credit limit per model",box));
    m_credits=new QSpinBox(box);
    m_credits->setRange(0,100000);
    m_credits->setToolTip("A generation whose Studio price is higher is not started");
    settings->addWidget(m_credits);
    settings->addSpacing(12);
    m_autoExport=new QCheckBox("Download after generation",box);
    m_autoExport->setChecked(true);
    settings->addWidget(m_autoExport);
    settings->addStretch(1);
    column->addLayout(settings);
    m_summary=makeMutedLabel({},box);
    column->addWidget(m_summary);
    m_connection=makeMutedLabel("Panel: not checked",box);
    column->addWidget(m_connection);

    connect(m_check,&QPushButton::clicked,this,[this]{run("tripo.studio_state",{{"pack_root",m_pack}},"Checking the panel");});
    connect(m_load,&QPushButton::clicked,this,[this]{run("tripo.queue_load",{{"pack_root",m_pack}},"Loading the pack into the panel");});
    connect(m_rescan,&QPushButton::clicked,this,[this]{edit({{"rescan",true}});});
    connect(m_import,&QPushButton::clicked,this,[this]{run("tripo.import_downloads",{{"pack_root",m_pack}},"Importing downloads");});
    connect(m_open,&QPushButton::clicked,this,[this]{
        const QString path=currentAsset().value("path").toString(m_pack);
        if(!path.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    return box;
}

QWidget* GenerationPage::createQueueTab() {
    auto* page=new QWidget;
    auto* layout=new QVBoxLayout(page);
    layout->setSpacing(8);
    auto* selection=new QHBoxLayout;
    m_all=actionButton("Select all",{},page);
    m_none=actionButton("Select none",{},page);
    m_fresh=actionButton("Deselect generated",{},page);
    for(auto* button:{m_all,m_none,m_fresh})selection->addWidget(button);
    selection->addStretch(1);
    layout->addLayout(selection);

    m_table=new QTableWidget(0,4,page);
    m_table->setHorizontalHeaderLabels({"Asset","Views sent","Status","Model"});
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(44);
    m_table->setIconSize({40,40});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    for(int column=1;column<4;++column)m_table->horizontalHeader()->setSectionResizeMode(column,QHeaderView::ResizeToContents);
    m_table->setMinimumHeight(180);
    layout->addWidget(m_table,1);

    m_assetTitle=makeMutedLabel("Select an asset",page);
    layout->addWidget(m_assetTitle);
    layout->addLayout(tileGrid(page,m_tiles,"queue"));

    auto* actions=new QHBoxLayout;
    m_generate=actionButton("Generate selected…","play",page,"primary");
    m_generateNext=actionButton("Generate next…",{},page);
    m_count=new QSpinBox(page);
    m_count->setRange(1,500);
    m_count->setSuffix(" asset(s)");
    actions->addWidget(m_generate);
    actions->addWidget(m_generateNext);
    actions->addWidget(m_count);
    actions->addStretch(1);
    layout->addLayout(actions);
    auto* more=new QHBoxLayout;
    m_download=actionButton("Download models","archive",page);
    m_redownload=actionButton("Re-download",{},page);
    m_readiness=actionButton("Check readiness",{},page);
    m_forget=actionButton("Forget job…",{},page);
    m_forget->setToolTip("Lets the selected row be generated again (costs credits again)");
    for(auto* button:{m_download,m_redownload,m_readiness,m_forget})more->addWidget(button);
    more->addStretch(1);
    layout->addLayout(more);

    connect(m_all,&QPushButton::clicked,this,[this]{edit({{"selected",true}});});
    connect(m_none,&QPushButton::clicked,this,[this]{edit({{"selected",false}});});
    connect(m_fresh,&QPushButton::clicked,this,[this]{
        QJsonArray done;
        for(const auto& value:m_data.value("assets").toArray()) {
            const auto asset=value.toObject();
            const QString status=asset.value("status").toString();
            if(asset.value("selected").toBool() && (status=="generated" || status=="exported"))done.append(asset.value("folder"));
        }
        if(!done.isEmpty())edit({{"assets",done},{"selected",false}});
    });
    connect(m_table,&QTableWidget::currentCellChanged,this,[this](int row){
        if(m_filling || row<0)return;
        m_currentFolder=m_table->item(row,0)->data(Qt::UserRole).toString();
        showAsset();
    });
    connect(m_table,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){
        if(m_filling || item->column()!=0)return;
        const QJsonArray assets{item->data(Qt::UserRole).toString()};
        const bool selected=item->checkState()==Qt::Checked;
        // Editing rebuilds the table: run it after this signal.
        QTimer::singleShot(0,this,[this,assets,selected]{edit({{"assets",assets},{"selected",selected}});});
    });
    for(auto* tile:std::as_const(m_tiles)) {
        connect(tile,&TripoViewTile::clicked,this,[this](const QString& view){
            m_currentView=view;
            showAsset();
        });
        connect(tile,&TripoViewTile::swapRequested,this,[this](const QString& from,const QString& to){
            m_currentView=to;
            edit({{"assets",QJsonArray{m_currentFolder}},{"swap",QJsonArray{from,to}}});
        });
        connect(tile,&TripoViewTile::enabledChanged,this,[this](const QString& view,bool enabled){
            QTimer::singleShot(0,this,[this,view,enabled]{edit({{"assets",QJsonArray{m_currentFolder}},{"view",view},{"enabled",enabled}});});
        });
        connect(tile,&TripoViewTile::fileDropped,this,[this](const QString& view,const QString& path){
            m_currentView=view;
            edit({{"assets",QJsonArray{m_currentFolder}},{"view",view},{"import_file",path},{"enabled",true}});
        });
        connect(tile,&TripoViewTile::chooseRequested,this,&GenerationPage::chooseView);
        connect(tile,&TripoViewTile::clearRequested,this,[this](const QString& view){
            edit({{"assets",QJsonArray{m_currentFolder}},{"view",view},{"file",""}});
        });
    }
    connect(m_generate,&QPushButton::clicked,this,[this]{generate(false);});
    connect(m_generateNext,&QPushButton::clicked,this,[this]{generate(true);});
    connect(m_download,&QPushButton::clicked,this,[this]{download("download");});
    connect(m_redownload,&QPushButton::clicked,this,[this]{download("redownload");});
    connect(m_readiness,&QPushButton::clicked,this,[this]{download("check");});
    connect(m_forget,&QPushButton::clicked,this,[this]{
        const auto asset=currentAsset();
        if(asset.value("job").toObject().isEmpty())return;
        if(QMessageBox::warning(this,"Forget Tripo job",
               QStringLiteral("Forget the job of %1?\n\nCheck Studio first: generating it again spends credits again.").arg(asset.value("name").toString()),
               QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
        run("tripo.forget_jobs",{{"pack_root",m_pack},{"assets",QJsonArray{m_currentFolder}}},"Forgetting the job");
    });
    return page;
}

QWidget* GenerationPage::createSingleTab() {
    auto* page=new QWidget;
    auto* layout=new QVBoxLayout(page);
    layout->setSpacing(8);
    auto* top=new QHBoxLayout;
    m_singleMode=new QComboBox(page);
    m_singleMode->addItem("Multiview · 4 views","multiview");
    m_singleMode->addItem("Single image","single");
    top->addWidget(m_singleMode);
    m_take=actionButton("Take views of the selected asset","folder",page);
    top->addWidget(m_take);
    m_clearSingle=actionButton("Clear",{},page);
    top->addWidget(m_clearSingle);
    top->addStretch(1);
    layout->addLayout(top);
    layout->addWidget(makeMutedLabel("Drop images on the slots or choose them. These images are not part of the pack preset.",page));
    layout->addLayout(tileGrid(page,m_singleTiles,"single"),1);
    auto* form=new QGridLayout;
    form->addWidget(new QLabel("Model name",page),0,0);
    m_singleName=new QLineEdit(page);
    m_singleName->setPlaceholderText("File name without extension");
    form->addWidget(m_singleName,0,1,1,2);
    form->addWidget(new QLabel("Save into",page),1,0);
    m_singleFolder=new QLineEdit(page);
    m_singleFolder->setPlaceholderText("Empty: the model stays in Downloads");
    form->addWidget(m_singleFolder,1,1);
    auto* browse=actionButton("Browse…","folder",page);
    form->addWidget(browse,1,2);
    layout->addLayout(form);
    auto* actions=new QHBoxLayout;
    m_upload=actionButton("Upload only",{},page);
    m_upload->setToolTip("Uploads the images and selects the model in Studio; spends nothing");
    m_create=actionButton("Generate…","play",page,"primary");
    actions->addWidget(m_upload);
    actions->addWidget(m_create);
    actions->addStretch(1);
    layout->addLayout(actions);
    auto* existing=new QHBoxLayout;
    m_modelId=new QLineEdit(page);
    m_modelId->setPlaceholderText("Existing Studio model ID");
    existing->addWidget(m_modelId,1);
    m_fetch=actionButton("Download model","archive",page);
    existing->addWidget(m_fetch);
    layout->addLayout(existing);

    connect(m_singleMode,&QComboBox::currentIndexChanged,this,[this]{updateSingle();});
    connect(m_clearSingle,&QPushButton::clicked,this,[this]{m_singleImages.clear();m_singleEnabled.clear();updateSingle();});
    connect(m_take,&QPushButton::clicked,this,[this]{
        const auto asset=currentAsset();
        if(asset.isEmpty())return;
        const auto views=asset.value("views").toObject();
        for(const auto& view:Tripo::views()) {
            const auto data=views.value(view).toObject();
            m_singleImages.insert(view,data.value("path").toString());
            m_singleEnabled.insert(view,data.value("enabled").toBool());
        }
        m_singleName->setText(Tripo::modelStem(asset.value("name").toString()));
        m_singleFolder->setText(QDir::toNativeSeparators(asset.value("path").toString()));
        updateSingle();
    });
    connect(browse,&QPushButton::clicked,this,[this]{
        const QString folder=QFileDialog::getExistingDirectory(this,"Save the model into",m_singleFolder->text().isEmpty()?m_pack:m_singleFolder->text());
        if(!folder.isEmpty())m_singleFolder->setText(QDir::toNativeSeparators(folder));
    });
    for(auto* tile:std::as_const(m_singleTiles)) {
        connect(tile,&TripoViewTile::clicked,this,[this](const QString& view){
            showPreview(m_singleImages.value(view),view);
        });
        connect(tile,&TripoViewTile::swapRequested,this,[this](const QString& from,const QString& to){
            const QString first=m_singleImages.value(from);
            m_singleImages.insert(from,m_singleImages.value(to));
            m_singleImages.insert(to,first);
            updateSingle();
        });
        connect(tile,&TripoViewTile::fileDropped,this,&GenerationPage::setSingleImage);
        connect(tile,&TripoViewTile::enabledChanged,this,[this](const QString& view,bool on){m_singleEnabled.insert(view,on);updateButtons();});
        connect(tile,&TripoViewTile::chooseRequested,this,[this](const QString& view){
            const QString file=QFileDialog::getOpenFileName(this,"Image for "+view,m_pack,"Images (*.png *.jpg *.jpeg *.webp)");
            if(!file.isEmpty())setSingleImage(view,file);
        });
        connect(tile,&TripoViewTile::clearRequested,this,[this](const QString& view){setSingleImage(view,{});});
    }
    connect(m_upload,&QPushButton::clicked,this,[this]{singleRun(false);});
    connect(m_create,&QPushButton::clicked,this,[this]{singleRun(true);});
    connect(m_modelId,&QLineEdit::textChanged,this,[this]{updateButtons();});
    connect(m_singleName,&QLineEdit::textChanged,this,[this]{updateButtons();});
    connect(m_fetch,&QPushButton::clicked,this,[this]{
        run("tripo.download_model",{{"model_id",m_modelId->text().trimmed()},{"name",m_singleName->text().trimmed()},
            {"destination",m_singleFolder->text().trimmed()}},"Downloading the model");
    });
    return page;
}

QWidget* GenerationPage::createPreview() {
    m_preview=new QTabWidget;
    auto* imagePage=new QWidget;
    auto* layout=new QVBoxLayout(imagePage);
    m_image=new QLabel("Select a view",imagePage);
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setMinimumSize(240,260);
    m_image->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    layout->addWidget(m_image,1);
    m_caption=makeMutedLabel({},imagePage);
    layout->addWidget(m_caption);
    auto* sheet=actionButton("Show sheet (_000)",{},imagePage);
    layout->addWidget(sheet,0,Qt::AlignLeft);
    connect(sheet,&QPushButton::clicked,this,[this]{showPreview(currentAsset().value("sheet").toString(),"Sheet of all views");});
    m_preview->addTab(imagePage,"View preview");
    m_viewport=new ModelViewer::GlbViewport;
    m_preview->addTab(m_viewport,"3D model");
    return m_preview;
}

QWidget* GenerationPage::createProgress() {
    auto* box=new QGroupBox("Progress",this);
    auto* layout=new QVBoxLayout(box);
    auto* row=new QHBoxLayout;
    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1000);
    row->addWidget(m_progress,1);
    m_stop=actionButton("Stop",{},box);
    m_stop->setToolTip("Stops the queue after its current action. Jobs already created in Studio keep running there.");
    row->addWidget(m_stop);
    layout->addLayout(row);
    m_current=makeMutedLabel("Idle",box);
    layout->addWidget(m_current);
    m_tasks=makeMutedLabel({},box);
    m_tasks->hide();
    layout->addWidget(m_tasks);
    m_log=new QPlainTextEdit(box);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(500);
    m_log->setFixedHeight(110);
    layout->addWidget(m_log);
    connect(m_stop,&QPushButton::clicked,this,[this]{
        appendLog(LogLevel::Warning,"Stop requested.");
        if(m_call)m_call->cancel();
        // Also stops a queue started in the panel or by an agent.
        else m_dispatcher.invokeAsync("tripo.queue_stop",{},Caller::Ui);
    });
    return box;
}

void GenerationPage::followPackageBuilder(const QString& packRoot) {
    const QString root=packRoot.trimmed().isEmpty()?QString():QDir::cleanPath(packRoot);
    if(root==m_pack)return;
    m_pack=root;
    if(m_media)m_media->setPackRoot(root);
    m_data={};
    m_currentFolder.clear();
    m_stale=true;
    if(isVisible())reload();
}

void GenerationPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    reload();
}

void GenerationPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    placePreview();
}

void GenerationPage::reload() {
    m_stale=false;
    m_lastReload.restart();
    QString problem;
    if(m_pack.isEmpty()) {m_data={};problem="Choose a pack in the Source bar.";}
    else {
        const auto result=m_dispatcher.invokeSync("tripo.preset_get",{{"pack_root",m_pack}},Caller::Ui);
        m_data=result.ok?result.data:QJsonObject();
        problem=result.error;
    }
    const auto assets=m_data.value("assets").toArray();
    const int scroll=m_table->verticalScrollBar()->value();
    m_filling=true;
    m_table->setRowCount(int(assets.size()));
    int current=-1;
    for(int row=0;row<assets.size();++row) {
        const auto asset=assets.at(row).toObject();
        const QString folder=asset.value("folder").toString(),status=asset.value("status").toString();
        auto* name=new QTableWidgetItem(asset.value("name").toString());
        name->setData(Qt::UserRole,folder);
        name->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|(m_call?Qt::NoItemFlags:Qt::ItemIsUserCheckable));
        name->setCheckState(asset.value("selected").toBool()?Qt::Checked:Qt::Unchecked);
        const auto views=asset.value("views").toObject();
        QStringList sent;
        QString thumbnail=asset.value("sheet").toString();
        for(const auto& view:Tripo::views()) {
            const auto slot=views.value(view).toObject();
            if(slot.value("enabled").toBool() && !slot.value("path").toString().isEmpty())sent<<view.left(1).toUpper();
            if(thumbnail.isEmpty())thumbnail=slot.value("path").toString();
        }
        const QImage picture=tripoPreview(thumbnail,{80,80});
        if(!picture.isNull())name->setIcon(QIcon(QPixmap::fromImage(picture)));
        m_table->setItem(row,0,name);
        m_table->setItem(row,1,new QTableWidgetItem(sent.join(' ')));
        auto* state=new QTableWidgetItem(statusLabel(status));
        state->setForeground(statusColor(status));
        state->setToolTip(asset.value("problem").toString().isEmpty()?asset.value("job").toObject().value("modelId").toString():asset.value("problem").toString());
        m_table->setItem(row,2,state);
        auto* model=new QTableWidgetItem(QFileInfo(asset.value("model").toString()).fileName());
        model->setToolTip(QDir::toNativeSeparators(asset.value("model").toString()));
        m_table->setItem(row,3,model);
        if(folder==m_currentFolder)current=row;
    }
    if(current<0 && !assets.isEmpty()) {current=0;m_currentFolder=assets.first().toObject().value("folder").toString();}
    if(current>=0)m_table->setCurrentCell(current,0);
    m_table->verticalScrollBar()->setValue(scroll);
    m_filling=false;

    const auto counts=m_data.value("counts").toObject();
    if(m_data.isEmpty())m_summary->setText(problem);
    else m_summary->setText(QStringLiteral("%1 · %2 assets, %3 selected · %4 not submitted · %5 in Studio · %6 downloaded · %7 models in folders%8")
        .arg(QFileInfo(m_pack).fileName()).arg(counts.value("assets").toInt()).arg(counts.value("selected").toInt())
        .arg(counts.value("ready").toInt()).arg(counts.value("submitted").toInt()+counts.value("generated").toInt())
        .arg(counts.value("exported").toInt()).arg(counts.value("models").toInt())
        .arg(m_data.value("exists").toBool()?QString():QStringLiteral(" · preset not saved yet")));
    showAsset();
    updateButtons();
}

QJsonObject GenerationPage::currentAsset() const {
    for(const auto& value:m_data.value("assets").toArray())
        if(value.toObject().value("folder").toString()==m_currentFolder)return value.toObject();
    return {};
}

void GenerationPage::showAsset() {
    const auto asset=currentAsset();
    const auto views=asset.value("views").toObject();
    for(auto it=m_tiles.begin();it!=m_tiles.end();++it) {
        const auto slot=views.value(it.key()).toObject();
        it.value()->setImage(slot.value("path").toString(),asset.isEmpty() || slot.value("enabled").toBool());
        it.value()->setCurrent(!asset.isEmpty() && it.key()==m_currentView);
        it.value()->setLocked(asset.isEmpty() || m_call!=nullptr);
    }
    if(asset.isEmpty())m_assetTitle->setText("Select an asset");
    else {
        const QString problem=asset.value("problem").toString(),id=asset.value("job").toObject().value("modelId").toString();
        m_assetTitle->setText(QStringLiteral("%1 · %2%3").arg(asset.value("name").toString(),statusLabel(asset.value("status").toString()),
            !problem.isEmpty()?" · "+problem:id.isEmpty()?QString():" · "+id));
    }
    showPreview(views.value(m_currentView).toObject().value("path").toString(),
                asset.isEmpty()?QString():QStringLiteral("%1 · %2").arg(asset.value("name").toString(),m_currentView));
    const QString model=asset.value("model").toString();
    m_viewport->setSource(model.endsWith(".glb",Qt::CaseInsensitive)?model:QString());
    updateButtons();
}

void GenerationPage::showPreview(const QString& image,const QString& caption) {
    m_previewPath=image;
    m_picture=tripoPreview(image,{1400,1400});
    m_caption->setText(image.isEmpty()?caption:caption+" · "+QFileInfo(image).fileName());
    placePreview();
}

void GenerationPage::placePreview() {
    if(!m_image)return;
    if(m_picture.isNull()) {
        m_image->setPixmap({});
        m_image->setText(m_previewPath.isEmpty()?QStringLiteral("No image in this view"):QStringLiteral("Cannot read the image"));
        return;
    }
    m_image->setPixmap(QPixmap::fromImage(m_picture.scaled(m_image->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
}

void GenerationPage::edit(QJsonObject changes) {
    if(m_pack.isEmpty() || m_call)return;
    changes.insert("pack_root",m_pack);
    const auto result=m_dispatcher.invokeSync("tripo.preset_edit",changes,Caller::Ui);
    if(!result.ok)appendLog(LogLevel::Error,result.error);
    reload();
}

void GenerationPage::chooseView(const QString& view,const QPoint& pos) {
    const auto asset=currentAsset();
    if(asset.isEmpty())return;
    m_currentView=view;
    const QString folder=asset.value("path").toString();
    QMenu menu(this);
    for(const auto& value:asset.value("images").toArray()) {
        const QString file=value.toString();
        auto* action=menu.addAction(QIcon(QPixmap::fromImage(tripoPreview(folder+'/'+file,{64,64}))),file);
        action->setData(file);
    }
    menu.addSeparator();
    auto* other=menu.addAction("Image from a file…");
    auto* chosen=menu.exec(pos);
    if(!chosen)return;
    QJsonObject changes{{"assets",QJsonArray{m_currentFolder}},{"view",view},{"enabled",true}};
    if(chosen==other) {
        const QString file=QFileDialog::getOpenFileName(this,"Image for "+view,folder,"Images (*.png *.jpg *.jpeg *.webp)");
        if(file.isEmpty())return;
        changes.insert("import_file",file);
    } else changes.insert("file",chosen->data().toString());
    edit(changes);
}

void GenerationPage::setSingleImage(const QString& view,const QString& path) {
    m_singleImages.insert(view,path);
    m_singleEnabled.insert(view,true);
    updateSingle();
    if(!path.isEmpty())showPreview(path,view);
}

void GenerationPage::updateSingle() {
    const bool single=m_singleMode->currentData().toString()=="single";
    for(auto it=m_singleTiles.begin();it!=m_singleTiles.end();++it) {
        it.value()->setVisible(!single || it.key()=="front");
        it.value()->setImage(m_singleImages.value(it.key()),m_singleEnabled.value(it.key(),true));
        it.value()->setLocked(m_call!=nullptr);
    }
    updateButtons();
}

void GenerationPage::generate(bool nextOnly) {
    QJsonArray targets;
    QStringList names;
    for(const auto& value:m_data.value("assets").toArray()) {
        const auto asset=value.toObject();
        if(!asset.value("selected").toBool() || asset.value("status").toString()!="ready")continue;
        targets.append(asset.value("folder"));
        names<<asset.value("name").toString();
        if(nextOnly && targets.size()>=m_count->value())break;
    }
    if(targets.isEmpty()) {appendLog(LogLevel::Warning,"No selected asset is waiting for generation.");return;}
    const QString list=names.size()>8?names.mid(0,8).join('\n')+QStringLiteral("\n… and %1 more").arg(names.size()-8):names.join('\n');
    if(QMessageBox::question(this,"Generate in Tripo Studio",
           QStringLiteral("Create %1 model(s) with %2?\n\nThis spends paid Tripo credits: at most %3 per model, %4 in total.\n\n%5")
               .arg(targets.size()).arg(m_model->currentText()).arg(m_credits->value()).arg(qint64(m_credits->value())*targets.size()).arg(list),
           QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    run("tripo.queue_generate",{{"pack_root",m_pack},{"assets",targets},{"max_credits",m_credits->value()},
        {"model",m_model->currentText()},{"auto_export",m_autoExport->isChecked()}},QStringLiteral("Generating %1 model(s)").arg(targets.size()));
}

void GenerationPage::download(const QString& action) {
    run("tripo.queue_download",{{"pack_root",m_pack},{"action",action}},
        action=="check"?"Checking the models":"Downloading the models");
}

void GenerationPage::singleRun(bool create) {
    const bool single=m_singleMode->currentData().toString()=="single";
    QJsonObject args{{"mode",single?"single":"multiview"},{"model",m_model->currentText()}};
    for(const auto& view:Tripo::views())
        if((!single || view=="front") && m_singleEnabled.value(view,true) && !m_singleImages.value(view).isEmpty())
            args.insert(view,m_singleImages.value(view));
    if(!args.contains("front")) {appendLog(LogLevel::Warning,"The front view is required.");return;}
    if(!create) {run("tripo.single_upload",args,"Uploading to Studio");return;}
    if(QMessageBox::question(this,"Generate in Tripo Studio",
           QStringLiteral("Create one model with %1?\n\nThis spends paid Tripo credits: at most %2.").arg(m_model->currentText()).arg(m_credits->value()),
           QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
    args.insert("max_credits",m_credits->value());
    args.insert("export",m_autoExport->isChecked());
    args.insert("name",m_singleName->text().trimmed());
    args.insert("destination",m_singleFolder->text().trimmed());
    run("tripo.single_generate",args,"Generating one model");
}

void GenerationPage::run(const QString& tool,const QJsonObject& args,const QString& title) {
    if(m_call)return;
    auto* call=m_dispatcher.invokeAsync(tool,args,Caller::Ui);
    m_call=call;
    setBusy(true);
    mirror(call,title);
}

void GenerationPage::mirror(ToolCall* call,const QString& title) {
    appendLog(LogLevel::Info,title+"…");
    setChip(m_chip,title+"…",ChipState::Busy);
    m_current->setText(title+"…");
    m_progress->setValue(0);
    connect(call,&ToolCall::logMessage,this,&GenerationPage::appendLog);
    connect(call,&ToolCall::progress,this,[this](const ToolProgress& p){
        m_progress->setValue(int(p.overall*1000));
        if(!p.current.isEmpty())m_current->setText(p.current);
        m_tasks->setText(p.tasks);
        m_tasks->setVisible(!p.tasks.isEmpty());
        if(isVisible() && m_lastReload.isValid() && m_lastReload.elapsed()>8000)reload();
    });
    const QString tool=call->toolId();
    connect(call,&ToolCall::finished,this,[this,call,tool,title](const ToolResult& result){
        if(m_call==call) {m_call=nullptr;setBusy(false);}
        if(result.ok && result.data.value("credits_short").toBool()) {
            // Not a failure: the models that could be paid for are done.
            const QString notice=result.data.value("warnings").toArray().first().toString();
            appendLog(LogLevel::Warning,notice);
            setChip(m_chip,"Not enough credits",ChipState::Warning);
            m_current->setText(notice);
        } else if(result.ok) {
            appendLog(LogLevel::Info,title+": done.");
            setChip(m_chip,"Done",ChipState::Ready);
            m_progress->setValue(1000);
            m_current->setText("Finished");
        } else {
            appendLog(result.cancelled?LogLevel::Warning:LogLevel::Error,title+": "+result.error);
            setChip(m_chip,result.cancelled?"Cancelled":"Failed",result.cancelled?ChipState::Warning:ChipState::Error);
            m_current->setText(result.cancelled?QStringLiteral("Stopped"):result.error);
        }
        if(tool=="tripo.studio_state" || tool=="tripo.queue_load") {
            const auto queue=result.data.value("queue").toObject();
            m_connection->setText(!result.ok?"Panel: "+result.error:QStringLiteral("Panel: connected%1 · queue %2%3")
                .arg(result.data.contains("panel_version")?" "+result.data.value("panel_version").toString():QString(),
                     queue.value("loaded").toBool()?QStringLiteral("\"%1\"%2").arg(queue.value("folder").toString(),queue.value("running").toBool()?" running":""):QStringLiteral("empty"),
                     queue.value("status").toString().isEmpty()?QString():" · "+queue.value("status").toString()));
        }
        if(tool=="tripo.single_generate" || tool=="tripo.download_model") {
            const QString file=result.data.value("file").toString();
            if(!file.isEmpty()) {
                appendLog(LogLevel::Info,"Model saved: "+QDir::toNativeSeparators(file));
                if(file.endsWith(".glb",Qt::CaseInsensitive)) {m_viewport->setSource(file,true);m_preview->setCurrentIndex(1);}
            }
            const QString id=result.data.value("model_id").toString();
            if(!id.isEmpty())m_modelId->setText(id);
        }
        // The single tools do not touch the preset; keep a freshly shown model.
        if(!tool.startsWith("tripo.single") && tool!="tripo.download_model" && isVisible())reload();
    });
}

void GenerationPage::setBusy(bool busy) {
    showAsset();
    updateSingle();
    if(!busy)m_tasks->hide();
}

void GenerationPage::updateButtons() {
    if(!m_stop)return;
    const bool idle=!m_call,pack=idle && !m_data.isEmpty();
    m_check->setEnabled(idle);
    for(auto* button:{m_load,m_rescan,m_import,m_all,m_none,m_fresh,m_generate,m_generateNext,m_download,m_redownload,m_readiness})button->setEnabled(pack);
    m_open->setEnabled(!m_pack.isEmpty());
    m_forget->setEnabled(pack && !currentAsset().value("job").toObject().isEmpty());
    m_take->setEnabled(idle && !currentAsset().isEmpty());
    const bool front=m_singleEnabled.value("front",true) && !m_singleImages.value("front").isEmpty();
    m_upload->setEnabled(idle && front);
    m_create->setEnabled(idle && front && (!m_autoExport->isChecked() || !m_singleName->text().trimmed().isEmpty()));
    m_fetch->setEnabled(idle && !m_modelId->text().trimmed().isEmpty() && !m_singleName->text().trimmed().isEmpty());
}

void GenerationPage::appendLog(LogLevel level,const QString& message) {
    const QString mark=level==LogLevel::Error?"✕ ":level==LogLevel::Warning?"! ":"";
    m_log->appendPlainText(QStringLiteral("%1  %2%3").arg(QDateTime::currentDateTime().toString("HH:mm:ss"),mark,message));
}
}
