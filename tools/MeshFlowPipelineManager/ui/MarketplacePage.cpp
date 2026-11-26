#include "MarketplacePage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Marketplace/ListingPresets.h"
#include <QDoubleSpinBox>
#include <QTimer>
#include "modules/PackageBuilder/PackageTypes.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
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
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QStandardItemModel>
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
    return label;
}
void setTone(QLabel* label,const char* color) {label->setStyleSheet(color?QStringLiteral("color:%1;").arg(QLatin1String(color)):QString());}
constexpr const char* kGood="#4fd18b";
constexpr const char* kWarn="#f5b84b";
constexpr const char* kBad="#f0687a";
constexpr const char* kMuted="#7c848e";

struct StepInfo {QString tool;QString title;};
StepInfo stepInfo(const QString& step) {
    if(step=="check")return {"market.bridge_status","Checking the connection"};
    if(step=="import")return {"market.import_reports","Importing reports"};
    if(step=="formats")return {"market.fill_formats","Filling Included formats"};
    if(step=="listing")return {"market.fill_listing","Filling listing fields"};
    return {"market.validate_listing","Validating the listing"};
}
}

MarketplacePage::MarketplacePage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("link","Marketplace Publishing",
        "Fills the Fab listing through the FAB Publisher Assistant Chrome extension: pack reports → Included formats, listing fields, "
        "validation, Submit for review only on your confirmation here and in the side panel.",&m_chip));
    setChip(m_chip,"Not checked",ChipState::Idle);
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(8);
    bodyLayout->addWidget(createPackBox());
    auto* columns=new QHBoxLayout;
    columns->setSpacing(8);
    columns->addWidget(createStepsBox(),3);
    columns->addWidget(createBridgeBox(),2);
    bodyLayout->addLayout(columns);
    bodyLayout->addWidget(createPresetBox());
    bodyLayout->addWidget(createUploadBox());
    bodyLayout->addWidget(createFormatsBox());
    bodyLayout->addWidget(createProgressBox(),1);
    layout->addWidget(body,1);

    QSettings s;
    QString pack=s.value("marketplace/pack_root").toString();
    if(pack.isEmpty())pack=s.value("media_gallery/pack_root").toString();
    if(pack.isEmpty())pack=s.value("package_builder/project_root").toString();
    m_pack->setText(QDir::toNativeSeparators(pack));
    showStatus({},QString());
    setBusy(false);

    // Agent calls (local channel) run in this core without dialogs: mirror their log and
    // result here and reload what they may have changed (upload state, formats, Output).
    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        if(call->caller()!=Caller::Agent || !call->toolId().startsWith(QLatin1String("market.")))return;
        const QString tool=call->toolId();
        appendLog(LogLevel::Info,QStringLiteral("Agent → %1").arg(tool));
        setChip(m_chip,QStringLiteral("Agent: %1…").arg(tool),ChipState::Busy);
        connect(call,&ToolCall::logMessage,this,&MarketplacePage::appendLog);
        connect(call,&ToolCall::finished,this,[this,tool](const ToolResult& result){
            if(result.ok)appendLog(LogLevel::Info,QStringLiteral("Agent → %1: done.").arg(tool));
            else appendLog(result.cancelled?LogLevel::Warning:LogLevel::Error,QStringLiteral("Agent → %1: %2").arg(tool,result.error));
            setChip(m_chip,result.ok?QStringLiteral("Done"):result.cancelled?QStringLiteral("Cancelled"):QStringLiteral("Failed"),
                    result.ok?ChipState::Ready:result.cancelled?ChipState::Warning:ChipState::Error);
            if(tool==QLatin1String("market.bridge_status"))showStatus(result.data,result.ok?QString():result.error);
            updateUpload();
            updateFormats();
        });
    });
}

QWidget* MarketplacePage::createPackBox() {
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
    connect(m_browse,&QPushButton::clicked,this,&MarketplacePage::choosePack);
    grid->addWidget(m_browse,0,2);
    // The pack folder is the pipeline Source in the window header; this page only follows it.
    m_pack->hide();
    m_browse->hide();
    auto* refresh=actionButton("Refresh","reload",box);
    connect(refresh,&QPushButton::clicked,this,[this]{this->refresh();});
    pinToTitle(box,refresh);
    m_output=valueLabel(box);
    m_reports=valueLabel(box);
    m_gallery=valueLabel(box);
    grid->addWidget(new QLabel("Output",box),1,0);
    grid->addWidget(m_output,1,1,1,3);
    grid->addWidget(new QLabel("Info JSON",box),2,0);
    grid->addWidget(m_reports,2,1,1,3);
    grid->addWidget(new QLabel("Media gallery",box),3,0);
    grid->addWidget(m_gallery,3,1,1,3);
    grid->setColumnStretch(1,1);
    return box;
}

QWidget* MarketplacePage::createBridgeBox() {
    auto* box=new QGroupBox("FAB Publisher Assistant",this);
    auto* form=new QFormLayout(box);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(6);
    m_bridgeState=valueLabel(box);
    m_bridgePort=valueLabel(box);
    m_page=valueLabel(box);
    m_product=valueLabel(box);
    m_titleCheck=valueLabel(box);
    m_bridgeState->setWordWrap(true);
    m_product->setWordWrap(true);
    form->addRow("Status",m_bridgeState);
    form->addRow("Bridge",m_bridgePort);
    form->addRow("Fab page",m_page);
    form->addRow("Panel product",m_product);
    form->addRow("Title",m_titleCheck);
    auto* buttons=new QHBoxLayout;
    auto* howTo=actionButton("How to Connect","document",box);
    connect(howTo,&QPushButton::clicked,this,&MarketplacePage::showInstructions);
    buttons->addWidget(howTo);
    m_startBridge=actionButton("Start Bridge","play",box);
    m_startBridge->setToolTip("Runs npm run bridge in the extension folder (Settings → Marketplace) in its own console window");
    connect(m_startBridge,&QPushButton::clicked,this,&MarketplacePage::startBridge);
    buttons->addWidget(m_startBridge);
    auto* copyToken=actionButton("Copy Token","save",box);
    copyToken->setToolTip("Copies the bridge access token for the side panel's Agent Control tab");
    connect(copyToken,&QPushButton::clicked,this,[this]{
        const auto token=Market::BridgeConfig::load().resolvedToken();
        if(token.isEmpty()) {QMessageBox::information(this,"Marketplace","No token yet: start the bridge once, it creates bridge\\.bridge-token.");return;}
        QApplication::clipboard()->setText(token);
        appendLog(LogLevel::Info,"Access token copied. Paste it into the side panel: Agent Control → Access token.");
    });
    buttons->addWidget(copyToken);
    auto* settings=actionButton("Settings","gear",box);
    connect(settings,&QPushButton::clicked,this,&MarketplacePage::settingsRequested);
    buttons->addWidget(settings);
    buttons->addStretch(1);
    form->addRow(buttons);
    return box;
}

