#include "HistoryModal.h"
#include "VectorIcons.h"
#include "../services/GenerationQueue.h"
#include <QFileInfo>
#include <QDateTime>
#include <QMessageBox>
#include <QJsonDocument>
#include <QMenu>
#include <QClipboard>
#include <QGuiApplication>
#include <QFileDialog>
#include "ImageViewerModal.h"
#include "../services/FrameExport.h"
#include "../services/PreviewImageCache.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

HistoryModal::HistoryModal(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Generation History & Timeline");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    resize(850, 600);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; border: 1px solid #334155; border-radius: 8px; }"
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
    auto reload = [this] {
        m_items.clear();
        for(const auto& task:Services::GenerationQueue::instance().history()) {
            const double seconds=task.started.msecsTo(task.finished)/1000.0;
            m_items.push_back({task.id,task.prompt,task.model,task.finished.toLocalTime().toString("yyyy-MM-dd HH:mm:ss"),task.output,seconds});
            auto& item=m_items.back();item.imagePaths=task.outputs;if(item.imagePaths.isEmpty() && !task.output.isEmpty())item.imagePaths<<task.output;
            item.provider=task.provider;item.owner=task.owner;item.frame=task.frame;item.requestSnapshot=task.requestSnapshot;
        }
        onSearchChanged(m_searchEdit->text());
    };
    connect(&Services::GenerationQueue::instance(), &Services::GenerationQueue::changed, this, reload);
    reload();
    m_listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_listWidget,&QListWidget::customContextMenuRequested,this,[this](const QPoint& position){
        const int row=m_listWidget->row(m_listWidget->itemAt(position));if(row<0 || row>=int(m_filteredItems.size()))return;
        const auto item=m_filteredItems[row];QMenu menu(this);
        QStringList paths=item.imagePaths;if(paths.isEmpty() && !item.imagePath.isEmpty())paths<<item.imagePath;
        if(!paths.isEmpty()) {
            menu.addAction("View originals",[this,paths]{auto* viewer=new ImageViewerModal(paths,0,this);viewer->setAttribute(Qt::WA_DeleteOnClose);viewer->show();});
            auto* restore=menu.addMenu("Restore original to canvas");
            for(int i=0;i<paths.size();++i)restore->addAction(QString("%1 — %2").arg(i+1).arg(QFileInfo(paths[i]).fileName()),[this,path=paths[i],prompt=item.prompt]{emit restoreToCanvasRequested(path,prompt);});
            menu.addAction("Export all originals as ZIP...",[this,paths]{const auto destination=QFileDialog::getSaveFileName(this,"Export history originals","generation.zip","ZIP archive (*.zip)");if(destination.isEmpty())return;QVector<Services::ExportFrame> frames;for(int i=0;i<paths.size();++i)frames.push_back({i+1,paths[i]});const auto result=Services::exportFramesZip(frames,destination);if(!result.error.isEmpty())QMessageBox::warning(this,"Export failed",result.error);});
            menu.addAction("Copy original paths",[paths]{QGuiApplication::clipboard()->setText(paths.join('\n'));});
        }
        if(!item.requestSnapshot.isEmpty() && !paths.isEmpty())menu.addAction("Restore request settings to AI Image Editor",[this,item,paths]{emit restoreToCanvasRequested(paths.first(),item.prompt,item.requestSnapshot);});
        menu.addAction("Copy prompt",[item]{QGuiApplication::clipboard()->setText(item.prompt);});
        if(!item.requestSnapshot.isEmpty())menu.addAction("Copy request recipe",[item]{QGuiApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(item.requestSnapshot).toJson(QJsonDocument::Indented)));});
        menu.addSeparator();menu.addAction("Remove history entry",[item]{Services::GenerationQueue::instance().removeHistory(item.id);});
        menu.exec(m_listWidget->viewport()->mapToGlobal(position));
    });
    connect(m_listWidget, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const int row=m_listWidget->row(item);
        if(row>=0 && row<int(m_filteredItems.size())) {
            const auto& item=m_filteredItems[row];auto paths=item.imagePaths;if(paths.isEmpty() && !item.imagePath.isEmpty())paths<<item.imagePath;
            if(!paths.isEmpty()){auto* viewer=new ImageViewerModal(paths,0,this);viewer->setAttribute(Qt::WA_DeleteOnClose);viewer->show();}
        }
    });
}

void HistoryModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 14);
    mainLayout->setSpacing(12);

    // Custom Flat Draggable Header
    auto* headerBox = new QWidget(this);
    headerBox->setFixedHeight(32);
    headerBox->setStyleSheet("background: transparent;");
    auto* headerLayout = new QHBoxLayout(headerBox);
    headerLayout->setContentsMargins(4, 0, 0, 0);
    headerLayout->setSpacing(8);

    auto* iconLabel = new QLabel(headerBox);
    iconLabel->setPixmap(VectorIcons::getPixmap(IconType::HistoryClock, 16, "#38bdf8"));
    headerLayout->addWidget(iconLabel);

    auto* titleLabel = new QLabel("Generation History & Timeline", headerBox);
    titleLabel->setStyleSheet("font-size: 13px; font-weight: bold; color: #f1f5f9; background: transparent;");
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();

    auto* closeBtn = new QPushButton("✕", headerBox);
    closeBtn->setFixedSize(26, 24);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setStyleSheet(
        "QPushButton { background: rgba(30, 41, 59, 0.6); color: #94a3b8; border-radius: 4px; font-size: 12px; font-weight: bold; padding: 0; border: none; }"
        "QPushButton:hover { background: #ef4444; color: #ffffff; }"
    );
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    headerLayout->addWidget(closeBtn);

    mainLayout->addWidget(headerBox);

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
    m_listWidget->setIconSize(QSize(60, 60));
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

void HistoryModal::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
#ifdef _WIN32
        ReleaseCapture();
        SendMessage(reinterpret_cast<HWND>(winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        event->accept();
        return;
#else
        m_isDragging = true;
        m_dragPos = event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
        return;
#endif
    }
    QDialog::mousePressEvent(event);
}

void HistoryModal::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragPos);
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void HistoryModal::mouseReleaseEvent(QMouseEvent* event) {
    m_isDragging = false;
    QDialog::mouseReleaseEvent(event);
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
            if (it.prompt.toLower().contains(lower) || it.model.toLower().contains(lower) || it.imagePaths.join('\n').toLower().contains(lower) || it.imagePath.toLower().contains(lower) || it.provider.toLower().contains(lower) || it.owner.toLower().contains(lower)) {
                m_filteredItems.push_back(it);
            }
        }
    }
    refreshList();
}

void HistoryModal::onClearHistory() {
    Services::GenerationQueue::instance().clearHistory();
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
        auto* row=m_listWidget->item(m_listWidget->count()-1);
        row->setToolTip(QString("Provider: %1\nOrigin: %2\nFrame: %3\nOriginal outputs: %4\n%5").arg(item.provider,item.owner).arg(item.frame+1).arg(item.imagePaths.size()).arg(item.imagePaths.join('\n')));
        if (!item.imagePath.isEmpty() && QFile::exists(item.imagePath)) {
            QPixmap pix=QPixmap::fromImage(Services::PreviewImageCache::instance().get(item.imagePath,60));
            if (!pix.isNull()) {
                row->setIcon(QIcon(pix.scaled(60, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
            }
        }
    }

    if (m_statsLabel) {
        m_statsLabel->setText(QString("Total items: %1 | Total render time: %2s")
                                .arg(m_filteredItems.size())
                                .arg(totalSec, 0, 'f', 1));
    }
}

} // namespace UI
