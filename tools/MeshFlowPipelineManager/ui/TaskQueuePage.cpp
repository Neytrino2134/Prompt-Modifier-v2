#include "TaskQueuePage.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "core/ToolDispatcher.h"
#include "modules/BlenderProcessing/RetopoBridge.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include "modules/Queue/TaskQueue.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
QPushButton* button(const QString& text,QWidget* parent) {
    auto* b=new QPushButton(text,parent);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    return b;
}
}

TaskQueuePage::TaskQueuePage(Queue::TaskQueue& queue,ToolDispatcher& dispatcher,QWidget* parent):QWidget(parent),m_queue(queue),m_dispatcher(dispatcher) {
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    layout->addWidget(makePageHeader("play","Task Queue","Production of several packs, one stage after another, from Blender to the Fab draft.",&m_chip));
    auto* body=new QWidget(this);
    auto* column=new QVBoxLayout(body);
    column->setContentsMargins(18,16,18,16);
    column->setSpacing(12);

    auto* setup=new QHBoxLayout;
    setup->setSpacing(12);
    auto* packBox=new QGroupBox("1 · Packs",body);
    auto* packLayout=new QVBoxLayout(packBox);
    m_packs=new QListWidget(packBox);
    m_packs->setSelectionMode(QAbstractItemView::NoSelection);
    m_packs->setMinimumHeight(190);
    packLayout->addWidget(m_packs);
    auto* packButtons=new QHBoxLayout;
    auto* all=button("All",packBox);
    auto* none=button("None",packBox);
    packButtons->addWidget(all);
    packButtons->addWidget(none);
    packButtons->addStretch(1);
    packLayout->addLayout(packButtons);
    setup->addWidget(packBox,3);

    auto* stageBox=new QGroupBox("2 · Stages",body);
    auto* stageLayout=new QVBoxLayout(stageBox);
    auto* grid=new QGridLayout;
    const QSettings settings;
    const QStringList saved=settings.value("queue/stages",QStringList{"prepare","blender","unreal","uefn","package"}).toStringList();
    const QHash<QString,QString> tips={
        {"prepare","Move sources to !SourceFiles and create the working blend (fresh packs only)"},
        {"blender","AI Retopo Toolkit Phase 1 + 2 (ZBrush with the Unreal + ZBrush preset)"},
        {"unreal","UE 5.8 project, renders and ZIP (Unreal Editor must be open)"},
        {"uefn","UEFN Source (UEFN must be open with the hub; the hub is cleared)"},
        {"package","Build and check the Output archives"},
        {"media","Waits for your Photoshop gallery"},
        {"listing","Waits until the listing text is saved"},
        {"draft","Creates and fills the Fab draft (never submits for review)"}};
    int i=0;
    for(const auto& id:Queue::queueStages()) {
        auto* box=new QCheckBox(Projects::stageTitle(id)+(id==QLatin1String("media") || id==QLatin1String("listing")?QStringLiteral(" (manual)"):QString()),stageBox);
        box->setChecked(saved.contains(id));
        box->setToolTip(tips.value(id));
        grid->addWidget(box,i/2,i%2);
        m_stages.insert(id,box);
        ++i;
    }
    stageLayout->addLayout(grid);
    auto* form=new QFormLayout;
    m_preset=new QComboBox(stageBox);
    m_preset->addItem("Unreal Export","UNREAL");
    m_preset->addItem("Unreal Export + ZBrush","UNREAL_ZBRUSH");
    form->addRow("Blender preset",m_preset);
    m_lod=new QComboBox(stageBox);
    for(const auto* lod:{"simple","standard","detailed","complex","custom"}) {
        QString title=QString::fromLatin1(lod);
        title[0]=title[0].toUpper();
        m_lod->addItem(title,QString::fromLatin1(lod));
    }
    form->addRow("LOD preset",m_lod);
    m_close=new QCheckBox("Close Blender after each finished pack",stageBox);
    form->addRow(m_close);
    stageLayout->addLayout(form);
    stageLayout->addStretch(1);
    m_add=button("3 · Add Checked Packs to Queue",stageBox);
    stageLayout->addWidget(m_add);
    setup->addWidget(stageBox,2);
    column->addLayout(setup);

    const auto options=m_queue.options();
    auto effective=Blender::PipelineOptions::load().toJson();
    for(auto it=options.blender.begin();it!=options.blender.end();++it)effective.insert(it.key(),it.value());
    const auto blender=Blender::PipelineOptions::fromJson(effective);
    m_preset->setCurrentIndex(qMax(0,m_preset->findData(blender.preset)));
    m_lod->setCurrentIndex(qMax(0,m_lod->findData(blender.lodPreset)));
    m_close->setChecked(options.closeBlender);

    auto* queueBox=new QGroupBox("Queue",body);
    auto* queueLayout=new QVBoxLayout(queueBox);
    auto* controls=new QHBoxLayout;
    m_start=button("Start",queueBox);
    m_pause=button("Pause",queueBox);
    m_stop=button("Stop",queueBox);
    m_retry=button("Retry / Resume",queueBox);
    m_up=button("Up",queueBox);
    m_down=button("Down",queueBox);
    m_remove=button("Remove",queueBox);
    m_clear=button("Clear Finished",queueBox);
    for(auto* b:{m_start,m_pause,m_stop,m_retry,m_up,m_down,m_remove,m_clear})controls->addWidget(b);
    controls->addStretch(1);
    queueLayout->addLayout(controls);
    QStringList headers{"Pack"};
    for(const auto& id:Queue::queueStages())headers<<Projects::stageTitle(id);
    headers<<"Now";
    m_table=new QTableWidget(0,int(headers.size()),queueBox);
    m_table->setHorizontalHeaderLabels(headers);
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(headers.size()-1,QHeaderView::Stretch);
    m_table->setMinimumHeight(220);
    queueLayout->addWidget(m_table);
    queueLayout->addWidget(makeMutedLabel("✓ done  ▶ running  ⏸ waiting for you  ✕ failed  ○ pending  ■ cancelled. "
                                          "A waiting or failed pack is passed over; Retry continues it.",queueBox));
    m_log=new QPlainTextEdit(queueBox);
    m_log->setObjectName("log");
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(500);
    m_log->setFixedHeight(130);
    queueLayout->addWidget(m_log);
    column->addWidget(queueBox);
    column->addStretch(1);
    layout->addWidget(body,1);

    connect(all,&QPushButton::clicked,this,[this]{for(int r=0;r<m_packs->count();++r)m_packs->item(r)->setCheckState(Qt::Checked);});
    connect(none,&QPushButton::clicked,this,[this]{for(int r=0;r<m_packs->count();++r)m_packs->item(r)->setCheckState(Qt::Unchecked);});
    connect(m_packs,&QListWidget::itemChanged,this,[this](QListWidgetItem* item){
        const QString root=item->data(Qt::UserRole).toString();
        m_checked.removeAll(root);
        if(item->checkState()==Qt::Checked)m_checked<<root;
        m_add->setEnabled(!m_checked.isEmpty());
    });
    connect(m_add,&QPushButton::clicked,this,&TaskQueuePage::addChecked);
    for(auto* combo:{m_preset,m_lod})connect(combo,&QComboBox::currentIndexChanged,this,&TaskQueuePage::applyOptions);
    connect(m_close,&QCheckBox::toggled,this,&TaskQueuePage::applyOptions);
    connect(m_start,&QPushButton::clicked,this,&TaskQueuePage::startQueue);
    connect(m_pause,&QPushButton::clicked,this,[this]{m_queue.pause();});
    connect(m_stop,&QPushButton::clicked,this,[this]{
        if(QMessageBox::question(this,"Task Queue","Stop the queue and cancel the current step?")==QMessageBox::Yes)m_queue.stop();
    });
    connect(m_retry,&QPushButton::clicked,this,[this]{if(selectedRow()>=0)m_queue.retry(selectedRow());});
    connect(m_remove,&QPushButton::clicked,this,[this]{if(selectedRow()>=0)m_queue.remove(selectedRow());});
    const auto shift=[this](int delta){
        const int row=selectedRow();
        if(row<0)return;
        m_queue.move(row,delta);
        m_table->selectRow(qBound(0,row+delta,m_table->rowCount()-1));
    };
    connect(m_up,&QPushButton::clicked,this,[shift]{shift(-1);});
    connect(m_down,&QPushButton::clicked,this,[shift]{shift(1);});
    connect(m_clear,&QPushButton::clicked,this,[this]{m_queue.clearFinished();});
    connect(m_table,&QTableWidget::itemSelectionChanged,this,&TaskQueuePage::refresh);
    connect(&m_queue,&Queue::TaskQueue::changed,this,&TaskQueuePage::refresh);
    connect(&m_queue,&Queue::TaskQueue::log,this,[this](LogLevel level,const QString& message){
        const QString color=level==LogLevel::Error?QStringLiteral("#f0687a"):level==LogLevel::Warning?QStringLiteral("#f5b84b"):QStringLiteral("#d6e4f5");
        m_log->appendHtml(QStringLiteral("<span style='color:%1'>%2  %3</span>").arg(color,QDateTime::currentDateTime().toString("HH:mm:ss"),message.toHtmlEscaped()));
    });
    connect(&m_dispatcher,&ToolDispatcher::callFinished,this,[this](const QString& tool,const ToolResult& result){
        if(result.ok && (tool==QLatin1String("projects.scan") || tool==QLatin1String("projects.set_state") || tool==QLatin1String("service.delete_pack") || tool==QLatin1String("service.restore_pack")))reloadPacks();
    });
    reloadPacks();
    refresh();
}

