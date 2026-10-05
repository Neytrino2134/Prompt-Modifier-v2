#include "TaskQueueModal.h"
#include <QHeaderView>
#include <QDateTime>
#include <QSpinBox>
#include "../services/GenerationQueue.h"
#include "../services/BatchImageService.h"

namespace UI {

TaskQueueModal::TaskQueueModal(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("AI Generation Task Queue");
    setMinimumSize(800, 480);
    resize(860, 520);
    setModal(true);

    setupUi();
    refreshTasks();

    connect(&m_refreshTimer, &QTimer::timeout, this, &TaskQueueModal::refreshTasks);
    connect(&Services::GenerationQueue::instance(), &Services::GenerationQueue::changed, this, &TaskQueueModal::refreshTasks);
    connect(&Services::BatchImageService::instance(), &Services::BatchImageService::changed, this, &TaskQueueModal::refreshTasks);
}

void TaskQueueModal::setupUi() {
    setStyleSheet(
        "QDialog {"
        "  background-color: #12151c;"
        "  color: #e2e8f0;"
        "}"
        "QTableWidget {"
        "  background-color: #161a23;"
        "  color: #f1f5f9;"
        "  border: 1px solid #283040;"
        "  border-radius: 6px;"
        "  gridline-color: #1e2536;"
        "  selection-background-color: #0369a1;"
        "  font-size: 12px;"
        "}"
        "QHeaderView::section {"
        "  background-color: #1a1f2b;"
        "  color: #94a3b8;"
        "  padding: 8px 10px;"
        "  border: none;"
        "  border-bottom: 1px solid #334155;"
        "  font-weight: 600;"
        "  font-size: 11px;"
        "}"
        "QPushButton {"
        "  background-color: #334155;"
        "  color: #cbd5e1;"
        "  border: none;"
        "  border-radius: 6px;"
        "  padding: 8px 16px;"
        "  font-size: 12px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #475569;"
        "}"
        "QPushButton#cancelBtn {"
        "  background-color: #dc2626;"
        "  color: #ffffff;"
        "}"
        "QPushButton#cancelBtn:hover {"
        "  background-color: #ef4444;"
        "}"
    );

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 18, 18, 18);
    rootLayout->setSpacing(14);

    // Header Title and Status Summary
    auto* topRow = new QHBoxLayout();
    auto* titleLbl = new QLabel("Active Background AI Generation Tasks", this);
    titleLbl->setStyleSheet("font-size: 16px; font-weight: bold; color: #38bdf8;");
    topRow->addWidget(titleLbl);

        topRow->addStretch();
    topRow->addWidget(new QLabel("Parallel tasks:", this));
    auto* concurrency = new QSpinBox(this);
    concurrency->setRange(1, 8);
    concurrency->setValue(Services::GenerationQueue::instance().concurrency());
    connect(concurrency, &QSpinBox::valueChanged, this, [](int value) { Services::GenerationQueue::instance().setConcurrency(value); });
    topRow->addWidget(concurrency);

    m_statusSummaryLabel = new QLabel("Queue: Idle (0 active)", this);
    m_statusSummaryLabel->setStyleSheet("color: #94a3b8; font-size: 12px; font-weight: 600;");
    topRow->addWidget(m_statusSummaryLabel);

    rootLayout->addLayout(topRow);

    // Table
    m_tableWidget = new QTableWidget(this);
    m_tableWidget->setColumnCount(6);
    m_tableWidget->setHorizontalHeaderLabels({"Task ID", "Node / Model", "Task Type", "Prompt / Parameters", "Status", "Timestamp"});
    m_tableWidget->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_tableWidget->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_tableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tableWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableWidget->verticalHeader()->setVisible(false);

    m_tabs=new QTabWidget(this);
    m_tabs->addTab(m_tableWidget,"Task Queue");
    m_batchTable=new QTableWidget(this);
    m_batchTable->setColumnCount(6);
    m_batchTable->setHorizontalHeaderLabels({"Job ID","Node / Model","Frames","State","Error","Remote ID"});
    m_batchTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_batchTable->horizontalHeader()->setSectionResizeMode(4,QHeaderView::Stretch);
    m_batchTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_batchTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tabs->addTab(m_batchTable,"Batch Jobs");
    rootLayout->addWidget(m_tabs,1);

    // Bottom Action Buttons
    auto* bottomRow = new QHBoxLayout();

    m_clearFinishedBtn = new QPushButton("Clear Completed", this);
    connect(m_clearFinishedBtn, &QPushButton::clicked, this, &TaskQueueModal::onClearFinished);
    bottomRow->addWidget(m_clearFinishedBtn);

