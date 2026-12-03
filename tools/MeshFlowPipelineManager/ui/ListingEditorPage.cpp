#include "ListingEditorPage.h"
#include "modules/Projects/ProductCatalog.h"
#include <QListWidget>
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "app/UiDesign.h"
#include "core/ToolDispatcher.h"
#include "modules/Marketplace/FabPublisher.h"
#include "modules/Marketplace/ListingEditor.h"
#include "modules/Marketplace/ListingPresets.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QLocale>
#include <QRegularExpression>
#include <cmath>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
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
QStringList splitTags(const QString& text) {
    QStringList tags;
    for(const auto& part:text.split(QRegularExpression(QStringLiteral("[,;\\n]")),Qt::SkipEmptyParts))
        if(const QString tag=part.trimmed();!tag.isEmpty())tags<<tag;
    return tags;
}
QString rangeText(const QJsonObject& r,const QString& unit=QString()) {
    if(r.isEmpty())return QStringLiteral("—");
    const auto n=[](double v){return QLocale(QLocale::English).toString(v,'f',v==std::floor(v)?0:1);};
    return r.value("min").toDouble()==r.value("max").toDouble()?n(r.value("min").toDouble())+unit
                                                               :QStringLiteral("%1–%2%3").arg(n(r.value("min").toDouble()),n(r.value("max").toDouble()),unit);
}
QString json(const QJsonObject& value) {return QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Indented));}
}

ListingEditorPage::ListingEditorPage(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("archive","Listing Editor",
        "Prepares a pack's Fab listing before upload: facts from the pack's reports, template, editing, validation, versions and "
        "<pack>/Marketplace/FabListing.json. AI agents do the same through the listing.* tools.",&m_chip));
    setChip(m_chip,"No pack",ChipState::Idle);
    auto* body=new QWidget(this);
    auto* bodyLayout=new QVBoxLayout(body);
    bodyLayout->setContentsMargins(14,10,14,12);
    bodyLayout->setSpacing(10);
    auto* top=new QHBoxLayout;
    top->setSpacing(10);
    top->addWidget(createPresetsBox(),3);
    top->addWidget(createFactsBox(),2);
    bodyLayout->addLayout(top);
    bodyLayout->addWidget(createEditorBox());
    bodyLayout->addWidget(createAgentBox());
    bodyLayout->addStretch(1);
    layout->addWidget(body,1);

    // Agents edit listings through listing.*: follow their results live.
    connect(&m_dispatcher,&ToolDispatcher::callStarted,this,[this](ToolCall* call){
        if(!call->toolId().startsWith(QLatin1String("listing.")))return;
        const QString tool=call->toolId();
        const bool agent=call->caller()==Caller::Agent;
        connect(call,&ToolCall::finished,this,[this,tool,agent](const ToolResult& result){
            if(tool==QLatin1String("listing.save") || tool==QLatin1String("listing.create"))refreshPresets();
            const QString pack=QDir::cleanPath(QDir::fromNativeSeparators(result.data.value("pack_root").toString()));
            if(!agent || pack.isEmpty())return;
            if(tool==QLatin1String("listing.save") || tool==QLatin1String("listing.create")) {
                if(m_pack.isEmpty() || pack.compare(m_pack,Qt::CaseInsensitive)==0) {
                    if(m_dirty)setStatus(QStringLiteral("An agent saved this listing while you had unsaved edits; Load shows its version."),true);
                    else {setPack(pack);setStatus(QStringLiteral("Agent: %1 %2").arg(tool,result.ok?QStringLiteral("done"):result.error));}
                }
            }
        });
    });
    refreshPresets();
    const QString last=QSettings().value("listing_editor/pack_root").toString();
    if(!last.isEmpty())setPack(last);
}

