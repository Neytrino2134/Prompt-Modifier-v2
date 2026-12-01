#include "DownloadSortNotice.h"

#include <QCursor>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace ClipboardHubTool {
QWidget* showDownloadSortNotice(const QString& message, const QString& file, QWidget* previous) {
    if (previous) previous->close();
    auto* card = new QFrame(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                                        Qt::WindowDoesNotAcceptFocus);
    card->setObjectName("downloadSortToast");
    card->setAttribute(Qt::WA_ShowWithoutActivating);
    card->setAttribute(Qt::WA_DeleteOnClose);
    card->setAttribute(Qt::WA_QuitOnClose, false);
    card->setFixedWidth(355);
    card->setStyleSheet("QFrame#downloadSortToast{background:#142338;border:1px solid #345270;border-left:3px solid #38bdf8;}"
                        "QLabel{color:#e2ecfa;background:transparent;}"
                        "QPushButton{background:#164666;color:#e2ecfa;border:1px solid #347da4;"
                        "border-radius:5px;padding:5px 12px;} QPushButton:hover{background:#1e648c;}");
    auto* body = new QVBoxLayout(card);
    body->setContentsMargins(14, 10, 12, 10);
    auto* heading = new QLabel("Clipboard HUB · Сортировщик", card);
    heading->setStyleSheet("font-weight:600;color:#7dd3fc;");
    body->addWidget(heading);
    auto* summary = new QLabel(message, card);
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    body->addWidget(summary);
    if (!file.isEmpty()) {
        auto* open = new QPushButton("Открыть папку", card);
        open->setCursor(Qt::PointingHandCursor);
        body->addWidget(open, 0, Qt::AlignLeft);
        QObject::connect(open, &QPushButton::clicked, card, [card, file] {
            if (QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath()))) card->close();
        });
    }
    card->adjustSize();
    auto* screen = QGuiApplication::primaryScreen();
    if (screen) {
        const auto area = screen->availableGeometry();
        card->move(area.right() - card->width() - 14, area.bottom() - card->height() - 14);
    }
    QTimer::singleShot(6500, card, &QWidget::close);
    card->show();
    return card;
}
}
