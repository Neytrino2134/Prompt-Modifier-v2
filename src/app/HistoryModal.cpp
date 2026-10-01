#include "HistoryModal.h"
#include <QFileInfo>
#include <QDateTime>
#include <QMessageBox>

namespace UI {

HistoryModal::HistoryModal(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Generation History & Statistics");
    resize(850, 600);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QLineEdit { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 8px 12px; font-size: 13px; }"
        "QLineEdit:focus { border-color: #00d2ff; }"
        "QListWidget { background-color: #020617; border: 1px solid #1e293b; border-radius: 6px; color: #f8fafc; }"
        "QListWidget::item { padding: 10px; border-bottom: 1px solid #1e293b; }"
        "QListWidget::item:selected { background-color: rgba(2, 132, 199, 0.25); color: #ffffff; border-left: 3px solid #00d2ff; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 14px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QLabel { color: #94a3b8; font-size: 12px; }"
    );

    setupUi();
}

void HistoryModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Top Search & Stats
    auto* topRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("🔍 Search prompts, models or filenames in history...");
    connect(m_searchEdit, &QLineEdit::textChanged, this, &HistoryModal::onSearchChanged);
    topRow->addWidget(m_searchEdit, 1);

    m_clearBtn = new QPushButton("Clear History", this);
    connect(m_clearBtn, &QPushButton::clicked, this, &HistoryModal::onClearHistory);
    topRow->addWidget(m_clearBtn);

    mainLayout->addLayout(topRow);

    // Center List View
    m_listWidget = new QListWidget(this);
    mainLayout->addWidget(m_listWidget, 1);

    // Bottom Stats & Close
    auto* bottomRow = new QHBoxLayout();
    m_statsLabel = new QLabel("Total items: 0 | Total time: 0.0s", this);
    bottomRow->addWidget(m_statsLabel);

    bottomRow->addStretch();

    m_closeBtn = new QPushButton("Close", this);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomRow->addWidget(m_closeBtn);

    mainLayout->addLayout(bottomRow);

    refreshList();
}

void HistoryModal::addHistoryItem(const GenerationHistoryItem& item) {
    m_items.push_back(item);
    m_filteredItems = m_items;
    refreshList();
}

void HistoryModal::onSearchChanged(const QString& query) {
    if (query.trimmed().isEmpty()) {
        m_filteredItems = m_items;
    } else {
        m_filteredItems.clear();
        QString lower = query.toLower();
        for (const auto& it : m_items) {
            if (it.prompt.toLower().contains(lower) || it.model.toLower().contains(lower) || it.imagePath.toLower().contains(lower)) {
                m_filteredItems.push_back(it);
            }
        }
    }
    refreshList();
}

void HistoryModal::onClearHistory() {
    m_items.clear();
    m_filteredItems.clear();
    refreshList();
}

void HistoryModal::refreshList() {
    if (!m_listWidget) return;
    m_listWidget->clear();

    double totalSec = 0.0;
    for (const auto& item : m_filteredItems) {
        totalSec += item.executionTimeSeconds;
        QString text = QString("⚡ [%1] Model: %2 | Time: %3s\nPrompt: \"%4\"\nOutput: %5")
                        .arg(item.timestamp)
                        .arg(item.model)
                        .arg(item.executionTimeSeconds, 0, 'f', 2)
                        .arg(item.prompt)
                        .arg(item.imagePath);
        m_listWidget->addItem(text);
    }

    if (m_statsLabel) {
        m_statsLabel->setText(QString("Total items: %1 | Total render time: %2s")
                                .arg(m_filteredItems.size())
                                .arg(totalSec, 0, 'f', 1));
    }
}

} // namespace UI
