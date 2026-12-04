#include "BlenderProcessingPage.h"
#include "MeshFlowTheme.h"
#include "ReferencePreview.h"
#include "SourceAssetPreview.h"
#include <QTabWidget>
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/BlenderProcessing/BlenderTools.h"
#include "modules/BlenderProcessing/JobReport.h"
#include "modules/Cleanup/CleanupCore.h"
#include "modules/Projects/PackInspector.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QProcess>
#include <QSpinBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
using namespace MeshFlow::Blender;
namespace {
QString duration(double seconds) {
    if(seconds<0)return QStringLiteral("—");
    const qint64 s=qint64(seconds);
    if(s>=3600)return QStringLiteral("%1 h %2 min").arg(s/3600).arg((s%3600)/60,2,10,QChar('0'));
    if(s>=60)return QStringLiteral("%1 min %2 s").arg(s/60).arg(s%60,2,10,QChar('0'));
    return QStringLiteral("%1 s").arg(s);
}
ChipState chipFor(JobState state,bool stalled) {
    switch(state) {
    case JobState::Completed:return ChipState::Ready;
    case JobState::Failed:case JobState::Interrupted:return ChipState::Error;
    case JobState::Paused:case JobState::Dispatched:return ChipState::Warning;
    case JobState::Running:return stalled?ChipState::Warning:ChipState::Busy;
    default:return ChipState::Busy;
    }
}
QString stateTitle(JobState state) {
    switch(state) {
    case JobState::Launching:return QStringLiteral("Starting Blender");
    case JobState::Pending:return QStringLiteral("Submitted");
    case JobState::Running:return QStringLiteral("Running");
    case JobState::Paused:return QStringLiteral("Paused");
    case JobState::Completed:return QStringLiteral("Completed");
    case JobState::Failed:return QStringLiteral("Failed");
    case JobState::Dispatched:return QStringLiteral("Needs attention");
    case JobState::Interrupted:return QStringLiteral("Interrupted");
    }
    return {};
}
// Stage codes such as WAIT_REMESH read as "Wait remesh".
QString humanize(QString text) {
    static const QRegularExpression code(QStringLiteral("^[A-Z0-9_]+$"));
    if(text.isEmpty() || !code.match(text).hasMatch())return text;
    text=text.toLower().replace('_',' ');
    text[0]=text[0].toUpper();
    return text;
}
QPushButton* linkButton(const QString& text,const QString& icon,QWidget* parent) {
    auto* button=new QPushButton(Theme::icon(icon,16),text,parent);
    button->setCursor(Qt::PointingHandCursor);
    button->setEnabled(false);
    return button;
}
}

BlenderProcessingPage::BlenderProcessingPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("stack","Blender Processing",
        "AI Retopo Toolkit in Blender: Phase 1 (import, remesh, UV, saves) and Phase 2 (restore, LODs, rename, export, render) for a pack folder.",&m_headerChip,this));

    auto* body=new QWidget;
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(18,16,18,16);
    bodyLayout->setSpacing(12);
    auto* top=new QHBoxLayout;
    top->setSpacing(12);
    auto* left=new QVBoxLayout;
    left->setSpacing(12);
    left->addWidget(createPackBox());
    m_reference=new ReferencePreview(body);
    left->addWidget(m_reference);
    left->addWidget(createCleanupBox());
    left->addWidget(createReexportBox());
    left->addWidget(createWorkerBox());
    left->addStretch(1);
    top->addLayout(left,3);
    top->addWidget(createPhase2Box(),2);
    bodyLayout->addLayout(top);
    bodyLayout->addWidget(createProductionBox(),1);
    auto* scroll=new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(body);
    auto* sections=new QTabWidget(this);
    sections->addTab(scroll,tr("Processing"));
    m_sourceAssets=new SourceAssetPreview(sections);
    sections->addTab(m_sourceAssets,tr("Source assets"));
    layout->addWidget(sections,1);

    // Calls of blender.pipeline_start (from this page or the AI agent) own the job record
    // until Blender has taken the request; the monitor only reads it meanwhile.
    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        if(call->toolId()!=QLatin1String("blender.pipeline_start"))return;
        ++m_agentStarts;
        connect(call,&ToolCall::finished,this,[this](const ToolResult&){m_agentStarts=qMax(0,m_agentStarts-1);poll();});
    });

    m_timer=new QTimer(this);
    m_timer->setInterval(1500);
    connect(m_timer,&QTimer::timeout,this,&BlenderProcessingPage::poll);
    m_timer->start();

    QSettings s;
    m_format->setCurrentText(s.value("blender/last_format","AUTO").toString());
    const QString last=s.value("blender/last_source").toString();
    setOptions(PipelineOptions::load());
    if(!last.isEmpty()) {m_source->setText(last);sourceChanged();}
    refreshWorker();
    updateCheck();
    QTimer::singleShot(0,this,&BlenderProcessingPage::poll);
}

bool BlenderProcessingPage::isStarting() const {return m_call!=nullptr;}

QWidget* BlenderProcessingPage::createPackBox() {
    auto* box=new QGroupBox("Pack",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1,1);

    // The pack folder is the pipeline Source in the window header; this page only follows it,
    // so its own folder field stays hidden (it still carries the value the checks read).
    m_source=new QLineEdit(box);
    m_source->hide();
    grid->addWidget(m_source,0,1);

    grid->addWidget(new QLabel("Asset name",box),1,0);
    m_asset=new QLineEdit(box);
    m_asset->setPlaceholderText("From the folder name");
    grid->addWidget(m_asset,1,1,1,2);

    grid->addWidget(new QLabel("Input format",box),2,0);
    m_format=new QComboBox(box);
    m_format->addItems(importFormats());
    m_format->setToolTip("AUTO imports every supported mesh: USD, FBX, OBJ, STL, GLB/GLTF, 3MF");
    grid->addWidget(m_format,2,1,Qt::AlignLeft);

    grid->addWidget(new QLabel("Working blend",box),3,0);
    m_blend=new QLineEdit("—",box);
    m_blend->setReadOnly(true);
    m_blend->setFocusPolicy(Qt::ClickFocus);
    grid->addWidget(m_blend,3,1);
    m_openPackBlend=new QPushButton(Theme::icon("document",16),"Open Blend File",box);
    m_openPackBlend->setCursor(Qt::PointingHandCursor);
    m_openPackBlend->setAutoDefault(false);
    grid->addWidget(m_openPackBlend,3,2);
    connect(m_openPackBlend,&QPushButton::clicked,this,&BlenderProcessingPage::openPackBlend);

    m_check=makeMutedLabel({},box);
    m_check->setTextFormat(Qt::RichText);
    m_check->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::MinimumExpanding);
    grid->addWidget(m_check,4,0,1,3);

    m_start=new QPushButton(Theme::icon("play",16,"#ffffff"),"Start Phase 1 + Phase 2",box);
    UI::Design::role(m_start,"primary");
    m_start->setAutoDefault(false);
    m_start->setCursor(Qt::PointingHandCursor);
    m_start->setMinimumHeight(34);
    auto* ready=new QHBoxLayout;
    m_readyChip=makeChip("Not ready",ChipState::Idle,box);
    ready->addWidget(m_readyChip);
    m_readyText=makeMutedLabel({},box);
    ready->addWidget(m_readyText,1);
    grid->addLayout(ready,5,0,1,3);
    auto* phases=new QHBoxLayout;
    m_phase1Chip=makeChip("Phase 1",ChipState::Idle,box);
    m_phase2Chip=makeChip("Phase 2",ChipState::Idle,box);
    phases->addWidget(m_phase1Chip);
    phases->addWidget(m_phase2Chip);
    phases->addStretch(1);
    grid->addLayout(phases,6,0,1,3);
    m_prepare=new QPushButton(Theme::icon("folder",16),"Prepare Asset Pack",box);
    m_prepare->setCursor(Qt::PointingHandCursor);
    m_prepare->setAutoDefault(false);
    m_prepare->setMinimumHeight(34);
    grid->addWidget(m_prepare,7,0,1,3);
    grid->addWidget(m_start,8,0,1,3);
    connect(m_prepare,&QPushButton::clicked,this,&BlenderProcessingPage::prepare);

    connect(m_source,&QLineEdit::textChanged,this,&BlenderProcessingPage::sourceChanged);
    connect(m_asset,&QLineEdit::textEdited,this,[this]{m_assetEdited=!m_asset->text().trimmed().isEmpty();updateCheck();});
    connect(m_format,&QComboBox::currentTextChanged,this,&BlenderProcessingPage::updateCheck);
    connect(m_start,&QPushButton::clicked,this,&BlenderProcessingPage::start);
    return box;
}

QWidget* BlenderProcessingPage::createWorkerBox() {
    auto* box=new QGroupBox("Blender worker",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1,1);
    grid->addWidget(new QLabel("Blender",box),0,0,Qt::AlignTop);
    m_blenderPath=makeMutedLabel({},box);
    m_blenderPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(m_blenderPath,0,1);
    grid->addWidget(new QLabel("Bridge",box),1,0,Qt::AlignTop);
    m_bridgePath=makeMutedLabel({},box);
    m_bridgePath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(m_bridgePath,1,1);
    m_workerChip=makeChip("…",ChipState::Idle,box);
    grid->addWidget(m_workerChip,2,0,1,2,Qt::AlignLeft);
    grid->addWidget(makeMutedLabel("Blender starts in interactive mode with your normal user profile (Quad Remesher and the "
                                   "processing, baking, export and render presets come from it). Keep that Blender window open until the job ends.",box),3,0,1,2);
    auto* change=new QPushButton(Theme::icon("gear",16),"Change in Settings",box);
    change->setCursor(Qt::PointingHandCursor);
    connect(change,&QPushButton::clicked,this,&BlenderProcessingPage::settingsRequested);
    grid->addWidget(change,4,0,1,2,Qt::AlignLeft);
    grid->setRowStretch(5,1);
    return box;
}

