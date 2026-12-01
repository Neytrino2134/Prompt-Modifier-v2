#include "NewPackDialog.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "modules/Projects/PackCreator.h"
#include "modules/Projects/ProjectStore.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QString droppedZip(const QMimeData* data) {
    for(const auto& url:data->urls()) {
        const QString path=url.toLocalFile();
        if(path.endsWith(QLatin1String(".zip"),Qt::CaseInsensitive) && QFileInfo(path).isFile())return path;
    }
    return {};
}
}

NewPackDialog::NewPackDialog(ToolDispatcher& dispatcher,QWidget* parent):QDialog(parent),m_dispatcher(dispatcher) {
    setWindowTitle("New asset pack");
    setAcceptDrops(true);
    setMinimumWidth(620);
    const Projects::ProjectStore store;
    m_library=store.library();
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(18,16,18,16);
    layout->setSpacing(10);
    layout->addWidget(makeMutedLabel(QStringLiteral("Catalog: %1").arg(QDir::toNativeSeparators(m_library)),this));
    auto* form=new QFormLayout;
    form->setSpacing(8);
    m_number=new QSpinBox(this);
    m_number->setRange(1,999);
    m_number->setValue(Projects::freePackNumber(m_library));
    m_number->setToolTip("The first free number of the catalog; change it if needed");
    form->addRow("Pack number",m_number);
    m_name=new QLineEdit(this);
    m_name->setPlaceholderText("Latin letters, e.g. Meteorite Rocks");
    form->addRow("Name",m_name);
    m_category=new QComboBox(this);
    m_category->setEditable(true);
    QStringList categories=Projects::categoryPresets();
    for(const auto& value:store.packs()) {
        const QString used=value.toObject().value("category").toString();
        if(!used.isEmpty() && !categories.contains(used,Qt::CaseInsensitive))categories<<used;
    }
    m_category->addItems(categories);
    m_category->setCurrentIndex(-1);
    m_category->lineEdit()->setPlaceholderText("Choose a category or type a new one");
    form->addRow("Category",m_category);
    m_folder=new QLineEdit(this);
    form->addRow("Folder name",m_folder);
    layout->addLayout(form);

    m_drop=new QLabel(this);
    m_drop->setObjectName("zipDrop");
    m_drop->setAlignment(Qt::AlignCenter);
    m_drop->setWordWrap(true);
    m_drop->setMinimumHeight(96);
    layout->addWidget(m_drop);
    auto* zipRow=new QHBoxLayout;
    m_browse=new QPushButton("Choose ZIP…",this);
    m_browse->setIcon(Theme::icon("archive",16));
    m_browse->setAutoDefault(false);
    zipRow->addWidget(m_browse);
    zipRow->addStretch(1);
    layout->addLayout(zipRow);
    m_prepare=new QCheckBox("Prepare for Blender now (creates !SourceFiles and the working .blend)",this);
    m_prepare->setChecked(true);
    layout->addWidget(m_prepare);
    m_progress=new QProgressBar(this);
    m_progress->setRange(0,1000);
    m_progress->hide();
    layout->addWidget(m_progress);
    m_status=makeMutedLabel({},this);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto* buttons=new QHBoxLayout;
    buttons->addStretch(1);
    m_close=new QPushButton("Cancel",this);
    m_close->setAutoDefault(false);
    buttons->addWidget(m_close);
    m_create=new QPushButton("Create pack",this);
    m_create->setDefault(true);
    m_create->setStyleSheet("QPushButton{background:#007dbd;color:#ffffff;font-weight:700;}QPushButton:disabled{background:#111d2c;color:#4f6680;}");
    buttons->addWidget(m_create);
    layout->addLayout(buttons);

    connect(m_number,&QSpinBox::valueChanged,this,&NewPackDialog::updateFolder);
    connect(m_name,&QLineEdit::textChanged,this,&NewPackDialog::updateFolder);
    // A typed folder name is kept; clearing it brings the automatic one back.
    connect(m_folder,&QLineEdit::textEdited,this,[this](const QString& text){m_folderEdited=!text.trimmed().isEmpty();updateFolder();});
    connect(m_browse,&QPushButton::clicked,this,[this]{
        const QString file=QFileDialog::getOpenFileName(this,"Source ZIP",m_zip.isEmpty()?m_library:QFileInfo(m_zip).absolutePath(),"ZIP archives (*.zip)");
        if(!file.isEmpty())setArchive(file);
    });
    connect(m_create,&QPushButton::clicked,this,&NewPackDialog::create);
    connect(m_close,&QPushButton::clicked,this,&NewPackDialog::reject);
    setArchive({});
    updateFolder();
}