QWidget* MarketplacePage::createStepsBox() {
    auto* box=new QGroupBox("Steps",this);
    auto* grid=new QGridLayout(box);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(8);
    int row=0;
    auto* modeRow=new QHBoxLayout;
    modeRow->addWidget(new QLabel("Mode",box));
    m_mode=new QComboBox(box);
    m_mode->addItem("Edit the listing open in Chrome","edit");
    m_mode->addItem("Create a new listing with ZIP uploads (next stage)","create");
    if(auto* model=qobject_cast<QStandardItemModel*>(m_mode->model()))model->item(1)->setEnabled(false);
    m_mode->setToolTip("Create mode (new draft, uploading every ZIP, then the same fill steps) is the next stage.");
    modeRow->addWidget(m_mode,1);
    grid->addLayout(modeRow,row++,0,1,4);
    const auto addStep=[&](const QString& number,QPushButton* action,const QString& text,QWidget* extra=nullptr) {
        auto* index=new QLabel(number,box);
        index->setStyleSheet("color:#00d2ff;font-weight:600;");
        grid->addWidget(index,row,0,Qt::AlignTop);
        action->setMinimumWidth(200);
        action->setStyleSheet("QPushButton{text-align:left;padding-left:12px;}");
        grid->addWidget(action,row,1,Qt::AlignTop);
        auto* description=makeMutedLabel(text,box);
        description->setWordWrap(true);
        grid->addWidget(description,row,2);
        if(extra)grid->addWidget(extra,row,3,Qt::AlignTop);
        ++row;
    };
    m_stepCheck=actionButton("Check Connection","play",box,"primary");
    connect(m_stepCheck,&QPushButton::clicked,this,&MarketplacePage::checkConnection);
    addStep("1",m_stepCheck,"Bridge, side panel and the Fab listing open in Chrome.");
    m_stepImport=actionButton("Import Reports","play",box,"primary");
    connect(m_stepImport,&QPushButton::clicked,this,[this]{runSteps({"import"});});
    m_reportMode=new QComboBox(box);
    m_reportMode->addItem("Average","average");
    m_reportMode->addItem("Range","range");
    m_reportMode->setToolTip("Per-asset metrics: average of the MID/HIGH meshes, or min–max ranges");
    m_reportMode->setCurrentIndex(qMax(0,m_reportMode->findData(QSettings().value("marketplace/report_mode","average"))));
    connect(m_reportMode,&QComboBox::activated,this,[this]{QSettings().setValue("marketplace/report_mode",m_reportMode->currentData());});
    addStep("2",m_stepImport,"Output MeshInfo / ProjectInfo JSON → the panel's Included formats data. Fab is not changed.",m_reportMode);
    // Listing fields and validation work on Fab's main product view; filling the formats switches Fab
    // to each format's page and leaves it on the last one, so the formats come last.
    m_stepListing=actionButton("Fill Listing Fields","play",box,"primary");
    connect(m_stepListing,&QPushButton::clicked,this,[this]{runSteps({"listing"});});
    m_replaceTags=new QCheckBox("Replace tags",box);
    m_replaceTags->setToolTip("Remove the listing's current tags first; off: the panel's tags are added");
    m_replaceTags->setChecked(QSettings().value("marketplace/replace_tags",false).toBool());
    connect(m_replaceTags,&QCheckBox::toggled,this,[](bool on){QSettings().setValue("marketplace/replace_tags",on);});
    addStep("3",m_stepListing,"Title, description, category, prices, tags from the panel product. Overwrites them on Fab. "
                              "Needs Fab's main product view.",m_replaceTags);
    m_stepValidate=actionButton("Validate Listing","play",box,"primary");
    connect(m_stepValidate,&QPushButton::clicked,this,[this]{runSteps({"validate"});});
    addStep("4",m_stepValidate,"Checks title and description and reads Fab's errors back (main product view).");
    m_stepFormats=actionButton("Fill Included Formats","play",box,"primary");
    connect(m_stepFormats,&QPushButton::clicked,this,[this]{runSteps({"formats"});});
    addStep("5",m_stepFormats,"Technical details of every format attached to the listing. Fab stays on the last format's page.");
    m_stepSubmit=actionButton("Submit for Review","link",box,"danger");
    connect(m_stepSubmit,&QPushButton::clicked,this,&MarketplacePage::submitForReview);
    m_publication=new QComboBox(box);
    m_publication->addItem("Automatic publication","automatic");
    m_publication->addItem("Manual publication","manual");
    m_publication->setToolTip("After Fab's review: automatic = Fab publishes as soon as it passes; manual = you publish it yourself");
    m_publication->setCurrentIndex(qMax(0,m_publication->findData(QSettings().value("marketplace/publication","automatic"))));
    connect(m_publication,&QComboBox::activated,this,[this]{QSettings().setValue("marketplace/publication",m_publication->currentData());});
    addStep("6",m_stepSubmit,"Fab's Submit for review on the listing open in Chrome, then its dialog with the publication choice. "
                             "You confirm here and approve once more in the side panel. Never part of Run Steps.",m_publication);
    auto* runRow=new QHBoxLayout;
    m_runAll=actionButton("Run Steps 1–5","play",box,"primary");
    connect(m_runAll,&QPushButton::clicked,this,[this]{
        QStringList steps{"check","import"};
        if(m_includeListing->isChecked())steps<<"listing";
        steps<<"validate"<<"formats";
        runSteps(steps);
    });
    runRow->addWidget(m_runAll);
    m_includeListing=new QCheckBox("Include step 3 (listing fields)",box);
    m_includeListing->setChecked(QSettings().value("marketplace/include_listing",false).toBool());
    connect(m_includeListing,&QCheckBox::toggled,this,[this](bool on){
        QSettings().setValue("marketplace/include_listing",on);
        m_runAll->setText(on?"Run Steps 1–5":"Run Steps 1–2, 4–5");
    });
    m_runAll->setText(m_includeListing->isChecked()?"Run Steps 1–5":"Run Steps 1–2, 4–5");
    runRow->addWidget(m_includeListing);
    runRow->addStretch(1);
    grid->addLayout(runRow,row,1,1,3);
    grid->setColumnStretch(2,1);
    return box;
}

QWidget* MarketplacePage::createFormatsBox() {
    auto* box=new QGroupBox("Included Formats",this);
    auto* layout=new QVBoxLayout(box);
    m_formats=new QTableWidget(int(Market::formatSlots().size()),6,box);
    m_formats->setHorizontalHeaderLabels({"Format","Info JSON (Output)","ZIP (Output)","Panel data","Fab result","Fab file"});
    m_formats->verticalHeader()->hide();
    m_formats->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_formats->setSelectionMode(QAbstractItemView::NoSelection);
    m_formats->setFocusPolicy(Qt::NoFocus);
    m_formats->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_formats->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    // Rows fit the Replace on Fab buttons.
    constexpr int rowHeight=38;
    m_formats->setFixedHeight(m_formats->horizontalHeader()->sizeHint().height()+int(Market::formatSlots().size())*rowHeight+4);
    for(int r=0;r<m_formats->rowCount();++r) {
        m_formats->setRowHeight(r,rowHeight);
        for(int c=0;c<5;++c)m_formats->setItem(r,c,new QTableWidgetItem);
        const QString format=Market::formatSlots().at(r).fabName;
        m_formats->item(r,0)->setText(format);
        // Uploads the Output archive in place of the format's file on Fab ("Replace file").
        auto* replace=new QPushButton("Replace on Fab",m_formats);
        replace->setObjectName(QStringLiteral("replace_%1").arg(r));
        replace->setAccessibleName(QStringLiteral("Replace %1 file on Fab").arg(format));
        replace->setCursor(Qt::PointingHandCursor);
        connect(replace,&QPushButton::clicked,this,[this,format]{replaceFormatFile(format);});
        m_formats->setCellWidget(r,5,replace);
    }
    m_formats->horizontalHeader()->setSectionResizeMode(5,QHeaderView::Fixed);
    if(auto* first=m_formats->cellWidget(0,5))m_formats->setColumnWidth(5,first->sizeHint().width()+24);
    layout->addWidget(m_formats);
    auto* note=new QLabel("Replace on Fab uploads the format's ZIP from Output in place of the file on the open listing (Fab's Replace file). "
                          "The side panel must stay open until Fab lists the new file.",box);
    note->setObjectName("cardText");
    note->setWordWrap(true);
    layout->addWidget(note);
    return box;
}

