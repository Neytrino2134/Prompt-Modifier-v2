#include "services/StoragePaths.h"
#include "PromptLibraryDialog.h"
#include "DialogChrome.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSplitter>
#include <QFileDialog>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QMessageBox>
#include <QInputDialog>
namespace UI {
PromptLibraryDialog::PromptLibraryDialog(QString prompt,std::function<void(QString)> insert,QWidget* parent):QDialog(parent),m_library(Services::PromptLibrary::instance()),m_insert(std::move(insert)),m_currentPrompt(std::move(prompt)) {
    setWindowTitle("Prompt Library");resize(850,600);
    auto* root=new QVBoxLayout(this);auto* split=new QSplitter(this);root->addWidget(split,1);m_tree=new QTreeWidget(split);m_tree->setProperty("i18nDataView",true);m_tree->setHeaderLabels({"Folders & prompts"});auto* edit=new QWidget(split);auto* form=new QVBoxLayout(edit);m_name=new QLineEdit(edit);m_name->setPlaceholderText("Prompt or folder name");m_text=new QPlainTextEdit(edit);form->addWidget(m_name);form->addWidget(m_text,1);split->setStretchFactor(1,1);
    setMinimumSize(760,480);
    installDialogChrome(this,root);
    auto* row=new QHBoxLayout();root->insertLayout(root->count()-1,row);
    auto button=[&](QString label,auto action){auto* b=new QPushButton(label,this);row->addWidget(b);connect(b,&QPushButton::clicked,this,action);};
    button("New folder",[this]{bool ok=false;const auto name=QInputDialog::getText(this,"New folder","Name",QLineEdit::Normal,{},&ok);if(ok && m_library.add(name,{},parentFolder(),true).isEmpty())QMessageBox::warning(this,"Library",m_library.error());});
    button("Save node prompt",[this]{const auto folder=parentFolder();bool ok=false;const auto name=QInputDialog::getText(this,"Save node prompt","Name",QLineEdit::Normal,m_currentPrompt.left(30),&ok);if(ok && m_library.add(name,m_currentPrompt,folder).isEmpty())QMessageBox::warning(this,"Library",m_library.error());});
    button("Save edits",[this]{save();});button("Delete",[this]{if(auto* item=m_tree->currentItem())if(!m_library.remove(item->data(0,Qt::UserRole).toString()))QMessageBox::warning(this,"Library",m_library.error());});
    button("Import",[this]{importFile();});button("Export",[this]{exportFile();});button("Use prompt",[this]{use();});
    connect(m_tree,&QTreeWidget::itemSelectionChanged,this,[this]{select();});connect(m_tree,&QTreeWidget::itemDoubleClicked,this,[this](auto*,int){use();});connect(&m_library,&Services::PromptLibrary::changed,this,[this]{reload();});reload();
    Design::applyDialog(this);
    if(!m_library.error().isEmpty())m_name->setPlaceholderText(m_library.error());
}
QString PromptLibraryDialog::parentFolder() const {
    auto* item=m_tree->currentItem();if(!item)return {};const auto id=item->data(0,Qt::UserRole).toString();for(const auto& i:m_library.items())if(i.id==id)return i.folder?i.id:i.parent;return {};
}
void PromptLibraryDialog::reload() {
    const auto id=m_tree->currentItem()?m_tree->currentItem()->data(0,Qt::UserRole).toString():QString{};
    m_tree->clear();std::function<void(QString,QTreeWidgetItem*)> add=[&](QString parent,QTreeWidgetItem* branch){for(const auto& i:m_library.children(parent)){auto* item=branch?new QTreeWidgetItem(branch):new QTreeWidgetItem(m_tree);item->setText(0,i.name);item->setIcon(0,VectorIcons::get(i.folder?IconType::Folder:IconType::Document,20,"#a6c9f0"));item->setData(0,Qt::UserRole,i.id);item->setToolTip(0,i.content);if(i.folder)add(i.id,item);if(i.id==id)m_tree->setCurrentItem(item);}};add({},nullptr);m_tree->expandAll();
}
void PromptLibraryDialog::select(){auto* item=m_tree->currentItem();if(!item){m_text->setEnabled(true);m_name->clear();m_text->clear();return;}for(const auto& i:m_library.items())if(i.id==item->data(0,Qt::UserRole).toString()){m_name->setText(i.name);m_text->setPlainText(i.content);m_text->setEnabled(!i.folder);return;}}
void PromptLibraryDialog::save(){auto* item=m_tree->currentItem();bool ok=item?m_library.update(item->data(0,Qt::UserRole).toString(),m_name->text(),m_text->toPlainText()):!m_library.add(m_name->text(),m_text->toPlainText()).isEmpty();if(!ok)QMessageBox::warning(this,"Library",m_library.error());}
void PromptLibraryDialog::use(){auto* item=m_tree->currentItem();if(!item)return;for(const auto& i:m_library.items())if(i.id==item->data(0,Qt::UserRole).toString() && !i.folder){if(m_insert)m_insert(i.content);accept();return;}}
void PromptLibraryDialog::importFile(){const auto path=QFileDialog::getOpenFileName(this,"Import prompt library", Services::StoragePaths::root(),"Library catalog (*.json);;Prompt text (*.txt)");if(path.isEmpty())return;QFile f(path);if(!f.open(QIODevice::ReadOnly)){QMessageBox::warning(this,"Import failed",f.errorString());return;}if(f.size()>16*1024*1024){QMessageBox::warning(this,"Import failed","File exceeds 16 MB.");return;}bool ok=QFileInfo(path).suffix().compare("txt",Qt::CaseInsensitive)==0?!m_library.add(QFileInfo(path).completeBaseName(),QString::fromUtf8(f.readAll()),parentFolder()).isEmpty():m_library.importCatalog(f.readAll(),parentFolder());if(!ok)QMessageBox::warning(this,"Import failed",m_library.error());}
void PromptLibraryDialog::exportFile(){QString id;bool prompt=false;QByteArray bytes;if(auto* item=m_tree->currentItem())id=item->data(0,Qt::UserRole).toString();for(const auto& i:m_library.items())if(i.id==id && !i.folder){prompt=true;bytes=i.content.toUtf8();}if(!prompt)bytes=m_library.exportCatalog(id);const auto path=QFileDialog::getSaveFileName(this,"Export library",QDir(Services::StoragePaths::root()).filePath(prompt?"prompt.txt":"library.json"),prompt?"Prompt text (*.txt)":"Library catalog (*.json)");if(path.isEmpty())return;QSaveFile file(path);if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())QMessageBox::warning(this,"Export failed",file.errorString());}
}