void TaskQueuePage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(Projects::ProjectStore().packs().isEmpty())m_dispatcher.invokeAsync("projects.scan",{},Caller::Ui);
    else reloadPacks();
}

void TaskQueuePage::reloadPacks() {
    const QSignalBlocker blocker(m_packs);
    m_packs->clear();
    for(const auto& value:Projects::ProjectStore().packs()) {
        const auto pack=value.toObject();
        if(pack.value("missing").toBool())continue;
        const QString root=pack.value("root").toString();
        const auto stages=pack.value("stages").toObject();
        QString next;
        for(const auto& id:Queue::queueStages())
            if(stages.value(id).toObject().value("state").toString()!=QLatin1String("done")) {next=Projects::stageTitle(id);break;}
        const QString status=Projects::publicationTitle(pack.value("publication").toObject().value("status").toString());
        auto* item=new QListWidgetItem(QStringLiteral("%1   ·   %2%3").arg(pack.value("pack").toString(),status,
                                                                          next.isEmpty()?QString():QStringLiteral("   ·   next: ")+next),m_packs);
        item->setData(Qt::UserRole,root);
        item->setFlags(item->flags()|Qt::ItemIsUserCheckable);
        item->setCheckState(m_checked.contains(root)?Qt::Checked:Qt::Unchecked);
    }
    m_add->setEnabled(!m_checked.isEmpty());
}