QWidget* ListingEditorPage::createPresetsBox() {
    auto* box=new QGroupBox("Presets",this);
    auto* layout=new QVBoxLayout(box);
    m_presets=new QTableWidget(0,4,box);
    m_presets->setHorizontalHeaderLabels({"Pack","Title","Saved","Versions"});
    m_presets->verticalHeader()->hide();
    m_presets->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_presets->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_presets->setSelectionMode(QAbstractItemView::SingleSelection);
    m_presets->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    m_presets->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    m_presets->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    m_presets->horizontalHeader()->setSectionResizeMode(3,QHeaderView::ResizeToContents);
    m_presets->setMinimumHeight(150);
    connect(m_presets,&QTableWidget::cellDoubleClicked,this,[this](int row,int){
        if(auto* item=m_presets->item(row,0))setPack(item->data(Qt::UserRole).toString());
    });
    layout->addWidget(m_presets,1);
    auto* buttons=new QHBoxLayout;
    auto* open=actionButton("Open","folder",box);
    connect(open,&QPushButton::clicked,this,[this]{
        const int row=m_presets->currentRow();
        if(row>=0 && m_presets->item(row,0))setPack(m_presets->item(row,0)->data(Qt::UserRole).toString());
    });
    auto* refresh=actionButton("Refresh","reload",box);
    connect(refresh,&QPushButton::clicked,this,&ListingEditorPage::refreshPresets);
    auto* folder=actionButton("Presets Folder","folder",box);
    connect(folder,&QPushButton::clicked,this,[]{QDir().mkpath(Market::presetsRoot());QDesktopServices::openUrl(QUrl::fromLocalFile(Market::presetsRoot()));});
    buttons->addWidget(open);
    buttons->addWidget(refresh);
    buttons->addWidget(folder);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    auto* draft=new QHBoxLayout;
    draft->addWidget(new QLabel("New draft for the current pack from",box));
    m_draftSource=new QComboBox(box);
    m_draftSource->setMinimumWidth(180);
    draft->addWidget(m_draftSource,1);
    auto* create=actionButton("Create Draft","plus",box);
    connect(create,&QPushButton::clicked,this,&ListingEditorPage::createDraft);
    draft->addWidget(create);
    layout->addLayout(draft);
    return box;
}

QWidget* ListingEditorPage::createFactsBox() {
    auto* box=new QGroupBox("Pack Facts (from Output reports)",this);
    auto* layout=new QVBoxLayout(box);
    m_packLabel=makeMutedLabel(QStringLiteral("No pack selected"),box);
    m_packLabel->setWordWrap(true);
    layout->addWidget(m_packLabel);
    m_facts=new QPlainTextEdit(box);
    m_facts->setReadOnly(true);
    m_facts->setMinimumHeight(150);
    layout->addWidget(m_facts,1);
    auto* buttons=new QHBoxLayout;
    auto* refresh=actionButton("Reload Facts","reload",box);
    connect(refresh,&QPushButton::clicked,this,&ListingEditorPage::updateFacts);
    auto* copy=actionButton("Copy JSON","copy",box);
    connect(copy,&QPushButton::clicked,this,[this]{if(!m_pack.isEmpty())QApplication::clipboard()->setText(json(Market::packFacts(m_pack)));});
    buttons->addWidget(refresh);
    buttons->addWidget(copy);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    return box;
}