    m_cancelBtn = new QPushButton("Cancel Selected Task", this);
    m_cancelBtn->setObjectName("cancelBtn");
    connect(m_cancelBtn, &QPushButton::clicked, this, &TaskQueueModal::onCancelSelected);
    bottomRow->addWidget(m_cancelBtn);

    bottomRow->addStretch();
    auto* refresh=new QPushButton("Refresh Batch Status",this);
    connect(refresh,&QPushButton::clicked,this,[]{Services::BatchImageService::instance().refresh();});
    bottomRow->addWidget(refresh);

    m_closeBtn = new QPushButton("Close", this);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomRow->addWidget(m_closeBtn);

    rootLayout->addLayout(bottomRow);
}

void TaskQueueModal::refreshTasks() {
    const auto& tasks = Services::GenerationQueue::instance().tasks();
    QString selected;
    if(auto* item=m_tableWidget->item(m_tableWidget->currentRow(),0)) selected=item->data(Qt::UserRole).toString();
    m_tableWidget->setRowCount(int(tasks.size()));
    int running=0,queued=0,finished=0;
    for(int r=0;r<tasks.size();++r) {
        const auto& t=tasks[r];
        if(t.state==Services::TaskState::Running || t.state==Services::TaskState::Cancelling) ++running;
        else if(t.state==Services::TaskState::Queued) ++queued;
        else ++finished;
        QStringList values{t.id.left(8), t.node.isEmpty()?t.model:t.node+" / "+t.model, t.kind,
            t.prompt, Services::GenerationQueue::stateName(t.state), t.created.toLocalTime().toString("MM-dd HH:mm:ss")};
        for(int col=0;col<values.size();++col) {
            auto* item=new QTableWidgetItem(values[col]);
            item->setToolTip(QString("%1\nProvider: %2\nOrigin: %3\nFrame: %4\nOriginal outputs: %5").arg(col==4?t.error:values[col],t.provider,t.owner).arg(t.frame+1).arg(t.outputs.size()));
            if(col==0) item->setData(Qt::UserRole,t.id);
            if(col==4) item->setForeground(t.state==Services::TaskState::Completed?QColor("#34d399"):
                (t.state==Services::TaskState::Failed?QColor("#f87171"):QColor("#94a3b8")));
            m_tableWidget->setItem(r,col,item);
        }
        if(t.id==selected) m_tableWidget->selectRow(r);
    }
    m_statusSummaryLabel->setText(QString("%1 running / %2 queued / %3 finished").arg(running).arg(queued).arg(finished));
    const auto& jobs=Services::BatchImageService::instance().jobs();
    QString batchSelected;
    if(auto* item=m_batchTable->item(m_batchTable->currentRow(),0)) batchSelected=item->data(Qt::UserRole).toString();
    m_batchTable->setRowCount(int(jobs.size()));
    for(int r=0;r<jobs.size();++r) {
        const auto& j=jobs[r];
        int completed=0,failed=0;QStringList frameDetails;
        for(const auto& frame:j.items) {
            if(!frame.output.isEmpty())++completed;else if(!frame.error.isEmpty())++failed;
            if(!frame.error.isEmpty())frameDetails<<QString("Frame %1: %2").arg(frame.frame+1).arg(frame.error);
        }
        const QString progress=QString("%1 / %2 ready%3").arg(completed).arg(j.items.size()).arg(failed?QString("; %1 failed").arg(failed):QString{});
        QStringList values{j.id.left(8),j.title,progress,j.state,j.error,j.remoteName};
        for(int c=0;c<values.size();++c) { auto* item=new QTableWidgetItem(values[c]);item->setToolTip(c==2 && !frameDetails.isEmpty()?frameDetails.join("\n"):values[c]);item->setData(Qt::UserRole,j.id);m_batchTable->setItem(r,c,item); }
        if(j.id==batchSelected) m_batchTable->selectRow(r);
    }
}
void TaskQueueModal::onClearFinished() { Services::GenerationQueue::instance().clearFinished(); }
void TaskQueueModal::onCancelSelected() {
    if(m_tabs->currentIndex()==1) {
        if(auto* item=m_batchTable->item(m_batchTable->currentRow(),0)) Services::BatchImageService::instance().cancel(item->data(Qt::UserRole).toString());
        return;
    }
    auto* item=m_tableWidget->item(m_tableWidget->currentRow(),0);
    if(item) Services::GenerationQueue::instance().cancel(item->data(Qt::UserRole).toString());
}
} // namespace UI