namespace {
// Two-digit index field like the toolkit's ◀ 00 ▶ control.
class IndexSpinBox final : public QSpinBox {
public:
    using QSpinBox::QSpinBox;
protected:
    QString textFromValue(int value) const override {return QStringLiteral("%1").arg(value,2,10,QChar('0'));}
};
QPushButton* segment(const QString& text,QWidget* parent) {
    auto* button=new QPushButton(text,parent);
    button->setObjectName("segment");
    button->setCheckable(true);
    button->setAutoDefault(false);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}
QHBoxLayout* segmentRow(std::initializer_list<QPushButton*> buttons,bool exclusive,QWidget* parent) {
    auto* row=new QHBoxLayout;
    row->setSpacing(2);
    if(exclusive) {
        auto* group=new QButtonGroup(parent);
        group->setExclusive(true);
        for(auto* b:buttons)group->addButton(b);
    }
    for(auto* b:buttons)row->addWidget(b,1);
    return row;
}
}

QWidget* BlenderProcessingPage::createPhase2Box() {
    auto* box=new QGroupBox("Phase 2 control",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(8);
    // Wrapped labels break the height of this box in the row; keep every line unwrapped.
    box->setToolTip("The choices of the toolkit's Start Phase 2 dialog. MeshFlow sends them with the start; "
                    "Blender applies the preset first, then these values.");

    m_presetUnreal=segment("Unreal Export",box);
    m_presetUnreal->setIcon(Theme::icon("archive",16));
    m_presetUnreal->setToolTip("MID / LOW FBX, Blend and render only: no highpoly resculpting and no ZBrush");
    m_presetZbrush=segment("Unreal Export + ZBrush",box);
    m_presetZbrush->setIcon(Theme::icon("stack",16));
    m_presetZbrush->setToolTip("Whole pipeline including Retopo_01 resculpting, rebake and ZBrush ZTL");
    layout->addLayout(segmentRow({m_presetUnreal,m_presetZbrush},true,box));

    // A titled block that folds away; the choice is remembered.
    const auto section=[box,layout](const QString& id,const QString& title) {
        auto* header=new QToolButton(box);
        header->setText(title);
        header->setCheckable(true);
        header->setCursor(Qt::PointingHandCursor);
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        header->setStyleSheet("QToolButton{background:#16263a;border:0;border-radius:6px;padding:5px 8px;color:#e6eef7;font-weight:700;"
                              "text-align:left;}QToolButton:hover{background:#1d3350;}");
        auto* content=new QWidget(box);
        const QString key=QStringLiteral("blender/section_")+id;
        const auto fold=[header,content](bool open) {
            header->setArrowType(open?Qt::DownArrow:Qt::RightArrow);
            content->setVisible(open);
        };
        const bool open=QSettings().value(key,true).toBool();
        header->setChecked(open);
        fold(open);
        QObject::connect(header,&QToolButton::toggled,box,[fold,key](bool on){fold(on);QSettings().setValue(key,on);});
        auto* holder=new QWidget(box);
        auto* column=new QVBoxLayout(holder);
        column->setContentsMargins(0,0,0,0);
        column->setSpacing(6);
        column->addWidget(header);
        column->addWidget(content);
        layout->addWidget(holder);
        auto* inner=new QVBoxLayout(content);
        inner->setContentsMargins(4,0,0,2);
        inner->setSpacing(6);
        return std::pair<QWidget*,QVBoxLayout*>(holder,inner);
    };
    const auto highpoly=section("highpoly","Highpoly settings");
    m_highpoly=highpoly.first;

    m_skipRebake=new QCheckBox("Skip Rebake",box);
    m_skipRebake->setToolTip("Do not rebake Retopo_01 / Resculpting_01 and skip its Topology Guard: High Remesh, "
                             "Setup Resculpting and the UV repack still run, the mesh keeps no textures (ZBrush pipeline)");
    m_guardHigh=new QCheckBox("Topology Guard HIGH Remesh",box);
    m_guardHigh->setToolTip("Fix non-disk UV charts of the HIGH remesh result before Setup Resculpting (only with the rebake)");
    highpoly.second->addWidget(m_skipRebake);
    highpoly.second->addWidget(m_guardHigh);

    const auto check=[box](const QString& text,const QString& tip={}) {
        auto* c=new QCheckBox(text,box);
        c->setToolTip(tip);
        return c;
    };
    auto* processing=new QGridLayout;
    processing->setHorizontalSpacing(14);
    processing->setVerticalSpacing(4);
    m_autosave=check("Autosave collections","Autosave completed collections (the blend is also saved after each stage)");
    m_looseParts=check("Remove loose parts");
    m_guardHighest=check("Topology Guard highest","Topology Guard on the highest LOD");
    m_uvRepair=check("Smart UV repair");
    m_fixSource=check("Fix source before MID");
    m_tempCleanup=check("Clean temp files at end","Clean Temporary Files at End: backup saves and the Bakes folder, only after a run without failed assets");
    m_resculptBlend=check("Resculpting blend","Create a separate Resculpting blend even without ZBrush");
    const QList<QCheckBox*> switches{m_autosave,m_looseParts,m_guardHighest,m_uvRepair,m_fixSource,m_tempCleanup,m_resculptBlend};
    for(int i=0;i<switches.size();++i)processing->addWidget(switches[i],i/2,i%2);
    section("processing","Processing").second->addLayout(processing);

    auto* renders=new QHBoxLayout;
    renders->setSpacing(14);
    m_render=check("Auto Render");
    m_renderDimensions=check("Dimensions","A separate Dimensions pass after the asset previews");
    m_renderLods=check("LOD Renders");
    for(auto* c:{m_render,m_renderDimensions,m_renderLods})renders->addWidget(c);
    renders->addStretch(1);
    section("renders","Renders").second->addLayout(renders);

    m_stages=makeMutedLabel({},box);
    m_stages->setTextFormat(Qt::RichText);
    m_stages->setWordWrap(false);
    section("stages","Phase 2 will run").second->addWidget(m_stages);

    m_engineFab=segment("Unreal (FAB)",box);
    m_engineUnity=segment("Unity",box);
    layout->addLayout(segmentRow({m_engineFab,m_engineUnity},true,box));

    auto* grid=new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    grid->setColumnStretch(1,1);
    m_nameIndex=new IndexSpinBox(box);
    m_nameIndex->setRange(0,9999);
    m_versionIndex=new IndexSpinBox(box);
    m_versionIndex->setRange(0,9999);
    grid->addWidget(new QLabel("Name Index",box),0,0);
    grid->addWidget(m_nameIndex,0,1);
    grid->addWidget(new QLabel("Version Index",box),1,0);
    grid->addWidget(m_versionIndex,1,1);
    grid->addWidget(new QLabel("Export Format",box),2,0);
    m_fbx=segment("FBX",box);
    m_glb=segment("GLB",box);
    m_gltf=segment("GLTF",box);
    grid->addLayout(segmentRow({m_fbx,m_glb,m_gltf},false,box),2,1);
    m_normalMaps=new QComboBox(box);
    m_normalMaps->addItem("OpenGL","OPENGL");
    m_normalMaps->addItem("DirectX","DIRECTX");
    m_normalMaps->addItem("Both","BOTH");
    m_normalMaps->setToolTip("OpenGL: Unreal flips green on import · DirectX: ready for Unreal · Both: both conventions, DirectX referenced in the FBX");
    grid->addWidget(new QLabel("FBX Normal Maps",box),3,0);
    grid->addWidget(m_normalMaps,3,1);
    m_smoothing=new QComboBox(box);
    m_smoothing->addItem("Face","FACE");
    m_smoothing->addItem("Edge","EDGE");
    m_smoothing->addItem("Normals Only","OFF");
    grid->addWidget(new QLabel("FBX Smoothing Groups",box),4,0);
    grid->addWidget(m_smoothing,4,1);
    m_lodPreset=new QComboBox(box);
    m_lodPreset->addItem("Simple","simple");
    m_lodPreset->addItem("Standard","standard");
    m_lodPreset->addItem("Detailed","detailed");
    m_lodPreset->addItem("Complex","complex");
    m_lodPreset->addItem("Custom","custom");
    grid->addWidget(new QLabel("LOD Preset",box),5,0);
    grid->addWidget(m_lodPreset,5,1);
    const auto modeRow=[box,grid](const QString& title,QComboBox*& mode,QCheckBox*& embed,int row) {
        auto* holder=new QWidget(box);
        auto* line=new QHBoxLayout(holder);
        line->setContentsMargins(0,0,0,0);
        line->addWidget(new QLabel(title,holder));
        mode=new QComboBox(holder);
        line->addWidget(mode,1);
        embed=new QCheckBox("Textures inside",holder);
        embed->setToolTip("Store textures in the model file; otherwise they go to a separate Textures folder");
        line->addWidget(embed);
        grid->addWidget(holder,row,0,1,2);
        return holder;
    };
    m_glbRow=modeRow("GLB Mode",m_glbMode,m_glbEmbed,6);
    m_gltfRow=modeRow("GLTF Mode",m_gltfMode,m_gltfEmbed,7);
    layout->addLayout(grid);

    m_resize=new QCheckBox("Resize Before LODs",box);
    m_resize->setToolTip("Scale the restored assets to a new height before the LODs are made");
    layout->addWidget(m_resize);
    m_resizeOptions=new QWidget(box);
    auto* resize=new QVBoxLayout(m_resizeOptions);
    resize->setContentsMargins(0,0,0,0);
    resize->setSpacing(6);
    auto* height=new QHBoxLayout;
    height->addWidget(new QLabel("New Height (m)",m_resizeOptions));
    m_resizeHeight=new QDoubleSpinBox(m_resizeOptions);
    m_resizeHeight->setDecimals(3);
    m_resizeHeight->setRange(0.001,100000);
    m_resizeHeight->setSingleStep(0.1);
    height->addWidget(m_resizeHeight,1);
    resize->addLayout(height);
    m_resizeFirst=segment("First Asset Multiplier",m_resizeOptions);
    m_resizeFirst->setToolTip("The first asset gets the new height; the others are scaled by the same factor");
    m_resizeEach=segment("Same Height per Asset",m_resizeOptions);
    m_resizeEach->setToolTip("Every asset gets the new height with its own factor");
    resize->addLayout(segmentRow({m_resizeFirst,m_resizeEach},true,m_resizeOptions));
    layout->addWidget(m_resizeOptions);
    auto* assetHint=makeMutedLabel("Asset Name is the field in Pack.",box);
    assetHint->setWordWrap(false);
    layout->addWidget(assetHint);
    m_optionsProblem=new QLabel(box);
    m_optionsProblem->setStyleSheet("color:#f0687a;");
    m_optionsProblem->setWordWrap(true);
    m_optionsProblem->hide();
    layout->addWidget(m_optionsProblem);
    auto* defaults=new QPushButton(Theme::icon("reload",16),"Dialog defaults",box);
    defaults->setToolTip("Restore the values the toolkit's Start Phase 2 dialog opens with");
    defaults->setCursor(Qt::PointingHandCursor);
    defaults->setAutoDefault(false);
    connect(defaults,&QPushButton::clicked,this,[this]{setOptions(PipelineOptions{});applyPackIndex();});
    layout->addWidget(defaults,0,Qt::AlignLeft);
    layout->addStretch(1);

    // Like the dialog's preset button: choosing the ZBrush preset turns the HIGH remesh guard on.
    connect(m_presetZbrush,&QPushButton::toggled,this,[this](bool on){if(on && !m_loadingOptions)m_guardHigh->setChecked(true);});
    for(auto* b:{m_presetUnreal,m_presetZbrush,m_engineFab,m_engineUnity,m_fbx,m_glb,m_gltf})
        connect(b,&QPushButton::toggled,this,&BlenderProcessingPage::optionsChanged);
    for(auto* c:{m_skipRebake,m_guardHigh,m_renderLods,m_resize,m_render,m_renderDimensions,m_tempCleanup,m_autosave,m_looseParts,
                 m_guardHighest,m_uvRepair,m_fixSource,m_resculptBlend,m_glbEmbed,m_gltfEmbed})
        connect(c,&QCheckBox::toggled,this,&BlenderProcessingPage::optionsChanged);
    for(auto* b:{m_resizeFirst,m_resizeEach})connect(b,&QPushButton::toggled,this,&BlenderProcessingPage::optionsChanged);
    connect(m_resizeHeight,&QDoubleSpinBox::valueChanged,this,&BlenderProcessingPage::optionsChanged);
    for(auto* s:{m_nameIndex,m_versionIndex})connect(s,&QSpinBox::valueChanged,this,&BlenderProcessingPage::optionsChanged);
    for(auto* c:{m_normalMaps,m_smoothing,m_lodPreset,m_glbMode,m_gltfMode})connect(c,&QComboBox::currentIndexChanged,this,&BlenderProcessingPage::optionsChanged);
    return box;
}

PipelineOptions BlenderProcessingPage::options() const {
    PipelineOptions o;
    o.preset=m_presetZbrush->isChecked()?QStringLiteral("UNREAL_ZBRUSH"):QStringLiteral("UNREAL");
    o.skipRebake=m_skipRebake->isChecked();
    o.topologyGuardHigh=m_guardHigh->isChecked();
    o.engine=m_engineUnity->isChecked()?QStringLiteral("UNITY"):QStringLiteral("FAB");
    o.lodPreset=m_lodPreset->currentData().toString();
    o.renderLods=m_renderLods->isChecked();
    o.resize=m_resize->isChecked();
    o.resizeHeight=m_resizeHeight->value();
    o.resizeMode=m_resizeEach->isChecked()?QStringLiteral("EACH_HEIGHT"):QStringLiteral("FIRST_FACTOR");
    o.nameIndex=m_nameIndex->value();
    o.versionIndex=m_versionIndex->value();
    o.exportFbx=m_fbx->isChecked();
    o.exportGlb=m_glb->isChecked();
    o.fbxNormalMaps=m_normalMaps->currentData().toString();
    o.fbxSmoothing=m_smoothing->currentData().toString();
    o.tempCleanup=m_tempCleanup->isChecked();
    o.autosave=m_autosave->isChecked();
    o.looseParts=m_looseParts->isChecked();
    o.guardHighest=m_guardHighest->isChecked();
    o.uvRepair=m_uvRepair->isChecked();
    o.fixSource=m_fixSource->isChecked();
    o.resculptBlend=m_resculptBlend->isChecked();
    o.render=m_render->isChecked();
    o.renderDimensions=m_renderDimensions->isChecked();
    o.exportGltf=m_gltf->isChecked();
    o.glbMode=m_glbMode->currentData().toString();
    o.gltfMode=m_gltfMode->currentData().toString();
    o.glbEmbedTextures=m_glbEmbed->isChecked();
    o.gltfEmbedTextures=m_gltfEmbed->isChecked();
    return o;
}
// Each engine accepts its own single-file layouts; a choice both know is kept.
void BlenderProcessingPage::fillExportModes(const QString& engine) {
    if(m_modesEngine==engine)return;
    m_modesEngine=engine;
    const auto title=[](const QString& mode) {
        if(mode==QLatin1String("COMBINED"))return QStringLiteral("One File per Asset");
        if(mode==QLatin1String("SEPARATE"))return QStringLiteral("Separate Files / LODs");
        if(mode==QLatin1String("SHARED"))return QStringLiteral("Separate LODs / Shared Textures");
        if(mode==QLatin1String("AUTO"))return QStringLiteral("Follow Sort By");
        if(mode==QLatin1String("ONLY_HIGH"))return QStringLiteral("Only HIGH");
        if(mode==QLatin1String("ONLY_LOW"))return QStringLiteral("Only LOW");
        if(mode==QLatin1String("ASSET_POSITIONS"))return QStringLiteral("One File per Asset + Keep Positions");
        return QStringLiteral("Source + LODs");
    };
    for(const bool gltf:{false,true}) {
        auto* combo=gltf?m_gltfMode:m_glbMode;
        const QString chosen=combo->currentData().toString();
        const QSignalBlocker blocker(combo);
        combo->clear();
        for(const auto& mode:PipelineOptions::exportModes(engine,gltf))combo->addItem(title(mode),mode);
        const int index=combo->findData(chosen);
        combo->setCurrentIndex(index>=0?index:combo->findData(gltf?QStringLiteral("SOURCE_AND_LODS"):QStringLiteral("ASSET_POSITIONS")));
    }
}
void BlenderProcessingPage::setOptions(const PipelineOptions& o) {
    m_loadingOptions=true;
    (o.zbrush()?m_presetZbrush:m_presetUnreal)->setChecked(true);
    m_skipRebake->setChecked(o.skipRebake);
    m_guardHigh->setChecked(o.topologyGuardHigh);
    (o.engine==QLatin1String("UNITY")?m_engineUnity:m_engineFab)->setChecked(true);
    m_lodPreset->setCurrentIndex(qMax(0,m_lodPreset->findData(o.lodPreset)));
    m_renderLods->setChecked(o.renderLods);
    m_resize->setChecked(o.resize);
    m_resizeHeight->setValue(o.resizeHeight);
    (o.resizeMode==QLatin1String("EACH_HEIGHT")?m_resizeEach:m_resizeFirst)->setChecked(true);
    m_nameIndex->setValue(o.nameIndex);
    m_versionIndex->setValue(o.versionIndex);
    m_fbx->setChecked(o.exportFbx);
    m_glb->setChecked(o.exportGlb);
    m_normalMaps->setCurrentIndex(qMax(0,m_normalMaps->findData(o.fbxNormalMaps)));
    m_smoothing->setCurrentIndex(qMax(0,m_smoothing->findData(o.fbxSmoothing)));
    m_tempCleanup->setChecked(o.tempCleanup);
    m_autosave->setChecked(o.autosave);
    m_looseParts->setChecked(o.looseParts);
    m_guardHighest->setChecked(o.guardHighest);
    m_uvRepair->setChecked(o.uvRepair);
    m_fixSource->setChecked(o.fixSource);
    m_resculptBlend->setChecked(o.resculptBlend);
    m_render->setChecked(o.render);
    m_renderDimensions->setChecked(o.renderDimensions);
    m_gltf->setChecked(o.exportGltf);
    fillExportModes(o.engine);
    m_glbMode->setCurrentIndex(qMax(0,m_glbMode->findData(o.glbMode)));
    m_gltfMode->setCurrentIndex(qMax(0,m_gltfMode->findData(o.gltfMode)));
    m_glbEmbed->setChecked(o.glbEmbedTextures);
    m_gltfEmbed->setChecked(o.gltfEmbedTextures);
    m_loadingOptions=false;
    optionsChanged();
}
void BlenderProcessingPage::optionsChanged() {
    if(m_loadingOptions)return;
    fillExportModes(m_engineUnity->isChecked()?QStringLiteral("UNITY"):QStringLiteral("FAB"));
    const auto o=options();
    // Same visibility rules as the dialog: rebake options only for ZBrush, FBX options
    // only for an Unreal FBX export, Unity Name Index has two digits.
    m_highpoly->setVisible(o.zbrush());
    m_guardHigh->setEnabled(!o.skipRebake);
    m_resizeOptions->setVisible(o.resize);
    m_resculptBlend->setVisible(!o.zbrush());
    m_renderDimensions->setEnabled(o.render);
    m_renderLods->setEnabled(o.render);
    m_glbRow->setVisible(o.exportGlb);
    m_gltfRow->setVisible(o.exportGltf);
    const bool fbxOptions=o.exportFbx && o.engine!=QLatin1String("UNITY");
    m_normalMaps->setEnabled(fbxOptions);
    m_smoothing->setEnabled(fbxOptions);
    m_nameIndex->setMaximum(o.engine==QLatin1String("UNITY")?99:9999);
    QStringList stages;
    for(const auto& stage:o.stages())stages<<QStringLiteral("✓ %1").arg(stage);
    m_stages->setText(stages.join("<br>"));
    const auto problems=o.problems();
    m_optionsProblem->setText(problems.join('\n'));
    m_optionsProblem->setVisible(!problems.isEmpty());
    if(problems.isEmpty())o.save();
    updateCheck();
}

QWidget* BlenderProcessingPage::createProductionBox() {
    auto* box=new QGroupBox("Production",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(10);

    auto* head=new QHBoxLayout;
    m_stateChip=makeChip("Idle",ChipState::Idle,box);
    head->addWidget(m_stateChip);
    m_jobTitle=new QLabel("No job yet",box);
    m_jobTitle->setObjectName("cardTitle");
    head->addWidget(m_jobTitle);
    head->addStretch(1);
    m_message=makeMutedLabel({},box);
    m_message->setWordWrap(false);
    head->addWidget(m_message);
    layout->addLayout(head);

    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1000);
    m_progress->setValue(0);
    m_progress->setFormat("—");
    layout->addWidget(m_progress);

    auto* fields=new QGridLayout;
    fields->setHorizontalSpacing(18);
    fields->setVerticalSpacing(6);
    const QList<QPair<QString,QString>> names={
        {"phase","Phase"},{"stage","Stage"},{"assets","Assets"},{"file","Current file"},
        {"elapsed","Elapsed"},{"eta","ETA"},{"remesh","Quad Remesher"},{"phase2","Phase 2"},
        {"render","Render"},{"heartbeat","Blender heartbeat"},{"options","Phase 2 settings"}};
    for(int i=0;i<names.size();++i) {
        const int row=i/2,column=(i%2)*2;
        auto* name=new QLabel(names[i].second,box);
        name->setStyleSheet("color:#7f98b3;");
        fields->addWidget(name,row,column,Qt::AlignTop);
        auto* value=new QLabel("—",box);
        value->setWordWrap(true);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        // Never squeeze a row below one text line when the window is short.
        name->setMinimumHeight(name->fontMetrics().lineSpacing()+2);
        value->setMinimumHeight(value->fontMetrics().lineSpacing()+2);
        fields->addWidget(value,row,column+1,Qt::AlignTop);
        m_fields.insert(names[i].first,value);
    }
    fields->setColumnStretch(1,1);
    fields->setColumnStretch(3,1);
    layout->addLayout(fields);

    m_result=new QLabel(box);
    m_result->setWordWrap(true);
    m_result->setTextFormat(Qt::RichText);
    m_result->hide();
    layout->addWidget(m_result);
    m_issues=new QListWidget(box);
    m_issues->setSelectionMode(QAbstractItemView::NoSelection);
    m_issues->setMaximumHeight(130);
    m_issues->setWordWrap(true);
    m_issues->hide();
    layout->addWidget(m_issues);

    auto* links=new QHBoxLayout;
    links->setSpacing(6);
    m_openBlend=linkButton("Working blend","document",box);
    m_openFolder=linkButton("Pack folder","folder",box);
    m_phase1Report=linkButton("Phase 1 log","console",box);
    m_phase2Report=linkButton("Phase 2 log","console",box);
    m_managerReport=linkButton("MeshFlow report","document",box);
    m_consoleLog=linkButton("Blender console","console",box);
    m_closeBlender=linkButton("Close Blender","close",box);
    for(auto* button:{m_openBlend,m_openFolder,m_phase1Report,m_phase2Report,m_managerReport,m_consoleLog})links->addWidget(button);
    links->addStretch(1);
    links->addWidget(m_closeBlender);
    layout->addLayout(links);
    connect(m_openBlend,&QPushButton::clicked,this,[this]{openPath(m_record.lastStatus.value("blend").toString(m_record.blendPath));});
    connect(m_openFolder,&QPushButton::clicked,this,[this]{openPath(m_record.sourceDir);});
    connect(m_phase1Report,&QPushButton::clicked,this,[this]{openPath(m_record.lastStatus.value("phase1_report").toString());});
    connect(m_phase2Report,&QPushButton::clicked,this,[this]{openPath(m_record.lastStatus.value("phase2_report").toString());});
    connect(m_managerReport,&QPushButton::clicked,this,[this]{openPath(jobReportPath(m_record.sourceDir,m_record.jobId));});
    connect(m_consoleLog,&QPushButton::clicked,this,[this]{openPath(Session(m_record.sessionDir).logFile());});
    connect(m_closeBlender,&QPushButton::clicked,this,&BlenderProcessingPage::closeBlender);

    m_log=new QPlainTextEdit(box);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    m_log->setMinimumHeight(110);
    layout->addWidget(m_log,1);
    return box;
}

void BlenderProcessingPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refreshWorker();
    updateCheck();
}

