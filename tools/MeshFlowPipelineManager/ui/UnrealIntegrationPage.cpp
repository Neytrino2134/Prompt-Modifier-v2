#include "UnrealIntegrationPage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "modules/PackageBuilder/PackageTypes.h"
#include "modules/UnrealIntegration/UnrealPipeline.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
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
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    label->setMinimumWidth(80);
    label->setWordWrap(true);
    return label;
}
void setTone(QLabel* label,const char* color) {label->setStyleSheet(color?QStringLiteral("color:%1;").arg(QLatin1String(color)):QString());}
constexpr const char* kGood="#4fd18b";
constexpr const char* kWarn="#f5b84b";
constexpr const char* kBad="#f0687a";
constexpr const char* kMuted="#7c848e";
struct Step {QString tool;QString title;QJsonObject args;};
int countFiles(const QString& folder,const QStringList& filters) {return folder.isEmpty()?0:QDir(folder).entryList(filters,QDir::Files).size();}
}

UnrealIntegrationPage::UnrealIntegrationPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("gamepad","Unreal Integration",
        "MESHFLOW Asset Pack Pipeline in Unreal Editor over MCP: import, LOD / Nanite, scenes, renders, the verified UE project ZIP "
        "and the UEFN Source. Output: <pack>\\!Unreal\\FinalProject.",&m_chip));
    setChip(m_chip,"Not checked",ChipState::Idle);
    auto* scroll=new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* body=new QWidget(scroll);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(8);
    bodyLayout->addWidget(createPackBox());
    bodyLayout->addWidget(createTexturesBox());
    auto* columns=new QHBoxLayout;
    columns->setSpacing(8);
    columns->addWidget(createQuickStartBox(),3);
    auto* right=new QVBoxLayout;
    right->setSpacing(8);
    right->addWidget(createConnectionBox());
    right->addWidget(createStepsBox(),1);
    columns->addLayout(right,2);
    bodyLayout->addLayout(columns);
    bodyLayout->addWidget(createExportsBox());
    bodyLayout->addWidget(createProgressBox(),1);
    scroll->setWidget(body);
    layout->addWidget(scroll,1);

    QSettings s;
    QString pack=s.value("unreal/pack_root").toString();
    if(pack.isEmpty())pack=s.value("package_builder/project_root").toString();
    m_pack->setText(QDir::toNativeSeparators(pack));
    loadSettings();
    showReadiness({},QString());
    setBusy(false);
}

