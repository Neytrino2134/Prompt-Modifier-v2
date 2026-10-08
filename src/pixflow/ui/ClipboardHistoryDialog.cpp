#include "ClipboardHistoryDialog.h"
#include "../platform/windows/WindowsPlatform.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QContextMenuEvent>

namespace QuickCanvas {

class ClipboardItemWidget : public QWidget {
public:
    ClipboardItemWidget(const ClipboardItem& item, QWidget* parent = nullptr)
        : QWidget(parent), m_item(item) {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(6, 6, 6, 6);
        layout->setSpacing(10);

        // Thumbnail
        m_thumbLabel = new QLabel(this);
        m_thumbLabel->setFixedSize(80, 60);
        m_thumbLabel->setStyleSheet("background-color: #1a1b1f; border: 1px solid #33353d; border-radius: 4px;");
        m_thumbLabel->setAlignment(Qt::AlignCenter);

        QImage thumb = ClipboardHistory::instance().loadThumbnail(item.id);
        if (!thumb.isNull()) {
            m_thumbLabel->setPixmap(QPixmap::fromImage(thumb).scaled(80, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }

        // Details
        auto* detailsLayout = new QVBoxLayout();
        detailsLayout->setSpacing(2);

        QString dimStr = QString("%1 × %2 px").arg(item.dimensions.width()).arg(item.dimensions.height());
        auto* lblDim = new QLabel(dimStr, this);
        lblDim->setStyleSheet("color: #ffffff; font-weight: 600; font-size: 13px;");

        QString timeStr = item.timestamp.toString("dd.MM.yyyy HH:mm:ss");
        auto* lblTime = new QLabel(timeStr, this);
        lblTime->setStyleSheet("color: #888888; font-size: 11px;");

        detailsLayout->addWidget(lblDim);
        detailsLayout->addWidget(lblTime);
        detailsLayout->addStretch();

        // Pin button
        m_pinBtn = new QPushButton(item.isPinned ? "★" : "☆", this);
        m_pinBtn->setFixedSize(28, 28);
        m_pinBtn->setStyleSheet("QPushButton { background: transparent; border: none; font-size: 16px; color: #f5a623; } QPushButton:hover { background-color: #33353d; border-radius: 4px; }");
        connect(m_pinBtn, &QPushButton::clicked, this, [this]() {
            ClipboardHistory::instance().togglePin(m_item.id);
        });

        layout->addWidget(m_thumbLabel);
        layout->addLayout(detailsLayout, 1);
        layout->addWidget(m_pinBtn);
    }

    const ClipboardItem& getItem() const { return m_item; }

private:
    ClipboardItem m_item;
    QLabel* m_thumbLabel;
    QPushButton* m_pinBtn;
};

ClipboardHistoryDialog::ClipboardHistoryDialog(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("История буфера обмена (QuickCanvas)");
    resize(480, 600);
    setStyleSheet("background-color: #16171b; color: #ffffff;");
    setupUI();
    reloadItems();

    connect(&ClipboardHistory::instance(), &ClipboardHistory::historyUpdated,
            this, &ClipboardHistoryDialog::reloadItems);

    WindowsPlatform::applyDarkTitleBar((HWND)winId());
}

void ClipboardHistoryDialog::setupUI() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(10);

    // Search bar
    auto* topLayout = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Поиск по размерам или дате...");
    connect(m_searchEdit, &QLineEdit::textChanged, this, &ClipboardHistoryDialog::reloadItems);

    m_btnClearUnpinned = new QPushButton("Очистить", this);
    connect(m_btnClearUnpinned, &QPushButton::clicked, this, []() {
        ClipboardHistory::instance().clearUnpinned();
    });

    topLayout->addWidget(m_searchEdit, 1);
    topLayout->addWidget(m_btnClearUnpinned);
    mainLayout->addLayout(topLayout);

    // Items List
    m_itemsList = new QListWidget(this);
    m_itemsList->setStyleSheet("QListWidget { background-color: #1a1b1f; border: 1px solid #28292e; border-radius: 6px; } QListWidget::item:selected { background-color: #2b394e; border: 1px solid #0078d4; border-radius: 4px; }");
    m_itemsList->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(m_itemsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        auto* widget = dynamic_cast<ClipboardItemWidget*>(m_itemsList->itemWidget(item));
        if (widget) {
            QImage img = ClipboardHistory::instance().loadFullImage(widget->getItem().id);
            if (!img.isNull()) {
                emit pasteItemRequested(img);
                accept();
            }
        }
    });

    connect(m_itemsList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = m_itemsList->itemAt(pos);
        if (!item) return;

        auto* widget = dynamic_cast<ClipboardItemWidget*>(m_itemsList->itemWidget(item));
        if (!widget) return;

        QMenu menu(this);
        menu.setStyleSheet("background-color: #1e1f24; color: #ffffff;");

        QAction* actPaste = menu.addAction("Вставить в текущий документ");
        QAction* actViewer = menu.addAction("Открыть в просмотрщике");
        QAction* actDoc = menu.addAction("Открыть как новый документ");
        menu.addSeparator();
        QAction* actPin = menu.addAction(widget->getItem().isPinned ? "Открепить" : "Закрепить");
        QAction* actDelete = menu.addAction("Удалить из истории");

        QAction* selected = menu.exec(m_itemsList->mapToGlobal(pos));
        if (!selected) return;

        QImage img = ClipboardHistory::instance().loadFullImage(widget->getItem().id);

        if (selected == actPaste) {
            if (!img.isNull()) { emit pasteItemRequested(img); accept(); }
        } else if (selected == actViewer) {
            if (!img.isNull()) { emit openInViewerRequested(img); accept(); }
        } else if (selected == actDoc) {
            if (!img.isNull()) { emit openAsDocumentRequested(img); accept(); }
        } else if (selected == actPin) {
            ClipboardHistory::instance().togglePin(widget->getItem().id);
        } else if (selected == actDelete) {
            ClipboardHistory::instance().deleteItem(widget->getItem().id);
        }
    });

    mainLayout->addWidget(m_itemsList, 1);

    m_statusLabel = new QLabel("Двойной клик — вставить | Правый клик — действия", this);
    m_statusLabel->setStyleSheet("color: #777777; font-size: 11px;");
    mainLayout->addWidget(m_statusLabel);
}

void ClipboardHistoryDialog::reloadItems() {
    m_itemsList->clear();
    QString filter = m_searchEdit->text().trimmed();

    const auto& items = ClipboardHistory::instance().getItems();
    for (const auto& item : items) {
        QString dimStr = QString("%1x%2").arg(item.dimensions.width()).arg(item.dimensions.height());
        QString dateStr = item.timestamp.toString("dd.MM.yyyy");

        if (!filter.isEmpty() && !dimStr.contains(filter, Qt::CaseInsensitive) && !dateStr.contains(filter, Qt::CaseInsensitive)) {
            continue;
        }

        auto* listItem = new QListWidgetItem(m_itemsList);
        listItem->setSizeHint(QSize(400, 72));

        auto* widget = new ClipboardItemWidget(item, m_itemsList);
        m_itemsList->setItemWidget(listItem, widget);
    }
}

} // namespace QuickCanvas