void BlenderProcessingPage::setSource(const QString& root) {
    const QString native=QDir::toNativeSeparators(QDir::cleanPath(root.trimmed()));
    if(root.trimmed().isEmpty() || native==m_source->text())return;
    m_assetEdited=false;
    m_source->setText(native);
}
void BlenderProcessingPage::clearSource() {
    m_assetEdited=false;
    m_source->clear();
    QSettings().remove("blender/last_source");
}
void BlenderProcessingPage::sourceChanged() {
    if(m_sourceAssets)m_sourceAssets->setPackRoot(m_source->text().trimmed());
    if(!m_assetEdited)m_asset->setText(defaultAssetName(m_source->text().trimmed()));
    applyPackIndex();
    if(m_cleanupText)m_cleanupText->clear();
    updateCheck();
}

// The Name Index follows the number in front of the pack folder; it stays editable afterwards.
void BlenderProcessingPage::applyPackIndex() {
    const int index=packNameIndex(m_source->text());
    if(index>=0 && index<=m_nameIndex->maximum())m_nameIndex->setValue(index);
    m_versionIndex->setValue(1);
}

void BlenderProcessingPage::openPackBlend() {
    const QString blend=packBlendFile(m_source->text(),m_asset->text().trimmed());
    if(blend.isEmpty())return;
    const QString blender=WorkerConfig::load().blenderExecutable();
    if(blender.isEmpty() || !QProcess::startDetached(blender,{blend},QFileInfo(blend).absolutePath()))
        QMessageBox::warning(this,"Open Blend File",QStringLiteral("Blender could not be started for %1. Check the Blender path in Settings.").arg(blend));
    else appendLog(QStringLiteral("Opened %1 in Blender").arg(blend));
}

