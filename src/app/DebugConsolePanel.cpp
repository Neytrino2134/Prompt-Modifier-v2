#include "UiDesign.h"
#include "DebugConsolePanel.h"
#include "DialogChrome.h"
#include <QClipboard>
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QDateTime>
#include <QTimer>

namespace UI {

DebugConsolePanel::DebugConsolePanel(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("System Logs");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setModal(true);
    setAttribute(Qt::WA_StyledBackground, true);
    resize(860, 600);
    setMinimumSize(640, 360);
    setupUI();
    Design::applyDialog(this);

    connect(&Services::LogService::instance(), &Services::LogService::logAdded, this, &DebugConsolePanel::onLogAdded);
    connect(&Services::LogService::instance(), &Services::LogService::logsCleared, this, &DebugConsolePanel::onLogsCleared);

    refreshLogs();
    hide();
}

void DebugConsolePanel::setupUI() {
    setObjectName("debugConsolePanel");
    setStyleSheet(
        "#debugConsolePanel {"
        "  background-color: #0d1725;"
        "  border: 1px solid #304962;"
        "  border-radius: 12px;"
        "}"
    );

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // 1. Header Bar
    auto* headerBar = new QWidget(this);
    headerBar->setFixedHeight(56);
    headerBar->setStyleSheet("background-color: #0d1725; border-bottom: 1px solid #304962;");
    auto* headerLayout = new QHBoxLayout(headerBar);
    headerLayout->setContentsMargins(12, 0, 10, 0);
    headerLayout->setSpacing(8);

    auto* titleIcon = new QLabel(">_", headerBar);
    titleIcon->setStyleSheet("color: #00d2ff; font-family: monospace; font-size: 13px; font-weight: bold;");

    m_titleLabel = new QLabel("SYSTEM LOGS & NOTIFICATIONS", headerBar);
    m_titleLabel->setStyleSheet("color: #e2e8f0; font-size: 11px; font-weight: 700; letter-spacing: 1px;");

    m_eventsCountBadge = new QLabel("0 events", headerBar);
    m_eventsCountBadge->setStyleSheet("background-color: #1e293b; color: #94a3b8; font-size: 11px; font-family: monospace; padding: 2px 8px; border-radius: 10px;");

    headerLayout->addWidget(titleIcon);
    headerLayout->addWidget(m_titleLabel);
    headerLayout->addWidget(m_eventsCountBadge);
    headerLayout->addStretch();

    m_copyAllBtn = new QPushButton("📋 Copy All", headerBar);
    m_copyAllBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: transparent;"
        "  color: #94a3b8;"
        "  border: none;"
        "  padding: 4px 8px;"
        "  font-size: 11px;"
        "  border-radius: 4px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #1e293b;"
        "  color: #ffffff;"
        "}"
    );
    connect(m_copyAllBtn, &QPushButton::clicked, this, &DebugConsolePanel::onCopyAll);