void TaskQueuePage::addPacks(const QStringList& packRoots) {
    for(const auto& root:packRoots)if(!m_checked.contains(root))m_checked<<root;
    reloadPacks();
}

void TaskQueuePage::applyOptions() {
    auto options=m_queue.options();
    // Only what this page chooses; the rest follows Blender Processing.
    options.blender.insert("preset",m_preset->currentData().toString());
    options.blender.insert("lod_preset",m_lod->currentData().toString());
    options.closeBlender=m_close->isChecked();
    m_queue.setOptions(options);
}

void TaskQueuePage::addChecked() {
    QStringList stages;
    for(const auto& id:Queue::queueStages())if(m_stages.value(id)->isChecked())stages<<id;
    if(stages.isEmpty()) {QMessageBox::information(this,"Task Queue","Check at least one stage.");return;}
    QSettings().setValue("queue/stages",stages);
    applyOptions();
    m_queue.add(m_checked,stages);
    m_checked.clear();
    reloadPacks();
}

void TaskQueuePage::startQueue() {
    // Stages that act outside the pack folders are confirmed before the queue runs unattended.
    QStringList effects;
    QStringList uefn,fab,prepare;
    for(const auto& item:m_queue.items())for(const auto& step:item.steps) {
        if(step.status!=Queue::StepStatus::Pending)continue;
        const QString name=QFileInfo(item.packRoot).fileName();
        if(step.stage==QLatin1String("uefn"))uefn<<name;
        if(step.stage==QLatin1String("draft"))fab<<name;
        if(step.stage==QLatin1String("prepare"))prepare<<name;
    }
    if(!prepare.isEmpty())effects<<QStringLiteral("Prepare moves the source folders of fresh packs into !SourceFiles: %1.").arg(prepare.join(", "));
    if(!uefn.isEmpty())effects<<QStringLiteral("UEFN export clears the temporary UEFN hub before each pack (backup first): %1.").arg(uefn.join(", "));
    if(!fab.isEmpty())effects<<QStringLiteral("Fab: creates or fills drafts for %1. Nothing is submitted for review. Keep Chrome and the "
                                              "side panel open.").arg(fab.join(", "));
    if(!effects.isEmpty() && QMessageBox::question(this,"Start the queue",effects.join("\n\n")+QStringLiteral("\n\nStart?"))!=QMessageBox::Yes)return;
    m_queue.start();
}