// "Ready for start" or why not, and whether the pack was prepared.
void BlenderProcessingPage::showReadiness() {
    const QString source=m_source->text().trimmed();
    const bool exists=!source.isEmpty() && QFileInfo(source).isDir();
    const QString blend=packBlendFile(source,m_asset->text().trimmed());
    m_openPackBlend->setEnabled(!blend.isEmpty());
    m_openPackBlend->setToolTip(blend.isEmpty()?QStringLiteral("This pack has no .blend file yet"):blend);
    QString prepareWhy;
    if(!exists)prepareWhy=QStringLiteral("Choose a pack folder first");
    else if(m_prepared || QFileInfo::exists(QDir(source).filePath(QStringLiteral("pack.layout.json"))))prepareWhy=QStringLiteral("The pack is already prepared");
    else if(!QDir(source).entryList({"*.blend"},QDir::Files).isEmpty())prepareWhy=QStringLiteral("The pack already has a working .blend");
    m_prepare->setToolTip(prepareWhy.isEmpty()?QStringLiteral("Move source folders and archives to !SourceFiles, name the references and create the working blend"):prepareWhy);
    const bool ready=exists && m_start->isEnabled();
    const QString first=m_phases.value("phase1").toString("none"),second=m_phases.value("phase2").toString("none");
    const bool finished=exists && m_phases.value("finished").toBool();
    const auto phaseChip=[](QLabel* chip,int number,const QString& state) {
        const bool done=state==QLatin1String("done"),failed=state==QLatin1String("failed"),partial=state==QLatin1String("partial");
        setChip(chip,QStringLiteral("Phase %1 %2").arg(number).arg(done?QStringLiteral("finished"):failed?QStringLiteral("failed")
                    :partial?QStringLiteral("not completed"):QStringLiteral("not run")),
                done?ChipState::Ready:failed?ChipState::Error:partial?ChipState::Warning:ChipState::Idle);
        chip->setVisible(true);
    };
    phaseChip(m_phase1Chip,1,first);
    phaseChip(m_phase2Chip,2,second);
    if(first==QLatin1String("none") && second==QLatin1String("none")) {m_phase1Chip->hide();m_phase2Chip->hide();}
    if(finished)setChip(m_readyChip,QStringLiteral("Finished · Завершен"),ChipState::Ready);
    else if(!ready && first==QLatin1String("done"))setChip(m_readyChip,QStringLiteral("Phase 1 finished"),ChipState::Warning);
    else setChip(m_readyChip,ready?QStringLiteral("Ready for start"):QStringLiteral("Not ready"),ready?ChipState::Ready:ChipState::Warning);
    QString text;
    if(!exists)text=QStringLiteral("No pack folder");
    else if(finished) {
        const QString at=m_phases.value("finalized_at").toString().left(16).replace('T',' ');
        text=at.isEmpty()?QStringLiteral("This pack is already finished"):QStringLiteral("This pack is already finished · %1").arg(at);
        const auto sources=m_phases.value("sources").toObject();
        const auto mark=[&sources](const char* key){return sources.value(QLatin1String(key)).toBool()?QStringLiteral("✓"):QStringLiteral("–");};
        text+=QStringLiteral("\nReports: Blender %1 · MeshFlow %2 · !Blend manifests %3").arg(mark("blender"),mark("meshflow"),mark("manifest"));
    } else if(!ready && first==QLatin1String("done"))text=QStringLiteral("Phase 2 is not finished yet");
    else if(m_prepared)text=ready?QStringLiteral("Prepared pack"):m_start->toolTip().section('\n',0,0);
    else if(!ready)text=m_start->toolTip().section('\n',0,0);
    else text=QStringLiteral("Not prepared: you can prepare it first, or start as it is");
    m_readyText->setText(text);
}

