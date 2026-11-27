#include "ProductsPanel.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "modules/Projects/ProductCatalog.h"
#include "modules/Projects/ProjectStore.h"
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QPushButton* makeButton(const QString& text,const QString& icon,QWidget* parent) {
    auto* button=new QPushButton(text,parent);
    if(!icon.isEmpty())button->setIcon(Theme::icon(icon,16));
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    return button;
}
}

ProductsPanel::ProductsPanel(ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(18,12,18,16);
    layout->setSpacing(10);
    layout->addWidget(makeMutedLabel("Store links of your products. Listings can link to them (Listing Editor → Catalog links).",this));
    auto* top=new QHBoxLayout;
    m_filter=new QLineEdit(this);
    m_filter->setPlaceholderText("Filter by title, theme or link");
    m_filter->setClearButtonEnabled(true);
    top->addWidget(m_filter,1);
    auto* add=makeButton("Add product…","",this);
    top->addWidget(add);
    layout->addLayout(top);
    m_table=new QTableWidget(0,5,this);
    m_table->setHorizontalHeaderLabels({"Product","Type","Theme","Pack","Link"});
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    for(const int c:{1,2,3})m_table->horizontalHeader()->setSectionResizeMode(c,QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(4,QHeaderView::Stretch);
    layout->addWidget(m_table,1);
    auto* actions=new QHBoxLayout;
    m_copy=makeButton("Copy link","document",this);
    m_open=makeButton("Open in browser","link",this);
    m_all=makeButton("Copy all","archive",this);
    m_all->setToolTip("Every shown product as \"title – link\" lines");
    m_edit=makeButton("Edit…","gear",this);
    m_remove=makeButton("Remove","close",this);
    for(auto* b:{m_copy,m_open,m_all})actions->addWidget(b);
    m_status=makeMutedLabel({},this);
    actions->addWidget(m_status,1);
    actions->addWidget(m_edit);
    actions->addWidget(m_remove);
    layout->addLayout(actions);

    connect(add,&QPushButton::clicked,this,[this]{edit({});});
    connect(m_edit,&QPushButton::clicked,this,[this]{if(const auto p=selected();!p.isEmpty())edit(p);});
    connect(m_remove,&QPushButton::clicked,this,&ProductsPanel::remove);
    connect(m_copy,&QPushButton::clicked,this,&ProductsPanel::copyLink);
    connect(m_all,&QPushButton::clicked,this,&ProductsPanel::copyAll);
    connect(m_open,&QPushButton::clicked,this,&ProductsPanel::open);
    connect(m_table,&QTableWidget::cellDoubleClicked,this,[this](int,int){open();});
    connect(m_table,&QTableWidget::itemSelectionChanged,this,&ProductsPanel::updateButtons);
    connect(m_filter,&QLineEdit::textChanged,this,&ProductsPanel::filter);
    connect(&m_dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& tool,const ToolResult& result){
        if(result.ok && tool.startsWith(QLatin1String("products.")))reload();
    });
    reload();
}

void ProductsPanel::showEvent(QShowEvent* event) {QWidget::showEvent(event);reload();}
void ProductsPanel::reload() {showProducts(Projects::ProductCatalog().products());}

void ProductsPanel::showProducts(const QJsonArray& products) {
    const QString keep=selected().value("id").toString();
    m_products=products;
    m_table->setRowCount(int(products.size()));
    for(int row=0;row<products.size();++row) {
        const auto p=products.at(row).toObject();
        const QString root=p.value("pack_root").toString();
        const QStringList cells{p.value("title").toString(),p.value("kind").toString()==QLatin1String("pack")?"Pack":"Other",
                                p.value("theme").toString(),root.isEmpty()?QStringLiteral("—"):QFileInfo(root).fileName(),p.value("url").toString()};
        for(int c=0;c<cells.size();++c) {
            auto* item=new QTableWidgetItem(cells.at(c));
            item->setToolTip(c==3 && !root.isEmpty()?QDir::toNativeSeparators(root):cells.at(c));
            if(c==4)item->setForeground(Theme::accent);
            m_table->setItem(row,c,item);
        }
        if(p.value("id").toString()==keep)m_table->selectRow(row);
    }
    filter();
}

void ProductsPanel::filter() {
    const QString text=m_filter->text().trimmed();
    for(int row=0;row<m_table->rowCount();++row) {
        bool shown=text.isEmpty();
        for(const int c:{0,2,3,4})shown=shown || m_table->item(row,c)->text().contains(text,Qt::CaseInsensitive);
        m_table->setRowHidden(row,!shown);
    }
    updateButtons();
}