QWidget* ListingEditorPage::createEditorBox() {
    auto* box=new QGroupBox("Listing",this);
    auto* layout=new QVBoxLayout(box);
    auto* versions=new QHBoxLayout;
    versions->addWidget(new QLabel("Version",box));
    m_versions=new QComboBox(box);
    m_versions->setMinimumWidth(260);
    versions->addWidget(m_versions);
    auto* load=actionButton("Load","reload",box);
    connect(load,&QPushButton::clicked,this,&ListingEditorPage::loadVersion);
    versions->addWidget(load);
    versions->addStretch(1);
    auto* marketplace=actionButton("Open in Marketplace","link",box);
    connect(marketplace,&QPushButton::clicked,this,[this]{if(!m_pack.isEmpty())emit marketplaceRequested(m_pack);});
    versions->addWidget(marketplace);
    layout->addLayout(versions);

    auto* form=new QFormLayout;
    auto* titleRow=new QHBoxLayout;
    m_title=new QLineEdit(box);
    m_titleCount=makeMutedLabel(QStringLiteral("0 / 80"),box);
    titleRow->addWidget(m_title,1);
    titleRow->addWidget(m_titleCount);
    form->addRow("Title",titleRow);

    m_descriptionTabs=new QTabWidget(box);
    m_description=new QPlainTextEdit(box);
    m_description->setMinimumHeight(320);
    m_preview=new QTextBrowser(box);
    m_preview->setOpenExternalLinks(false);
    auto* jsonPage=new QWidget(box);
    auto* jsonLayout=new QVBoxLayout(jsonPage);
    jsonLayout->setContentsMargins(0,4,0,0);
    m_json=new QPlainTextEdit(jsonPage);
    m_json->setMinimumHeight(320);
    jsonLayout->addWidget(m_json,1);
    auto* apply=actionButton("Apply JSON","check",jsonPage);
    connect(apply,&QPushButton::clicked,this,[this]{
        QJsonParseError error;
        const auto doc=QJsonDocument::fromJson(m_json->toPlainText().toUtf8(),&error);
        if(!doc.isObject()){setStatus(QStringLiteral("JSON: %1 at %2").arg(error.errorString()).arg(error.offset),true);return;}
        showManifest(doc.object());
        m_dirty=true;
        setStatus(QStringLiteral("JSON applied to the fields (not saved yet)."));
    });
    jsonLayout->addWidget(apply,0,Qt::AlignLeft);
    m_descriptionTabs->addTab(m_description,"Description (Markdown)");
    m_descriptionTabs->addTab(m_preview,"Preview");
    m_descriptionTabs->addTab(jsonPage,"Manifest JSON");
    connect(m_descriptionTabs,&QTabWidget::currentChanged,this,[this](int index){
        if(index==1)m_preview->setMarkdown(m_description->toPlainText());
        if(index==2)m_json->setPlainText(json(manifestFromFields()));
    });
    form->addRow("Description",m_descriptionTabs);
    auto* related=new QHBoxLayout;
    m_related=new QListWidget(box);
    m_related->setFixedHeight(96);
    m_related->setToolTip("Products of the catalog (Statistics → Products). Checked ones are linked in the description");
    related->addWidget(m_related,1);
    auto* insert=actionButton("Insert links","link",box);
    insert->setToolTip("Sets the \"More from MeshFlow\" section of the description to the checked products");
    connect(insert,&QPushButton::clicked,this,&ListingEditorPage::insertRelated);
    related->addWidget(insert,0,Qt::AlignTop);
    form->addRow("Catalog links",related);
    connect(&m_dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& tool,const ToolResult& result){
        if(result.ok && tool.startsWith(QLatin1String("products.")))updateRelated();
    });
    m_category=new QLineEdit(box);
    m_category->setPlaceholderText("Environments / Desert");
    form->addRow("Category",m_category);
    auto* tagsRow=new QHBoxLayout;
    m_tags=new QLineEdit(box);
    m_tags->setPlaceholderText("Single words, separated by commas");
    m_tagCount=makeMutedLabel(QStringLiteral("0 tags"),box);
    tagsRow->addWidget(m_tags,1);
    tagsRow->addWidget(m_tagCount);
    form->addRow("Tags",tagsRow);
    auto* prices=new QHBoxLayout;
    m_personal=new QDoubleSpinBox(box);
    m_professional=new QDoubleSpinBox(box);
    for(auto* spin:{m_personal,m_professional}){spin->setRange(0,9999);spin->setDecimals(2);spin->setPrefix("$ ");}
    prices->addWidget(new QLabel("Personal",box));
    prices->addWidget(m_personal);
    prices->addWidget(new QLabel("Professional",box));
    prices->addWidget(m_professional);
    prices->addStretch(1);
    form->addRow("Prices",prices);
    auto* flags=new QHBoxLayout;
    m_ai=new QCheckBox("AI-generated content (disclosure)",box);
    m_replaceTags=new QCheckBox("Replace the listing's tags when filling",box);
    flags->addWidget(m_ai);
    flags->addWidget(m_replaceTags);
    flags->addStretch(1);
    form->addRow(QString(),flags);
    layout->addLayout(form);

    m_validation=new QLabel(box);
    m_validation->setWordWrap(true);
    m_validation->setTextFormat(Qt::RichText);
    layout->addWidget(m_validation);
    auto* buttons=new QHBoxLayout;
    auto* validate=actionButton("Validate","check",box);
    connect(validate,&QPushButton::clicked,this,&ListingEditorPage::updateValidation);
    auto* draft=actionButton("Save Draft","save",box);
    draft->setToolTip("Saves without the Fab checks (a version labelled draft and the pack copy)");
    connect(draft,&QPushButton::clicked,this,[this]{saveListing(false);});
    auto* save=actionButton("Save Version","save",box,"primary");
    save->setToolTip("Validates, then saves a version and <pack>/Marketplace/FabListing.json");
    connect(save,&QPushButton::clicked,this,[this]{saveListing(true);});
    buttons->addWidget(validate);
    buttons->addStretch(1);
    buttons->addWidget(draft);
    buttons->addWidget(save);
    layout->addLayout(buttons);
    m_status=makeMutedLabel(QString(),box);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    const auto edited=[this]{
        m_titleCount->setText(QStringLiteral("%1 / %2").arg(m_title->text().size()).arg(Market::kTitleMaxLength));
        m_tagCount->setText(QStringLiteral("%1 tags").arg(splitTags(m_tags->text()).size()));
        if(m_loading)return;
        m_dirty=true;
        setChip(m_chip,QStringLiteral("Edited"),ChipState::Warning);
    };
    connect(m_title,&QLineEdit::textChanged,this,edited);
    connect(m_description,&QPlainTextEdit::textChanged,this,edited);
    connect(m_category,&QLineEdit::textChanged,this,edited);
    connect(m_tags,&QLineEdit::textChanged,this,edited);
    connect(m_personal,&QDoubleSpinBox::valueChanged,this,edited);
    connect(m_professional,&QDoubleSpinBox::valueChanged,this,edited);
    connect(m_ai,&QCheckBox::toggled,this,edited);
    connect(m_replaceTags,&QCheckBox::toggled,this,edited);
    return box;
}