    m_clearBtn = new QPushButton("🗑", headerBar);
    m_clearBtn->setToolTip("Clear all logs");
    m_clearBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: transparent;"
        "  color: #94a3b8;"
        "  border: none;"
        "  padding: 4px 6px;"
        "  font-size: 12px;"
        "  border-radius: 4px;"
        "}"
        "QPushButton:hover {"
        "  background-color: rgba(244, 63, 94, 0.2);"
        "  color: #f43f5e;"
        "}"
    );
    connect(m_clearBtn, &QPushButton::clicked, this, &DebugConsolePanel::onClear);

    m_expandBtn = new QPushButton("⤢", headerBar);
    m_expandBtn->setToolTip("Expand / Collapse");
    m_expandBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: transparent;"
        "  color: #94a3b8;"
        "  border: none;"
        "  padding: 4px 6px;"
        "  font-size: 12px;"
        "  border-radius: 4px;"
        "}"
        "QPushButton:hover {"
        "  background-color: #1e293b;"
        "  color: #ffffff;"
        "}"
    );
    connect(m_expandBtn, &QPushButton::clicked, this, &DebugConsolePanel::onToggleExpand);

    m_closeBtn = new QPushButton("✕", headerBar);
    m_closeBtn->setToolTip("Close");
    m_closeBtn->setStyleSheet(
        "QPushButton {"
        "  background-color: transparent;"
        "  color: #94a3b8;"
        "  border: none;"
        "  padding: 4px 6px;"
        "  font-size: 12px;"
        "  border-radius: 4px;"
        "}"
        "QPushButton:hover {"
        "  background-color: rgba(244, 63, 94, 0.2);"
        "  color: #f43f5e;"
        "}"
    );
    connect(m_closeBtn, &QPushButton::clicked, this, &DebugConsolePanel::hide);

    headerLayout->addWidget(m_copyAllBtn);
    headerLayout->addWidget(m_clearBtn);
    headerLayout->addWidget(m_expandBtn);
    headerLayout->addWidget(m_closeBtn);

    // 2. Filter & Search Toolbar
    auto* toolbar = new QWidget(this);
    toolbar->setFixedHeight(48);
    toolbar->setStyleSheet("background-color: #0d1320; border-bottom: 1px solid #1e293b;");
    auto* toolLayout = new QHBoxLayout(toolbar);
    toolLayout->setContentsMargins(10, 4, 10, 4);
    toolLayout->setSpacing(6);

    auto makeFilterBtn = [toolbar](const QString& text) {
        auto* btn = new QPushButton(text, toolbar);
        btn->setCheckable(true);
        btn->setStyleSheet(
            "QPushButton {"
            "  background-color: #1e293b;"
            "  color: #94a3b8;"
            "  border: none;"
            "  padding: 3px 10px;"
            "  font-size: 11px;"
            "  font-weight: 600;"
            "  border-radius: 4px;"
            "}"
            "QPushButton:hover {"
            "  background-color: #334155;"
            "  color: #ffffff;"
            "}"
            "QPushButton:checked {"
            "  background-color: #0284c7;"
            "  color: #ffffff;"
            "}"
        );
        return btn;
    };

    m_filterAllBtn = makeFilterBtn("All (0)");
    m_filterAllBtn->setChecked(true);
    m_filterSuccessBtn = makeFilterBtn("● Success (0)");
    m_filterSuccessBtn->setStyleSheet(m_filterSuccessBtn->styleSheet() + "QPushButton:checked { background-color: #059669; }");
    m_filterInfoBtn = makeFilterBtn("● Info (0)");
    m_filterInfoBtn->setStyleSheet(m_filterInfoBtn->styleSheet() + "QPushButton:checked { background-color: #0284c7; }");
    m_filterWarningBtn = makeFilterBtn("● Warnings (0)");
    m_filterWarningBtn->setStyleSheet(m_filterWarningBtn->styleSheet() + "QPushButton:checked { background-color: #d97706; }");
    m_filterErrorBtn = makeFilterBtn("● Errors (0)");
    m_filterErrorBtn->setStyleSheet(m_filterErrorBtn->styleSheet() + "QPushButton:checked { background-color: #dc2626; }");

    toolLayout->addWidget(m_filterAllBtn);
    toolLayout->addWidget(m_filterSuccessBtn);
    toolLayout->addWidget(m_filterInfoBtn);
    toolLayout->addWidget(m_filterWarningBtn);
    toolLayout->addWidget(m_filterErrorBtn);
    toolLayout->addStretch();

    connect(m_filterAllBtn, &QPushButton::clicked, this, [this]() { onFilterChanged(0); });
    connect(m_filterSuccessBtn, &QPushButton::clicked, this, [this]() { onFilterChanged(1); });
    connect(m_filterInfoBtn, &QPushButton::clicked, this, [this]() { onFilterChanged(2); });
    connect(m_filterWarningBtn, &QPushButton::clicked, this, [this]() { onFilterChanged(3); });
    connect(m_filterErrorBtn, &QPushButton::clicked, this, [this]() { onFilterChanged(4); });

    m_searchInput = new QLineEdit(toolbar);
    m_searchInput->setPlaceholderText("Search logs...");
    m_searchInput->setFixedWidth(160);
    m_searchInput->setStyleSheet(
        "QLineEdit {"
        "  background-color: #1e293b;"
        "  color: #f8fafc;"
        "  border: 1px solid #334155;"
        "  border-radius: 4px;"
        "  padding: 2px 8px;"
        "  font-size: 11px;"
        "}"
        "QLineEdit:focus {"
        "  border: 1px solid #00d2ff;"
        "}"
    );
    connect(m_searchInput, &QLineEdit::textChanged, this, &DebugConsolePanel::onSearchChanged);
    toolLayout->addWidget(m_searchInput);

    m_autoScrollChk = new QCheckBox("Auto-scroll", toolbar);
    m_autoScrollChk->setChecked(true);
    m_autoScrollChk->setStyleSheet("QCheckBox { color: #94a3b8; font-size: 11px; } QCheckBox::indicator { width: 13px; height: 13px; }");
    connect(m_autoScrollChk, &QCheckBox::toggled, this, [this](bool checked) { m_autoScroll = checked; });
    toolLayout->addWidget(m_autoScrollChk);

    // 3. Scroll Area & Log List Container
    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setStyleSheet(
        "QScrollArea { background-color: #0b0f19; border: none; border-bottom-left-radius: 11px; border-bottom-right-radius: 11px; }"
        "QScrollBar:vertical { background: #0b0f19; width: 8px; margin: 0; }"
        "QScrollBar::handle:vertical { background: #334155; border-radius: 4px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
    );

    m_logListContainer = new QWidget(m_scrollArea);
    m_logListContainer->setStyleSheet("background-color: #0b0f19;");
    m_logListLayout = new QVBoxLayout(m_logListContainer);
    m_logListLayout->setContentsMargins(8, 8, 8, 8);
    m_logListLayout->setSpacing(6);
    m_logListLayout->addStretch();

    m_scrollArea->setWidget(m_logListContainer);

    titleIcon->setText({});titleIcon->setPixmap(VectorIcons::getPixmap(IconType::TerminalConsole,28,"#9ad8ff"));
    m_titleLabel->setText("System Logs");m_titleLabel->setStyleSheet("color:#e2ecfa;font-size:15px;font-weight:600;");
    m_copyAllBtn->setText("Copy all");m_copyAllBtn->setStyleSheet(Design::buttons());m_copyAllBtn->setMinimumHeight(40);m_copyAllBtn->setCursor(Qt::PointingHandCursor);
    m_copyAllBtn->setIcon(VectorIcons::get(IconType::Copy,24));m_copyAllBtn->setIconSize(QSize(20,20));
    Design::iconButton(m_clearBtn,IconType::TrashCan);Design::role(m_clearBtn,"danger");
    Design::iconButton(m_expandBtn,IconType::FullscreenBox);
    Design::iconButton(m_closeBtn,IconType::WinClose);Design::role(m_closeBtn,"danger");
    for(auto* button:{m_filterAllBtn,m_filterSuccessBtn,m_filterInfoBtn,m_filterWarningBtn,m_filterErrorBtn}) {
        button->setStyleSheet(Design::buttons()+"QPushButton {padding:5px 10px;font-size:11px;}");button->setCursor(Qt::PointingHandCursor);
    }
    m_searchInput->setStyleSheet("background:#0b1420;color:#d6e4f5;border:1px solid #304962;border-radius:7px;padding:7px;");
    m_autoScrollChk->setStyleSheet(Design::content());
    // The shared dialog title bar now owns the title, maximize and close.
    titleIcon->hide();m_titleLabel->hide();m_expandBtn->hide();m_closeBtn->hide();
    mainLayout->addWidget(headerBar);
    mainLayout->addWidget(toolbar);
    mainLayout->addWidget(m_scrollArea,1);
    installDialogChrome(this,mainLayout);
}