void BlenderProcessingPage::updateCheck() {
    const QString source=m_source->text().trimmed();
    const QString name=m_asset->text().trimmed().isEmpty()?defaultAssetName(source):m_asset->text().trimmed();
    if(source.isEmpty()) {
        m_blend->setText("—");
        m_check->setText("Choose a pack folder. Every supported mesh in it and its subfolders becomes one asset.");
        m_checkErrors={QStringLiteral("Choose the pack folder.")};
        m_prepared=false;
        m_phases={};
    } else {
        const auto check=checkSource(source,name,m_format->currentText());
        m_checkErrors=check.errors;
        m_prepared=check.prepared;
        m_phases=QFileInfo(source).isDir()?Projects::blenderPhases(source):QJsonObject();
        const bool finished=m_phases.value("finished").toBool();
        const bool firstDone=m_phases.value("phase1").toString()==QLatin1String("done");
        const QString finishedText=QStringLiteral("<span style='color:#34d399;font-weight:700'>✓ This pack is already finished.</span> "
            "<span style='color:#34d399'>Phase 1 finished · Phase 2 finished.</span>");
        // The pack of the shown job: its own working blend is not an error to report.
        const bool untouched=check.errors.isEmpty() && m_phases.value("phase1").toString()==QLatin1String("none")
            && m_phases.value("phase2").toString()==QLatin1String("none");
        if(!m_record.jobId.isEmpty() && !(untouched && isTerminal(m_record.state))
           && QDir::cleanPath(m_record.sourceDir).compare(QDir::cleanPath(source),Qt::CaseInsensitive)==0) {
            m_blend->setText(QDir::toNativeSeparators(m_record.blendPath));
            const QString job=QStringLiteral("MeshFlow job %1 (%2).").arg(m_record.jobId.left(8),stateTitle(m_record.state).toLower());
            m_check->setText(finished && isTerminal(m_record.state)?finishedText+QStringLiteral("<br>")+job
                :QStringLiteral("This pack belongs to %1 Choose a fresh pack folder for a new run.").arg(job));
            if(finished)m_checkErrors=QStringList{QStringLiteral("This pack is already finished.")};
            else if(m_checkErrors.isEmpty())m_checkErrors<<QStringLiteral("This pack was already started from MeshFlow.");
        } else {
        const QString existing=packBlendFile(source,name);
        m_blend->setText(finished && !existing.isEmpty()?QDir::toNativeSeparators(existing)
                         :check.blendPath.isEmpty()?QStringLiteral("—"):check.blendPath);
        QStringList lines;
        if(finished) {
            // Nothing is wrong with a finished pack: say so instead of the fresh-pack refusal.
            m_checkErrors=QStringList{QStringLiteral("This pack is already finished.")};
            lines<<finishedText<<QStringLiteral("To make it again, clean it up in the Cleanup panel and start over.");
        } else if(firstDone && !check.errors.isEmpty()) {
            lines<<QStringLiteral("<span style='color:#f5b84b'>Phase 1 is finished, Phase 2 is not. Finish it in Blender (Open Blend File), "
                                  "or clean the pack up to start over.</span>");
        } else {
            for(const auto& e:check.errors)lines<<QStringLiteral("<span style='color:#f0687a'>✕ %1</span>").arg(e.toHtmlEscaped());
        }
        if(!finished && !check.meshes.isEmpty()) {
            QStringList shown=check.meshes.mid(0,6);
            for(auto& m:shown)m=m.toHtmlEscaped();
            lines<<QStringLiteral("<span style='color:#34d399'>%1 source mesh(es)</span>: %2%3").arg(check.meshes.size())
                   .arg(shown.join(", ")).arg(check.meshes.size()>6?QStringLiteral(", …"):QString());
        }
        if(!finished && normalizeAssetName(name)!=name && !normalizeAssetName(name).isEmpty())
            lines<<QStringLiteral("Asset name is normalized to <b>%1</b>").arg(normalizeAssetName(name).toHtmlEscaped());
        m_check->setText(lines.join("<br>"));
        }
    }
    const auto config=WorkerConfig::load();
    const bool workerOk=config.problems().isEmpty();
    const auto active=m_store.active();
    const bool busy=m_call || m_agentStarts>0 || (active && !isTerminal(active->state));
    const QStringList optionProblems=m_presetZbrush?options().problems():QStringList{};
    const QFileInfo folder(m_source->text().trimmed());
    m_prepare->setEnabled(!busy && workerOk && folder.isAbsolute() && folder.isDir()
        && !QFileInfo::exists(QDir(folder.absoluteFilePath()).filePath(QStringLiteral("pack.layout.json")))
        && QDir(folder.absoluteFilePath()).entryList({"*.blend"},QDir::Files).isEmpty());
    m_start->setEnabled(m_checkErrors.isEmpty() && workerOk && !busy && optionProblems.isEmpty());
    m_start->setToolTip(busy?QStringLiteral("A Blender pipeline is running"):!workerOk?config.problems().join('\n')
                            :!m_checkErrors.isEmpty()?m_checkErrors.join('\n'):optionProblems.join('\n'));
    showReadiness();
    updateCleanup(m_call || (active && !isTerminal(active->state)
        && QDir::cleanPath(active->sourceDir).compare(QDir::cleanPath(m_source->text().trimmed()),Qt::CaseInsensitive)==0));
    updateReexport(busy);
    if(m_reference)m_reference->showPack(m_source->text().trimmed());
}

QWidget* BlenderProcessingPage::createReexportBox() {
    auto* box=new QGroupBox("Reexport",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(8);
    layout->addWidget(makeMutedLabel("Phase 4 Reexport of a finished pack: Blender opens its working blend, exports every asset again "
                                     "and rebuilds MeshInfo (pack and per format) from the scene. Use it after fixes in Blender or "
                                     "when a MeshInfo lists fewer assets than the pack has.",box));
    QSettings s;
    auto* formats=new QHBoxLayout;
    formats->setSpacing(12);
    const QList<QPair<QString,bool>> kinds={{"FBX",true},{"GLB",true},{"GLTF",true},{"BLEND",false}};
    for(const auto& kind:kinds) {
        auto* check=new QCheckBox(kind.first==QLatin1String("BLEND")?QStringLiteral("Blend"):kind.first,box);
        check->setChecked(s.value("blender/reexport_"+kind.first.toLower(),kind.second).toBool());
        connect(check,&QCheckBox::toggled,this,[this,key=kind.first](bool on){
            QSettings().setValue("blender/reexport_"+key.toLower(),on);
            updateCheck();
        });
        formats->addWidget(check);
        m_reexportFormats.insert(kind.first,check);
    }
    formats->addStretch(1);
    layout->addLayout(formats);
    const auto option=[&](const QString& text,const QString& key,bool fallback,const QString& tip){
        auto* check=new QCheckBox(text,box);
        check->setChecked(s.value("blender/"+key,fallback).toBool());
        check->setToolTip(tip);
        connect(check,&QCheckBox::toggled,this,[key](bool on){QSettings().setValue("blender/"+key,on);});
        layout->addWidget(check);
        return check;
    };
    m_reexportJson=option("Update MeshInfo JSON","reexport_json",true,"Rewrite MeshInfo.json and MeshInfo_FBX/GLB/GLTF.json with every asset of the scene");
    m_reexportClear=option("Clear the old exports of these formats first","reexport_clear",true,"Remove the previous files of the re-exported assets and formats");
    m_reexportRender=option("Render the previews again","reexport_render",false,"Phase 2 Auto Render before the export (assets, dimensions, LODs)");
    auto* row=new QHBoxLayout;
    m_reexport=new QPushButton(Theme::icon("reload",16),"Reexport all assets",box);
    m_reexport->setCursor(Qt::PointingHandCursor);
    m_reexport->setAutoDefault(false);
    m_reexport->setMinimumHeight(30);
    connect(m_reexport,&QPushButton::clicked,this,&BlenderProcessingPage::reexport);
    row->addWidget(m_reexport);
    row->addStretch(1);
    layout->addLayout(row);
    m_reexportText=makeMutedLabel({},box);
    m_reexportText->setWordWrap(true);
    layout->addWidget(m_reexportText);
    m_reexportTimer=new QTimer(this);
    m_reexportTimer->setInterval(2000);
    connect(m_reexportTimer,&QTimer::timeout,this,&BlenderProcessingPage::followReexport);
    return box;
}

void BlenderProcessingPage::updateReexport(bool busy) {
    if(!m_reexport)return;
    const QString blend=QDir::fromNativeSeparators(m_blend->text().trimmed());
    bool format=false;
    for(auto* check:m_reexportFormats)format=format||check->isChecked();
    const QString why=!m_phases.value("finished").toBool()?QStringLiteral("Reexport needs a pack whose Phase 1 + Phase 2 are finished")
        :!blend.endsWith(QLatin1String(".blend"),Qt::CaseInsensitive)||!QFileInfo(blend).isFile()?QStringLiteral("The pack has no working blend")
        :busy?QStringLiteral("A job is running on this pack"):!m_reexportJob.isEmpty()?QStringLiteral("Reexport is running")
        :!format?QStringLiteral("Choose at least one format"):QString();
    m_reexport->setEnabled(why.isEmpty() && !m_call);
    m_reexport->setToolTip(why.isEmpty()?QStringLiteral("Export every asset of the working blend again"):why);
}

void BlenderProcessingPage::reexport() {
    updateCheck();
    if(!m_reexport->isEnabled())return;
    const QString blend=QFileInfo(QDir::fromNativeSeparators(m_blend->text().trimmed())).absoluteFilePath();
    QJsonArray formats;
    QStringList names;
    for(const QString kind:{"FBX","GLB","GLTF","BLEND"})
        if(m_reexportFormats.value(kind)->isChecked()) {formats.append(kind);names<<kind;}
    QJsonObject options{{"formats",formats},{"json",m_reexportJson->isChecked()},{"clear_output",m_reexportClear->isChecked()},
                        {"modules",m_reexportRender->isChecked()?QJsonArray{"rerender"}:QJsonArray{}}};
    const auto answer=QMessageBox::question(this,"Reexport",
        QStringLiteral("Blender opens %1 and exports every asset again: %2.%3%4\n\nThe previous exports of these formats are %5. Start?")
            .arg(QDir::toNativeSeparators(blend),names.join(", "),
                 m_reexportJson->isChecked()?QStringLiteral("\nMeshInfo JSON is rewritten from the scene."):QString(),
                 m_reexportRender->isChecked()?QStringLiteral("\nThe previews are rendered again first."):QString(),
                 m_reexportClear->isChecked()?QStringLiteral("removed first"):QStringLiteral("overwritten")));
    if(answer!=QMessageBox::Yes)return;
    m_reexportText->setText("Opening the working blend in Blender…");
    appendLog(QStringLiteral("Reexport %1 (%2)").arg(QDir::toNativeSeparators(blend),names.join(", ")));
    m_call=m_dispatcher.invokeAsync("blender.assets_reexport",{{"asset","all"},{"blend",blend},{"options",options}},Caller::Ui);
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_call=nullptr;
        if(result.ok) {
            const QString state=result.data.value("state").toString();
            m_reexportJob=result.data.value("job_id").toString();
            if(state==QLatin1String("completed")) {
                m_reexportText->setText("Reexport finished.");
                appendLog("Reexport finished.","#34d399");
                m_reexportJob.clear();
            } else {
                m_reexportText->setText(QStringLiteral("Reexport running in Blender (job %1)…").arg(m_reexportJob.left(8)));
                m_reexportTimer->start();
            }
        } else if(!result.cancelled) {
            m_reexportText->setText(result.error);
            appendLog(result.error,"#f0687a");
            QMessageBox::warning(this,"Reexport",result.error);
        }
        updateCheck();
    });
    updateCheck();
}

