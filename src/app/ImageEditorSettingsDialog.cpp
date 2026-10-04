#include "ImageEditorSettingsDialog.h"
#include "ImageViewerModal.h"
#include <QImageReader>
#include <QIcon>
#include <QPixmap>
#include <QTabWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
namespace UI {
QWidget* ImageEditorSettingsDialog::imageList(const QString& title,const std::vector<std::string>& images,bool checked,QListWidget** target) {
    auto* page=new QWidget(this);auto* layout=new QVBoxLayout(page);
    auto* list=new QListWidget(page);*target=list;list->setSelectionMode(QAbstractItemView::ExtendedSelection);list->setDragDropMode(QAbstractItemView::InternalMove);list->setDefaultDropAction(Qt::MoveAction);layout->addWidget(list,1);
    auto add=[list,checked](const QString& path,bool selected) {
        auto* item=new QListWidgetItem(QFileInfo(path).fileName(),list);item->setData(Qt::UserRole,path);item->setToolTip(path);
        if(checked)item->setCheckState(selected?Qt::Checked:Qt::Unchecked);
    };
    for(int i=0;i<int(images.size());++i)add(QString::fromStdString(images[i]),!checked || m_node->isEditorInputChecked(i));
    auto* row=new QHBoxLayout();auto* browse=new QPushButton("Add images",page);auto* remove=new QPushButton("Remove selected",page);
    auto* up=new QPushButton("Move up",page);auto* down=new QPushButton("Move down",page);
    connect(up,&QPushButton::clicked,this,[list]{const int row=list->currentRow();if(row>0){auto* item=list->takeItem(row);list->insertItem(row-1,item);list->setCurrentItem(item);}});
    connect(down,&QPushButton::clicked,this,[list]{const int row=list->currentRow();if(row>=0 && row+1<list->count()){auto* item=list->takeItem(row);list->insertItem(row+1,item);list->setCurrentItem(item);}});
    row->addWidget(browse);row->addWidget(remove);row->addWidget(up);row->addWidget(down);row->addStretch();layout->addLayout(row);
    connect(browse,&QPushButton::clicked,this,[this,title,add]{for(const auto& file:QFileDialog::getOpenFileNames(this,title,{},"Images (*.png *.jpg *.jpeg *.webp *.bmp)"))add(file,true);});
    connect(remove,&QPushButton::clicked,this,[list]{for(auto* item:list->selectedItems())delete item;});
    return page;
}
ImageEditorSettingsDialog::ImageEditorSettingsDialog(std::shared_ptr<Canvas::NodeEntity> node,QWidget* parent,std::function<bool(const Commands::EditorSettingsState&)> commit):QDialog(parent),m_node(std::make_shared<Canvas::NodeEntity>(*node)),m_liveNode(std::move(node)),m_commit(std::move(commit)) {
    setWindowTitle("AI Image Editor — Inputs, Frames & Settings");resize(850,650);
    setStyleSheet("QDialog,QWidget{background:#18202e;color:#e2e8f0;} QLineEdit,QPlainTextEdit,QComboBox,QSpinBox,QListWidget,QTableWidget{background:#101722;color:#e2e8f0;border:1px solid #334155;padding:5px;} QPushButton{background:#334155;color:white;padding:7px;border-radius:4px;} QPushButton:hover{background:#0d9488;} QTabBar::tab{padding:8px;background:#253043;} QTabBar::tab:selected{background:#0d9488;} QHeaderView::section{background:#334155;padding:6px;}");
    auto* root=new QVBoxLayout(this);auto* tabs=new QTabWidget(this);root->addWidget(tabs,1);
    auto inputsA=m_node->getEditorInputImages();if(inputsA.empty() && !m_node->getImagePathA().empty())inputsA.push_back(m_node->getImagePathA());
    auto inputsB=m_node->getEditorInputImagesB();if(inputsB.empty() && !m_node->getImagePathB().empty())inputsB.push_back(m_node->getImagePathB());
    tabs->addTab(imageList("Input A",inputsA,true,&m_inputA),"Input A");tabs->addTab(imageList("Input B / References",inputsB,false,&m_inputB),"Input B");
    auto* results=new QListWidget(tabs);results->setIconSize(QSize(128,96));
    const auto& outputs=m_node->getEditorOutputImages();
    for(int i=0;i<int(outputs.size());++i) if(!outputs[i].empty()) {
        const auto path=QString::fromStdString(outputs[i]);
        auto* item=new QListWidgetItem(QString("Frame %1 — %2").arg(i+1).arg(QFileInfo(path).fileName()),results);
        item->setData(Qt::UserRole,path);item->setToolTip(path);
        QImageReader reader(path);if(reader.size().isValid())reader.setScaledSize(reader.size().scaled(128,96,Qt::KeepAspectRatio));
        item->setIcon(QIcon(QPixmap::fromImage(reader.read())));
    }
    connect(results,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){auto* viewer=new ImageViewerModal(item->data(Qt::UserRole).toString(),this);viewer->setAttribute(Qt::WA_DeleteOnClose);viewer->show();});
    tabs->addTab(results,"All output frames");
    auto* settings=new QWidget(tabs);auto* form=new QFormLayout(settings);
    m_title=new QLineEdit(QString::fromStdString(m_node->getTitle()),settings);form->addRow("Title",m_title);
    m_prompt=new QPlainTextEdit(QString::fromStdString(m_node->getContentText()),settings);m_prompt->setMaximumHeight(90);form->addRow("Prompt",m_prompt);
    auto combo=[&](QString label,QStringList values,QString current){auto* c=new QComboBox(settings);c->addItems(values);if(c->findText(current)<0)c->addItem(current);c->setCurrentText(current);form->addRow(label,c);return c;};
    m_model=combo("Model",{"gemini-3-pro-image-preview","gemini-3.1-flash-image","gemini-2.5-flash-image"},QString::fromStdString(m_node->getModel()));
    m_ratio=combo("Aspect ratio",{"Auto","1:1","16:9","9:16","4:3","3:4","21:9"},QString::fromStdString(m_node->getAspectRatio()));
    m_resolution=combo("Resolution",{"1K","2K","4K"},QString::fromStdString(m_node->getResolution()));
    auto check=[&](QString label,bool value){auto* c=new QCheckBox(label,settings);c->setChecked(value);form->addRow(c);return c;};
    m_batch=check("Batch API (deferred remote generation)",m_node->isBatchApiMode());
    m_fit=check("Fit input images to aspect ratio with white borders",m_node->getProperty("enable_aspect_ratio","0")=="1");
    m_outpaint=check("Outpainting",m_node->getProperty("enable_outpainting",m_node->getProperty("outpaint","false"))=="1" || m_node->getProperty("outpaint","false")=="true");
    m_outpaintTemplate=new QLineEdit(QString::fromStdString(m_node->getProperty("outpainting_prompt","{main_prompt}. Fill white areas to expand the original scene.")),settings);form->addRow("Outpainting prompt",m_outpaintTemplate);
    m_crop=check("Auto crop landscape output to 16:9",m_node->getProperty("auto_crop_169","0")=="1");
    m_autoSave=check("Automatically export PNG images",m_node->isAutoDownload());
    m_zip=check("Download selected frames as ZIP",m_node->getProperty("editor_create_zip","0")=="1");
    m_mask=new QLineEdit(QString::fromStdString(m_node->getProperty("editor_mask_path","")),settings);form->addRow("Mask file (empty = no mask)",m_mask);
    tabs->addTab(settings,"Generation");
    auto* sequence=new QWidget(tabs);auto* sequenceLayout=new QVBoxLayout(sequence);
    m_sequence=new QCheckBox("Sequence Mode",sequence);m_sequence->setChecked(m_node->isSequenceMode());sequenceLayout->addWidget(m_sequence);
    m_combine=new QCheckBox("Sequential Image Combination (A frame + all B references)",sequence);m_combine->setChecked(m_node->isSequentialCombinationMode());sequenceLayout->addWidget(m_combine);
    m_framePrompt=new QCheckBox("Sequential Prompt Combination",sequence);m_framePrompt->setChecked(m_node->isSequentialPromptMode());sequenceLayout->addWidget(m_framePrompt);
    m_editPrompt=new QCheckBox("Sequential Editing with Prompts (B references + frame prompt)",sequence);m_editPrompt->setChecked(m_node->isSequentialEditingWithPrompts());sequenceLayout->addWidget(m_editPrompt);
    connect(m_editPrompt,&QCheckBox::toggled,this,[this](bool value){if(value){m_combine->setChecked(false);m_framePrompt->setChecked(true);}});
    connect(m_combine,&QCheckBox::toggled,this,[this](bool value){if(value)m_editPrompt->setChecked(false);});
    auto* range=new QHBoxLayout();
    auto spin=[&](int value){auto* s=new QSpinBox(sequence);s->setRange(1,64);s->setValue(value);range->addWidget(s);return s;};
    range->addWidget(new QLabel("Frames",sequence));m_count=spin(m_node->getSequenceFrameCount());
    range->addWidget(new QLabel("From",sequence));m_start=spin(m_node->getEditorRangeStart());range->addWidget(new QLabel("To",sequence));m_end=spin(m_node->getEditorRangeEnd());sequenceLayout->addLayout(range);
    m_prompts=new QTableWidget(64,3,sequence);m_prompts->setHorizontalHeaderLabels({"Generate","Frame","Local prompt (upstream prompt takes priority)"});m_prompts->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    const auto prompts=QJsonDocument::fromJson(QString::fromStdString(m_node->getProperty("editor_frame_prompts","{}")).toUtf8()).object();
    for(int i=0;i<64;++i) {
        auto* selected=new QTableWidgetItem();selected->setCheckState(m_node->isEditorOutputChecked(i)?Qt::Checked:Qt::Unchecked);m_prompts->setItem(i,0,selected);
        auto* number=new QTableWidgetItem(QString::number(i+1));number->setFlags(number->flags()&~Qt::ItemIsEditable);m_prompts->setItem(i,1,number);
        m_prompts->setItem(i,2,new QTableWidgetItem(prompts[QString::number(i)].toString()));
        m_prompts->setRowHidden(i,i>=m_count->value());
    }
    connect(m_count,&QSpinBox::valueChanged,this,[this](int n){for(int i=0;i<64;++i)m_prompts->setRowHidden(i,i>=n);});
    sequenceLayout->addWidget(m_prompts,1);tabs->addTab(sequence,"Frames & Prompts");
    auto* buttons=new QHBoxLayout();buttons->addStretch();auto* cancel=new QPushButton("Cancel",this);auto* applyButton=new QPushButton("Apply",this);buttons->addWidget(cancel);buttons->addWidget(applyButton);root->addLayout(buttons);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);connect(applyButton,&QPushButton::clicked,this,[this]{apply();});
}
void ImageEditorSettingsDialog::apply() {
    if(m_liveNode->isGenerating()) {QMessageBox::information(this,"Generation active","Stop this node before changing generation settings.");return;}
    if(m_start->value()>m_end->value()) {QMessageBox::warning(this,"Invalid range","The first frame must not be after the last frame.");return;}
    std::vector<std::string> a,b;
    for(int i=0;i<m_inputA->count();++i){a.push_back(m_inputA->item(i)->data(Qt::UserRole).toString().toStdString());m_node->setEditorInputChecked(i,m_inputA->item(i)->checkState()==Qt::Checked);}
    for(int i=0;i<m_inputB->count();++i)b.push_back(m_inputB->item(i)->data(Qt::UserRole).toString().toStdString());
    m_node->setEditorInputImages(a);m_node->setEditorInputImagesB(b);m_node->setImagePathA(a.empty()?"":a.front());m_node->setImagePathB(b.empty()?"":b.front());
    m_node->setTitle(m_title->text().toStdString());m_node->setContentText(m_prompt->toPlainText().toStdString());m_node->setModel(m_model->currentText().toStdString());m_node->setAspectRatio(m_ratio->currentText().toStdString());m_node->setResolution(m_resolution->currentText().toStdString());
    m_node->setSequenceMode(m_sequence->isChecked());m_node->setSequentialCombinationMode(m_sequence->isChecked() && m_combine->isChecked());m_node->setSequentialPromptMode(m_sequence->isChecked() && m_framePrompt->isChecked());m_node->setSequentialEditingWithPrompts(m_sequence->isChecked() && m_editPrompt->isChecked());
    m_node->setSequenceFrameCount(m_count->value());m_node->setEditorRangeStart(m_start->value());m_node->setEditorRangeEnd(m_end->value());m_node->setBatchApiMode(m_batch->isChecked());m_node->setAutoDownload(m_autoSave->isChecked());
    m_node->setProperty("enable_aspect_ratio",m_fit->isChecked()?"1":"0");m_node->setProperty("enable_outpainting",m_outpaint->isChecked()?"1":"0");m_node->setProperty("outpaint",m_outpaint->isChecked()?"true":"false");m_node->setProperty("auto_crop_169",m_crop->isChecked()?"1":"0");m_node->setProperty("outpainting_prompt",m_outpaintTemplate->text().toStdString());const auto oldMask=m_node->getProperty("editor_mask_path","");m_node->setProperty("editor_mask_path",m_mask->text().toStdString());
    if(oldMask!=m_mask->text().toStdString())m_node->setProperty("editor_mask_source","");
    else {
        const auto source=m_node->getProperty("editor_mask_source","");
        if(!source.empty()) {
            const auto found=std::find(a.begin(),a.end(),source);
            if(found!=a.end())m_node->setProperty("editor_mask_frame",std::to_string(std::distance(a.begin(),found)));
            else m_node->setProperty("editor_mask_path","");
        }
    }
    QJsonObject prompts;for(int i=0;i<64;++i){m_node->setEditorOutputChecked(i,m_prompts->item(i,0)->checkState()==Qt::Checked);const auto text=m_prompts->item(i,2)->text();if(!text.trimmed().isEmpty())prompts[QString::number(i)]=text;}
    m_node->setProperty("editor_frame_prompts",QJsonDocument(prompts).toJson(QJsonDocument::Compact).toStdString());m_node->setProperty("editor_create_zip",m_zip->isChecked()?"1":"0");
    const auto state=Commands::EditorSettingsState::capture(*m_node);
    if(m_commit) {if(!m_commit(state)){QMessageBox::warning(this,"Node unavailable","The node changed or its canvas is no longer active. Reopen its settings.");return;}}
    else state.apply(*m_liveNode);
    accept();
}
}