QWidget* MarketplacePage::createPresetBox() {
    auto* box=new QGroupBox("Listing Preset",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    auto* head=new QHBoxLayout;
    auto* detect=actionButton("Detect Open Listing","search",box);
    detect->setToolTip("Reads the listing open in Chrome and switches to its pack, loading the pack's latest preset");
    connect(detect,&QPushButton::clicked,this,&MarketplacePage::detectOpenListing);
    head->addWidget(detect);
    head->addWidget(new QLabel("Version",box));
    m_presetHistory=new QComboBox(box);
    m_presetHistory->setMinimumWidth(260);
    m_presetHistory->setToolTip("Latest is autosaved while you edit; Save Version and every fill keep a dated copy");
    head->addWidget(m_presetHistory);
    auto* restore=actionButton("Restore","reload",box);
    restore->setToolTip("Load the selected version into the editor (it becomes the latest preset)");
    connect(restore,&QPushButton::clicked,this,[this]{
        const QString file=m_presetHistory->currentData().toString();
        if(file.isEmpty())return;
        const auto manifest=Market::loadPresetFile(file);
        if(manifest.isEmpty()) {appendLog(LogLevel::Error,QStringLiteral("Cannot read %1").arg(QDir::toNativeSeparators(file)));return;}
        showPreset(manifest);
        if(savePresetNow(QStringLiteral("restored")))appendLog(LogLevel::Info,QStringLiteral("Preset restored from %1").arg(m_presetHistory->currentText()));
    });
    head->addWidget(restore);
    auto* save=actionButton("Save Version","document",box);
    connect(save,&QPushButton::clicked,this,[this]{if(savePresetNow(QStringLiteral("saved")))appendLog(LogLevel::Info,"Preset version saved.");});
    head->addWidget(save);
    auto* folder=actionButton("Open Folder","folder",box);
    connect(folder,&QPushButton::clicked,this,[this]{
        const QString dir=Market::presetFolder(packRoot());
        if(!dir.isEmpty()) {QDir().mkpath(dir);QDesktopServices::openUrl(QUrl::fromLocalFile(dir));}
    });
    head->addWidget(folder);
    head->addStretch(1);
    auto* fill=actionButton("Save && Fill on Fab","play",box,"primary");
    fill->setToolTip("Saves a version and runs Main information for the pack's listing (it must be open in Chrome)");
    connect(fill,&QPushButton::clicked,this,[this]{if(savePresetNow(QStringLiteral("filled")))runUploadStep(QStringLiteral("info"));});
    head->addWidget(fill);
    layout->addLayout(head);

    auto* form=new QGridLayout;
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(6);
    m_presetTitle=new QLineEdit(box);
    m_presetTitleCount=valueLabel(box);
    form->addWidget(new QLabel("Title",box),0,0);
    form->addWidget(m_presetTitle,0,1,1,3);
    form->addWidget(m_presetTitleCount,0,4);
    m_presetDescription=new QPlainTextEdit(box);
    m_presetDescription->setMinimumHeight(220);
    m_presetDescription->setPlaceholderText("Markdown description, as it is filled on Fab");
    form->addWidget(new QLabel("Description",box),1,0,Qt::AlignTop);
    form->addWidget(m_presetDescription,1,1,1,4);
    m_presetCategory=new QLineEdit(box);
    m_presetCategory->setPlaceholderText("Environments / Desert");
    form->addWidget(new QLabel("Category",box),2,0);
    form->addWidget(m_presetCategory,2,1);
    m_presetPersonal=new QDoubleSpinBox(box);
    m_presetProfessional=new QDoubleSpinBox(box);
    for(auto* price:{m_presetPersonal,m_presetProfessional}) {price->setRange(0,9999);price->setDecimals(2);price->setPrefix("$ ");}
    auto* prices=new QHBoxLayout;
    prices->addWidget(new QLabel("Personal",box));
    prices->addWidget(m_presetPersonal);
    prices->addWidget(new QLabel("Professional",box));
    prices->addWidget(m_presetProfessional);
    form->addLayout(prices,2,2,1,3);
    m_presetTags=new QLineEdit(box);
    m_presetTags->setPlaceholderText("Comma-separated, one word each works best (Fab rejected \"Red Rock\")");
    m_presetTagCount=valueLabel(box);
    form->addWidget(new QLabel("Tags",box),3,0);
    form->addWidget(m_presetTags,3,1,1,3);
    form->addWidget(m_presetTagCount,3,4);
    m_presetAi=new QCheckBox("AI-generated content (disclosure)",box);
    m_presetReplaceTags=new QCheckBox("Replace the listing's tags when filling",box);
    auto* flags=new QHBoxLayout;
    flags->addWidget(m_presetAi);
    flags->addWidget(m_presetReplaceTags);
    flags->addStretch(1);
    form->addLayout(flags,4,1,1,4);
    form->setColumnStretch(1,2);
    form->setColumnStretch(2,1);
    layout->addLayout(form);
    m_presetStatus=new QLabel(box);
    m_presetStatus->setObjectName("cardText");
    m_presetStatus->setWordWrap(true);
    layout->addWidget(m_presetStatus);

    m_presetTimer=new QTimer(this);
    m_presetTimer->setSingleShot(true);
    m_presetTimer->setInterval(1500);
    connect(m_presetTimer,&QTimer::timeout,this,[this]{if(m_presetDirty)savePresetNow(QStringLiteral("autosave"));});
    connect(m_presetTitle,&QLineEdit::textChanged,this,&MarketplacePage::presetEdited);
    connect(m_presetDescription,&QPlainTextEdit::textChanged,this,&MarketplacePage::presetEdited);
    connect(m_presetCategory,&QLineEdit::textChanged,this,&MarketplacePage::presetEdited);
    connect(m_presetTags,&QLineEdit::textChanged,this,&MarketplacePage::presetEdited);
    connect(m_presetPersonal,&QDoubleSpinBox::valueChanged,this,&MarketplacePage::presetEdited);
    connect(m_presetProfessional,&QDoubleSpinBox::valueChanged,this,&MarketplacePage::presetEdited);
    connect(m_presetAi,&QCheckBox::toggled,this,&MarketplacePage::presetEdited);
    connect(m_presetReplaceTags,&QCheckBox::toggled,this,&MarketplacePage::presetEdited);
    return box;
}

namespace {
QStringList splitTags(const QString& text) {
    QStringList tags;
    for(const auto& part:text.split(',',Qt::SkipEmptyParts))if(const QString tag=part.trimmed();!tag.isEmpty() && !tags.contains(tag,Qt::CaseInsensitive))tags<<tag;
    return tags;
}
}

void MarketplacePage::loadPreset() {
    // Never lose edits of the previous pack.
    if(m_presetDirty && !m_presetPack.isEmpty() && m_presetPack!=packRoot())savePresetNow(QStringLiteral("autosave"));
    m_presetPack=packRoot();
    QString source;
    QDateTime at;
    const auto manifest=m_presetPack.isEmpty()?QJsonObject():Market::loadLatestPreset(m_presetPack,&source,&at);
    showPreset(manifest);
    m_presetDirty=false;
    if(m_presetPack.isEmpty())m_presetStatus->setText("Choose a pack (Source) or click Detect Open Listing.");
    else if(manifest.isEmpty())m_presetStatus->setText(QStringLiteral("No preset for %1 yet: type the listing information, it is saved as you go.").arg(QFileInfo(m_presetPack).fileName()));
    else m_presetStatus->setText(QStringLiteral("%1 · %2 %3 · %4").arg(QFileInfo(m_presetPack).fileName(),
        source==QLatin1String("pack")?QStringLiteral("imported from the pack's FabListing.json,"):QStringLiteral("latest preset,"),
        at.toString(QStringLiteral("yyyy-MM-dd HH:mm")),QDir::toNativeSeparators(Market::presetFolder(m_presetPack))));
    updatePresetHistory();
}

void MarketplacePage::showPreset(const QJsonObject& manifest) {
    m_presetLoading=true;
    m_preset=manifest;
    const auto product=manifest.value("product").toObject();
    const auto pricing=manifest.value("pricing").toObject();
    m_presetTitle->setText(product.value("title").toString());
    m_presetDescription->setPlainText(product.value("description").toString());
    m_presetCategory->setText(product.value("category").toString());
    QStringList tags;
    for(const auto& t:product.value("tags").toArray())tags<<t.toString();
    m_presetTags->setText(tags.join(", "));
    m_presetPersonal->setValue(pricing.value("personal").toDouble());
    m_presetProfessional->setValue(pricing.value("professional").toDouble());
    m_presetAi->setChecked(product.value("aiGenerated").toBool());
    m_presetReplaceTags->setChecked(manifest.value("fab").toObject().value("replaceTags").toBool());
    m_presetLoading=false;
    m_presetTitleCount->setText(QStringLiteral("%1 / 80").arg(m_presetTitle->text().size()));
    m_presetTagCount->setText(QStringLiteral("%1 tags").arg(tags.size()));
}

QJsonObject MarketplacePage::presetFromFields() const {
    QJsonObject manifest=m_preset;
    if(!manifest.contains("schemaVersion"))manifest.insert("schemaVersion","1.0");
    auto product=manifest.value("product").toObject();
    product.insert("title",m_presetTitle->text().trimmed());
    product.insert("description",m_presetDescription->toPlainText());
    if(!product.contains("descriptionFormat"))product.insert("descriptionFormat","markdown");
    const QString category=m_presetCategory->text().trimmed();
    product.insert("category",category);
    product.insert("tags",QJsonArray::fromStringList(splitTags(m_presetTags->text())));
    product.insert("aiGenerated",m_presetAi->isChecked());
    manifest.insert("product",product);
    auto fab=manifest.value("fab").toObject();
    if(!fab.contains("productType"))fab.insert("productType","3D");
    QStringList path;
    for(const auto& part:category.split('/',Qt::SkipEmptyParts))path<<part.trimmed();
    if(!path.isEmpty())fab.insert("categoryPath",QJsonArray::fromStringList(path));
    fab.insert("replaceTags",m_presetReplaceTags->isChecked());
    if(!fab.contains("applyPricing"))fab.insert("applyPricing",true);
    if(!fab.contains("applyAiDisclosure"))fab.insert("applyAiDisclosure",true);
    manifest.insert("fab",fab);
    auto pricing=manifest.value("pricing").toObject();
    if(!pricing.contains("license"))pricing.insert("license","standard");
    pricing.insert("personal",m_presetPersonal->value());
    pricing.insert("professional",m_presetProfessional->value());
    manifest.insert("pricing",pricing);
    return manifest;
}

void MarketplacePage::presetEdited() {
    if(m_presetLoading)return;
    m_presetTitleCount->setText(QStringLiteral("%1 / 80").arg(m_presetTitle->text().size()));
    setTone(m_presetTitleCount,m_presetTitle->text().size()>80?kBad:nullptr);
    m_presetTagCount->setText(QStringLiteral("%1 tags").arg(splitTags(m_presetTags->text()).size()));
    if(m_presetPack.isEmpty())return;
    m_presetDirty=true;
    m_presetStatus->setText("Unsaved changes…");
    m_presetTimer->start();
}

bool MarketplacePage::savePresetNow(const QString& kind) {
    if(m_presetPack.isEmpty() || m_presetPack!=packRoot()) {
        if(kind!=QLatin1String("autosave"))QMessageBox::information(this,"Listing Preset","Choose the pack first (Source or Detect Open Listing).");
        return false;
    }
    const auto manifest=presetFromFields();
    if(manifest.value("product").toObject().value("title").toString().isEmpty()) {
        if(kind!=QLatin1String("autosave"))QMessageBox::information(this,"Listing Preset","The preset needs a title.");
        return false;
    }
    QString error;
    if(!Market::savePreset(m_presetPack,manifest,kind,&error)) {
        appendLog(LogLevel::Error,error);
        m_presetStatus->setText(error);
        return false;
    }
    m_preset=manifest;
    m_presetDirty=false;
    m_presetTimer->stop();
    m_presetStatus->setText(QStringLiteral("%1 %2 · %3").arg(kind==QLatin1String("autosave")?QStringLiteral("Autosaved"):QStringLiteral("Saved (%1)").arg(kind),
        QTime::currentTime().toString("HH:mm:ss"),QDir::toNativeSeparators(Market::presetFolder(m_presetPack))));
    if(kind!=QLatin1String("autosave"))updatePresetHistory();
    return true;
}

void MarketplacePage::updatePresetHistory() {
    m_presetHistory->clear();
    m_presetHistory->addItem(QStringLiteral("Latest"),QString());
    for(const auto& v:Market::presetHistory(m_presetPack))
        m_presetHistory->addItem(QStringLiteral("%1 · %2").arg(v.at.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),v.kind),v.file);
}