QWidget* ListingEditorPage::createAgentBox() {
    auto* box=new QGroupBox("AI Agent (smoke mode)",this);
    auto* layout=new QVBoxLayout(box);
    QStringList rules;
    for(const auto& r:Market::listingRules())rules<<QStringLiteral("• ")+r.toString();
    auto* text=new QLabel(QStringLiteral(
        "<b>Workflow</b>: listing.facts → listing.get (or listing.create from the template / another pack) → write title, description and tags "
        "from the facts → listing.validate → listing.save. Then Marketplace Publishing: market.create_listing, market.fill_info, media, formats. "
        "Agents call MeshFlowPipelineManager.exe --agent-request; this page reloads when they save.<br><br><b>Rules</b><br>%1").arg(rules.join(QStringLiteral("<br>")).toHtmlEscaped().replace(QStringLiteral("&lt;br&gt;"),QStringLiteral("<br>"))),box);
    text->setWordWrap(true);
    text->setTextFormat(Qt::RichText);
    layout->addWidget(text);
    QStringList tools;
    for(const auto& tool:m_dispatcher.registry().tools())
        if(tool.module==QLatin1String("listing_editor"))tools<<QStringLiteral("%1 — %2").arg(tool.id,tool.title);
    auto* list=makeMutedLabel(QStringLiteral("Tools: ")+tools.join(QStringLiteral("  ·  ")),box);
    list->setWordWrap(true);
    layout->addWidget(list);
    m_agentExample=new QPlainTextEdit(box);
    m_agentExample->setReadOnly(true);
    m_agentExample->setFixedHeight(150);
    layout->addWidget(m_agentExample);
    auto* copy=actionButton("Copy Request Example","copy",box);
    connect(copy,&QPushButton::clicked,this,[this]{QApplication::clipboard()->setText(m_agentExample->toPlainText());});
    layout->addWidget(copy,0,Qt::AlignLeft);
    updateAgentExample();
    return box;
}

