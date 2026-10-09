#include "ClipboardHub.h"
#include "../services/ClipboardHistory.h"
#include "DialogChrome.h"
#include "UiDesign.h"
#include <QTreeWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QDateTime>
#include <QFileDialog>
#include <QFile>
#include <QImageReader>
#include <QMessageBox>
#include <QMap>
#include <QSaveFile>
#include <QSignalBlocker>
namespace UI {
ClipboardHub::ClipboardHub(Services::ClipboardHistory* history):QDialog(nullptr),m_history(history) {
    setObjectName("ClipboardHub");setWindowTitle("Clipboard HUB • Alt + Shift + V");setWindowFlags(Qt::Window|Qt::FramelessWindowHint|Qt::WindowMinMaxButtonsHint);setAttribute(Qt::WA_QuitOnClose,false);setModal(false);resize(1000,720);setMinimumSize(720,480);
    auto* root=new QVBoxLayout(this);root->setContentsMargins(1,1,1,1);root->addWidget(new DialogTitleBar(this));
    auto* content=new QWidget(this);auto* body=new QVBoxLayout(content);body->setContentsMargins(10,4,10,10);root->addWidget(content,1);
    auto* filters=new QHBoxLayout;m_search=new QLineEdit(this);m_search->setObjectName("clipboardSearch");m_search->setPlaceholderText("Поиск в полной истории текста и изображений…");filters->addWidget(m_search,1);
    m_type=new QComboBox(this);m_type->setObjectName("clipboardType");m_type->addItem("Все типы","");m_type->addItem("Текст","text");m_type->addItem("Изображения","image");filters->addWidget(m_type);
    m_group=new QComboBox(this);m_group->addItems({"По дате","По типу","Без группировки"});filters->addWidget(m_group);body->addLayout(filters);
    auto* split=new QSplitter(this);m_list=new QTreeWidget(split);m_list->setObjectName("clipboardHistoryList");m_list->setHeaderLabels({"История буфера обмена","Время"});m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);m_list->setIconSize({76,60});m_list->setColumnWidth(0,360);
    auto* detail=new QWidget(split);auto* detailLayout=new QVBoxLayout(detail);m_text=new QPlainTextEdit(detail);m_text->setReadOnly(true);m_text->setObjectName("clipboardTextPreview");detailLayout->addWidget(m_text);m_image=new QLabel(detail);m_image->setAlignment(Qt::AlignCenter);m_image->setMinimumSize(240,240);detailLayout->addWidget(m_image);split->setStretchFactor(0,3);split->setStretchFactor(1,2);body->addWidget(split,1);
    auto* actions=new QHBoxLayout;
    auto action=[&](const QString& name,const QString& object,auto callback){auto* b=new QPushButton(name,this);b->setObjectName(object);actions->addWidget(b);connect(b,&QPushButton::clicked,this,callback);return b;};
    action("Скопировать","clipboardRestore",[this]{const auto item=selected();if(!item.isEmpty()){if(m_history->restore(item["id"].toString()))m_status->setText("Запись скопирована в системный буфер");else m_status->setText("Не удалось восстановить запись");}});
    action("Сохранить…","clipboardExport",[this]{const auto entry=selected();if(entry.isEmpty())return;const bool image=entry["type"]=="image";const auto target=QFileDialog::getSaveFileName(this,"Сохранить оригинал",image?entry["file"].toString():"clipboard.txt");if(target.isEmpty())return;QSaveFile output(target);QByteArray bytes;if(image){QFile input(m_history->filePath(entry));if(!input.open(QIODevice::ReadOnly)){m_status->setText(input.errorString());return;}bytes=input.readAll();}else bytes=entry["text"].toString().toUtf8();if(!output.open(QIODevice::WriteOnly)||output.write(bytes)!=bytes.size()||!output.commit())m_status->setText("Ошибка сохранения");else m_status->setText("Оригинал сохранён");});
    action("Удалить выбранное","clipboardDelete",[this]{QStringList ids;for(auto* item:m_list->selectedItems())if(!item->data(0,Qt::UserRole).toString().isEmpty())ids.append(item->data(0,Qt::UserRole).toString());if(!ids.isEmpty() && QMessageBox::question(this,"Удалить записи?","Удалить выбранные записи и их сохранённые изображения из истории HUB?")==QMessageBox::Yes)m_history->remove(ids);});
    m_more=action("Показать ещё","clipboardMore",[this]{m_limit+=100;refresh();});body->addLayout(actions);m_status=new QLabel(this);m_status->setWordWrap(true);body->addWidget(m_status);
    connect(m_search,&QLineEdit::textChanged,this,[this]{m_limit=100;refresh();});connect(m_type,&QComboBox::currentIndexChanged,this,[this]{m_limit=100;refresh();});connect(m_group,&QComboBox::currentIndexChanged,this,[this]{refresh();});connect(m_list,&QTreeWidget::itemSelectionChanged,this,[this]{preview();});
    connect(m_list,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem* item,int){const auto id=item->data(0,Qt::UserRole).toString();if(!id.isEmpty())m_history->restore(id);});
    connect(history,&Services::ClipboardHistory::changed,this,[this]{if(isVisible())refresh();});connect(history,&Services::ClipboardHistory::failed,this,[this](const QString& error){m_status->setText(error);});Design::applyDialog(this);refresh();
}
void ClipboardHub::showEvent(QShowEvent* event){QDialog::showEvent(event);refresh();}
QJsonObject ClipboardHub::selected() const {auto* item=m_list->currentItem();if(!item)return {};const auto id=item->data(0,Qt::UserRole).toString();for(const auto& value:m_history->entries())if(value.toObject()["id"]==id)return value.toObject();return {};}
void ClipboardHub::refresh() {
    const auto previous=selected()["id"].toString();const QSignalBlocker block(m_list);m_list->clear();QMap<QString,QTreeWidgetItem*> groups;QTreeWidgetItem* first=nullptr;int total=0,shown=0;const auto entries=m_history->entries();
    for(int i=entries.size()-1;i>=0;--i){const auto entry=entries[i].toObject();const auto type=entry["type"].toString();const auto text=type=="text"?entry["text"].toString():QString("Изображение %1 × %2 • %3").arg(entry["width"].toInt()).arg(entry["height"].toInt()).arg(entry["file"].toString());if(!m_type->currentData().toString().isEmpty() && m_type->currentData()!=type)continue;if(!text.contains(m_search->text(),Qt::CaseInsensitive))continue;++total;if(shown>=m_limit)continue;++shown;
        const auto time=QDateTime::fromString(entry["timestamp"].toString(),Qt::ISODateWithMs).toLocalTime();const auto key=m_group->currentIndex()==0?time.date().toString("dd.MM.yyyy"):m_group->currentIndex()==1?(type=="text"?"Текст":"Изображения"):QString();QTreeWidgetItem* item;
        if(key.isEmpty()){item=new QTreeWidgetItem(m_list);}else {if(!groups.contains(key)){groups[key]=new QTreeWidgetItem(m_list,{key});groups[key]->setFlags(groups[key]->flags()&~Qt::ItemIsSelectable);groups[key]->setExpanded(true);}item=new QTreeWidgetItem(groups[key]);}
        if(!first)first=item;item->setText(0,text.left(180).replace('\n',' '));item->setText(1,time.toString("HH:mm:ss"));item->setData(0,Qt::UserRole,entry["id"].toString());item->setToolTip(0,type=="text"?text.left(2000):text);
        if(type=="image"){QImageReader reader(m_history->filePath(entry));const auto size=reader.size();reader.setScaledSize(size.scaled(76,60,Qt::KeepAspectRatio));item->setIcon(0,QPixmap::fromImage(reader.read()));}else item->setIcon(0,VectorIcons::get(IconType::Document,20,"#9ad8ff"));if(entry["id"]==previous)m_list->setCurrentItem(item);
    }
    if(!m_list->currentItem() && first)m_list->setCurrentItem(first);
    m_more->setVisible(shown<total);m_status->setText(m_history->error().isEmpty()?QString("Показано %1 из %2 • Всего записей: %3 • История сохраняется на диске").arg(shown).arg(total).arg(entries.size()):m_history->error());preview();
}
void ClipboardHub::preview(){const auto entry=selected();const bool image=entry["type"]=="image";m_text->setVisible(!image);m_image->setVisible(image);m_text->setPlainText(entry["text"].toString());if(image){QImageReader reader(m_history->filePath(entry));reader.setScaledSize(reader.size().scaled(420,460,Qt::KeepAspectRatio));m_image->setPixmap(QPixmap::fromImage(reader.read()));}}
}