void MarketplacePage::detectOpenListing() {
    if(isBusy())return;
    if(m_presetDirty)savePresetNow(QStringLiteral("autosave"));
    m_current->setText(QStringLiteral("Reading the listing open in Chrome…"));
    m_call=m_dispatcher.invokeAsync("market.bridge_status",{},Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&MarketplacePage::appendLog);
    connect(m_call,&ToolCall::finished,this,[this](const ToolResult& result){
        m_call=nullptr;
        showStatus(result.data,result.ok?QString():result.error);
        setBusy(false);
        m_current->clear();
        if(!result.ok) {appendLog(LogLevel::Error,result.error);return;}
        const QString id=result.data.value("listing_id").toString();
        if(id.isEmpty()) {appendLog(LogLevel::Warning,"No Fab listing editor is open in the active Chrome tab.");return;}
        const QString pack=Market::packForListing(id);
        if(pack.isEmpty()) {
            // Unknown listing: offer to link it to the current pack.
            if(packRoot().isEmpty() || !QFileInfo(packRoot()).isDir()) {
                QMessageBox::information(this,"Listing Preset",QStringLiteral("Listing %1 is not linked to a pack yet. Choose its pack as Source, then click Detect again.").arg(id));
                return;
            }
            if(QMessageBox::question(this,"Listing Preset",QStringLiteral("Listing %1 is not linked to a pack yet.\n\nLink it to %2?").arg(id,QFileInfo(packRoot()).fileName()))!=QMessageBox::Yes)return;
            auto state=Market::loadUploadState(packRoot());
            if(!state.value("listing_id").toString().isEmpty() && state.value("listing_id").toString()!=id) {
                QMessageBox::warning(this,"Listing Preset",QStringLiteral("%1 already belongs to listing %2.").arg(QFileInfo(packRoot()).fileName(),state.value("listing_id").toString()));
                return;
            }
            if(state.value("listing_id").toString().isEmpty()) {
                state.insert("pack",QFileInfo(packRoot()).fileName());
                state.insert("listing_id",id);
                state.insert("listing_path",QStringLiteral("/portal/listings/%1/edit").arg(id));
                state=Market::withUploadStep(state,QStringLiteral("create"),QStringLiteral("done"),QStringLiteral("Linked to existing listing %1").arg(id));
                QString error;
                if(!Market::saveUploadState(packRoot(),state,&error)) {appendLog(LogLevel::Error,error);return;}
            }
            Market::rememberListing(id,packRoot());
            appendLog(LogLevel::Info,QStringLiteral("Listing %1 linked to %2.").arg(id,QFileInfo(packRoot()).fileName()));
            updateUpload();
            loadPreset();
            return;
        }
        if(QDir::cleanPath(pack).compare(packRoot(),Qt::CaseInsensitive)==0) {
            appendLog(LogLevel::Info,QStringLiteral("Listing %1 is %2 (already selected).").arg(id,QFileInfo(pack).fileName()));
            loadPreset();
            return;
        }
        appendLog(LogLevel::Info,QStringLiteral("Listing %1 is %2: switching Source.").arg(id,QFileInfo(pack).fileName()));
        emit packSourceRequested(pack);
    });
}

QWidget* MarketplacePage::createUploadBox() {
    auto* box=new QGroupBox("Upload to Fab",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    auto* head=new QHBoxLayout;
    m_uploadListing=valueLabel(box);
    head->addWidget(new QLabel("Listing",box));
    head->addWidget(m_uploadListing,1);
    m_uploadProgress=new QProgressBar(box);
    m_uploadProgress->setRange(0,int(Market::uploadSteps().size()));
    m_uploadProgress->setFormat("%v / %m steps");
    m_uploadProgress->setFixedWidth(220);
    head->addWidget(m_uploadProgress);
    layout->addLayout(head);
    const auto& steps=Market::uploadSteps();
    m_upload=new QTableWidget(int(steps.size()),5,box);
    m_upload->setHorizontalHeaderLabels({"Stage","Step","Status","Details",""});
    m_upload->verticalHeader()->hide();
    m_upload->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_upload->setSelectionMode(QAbstractItemView::NoSelection);
    m_upload->setFocusPolicy(Qt::NoFocus);
    m_upload->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_upload->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Stretch);
    constexpr int rowHeight=34;
    static const char* stages[]={"","1 · Listing","2 · Information","3 · Images","4 · Formats","5 · Review"};
    for(int r=0;r<m_upload->rowCount();++r) {
        const auto& step=steps.at(r);
        m_upload->setRowHeight(r,rowHeight);
        for(int c=0;c<4;++c)m_upload->setItem(r,c,new QTableWidgetItem);
        // The stage name only on its first row.
        if(r==0 || steps.at(r-1).stage!=step.stage)m_upload->item(r,0)->setText(QString::fromUtf8(stages[qBound(0,step.stage,5)]));
        m_upload->item(r,1)->setText(step.title);
        auto* run=new QPushButton("Run",m_upload);
        run->setObjectName(QStringLiteral("upload_%1").arg(step.id));
        run->setAccessibleName(QStringLiteral("Run upload step %1").arg(step.title));
        run->setCursor(Qt::PointingHandCursor);
        const QString id=step.id;
        connect(run,&QPushButton::clicked,this,[this,id]{runUploadStep(id);});
        // Submit for review: the one step that cannot be undone from here.
        if(id==QLatin1String("submit")) {
            run->setText("Submit");
            UI::Design::role(run,"danger");
            run->setAccessibleName("Submit the listing for review on Fab");
        }
        m_upload->setCellWidget(r,4,run);
    }
    m_upload->horizontalHeader()->setSectionResizeMode(4,QHeaderView::Fixed);
    int buttonWidth=0;
    for(int r=0;r<m_upload->rowCount();++r)if(auto* w=m_upload->cellWidget(r,4))buttonWidth=qMax(buttonWidth,w->sizeHint().width());
    m_upload->setColumnWidth(4,buttonWidth+24);
    m_upload->setFixedHeight(m_upload->horizontalHeader()->sizeHint().height()+m_upload->rowCount()*rowHeight+4);
    layout->addWidget(m_upload);
    auto* note=new QLabel("Each step runs on its own and is recorded in <pack>\\Marketplace\\FabUpload.json, so the upload continues where it "
                          "stopped. Only Submit (stage 5) sends the listing to Fab's review: you confirm it here and approve it again in the "
                          "Chrome side panel; the publication choice is the one under Steps (6).",box);
    note->setObjectName("cardText");
    note->setWordWrap(true);
    layout->addWidget(note);
    return box;
}

void MarketplacePage::updateUpload() {
    m_uploadState=m_dispatcher.invokeSync("market.upload_state",{{"pack_root",packRoot()}},Caller::Ui).data.value("state").toObject();
    const QString id=m_uploadState.value("listing_id").toString();
    m_uploadListing->setText(id.isEmpty()?QStringLiteral("no Fab listing for this pack yet — start with Create listing")
                                         :QStringLiteral("%1  ·  created %2").arg(id,m_uploadState.value("created_at").toString().replace('T',' ')));
    setTone(m_uploadListing,id.isEmpty()?kMuted:kGood);
    const auto states=m_uploadState.value("steps").toObject();
    const auto& steps=Market::uploadSteps();
    int done=0;
    for(int r=0;r<m_upload->rowCount() && r<steps.size();++r) {
        const auto& step=steps.at(r);
        const auto s=states.value(step.id).toObject();
        const QString status=s.value("status").toString();
        if(status==QLatin1String("done"))++done;
        auto* statusItem=m_upload->item(r,2);
        statusItem->setText(status==QLatin1String("done")?QStringLiteral("Done"):status==QLatin1String("failed")?QStringLiteral("Failed")
                           :step.available?QStringLiteral("Pending"):QStringLiteral("Not built yet"));
        statusItem->setForeground(QColor(status==QLatin1String("done")?kGood:status==QLatin1String("failed")?kBad:kMuted));
        m_upload->item(r,3)->setText(s.value("message").toString());
        m_upload->item(r,3)->setToolTip(s.value("at").toString());
    }
    m_uploadProgress->setValue(done);
}