void ListingEditorPage::refreshPresets() {
    const auto rows=Market::listPresets();
    m_presets->setRowCount(0);
    const QString current=m_draftSource?m_draftSource->currentData().toString():QString();
    m_draftSource->clear();
    m_draftSource->addItem(QStringLiteral("Template"),QString());
    for(const auto& value:rows) {
        const auto row=value.toObject();
        const int r=m_presets->rowCount();
        m_presets->insertRow(r);
        auto* pack=new QTableWidgetItem(row.value("pack").toString());
        const QString root=QDir::cleanPath(QDir::fromNativeSeparators(row.value("pack_root").toString()));
        pack->setData(Qt::UserRole,root);
        pack->setToolTip(QDir::toNativeSeparators(root));
        m_presets->setItem(r,0,pack);
        m_presets->setItem(r,1,new QTableWidgetItem(row.value("title").toString()));
        m_presets->setItem(r,2,new QTableWidgetItem(QDateTime::fromString(row.value("saved_at").toString(),Qt::ISODate).toString("yyyy-MM-dd HH:mm")));
        m_presets->setItem(r,3,new QTableWidgetItem(QString::number(row.value("versions").toInt())));
        if(!root.isEmpty())m_draftSource->addItem(QStringLiteral("Preset of %1").arg(row.value("pack").toString()),root);
        if(root.compare(m_pack,Qt::CaseInsensitive)==0)m_presets->selectRow(r);
    }
    const int index=m_draftSource->findData(current);
    if(index>=0)m_draftSource->setCurrentIndex(index);
}

void ListingEditorPage::followPackageBuilder(const QString& packRoot) {
    if(packRoot.isEmpty() || m_dirty)return;
    if(QDir::cleanPath(packRoot).compare(m_pack,Qt::CaseInsensitive)!=0)setPack(packRoot);
}

void ListingEditorPage::setPack(const QString& packRoot) {
    const QString root=QDir::cleanPath(QDir::fromNativeSeparators(packRoot));
    if(root.isEmpty() || !QFileInfo(root).isDir())return;
    m_pack=root;
    QSettings().setValue("listing_editor/pack_root",root);
    m_packLabel->setText(QDir::toNativeSeparators(root));
    loadPack();
    updateFacts();
    updateAgentExample();
    refreshPresets();
}

void ListingEditorPage::loadPack() {
    QString source;QDateTime at;
    const auto manifest=Market::loadLatestPreset(m_pack,&source,&at);
    m_versions->clear();
    m_versions->addItem(QStringLiteral("Latest"),QString());
    for(const auto& v:Market::presetHistory(m_pack))
        m_versions->addItem(QStringLiteral("%1 · %2").arg(v.at.toString("yyyy-MM-dd HH:mm:ss"),v.kind),v.file);
    showManifest(manifest);
    m_dirty=false;
    if(manifest.isEmpty()) {
        setChip(m_chip,QStringLiteral("No listing yet"),ChipState::Warning);
        setStatus(QStringLiteral("%1 has no listing preset and no Marketplace/FabListing.json. Create a draft from the template or another pack's preset.")
                      .arg(QFileInfo(m_pack).fileName()),true);
    } else {
        setChip(m_chip,QFileInfo(m_pack).fileName(),ChipState::Ready);
        setStatus(QStringLiteral("Loaded %1 (%2, %3).").arg(QFileInfo(m_pack).fileName(),source==QLatin1String("pack")?QStringLiteral("imported from the pack"):QStringLiteral("preset"),
                                                            at.toString("yyyy-MM-dd HH:mm")));
    }
    updateValidation();
}

void ListingEditorPage::loadVersion() {
    if(m_pack.isEmpty())return;
    const QString file=m_versions->currentData().toString();
    if(m_dirty && QMessageBox::question(this,"Listing Editor","Discard the unsaved edits?")!=QMessageBox::Yes)return;
    if(file.isEmpty()){loadPack();return;}
    showManifest(Market::loadPresetFile(file));
    m_dirty=true;   // a loaded old version becomes current only when saved
    setChip(m_chip,QStringLiteral("Version loaded"),ChipState::Warning);
    setStatus(QStringLiteral("Version %1 loaded into the editor; Save Version makes it the current listing.").arg(m_versions->currentText()));
    updateValidation();
}