void BlenderProcessingPage::followReexport() {
    if(m_reexportJob.isEmpty()) {m_reexportTimer->stop();return;}
    const auto result=m_dispatcher.invokeSync("blender.job_status",{{"job_id",m_reexportJob}},Caller::Ui);
    const auto status=result.data;
    const QString state=status.value("state").toString();
    const QString message=status.value("message").toString();
    const double percent=status.value("percent").toDouble();
    if(!result.ok || state==QLatin1String("failed") || status.contains("note")) {
        const QString error=!result.ok?result.error:status.value("error").toString(status.value("note").toString(message));
        m_reexportText->setText(QStringLiteral("Reexport failed: %1").arg(error));
        appendLog(QStringLiteral("Reexport failed: %1").arg(error),"#f0687a");
    } else if(state==QLatin1String("completed")) {
        m_reexportText->setText(QStringLiteral("Reexport finished. %1").arg(message));
        appendLog(QStringLiteral("Reexport finished. %1").arg(message),"#34d399");
    } else {
        m_reexportText->setText(QStringLiteral("Reexport %1% · %2").arg(qRound(percent)).arg(message));
        return;
    }
    m_reexportJob.clear();
    m_reexportTimer->stop();
    updateCheck();
}

QWidget* BlenderProcessingPage::createCleanupBox() {
    auto* box=new QGroupBox("Cleanup",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(8);
    layout->addWidget(makeMutedLabel("MeshFlow lists the files first (Blender is not needed); nothing is deleted until you confirm. "
                                     "The source folder !⁠SourceFiles, the references and the working blend stay.",box));
    auto* row=new QHBoxLayout;
    row->setSpacing(8);
    const QList<QPair<QString,QString>> actions={{"TEMP","Finalize: clear temp files"},{"PHASE2","Clear Phase 2 files"},
                                                 {"ALL","Start from scratch"}};
    for(const auto& action:actions) {
        const QString mode=action.first;
        auto* button=new QPushButton(Theme::icon(mode==QLatin1String("TEMP")?"archive":"close",16),action.second,box);
        button->setCursor(Qt::PointingHandCursor);
        button->setAutoDefault(false);
        button->setMinimumHeight(30);
        if(mode==QLatin1String("ALL"))button->setStyleSheet("QPushButton:enabled{color:#f0687a;}");
        connect(button,&QPushButton::clicked,this,[this,mode]{previewCleanup(mode);});
        row->addWidget(button,1);
        m_cleanup.insert(mode,button);
    }
    layout->addLayout(row);
    m_deleteBakes=new QCheckBox("Finalize also deletes Bakes",box);
    m_deleteBakes->setToolTip("The working blend may use the baked images; they are kept unless you check this");
    layout->addWidget(m_deleteBakes);
    m_cleanupText=makeMutedLabel({},box);
    layout->addWidget(m_cleanupText);
    return box;
}

void BlenderProcessingPage::updateCleanup(bool busy) {
    if(m_cleanup.isEmpty())return;
    const QString source=m_source->text().trimmed();
    const bool exists=!source.isEmpty() && QFileInfo(source).isDir();
    const QHash<QString,QString> help={
        {"TEMP","Delete backup saves and extra .blend files of a finished pack; the reports stay"},
        {"PHASE2","Delete the ! folders (except !SourceFiles) and Textures to run Phase 2 again"},
        {"ALL","Delete everything the pipeline made, keeping the sources and the working blend, to start over"}};
    for(auto it=m_cleanup.begin();it!=m_cleanup.end();++it) {
        const QString why=!exists?QStringLiteral("Choose a pack folder first"):busy?QStringLiteral("A job is running on this pack")
            :Cleanup::refusal(source,it.key());
        it.value()->setEnabled(why.isEmpty());
        it.value()->setToolTip(why.isEmpty()?help.value(it.key()):why);
    }
}

void BlenderProcessingPage::previewCleanup(const QString& mode) {
    updateCheck();
    if(m_call || !m_cleanup.value(mode)->isEnabled())return;
    const QString source=QFileInfo(m_source->text().trimmed()).absoluteFilePath();
    const bool bakes=m_deleteBakes->isChecked();
    m_cleanupText->setText("Scanning the pack…");
    m_call=m_dispatcher.invokeAsync("cleanup.preview",{{"source_dir",source},{"mode",mode},{"delete_bakes",bakes}},Caller::Ui);
    connect(m_call,&ToolCall::finished,this,[this,source,mode](const ToolResult& result){
        m_call=nullptr;
        m_cleanupText->setText(result.ok||result.cancelled?QString():result.error);
        if(!result.ok && !result.cancelled)QMessageBox::warning(this,"Cleanup",result.error);
        updateCheck();
        // The confirmation opens after the call has finished delivering its result.
        if(result.ok)QTimer::singleShot(0,this,[this,source,mode,data=result.data]{confirmCleanup(source,mode,data);});
    });
    updateCheck();
}

void BlenderProcessingPage::confirmCleanup(const QString& source,const QString& mode,const QJsonObject& preview) {
    const qint64 files=preview.value("files").toInteger();
    const auto size=[](double bytes){return QStringLiteral("%1 MB").arg(bytes/1048576.0,0,'f',1);};
    if(files==0) {
        m_cleanupText->setText("Nothing to clean: the pack has no such files.");
        return;
    }
    QStringList lines;
    for(const auto& value:preview.value("categories").toArray()) {
        const auto c=value.toObject();
        if(c.value("keep").toBool())lines<<QStringLiteral("Keep: %1").arg(c.value("label").toString());
        else if(c.value("files").toInt()>0)
            lines<<QStringLiteral("Delete: %1 — %2 file(s), %3").arg(c.value("label").toString()).arg(c.value("files").toInt()).arg(size(c.value("bytes").toDouble()));
    }
    for(const auto& kept:preview.value("kept").toArray())lines<<QStringLiteral("Keep: %1").arg(kept.toString());
    if(mode==QLatin1String("ALL"))lines<<QStringLiteral("Old asset collections in the blend are removed by Blender at the next pipeline start");
    if(mode==QLatin1String("PHASE2"))lines<<QStringLiteral("The asset collections in the blend stay: remove them in Blender before running Phase 2");
    QStringList warnings;
    const QString publication=Projects::inspectPack(source).value("publication").toObject().value("status").toString();
    if(mode!=QLatin1String("TEMP") && (publication==QLatin1String("published") || publication==QLatin1String("in_review")))
        warnings<<QStringLiteral("This pack is %1: its exported files will be deleted.").arg(Projects::publicationTitle(publication).toLower());
    if(mode==QLatin1String("ALL") && !preview.value("restartable").toBool())
        warnings<<QStringLiteral("This pack has the older layout: after the reset MeshFlow cannot start it, start it from Blender.");
    warnings<<QStringLiteral("Deleted files cannot be restored. Close other Blender windows with this pack first.");
    QStringList items;
    for(const auto& item:preview.value("items").toArray())items<<item.toString();
    if(preview.value("item_count").toInt()>items.size())items<<QStringLiteral("… %1 entries in total").arg(preview.value("item_count").toInt());

    QMessageBox box(QMessageBox::Warning,"Cleanup",
        QStringLiteral("%1\n\nDelete %2 file(s), %3?").arg(QDir::toNativeSeparators(source)).arg(files).arg(size(preview.value("bytes").toDouble())),
        QMessageBox::Cancel,this);
    box.setInformativeText(lines.join('\n')+QStringLiteral("\n\n")+warnings.join('\n'));
    box.setDetailedText(items.join('\n'));
    auto* remove=box.addButton("Delete",QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if(box.clickedButton()!=remove) {m_cleanupText->setText("Cleanup cancelled; nothing was deleted.");return;}
    if(mode!=QLatin1String("TEMP")) {
        // A reset throws away finished work: the pack name has to be typed.
        const QString name=QFileInfo(source).fileName();
        bool ok=false;
        const QString typed=QInputDialog::getText(this,"Confirm reset",
            QStringLiteral("Type the pack folder name to delete its files:\n%1").arg(name),QLineEdit::Normal,{},&ok);
        if(!ok || typed.trimmed()!=name) {m_cleanupText->setText("The name does not match; nothing was deleted.");return;}
    }
    if(m_call)return;
    m_cleanupText->setText("Cleaning the pack…");
    const bool bakes=mode==QLatin1String("TEMP") && preview.value("kept").toArray().isEmpty() && m_deleteBakes->isChecked();
    m_call=m_dispatcher.invokeAsync("cleanup.pack",{{"source_dir",source},{"mode",mode},{"delete_bakes",bakes},
        {"expect",QJsonObject{{"files",files},{"bytes",preview.value("bytes").toInteger()}}}},Caller::Ui);
    connect(m_call,&ToolCall::finished,this,[this,size](const ToolResult& result){
        m_call=nullptr;
        if(result.ok) {
            const QString done=QStringLiteral("Cleanup done: %1 file(s), %2 deleted.").arg(result.data.value("deleted_files").toInteger())
                .arg(size(result.data.value("deleted_bytes").toDouble()));
            m_cleanupText->setText(done);
            appendLog(done,"#34d399");
            for(const auto& e:result.data.value("errors").toArray())appendLog(e.toString(),"#f5b84b");
        } else if(!result.cancelled) {
            m_cleanupText->setText(result.error);
            appendLog(result.error,"#f0687a");
            QMessageBox::warning(this,"Cleanup",result.error);
        }
        updateCheck();
    });
    updateCheck();
}

void BlenderProcessingPage::refreshWorker() {
    const auto config=WorkerConfig::load();
    const QString exe=config.blenderExecutable();
    m_blenderPath->setText(exe.isEmpty()?QDir::toNativeSeparators(config.blenderPath):exe);
    m_bridgePath->setText(QDir::toNativeSeparators(config.bootstrapScript));
    const auto problems=config.problems();
    setChip(m_workerChip,problems.isEmpty()?QStringLiteral("Ready"):QStringLiteral("Not configured"),problems.isEmpty()?ChipState::Ready:ChipState::Error);
    m_workerChip->setToolTip(problems.join('\n'));
    setChip(m_headerChip,problems.isEmpty()?QStringLiteral("Ready"):QStringLiteral("Not configured"),problems.isEmpty()?ChipState::Ready:ChipState::Warning);
}

void BlenderProcessingPage::prepare() {
    updateCheck();
    if(!m_prepare->isEnabled())return;
    const QString source=QFileInfo(m_source->text().trimmed()).absoluteFilePath();
    const auto answer=QMessageBox::question(this,"Prepare Blender pack",
        QStringLiteral("Move source folders and ZIP archives into !SourceFiles, rename the references and create the working blend in %1?").arg(source));
    if(answer!=QMessageBox::Yes)return;
    m_call=m_dispatcher.invokeAsync("blender.prepare_pack",{{"source_dir",source}},Caller::Ui);
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_call=nullptr;
        if(result.ok)appendLog(QStringLiteral("Pack prepared; ready to start Phase 1 + Phase 2."),"#34d399");
        else if(!result.cancelled) {
            appendLog(result.error,"#f0687a");
            QMessageBox::warning(this,"Prepare Blender pack",result.error);
        }
        updateCheck();
    });
    updateCheck();
}