void NewPackDialog::setArchive(const QString& zipPath) {
    m_zip=zipPath;
    if(!m_zip.isEmpty() && (m_name->text().isEmpty() || m_name->text()==m_suggestedName)) {
        m_suggestedName=Projects::nameFromArchive(m_zip);
        if(!m_suggestedName.isEmpty())m_suggestedName[0]=m_suggestedName.at(0).toUpper();
        m_name->setText(m_suggestedName);
    }
    m_drop->setText(m_zip.isEmpty()?QStringLiteral("Drop a source ZIP here\n(asset folders with their images)")
        :QStringLiteral("%1\n%2 MB").arg(QFileInfo(m_zip).fileName()).arg(QFileInfo(m_zip).size()/1048576.0,0,'f',1));
    highlightDrop(false);
    updateFolder();
}

void NewPackDialog::highlightDrop(bool on) {
    m_drop->setStyleSheet(QStringLiteral("QLabel#zipDrop{border:2px dashed %1;border-radius:10px;background:%2;color:%3;padding:12px;}")
        .arg(on?"#38bdf8":m_zip.isEmpty()?"#2d4a68":"#34d399",on?"#0d2a3a":"#0c1622",m_zip.isEmpty()?"#8ea6c0":"#e3edfa"));
}

void NewPackDialog::updateFolder() {
    if(!m_folderEdited)m_folder->setText(Projects::packFolderName(m_number->value(),m_name->text()));
    const bool ready=!m_busy && !m_folder->text().trimmed().isEmpty();
    m_create->setEnabled(ready);
    // Preparation needs sources to move.
    m_prepare->setEnabled(!m_busy && !m_zip.isEmpty());
}

void NewPackDialog::dragEnterEvent(QDragEnterEvent* event) {
    if(m_busy || droppedZip(event->mimeData()).isEmpty())return;
    event->acceptProposedAction();
    highlightDrop(true);
}
void NewPackDialog::dragLeaveEvent(QDragLeaveEvent*) {highlightDrop(false);}
void NewPackDialog::dropEvent(QDropEvent* event) {
    const QString zip=droppedZip(event->mimeData());
    if(zip.isEmpty() || m_busy)return;
    event->acceptProposedAction();
    setArchive(zip);
}

// The running calls change the disk: the dialog stays until they end.
void NewPackDialog::reject() {if(!m_busy)QDialog::reject();}

void NewPackDialog::setBusy(bool busy,const QString& text) {
    m_busy=busy;
    for(QWidget* widget:std::initializer_list<QWidget*>{m_number,m_name,m_category,m_folder,m_browse,m_close})widget->setEnabled(!busy);
    m_progress->setVisible(busy);
    if(!text.isEmpty()) {m_status->setStyleSheet({});m_status->setText(text);}
    updateFolder();
}

void NewPackDialog::showError(const QString& text) {
    m_status->setStyleSheet("color:#f0687a;");
    m_status->setText(text);
}

void NewPackDialog::create() {
    if(m_busy)return;
    QJsonObject args{{"library",m_library},{"name",m_name->text().trimmed()},{"number",m_number->value()},
                     {"folder_name",m_folder->text().trimmed()},{"category",m_category->currentText().trimmed()}};
    if(!m_zip.isEmpty())args.insert("zip",m_zip);
    setBusy(true,m_zip.isEmpty()?QStringLiteral("Creating the pack…"):QStringLiteral("Unpacking the ZIP…"));
    m_progress->setRange(0,1000);
    m_progress->setValue(0);
    auto* call=m_dispatcher.invokeAsync("projects.create_pack",args,Caller::Ui);
    connect(call,&ToolCall::progress,this,[this](const ToolProgress& p){
        m_progress->setValue(int(p.overall*1000));
        m_status->setText(QStringLiteral("%1 / %2 · %3").arg(p.filesDone).arg(p.filesTotal).arg(p.current));
    });
    connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
        if(!result.ok) {setBusy(false);showError(result.error);return;}
        m_root=result.data.value("root").toString();
        if(!m_zip.isEmpty() && m_prepare->isChecked())prepare();
        else {m_busy=false;accept();}
    });
}

void NewPackDialog::prepare() {
    setBusy(true,QStringLiteral("Preparing the pack in Blender…"));
    m_progress->setRange(0,0);
    auto* call=m_dispatcher.invokeAsync("blender.prepare_pack",{{"source_dir",QDir::toNativeSeparators(m_root)}},Caller::Ui);
    connect(call,&ToolCall::logMessage,this,[this](LogLevel,const QString& message){m_status->setText(message.section('\n',0,0));});
    connect(call,&ToolCall::finished,this,[this](const ToolResult& result){
        setBusy(false);
        if(result.ok) {accept();return;}
        // The pack exists: it can be prepared again from Blender Processing.
        showError(QStringLiteral("The pack was created, but the preparation failed: %1").arg(result.error));
        for(QWidget* widget:std::initializer_list<QWidget*>{m_number,m_name,m_category,m_folder,m_browse,m_create,m_prepare})widget->setEnabled(false);
        m_close->setText("Close");
    });
}
}
