#include "app/CatalogExplorerPage.h"
#include "app/TextEntryDialog.h"
#include <QApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QTimer>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDialogButtonBox>
#include <iostream>
#include <stdexcept>
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(int argc,char** argv) {
    QApplication app(argc,argv);QTemporaryDir directory;
    try {
        const auto path=directory.filePath("library.json");Services::PromptLibrary library(path,nullptr,false);
        const auto first=library.add("First",{},{},true),second=library.add("Second",{},{},true);
        const auto nested=library.add("Nested",{},first,true);
        const auto prompt=library.add("Prompt","Unicode текст",nested,false,QJsonObject{{"nodeKind",12},{"description","Original description"}});
        check(!prompt.isEmpty(),"create nested prompt");
        const auto before=library.exportCatalog();check(!library.move({first},nested) && library.exportCatalog()==before,"reject folder cycles atomically");
        check(!library.move({prompt,"missing"},second) && library.exportCatalog()==before,"reject missing batch source atomically");
        check(library.move({nested,prompt},second),"move folder and selected descendant without flattening");
        check(library.children(nested).first().id==prompt && library.children(second).first().id==nested,"move preserves nested hierarchy");
        check(library.move({prompt},first),"move prompt independently");
        Services::PromptLibrary reopened(path,nullptr,false);check(reopened.children(first).first().content=="Unicode текст" && reopened.children(first).first().details["description"]=="Original description","persist folders, move, content, metadata");
        check(library.initializeCatalog({{"preset",{},"Builtin","Seed",false,{}}}),"initialize presets");check(library.remove("preset"),"remove builtin");
        Services::PromptLibrary reloaded(path,nullptr,false);check(reloaded.initializeCatalog({{"preset",{},"Builtin","Seed",false,{}}}),"repeat initialization");for(const auto& item:reloaded.items())check(item.id!="preset","deleted presets stay deleted after restart");
        QFile asset(directory.filePath("original.bin"));check(asset.open(QIODevice::WriteOnly),"asset fixture");const QByteArray bytes("Original\0binary\xff",17);asset.write(bytes);asset.close();
        check(library.importFiles({asset.fileName()},first),"import original file");QString stored;
        for(const auto& item:library.children(first))if(!item.details["filePath"].toString().isEmpty())stored=item.details["filePath"].toString();
        check(!stored.isEmpty() && stored!=asset.fileName(),"managed copy has independent original");asset.remove();QFile copy(stored);check(copy.open(QIODevice::ReadOnly) && copy.readAll()==bytes,"import retains original bytes after external file deletion");
        UI::CatalogExplorerPage page(library,"Test Library",{});page.setStyleSheet(UI::Design::content());page.resize(740,540);page.show();app.processEvents();
        auto* list=page.findChild<QTreeWidget*>("catalogContents");check(list && list->topLevelItemCount()==2,"root displays folders");
        page.navigate(first);check(page.currentFolder()==first && list->topLevelItemCount()==2,"folder content navigation");
        page.findChild<QPushButton*>("catalogBack")->click();check(page.currentFolder().isEmpty(),"back returns to root");
        QTimer::singleShot(0,&page,[&]{auto* dialog=qobject_cast<QDialog*>(app.activeModalWidget());if(dialog){dialog->findChild<QLineEdit*>("dialogTextInput")->setText("Created in UI");dialog->accept();}});
        page.findChild<QPushButton*>("catalogNewFolder")->click();bool created=false;for(const auto& item:library.children())created|=item.name=="Created in UI" && item.folder;check(created,"new folder button persists folder");
        page.navigate(first);QTreeWidgetItem* source=nullptr;for(int row=0;row<list->topLevelItemCount();++row)if(list->topLevelItem(row)->data(0,Qt::UserRole)==prompt)source=list->topLevelItem(row);check(source,"prompt source row");
        source->setSelected(true);std::unique_ptr<QMimeData> data(list->model()->mimeData({list->indexFromItem(source)}));
        auto* tree=page.findChild<QTreeWidget*>("catalogFolderTree");QTreeWidgetItem* target=nullptr;auto* root=tree->topLevelItem(0);for(int row=0;row<root->childCount();++row)if(root->child(row)->data(0,Qt::UserRole)==second)target=root->child(row);check(target,"destination tree folder");
        tree->scrollToItem(target);app.processEvents();const auto point=tree->visualItemRect(target).center();
        QDragEnterEvent enter(point,Qt::MoveAction,data.get(),Qt::LeftButton,Qt::NoModifier);app.sendEvent(tree->viewport(),&enter);check(enter.isAccepted(),"internal drag accepted");
        QDropEvent drop(QPointF(point),Qt::MoveAction,data.get(),Qt::LeftButton,Qt::NoModifier);app.sendEvent(tree->viewport(),&drop);check(drop.isAccepted(),"folder drop accepted");
        bool moved=false;for(const auto& item:library.children(second))moved|=item.id==prompt;check(moved,"drop changes persistent parent");
        page.setSearch("Unicode");check(list->topLevelItemCount()==1 && list->topLevelItem(0)->data(0,Qt::UserRole)==prompt,"search includes nested folders");
        page.navigate(second);check(page.currentFolder()==second && list->topLevelItemCount()==2,"navigation leaves global search");
        const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())page.grab().save(review+"/catalog-explorer.png");
        std::cout<<"PASS: explorer navigation, UI folder creation, drag/drop, persistent moves, cycle rejection, presets and original file bytes\n";
    } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    return 0;
}