void MarketplacePage::runUploadStep(const QString& step) {
    if(isBusy())return;
    if(packRoot().isEmpty() || !QFileInfo(packRoot()).isDir()) {choosePack();return;}
    const QString pack=QFileInfo(packRoot()).fileName();
    const QString existing=m_uploadState.value("listing_id").toString();
    QJsonObject args{{"pack_root",packRoot()}};
    QString tool,title,doneChip,failChip;
    if(step==QLatin1String("create")) {
        QMessageBox box(this);
        box.setWindowTitle("Create Fab Listing");
        box.setIcon(existing.isEmpty()?QMessageBox::Question:QMessageBox::Warning);
        box.setText(existing.isEmpty()?QStringLiteral("Create a new Fab draft for %1?").arg(pack)
                                      :QStringLiteral("%1 already has Fab listing %2. Create another draft?").arg(pack,existing));
        box.setInformativeText(QStringLiteral("Chrome opens Fab Publisher in a new tab and chooses Create Product → Single asset listing → 3D model. "
                                              "The new draft is empty and private; its id is stored in the pack's Marketplace\\FabUpload.json.%1")
                                   .arg(existing.isEmpty()?QString():QStringLiteral("\n\nThe old draft stays on Fab; MeshFlow continues with the new one.")));
        auto* create=box.addButton(existing.isEmpty()?"Create Listing":"Create Another",QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if(box.clickedButton()!=create)return;
        if(!existing.isEmpty())args.insert("force",true);
        tool="market.create_listing";title="Creating the Fab listing";doneChip="Listing created";failChip="Listing not created";
    } else if(step==QLatin1String("info")) {
        if(existing.isEmpty()) {QMessageBox::information(this,"Main Information","Create the listing first (stage 1).");return;}
        const QString data=Market::listingDataPath(packRoot());
        QFile file(data);
        const auto manifest=file.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(file.readAll()).object():QJsonObject();
        if(manifest.isEmpty()) {
            QMessageBox::warning(this,"Main Information",QStringLiteral("The listing data is missing or not valid JSON:\n%1\n\nWrite it first (title, description, tags, "
                                                                     "category, prices).").arg(QDir::toNativeSeparators(data)));
            return;
        }
        const auto product=manifest.value("product").toObject();
        const auto pricing=manifest.value("pricing").toObject();
        QMessageBox box(this);
        box.setWindowTitle("Main Information");
        box.setIcon(QMessageBox::Question);
        box.setText(QStringLiteral("Fill the main information of listing %1?").arg(existing.left(8)));
        box.setInformativeText(QStringLiteral("Title: %1\nCategory: %2 · %3 tags%4\nPrices: Personal %5 · Professional %6\nAI-generated: %7\n\n"
                                              "Overwrites title and description of the listing open in Chrome (it must be %8) and applies its Fab settings. No media, no formats.")
            .arg(product.value("title").toString(),product.value("category").toString()).arg(product.value("tags").toArray().size())
            .arg(manifest.value("fab").toObject().value("replaceTags").toBool()?QStringLiteral(" (replacing the current tags)"):QString())
            .arg(pricing.value("personal").toDouble()).arg(pricing.value("professional").toDouble())
            .arg(product.value("aiGenerated").toBool()?QStringLiteral("yes"):QStringLiteral("no"),existing));
        auto* fill=box.addButton("Fill on Fab",QMessageBox::AcceptRole);
        auto* edit=box.addButton("Edit Listing Data",QMessageBox::ActionRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(fill);
        box.exec();
        if(box.clickedButton()==edit) {QDesktopServices::openUrl(QUrl::fromLocalFile(data));return;}
        if(box.clickedButton()!=fill)return;
        tool="market.fill_info";title="Filling the main information";doneChip="Main information filled";failChip="Main information not filled";
    } else if(step==QLatin1String("thumbnail") || step==QLatin1String("gallery")) {
        if(existing.isEmpty()) {QMessageBox::information(this,"Listing Images","Create the listing first (stage 1).");return;}
        const bool thumbnail=step==QLatin1String("thumbnail");
        const auto plan=Market::mediaPlan(packRoot());
        QStringList names;
        for(const auto& n:plan.value(thumbnail?"thumbnails":"gallery").toArray())names<<n.toString();
        if(names.isEmpty() || (thumbnail && names.size()!=1)) {
            QMessageBox::warning(this,"Listing Images",QStringLiteral("%1\n\n%2").arg(plan.value("folder").toString(),
                thumbnail?QStringLiteral("Keep exactly one 01_Thumbnail image (JPG/PNG) in the folder root."):QStringLiteral("No numbered gallery images (02_… JPG/PNG) in the folder root.")));
            return;
        }
        const bool done=m_uploadState.value("steps").toObject().value(step).toObject().value("status").toString()==QLatin1String("done");
        QMessageBox box(this);
        box.setWindowTitle(thumbnail?"Thumbnail":"Media Gallery");
        box.setIcon(done?QMessageBox::Warning:QMessageBox::Question);
        box.setText(thumbnail?QStringLiteral("Upload %1 as the thumbnail of listing %2?").arg(names.first(),existing.left(8))
                             :done?QStringLiteral("Replace the media gallery of listing %1 with %2 images?").arg(existing.left(8)).arg(names.size())
                                  :QStringLiteral("Add %1 images to the media gallery of listing %2?").arg(names.size()).arg(existing.left(8)));
        const QString preview=thumbnail?QString():QFileInfo(plan.value("model").toString()).fileName();
        box.setInformativeText((preview.isEmpty()?QString():QStringLiteral("Then %1 is added as the 3D preview.\n\n").arg(preview))+QStringLiteral("From %1 (root only, subfolders are skipped):\n%2%3")
            .arg(plan.value("folder").toString(),names.mid(0,30).join(QStringLiteral(", ")),
                 done?(thumbnail?QStringLiteral("\n\nThe thumbnail was uploaded before: Change thumbnail replaces it.")
                                :QStringLiteral("\n\nReplace Gallery deletes every image in the Fab gallery first, then uploads these. "
                                                "Add Again keeps the old ones.")):QString()));
        auto* upload=box.addButton(done && !thumbnail?"Replace Gallery":done?"Replace Thumbnail":"Upload",QMessageBox::AcceptRole);
        QPushButton* addAgain=done && !thumbnail?box.addButton("Add Again",QMessageBox::ActionRole):nullptr;
        auto* cancel=box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(cancel);
        if(!done)box.setDefaultButton(upload);
        box.exec();
        if(box.clickedButton()!=upload && (!addAgain || box.clickedButton()!=addAgain))return;
        args.insert("kind",step);
        if(done && box.clickedButton()==upload)args.insert("replace",true);
        else if(done)args.insert("force",true);
        tool="market.upload_media";
        title=thumbnail?QStringLiteral("Uploading the thumbnail"):QStringLiteral("Uploading %1 gallery images").arg(names.size());
        doneChip=thumbnail?QStringLiteral("Thumbnail uploaded"):QStringLiteral("Gallery uploaded");
        failChip=thumbnail?QStringLiteral("Thumbnail not uploaded"):QStringLiteral("Gallery not uploaded");
    } else if(step==QLatin1String("model")) {
        if(existing.isEmpty()) {QMessageBox::information(this,"3D Preview","Create the listing first (stage 1).");return;}
        const QString file=Market::previewModel(packRoot());
        if(file.isEmpty()) {QMessageBox::warning(this,"3D Preview","Put one .glb into the pack's MediaGallery\\FAB or export !Unreal\\GLB.");return;}
        const bool done=m_uploadState.value("steps").toObject().value(step).toObject().value("status").toString()==QLatin1String("done");
        if(QMessageBox::question(this,"3D Preview",QStringLiteral("Add %1 to the media gallery of listing %2 as its 3D preview?%3")
               .arg(QFileInfo(file).fileName(),existing.left(8),done?QStringLiteral("\n\nIt was uploaded before: this adds another model."):QString()))!=QMessageBox::Yes)return;
        args.insert("kind","model");
        if(done)args.insert("force",true);
        tool="market.upload_media";title="Uploading the 3D preview";doneChip="3D preview uploaded";failChip="3D preview not uploaded";
    } else if(step==QLatin1String("submit")) {
        if(existing.isEmpty()) {QMessageBox::information(this,"Submit for Review","Create and fill the listing first.");return;}
        QStringList open;
        const auto states=m_uploadState.value("steps").toObject();
        for(const auto& s:Market::uploadSteps())
            if(s.id!=QLatin1String("submit") && states.value(s.id).toObject().value("status").toString()!=QLatin1String("done"))open<<s.title;
        const bool manual=m_publication->currentData().toString()==QLatin1String("manual");
        QMessageBox box(this);
        box.setWindowTitle("Submit for Review");
        box.setIcon(QMessageBox::Warning);
        box.setText(QStringLiteral("Submit listing %1 (%2) to Fab for review?").arg(existing.left(8),pack));
        box.setInformativeText(QStringLiteral("%1After Fab's review: %2.\n\nFab reviews the listing (usually 1–2 business days). The submission cannot be withdrawn "
                                              "from MeshFlow. The FAB Publisher side panel asks you once more before anything is pressed.")
            .arg(open.isEmpty()?QStringLiteral("All upload steps are done.\n\n"):QStringLiteral("Not done yet: %1.\n\n").arg(open.join(", ")),
                 manual?QStringLiteral("manual publication — you publish it yourself")
                       :QStringLiteral("automatic publication — Fab publishes it as soon as it passes")));
        auto* submit=box.addButton("Submit for Review",QMessageBox::AcceptRole);
        auto* cancel=box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(cancel);
        box.exec();
        if(box.clickedButton()!=submit)return;
        args.insert("listing_id",existing);
        args.insert("publication",manual?QStringLiteral("manual"):QStringLiteral("automatic"));
        tool="market.submit_for_review";title=QStringLiteral("Submit for review: approve it in the Chrome side panel");
        doneChip="Submitted for review";failChip="Not submitted";
    } else if(step==QLatin1String("format_gltf")) {
        if(existing.isEmpty()) {QMessageBox::information(this,"Converted Files","Create the listing first (stage 1).");return;}
        if(QMessageBox::question(this,"Converted Files",
               QStringLiteral("Convert GLTF, GLB, USDZ on listing %1 from its GLB?\n\nFab: Converted files → Select source file: GLB → Confirm selection → "
                              "Convert files. Nothing is uploaded; Fab converts the GLB already on the listing.").arg(existing.left(8)))!=QMessageBox::Yes)return;
        args.insert("step",step);
        tool="market.add_format";title="Converting GLTF, GLB, USDZ from GLB";doneChip="Files converted";failChip="Files not converted";
    } else if(step.startsWith(QLatin1String("format_"))) {
        if(existing.isEmpty()) {QMessageBox::information(this,"Add Format","Create the listing first (stage 1).");return;}
        QString format;
        for(const auto& s:Market::uploadSteps())if(s.id==step)format=s.format;
        const QStringList archives=Market::uploadArchives(packRoot(),step);
        if(archives.isEmpty()) {
            QMessageBox::warning(this,"Add Format",QStringLiteral("No %1 archive in the pack's Output. Build it in Package Builder first.").arg(format));
            return;
        }
        QString zip=archives.first();
        if(archives.size()>1) {
            zip=QFileDialog::getOpenFileName(this,QStringLiteral("Choose the %1 archive").arg(format),archives.first(),"ZIP archive (*.zip)");
            if(zip.isEmpty())return;
        }
        const QFileInfo file(zip);
        const bool done=m_uploadState.value("steps").toObject().value(step).toObject().value("status").toString()==QLatin1String("done");
        QMessageBox box(this);
        box.setWindowTitle(QStringLiteral("Add %1").arg(format));
        box.setIcon(QMessageBox::Question);
        box.setText(QStringLiteral("Add the %1 format to listing %2?").arg(format,existing.left(8)));
        box.setInformativeText(QStringLiteral("File: %1 (%2)\n\nFab: Add new format → %3 → Upload your files → Confirm. Then its technical details are filled "
                                              "from the pack's MeshInfo / ProjectInfo. The upload can take a while; keep the Fab tab and the side panel open.%4")
            .arg(file.fileName(),Package::formatBytes(file.size()),format,
                 done?QStringLiteral("\n\nThis step was done before: if the format is already on Fab, only its fields are filled again."):QString()));
        auto* add=box.addButton("Add Format",QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(add);
        box.exec();
        if(box.clickedButton()!=add)return;
        args.insert("step",step);
        args.insert("file",QDir::toNativeSeparators(file.absoluteFilePath()));
        tool="market.add_format";title=QStringLiteral("Adding %1").arg(format);
        doneChip=QStringLiteral("%1 added").arg(format);failChip=QStringLiteral("%1 not added").arg(format);
    } else return;   // later stages are added one by one
    m_current->setText(title+QStringLiteral("…"));
    setChip(m_chip,title+QStringLiteral("…"),ChipState::Busy);
    appendLog(LogLevel::Info,title+QStringLiteral("…"));
    m_call=m_dispatcher.invokeAsync(tool,args,Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&MarketplacePage::appendLog);
    connect(m_call,&ToolCall::finished,this,[this,title,doneChip,failChip](const ToolResult& result){
        m_call=nullptr;
        if(result.cancelled) {appendLog(LogLevel::Warning,title+": cancelled. Changes already made on Fab stay.");setChip(m_chip,"Cancelled",ChipState::Warning);}
        else if(!result.ok) {appendLog(LogLevel::Error,result.error);setChip(m_chip,failChip,ChipState::Error);}
        else setChip(m_chip,doneChip,ChipState::Ready);
        m_current->setText(result.ok?doneChip:QStringLiteral("Stopped"));
        updateUpload();
        setBusy(false);
        // Refresh the bridge box: the open page has changed.
        if(result.ok)runSteps({"check"});
    });
}

QWidget* MarketplacePage::createProgressBox() {
    auto* box=new QGroupBox("Progress",this);
    auto* layout=new QVBoxLayout(box);
    layout->setSpacing(6);
    auto* row=new QHBoxLayout;
    m_progress=new QProgressBar(box);
    m_progress->setRange(0,1);
    m_progress->setValue(0);
    m_progress->setTextVisible(false);
    row->addWidget(m_progress,1);
    m_cancel=actionButton("Cancel","stop",box,"danger");
    connect(m_cancel,&QPushButton::clicked,this,[this]{
        m_queue.clear();
        if(m_call) {m_call->cancel();m_cancel->setEnabled(false);appendLog(LogLevel::Warning,"Cancelling… Changes already made on the Fab page stay.");}
    });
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

QString MarketplacePage::packRoot() const {
    const QString text=m_pack->text().trimmed();
    return text.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(text));
}
void MarketplacePage::followPackageBuilder(const QString& root) {
    if(root.trimmed().isEmpty() || isBusy())return;
    if(QDir::cleanPath(root).compare(packRoot(),Qt::CaseInsensitive)==0)return;
    setPack(root);
}
void MarketplacePage::setPack(const QString& root) {
    m_pack->setText(QDir::toNativeSeparators(QDir::cleanPath(root.trimmed())));
    QSettings().setValue("marketplace/pack_root",packRoot());
    refresh();
}
void MarketplacePage::choosePack() {
    emit packFolderRequested();
}
void MarketplacePage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(!isBusy())refresh();
}

void MarketplacePage::refresh() {
    if(isBusy())return;
    m_inventory=m_dispatcher.invokeSync("market.inspect_output",{{"pack_root",packRoot()}},Caller::Ui).data;
    const bool hasPack=!packRoot().isEmpty() && QFileInfo(packRoot()).isDir();
    const auto archives=m_inventory.value("archives").toArray();
    if(!hasPack) {m_output->setText("choose a pack");setTone(m_output,kMuted);}
    else if(!m_inventory.value("output_exists").toBool()) {m_output->setText(QStringLiteral("%1  —  missing: build the pack in Package Builder").arg(m_inventory.value("output").toString()));setTone(m_output,kBad);}
    else {
        m_output->setText(QStringLiteral("%1  —  %2 ZIP%3 · %4").arg(m_inventory.value("output").toString()).arg(archives.size()).arg(archives.size()==1?"":"s")
                              .arg(Package::formatBytes(qint64(m_inventory.value("archive_bytes").toDouble()))));
        setTone(m_output,m_inventory.value("missing_archives").toArray().isEmpty()?nullptr:kWarn);
    }
    m_output->setToolTip(m_inventory.value("output").toString());
    const auto missing=m_inventory.value("missing_reports").toArray();
    const int total=int(Market::formatSlots().size());
    if(hasPack) {
        QStringList names;
        for(const auto& m:missing)names<<m.toString();
        m_reports->setText(missing.isEmpty()?QStringLiteral("%1 / %1 formats have their MeshInfo / ProjectInfo JSON").arg(total)
                                            :QStringLiteral("%1 / %2 — missing %3").arg(total-missing.size()).arg(total).arg(names.join(", ")));
        setTone(m_reports,missing.isEmpty()?kGood:kWarn);
    } else {m_reports->clear();}
    const auto gallery=m_inventory.value("media_gallery").toObject();
    const int images=gallery.value("images").toInt();
    m_gallery->setText(hasPack?(images>0?QStringLiteral("%1  —  %2 images (uploaded in create mode)").arg(gallery.value("folder").toString()).arg(images)
                                        :QStringLiteral("MediaGallery\\FAB has no images yet (Media Gallery stage)")):QString());
    setTone(m_gallery,images>0?nullptr:kMuted);
    updateFormats();
    updateUpload();
    if(m_presetPack!=packRoot())loadPreset();
    setBusy(false);
}

void MarketplacePage::updateFormats() {
    const auto formats=m_inventory.value("formats").toArray();
    QStringList withData;
    for(const auto& f:m_status.value("status").toObject().value("product").toObject().value("formatsWithData").toArray())withData<<f.toString();
    const bool connected=m_status.value("panel_connected").toBool();
    for(int r=0;r<m_formats->rowCount() && r<formats.size();++r) {
        const auto f=formats.at(r).toObject();
        const QString name=f.value("format").toString();
        const auto set=[&](int column,const QString& text,const char* color,const QString& tip=QString()){
            auto* item=m_formats->item(r,column);
            item->setText(text);
            item->setForeground(QColor(color?color:"#c4cbd3"));
            item->setToolTip(tip.isEmpty()?text:tip);
        };
        const QString report=f.value("report").toString();
        set(1,report.isEmpty()?QStringLiteral("missing %1").arg(f.value("expected_report").toString()):report,report.isEmpty()?kBad:kGood);
        QStringList zips;
        for(const auto& z:f.value("archives").toArray())zips<<z.toString();
        const int expected=f.value("expected_archives").toInt();
        if(zips.isEmpty()) {
            // A renamed copy (e.g. ..._UE_Project_5_8.zip) is not the standard name but can still be uploaded.
            QStringList renamed;
            for(const auto& path:Market::formatArchives(packRoot(),name))renamed<<QFileInfo(path).fileName();
            set(2,renamed.isEmpty()?QStringLiteral("missing"):renamed.join(", "),renamed.isEmpty()?kBad:kWarn,
                renamed.isEmpty()?QString():QStringLiteral("Not the standard Package Builder name; Replace on Fab can still upload it."));
        } else set(2,zips.join(", "),zips.size()>=expected?kGood:kWarn);
        if(!connected)set(3,"—",kMuted,"Check the connection first");
        else set(3,withData.contains(name)?QStringLiteral("has data"):QStringLiteral("no data"),withData.contains(name)?kGood:kWarn);
        if(auto* replace=m_formats->cellWidget(r,5)) {
            const auto file=m_fileResults.value(name).toObject();
            const auto archives=Market::formatArchives(packRoot(),name);
            QString tip=archives.size()==1?QStringLiteral("Uploads %1 in place of the %2 file on Fab.").arg(QFileInfo(archives.first()).fileName(),name)
                       :archives.isEmpty()?QStringLiteral("No ZIP for %1 in Output: choose one when you click.").arg(name)
                                          :QStringLiteral("%1 ZIPs match %2 in Output: choose one when you click.").arg(archives.size()).arg(name);
            if(!file.isEmpty())tip+=QStringLiteral("\n\nLast run: %1").arg(file.value("text").toString());
            replace->setToolTip(tip);
            replace->setStyleSheet(file.isEmpty()?QString():QStringLiteral("color:%1").arg(QLatin1String(file.value("ok").toBool()?kGood:kBad)));
        }
        const auto file=m_fileResults.value(name).toObject();
        const auto fill=m_fillResults.value(name).toObject();
        if(!file.isEmpty())set(4,file.value("ok").toBool()?QStringLiteral("file replaced"):QStringLiteral("file not replaced"),
                               file.value("ok").toBool()?kGood:kBad,file.value("text").toString());
        else if(fill.isEmpty())set(4,"—",kMuted,"Not filled in this session");
        else {
            const auto issues=fill.value("issues").toArray();
            QStringList lines;
            for(const auto& i:issues)lines<<i.toString();
            set(4,issues.isEmpty()?QStringLiteral("%1 values updated").arg(fill.value("updated").toInt())
                                  :QStringLiteral("%1 updated · %2 issue%3").arg(fill.value("updated").toInt()).arg(issues.size()).arg(issues.size()==1?"":"s"),
                issues.isEmpty()?kGood:kWarn,lines.join('\n'));
        }
    }
}

void MarketplacePage::checkConnection() {runSteps({"check"});}

void MarketplacePage::showStatus(const QJsonObject& info,const QString& error) {
    m_status=info;
    const bool reachable=info.value("reachable").toBool();
    const bool connected=info.value("panel_connected").toBool();
    const auto status=info.value("status").toObject();
    if(info.isEmpty() && error.isEmpty()) {
        m_bridgeState->setText("Not checked yet — click Check Connection");
        setTone(m_bridgeState,kMuted);
    } else if(!reachable) {
        m_bridgeState->setText(error.isEmpty()?QStringLiteral("Bridge not running"):error);
        setTone(m_bridgeState,kBad);
    } else if(!connected) {
        m_bridgeState->setText("Bridge running, side panel not connected: open the side panel → Agent Control and tick Allow Agent Control "
                               "(or Connect automatically)");
        setTone(m_bridgeState,kWarn);
    } else {
        m_bridgeState->setText(QStringLiteral("Connected · FAB Publisher Assistant %1").arg(status.value("panelVersion").toString()));
        setTone(m_bridgeState,kGood);
    }
    m_bridgePort->setText(reachable?QStringLiteral("http://127.0.0.1:%1").arg(info.value("port").toInt()):QStringLiteral("—"));
    const auto page=info.value("page").toObject();
    const QString id=info.value("listing_id").toString();
    if(!connected) {m_page->setText("—");setTone(m_page,kMuted);}
    else if(id.isEmpty()) {
        m_page->setText(page.value("path").toString().isEmpty()?QStringLiteral("no Fab page checked"):QStringLiteral("not a listing editor: %1").arg(page.value("path").toString()));
        setTone(m_page,kBad);
    } else {
        m_page->setText(QStringLiteral("%1  ·  listing %2").arg(page.value("title").toString(),id.left(8)));
        m_page->setToolTip(QStringLiteral("https://www.fab.com%1").arg(page.value("path").toString()));
        setTone(m_page,nullptr);
    }
    const auto product=status.value("product").toObject();
    if(!connected) {m_product->setText("—");setTone(m_product,kMuted);}
    else if(!product.value("loaded").toBool()) {m_product->setText("No product loaded in the panel");setTone(m_product,kWarn);}
    else {
        QStringList formats;
        for(const auto& f:product.value("formatsWithData").toArray())formats<<f.toString();
        m_product->setText(QStringLiteral("%1%2\nFormats with info: %3").arg(product.value("title").toString(),
            product.value("valid").toBool()?QString():QStringLiteral("  (invalid)"),formats.isEmpty()?QStringLiteral("none"):formats.join(", ")));
        setTone(m_product,product.value("valid").toBool()?nullptr:kWarn);
    }
    if(!connected || id.isEmpty()) {m_titleCheck->setText("—");setTone(m_titleCheck,kMuted);}
    else if(info.value("title_match").toBool()) {m_titleCheck->setText("Page and panel product have the same title");setTone(m_titleCheck,kGood);}
    else {m_titleCheck->setText("Page title differs from the panel product: step 4 would overwrite it");setTone(m_titleCheck,kWarn);}
    if(connected && !id.isEmpty())setChip(m_chip,"Connected",ChipState::Ready);
    else if(connected)setChip(m_chip,"No listing open",ChipState::Warning);
    else if(reachable)setChip(m_chip,"Panel not connected",ChipState::Warning);
    else if(!info.isEmpty() || !error.isEmpty())setChip(m_chip,"Bridge offline",ChipState::Error);
    updateFormats();
}

bool MarketplacePage::confirmPageChange(const QStringList& steps) {
    QStringList changes;
    if(steps.contains("formats"))changes<<"• Included formats: technical details of the attached formats";
    if(steps.contains("listing"))changes<<QStringLiteral("• Listing fields: title and description are overwritten, settings applied%1")
                                          .arg(m_replaceTags->isChecked()?QStringLiteral(", current tags removed"):QString());
    if(changes.isEmpty())return true;
    const auto page=m_status.value("page").toObject();
    const QString title=page.value("title").toString();
    const QString text=QStringLiteral("This changes the Fab listing open in Chrome%1:\n\n%2\n\nNothing is submitted for review; the changes stay in the draft. Continue?")
        .arg(title.isEmpty()?QString():QStringLiteral(" \"%1\"").arg(title),changes.join('\n'));
    return QMessageBox::question(this,"Marketplace Publishing",text)==QMessageBox::Yes;
}

void MarketplacePage::runSteps(const QStringList& steps) {
    if(isBusy() || steps.isEmpty())return;
    if(steps.contains("import") && (packRoot().isEmpty() || !QFileInfo(packRoot()).isDir())) {choosePack();return;}
    // A step that changes Fab always re-reads the page first, so the confirmation names the listing open now.
    QStringList queue=steps;
    if((steps.contains("formats") || steps.contains("listing")) && !steps.contains("check"))queue.prepend("check");
    m_queue=queue;
    if(steps.contains("formats"))m_fillResults={};
    setProperty("confirmed",false);
    runNext();
}

void MarketplacePage::runNext() {
    if(m_queue.isEmpty()) {setBusy(false);return;}
    const QString step=m_queue.takeFirst();
    // The confirmation comes once, right before the first step that changes the Fab page.
    if((step=="formats" || step=="listing")) {
        QStringList pending{step};
        pending<<m_queue;
        if(!property("confirmed").toBool()) {
            if(!m_status.value("listing_editor").toBool()) {
                appendLog(LogLevel::Error,"No Fab listing editor is open in Chrome; the remaining steps were not run.");
                m_queue.clear();setBusy(false);return;
            }
            if(!confirmPageChange(pending)) {appendLog(LogLevel::Warning,"Stopped: the Fab listing was not changed.");m_queue.clear();setBusy(false);return;}
            setProperty("confirmed",true);
        }
    }
    const auto info=stepInfo(step);
    QJsonObject args;
    if(step=="import")args={{"pack_root",packRoot()},{"mode",m_reportMode->currentData().toString()}};
    if(step=="listing")args={{"replace_tags",m_replaceTags->isChecked()}};
    m_current->setText(info.title+QStringLiteral("…"));
    setChip(m_chip,info.title+QStringLiteral("…"),ChipState::Busy);
    appendLog(LogLevel::Info,info.title+QStringLiteral("…"));
    m_call=m_dispatcher.invokeAsync(info.tool,args,Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&MarketplacePage::appendLog);
    connect(m_call,&ToolCall::finished,this,[this,step,info](const ToolResult& result){
        m_call=nullptr;
        if(step=="check")showStatus(result.data,result.ok?QString():result.error);
        if(step=="import" && result.ok) {
            auto status=m_status.value("status").toObject();
            status.insert("product",result.data.value("product").toObject());
            m_status.insert("status",status);
        }
        if(step=="formats") {
            const auto formats=result.data.value("formats").toObject();
            for(auto it=formats.begin();it!=formats.end();++it)m_fillResults.insert(it.key(),it.value());
        }
        updateFormats();
        if(result.cancelled) {
            appendLog(LogLevel::Warning,info.title+": cancelled. Changes already made on the Fab page stay.");
            setChip(m_chip,"Cancelled",ChipState::Warning);
            m_queue.clear();
        } else if(!result.ok) {
            appendLog(LogLevel::Error,result.error);
            setChip(m_chip,"Failed",ChipState::Error);
            if(!m_queue.isEmpty())appendLog(LogLevel::Warning,QStringLiteral("Not run: %1").arg(m_queue.join(", ")));
            m_queue.clear();
        } else {
            appendLog(LogLevel::Info,info.title+": done.");
            if(step=="check" && !m_status.value("panel_connected").toBool() && !m_queue.isEmpty()) {
                appendLog(LogLevel::Error,"The side panel is not connected; the remaining steps were not run.");
                m_queue.clear();
            }
            if(m_queue.isEmpty() && step!="check")setChip(m_chip,"Done",ChipState::Ready);
        }
        if(m_queue.isEmpty()) {setProperty("confirmed",false);setBusy(false);m_current->setText(result.ok?QStringLiteral("Finished"):QStringLiteral("Stopped"));}
        else runNext();
    });
}

void MarketplacePage::replaceFormatFile(const QString& format) {
    if(isBusy())return;
    QStringList candidates=Market::formatArchives(packRoot(),format);
    QString file;
    if(candidates.size()==1) {
        const QFileInfo info(candidates.first());
        QMessageBox box(this);
        box.setWindowTitle("Replace on Fab");
        box.setIcon(QMessageBox::Question);
        box.setText(QStringLiteral("Upload %1 (%2, %3) in place of the %4 file of the Fab listing open in Chrome?\n\n"
                                   "Fab keeps the old file until the new one is uploaded. Nothing is submitted for review.")
                        .arg(info.fileName(),Package::formatBytes(info.size()),info.lastModified().toString("yyyy-MM-dd HH:mm"),format));
        auto* yes=box.addButton("Upload",QMessageBox::AcceptRole);
        auto* other=box.addButton("Choose Another File…",QMessageBox::ActionRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if(box.clickedButton()==yes)file=info.absoluteFilePath();
        else if(box.clickedButton()!=other)return;
    }
    if(file.isEmpty()) {
        const QString start=candidates.isEmpty()?Market::outputFolder(packRoot()):QFileInfo(candidates.first()).absolutePath();
        file=QFileDialog::getOpenFileName(this,QStringLiteral("ZIP that replaces the %1 file on Fab").arg(format),start,"ZIP archives (*.zip)");
        if(file.isEmpty())return;
        if(QMessageBox::question(this,"Replace on Fab",QStringLiteral("Upload %1 (%2) in place of the %3 file of the Fab listing open in Chrome?")
                                     .arg(QFileInfo(file).fileName(),Package::formatBytes(QFileInfo(file).size()),format))!=QMessageBox::Yes)return;
    }
    // A listing with several Unreal project versions makes the tool fail with the version names;
    // agents pass version_title then.
    const QJsonObject args{{"format",format},{"file",file}};
    m_fileResults.remove(format);
    const QString title=QStringLiteral("Replace %1 file").arg(format);
    m_current->setText(title+QStringLiteral("…"));
    setChip(m_chip,title+QStringLiteral("…"),ChipState::Busy);
    appendLog(LogLevel::Info,QStringLiteral("%1: %2").arg(title,QDir::toNativeSeparators(file)));
    // The UI confirmed above; the dispatcher's confirmation gate is for agent callers.
    m_call=m_dispatcher.invokeAsync("market.replace_format_file",args,Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&MarketplacePage::appendLog);
    connect(m_call,&ToolCall::finished,this,[this,format,title](const ToolResult& result){
        m_call=nullptr;
        if(result.cancelled) {
            appendLog(LogLevel::Warning,title+": cancelled. Check the file in Fab: an upload that had started may still finish there.");
            setChip(m_chip,"Cancelled",ChipState::Warning);
            m_fileResults.insert(format,QJsonObject{{"ok",false},{"text","cancelled"}});
        } else if(!result.ok) {
            appendLog(LogLevel::Error,result.error);
            setChip(m_chip,"Failed",ChipState::Error);
            m_fileResults.insert(format,QJsonObject{{"ok",false},{"text",result.error}});
        } else {
            appendLog(LogLevel::Info,title+": done.");
            setChip(m_chip,"Done",ChipState::Ready);
            m_fileResults.insert(format,QJsonObject{{"ok",true},{"text",result.data.value("message").toString()}});
        }
        m_current->setText(result.ok?QStringLiteral("Finished"):QStringLiteral("Stopped"));
        updateFormats();
        setBusy(false);
    });
}

void MarketplacePage::submitForReview() {
    if(isBusy())return;
    const bool manual=m_publication->currentData().toString()==QLatin1String("manual");
    const auto page=m_status.value("page").toObject();
    const QString title=page.value("title").toString();
    const QString id=m_status.value("listing_id").toString();
    QMessageBox box(this);
    box.setWindowTitle("Submit for Review");
    box.setIcon(QMessageBox::Warning);
    box.setText(QStringLiteral("Submit the Fab listing open in Chrome%1 for review?").arg(
        id.isEmpty()?QString():QStringLiteral(" (%1%2)").arg(title.isEmpty()?QString():title+QStringLiteral(" · "),id.left(8))));
    box.setInformativeText(QStringLiteral("After Fab's review: %1.\n\nFab reviews the listing (usually 1–2 business days). The submission cannot be "
                                          "withdrawn from MeshFlow. The FAB Publisher side panel asks you once more before anything is pressed.")
                               .arg(manual?QStringLiteral("manual publication — you publish it yourself")
                                          :QStringLiteral("automatic publication — Fab publishes it as soon as it passes")));
    auto* submit=box.addButton("Submit for Review",QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if(box.clickedButton()!=submit)return;
    QJsonObject args{{"publication",manual?QStringLiteral("manual"):QStringLiteral("automatic")}};
    if(!id.isEmpty())args.insert("listing_id",id);   // refuse if another listing is open by now
    const QString step=QStringLiteral("Submit for review");
    m_current->setText(QStringLiteral("Approve in the Chrome side panel…"));
    setChip(m_chip,"Waiting for approval…",ChipState::Busy);
    appendLog(LogLevel::Info,QStringLiteral("%1 (%2 publication): approve it in the FAB Publisher side panel within 5 minutes.").arg(step,manual?"manual":"automatic"));
    m_call=m_dispatcher.invokeAsync("market.submit_for_review",args,Caller::Ui);
    setBusy(true);
    connect(m_call,&ToolCall::logMessage,this,&MarketplacePage::appendLog);
    connect(m_call,&ToolCall::finished,this,[this,step](const ToolResult& result){
        m_call=nullptr;
        if(result.cancelled) {appendLog(LogLevel::Warning,step+": cancelled. Check the listing status in Fab.");setChip(m_chip,"Cancelled",ChipState::Warning);}
        else if(!result.ok) {appendLog(LogLevel::Error,result.error);setChip(m_chip,"Not submitted",ChipState::Error);}
        else {
            appendLog(LogLevel::Info,result.data.value("message").toString(step+": done."));
            setChip(m_chip,"Submitted for review",ChipState::Ready);
        }
        m_current->setText(result.ok?QStringLiteral("Submitted for review"):QStringLiteral("Stopped"));
        setBusy(false);
    });
}

void MarketplacePage::startBridge() {
    const auto config=Market::BridgeConfig::load();
    if(!QFileInfo(QDir(config.extensionDir).filePath("bridge/server.ts")).isFile()) {
        QMessageBox::warning(this,"Marketplace",QStringLiteral("bridge\\server.ts not found in %1. Set the extension folder in Settings → Marketplace.")
                                                    .arg(QDir::toNativeSeparators(config.extensionDir)));
        return;
    }
    if(m_status.value("reachable").toBool()) {
        QMessageBox::information(this,"Marketplace",QStringLiteral("A bridge already answers on port %1.").arg(m_status.value("port").toInt()));
        return;
    }
    QProcess process;
    process.setProgram("cmd.exe");
    process.setNativeArguments(QStringLiteral("/c start \"FAB Publisher Bridge\" cmd /k npm run bridge"));
    process.setWorkingDirectory(QDir::toNativeSeparators(config.extensionDir));
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("FPA_BRIDGE_PORT",QString::number(config.port));
    process.setProcessEnvironment(env);
    if(!process.startDetached()) {appendLog(LogLevel::Error,"Could not start cmd.exe for the bridge.");return;}
    appendLog(LogLevel::Info,QStringLiteral("Bridge starting on port %1 in its own window (npm run bridge). Then connect the side panel to that port.").arg(config.port));
}

void MarketplacePage::showInstructions() {
    const auto config=Market::BridgeConfig::load();
    const int port=m_status.value("reachable").toBool()?m_status.value("port").toInt():config.port;
    QMessageBox box(this);
    box.setWindowTitle("Connect FAB Publisher Assistant");
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral(
        "<b>1. Start the Agent Bridge.</b> Click <i>Start Bridge</i> (runs <code>npm run bridge</code> in %1 on port %2) "
        "or start it yourself. Keep its window open.<br><br>"
        "<b>2. Open the listing in Chrome.</b> fab.com → Publish → your listing → Edit. Sign in to Fab first.<br><br>"
        "<b>3. Open the FAB Publisher Assistant side panel</b> (toolbar icon) and go to <b>Agent Control</b>.<br><br>"
        "<b>4. Connect the panel:</b> Bridge port <b>%2</b>; Access token: click <i>Copy Token</i> here and paste it; "
        "tick <b>Allow Agent Control</b>. The badge reads <i>Agent bridge connected</i>.<br><br>"
        "<b>5.</b> Keep the side panel open while MeshFlow works, then click <i>Check Connection</i>.<br><br>"
        "Tick <b>Connect automatically when the panel opens</b> as well: the panel then reconnects by itself after every reload of "
        "the panel or the extension. Without it, Allow Agent Control is off after a reload and has to be ticked again. "
        "MeshFlow finds a bridge on ports 47821–47830 by itself. Steps 1–5 never submit the listing; step 6 "
        "(Submit for Review) asks you here and then in the side panel.").arg(QDir::toNativeSeparators(config.extensionDir).toHtmlEscaped()).arg(port));
    box.exec();
}

void MarketplacePage::setBusy(bool busy) {
    const bool hasOutput=m_inventory.value("output_exists").toBool();
    m_pack->setEnabled(!busy);
    m_browse->setEnabled(!busy);
    m_stepCheck->setEnabled(!busy);
    m_stepImport->setEnabled(!busy && hasOutput);
    m_stepImport->setToolTip(hasOutput?QString():QStringLiteral("The pack has no Output folder."));
    m_stepFormats->setEnabled(!busy);
    m_stepListing->setEnabled(!busy);
    m_stepValidate->setEnabled(!busy);
    m_stepSubmit->setEnabled(!busy);
    m_publication->setEnabled(!busy);
    m_runAll->setEnabled(!busy && hasOutput);
    m_mode->setEnabled(!busy);
    m_reportMode->setEnabled(!busy);
    m_cancel->setEnabled(busy);
    m_startBridge->setEnabled(!busy);
    for(int r=0;r<m_formats->rowCount();++r)if(auto* w=m_formats->cellWidget(r,5))w->setEnabled(!busy);
    const auto& steps=Market::uploadSteps();
    for(int r=0;r<m_upload->rowCount() && r<steps.size();++r)
        if(auto* w=m_upload->cellWidget(r,4)) {
            w->setEnabled(!busy && steps.at(r).available);
            w->setToolTip(steps.at(r).available?QString():QStringLiteral("Comes in a later stage of the upload"));
        }
    m_progress->setRange(0,busy?0:1);   // indeterminate while a step runs
    m_progress->setValue(0);
}

void MarketplacePage::appendLog(LogLevel level,const QString& message) {
    const char* color=level==LogLevel::Error?"#f0687a":level==LogLevel::Warning?"#f5b84b":"#aeb6c0";
    m_log->appendHtml(QStringLiteral("<span style='color:#5c646e'>%1</span>&nbsp;&nbsp;<span style='color:%2'>%3</span>")
        .arg(QTime::currentTime().toString("HH:mm:ss"),QLatin1String(color),message.toHtmlEscaped()));
}
}