QJsonObject ProductsPanel::selected() const {
    if(!m_table || !m_table->selectionModel())return {};
    const auto rows=m_table->selectionModel()->selectedRows();
    if(rows.isEmpty() || rows.first().row()>=m_products.size() || m_table->isRowHidden(rows.first().row()))return {};
    return m_products.at(rows.first().row()).toObject();
}
void ProductsPanel::updateButtons() {
    const bool picked=!selected().isEmpty();
    for(auto* b:{m_copy,m_open,m_edit,m_remove})b->setEnabled(picked);
    m_all->setEnabled(m_table->rowCount()>0);
}

void ProductsPanel::copyLink() {
    const auto p=selected();
    if(p.isEmpty())return;
    QGuiApplication::clipboard()->setText(p.value("url").toString());
    m_status->setText(QStringLiteral("Link copied: %1").arg(p.value("title").toString()));
}
void ProductsPanel::copyAll() {
    QStringList lines;
    for(int row=0;row<m_table->rowCount() && row<m_products.size();++row)
        if(!m_table->isRowHidden(row)) {
            const auto p=m_products.at(row).toObject();
            lines<<QStringLiteral("%1 – %2").arg(p.value("title").toString(),p.value("url").toString());
        }
    if(lines.isEmpty())return;
    QGuiApplication::clipboard()->setText(lines.join('\n'));
    m_status->setText(QStringLiteral("%1 link(s) copied").arg(lines.size()));
}
void ProductsPanel::open() {
    const auto p=selected();
    if(p.isEmpty())return;
    if(!QDesktopServices::openUrl(QUrl(p.value("url").toString())))m_status->setText("The browser could not be opened.");
}

void ProductsPanel::edit(const QJsonObject& product) {
    QDialog dialog(this);
    dialog.setWindowTitle(product.isEmpty()?"Add product":"Edit product");
    dialog.setMinimumWidth(620);
    auto* form=new QFormLayout(&dialog);
    auto* pack=new QComboBox(&dialog);
    pack->addItem("— not a pack —",QString());
    for(const auto& value:Projects::ProjectStore().packs()) {
        const auto record=value.toObject();
        pack->addItem(record.value("pack").toString(),record.value("root").toString());
    }
    const QString root=product.value("pack_root").toString();
    if(!root.isEmpty()) {
        if(pack->findData(root)<0)pack->addItem(QFileInfo(root).fileName(),root);
        pack->setCurrentIndex(pack->findData(root));
    }
    auto* title=new QLineEdit(product.value("title").toString(),&dialog);
    auto* url=new QLineEdit(product.value("url").toString(),&dialog);
    url->setPlaceholderText("https://www.fab.com/listings/…");
    auto* theme=new QLineEdit(product.value("theme").toString(),&dialog);
    theme->setPlaceholderText("Series, e.g. Desert Rocks");
    QStringList themes;
    for(const auto& value:std::as_const(m_products))themes<<value.toObject().value("theme").toString();
    themes.removeAll(QString());
    themes.removeDuplicates();
    auto* completer=new QCompleter(themes,&dialog);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    theme->setCompleter(completer);
    auto* note=new QLineEdit(product.value("note").toString(),&dialog);
    form->addRow("Pack",pack);
    form->addRow("Title",title);
    form->addRow("Link",url);
    form->addRow("Theme",theme);
    form->addRow("Note",note);
    // Choosing a pack fills an empty title from its listing.
    connect(pack,&QComboBox::currentIndexChanged,&dialog,[pack,title]{
        const QString chosen=pack->currentData().toString();
        if(chosen.isEmpty() || !title->text().trimmed().isEmpty())return;
        for(const auto& value:Projects::ProjectStore().packs()) {
            const auto record=value.toObject();
            if(record.value("root").toString()==chosen)title->setText(record.value("title").toString());
        }
    });
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel,&dialog);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        QJsonObject args{{"title",title->text()},{"url",url->text()},{"theme",theme->text()},{"note",note->text()},
                         {"pack_root",pack->currentData().toString()},{"kind",pack->currentData().toString().isEmpty()?"other":"pack"}};
        if(!product.isEmpty())args.insert("id",product.value("id"));
        const auto result=m_dispatcher.invokeSync("products.save",args,Caller::Ui);
        if(!result.ok) {QMessageBox::warning(&dialog,"Products",result.error);return;}
        dialog.accept();
    });
    if(dialog.exec()==QDialog::Accepted) {
        reload();
        m_status->setText("Product saved.");
    }
}

void ProductsPanel::remove() {
    const auto p=selected();
    if(p.isEmpty())return;
    if(QMessageBox::question(this,"Products",QStringLiteral("Remove %1 from the catalog? The store page is not touched.")
                                                  .arg(p.value("title").toString()))!=QMessageBox::Yes)return;
    const auto result=m_dispatcher.invokeSync("products.remove",{{"id",p.value("id")}},Caller::Ui);
    reload();
    m_status->setText(result.ok?QStringLiteral("Removed."):result.error);
}
}