void DebugConsolePanel::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(48, 73, 98), 1.0));
    p.setBrush(QColor(13, 23, 37));
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 12.0, 12.0);
}

void DebugConsolePanel::toggleVisible() {
    if (isVisible()) {
        hide();
        emit visibilityChanged(false);
    } else {
        show();
        raise();
        refreshLogs();
        emit visibilityChanged(true);
    }
}

void DebugConsolePanel::setExpanded(bool expanded) {
    m_isExpanded = expanded;
    m_expandBtn->setIcon(VectorIcons::get(m_isExpanded?IconType::WinRestore:IconType::FullscreenBox,24));
    emit expandedChanged(m_isExpanded);
}

void DebugConsolePanel::onToggleExpand() {
    setExpanded(!m_isExpanded);
}

void DebugConsolePanel::onFilterChanged(int filterIndex) {
    m_activeFilter = filterIndex;
    m_filterAllBtn->setChecked(filterIndex == 0);
    m_filterSuccessBtn->setChecked(filterIndex == 1);
    m_filterInfoBtn->setChecked(filterIndex == 2);
    m_filterWarningBtn->setChecked(filterIndex == 3);
    m_filterErrorBtn->setChecked(filterIndex == 4);
    refreshLogs();
}

void DebugConsolePanel::onSearchChanged(const QString& query) {
    m_searchQuery = query.trimmed().toLower();
    refreshLogs();
}

