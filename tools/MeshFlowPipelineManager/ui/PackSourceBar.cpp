#include "PackSourceBar.h"
#include "MeshFlowTheme.h"
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QUrl>

namespace MeshFlow::Ui {
PackSourceBar::PackSourceBar(QWidget* parent):QWidget(parent) {
    setObjectName("packSourceBar");
    auto* row=new QHBoxLayout(this);
    row->setContentsMargins(18,0,18,10);
    row->setSpacing(8);
    auto* label=new QLabel("Source",this);
    label->setObjectName("packSourceLabel");
    row->addWidget(label);
    m_edit=new QLineEdit(this);
    m_edit->setPlaceholderText("Asset pack folder for the whole pipeline, e.g. D:\\Work\\3D Stocks\\3D Asset Packs\\!FinalAssetPacks\\01_Desert_Rocks");
    m_edit->setToolTip("The asset pack every pipeline stage works on: Blender, Unreal, Package Builder, Media Gallery, Marketplace.");
    m_edit->setClearButtonEnabled(true);
    connect(m_edit,&QLineEdit::editingFinished,this,[this]{commit(m_edit->text());});
    row->addWidget(m_edit,1);
    auto* browse=new QPushButton(Theme::icon("folder",16),"Browse…",this);
    browse->setCursor(Qt::PointingHandCursor);
    browse->setAutoDefault(false);
    connect(browse,&QPushButton::clicked,this,&PackSourceBar::chooseFolder);
    row->addWidget(browse);
    auto* open=new QPushButton("Open folder",this);
    open->setCursor(Qt::PointingHandCursor);
    open->setAutoDefault(false);
    connect(open,&QPushButton::clicked,this,&PackSourceBar::openFolder);
    row->addWidget(open);
    m_open=open;
    updateState();
}
QString PackSourceBar::root() const {return m_root;}
void PackSourceBar::setRootSilently(const QString& root) {
    const QString text=root.trimmed();
    m_root=text.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(text));
    m_edit->setText(QDir::toNativeSeparators(m_root));
    updateState();
}
void PackSourceBar::commit(const QString& text) {
    const QString trimmed=text.trimmed();
    const QString clean=trimmed.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(trimmed));
    m_edit->setText(QDir::toNativeSeparators(clean));
    if(clean.compare(m_root,Qt::CaseInsensitive)==0)return;
    m_root=clean;
    updateState();
    emit rootChanged(m_root);
}
void PackSourceBar::chooseFolder() {
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the asset pack folder",m_root.isEmpty()?QDir::homePath():m_root);
    if(!dir.isEmpty())commit(dir);
}
void PackSourceBar::openFolder() {
    if(!m_root.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(m_root));
}
void PackSourceBar::updateState() {
    const bool exists=!m_root.isEmpty() && QFileInfo(m_root).isDir();
    m_open->setEnabled(exists);
    m_edit->setStyleSheet(m_root.isEmpty()||exists?QString():QStringLiteral("QLineEdit{color:#f0687a;}"));
}
}