void BlenderProcessingPage::start() {
    updateCheck();
    if(!m_start->isEnabled())return;
    const QString source=QDir::toNativeSeparators(QDir::cleanPath(m_source->text().trimmed()));
    const QString name=normalizeAssetName(m_asset->text().trimmed().isEmpty()?defaultAssetName(source):m_asset->text().trimmed());
    const auto check=checkSource(source,name,m_format->currentText());
    const auto chosen=options();
    const auto answer=QMessageBox::question(this,"Start Blender pipeline",
        QStringLiteral("Blender will start and run Phase 1 + Phase 2 for %1 source mesh(es).\n\n"
                       "Pack folder: %2\nAsset name: %3\nWorking blend: %4\nPhase 2: %5\n\n"
                       "The toolkit writes the working blend, generated blends, textures, exports, renders and reports into the pack folder. Start?")
            .arg(check.meshes.size()).arg(source,name,check.blendPath,chosen.summary()));
    if(answer!=QMessageBox::Yes)return;
    QSettings s;
    s.setValue("blender/last_source",source);
    s.setValue("blender/last_format",m_format->currentText());
    m_log->clear();
    m_shownJob.clear();
    appendLog(QStringLiteral("Starting the pipeline for %1").arg(source));
    const QJsonObject args{{"source_dir",source},{"asset_name",name},{"import_format",m_format->currentText()},{"options",chosen.toJson()}};
    m_call=m_dispatcher.invokeAsync("blender.pipeline_start",args,Caller::Ui);
    connect(m_call,&ToolCall::logMessage,this,[this](LogLevel level,const QString& text){
        appendLog(text,level==LogLevel::Error?QStringLiteral("#f0687a"):level==LogLevel::Warning?QStringLiteral("#f5b84b"):QString());
    });
    connect(m_call,&ToolCall::progress,this,[this](const ToolProgress& p){if(!p.current.isEmpty())m_message->setText(p.current);});
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        if(result.ok)appendLog(QStringLiteral("Blender accepted job %1").arg(result.data.value("job_id").toString()),"#34d399");
        else if(!result.cancelled) {
            appendLog(result.error,"#f0687a");
            QMessageBox::warning(this,"Blender pipeline",result.error);
        }
        m_call=nullptr;
        updateCheck();
        poll();
    });
    updateCheck();
}

void BlenderProcessingPage::poll() {
    auto active=m_store.active();
    if(!active) {updateCheck();return;}
    if(!m_shownJob.isEmpty() && active->jobId!=m_shownJob && !isTerminal(m_shownState)) {
        if(const auto previous=m_store.job(m_shownJob);previous && isTerminal(previous->state)) {
            Observation last;
            last.state=previous->state;
            last.message=previous->error;
            last.status=previous->lastStatus;
            render(*previous,last);
        }
    }
    Observation observation;
    JobRecord record=*active;
    if(m_call || m_agentStarts>0) {
        // The starting call owns the record; show what it stored.
        observation.state=record.state;
        observation.message=m_message->text();
        observation.status=record.lastStatus;
        observation.heartbeatAge=Session(record.sessionDir).heartbeatAge(nowUnix());
    } else {
        record=refreshJob(m_store,record,&observation);
    }
    render(record,observation);
    updateCheck();
}