// The catalog without this pack; the ones already linked in the text, else the same theme, are checked.
void ListingEditorPage::updateRelated() {
    if(!m_related)return;
    const auto catalog=Projects::ProductCatalog().products();
    const QString theme=Projects::productOfPack(catalog,m_pack).value("theme").toString();
    const QString text=m_description->toPlainText();
    const bool linked=text.contains(QLatin1String(Projects::RelatedHeading));
    m_related->clear();
    for(const auto& value:Projects::relatedProducts(catalog,m_pack,theme)) {
        const auto product=value.toObject();
        const QString subject=product.value("theme").toString();
        auto* item=new QListWidgetItem(subject.isEmpty()?product.value("title").toString()
                                       :QStringLiteral("%1  ·  %2").arg(product.value("title").toString(),subject),m_related);
        item->setData(Qt::UserRole,product.value("id").toString());
        item->setToolTip(product.value("url").toString());
        const bool checked=linked?text.contains(product.value("url").toString())
                                 :!theme.isEmpty() && subject.compare(theme,Qt::CaseInsensitive)==0;
        item->setCheckState(checked?Qt::Checked:Qt::Unchecked);
    }
    if(!m_related->count()) {
        auto* empty=new QListWidgetItem("No products yet: add them in Statistics → Products",m_related);
        empty->setFlags(Qt::NoItemFlags);
    }
}

void ListingEditorPage::insertRelated() {
    const auto catalog=Projects::ProductCatalog().products();
    QStringList ids;
    for(int i=0;i<m_related->count();++i)
        if(m_related->item(i)->checkState()==Qt::Checked)ids<<m_related->item(i)->data(Qt::UserRole).toString();
    QJsonArray chosen;
    for(const auto& value:Projects::relatedProducts(catalog,m_pack))
        if(ids.contains(value.toObject().value("id").toString()))chosen.append(value);
    const QString theme=Projects::productOfPack(catalog,m_pack).value("theme").toString();
    m_description->setPlainText(Projects::withRelatedBlock(m_description->toPlainText(),Projects::relatedBlock(chosen,theme)));
    setStatus(chosen.isEmpty()?QStringLiteral("The catalog links were removed from the description (not saved yet).")
                              :QStringLiteral("%1 product link(s) set in the description (not saved yet).").arg(chosen.size()));
}

void ListingEditorPage::showManifest(const QJsonObject& manifest) {
    m_loading=true;
    m_manifest=manifest;
    const auto product=manifest.value("product").toObject();
    const auto pricing=manifest.value("pricing").toObject();
    m_title->setText(product.value("title").toString());
    m_description->setPlainText(product.value("description").toString());
    m_category->setText(product.value("category").toString());
    QStringList tags;
    for(const auto& t:product.value("tags").toArray())tags<<t.toString();
    m_tags->setText(tags.join(", "));
    m_personal->setValue(pricing.value("personal").toDouble());
    m_professional->setValue(pricing.value("professional").toDouble());
    m_ai->setChecked(product.value("aiGenerated").toBool());
    m_replaceTags->setChecked(manifest.value("fab").toObject().value("replaceTags").toBool(true));
    if(m_descriptionTabs->currentIndex()==1)m_preview->setMarkdown(m_description->toPlainText());
    if(m_descriptionTabs->currentIndex()==2)m_json->setPlainText(json(manifest));
    m_loading=false;
    updateRelated();
    m_titleCount->setText(QStringLiteral("%1 / %2").arg(m_title->text().size()).arg(Market::kTitleMaxLength));
    m_tagCount->setText(QStringLiteral("%1 tags").arg(tags.size()));
}

QJsonObject ListingEditorPage::manifestFromFields() const {
    QJsonObject manifest=m_manifest;
    auto product=manifest.value("product").toObject();
    product.insert("title",m_title->text().trimmed());
    product.insert("description",m_description->toPlainText());
    product.insert("category",m_category->text().trimmed());
    product.insert("tags",QJsonArray::fromStringList(splitTags(m_tags->text())));
    product.insert("aiGenerated",m_ai->isChecked());
    manifest.insert("product",product);
    auto fab=manifest.value("fab").toObject();
    fab.insert("replaceTags",m_replaceTags->isChecked());
    manifest.insert("fab",fab);
    auto pricing=manifest.value("pricing").toObject();
    pricing.insert("personal",m_personal->value());
    pricing.insert("professional",m_professional->value());
    manifest.insert("pricing",pricing);
    manifest=Market::normalizedListing(manifest);
    return m_pack.isEmpty()?manifest:Market::withPackFiles(manifest,m_pack);
}

