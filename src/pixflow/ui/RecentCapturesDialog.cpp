#include "RecentCapturesDialog.h"
#include "../platform/windows/WindowsPlatform.h"
#include <QFile>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

namespace QuickCanvas {

RecentCapturesDialog::RecentCapturesDialog(AutosaveManager* autosaveManager, QWidget* parent)
    : QDialog(parent), m_autosaveManager(autosaveManager) {
    setWindowTitle("Недавние снимки и проекты (QuickCanvas)");
    resize(500, 500);
    setStyleSheet("background-color: #16171b; color: #ffffff;");
    setupUI();
    loadProjects();

    WindowsPlatform::applyDarkTitleBar((HWND)winId());
}

void RecentCapturesDialog::setupUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto* lblTitle = new QLabel("Недавние снимки экрана (Автосохранение):", this);
    lblTitle->setStyleSheet("font-weight: 600; font-size: 13px;");
    layout->addWidget(lblTitle);

    m_listWidget = new QListWidget(this);
    m_listWidget->setStyleSheet("QListWidget { background-color: #1a1b1f; border: 1px solid #28292e; border-radius: 6px; } QListWidget::item:selected { background-color: #2b394e; border: 1px solid #0078d4; border-radius: 4px; }");

    connect(m_listWidget, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        QString path = item->data(Qt::UserRole).toString();
        if (!path.isEmpty()) {
            emit openProjectRequested(path);
            accept();
        }
    });

    layout->addWidget(m_listWidget, 1);

    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();
    auto* btnClose = new QPushButton("Закрыть", this);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(btnClose);
    layout->addLayout(btnLayout);
}

void RecentCapturesDialog::loadProjects() {
    m_listWidget->clear();
    if (!m_autosaveManager) return;

    auto projects = m_autosaveManager->getRecentProjects();
    for (const auto& proj : projects) {
        auto* item = new QListWidgetItem(m_listWidget);
        item->setSizeHint(QSize(460, 60));
        item->setData(Qt::UserRole, proj.filePath);

        auto* widget = new QWidget(m_listWidget);
        auto* l = new QHBoxLayout(widget);
        l->setContentsMargins(4, 4, 4, 4);

        auto* thumbLbl = new QLabel(widget);
        thumbLbl->setFixedSize(60, 45);
        thumbLbl->setStyleSheet("background-color: #22242a; border-radius: 3px;");
        if (QFile::exists(proj.thumbnailPath)) {
            thumbLbl->setPixmap(QPixmap(proj.thumbnailPath).scaled(60, 45, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }

        auto* textLbl = new QLabel(QString("%1\n%2").arg(proj.title, proj.timestamp.toString("dd.MM.yyyy HH:mm:ss")), widget);
        textLbl->setStyleSheet("color: #e0e0e0;");

        l->addWidget(thumbLbl);
        l->addWidget(textLbl, 1);

        m_listWidget->setItemWidget(item, widget);
    }
}

} // namespace QuickCanvas