QWidget* UnrealIntegrationPage::createPackBox() {
    auto* box=new QGroupBox("1 · Asset Pack",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    m_pack=new QLineEdit(box);
    m_pack->setPlaceholderText("Asset pack, e.g. D:\\Work\\3D Stocks\\3D Asset Packs\\!FinalAssetPacks\\02_Stylized_Desert_Rocks_Red");
    m_pack->setToolTip("Follows the project chosen in Package Builder; Browse picks another pack.");
    m_pack->setClearButtonEnabled(true);
    connect(m_pack,&QLineEdit::editingFinished,this,[this]{setPack(m_pack->text());});
    grid->addWidget(m_pack,0,0,1,2);
    m_browse=actionButton("Browse…","folder",box);
    connect(m_browse,&QPushButton::clicked,this,&UnrealIntegrationPage::choosePack);
    grid->addWidget(m_browse,0,2);
    // The pack folder is the pipeline Source in the window header; this page only follows it.
    m_pack->hide();
    m_browse->hide();
    auto* refresh=actionButton("Refresh","reload",box);
    connect(refresh,&QPushButton::clicked,this,[this]{this->refresh();});
    pinToTitle(box,refresh);
    m_sources=valueLabel(box);
    m_latestUe=valueLabel(box);
    m_latestUefn=valueLabel(box);
    grid->addWidget(new QLabel("Sources",box),1,0);
    grid->addWidget(m_sources,1,1,1,3);
    grid->addWidget(new QLabel("UE project",box),2,0);
    grid->addWidget(m_latestUe,2,1,1,3);
    grid->addWidget(new QLabel("UEFN Source",box),3,0);
    grid->addWidget(m_latestUefn,3,1,1,3);
    grid->setColumnStretch(1,1);
    return box;
}

QWidget* UnrealIntegrationPage::createTexturesBox() {
    auto* box=new QGroupBox("Textures",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(4);
    auto* scan=actionButton("Scan","scan",box);
    scan->setToolTip("Read MeshInfo.json and FBX/Textures of the pack again");
    connect(scan,&QPushButton::clicked,this,[this]{
        showTextures(m_dispatcher.invokeSync("unreal.textures",{{"pack_root",packRoot()}},Caller::Ui).data);
    });
    pinToTitle(box,scan);
    int row=0;
    for(const auto& title:{"Base Color","Normal map","ORM  (occlusion / roughness / metallic)","Emission Strength"}) {
        auto* mark=new QLabel(box);
        mark->setFixedWidth(22);
        mark->setAlignment(Qt::AlignCenter);
        auto* note=valueLabel(box);
        grid->addWidget(mark,row,0);
        grid->addWidget(new QLabel(QString::fromLatin1(title),box),row,1);
        grid->addWidget(note,row,2);
        m_mapMarks<<mark;
        m_mapNotes<<note;
        ++row;
    }
    grid->setColumnStretch(2,1);
    m_textureNote=makeMutedLabel({},box);
    grid->addWidget(m_textureNote,row++,0,1,3);
    m_perAsset=actionButton("Per asset","eye",box);
    m_perAsset->setCheckable(true);
    grid->addWidget(m_perAsset,row++,0,1,3,Qt::AlignLeft);
    m_textureTable=new QTableWidget(0,6,box);
    m_textureTable->setHorizontalHeaderLabels({"Asset","Base Color","Normal DX","Normal GL","ORM","Emission"});
    m_textureTable->verticalHeader()->hide();
    m_textureTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_textureTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_textureTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_textureTable->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    m_textureTable->setFixedHeight(240);
    m_textureTable->hide();
    grid->addWidget(m_textureTable,row,0,1,3);
    connect(m_perAsset,&QPushButton::toggled,m_textureTable,&QWidget::setVisible);
    return box;
}

void UnrealIntegrationPage::showTextures(const QJsonObject& status) {
    const auto totals=status.value("totals").toObject();
    const int assets=totals.value("assets").toInt();
    const auto put=[&](int row,int count,bool required,const QString& detail) {
        const bool all=assets>0 && count==assets;
        // An optional map that is not there is an empty circle: nothing is wrong.
        const QString mark=!assets?QStringLiteral("○"):all?QStringLiteral("✓"):count?QStringLiteral("◐"):required?QStringLiteral("✗"):QStringLiteral("○");
        const char* tone=!assets?kMuted:all?kGood:count?kWarn:required?kBad:kMuted;
        m_mapMarks[row]->setText(mark);
        m_mapMarks[row]->setStyleSheet(QStringLiteral("color:%1;font-size:15px;font-weight:700;").arg(QLatin1String(tone)));
        m_mapNotes[row]->setText(!assets?QStringLiteral("—"):count?QStringLiteral("%1 of %2 assets%3").arg(count).arg(assets).arg(detail)
                                 :required?QStringLiteral("missing: the import needs it"):QStringLiteral("not in this pack (optional)"));
    };
    put(0,totals.value("base_color").toInt(),true,{});
    QStringList kinds;
    if(const int dx=totals.value("normal_dx").toInt())kinds<<QStringLiteral("DirectX %1").arg(dx);
    if(const int gl=totals.value("normal_gl").toInt())kinds<<QStringLiteral("OpenGL %1").arg(gl);
    put(1,totals.value("normal").toInt(),true,kinds.isEmpty()?QString():QStringLiteral("  ·  ")+kinds.join(" · "));
    put(2,totals.value("orm").toInt(),false,{});
    put(3,totals.value("emission").toInt(),false,QStringLiteral("  ·  glow colour from Base Color"));
    const int other=status.value("other_files").toInt();
    m_textureNote->setText(!assets?QStringLiteral("No !Unreal/MeshInfo.json in this pack yet.")
        :other?QStringLiteral("%1 texture file(s) in FBX/Textures belong to other asset names (an earlier export).").arg(other):QString());
    m_textureNote->setVisible(!m_textureNote->text().isEmpty());
    const auto list=status.value("assets").toArray();
    m_textureTable->setRowCount(int(list.size()));
    for(int r=0;r<list.size();++r) {
        const auto asset=list.at(r).toObject();
        m_textureTable->setItem(r,0,new QTableWidgetItem(asset.value("asset").toString()));
        int c=1;
        for(const auto& key:{"base_color","normal_dx","normal_gl","orm","emission"}) {
            const bool has=asset.value(QLatin1String(key)).toBool();
            const bool needed=c==1 || (c<4 && !asset.value("normal_dx").toBool() && !asset.value("normal_gl").toBool());
            auto* item=new QTableWidgetItem(has?QStringLiteral("✓"):needed?QStringLiteral("✗"):QStringLiteral("○"));
            item->setTextAlignment(Qt::AlignCenter);
            item->setForeground(QColor(QLatin1String(has?kGood:needed?kBad:kMuted)));
            m_textureTable->setItem(r,c++,item);
        }
    }
    m_perAsset->setEnabled(!list.isEmpty());
}

QWidget* UnrealIntegrationPage::createQuickStartBox() {
    auto* box=new QGroupBox("Quick Start",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(8);
    const auto changed=[this]{if(!m_loading)saveSettings();};

    auto* sources=new QGroupBox("Sources",box);
    auto* sourceForm=new QFormLayout(sources);
    m_format=new QComboBox(sources);
    m_format->addItem("FBX","FBX");
    m_format->addItem("GLB","GLB");
    connect(m_format,&QComboBox::activated,this,changed);
    sourceForm->addRow("Source format",m_format);
    m_variants=new QComboBox(sources);
    m_variants->addItem("LOW / LOD + MID / Nanite","both");
    m_variants->addItem("Only LOW / LOD","LOD");
    m_variants->addItem("Only MID / Nanite","Nanite");
    connect(m_variants,&QComboBox::activated,this,changed);
    sourceForm->addRow("Mesh versions",m_variants);
    m_smartNormals=new QCheckBox("Auto-convert normal maps (G channel flipped for OpenGL / unmarked)",sources);
    connect(m_smartNormals,&QCheckBox::toggled,this,changed);
    sourceForm->addRow(m_smartNormals);
    layout->addWidget(sources);

    auto* images=new QGroupBox("Images",box);
    auto* imageGrid=new QGridLayout(images);
    imageGrid->addWidget(makeMutedLabel("Lit",images),0,0);
    imageGrid->addWidget(makeMutedLabel("Diagnostics",images),0,1);
    m_imgOverview=new QCheckBox("One overview frame",images);
    m_imgMid=new QCheckBox("Each MID",images);
    m_imgLow=new QCheckBox("Each LOW (LOD0)",images);
    m_imgLods=new QCheckBox("Each LOD",images);
    auto* selectedRow=new QHBoxLayout;
    m_imgSelected=new QCheckBox("Selected LOD",images);
    m_lod=new QSpinBox(images);
    m_lod->setRange(0,7);
    selectedRow->addWidget(m_imgSelected);
    selectedRow->addWidget(m_lod);
    selectedRow->addStretch(1);
    imageGrid->addWidget(m_imgOverview,1,0);
    imageGrid->addWidget(m_imgMid,2,0);
    imageGrid->addWidget(m_imgLow,3,0);
    imageGrid->addWidget(m_imgLods,4,0);
    imageGrid->addLayout(selectedRow,5,0);
    m_wireframe=new QCheckBox("Wireframe",images);
    m_collision=new QCheckBox("Player collision",images);
    m_diagOverview=new QCheckBox("on the overview frame",images);
    m_diagMid=new QCheckBox("on each MID",images);
    m_diagLow=new QCheckBox("on each LOW (LOD0)",images);
    imageGrid->addWidget(m_wireframe,1,1);
    imageGrid->addWidget(m_collision,2,1);
    imageGrid->addWidget(m_diagOverview,3,1);
    imageGrid->addWidget(m_diagMid,4,1);
    imageGrid->addWidget(m_diagLow,5,1);
    for(auto* check:{m_imgOverview,m_imgMid,m_imgLow,m_imgLods,m_imgSelected,m_wireframe,m_collision,m_diagOverview,m_diagMid,m_diagLow})
        connect(check,&QCheckBox::toggled,this,changed);
    connect(m_lod,&QSpinBox::valueChanged,this,changed);
    layout->addWidget(images);

    // Video · Turntable 360° (the plugin's video panel): after a passed UE prepare/render.
    auto* video=new QGroupBox("Video · Turntable 360°",box);
    auto* videoForm=new QFormLayout(video);
    m_video=new QCheckBox("Render turntable videos after the UE workflow (one MP4 per model, next to the ZIP)",video);
    connect(m_video,&QCheckBox::toggled,this,changed);
    videoForm->addRow(m_video);
    auto* variantsRow=new QHBoxLayout;
    m_videoMid=new QCheckBox("MID / Nanite",video);
    m_videoLow=new QCheckBox("LOW / LOD0",video);
    for(auto* check:{m_videoMid,m_videoLow}){connect(check,&QCheckBox::toggled,this,changed);variantsRow->addWidget(check);}
    variantsRow->addStretch(1);
    videoForm->addRow("Variants",variantsRow);
    auto* formatRow=new QHBoxLayout;
    m_videoAspect=new QComboBox(video);
    m_videoAspect->addItems({"16:9","1:1"});
    m_videoResolution=new QComboBox(video);
    m_videoResolution->addItems({"1K","2K","4K"});
    m_videoFps=new QSpinBox(video);
    m_videoFps->setRange(12,60);
    m_videoFps->setSuffix(" FPS");
    m_videoSeconds=new QSpinBox(video);
    m_videoSeconds->setRange(2,30);
    m_videoSeconds->setSuffix(" s");
    m_videoDirection=new QComboBox(video);
    m_videoDirection->addItem("Counterclockwise","counterclockwise");
    m_videoDirection->addItem("Clockwise","clockwise");
    for(auto* combo:{m_videoAspect,m_videoResolution,m_videoDirection})connect(combo,&QComboBox::activated,this,changed);
    for(auto* spin:{m_videoFps,m_videoSeconds})connect(spin,&QSpinBox::valueChanged,this,changed);
    formatRow->addWidget(m_videoAspect);
    formatRow->addWidget(m_videoResolution);
    formatRow->addWidget(m_videoFps);
    formatRow->addWidget(m_videoSeconds);
    formatRow->addWidget(m_videoDirection);
    formatRow->addStretch(1);
    videoForm->addRow("Format",formatRow);
    auto* ffmpegRow=new QHBoxLayout;
    m_ffmpeg=new QLineEdit(video);
    m_ffmpeg->setClearButtonEnabled(true);
    connect(m_ffmpeg,&QLineEdit::editingFinished,this,changed);
    ffmpegRow->addWidget(m_ffmpeg,1);
    auto* ffmpegBrowse=actionButton("FFmpeg…","folder",video);
    connect(ffmpegBrowse,&QPushButton::clicked,this,[this]{
        const QString file=QFileDialog::getOpenFileName(this,"ffmpeg.exe with libx264",QFileInfo(m_ffmpeg->text()).absolutePath(),"ffmpeg.exe (ffmpeg.exe)");
        if(file.isEmpty())return;
        m_ffmpeg->setText(QDir::toNativeSeparators(file));
        saveSettings();
    });
    ffmpegRow->addWidget(ffmpegBrowse);
    videoForm->addRow("FFmpeg",ffmpegRow);
    m_renderVideo=actionButton("Render Video","play",video);
    m_renderVideo->setToolTip("Turntable 360° for the pack's last passed UE job, without running the workflow again");
    connect(m_renderVideo,&QPushButton::clicked,this,[this]{
        runSteps({"video"});
    });
    videoForm->addRow(m_renderVideo);
    layout->addWidget(video);

    auto* delivery=new QGroupBox("Final delivery",box);
    auto* deliveryForm=new QFormLayout(delivery);
    m_finalize=new QCheckBox("After preparing: clean project → check in a separate Unreal → ZIP + PNG + ProjectInfoUE",delivery);
    connect(m_finalize,&QCheckBox::toggled,this,changed);
    deliveryForm->addRow(m_finalize);
    auto* uefnRow=new QHBoxLayout;
    m_uefnProject=new QLineEdit(delivery);
    m_uefnProject->setPlaceholderText("UEFN hub .uefnproject (empty: MeshFlow_AssetPack)");
    m_uefnProject->setClearButtonEnabled(true);
    connect(m_uefnProject,&QLineEdit::editingFinished,this,changed);
    uefnRow->addWidget(m_uefnProject,1);
    auto* browse=actionButton("Browse…","folder",delivery);
    connect(browse,&QPushButton::clicked,this,&UnrealIntegrationPage::chooseUefnProject);
    uefnRow->addWidget(browse);
    deliveryForm->addRow("UEFN hub",uefnRow);
    deliveryForm->addRow(makeMutedLabel("One UEFN hub serves every pack: before each UEFN export MeshFlow backs it up (Documents\\MeshFlow\\UEFNHubBackups) "
                                        "and removes the previous pack's Pack_* folders and demo actors.",delivery));
    layout->addWidget(delivery);
    return box;
}

QWidget* UnrealIntegrationPage::createConnectionBox() {
    auto* box=new QGroupBox("Unreal Editor",this);
    auto* form=new QFormLayout(box);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(6);
    m_ueState=valueLabel(box);
    m_ueProject=valueLabel(box);
    m_activeJob=valueLabel(box);
    m_uefnState=valueLabel(box);
    form->addRow("Status",m_ueState);
    form->addRow("Project",m_ueProject);
    form->addRow("Active job",m_activeJob);
    form->addRow("UEFN",m_uefnState);
    auto* ports=new QHBoxLayout;
    m_uePort=new QSpinBox(box);
    m_uePort->setRange(1,65535);
    m_uefnPort=new QSpinBox(box);
    m_uefnPort->setRange(1,65535);
    ports->addWidget(new QLabel("UE",box));
    ports->addWidget(m_uePort);
    ports->addWidget(new QLabel("UEFN",box));
    ports->addWidget(m_uefnPort);
    ports->addStretch(1);
    connect(m_uePort,&QSpinBox::editingFinished,this,[this]{if(!m_loading)saveSettings();});
    connect(m_uefnPort,&QSpinBox::editingFinished,this,[this]{if(!m_loading)saveSettings();});
    form->addRow("MCP ports",ports);
    auto* buttons=new QHBoxLayout;
    auto* window=actionButton("Open Plugin Window","eye",box);
    window->setToolTip("Shows the Asset Pack Pipeline window inside Unreal Editor");
    connect(window,&QPushButton::clicked,this,[this]{
        if(isBusy())return;
        m_queue={"window"};
        runNext();
    });
    buttons->addWidget(window);
    auto* help=actionButton("How to Connect","document",box);
    connect(help,&QPushButton::clicked,this,[this]{
        QMessageBox::information(this,"Connect Unreal",
            "1. Open the UE 5.8 project FAB_Projects_5_8 (D:\\UnrealProjects\\FAB_Projects_5_8) with Asset Pack Pipeline, Unreal MCP and "
            "Toolset Registry enabled; Unreal MCP Tool Search must be on.\n\n"
            "2. Unreal MCP listens on http://127.0.0.1:8008/mcp. If it does not start by itself, type ModelContextProtocol.StartServer 8008 "
            "in the Unreal console.\n\n"
            "3. UEFN Source goes through the hub project MeshFlow_AssetPack (D:\\Documents\\Fortnite Projects). Keep it open in UEFN "
            "with its map (MCP port 8001): MeshFlow clears the previous pack there before each export.\n\n"
            "4. Click Check Connection. Renders and videos need Unreal with a graphical renderer (not minimized for long).");
    });
    buttons->addWidget(help);
    buttons->addStretch(1);
    form->addRow(buttons);
    return box;
}

QWidget* UnrealIntegrationPage::createStepsBox() {
    auto* box=new QGroupBox("Steps",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    struct Def {const char* id;const char* text;const char* help;};
    static const Def defs[]={
        {"check","Check Connection","Unreal MCP, the pipeline toolset, UEFN"},
        {"plan","Preflight","meshes, LODs, conflicts; nothing imported"},
        {"prepare","Prepare + Final UE Project","import, scenes, renders; with Final delivery: verified UE ZIP"},
        {"render","Render Only","PNGs from already prepared meshes"},
        {"delivery","UE Delivery Only","UE ZIP from prepared meshes and scenes"},
        {"clear_hub","Clear UEFN Hub","backup, then remove the previous pack's folders and demo actors"},
        {"uefn","Export UEFN Source","clear the hub, import into it, demo map, Source ZIP"},
        {"fortnite","Launch in Fortnite","private play-test session of the open UEFN project, match started"},
        {"fortnite_stop","Stop Session","end the match and the play-test session"},
    };
    int row=0;
    for(const auto& def:defs) {
        auto* index=new QLabel(QString::number(row+1),box);
        index->setStyleSheet("color:#00d2ff;font-weight:600;");
        grid->addWidget(index,row,0);
        auto* button=actionButton(def.text,"play",box,"primary");
        button->setMinimumWidth(210);
        button->setStyleSheet("QPushButton{text-align:left;padding-left:12px;}");
        const QString id=QString::fromLatin1(def.id);
        connect(button,&QPushButton::clicked,this,[this,id]{runSteps({id});});
        m_stepButtons<<button;
        grid->addWidget(button,row,1);
        auto* text=makeMutedLabel(def.help,box);
        text->setWordWrap(true);
        grid->addWidget(text,row,2);
        ++row;
    }
    auto* runRow=new QHBoxLayout;
    m_runAll=actionButton("Run Full Pipeline","play",box,"primary");
    m_runAll->setToolTip("Check → Preflight → Prepare + Final UE Project → (Export UEFN Source)");
    connect(m_runAll,&QPushButton::clicked,this,[this]{
        QStringList steps{"check","plan","prepare"};
        if(m_includeUefn->isChecked())steps<<"uefn";
        runSteps(steps);
    });
    runRow->addWidget(m_runAll);
    m_includeUefn=new QCheckBox("with UEFN Source",box);
    m_includeUefn->setChecked(QSettings().value("unreal/include_uefn",true).toBool());
    connect(m_includeUefn,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("unreal/include_uefn",on);});
    runRow->addWidget(m_includeUefn);
    runRow->addStretch(1);
    grid->addLayout(runRow,row,1,1,2);
    grid->setColumnStretch(2,1);
    return box;
}

QWidget* UnrealIntegrationPage::createExportsBox() {
    auto* box=new QGroupBox("FinalProject Exports",this);
    auto* layout=new QVBoxLayout(box);
    m_exportTable=new QTableWidget(0,5,box);
    m_exportTable->setHorizontalHeaderLabels({"Kind","Folder","ZIP","Renders","ProjectInfo"});
    m_exportTable->verticalHeader()->hide();
    m_exportTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_exportTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_exportTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_exportTable->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    m_exportTable->horizontalHeader()->setSectionResizeMode(3,QHeaderView::ResizeToContents);
    m_exportTable->setMinimumHeight(140);
    m_exportTable->setToolTip("Double-click to open the folder");
    connect(m_exportTable,&QTableWidget::cellDoubleClicked,this,[this](int row,int){
        const QString folder=m_exportTable->item(row,1)->data(Qt::UserRole).toString();
        if(QFileInfo(folder).isDir())QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    layout->addWidget(m_exportTable);
    return box;
}

QWidget* UnrealIntegrationPage::createProgressBox() {
    auto* box=new QGroupBox("Progress",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    auto* row=new QHBoxLayout;
    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1000);
    m_progress->setValue(0);
    row->addWidget(m_progress,1);
    m_cancel=actionButton("Cancel","stop",box,"danger");
    m_cancel->setToolTip("UE workflows stop at the next safe boundary; a running UEFN export cannot be cancelled from here.");
    connect(m_cancel,&QPushButton::clicked,this,[this]{
        m_queue.clear();
        if(m_call) {m_call->cancel();m_cancel->setEnabled(false);appendLog(LogLevel::Warning,"Cancelling…");}
    });
    row->addWidget(m_cancel);
    layout->addLayout(row);
    m_current=new QLabel(box);
    m_current->setObjectName("cardText");
    layout->addWidget(m_current);
    m_tasks=makeMutedLabel({},box);
    m_tasks->setVisible(false);
    layout->addWidget(m_tasks);
    m_log=new QPlainTextEdit(box);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(5000);
    m_log->setMinimumHeight(160);
    layout->addWidget(m_log,1);
    return box;
}

void UnrealIntegrationPage::loadSettings() {
    m_loading=true;
    const auto c=Unreal::UnrealConfig::load();
    m_format->setCurrentIndex(qMax(0,m_format->findData(c.format)));
    m_variants->setCurrentIndex(qMax(0,m_variants->findData(c.variants)));
    m_smartNormals->setChecked(c.smartNormals);
    m_imgOverview->setChecked(c.images.contains("overview"));
    m_imgMid->setChecked(c.images.contains("MID"));
    m_imgLow->setChecked(c.images.contains("LOW"));
    m_imgLods->setChecked(c.images.contains("LODS"));
    m_imgSelected->setChecked(c.images.contains("selected"));
    m_lod->setValue(c.lod);
    m_wireframe->setChecked(c.viewModes.contains("wireframe"));
    m_collision->setChecked(c.viewModes.contains("collision_pawn"));
    m_diagOverview->setChecked(c.diagnosticTargets.contains("overview"));
    m_diagMid->setChecked(c.diagnosticTargets.contains("MID"));
    m_diagLow->setChecked(c.diagnosticTargets.contains("LOW"));
    m_finalize->setChecked(c.finalize);
    m_video->setChecked(c.video);
    m_videoMid->setChecked(c.videoVariants.contains("MID"));
    m_videoLow->setChecked(c.videoVariants.contains("LOW"));
    m_videoAspect->setCurrentText(c.videoAspect);
    m_videoResolution->setCurrentText(c.videoResolution);
    m_videoFps->setValue(c.videoFps);
    m_videoSeconds->setValue(c.videoSeconds);
    m_videoDirection->setCurrentIndex(qMax(0,m_videoDirection->findData(c.videoDirection)));
    m_ffmpeg->setText(QDir::toNativeSeparators(c.ffmpeg));
    m_ffmpeg->setPlaceholderText(c.resolvedFfmpeg().isEmpty()?QStringLiteral("ffmpeg.exe with libx264 (none found)")
                                                             :QStringLiteral("Auto: %1").arg(QDir::toNativeSeparators(c.resolvedFfmpeg())));
    m_uefnProject->setText(QDir::toNativeSeparators(c.uefnProject));
    m_uePort->setValue(c.uePort);
    m_uefnPort->setValue(c.uefnPort);
    m_loading=false;
}

void UnrealIntegrationPage::saveSettings() {
    auto c=Unreal::UnrealConfig::load();
    c.format=m_format->currentData().toString();
    c.variants=m_variants->currentData().toString();
    c.smartNormals=m_smartNormals->isChecked();
    c.images.clear();
    if(m_imgOverview->isChecked())c.images<<"overview";
    if(m_imgMid->isChecked())c.images<<"MID";
    if(m_imgLow->isChecked())c.images<<"LOW";
    if(m_imgLods->isChecked())c.images<<"LODS";
    if(m_imgSelected->isChecked())c.images<<"selected";
    c.lod=m_lod->value();
    c.viewModes.clear();
    if(m_wireframe->isChecked())c.viewModes<<"wireframe";
    if(m_collision->isChecked())c.viewModes<<"collision_pawn";
    c.diagnosticTargets.clear();
    if(m_diagOverview->isChecked())c.diagnosticTargets<<"overview";
    if(m_diagMid->isChecked())c.diagnosticTargets<<"MID";
    if(m_diagLow->isChecked())c.diagnosticTargets<<"LOW";
    c.finalize=m_finalize->isChecked();
    c.video=m_video->isChecked();
    c.videoVariants.clear();
    if(m_videoMid->isChecked())c.videoVariants<<"MID";
    if(m_videoLow->isChecked())c.videoVariants<<"LOW";
    c.videoAspect=m_videoAspect->currentText();
    c.videoResolution=m_videoResolution->currentText();
    c.videoFps=m_videoFps->value();
    c.videoSeconds=m_videoSeconds->value();
    c.videoDirection=m_videoDirection->currentData().toString();
    c.ffmpeg=QDir::fromNativeSeparators(m_ffmpeg->text().trimmed());
    for(auto* w:std::initializer_list<QWidget*>{m_videoMid,m_videoLow,m_videoAspect,m_videoResolution,m_videoFps,m_videoSeconds,m_videoDirection})w->setEnabled(c.video);
    c.uefnProject=QDir::fromNativeSeparators(m_uefnProject->text().trimmed());
    c.uePort=m_uePort->value();
    c.uefnPort=m_uefnPort->value();
    c.save();
    m_lod->setEnabled(m_imgSelected->isChecked());
    for(auto* target:{m_diagOverview,m_diagMid,m_diagLow})target->setEnabled(!c.viewModes.isEmpty());
}

QString UnrealIntegrationPage::packRoot() const {
    const QString text=m_pack->text().trimmed();
    return text.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(text));
}
void UnrealIntegrationPage::followPackageBuilder(const QString& root) {
    if(root.trimmed().isEmpty() || isBusy())return;
    if(QDir::cleanPath(root).compare(packRoot(),Qt::CaseInsensitive)==0)return;
    setPack(root);
}
void UnrealIntegrationPage::setPack(const QString& root) {
    m_pack->setText(QDir::toNativeSeparators(QDir::cleanPath(root.trimmed())));
    QSettings().setValue("unreal/pack_root",packRoot());
    refresh();
}
void UnrealIntegrationPage::choosePack() {
    emit packFolderRequested();
}
void UnrealIntegrationPage::chooseUefnProject() {
    QString start=m_uefnProject->text().trimmed();
    if(start.isEmpty())start=QStringLiteral("D:/Documents/Fortnite Projects");
    const auto file=QFileDialog::getOpenFileName(this,"Choose the UEFN hub project",start,"UEFN project (*.uefnproject)");
    if(file.isEmpty())return;
    m_uefnProject->setText(QDir::toNativeSeparators(file));
    saveSettings();
}
void UnrealIntegrationPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(!isBusy())refresh();
}

void UnrealIntegrationPage::refresh() {
    if(isBusy())return;
    const QString pack=packRoot();
    const bool hasPack=!pack.isEmpty() && QFileInfo(pack).isDir();
    if(hasPack) {
        const QString fbx=pack+"/!Unreal/FBX",glb=pack+"/!Unreal/GLB";
        const int mids=countFiles(fbx,{"*_MID.fbx"}),lods=countFiles(fbx,{"*_LOD0.fbx"}),glbs=countFiles(glb,{"*.glb"});
        m_sources->setText(QStringLiteral("!Unreal\\FBX: %1 MID + %2 LOD0 · !Unreal\\GLB: %3 files").arg(mids).arg(lods).arg(glbs));
        setTone(m_sources,mids+lods+glbs>0?nullptr:kBad);
    } else {
        m_sources->setText("choose a pack");
        setTone(m_sources,kMuted);
    }
    showExports(m_dispatcher.invokeSync("unreal.list_exports",{{"pack_root",pack}},Caller::Ui).data);
    showTextures(m_dispatcher.invokeSync("unreal.textures",{{"pack_root",pack}},Caller::Ui).data);
    setBusy(false);
}

void UnrealIntegrationPage::showExports(const QJsonObject& info) {
    m_exports=info;
    const auto latest=info.value("latest").toObject();
    const auto describe=[](QLabel* label,const QJsonObject& row,const QString& missing){
        if(row.isEmpty()) {label->setText(missing);setTone(label,kMuted);return;}
        QStringList zips;
        for(const auto& z:row.value("zips").toArray())zips<<z.toString();
        label->setText(QStringLiteral("%1  —  %2 · %3%4").arg(row.value("name").toString(),zips.join(", "),
            Package::formatBytes(qint64(row.value("zip_bytes").toDouble())),
            row.value("renders").toInt()>0?QStringLiteral(" · %1 renders").arg(row.value("renders").toInt()):QString()));
        label->setToolTip(row.value("folder").toString());
        setTone(label,kGood);
    };
    describe(m_latestUe,latest.value("Unreal").toObject(),"no UE export yet");
    describe(m_latestUefn,latest.value("UEFN").toObject(),"no UEFN Source yet");
    const auto rows=info.value("exports").toArray();
    m_exportTable->setRowCount(rows.size());
    for(int i=0;i<rows.size();++i) {
        const auto row=rows.at(rows.size()-1-i).toObject();   // newest first
        QStringList zips,infos;
        for(const auto& z:row.value("zips").toArray())zips<<z.toString();
        for(const auto& p:row.value("project_info").toArray())infos<<p.toString();
        const QStringList cells{row.value("kind").toString(),row.value("name").toString(),zips.isEmpty()?QStringLiteral("—"):zips.join(", "),
                                QString::number(row.value("renders").toInt()),infos.isEmpty()?QStringLiteral("—"):infos.join(", ")};
        for(int c=0;c<cells.size();++c) {
            auto* item=new QTableWidgetItem(cells.at(c));
            item->setToolTip(c==1?row.value("folder").toString():cells.at(c));
            if(c==1)item->setData(Qt::UserRole,row.value("folder").toString());
            if(c==2)item->setForeground(QColor(zips.isEmpty()?kWarn:kGood));
            m_exportTable->setItem(i,c,item);
        }
    }
}

void UnrealIntegrationPage::showReadiness(const QJsonObject& info,const QString& error) {
    m_readiness=info;
    const bool ue=info.value("ue_connected").toBool();
    const bool pipeline=info.value("pipeline_available").toBool();
    const auto ready=info.value("readiness").toObject();
    if(info.isEmpty() && error.isEmpty()) {m_ueState->setText("Not checked yet — click Check Connection");setTone(m_ueState,kMuted);}
    else if(!ue || !pipeline) {m_ueState->setText(error.isEmpty()?QStringLiteral("Unreal not reachable"):error);setTone(m_ueState,kBad);}
    else {
        m_ueState->setText(QStringLiteral("Connected · Asset Pack Pipeline %1 · UE %2").arg(ready.value("plugin_version").toString(),
                                                                                       ready.value("engine_version").toString().section('-',0,0)));
        setTone(m_ueState,kGood);
    }
    m_ueProject->setText(ue?QDir::toNativeSeparators(ready.value("project").toString()):QStringLiteral("—"));
    setTone(m_ueProject,ue?nullptr:kMuted);
    const QJsonValue active=ready.value("active_run");
    const bool guided=ready.value("guided_running").toBool();
    if(!ue)m_activeJob->setText("—");
    else if(guided || (!active.isNull() && !active.isUndefined()))m_activeJob->setText(QStringLiteral("busy: %1").arg(guided?QStringLiteral("guided workflow"):active.toVariant().toString()));
    else m_activeJob->setText("idle");
    setTone(m_activeJob,ue && (guided || (!active.isNull() && !active.isUndefined()))?kWarn:nullptr);
    if(!ue) {m_uefnState->setText("—");setTone(m_uefnState,kMuted);}
    else {
        const bool uefn=info.value("uefn_connected").toBool();
        const bool project=info.value("uefn_project_exists").toBool();
        m_uefnState->setText(QStringLiteral("%1 · project %2").arg(uefn?QStringLiteral("UEFN MCP answers"):QStringLiteral("UEFN not running (the export starts it)"),
                                                                 project?QStringLiteral("chosen"):QStringLiteral("not chosen")));
        setTone(m_uefnState,project?nullptr:kWarn);
    }
    if(ue && pipeline)setChip(m_chip,"Connected",ChipState::Ready);
    else if(!info.isEmpty() || !error.isEmpty())setChip(m_chip,"Unreal offline",ChipState::Error);
}

namespace {
QString hubText(const QString& project) {
    QStringList other;
    const auto packs=Unreal::hubPackFolders(project,&other);
    QString text=packs.isEmpty()?QStringLiteral("The hub holds no previous pack.\n"):
        QStringLiteral("MeshFlow first backs it up to Documents\\MeshFlow\\UEFNHubBackups, then removes %1 and its demo actors in UEFN "
                       "(UEFN must have the hub and its map open).\n").arg(packs.join(", "));
    if(!other.isEmpty())text+=QStringLiteral("It also holds %1, which MeshFlow does not remove: the export stops.\n").arg(other.join(", "));
    return text;
}
}

bool UnrealIntegrationPage::confirm(const QString& step) {
    const auto c=Unreal::UnrealConfig::load();
    QString text;
    const QString project=QDir::toNativeSeparators(m_readiness.value("readiness").toObject().value("project").toString());
    if(step=="prepare")
        text=QStringLiteral("Prepare imports the pack into the open Unreal project%1, builds scenes and renders%2. Output goes to\n%3\\!Unreal\\FinalProject.\n\nThis can take a long time. Continue?")
            .arg(project.isEmpty()?QString():QStringLiteral(" (%1)").arg(project),
                 (c.finalize?QStringLiteral(", then creates and verifies the final UE project ZIP"):QString())+
                 (c.video?QStringLiteral(" and renders the turntable videos (%1)").arg(c.videoVariants.join(QStringLiteral(" + "))):QString()),
                 QDir::toNativeSeparators(packRoot()));
    else if(step=="render")text=QStringLiteral("Render PNGs from the meshes already prepared in Unreal? Output goes to the pack's !Unreal\\FinalProject.");
    else if(step=="delivery")text=QStringLiteral("Build and verify the UE ZIP from the meshes and scenes already prepared in Unreal?");
    else if(step=="uefn")
        text=QStringLiteral("Export UEFN Source uses the hub\n%1\n%2It then imports the pack, saves the demo map and packages the Source ZIP into the pack's !Unreal\\FinalProject.\n\n"
                            "A running UEFN export cannot be cancelled from MeshFlow. Continue?").arg(QDir::toNativeSeparators(c.uefnProject),hubText(c.uefnProject));
    else if(step=="clear_hub")
        text=QStringLiteral("Clear the UEFN hub\n%1?\n\n%2").arg(QDir::toNativeSeparators(c.uefnProject),hubText(c.uefnProject));
    else if(step=="fortnite")
        text=QStringLiteral("Launch in Fortnite uploads the UEFN project open in UEFN (it must be\n%1)\nto a private play-in-client session, waits for it to "
                            "connect and starts the match. Nothing is published. Continue?").arg(QDir::toNativeSeparators(c.uefnProject));
    else if(step=="fortnite_stop")text=QStringLiteral("Stop the match and end the Fortnite play-test session?");
    else return true;
    return QMessageBox::question(this,"Unreal Integration",text)==QMessageBox::Yes;
}

void UnrealIntegrationPage::runSteps(const QStringList& steps) {
    if(isBusy() || steps.isEmpty())return;
    const bool needsPack=steps.contains("plan") || steps.contains("prepare") || steps.contains("render") || steps.contains("delivery") || steps.contains("uefn") || steps.contains("video");
    if(needsPack && (packRoot().isEmpty() || !QFileInfo(packRoot()).isDir())) {choosePack();return;}
    saveSettings();
    if((steps.contains("uefn") || steps.contains("fortnite") || steps.contains("clear_hub")) && !QFileInfo(Unreal::UnrealConfig::load().uefnProject).isFile()) {
        QMessageBox::information(this,"Unreal Integration","The UEFN hub project was not found; choose its .uefnproject (Quick Start → Final delivery).");
        return;
    }
    // One confirmation for the whole run, naming every step that changes Unreal or the pack.
    for(const auto& step:steps)if(!confirm(step))return;
    m_queue=steps;
    runNext();
}

void UnrealIntegrationPage::runNext() {
    if(m_queue.isEmpty()) {setBusy(false);return;}
    const QString step=m_queue.takeFirst();
    QString tool,title;
    QJsonObject args{{"pack_root",packRoot()}};
    if(step=="check") {tool="unreal.readiness";title="Checking Unreal";args={};}
    else if(step=="plan") {tool="unreal.plan";title="Preflight";args.insert("operation","prepare");}
    else if(step=="prepare"||step=="render"||step=="delivery") {tool="unreal.run_ue";title=step=="prepare"?"Preparing in Unreal":step=="render"?"Rendering":"Building the UE delivery";args.insert("operation",step);}
    else if(step=="uefn") {tool="unreal.run_uefn";title="Exporting UEFN Source";}
    else if(step=="video") {tool="unreal.render_video";title="Rendering turntable videos";}
    else if(step=="clear_hub") {tool="unreal.clear_uefn_hub";title="Clearing the UEFN hub";args={};}
    else if(step=="window") {tool="unreal.open_window";title="Opening the plugin window";args={};}
    else if(step=="fortnite") {tool="unreal.fortnite_session";title="Launching in Fortnite";args={{"action","start"}};}
    else if(step=="fortnite_stop") {tool="unreal.fortnite_session";title="Stopping the session";args={{"action","stop"}};}
    else {runNext();return;}
    m_progress->setRange(0,0);
    m_tasks->clear();
    m_tasks->setVisible(false);
    m_current->setText(title+QStringLiteral("…"));
    setChip(m_chip,title+QStringLiteral("…"),ChipState::Busy);
    appendLog(LogLevel::Info,title+QStringLiteral("…"));
    m_call=m_dispatcher.invokeAsync(tool,args,Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&UnrealIntegrationPage::appendLog);
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){
        if(p.overall>0) {m_progress->setRange(0,1000);m_progress->setValue(int(p.overall*1000));}
        if(!p.current.isEmpty())m_current->setText(p.current);
        if(!p.tasks.isEmpty()) {m_tasks->setText(p.tasks);m_tasks->setVisible(true);}
    });
    connect(m_call,&ToolCall::finished,this,[this,step,title](const ToolResult& result){
        m_call=nullptr;
        if(step=="check")showReadiness(result.data,result.ok?QString():result.error);
        if(result.data.contains("exports"))showExports(result.data.value("exports").toObject());
        const auto outputs=result.data.value("result").toObject();
        for(auto it=outputs.begin();it!=outputs.end();++it)
            if(it.value().isString() && (it.key().endsWith("path") || it.key().endsWith("directory")))
                appendLog(LogLevel::Info,QStringLiteral("%1: %2").arg(it.key(),it.value().toString()));
        if(result.cancelled) {
            appendLog(LogLevel::Warning,title+": cancelled.");
            setChip(m_chip,"Cancelled",ChipState::Warning);
            m_queue.clear();
        } else if(!result.ok) {
            appendLog(LogLevel::Error,result.error);
            setChip(m_chip,"Failed",ChipState::Error);
            if(!m_queue.isEmpty())appendLog(LogLevel::Warning,QStringLiteral("Not run: %1").arg(m_queue.join(", ")));
            m_queue.clear();
        } else {
            const int warnings=int(result.data.value("warnings").toArray().size());
            appendLog(warnings?LogLevel::Warning:LogLevel::Info,
                      title+(warnings?QStringLiteral(": done with %1 warning(s).").arg(warnings):QStringLiteral(": done.")));
            if(m_queue.isEmpty() && step!="check")
                setChip(m_chip,warnings?"Done with warnings":"Done",warnings?ChipState::Warning:ChipState::Ready);
            // The list's last poll came before the end: show it complete.
            const auto progress=Unreal::workflowProgress(result.data);
            if(!progress.tasks.isEmpty())m_tasks->setText(progress.tasks);
        }
        m_progress->setRange(0,1000);
        m_progress->setValue(result.ok?1000:0);
        if(m_queue.isEmpty()) {setBusy(false);m_current->setText(result.ok?QStringLiteral("Finished"):QStringLiteral("Stopped"));refresh();}
        else runNext();
    });
}

void UnrealIntegrationPage::setBusy(bool busy) {
    m_pack->setEnabled(!busy);
    m_browse->setEnabled(!busy);
    for(auto* b:std::as_const(m_stepButtons))b->setEnabled(!busy);
    m_runAll->setEnabled(!busy);
    m_cancel->setEnabled(busy);
}

void UnrealIntegrationPage::appendLog(LogLevel level,const QString& message) {
    const char* color=level==LogLevel::Error?"#f0687a":level==LogLevel::Warning?"#f5b84b":"#aeb6c0";
    m_log->appendHtml(QStringLiteral("<span style='color:#5c646e'>%1</span>&nbsp;&nbsp;<span style='color:%2'>%3</span>")
        .arg(QTime::currentTime().toString("HH:mm:ss"),QLatin1String(color),message.toHtmlEscaped()));
}
}