void DebugConsolePanel::onLogAdded(const Services::LogEntry& entry) {
    updateFilterCounts();

    // Check filter match
    bool matchFilter = true;
    if (m_activeFilter == 1 && entry.level != Services::LogLevel::Success) matchFilter = false;
    else if (m_activeFilter == 2 && entry.level != Services::LogLevel::Info) matchFilter = false;
    else if (m_activeFilter == 3 && entry.level != Services::LogLevel::Warning) matchFilter = false;
    else if (m_activeFilter == 4 && entry.level != Services::LogLevel::Error) matchFilter = false;

    bool matchSearch = true;
    if (!m_searchQuery.isEmpty()) {
        QString combined = (entry.tag + " " + entry.message + " " + entry.details).toLower();
        if (!combined.contains(m_searchQuery)) matchSearch = false;
    }

    if (matchFilter && matchSearch) {
        auto* row = createLogRowWidget(entry);
        int count = m_logListLayout->count();
        m_logListLayout->insertWidget(std::max(0, count - 1), row);

        if (m_autoScroll && m_scrollArea) {
            QTimer::singleShot(20, this, [this]() {
                m_scrollArea->verticalScrollBar()->setValue(m_scrollArea->verticalScrollBar()->maximum());
            });
        }
    }
}

void DebugConsolePanel::onLogsCleared() {
    refreshLogs();
}

void DebugConsolePanel::onClear() {
    Services::LogService::instance().clearLogs();
}

void DebugConsolePanel::onCopyAll() {
    auto logs = Services::LogService::instance().getLogs();
    QStringList lines;
    for (const auto& log : logs) {
        QString timeStr = QDateTime::fromMSecsSinceEpoch(log.timestamp).toString("hh:mm:ss");
        QString levelStr = "INFO";
        if (log.level == Services::LogLevel::Success) levelStr = "SUCCESS";
        else if (log.level == Services::LogLevel::Warning) levelStr = "WARN";
        else if (log.level == Services::LogLevel::Error) levelStr = "ERROR";

        lines.append(QString("[%1] [%2] [%3] %4 %5")
            .arg(timeStr)
            .arg(levelStr)
            .arg(log.tag)
            .arg(log.message)
            .arg(log.details.isEmpty() ? "" : "(" + log.details + ")"));
    }
    QApplication::clipboard()->setText(lines.join("\n"));
    m_copyAllBtn->setText("✓ Copied!");
    QTimer::singleShot(1500, this, [this]() {
        m_copyAllBtn->setText("📋 Copy All");
    });
}

void DebugConsolePanel::updateFilterCounts() {
    auto logs = Services::LogService::instance().getLogs();
    int success = 0, info = 0, warn = 0, err = 0;
    for (const auto& l : logs) {
        if (l.level == Services::LogLevel::Success) success++;
        else if (l.level == Services::LogLevel::Info) info++;
        else if (l.level == Services::LogLevel::Warning) warn++;
        else if (l.level == Services::LogLevel::Error) err++;
    }

    m_eventsCountBadge->setText(QString("%1 events").arg(logs.size()));
    m_filterAllBtn->setText(QString("All (%1)").arg(logs.size()));
    m_filterSuccessBtn->setText(QString("● Success (%1)").arg(success));
    m_filterInfoBtn->setText(QString("● Info (%1)").arg(info));
    m_filterWarningBtn->setText(QString("● Warnings (%1)").arg(warn));
    m_filterErrorBtn->setText(QString("● Errors (%1)").arg(err));
}

