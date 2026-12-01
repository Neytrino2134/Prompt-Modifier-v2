#include "DownloadSorterPage.h"
#include "clipboardhub/DownloadSorter.h"
#include "clipboardhub/DownloadSortStore.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace UI {
namespace {
class SortTable final : public QTableWidget {
public:
    using QTableWidget::QTableWidget;
    bool editing() const { return state() == EditingState; }
};

QPushButton* button(QHBoxLayout* row, const QString& title, QWidget* parent) {
    auto* action = new QPushButton(title, parent);
    action->setCursor(Qt::PointingHandCursor);
    action->setAutoDefault(false);
    row->addWidget(action);
    return action;
}

QTableWidget* table(QWidget* parent, const QStringList& columns) {
    auto* view = new SortTable(0, int(columns.size()), parent);
    view->setHorizontalHeaderLabels(columns);
    view->verticalHeader()->hide();
    view->horizontalHeader()->setStretchLastSection(true);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setAlternatingRowColors(true);
    return view;
}
}

DownloadSorterPage::DownloadSorterPage(ClipboardHubTool::DownloadSorter* sorter, QWidget* parent)
    : QWidget(parent), m_sorter(sorter) {
    setObjectName("downloadSorterPage");
    auto* body = new QVBoxLayout(this);
    body->setContentsMargins(0, 6, 0, 0);
    auto* actionRow = new QHBoxLayout;
    m_enabled = new QCheckBox("Автоматическая сортировка", this);
    m_enabled->setObjectName("downloadSortEnabled");
    m_enabled->setToolTip("Следит за новыми и изменившимися файлами в корне. Работает, пока Prompt Modifier запущен.");
    m_intensive = new QCheckBox("Интенсивный режим", this);
    m_intensive->setObjectName("downloadSortIntensive");
    m_intensive->setToolTip("Реагирует на изменения папки сразу. Временные файлы и файлы, которые ещё записываются, остаются в загрузках.");
    m_notify = new QCheckBox("Уведомления у трея", this);
    actionRow->addWidget(m_enabled);
    actionRow->addWidget(m_intensive);
    actionRow->addWidget(m_notify);
    actionRow->addStretch();
    m_scan = button(actionRow, "Сканировать и сортировать", this);
    m_scan->setObjectName("downloadSortScan");
    m_scan->setToolTip("Разложить файлы, которые уже лежат в корне, по включённым правилам.");
    body->addLayout(actionRow);

    auto* sourceRow = new QHBoxLayout;
    sourceRow->addWidget(new QLabel("Папка загрузок", this));
    m_root = new QLineEdit(this);
    m_root->setReadOnly(true);
    sourceRow->addWidget(m_root, 1);
    auto* chooseRoot = button(sourceRow, "Изменить…", this);
    auto* openRoot = button(sourceRow, "Открыть", this);
    body->addLayout(sourceRow);
    m_status = new QLabel("Чтение настроек…", this);
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    body->addWidget(m_status);

    const auto openFolder = [this](const QString& path) {
        if (!QFileInfo(path).isDir() || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            m_status->setText("Каталог ещё не создан или недоступен: " + QDir::toNativeSeparators(path));
    };
    connect(m_enabled, &QCheckBox::toggled, this, [this](bool on) { m_sorter->configure({{"enabled", on}}); });
    connect(m_intensive, &QCheckBox::toggled, this, [this](bool on) { m_sorter->configure({{"intensive", on}}); });
    connect(m_notify, &QCheckBox::toggled, this, [this](bool on) { m_sorter->configure({{"notify", on}}); });
    connect(m_scan, &QPushButton::clicked, m_sorter, &ClipboardHubTool::DownloadSorter::scanAndSort);
    connect(chooseRoot, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getExistingDirectory(this, "Папка загрузок", m_root->text());
        if (!path.isEmpty()) m_sorter->configure({{"root", path}});
    });
    connect(openRoot, &QPushButton::clicked, this, [this, openFolder] { openFolder(m_root->text()); });

    auto* tabs = new QTabWidget(this);
    body->addWidget(tabs, 1);
    auto* rules = new QWidget(tabs);
    auto* rulesLayout = new QVBoxLayout(rules);
    m_formats = table(rules, {"Вкл.", "Формат", "Файлов", "Папка назначения"});
    m_formats->setObjectName("downloadSortFormats");
    m_formats->horizontalHeaderItem(3)->setToolTip("Имя папки внутри загрузок или полный путь к другому каталогу.");
    m_formats->setColumnWidth(0, 52);
    m_formats->setColumnWidth(1, 100);
    m_formats->setColumnWidth(2, 70);
    rulesLayout->addWidget(m_formats, 1);
    auto* ruleActions = new QHBoxLayout;
    auto* chooseDestination = button(ruleActions, "Выбрать каталог…", rules);
    auto* openDestination = button(ruleActions, "Открыть каталог", rules);
    ruleActions->addStretch();
    auto* reset = button(ruleActions, "Сбросить формат", rules);
    auto* resetAll = button(ruleActions, "Сбросить все правила", rules);
    rulesLayout->addLayout(ruleActions);
    tabs->addTab(rules, "Форматы");
    connect(m_formats, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        const auto format = m_formats->item(item->row(), 1)->data(Qt::UserRole).toString();
        if (item->column() == 0) m_sorter->setRule(format, {{"enabled", item->checkState() == Qt::Checked}});
        if (item->column() == 3) m_sorter->setRule(format, {{"folder", item->text().trimmed()}});
    });
    connect(m_formats, &QTableWidget::itemSelectionChanged, this, [this, chooseDestination, openDestination, reset] {
        for (auto* action : {chooseDestination, openDestination, reset}) action->setEnabled(!selectedFormat().isEmpty());
    });
    for (auto* action : {chooseDestination, openDestination, reset}) action->setEnabled(false);
    const auto currentDestination = [this](const QString& format) {
        return ClipboardHubTool::DownloadSort::destinationFor(m_state, format,
            m_state.value("rules").toObject().value(format).toObject());
    };
    connect(chooseDestination, &QPushButton::clicked, this, [this, currentDestination] {
        const auto format = selectedFormat();
        if (format.isEmpty()) return;
        const auto path = QFileDialog::getExistingDirectory(this, "Выбрать каталог для ." + format, currentDestination(format));
        if (!path.isEmpty()) m_sorter->setRule(format, {{"folder", path}});
    });
    connect(openDestination, &QPushButton::clicked, this, [this, currentDestination, openFolder] {
        if (const auto format = selectedFormat(); !format.isEmpty()) openFolder(currentDestination(format));
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        if (const auto format = selectedFormat(); !format.isEmpty())
            m_sorter->setRule(format, {{"folder", QString()}, {"enabled", true}});
    });
    connect(resetAll, &QPushButton::clicked, m_sorter, &ClipboardHubTool::DownloadSorter::resetRules);

    auto* history = new QWidget(tabs);
    auto* historyLayout = new QVBoxLayout(history);
    m_history = table(history, {"Время", "Операция", "Файл", "Куда"});
    m_history->setObjectName("downloadSortHistory");
    m_history->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_history->setColumnWidth(0, 140);
    m_history->setColumnWidth(1, 145);
    m_history->setColumnWidth(2, 220);
    historyLayout->addWidget(m_history, 1);
    auto* historyActions = new QHBoxLayout;
    auto* openHistory = button(historyActions, "Открыть каталог выбранной записи", history);
    auto* refresh = button(historyActions, "Обновить", history);
    historyActions->addStretch();
    historyActions->addWidget(new QLabel("Перенос последнего в Проводнике · Ctrl + Shift + V", history));
    historyLayout->addLayout(historyActions);
    openHistory->setEnabled(false);
    connect(m_history, &QTableWidget::itemSelectionChanged, this, [this, openHistory] {
        const auto* item = m_history->item(m_history->currentRow(), 3);
        openHistory->setEnabled(item && !item->data(Qt::UserRole).toString().isEmpty());
    });
    connect(openHistory, &QPushButton::clicked, this, [this, openFolder] {
        if (const auto* item = m_history->item(m_history->currentRow(), 3))
            openFolder(item->data(Qt::UserRole).toString());
    });
    connect(refresh, &QPushButton::clicked, m_sorter, &ClipboardHubTool::DownloadSorter::refresh);
    tabs->addTab(history, "История");
    connect(m_sorter, &ClipboardHubTool::DownloadSorter::updated, this, &DownloadSorterPage::updateState);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { if (isVisible()) m_sorter->refresh(); });
    timer->start(10000);
}

void DownloadSorterPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    m_sorter->refresh();
}

QString DownloadSorterPage::selectedFormat() const {
    const auto* item = m_formats->item(m_formats->currentRow(), 1);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void DownloadSorterPage::updateState(const QJsonObject& state, const QString& error) {
    const auto previous = m_state;
    if (!state.isEmpty()) m_state = state;
    const QSignalBlocker enabled(m_enabled), intensive(m_intensive), notify(m_notify);
    m_enabled->setChecked(m_state.value("enabled").toBool());
    m_intensive->setChecked(m_state.value("intensive").toBool());
    m_notify->setChecked(m_state.value("notify").toBool(true));
    m_root->setText(QDir::toNativeSeparators(m_state.value("root").toString()));
    m_scan->setEnabled(!m_state.isEmpty() && !m_state.value("manual").toBool());
    const auto status = m_state.value("manual").toBool() ? QString("Ручная сортировка")
        : !m_enabled->isChecked() ? QString("Автоматическая сортировка выключена")
        : m_intensive->isChecked() ? QString("Интенсивное наблюдение активно") : QString("Наблюдение активно");
    m_status->setText(error.isEmpty() ? QStringLiteral("%1 · Файлов в корне: %2 · В очереди: %3")
        .arg(status).arg(m_state.value("in_root").toInt()).arg(m_state.value("pending").toInt()) : error);
    if (!error.isEmpty() || previous.value("rules") != m_state.value("rules") ||
        previous.value("counts") != m_state.value("counts") || previous.value("root") != m_state.value("root"))
        updateFormats();
    if (previous.value("history") != m_state.value("history")) updateHistory();
}

void DownloadSorterPage::updateFormats() {
    if (static_cast<SortTable*>(m_formats)->editing()) {
        QTimer::singleShot(300, this, [this] { updateFormats(); });
        return;
    }
    const auto selected = selectedFormat();
    const QSignalBlocker blocked(m_formats);
    const auto rules = m_state.value("rules").toObject();
    const auto counts = m_state.value("counts").toObject();
    m_formats->setRowCount(rules.size());
    int row = 0;
    for (auto it = rules.begin(); it != rules.end(); ++it, ++row) {
        const auto rule = it.value().toObject();
        auto* active = new QTableWidgetItem;
        active->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        active->setCheckState(rule.value("enabled").toBool() ? Qt::Checked : Qt::Unchecked);
        m_formats->setItem(row, 0, active);
        auto* format = new QTableWidgetItem("." + it.key());
        format->setData(Qt::UserRole, it.key());
        format->setFlags(format->flags() & ~Qt::ItemIsEditable);
        m_formats->setItem(row, 1, format);
        auto* count = new QTableWidgetItem(QString::number(counts.value(it.key()).toInt()));
        count->setFlags(count->flags() & ~Qt::ItemIsEditable);
        count->setTextAlignment(Qt::AlignCenter);
        m_formats->setItem(row, 2, count);
        const auto folder = rule.value("folder").toString();
        auto* destination = new QTableWidgetItem(folder.isEmpty() ? it.key().toUpper() : QDir::toNativeSeparators(folder));
        destination->setToolTip(QDir::toNativeSeparators(
            ClipboardHubTool::DownloadSort::destinationFor(m_state, it.key(), rule)));
        m_formats->setItem(row, 3, destination);
        if (it.key() == selected) m_formats->selectRow(row);
    }
}

void DownloadSorterPage::updateHistory() {
    const auto history = m_state.value("history").toArray();
    m_history->setRowCount(history.size());
    for (qsizetype row = 0; row < history.size(); ++row) {
        const auto operation = history.at(row).toObject();
        const auto date = QDateTime::fromString(operation.value("date").toString(), Qt::ISODateWithMs);
        const auto action = operation.value("action").toString();
        const auto from = operation.value("from").toString();
        const auto to = operation.value("to").toString();
        m_history->setItem(row, 0, new QTableWidgetItem(date.toString("dd.MM.yy HH:mm:ss")));
        m_history->setItem(row, 1, new QTableWidgetItem(action == "sort" ? "Сортировка" :
                                                      action == "explorer" ? "Перенос из Проводника" : "Ошибка"));
        auto* file = new QTableWidgetItem(QFileInfo(from).fileName());
        file->setToolTip(QDir::toNativeSeparators(from));
        m_history->setItem(row, 2, file);
        auto* target = new QTableWidgetItem(action == "error" ? operation.value("error").toString() : QDir::toNativeSeparators(to));
        target->setToolTip(target->text());
        target->setData(Qt::UserRole, action == "error" ? to : QFileInfo(to).absolutePath());
        m_history->setItem(row, 3, target);
    }
}
}
