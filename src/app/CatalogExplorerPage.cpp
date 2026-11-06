#include "CatalogExplorerPage.h"
#include "DialogChrome.h"
#include "TextEntryDialog.h"
#include "CatalogDragMime.h"
#include "ConfirmDialog.h"
#include <QHeaderView>
#include <QMimeData>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QJsonDocument>
#include <QJsonArray>
#include <QUuid>
#include <QSplitter>
#include <QGridLayout>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QUrl>
#include <QSignalBlocker>

namespace UI {
namespace {
constexpr auto mimeType="application/x-promptmodifier-catalog-items";
class ExplorerTree final : public QTreeWidget {
public:
    ExplorerTree(QString scope,QWidget* parent):QTreeWidget(parent),m_scope(std::move(scope)) {
        setDragEnabled(true);setAcceptDrops(true);setDropIndicatorShown(false);setDragDropMode(QAbstractItemView::DragDrop);setDefaultDropAction(Qt::MoveAction);
    }
    std::function<void(QStringList,QString)> moveItems;
    std::function<QJsonObject(const QString&)> describe; // item payload for spawning on the canvas
    QString destination;
    // Hover actions: one small strip (add to canvas / delete) shown at the right end of the row under the cursor.
    void enableRowActions(std::function<void(const QString&,bool)> run) {
        rowAction=std::move(run);
        setMouseTracking(true);viewport()->setMouseTracking(true);
        m_strip=new QWidget(viewport());m_strip->hide();m_strip->setAttribute(Qt::WA_StyledBackground,false);
        auto* layout=new QHBoxLayout(m_strip);layout->setContentsMargins(0,0,0,0);layout->setSpacing(4);
        const auto make=[this](IconType icon,const QString& tip,bool add){
            auto* b=new QPushButton(m_strip);Design::iconButton(b,icon,24);b->setFixedSize(24,24);b->setIconSize(QSize(14,14));b->setProperty("designIconOnly",true);b->setToolTip(tip);b->setAccessibleName(tip);b->setCursor(Qt::PointingHandCursor);
            connect(b,&QPushButton::clicked,this,[this,add]{const auto id=m_stripId;m_strip->hide();if(rowAction&&!id.isEmpty())rowAction(id,add);});
            return b;
        };
        m_add=make(IconType::Plus,"Добавить на холст",true);m_remove=make(IconType::TrashCan,"Удалить",false);
        layout->addWidget(m_add);layout->addWidget(m_remove);
        connect(verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{refreshStrip();});
        connect(this,&QTreeWidget::itemSelectionChanged,this,[this]{refreshStrip();});
    }
    void hideStrip() {if(m_strip)m_strip->hide();m_stripId.clear();}
    std::function<void(const QString&,bool)> rowAction;
protected:
    // Shown on the row under the cursor; with the cursor elsewhere, on the selected row.
    void placeStrip(QTreeWidgetItem* item) {
        if(!m_strip||!item||item->data(0,Qt::UserRole).toString().isEmpty()){hideStrip();return;}
        m_stripId=item->data(0,Qt::UserRole).toString();
        const bool folder=item->data(0,Qt::UserRole+1).toBool();
        m_add->setVisible(!folder);
        m_remove->setToolTip(folder?"Удалить папку":"Удалить ассет");
        m_strip->adjustSize();
        const QRect row=visualItemRect(item);
        m_strip->move(viewport()->width()-m_strip->width()-8,row.center().y()-m_strip->height()/2+1);
        m_strip->show();m_strip->raise();
    }
    void mouseMoveEvent(QMouseEvent* e) override {QTreeWidget::mouseMoveEvent(e);if(m_strip)placeStrip(itemAt(e->position().toPoint()));}
    bool viewportEvent(QEvent* e) override {
        if(e->type()==QEvent::Leave&&m_strip&&!m_strip->underMouse())refreshStrip();
        return QTreeWidget::viewportEvent(e);
    }
public:
    // Selected row when the cursor is not over a row (also called after the list is rebuilt or the selection changes).
    void refreshStrip() {
        if(!m_strip)return;
        const auto cursor=viewport()->mapFromGlobal(QCursor::pos());
        auto* item=viewport()->rect().contains(cursor)?itemAt(cursor):nullptr;
        if(!item&&!selectedItems().isEmpty())item=selectedItems().first();
        placeStrip(item);
    }
protected:
    void startDrag(Qt::DropActions) override {
        auto items=selectedItems();if(items.isEmpty())return;hideStrip();QDrag drag(this);drag.setMimeData(mimeData(items));drag.exec(Qt::MoveAction|Qt::CopyAction);setDropTarget(nullptr);
    }
    QStringList mimeTypes() const override {return {mimeType};}
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override {
        QJsonArray ids,spawn;for(auto* item:items) {
            const auto id=item->data(0,Qt::UserRole).toString();
            if(id.isEmpty())continue;
            ids.append(id);
            if(describe&&!item->data(0,Qt::UserRole+1).toBool())spawn.append(describe(id));
        }
        auto* data=new QMimeData;data->setData(mimeType,QJsonDocument(QJsonObject{{"scope",m_scope},{"ids",ids}}).toJson(QJsonDocument::Compact));
        if(!spawn.isEmpty())data->setData(kCatalogSpawnMime,QJsonDocument(spawn).toJson(QJsonDocument::Compact));
        return data;
    }
    // The folder a dragged item would land in is highlighted.
    void setDropTarget(QTreeWidgetItem* target) {
        if(target==m_target)return;
        m_target=target;
        viewport()->update();
    }
    // Painted over the row (item backgrounds are overridden by the style sheet): tinted fill plus an outline.
    void drawRow(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        QTreeWidget::drawRow(painter,option,index);
        if(!m_target||index.siblingAtColumn(0)!=indexFromItem(m_target,0))return;
        const QRect row(0,option.rect.y(),viewport()->width(),option.rect.height());
        painter->save();painter->setRenderHint(QPainter::Antialiasing);
        painter->setBrush(QColor(0,170,220,70));painter->setPen(QPen(QColor("#38bdf8"),2));
        painter->drawRoundedRect(QRectF(row).adjusted(2,2,-2,-2),6,6);
        painter->restore();
    }
    void dragLeaveEvent(QDragLeaveEvent* e) override {setDropTarget(nullptr);QTreeWidget::dragLeaveEvent(e);}
    Qt::DropActions supportedDropActions() const override {return Qt::MoveAction;}
    bool accepts(const QMimeData* data) const {return data->hasFormat(mimeType) && QJsonDocument::fromJson(data->data(mimeType)).object()["scope"]==m_scope;}
    void dragEnterEvent(QDragEnterEvent* e) override {if(accepts(e->mimeData()))e->acceptProposedAction();else e->ignore();}
    void dragMoveEvent(QDragMoveEvent* e) override {
        if(!accepts(e->mimeData())){setDropTarget(nullptr);e->ignore();return;}
        auto* item=itemAt(e->position().toPoint());
        setDropTarget(item&&item->data(0,Qt::UserRole+1).toBool()?item:nullptr);
        e->acceptProposedAction();
    }
    void dropEvent(QDropEvent* e) override {
        setDropTarget(nullptr); // before the move: the refresh rebuilds every item
        if(!accepts(e->mimeData())){e->ignore();return;}
        QString target=destination;
        if(auto* item=itemAt(e->position().toPoint());item && item->data(0,Qt::UserRole+1).toBool())target=item->data(0,Qt::UserRole).toString();
        QStringList ids;for(const auto& id:QJsonDocument::fromJson(e->mimeData()->data(mimeType)).object()["ids"].toArray())ids<<id.toString();
        e->setDropAction(Qt::MoveAction);e->accept();if(moveItems)moveItems(ids,target);
    }
private:
    QString m_scope,m_stripId;
    QTreeWidgetItem* m_target{nullptr};
    QWidget* m_strip{nullptr};
    QPushButton *m_add{nullptr},*m_remove{nullptr};
};
}
CatalogExplorerPage::CatalogExplorerPage(Services::PromptLibrary& library,QString title,QJsonObject defaults,QWidget* parent)
    :QWidget(parent),m_library(library),m_title(std::move(title)),m_defaults(std::move(defaults)) {
    auto* root=new QVBoxLayout(this);root->setContentsMargins(12,12,12,12);root->setSpacing(10);
    auto* navigation=new QHBoxLayout;navigation->setSpacing(6);
    auto nav=[&](IconType icon,QString tip,auto run){auto* b=new QPushButton(this);Design::iconButton(b,icon,28);b->setProperty("designIconOnly",true);b->setToolTip(tip);navigation->addWidget(b);connect(b,&QPushButton::clicked,this,run);return b;};
    m_back=nav(IconType::ChevronLeft,"Назад",[this]{if(m_historyIndex>0)navigate(m_history[--m_historyIndex],false);});m_back->setObjectName("catalogBack");
    m_forward=nav(IconType::ChevronRight,"Вперёд",[this]{if(m_historyIndex+1<m_history.size())navigate(m_history[++m_historyIndex],false);});
    m_up=nav(IconType::ChevronUp,"На уровень выше",[this]{for(const auto& item:m_library.items())if(item.id==m_folder){navigate(item.parent);return;}});
    nav(IconType::Folder,"Корень каталога",[this]{navigate({});});
    m_path=new QLabel(m_title,this);m_path->setWordWrap(true);m_path->setObjectName("catalogPath");navigation->addWidget(m_path,1);root->addLayout(navigation);
    auto* tools=new QHBoxLayout;tools->setSpacing(6);int count=0;
    const IconType toolIcons[]={IconType::Folder,IconType::Plus,IconType::ArchiveBox,IconType::RerouteFast,IconType::CropPen,IconType::TrashCan};
    auto action=[&](QString text,auto run){auto* b=new QPushButton(this);b->setProperty("designIconOnly",true);Design::iconButton(b,toolIcons[count++],36);b->setToolTip(text);b->setAccessibleName(text);tools->addWidget(b);connect(b,&QPushButton::clicked,this,run);return b;};
    action("Новая папка",[this]{edit(true,true);})->setObjectName("catalogNewFolder");
    action("Добавить",[this]{edit(true);})->setObjectName("catalogNewItem");
    action("Импорт файлов",[this]{importFiles();});
    m_move=action("Переместить…",[this]{moveSelected();});m_move->setObjectName("catalogMove");
    m_edit=action("Редактировать",[this]{edit(false);});
    m_delete=action("Удалить",[this]{removeItems(selection());});
    tools->addStretch();root->addLayout(tools);
    const auto scope=QUuid::createUuid().toString();auto* split=new QSplitter(this);split->setHandleWidth(10);split->setChildrenCollapsible(false);
    auto* tree=new ExplorerTree(scope,split);m_tree=tree;m_tree->setHeaderLabel("Папки");m_tree->setObjectName("catalogFolderTree");m_tree->setMinimumWidth(120);
    auto* list=new ExplorerTree(scope,split);m_list=list;m_list->setHeaderLabels({"Название","Тип / путь",""});
    m_list->header()->setStretchLastSection(false);m_list->header()->setSectionResizeMode(0,QHeaderView::Stretch);m_list->header()->setSectionResizeMode(1,QHeaderView::Fixed);m_list->header()->setSectionResizeMode(2,QHeaderView::Fixed);m_list->header()->resizeSection(1,96);m_list->header()->resizeSection(2,68);
    for(auto* view:{static_cast<QTreeWidget*>(tree),static_cast<QTreeWidget*>(list)}){view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);view->setTextElideMode(Qt::ElideRight);}
    const auto describe=[this](const QString& id){for(const auto& item:m_library.items())if(item.id==id)return QJsonObject{{"name",item.name},{"content",item.content},{"details",item.details}};return QJsonObject{};};
    list->describe=describe;tree->describe=describe;
    list->enableRowActions([this](const QString& id,bool add){
        if(!add){removeItems({id});return;}
        for(const auto& entry:m_library.items())if(entry.id==id){if(addToCanvas)addToCanvas(entry);return;}
    });m_list->setObjectName("catalogContents");m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);m_list->setRootIsDecorated(false);m_list->setAlternatingRowColors(true);
    split->setStretchFactor(0,1);split->setStretchFactor(1,3);root->addWidget(split,1);
    auto mover=[this](QStringList ids,QString target){report(m_library.move(ids,target));};tree->moveItems=mover;list->moveItems=mover;
    connect(m_tree,&QTreeWidget::itemClicked,this,[this](auto* item,int){navigate(item->data(0,Qt::UserRole).toString());});
    connect(m_list,&QTreeWidget::itemSelectionChanged,this,[this]{auto* item=m_list->selectedItems().isEmpty()?nullptr:m_list->selectedItems().first();const auto ids=selection();m_move->setEnabled(!ids.isEmpty());m_delete->setEnabled(!ids.isEmpty());m_edit->setEnabled(ids.size()==1);if(item)for(const auto& entry:m_library.items())if(entry.id==item->data(0,Qt::UserRole).toString() && selected){selected(entry);break;}});
    connect(m_list,&QTreeWidget::itemDoubleClicked,this,[this](auto* item,int){const auto id=item->data(0,Qt::UserRole).toString();for(const auto& entry:m_library.items())if(entry.id==id){if(entry.folder)navigate(id);else if(activated)activated(entry);return;}});
    connect(&m_library,&Services::PromptLibrary::changed,this,[this]{refresh();});refresh();
}
QString CatalogExplorerPage::path(const QString& id) const {
    QStringList names;QString current=id;while(!current.isEmpty()){bool found=false;for(const auto& item:m_library.items())if(item.id==current){names.prepend(item.name);current=item.parent;found=true;break;}if(!found)break;}names.prepend(m_title);return names.join(" / ");
}
QStringList CatalogExplorerPage::selection() const {QStringList ids;for(auto* item:m_list->selectedItems())ids<<item->data(0,Qt::UserRole).toString();return ids;}
void CatalogExplorerPage::navigate(const QString& folder,bool record) {
    if(!folder.isEmpty()){bool found=false;for(const auto& item:m_library.items())if(item.id==folder && item.folder)found=true;if(!found){navigate({},record);return;}}
    m_query.clear();if(locationChanged)locationChanged();
    m_folder=folder;if(record && m_history[m_historyIndex]!=folder){m_history.resize(m_historyIndex+1);m_history.append(folder);m_historyIndex=m_history.size()-1;}refresh();
}
void CatalogExplorerPage::setSearch(const QString& query){m_query=query.trimmed();refresh();}
void CatalogExplorerPage::refresh() {
    if(!m_folder.isEmpty()){bool found=false;for(const auto& item:m_library.items())if(item.id==m_folder && item.folder)found=true;if(!found)m_folder.clear();}
    const auto selectedIds=selection();static_cast<ExplorerTree*>(m_list)->hideStrip();QSignalBlocker treeSignals(m_tree),listSignals(m_list);m_tree->clear();m_list->clear();
    auto* root=new QTreeWidgetItem(m_tree,{m_title});root->setData(0,Qt::UserRole,QString());root->setData(0,Qt::UserRole+1,true);root->setIcon(0,VectorIcons::get(IconType::Folder));
    std::function<void(QString,QTreeWidgetItem*)> folders=[&](QString parent,QTreeWidgetItem* branch){for(const auto& item:m_library.children(parent))if(item.folder){auto* node=new QTreeWidgetItem(branch,{item.name});node->setData(0,Qt::UserRole,item.id);node->setData(0,Qt::UserRole+1,true);node->setIcon(0,VectorIcons::get(IconType::Folder));if(item.id==m_folder){m_tree->setCurrentItem(node);for(auto* parent=node->parent();parent;parent=parent->parent())parent->setExpanded(true);}folders(item.id,node);}};folders({},root);root->setExpanded(true);if(m_folder.isEmpty())m_tree->setCurrentItem(root);
    auto entries=m_query.isEmpty()?m_library.children(m_folder):m_library.items();
    for(const auto& item:entries){if(!m_query.isEmpty() && !item.name.contains(m_query,Qt::CaseInsensitive) && !item.content.contains(m_query,Qt::CaseInsensitive) && !item.details["description"].toString().contains(m_query,Qt::CaseInsensitive))continue;
        const auto file=item.details["filePath"].toString();auto* row=new QTreeWidgetItem(m_list,{item.name,m_query.isEmpty()?(item.folder?"Папка":file.isEmpty()?"Пресет":"Файл"):path(item.parent)});
        row->setData(0,Qt::UserRole,item.id);row->setData(0,Qt::UserRole+1,item.folder);row->setIcon(0,VectorIcons::get(item.folder?IconType::Folder:IconType::Document));row->setToolTip(0,item.details["description"].toString());row->setSelected(selectedIds.contains(item.id));
    }
    static_cast<ExplorerTree*>(m_list)->destination=m_folder;m_path->setText(path(m_folder));m_back->setEnabled(m_historyIndex>0);m_forward->setEnabled(m_historyIndex+1<m_history.size());m_up->setEnabled(!m_folder.isEmpty());m_move->setEnabled(!selection().isEmpty());m_edit->setEnabled(selection().size()==1);m_delete->setEnabled(!selection().isEmpty());static_cast<ExplorerTree*>(m_list)->refreshStrip();m_list->setColumnWidth(0,qMax(140,(m_list->viewport()->width()-68)*3/5));
}
void CatalogExplorerPage::removeItems(const QStringList& ids) {
    if(ids.isEmpty())return;
    // Application-styled confirmation with the custom title bar, like the other confirm windows.
    if(!confirmAction(this,"Удалить из каталога","Удалить выбранные элементы? Содержимое выбранных папок также будет удалено.","Удалить","Отмена"))return;
    for(const auto& id:ids)if(!m_library.remove(id)){report(false);break;}
}
void CatalogExplorerPage::report(bool ok){if(!ok)QMessageBox::warning(this,"Каталог",m_library.error());}
void CatalogExplorerPage::edit(bool create,bool folder) {
    Services::PromptLibraryItem entry;entry.folder=folder;entry.details=m_defaults;
    if(!create){const auto ids=selection();if(ids.size()!=1)return;for(const auto& item:m_library.items())if(item.id==ids.first())entry=item;}
    if(entry.folder){TextEntryDialog dialog(create?"Создать папку":"Переименовать папку","Название папки",entry.name,this);if(dialog.exec()!=QDialog::Accepted)return;report(create?!m_library.add(dialog.text(),{},m_folder,true).isEmpty():m_library.update(entry.id,dialog.text(),{}));return;}
    QDialog dialog(this);dialog.setWindowTitle(create?"Добавить в каталог":"Редактировать элемент");dialog.resize(560,430);auto* root=new QVBoxLayout(&dialog);root->setContentsMargins(0,0,0,0);auto* body=new QWidget(&dialog);auto* content=new QVBoxLayout(body);content->setContentsMargins(16,14,16,12);
    auto* name=new QLineEdit(entry.name,body);name->setPlaceholderText("Название");content->addWidget(name);auto* description=new QLineEdit(entry.details["description"].toString(),body);description->setPlaceholderText("Описание");content->addWidget(description);auto* text=new QPlainTextEdit(entry.content,body);text->setPlaceholderText("Текст промпта / содержимое пресета");content->addWidget(text,1);
    if(entry.details.contains("filePath")){text->setReadOnly(true);content->addWidget(new QLabel(entry.details["fileName"].toString(),body));}
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel,body);content->addWidget(buttons);root->addWidget(body,1);installDialogChrome(&dialog,root);Design::applyDialog(&dialog);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{if(!name->text().trimmed().isEmpty())dialog.accept();});
    if(dialog.exec()!=QDialog::Accepted)return;entry.details["description"]=description->text();report(create?!m_library.add(name->text(),text->toPlainText(),m_folder,false,entry.details).isEmpty():m_library.updateDetails(entry.id,name->text(),text->toPlainText(),entry.details));
}
void CatalogExplorerPage::moveSelected() {
    const auto ids=selection();if(ids.isEmpty())return;QDialog dialog(this);dialog.setWindowTitle("Переместить в папку");dialog.resize(480,440);auto* layout=new QVBoxLayout(&dialog);auto* tree=new QTreeWidget(&dialog);tree->setHeaderLabel("Папка назначения");layout->addWidget(tree,1);auto* root=new QTreeWidgetItem(tree,{m_title});root->setData(0,Qt::UserRole,QString());
    std::function<void(QString,QTreeWidgetItem*)> add=[&](QString parent,QTreeWidgetItem* branch){for(const auto& item:m_library.children(parent))if(item.folder){auto* row=new QTreeWidgetItem(branch,{item.name});row->setData(0,Qt::UserRole,item.id);add(item.id,row);}};add({},root);tree->expandAll();tree->setCurrentItem(root);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);layout->addWidget(buttons);installDialogChrome(&dialog,layout);Design::applyDialog(&dialog);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()==QDialog::Accepted && tree->currentItem())report(m_library.move(ids,tree->currentItem()->data(0,Qt::UserRole).toString()));
}
void CatalogExplorerPage::importFiles() {
    const auto paths=QFileDialog::getOpenFileNames(this,"Добавить файлы в каталог",{},"Промпты и каталоги (*.txt *.md *.json);;Все файлы (*)");
    for(const auto& path:paths){QFile file(path);if(QFileInfo(path).suffix().compare("json",Qt::CaseInsensitive)==0 && file.open(QIODevice::ReadOnly) && file.size()<=16*1024*1024){const auto bytes=file.readAll();if(QJsonDocument::fromJson(bytes).object()["appName"]=="Prompt_modifier"){report(m_library.importCatalog(bytes,m_folder));continue;}}report(m_library.importFiles({path},m_folder,m_defaults));}
}
}
