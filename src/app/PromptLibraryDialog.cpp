#include "PromptLibraryDialog.h"
#include "TextEntryDialog.h"
#include <QMessageBox>
namespace UI {
PromptLibraryDialog::PromptLibraryDialog(QString prompt,std::function<void(QString)> insert,QWidget* parent)
    :PromptLibraryPanel(Services::PromptLibrary::instance(),parent) {
    connect(this,&QDialog::accepted,this,[this,insert=std::move(insert)]{if(insert&&!selection.isEmpty())insert(selection);});
    if(!prompt.trimmed().isEmpty()) {
        auto* row=new QHBoxLayout;auto* save=new QPushButton(this);save->setProperty("designIconOnly",true);
        Design::iconButton(save,IconType::Save,40);save->setToolTip("Save node prompt");save->setAccessibleName(save->toolTip());row->addWidget(save);row->addStretch();
        static_cast<QVBoxLayout*>(layout())->insertLayout(1,row);
        connect(save,&QPushButton::clicked,this,[this,prompt]{TextEntryDialog name("Save node prompt","Name",prompt.simplified().left(40),this);if(name.exec()!=QDialog::Accepted)return;auto& library=Services::PromptLibrary::instance();if(library.add(name.text(),prompt).isEmpty())QMessageBox::warning(this,"Library",library.error());});
    }
}
}