void ListingEditorPage::updateValidation() {
    if(m_pack.isEmpty()){m_validation->clear();return;}
    QStringList warnings;
    const auto errors=Market::validateListing(manifestFromFields(),&warnings);
    QStringList lines;
    for(const auto& e:errors)lines<<QStringLiteral("<span style='color:#ff7b72'>✖ %1</span>").arg(e.toHtmlEscaped());
    for(const auto& w:warnings)lines<<QStringLiteral("<span style='color:#e3b341'>⚠ %1</span>").arg(w.toHtmlEscaped());
    if(lines.isEmpty())lines<<QStringLiteral("<span style='color:#56d364'>✔ Ready for Fab: title, description, category, tags and prices pass the checks.</span>");
    m_validation->setText(lines.join(QStringLiteral("<br>")));
}

void ListingEditorPage::updateFacts() {
    if(m_pack.isEmpty()){m_facts->clear();return;}
    const auto f=Market::packFacts(m_pack);
    QStringList lines;
    const auto reps=f.value("representations").toObject();
    const auto mat=f.value("materials").toObject();
    lines<<QStringLiteral("Assets: %1   Unreal static meshes: %2").arg(f.value("assets").toInt()).arg(f.value("unreal_static_meshes").toInt());
    lines<<QStringLiteral("LODs: %1%2   Nanite: %3").arg(f.value("lod_wording").toString(QStringLiteral("—")),
                                                     f.contains("lod_preset")?QStringLiteral(" (preset %1)").arg(f.value("lod_preset").toString()):QString(),
                                                     f.value("nanite").toBool()?QStringLiteral("yes"):QStringLiteral("no"));
    if(f.contains("lod_triangles_per_asset")) {
        QStringList budgets;
        for(const auto& v:f.value("lod_triangles_per_asset").toArray())budgets<<QLocale(QLocale::English).toString(v.toInt());
        lines<<QStringLiteral("LOD triangles per asset: %1").arg(budgets.join(QStringLiteral(" / ")));
    }
    if(f.contains("lod_mismatch"))lines<<QStringLiteral("⚠ %1").arg(f.value("lod_mismatch").toString());
    if(f.contains("lod_note"))lines<<QStringLiteral("⚠ %1").arg(f.value("lod_note").toString());
    for(auto it=reps.begin();it!=reps.end();++it)
        lines<<QStringLiteral("%1: %2 meshes, %3 triangles").arg(it.key()).arg(it.value().toObject().value("meshes").toInt())
                   .arg(rangeText(it.value().toObject().value("triangles").toObject()));
    lines<<QStringLiteral("Size (largest side): %1").arg(rangeText(f.value("size_largest_side_m").toObject(),QStringLiteral(" m")));
    lines<<QStringLiteral("Materials: %1 master, %2 instances   Textures: %3 at %4 px").arg(mat.value("master_materials").toInt())
               .arg(mat.value("material_instances").toInt()).arg(mat.value("textures").toInt()).arg(mat.value("texture_resolution").toInt());
    lines<<QStringLiteral("Collision: %1").arg(f.value("collision_type").toString(QStringLiteral("—")));
    lines<<QStringLiteral("Unreal maps: %1   UEFN maps: %2%3").arg(f.value("unreal_maps").toObject().value("count").toInt())
               .arg(f.value("uefn_maps").toObject().value("count").toInt())
               .arg(f.value("uefn_maps").toObject().value("world_partition").toBool()?QStringLiteral(" (World Partition)"):QString());
    QStringList formats;
    const auto fm=f.value("formats").toObject();
    for(auto it=fm.begin();it!=fm.end();++it)formats<<it.key();
    lines<<QStringLiteral("Formats in Output: %1").arg(formats.isEmpty()?QStringLiteral("none"):formats.join(", "));
    const auto mediaFacts=f.value("media").toObject();
    lines<<QStringLiteral("Media: %1 thumbnail, %2 gallery images (%3)").arg(mediaFacts.value("thumbnails").toInt()).arg(mediaFacts.value("gallery").toInt())
               .arg(mediaFacts.value("source").toString()==QLatin1String("motion")?QStringLiteral("MeshFlow Motion"):QStringLiteral("Photoshop"));
    if(f.contains("missing_reports")) {
        QStringList missing;
        for(const auto& m:f.value("missing_reports").toArray())missing<<m.toString();
        lines<<QStringLiteral("Missing in Output: %1").arg(missing.join(", "));
    }
    m_facts->setPlainText(lines.join('\n'));
}

