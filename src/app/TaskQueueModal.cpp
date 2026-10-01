#include "TaskQueueModal.h"
#include <QHeaderView>
#include <QDateTime>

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
    m_refreshTimer.start(2000);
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

    rootLayout->addWidget(m_tableWidget, 1);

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

    m_closeBtn = new QPushButton("Close", this);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomRow->addWidget(m_closeBtn);

    rootLayout->addLayout(bottomRow);
}

void TaskQueueModal::refreshTasks() {
    m_tableWidget->setRowCount(0);

    // Sample active/completed tasks list
    struct TaskData {
        QString id;
        QString node;
        QString type;
        QString prompt;
        QString status;
        QString time;
    };

    QList<TaskData> tasks = {
        {"#PM-104", "AI Image Editor (Imagen 3)", "Inpainting Mask", "cyberpunk samurai with glowing katana, neon city rain reflections", "Completed", "01:02:14"},
        {"#PM-103", "Image Output (Imagen 3)", "Text to Image", "hyperrealistic 8k cinematic portrait, 85mm lens f/1.4", "Completed", "00:58:30"},
        {"#PM-102", "Translator (Gemini 2.0)", "Text Prompt Translation", "Russian -> English structured image prompt", "Completed", "00:55:10"},
        {"#PM-101", "Character Analyzer (Vision)", "Trait Extraction", "facial features, outfit, palette extraction from ref", "Completed", "00:52:04"}
    };

    m_tableWidget->setRowCount(tasks.size());

    for (int r = 0; r < tasks.size(); ++r) {
        const auto& t = tasks[r];
        auto* idItem = new QTableWidgetItem(t.id);
        auto* nodeItem = new QTableWidgetItem(t.node);
        auto* typeItem = new QTableWidgetItem(t.type);
        auto* promptItem = new QTableWidgetItem(t.prompt);
        auto* statusItem = new QTableWidgetItem("✅ " + t.status);
        statusItem->setForeground(QColor(52, 211, 153));
        auto* timeItem = new QTableWidgetItem(t.time);

        idItem->setTextAlignment(Qt::AlignCenter);
        statusItem->setTextAlignment(Qt::AlignCenter);
        timeItem->setTextAlignment(Qt::AlignCenter);

        m_tableWidget->setItem(r, 0, idItem);
        m_tableWidget->setItem(r, 1, nodeItem);
        m_tableWidget->setItem(r, 2, typeItem);
        m_tableWidget->setItem(r, 3, promptItem);
        m_tableWidget->setItem(r, 4, statusItem);
        m_tableWidget->setItem(r, 5, timeItem);
    }

    m_statusSummaryLabel->setText(QString("Queue: Idle (4 completed, 0 pending)"));
}

void TaskQueueModal::onClearFinished() {
    m_tableWidget->setRowCount(0);
    m_statusSummaryLabel->setText("Queue: Empty");
}

void TaskQueueModal::onCancelSelected() {
    int row = m_tableWidget->currentRow();
    if (row >= 0) {
        m_tableWidget->removeRow(row);
    }
}

} // namespace UI