int TaskQueuePage::selectedRow() const {
    const auto rows=m_table->selectionModel()?m_table->selectionModel()->selectedRows():QModelIndexList();
    return rows.isEmpty()?-1:rows.first().row();
}

void TaskQueuePage::refresh() {
    const auto& items=m_queue.items();
    const int selected=selectedRow();
    {
        const QSignalBlocker blocker(m_table);
        m_table->setRowCount(int(items.size()));
        const auto stages=Queue::queueStages();
        for(int r=0;r<items.size();++r) {
            const auto& item=items.at(r);
            const auto set=[this,r](int c,const QString& text,const QColor& color,const QString& tip,bool centre) {
                auto* cell=m_table->item(r,c);
                if(!cell) {cell=new QTableWidgetItem;m_table->setItem(r,c,cell);}
                cell->setText(text);
                cell->setToolTip(tip);
                cell->setForeground(color);
                cell->setTextAlignment(centre?Qt::Alignment(Qt::AlignCenter):Qt::AlignLeft|Qt::AlignVCenter);
            };
            set(0,QFileInfo(item.packRoot).fileName(),Theme::text,QDir::toNativeSeparators(item.packRoot),false);
            for(int s=0;s<stages.size();++s) {
                const Queue::Step* step=nullptr;
                for(const auto& candidate:item.steps)if(candidate.stage==stages.at(s))step=&candidate;
                if(!step) {set(s+1,{},Theme::idle,{},true);continue;}
                QString mark=QStringLiteral("○");
                QColor color=Theme::idle;
                switch(step->status) {
                case Queue::StepStatus::Done:mark=QStringLiteral("✓");color=Theme::ok;break;
                case Queue::StepStatus::Running:mark=QStringLiteral("▶");color=Theme::accent;break;
                case Queue::StepStatus::Waiting:mark=QStringLiteral("⏸");color=Theme::warning;break;
                case Queue::StepStatus::Failed:mark=QStringLiteral("✕");color=Theme::error;break;
                case Queue::StepStatus::Cancelled:mark=QStringLiteral("■");color=Theme::warning;break;
                default:break;
                }
                QStringList tip{Queue::statusName(step->status)};
                if(!step->message.isEmpty())tip<<step->message;
                if(step->seconds>=0)tip<<Projects::durationText(step->seconds);
                set(s+1,mark,color,tip.join('\n'),true);
            }
            const auto* current=item.current();
            set(int(stages.size())+1,current?QStringLiteral("%1: %2").arg(Projects::stageTitle(current->stage),
                    current->message.isEmpty()?Queue::statusName(current->status):current->message):QStringLiteral("Finished"),
                Theme::muted,current?current->message:QString(),false);
        }
    }
    const bool running=m_queue.isRunning();
    const int row=selectedRow()>=0?selectedRow():selected;
    const bool picked=row>=0 && row<items.size();
    const bool active=picked && row==m_queue.activeItem();
    bool pending=false,finished=false;
    for(const auto& item:items) {
        finished=finished || item.finished();
        pending=pending || (item.current() && item.current()->status==Queue::StepStatus::Pending);
    }
    m_start->setEnabled(!running && pending);
    m_pause->setEnabled(running);
    m_stop->setEnabled(running);
    m_retry->setEnabled(picked && !active && !items.at(row).finished() && items.at(row).current()->status!=Queue::StepStatus::Pending);
    m_remove->setEnabled(picked && !active);
    m_up->setEnabled(picked && row>0);
    m_down->setEnabled(picked && row+1<items.size());
    m_clear->setEnabled(finished);
    setChip(m_chip,running?(m_queue.isBusy()?QStringLiteral("Working"):QStringLiteral("Running"))
                   :items.isEmpty()?QStringLiteral("Empty"):QStringLiteral("%1 in queue").arg(items.size()),
            running?ChipState::Busy:items.isEmpty()?ChipState::Idle:ChipState::Ready);
}
}