void ListingEditorPage::updateAgentExample() {
    if(!m_agentExample)return;
    const QString pack=m_pack.isEmpty()?QStringLiteral("D:/Art/03_Small_Rocks"):m_pack;
    m_agentExample->setPlainText(json(QJsonObject{
        {"tool","listing.save"},
        {"arguments",QJsonObject{{"pack_root",pack},{"kind","agent"},{"manifest",QJsonObject{{"product",QJsonObject{{"title","…"},{"description","…"},{"category","Environments / Desert"},{"tags",QJsonArray{"Desert","Rock"}},{"aiGenerated",true}}},{"pricing",QJsonObject{{"personal",18.99},{"professional",36.99}}}}}}},
        {"granted_roots",QJsonArray{pack}},
        {"result_path","C:/Temp/listing-save.json"}}));
}

void ListingEditorPage::createDraft() {
    if(m_pack.isEmpty()){setStatus(QStringLiteral("Choose a pack first (Package Builder source or a preset)."),true);return;}
    const bool exists=!Market::loadLatestPreset(m_pack).isEmpty();
    if(exists && QMessageBox::question(this,"Listing Editor",QStringLiteral("%1 already has a listing. Replace it with a new draft? The current one stays in the versions.")
                                                                  .arg(QFileInfo(m_pack).fileName()))!=QMessageBox::Yes)return;
    QJsonObject args{{"pack_root",m_pack},{"force",exists}};
    const QString from=m_draftSource->currentData().toString();
    if(!from.isEmpty())args.insert("from_pack",from);
    auto* call=m_dispatcher.invokeAsync("listing.create",args,Caller::Ui);
    setStatus(QStringLiteral("Creating a draft…"));
    connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
        if(!result.ok){setStatus(result.error,true);return;}
        loadPack();
        setStatus(QStringLiteral("Draft created from %1. Rewrite title, description and tags with the facts on the right, then Save Version.").arg(result.data.value("basis").toString()));
    });
}

void ListingEditorPage::saveListing(bool validated) {
    if(m_pack.isEmpty())return;
    const auto manifest=manifestFromFields();
    if(!validated) {
        QString error;
        if(!Market::savePreset(m_pack,manifest,QStringLiteral("draft"),&error)){setStatus(error,true);return;}
        m_manifest=manifest;m_dirty=false;
        setChip(m_chip,QFileInfo(m_pack).fileName(),ChipState::Ready);
        setStatus(QStringLiteral("Draft saved: preset version and %1.").arg(QDir::toNativeSeparators(Market::listingDataPath(m_pack))));
        loadPack();
        return;
    }
    auto* call=m_dispatcher.invokeAsync("listing.save",{{"pack_root",m_pack},{"manifest",manifest},{"kind","saved"}},Caller::Ui);
    connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
        if(!result.ok){setStatus(result.error,true);updateValidation();return;}
        m_dirty=false;
        loadPack();
        setStatus(QStringLiteral("Saved: preset version and %1. Marketplace Publishing fills it on Fab.").arg(result.data.value("pack_copy").toString()));
    });
}

void ListingEditorPage::setStatus(const QString& text,bool error) {
    m_status->setText(text);
    m_status->setStyleSheet(error?QStringLiteral("color:#e3b341;"):QString());
}
}