void BlenderProcessingPage::render(const JobRecord& record,const Observation& observation) {
    const bool newJob=record.jobId!=m_shownJob;
    const JobState previous=m_shownState;
    m_record=record;
    m_shownJob=record.jobId;
    m_shownState=record.state;
    if(newJob) {
        m_lastStage.clear();
        appendLog(QStringLiteral("Job %1 · %2 · %3").arg(record.jobId.left(8),record.assetName,QDir::toNativeSeparators(record.sourceDir)));
    } else if(previous!=record.state) {
        appendLog(QStringLiteral("State: %1").arg(stateTitle(record.state)),
                  record.state==JobState::Completed?QStringLiteral("#34d399"):isTerminal(record.state)?QStringLiteral("#f0687a"):QString());
        if(isTerminal(record.state))QApplication::alert(window());
    }

    setChip(m_stateChip,stateTitle(record.state)+(observation.stalled?QStringLiteral(" · no heartbeat"):QString()),chipFor(record.state,observation.stalled));
    m_jobTitle->setText(QStringLiteral("%1  ·  %2").arg(record.assetName,QFileInfo(record.sourceDir).fileName()));
    m_message->setText(observation.message);

    const auto& s=record.lastStatus;
    const auto p=s.value("progress").toObject();
    const int phase=p.value("phase").toInt();
    const bool terminal=isTerminal(record.state);
    double percent=p.value("combined_percent").toDouble(-1);
    if(record.state==JobState::Completed)percent=100;
    if(percent>=0) {
        m_progress->setValue(qRound(qBound(0.0,percent,100.0)*10));
        m_progress->setFormat(QStringLiteral("%1 %").arg(percent,0,'f',1));
    } else {
        m_progress->setValue(0);
        m_progress->setFormat(terminal?QStringLiteral("—"):stateTitle(record.state));
    }

    QString phaseText=QStringLiteral("—");
    if(phase==1)phaseText=QStringLiteral("Phase 1 · import and remesh");
    else if(phase==2)phaseText=QStringLiteral("Phase 2 · finalization");
    else if(s.contains("handoff"))phaseText=QStringLiteral("Phase 1 → Phase 2 handoff (%1)").arg(s.value("handoff").toString());
    else if(record.state==JobState::Completed)phaseText=QStringLiteral("Phase 1 + Phase 2 done");
    m_fields["phase"]->setText(phaseText);

    QString stage=phase==2?p.value("phase2_pipeline_stage_label").toString():p.value("batch_stage").toString();
    stage=humanize(stage);

    if(phase==2 && !p.value("phase2_pipeline_detail").toString().isEmpty())stage+=QStringLiteral(" — ")+p.value("phase2_pipeline_detail").toString();
    m_fields["stage"]->setText(stage.isEmpty()?QStringLiteral("—"):stage);
    if(!stage.isEmpty() && stage!=m_lastStage && !terminal) {appendLog(stage);m_lastStage=stage;}

    const int total=p.value("batch_total_count").toInt();
    const int imported=p.value("batch_imported_count").toInt();
    const int failed=p.value("batch_failed_count").toInt();
    QString assets=total>0?QStringLiteral("%1 / %2 imported").arg(imported).arg(total):QStringLiteral("—");
    if(failed>0)assets+=QStringLiteral(" · <span style='color:#f0687a'>%1 failed</span>").arg(failed);
    if(phase==2 || p.value("phase2_pipeline_total").toInt()>0)
        assets+=QStringLiteral(" · Phase 2 %1 / %2").arg(p.value("phase2_pipeline_collection_index").toInt()).arg(p.value("phase2_pipeline_collection_total").toInt());
    m_fields["assets"]->setText(assets);
    m_fields["file"]->setText(terminal||p.value("batch_current_file").toString().isEmpty()?QStringLiteral("—"):QFileInfo(p.value("batch_current_file").toString()).fileName());

    const double end=terminal&&record.finishedAt>0?record.finishedAt:nowUnix();
    m_fields["elapsed"]->setText(record.startedAt>0?duration(end-record.startedAt):QStringLiteral("—"));
    double eta=phase==2?p.value("phase2_pipeline_stage_eta").toDouble(-1):p.value("batch_eta_seconds").toDouble(-1);
    m_fields["eta"]->setText(!terminal && eta>0?duration(eta)+(phase==2?QStringLiteral(" (stage)"):QString()):QStringLiteral("—"));

    const auto remesh=p.value("remesh").toObject();
    const QString remeshMessage=humanize(remesh.value("message").toString());
    m_fields["remesh"]->setText(phase==1||remesh.value("percent").toDouble()>0
        ?QStringLiteral("%1 %%2").arg(remesh.value("percent").toDouble(),0,'f',0).arg(remeshMessage.isEmpty()?QString():QStringLiteral(" · ")+remeshMessage)
        :QStringLiteral("—"));
    const QString p2status=p.value("phase2_pipeline_status").toString();
    m_fields["phase2"]->setText(phase==2||p.value("phase2_done_count").toInt()>0
        ?QStringLiteral("%1 done · %2 failed · %3 skipped%4").arg(p.value("phase2_done_count").toInt()).arg(p.value("phase2_failed_count").toInt())
            .arg(p.value("phase2_skipped_count").toInt()).arg(p2status.isEmpty()?QString():QStringLiteral(" · ")+p2status)
        :QStringLiteral("—"));
    const auto render=p.value("render").toObject();
    m_fields["render"]->setText(render.value("total").toInt()>0
        ?QStringLiteral("%1 / %2%3").arg(render.value("completed").toInt()).arg(render.value("total").toInt()).arg(render.value("running").toBool()?QStringLiteral(" · rendering"):QString())
        :QStringLiteral("—"));
    m_fields["heartbeat"]->setText(observation.heartbeatAge<0?QStringLiteral("—"):QStringLiteral("%1 s ago · pid %2%3")
        .arg(qRound(observation.heartbeatAge)).arg(record.pid).arg(processAlive(record.pid)?QString():QStringLiteral(" · exited")));

    const auto applied=s.value("options").toObject(record.options);
    auto shown=PipelineOptions::fromJson(applied);
    if(!applied.contains("resize"))shown.resize=false; // a job from before Resize Before LODs
    m_fields["options"]->setText(applied.isEmpty()?QStringLiteral("— (worker defaults)"):shown.summary());

    // Result: what Blender reported, never inferred.
    m_issues->clear();
    QStringList issues;
    const auto collect=[&issues](const QJsonObject& report,const QString& phaseName) {
        for(const auto& e:report.value("errors").toArray())issues<<QStringLiteral("%1 error: %2").arg(phaseName,e.toObject().value("message").toString());
        if(report.contains("error"))issues<<QStringLiteral("%1: %2").arg(phaseName,report.value("error").toString());
    };
    collect(s.value("phase1").toObject(),"Phase 1");
    collect(s.value("phase2").toObject(),"Phase 2");
    const auto assetWarnings=s.value("asset_warnings").toObject();
    for(auto it=assetWarnings.begin();it!=assetWarnings.end();++it)issues<<QStringLiteral("%1: %2").arg(it.key(),it.value().toVariant().toString());
    if(!record.error.isEmpty() && record.state!=JobState::Completed)issues.prepend(record.error);
    int warnings=0;
    for(const auto& key:{"phase1","phase2"})warnings+=s.value(key).toObject().value("warnings").toArray().size();
    if(terminal) {
        m_result->show();
        if(record.state==JobState::Completed) {
            const auto p1=s.value("phase1").toObject().value("summary").toObject();
            const auto p2=s.value("phase2").toObject().value("summary").toObject();
            m_result->setText(QStringLiteral("<span style='color:#34d399;font-weight:700'>Completed successfully.</span> "
                                             "Phase 1: %1 of %2 files · Phase 2: %3 of %4 assets · %5 prepared asset(s)%6")
                .arg(p1.value("successful_files").toInt()).arg(p1.value("total_files").toInt())
                .arg(p2.value("successful_files").toInt()).arg(p2.value("total_files").toInt())
                .arg(s.value("assets").toArray().size())
                .arg(warnings?QStringLiteral(" · %1 warning(s) in the logs").arg(warnings):QString()));
        } else {
            m_result->setText(QStringLiteral("<span style='color:#f0687a;font-weight:700'>%1 with errors.</span> Nothing is passed to the next stage.")
                .arg(stateTitle(record.state)));
        }
    } else {
        m_result->hide();
    }
    for(const auto& issue:issues)m_issues->addItem(issue);
    m_issues->setVisible(!issues.isEmpty());
    const QString summary=terminal?(record.state==JobState::Completed?QString():issues.value(0,stateTitle(record.state)))
                                  :(stage.isEmpty()?observation.message:stage);
    emit pipelineObserved(record,summary,percent<0?-1:percent/100.0);

    m_openBlend->setEnabled(QFileInfo::exists(s.value("blend").toString(record.blendPath)));
    m_openFolder->setEnabled(QFileInfo(record.sourceDir).isDir());
    m_phase1Report->setEnabled(!s.value("phase1_report").toString().isEmpty());
    m_phase2Report->setEnabled(!s.value("phase2_report").toString().isEmpty());
    const QString own=jobReportPath(record.sourceDir,record.jobId);
    m_managerReport->setEnabled(!own.isEmpty());
    if(terminal && !own.isEmpty()) {
        QFile file(own);
        const auto report=file.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(file.readAll()).object():QJsonObject();
        const auto problems=report.value("problems").toArray();
        const bool verified=report.value("verdict").toString()==QLatin1String("verified");
        m_result->setText(m_result->text()+(verified
            ?QStringLiteral("<br><span style='color:#34d399'>MeshFlow check: %1 of %1 passed.</span>").arg(report.value("checks").toArray().size())
            :QStringLiteral("<br><span style='color:#f0687a'>MeshFlow check: %1 problem(s). %2</span>").arg(problems.size())
                .arg(problems.isEmpty()?QString():problems.first().toString().toHtmlEscaped())));
    }
    m_consoleLog->setEnabled(QFileInfo::exists(Session(record.sessionDir).logFile()));
    m_closeBlender->setEnabled(processAlive(record.pid));
}

void BlenderProcessingPage::appendLog(const QString& text,const QString& color) {
    const QString line=QStringLiteral("%1  %2").arg(QDateTime::currentDateTime().toString("HH:mm:ss"),text.toHtmlEscaped());
    auto* bar=m_log->verticalScrollBar();
    const bool follow=bar->value()>=bar->maximum()-4;
    m_log->appendHtml(color.isEmpty()?line:QStringLiteral("<span style='color:%1'>%2</span>").arg(color,line));
    if(follow) {
        // A wrapped last line is one block: scroll to the cursor, not just to the last block.
        m_log->moveCursor(QTextCursor::End);
        m_log->ensureCursorVisible();
    }
}
void BlenderProcessingPage::openPath(const QString& path) {
    if(path.isEmpty() || !QFileInfo::exists(path)) {QMessageBox::information(this,"MeshFlow",QStringLiteral("Not found: %1").arg(path));return;}
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
void BlenderProcessingPage::closeBlender() {
    if(!processAlive(m_record.pid))return;
    const bool running=!isTerminal(m_record.state);
    const auto answer=QMessageBox::question(this,"Close Blender",running
        ?QStringLiteral("The pipeline is still running. Closing Blender stops it and loses unsaved work; the job will be marked as interrupted. Close Blender?")
        :QStringLiteral("Close the Blender worker (pid %1)? The job is finished; unsaved changes made by hand in that Blender are lost.").arg(m_record.pid));
    if(answer!=QMessageBox::Yes)return;
    if(!terminateProcess(m_record.pid))QMessageBox::warning(this,"Close Blender","Blender could not be closed.");
    appendLog(QStringLiteral("Blender (pid %1) closed from MeshFlow").arg(m_record.pid));
    QTimer::singleShot(500,this,&BlenderProcessingPage::poll);
}
}
