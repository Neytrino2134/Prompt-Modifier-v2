#include "PackSourceBar.h"
#include "MeshFlowTheme.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUrl>
#include <QWheelEvent>

namespace MeshFlow::Ui {
namespace {
// The pack list is read again every time it is opened; the wheel never switches the pack.
class PackCombo final : public QComboBox {
public:
    PackCombo(std::function<void()> refresh,QWidget* parent):QComboBox(parent),m_refresh(std::move(refresh)) {}
    void showPopup() override {m_refresh();QComboBox::showPopup();}
protected:
    void wheelEvent(QWheelEvent* event) override {event->ignore();}
private:
    std::function<void()> m_refresh;
};
}

PackSourceBar::PackSourceBar(QWidget* parent):QWidget(parent) {
    setObjectName("packSourceBar");
    auto* row=new QHBoxLayout(this);
    row->setContentsMargins(18,0,18,10);
    row->setSpacing(8);
    auto* label=new QLabel("Source",this);
    label->setObjectName("packSourceLabel");
    row->addWidget(label);
    m_edit=new PackCombo([this]{reloadPacks();},this);
    m_edit->setEditable(true);
    m_edit->setInsertPolicy(QComboBox::NoInsert);
    m_edit->setMaxVisibleItems(20);
    m_edit->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_edit->setMinimumContentsLength(24);
    m_edit->lineEdit()->setPlaceholderText("Choose an asset pack or type to search…");
    // Type any part of a pack name to filter the list.
    auto* completer=new QCompleter(m_edit->model(),m_edit);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setMaxVisibleItems(20);
    m_edit->setCompleter(completer);
    connect(completer,qOverload<const QModelIndex&>(&QCompleter::activated),this,[this](const QModelIndex& index){commit(index.data(Qt::DisplayRole).toString());});
    connect(m_edit,&QComboBox::activated,this,[this](int index){commit(m_edit->itemData(index).toString());});
    connect(m_edit->lineEdit(),&QLineEdit::editingFinished,this,[this]{commit(m_edit->currentText());});
    row->addWidget(m_edit,1);

    const auto button=[this,row](const QString& text,const QString& icon,const QString& tip) {
        auto* b=new QPushButton(text,this);
        if(!icon.isEmpty())b->setIcon(Theme::icon(icon,16));
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setAutoDefault(false);
        row->addWidget(b);
        return b;
    };
    connect(button({},"reload","Refresh the pack list"),&QPushButton::clicked,this,&PackSourceBar::reloadPacks);
    m_open=button("Open folder",{},"Show the selected pack in Explorer");
    connect(static_cast<QPushButton*>(m_open),&QPushButton::clicked,this,&PackSourceBar::openFolder);
    connect(button("Catalog",{},"Show the pack catalog in Explorer"),&QPushButton::clicked,this,&PackSourceBar::openLibrary);
    connect(button({},"gear","Change the pack catalog folder"),&QPushButton::clicked,this,&PackSourceBar::chooseLibrary);
    connect(button("Browse…","folder","Choose a pack folder outside the catalog"),&QPushButton::clicked,this,&PackSourceBar::chooseFolder);
    reloadPacks();
}

QString PackSourceBar::root() const {return m_root;}

void PackSourceBar::reloadPacks() {
    m_library=Projects::ProjectStore().library();
    const QString typed=m_edit->currentText();
    const QSignalBlocker blocker(m_edit);
    m_edit->clear();
    for(const auto& pack:Projects::findPacks(m_library)) {
        m_edit->addItem(QFileInfo(pack).fileName(),pack);
        m_edit->setItemData(m_edit->count()-1,QDir::toNativeSeparators(pack),Qt::ToolTipRole);
    }
    // Keep what the field showed: reloading must not change the selected pack.
    if(m_root.isEmpty()) {m_edit->setCurrentIndex(-1);m_edit->setEditText(typed);}
    else showRoot();
    updateState();
}

void PackSourceBar::showRoot() {
    const QSignalBlocker blocker(m_edit);
    int index=-1;
    for(int i=0;i<m_edit->count();++i)if(m_edit->itemData(i).toString().compare(m_root,Qt::CaseInsensitive)==0)index=i;
    m_edit->setCurrentIndex(index);
    m_edit->setEditText(index>=0?m_edit->itemText(index):QDir::toNativeSeparators(m_root));
}

QString PackSourceBar::resolve(const QString& text) const {
    const QString trimmed=text.trimmed();
    if(trimmed.isEmpty())return {};
    for(int i=0;i<m_edit->count();++i)
        if(m_edit->itemText(i).compare(trimmed,Qt::CaseInsensitive)==0)return m_edit->itemData(i).toString();
    return QDir::cleanPath(QDir::fromNativeSeparators(trimmed));
}

void PackSourceBar::setRootSilently(const QString& root) {
    const QString text=root.trimmed();
    m_root=text.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(text));
    showRoot();
    updateState();
}
void PackSourceBar::commit(const QString& text) {
    QString clean=resolve(text);
    // A half-typed search is not a folder: keep the current pack.
    if(!clean.isEmpty() && !QDir::isAbsolutePath(clean)) {showRoot();return;}
    if(clean.compare(m_root,Qt::CaseInsensitive)==0) {showRoot();return;}
    m_root=clean;
    showRoot();
    updateState();
    emit rootChanged(m_root);
}
void PackSourceBar::chooseFolder() {
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the asset pack folder",m_root.isEmpty()?m_library:m_root);
    if(!dir.isEmpty())commit(dir);
}
void PackSourceBar::openFolder() {
    if(!m_root.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(m_root));
}
void PackSourceBar::openLibrary() {
    if(QFileInfo(m_library).isDir())QDesktopServices::openUrl(QUrl::fromLocalFile(m_library));
    else QMessageBox::information(this,"MeshFlow",QStringLiteral("The pack catalog was not found: %1").arg(QDir::toNativeSeparators(m_library)));
}
void PackSourceBar::chooseLibrary() {
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the pack catalog folder",m_library);
    if(dir.isEmpty())return;
    QString error;
    Projects::ProjectStore().scan(dir,&error); // also remembers the catalog for Project Status
    if(!error.isEmpty())QMessageBox::warning(this,"MeshFlow",error);
    reloadPacks();
}
void PackSourceBar::updateState() {
    const bool exists=!m_root.isEmpty() && QFileInfo(m_root).isDir();
    m_open->setEnabled(exists);
    m_edit->lineEdit()->setStyleSheet(m_root.isEmpty()||exists?QString():QStringLiteral("color:#f0687a;"));
    m_edit->setToolTip(m_root.isEmpty()?QStringLiteral("The asset pack every pipeline stage works on")
                                       :QDir::toNativeSeparators(m_root));
}
}
