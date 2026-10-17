#pragma once
#include "CatalogExplorerPage.h"
#include "DialogChrome.h"
#include "PopupMotion.h"
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QScreen>
#include <QGuiApplication>
namespace UI {
class PromptLibraryPanel:public QDialog {
public:
    QString selection;
    explicit PromptLibraryPanel(Services::PromptLibrary& library,QWidget* parent=nullptr):QDialog(parent,Qt::Popup|Qt::FramelessWindowHint) {
        setObjectName("PromptLibraryPanel");setWindowTitle("Prompt Library");setStyleSheet(Design::content());resize(900,590);
        auto* root=new QVBoxLayout(this);root->setContentsMargins(12,12,12,12);root->setSpacing(10);
        auto* search=new QLineEdit(this);search->setObjectName("promptLibrarySearch");search->setPlaceholderText("Поиск папок и промптов…");search->setMinimumHeight(40);root->addWidget(search);
        auto* split=new QSplitter(this);auto* explorer=new CatalogExplorerPage(library,"Prompt Library",{},split);explorer->setObjectName("promptLibraryExplorer");
        auto* preview=new QPlainTextEdit(split);preview->setObjectName("promptLibraryPreview");preview->setReadOnly(true);preview->setPlaceholderText("Выберите промпт для просмотра");split->addWidget(explorer);split->addWidget(preview);split->setSizes({600,270});root->addWidget(split,1);
        auto* actions=new QHBoxLayout;auto* use=new QPushButton(this);use->setObjectName("insertLibraryPrompt");use->setProperty("role","primary");use->setProperty("designIconOnly",true);Design::iconButton(use,IconType::Plus,40);use->setToolTip("Добавить выбранный промпт");use->setAccessibleName(use->toolTip());use->setEnabled(false);actions->addWidget(use);actions->addStretch();root->addLayout(actions);
        explorer->selected=[this,preview,use](const auto& item){selection=item.folder?QString():item.content;preview->setPlainText(selection);use->setEnabled(!selection.isEmpty());};
        explorer->activated=[this](const auto& item){if(!item.folder && !item.content.isEmpty()){selection=item.content;accept();}};
        connect(use,&QPushButton::clicked,this,&QDialog::accept);
        auto clearSelection=[this,preview,use]{selection.clear();preview->clear();use->setEnabled(false);};
        explorer->locationChanged=clearSelection;
        connect(search,&QLineEdit::textChanged,this,[explorer,clearSelection](const QString& query){clearSelection();explorer->setSearch(query);});
        for(auto* button:explorer->findChildren<QPushButton*>()){button->setCursor(Qt::PointingHandCursor);if(button->property("designIconOnly").toBool())button->setFixedSize(40,40);else button->setMinimumHeight(40);}
        installDialogChrome(this,root);
        PopupMotion::install(this);
        for(auto* button:findChildren<QPushButton*>()){button->setCursor(Qt::PointingHandCursor);button->setAutoDefault(false);}
    }
    void place(QPoint anchor) {auto* screen=QGuiApplication::screenAt(anchor);if(!screen)screen=QGuiApplication::primaryScreen();const auto area=screen->availableGeometry();resize(qMin(width(),area.width()-16),qMin(height(),area.height()-16));move(qBound(area.left()+8,anchor.x(),area.right()-width()-7),qBound(area.top()+8,anchor.y(),area.bottom()-height()-7));}
};
}