QWidget* DebugConsolePanel::createLogRowWidget(const Services::LogEntry& entry) {
    auto* row = new QWidget(m_logListContainer);
    row->setAttribute(Qt::WA_StyledBackground, true);

    QString borderColor = "#0284c7";
    QString bgColor = "rgba(14, 165, 233, 0.08)";
    QString badgeBg = "rgba(14, 165, 233, 0.2)";
    QString badgeText = "#38bdf8";
    QString levelName = "INFO";

    if (entry.level == Services::LogLevel::Success) {
        borderColor = "#10b981";
        bgColor = "rgba(16, 185, 129, 0.08)";
        badgeBg = "rgba(16, 185, 129, 0.2)";
        badgeText = "#34d399";
        levelName = "SUCCESS";
    } else if (entry.level == Services::LogLevel::Warning) {
        borderColor = "#f59e0b";
        bgColor = "rgba(245, 158, 11, 0.08)";
        badgeBg = "rgba(245, 158, 11, 0.2)";
        badgeText = "#fbbf24";
        levelName = "WARN";
    } else if (entry.level == Services::LogLevel::Error) {
        borderColor = "#f43f5e";
        bgColor = "rgba(244, 63, 94, 0.12)";
        badgeBg = "rgba(244, 63, 94, 0.25)";
        badgeText = "#fb7185";
        levelName = "ERROR";
    }

    row->setStyleSheet(QString(
        "QWidget {"
        "  background-color: %1;"
        "  border-left: 3px solid %2;"
        "  border-top: 1px solid rgba(255, 255, 255, 0.04);"
        "  border-right: 1px solid rgba(255, 255, 255, 0.04);"
        "  border-bottom: 1px solid rgba(255, 255, 255, 0.04);"
        "  border-radius: 4px;"
        "}"
    ).arg(bgColor).arg(borderColor));

    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(8);

    QString timeStr = QDateTime::fromMSecsSinceEpoch(entry.timestamp).toString("hh:mm:ss");
    auto* timeLbl = new QLabel(timeStr, row);
    timeLbl->setStyleSheet("color: #64748b; font-family: monospace; font-size: 11px; border: none; background: transparent;");

    auto* badgeLbl = new QLabel(levelName, row);
    badgeLbl->setStyleSheet(QString(
        "background-color: %1; color: %2; font-size: 9px; font-weight: bold; padding: 2px 6px; border-radius: 3px; border: none;"
    ).arg(badgeBg).arg(badgeText));

    QString tagFormatted = entry.tag.isEmpty() ? "" : QString("[%1] ").arg(entry.tag);
    auto* msgLbl = new QLabel(tagFormatted + entry.message, row);
    msgLbl->setWordWrap(true);
    msgLbl->setStyleSheet("color: #e2e8f0; font-family: monospace; font-size: 11px; border: none; background: transparent;");

    auto* copyBtn = new QPushButton("📋", row);
    copyBtn->setToolTip("Copy message");
    copyBtn->setFixedSize(22, 22);
    copyBtn->setStyleSheet(
        "QPushButton {"
        "  background: transparent;"
        "  color: #64748b;"
        "  border: none;"
        "  border-radius: 3px;"
        "  font-size: 11px;"
        "}"
        "QPushButton:hover {"
        "  background: rgba(255, 255, 255, 0.1);"
        "  color: #ffffff;"
        "}"
    );
    QString fullMsg = entry.message;
    connect(copyBtn, &QPushButton::clicked, this, [fullMsg, copyBtn]() {
        QApplication::clipboard()->setText(fullMsg);
        copyBtn->setText("✓");
        QTimer::singleShot(1000, copyBtn, [copyBtn]() { copyBtn->setText("📋"); });
    });

    layout->addWidget(timeLbl);
    layout->addWidget(badgeLbl);
    layout->addWidget(msgLbl, 1);
    layout->addWidget(copyBtn);

    return row;
}

void DebugConsolePanel::refreshLogs() {
    // Clear existing item widgets
    QLayoutItem* child;
    while ((child = m_logListLayout->takeAt(0)) != nullptr) {
        if (child->widget()) {
            child->widget()->deleteLater();
        }
        delete child;
    }

    updateFilterCounts();

    auto logs = Services::LogService::instance().getLogs();
    for (const auto& entry : logs) {
        bool matchFilter = true;
        if (m_activeFilter == 1 && entry.level != Services::LogLevel::Success) matchFilter = false;
        else if (m_activeFilter == 2 && entry.level != Services::LogLevel::Info) matchFilter = false;
        else if (m_activeFilter == 3 && entry.level != Services::LogLevel::Warning) matchFilter = false;
        else if (m_activeFilter == 4 && entry.level != Services::LogLevel::Error) matchFilter = false;

        bool matchSearch = true;
        if (!m_searchQuery.isEmpty()) {
            QString combined = (entry.tag + " " + entry.message + " " + entry.details).toLower();
            if (!combined.contains(m_searchQuery)) matchSearch = false;
        }

        if (matchFilter && matchSearch) {
            auto* row = createLogRowWidget(entry);
            m_logListLayout->addWidget(row);
        }
    }

    m_logListLayout->addStretch();

    if (m_autoScroll && m_scrollArea) {
        QTimer::singleShot(20, this, [this]() {
            m_scrollArea->verticalScrollBar()->setValue(m_scrollArea->verticalScrollBar()->maximum());
        });
    }
}

} // namespace UI
