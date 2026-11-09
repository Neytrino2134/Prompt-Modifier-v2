#include "ScreenshotToast.h"
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace ScreenshotTool {
namespace {
QPointer<QWidget> g_toast;

void revealFile(const QString& path) {
    // Explorer opens the folder with the new file selected.
    QProcess::startDetached("explorer.exe", {"/select," + QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath())});
}
}

void showSavedToast(const QString& message, const QString& filePath) {
    if (g_toast) g_toast->deleteLater();
    auto* toast = new QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    g_toast = toast;
    toast->setAttribute(Qt::WA_ShowWithoutActivating);
    toast->setAttribute(Qt::WA_DeleteOnClose);
    toast->setAttribute(Qt::WA_QuitOnClose, false);
    toast->setObjectName("screenshotToast");
    toast->setStyleSheet(
        "QWidget#screenshotToast {background:#111c2b;border:1px solid #354b64;border-left:3px solid #34d399;border-radius:9px;}"
        "QLabel {background:transparent;color:#e2e8f0;border:none;}"
        "QPushButton {background:#1e3048;color:#7dd3fc;border:1px solid #354c68;border-radius:5px;padding:5px 10px;}"
        "QPushButton:hover {background:#29425e;border-color:#38bdf8;}");
    auto* layout = new QVBoxLayout(toast);
    layout->setContentsMargins(12, 10, 10, 10);
    layout->setSpacing(6);
    auto* top = new QHBoxLayout;
    auto* label = new QLabel(message, toast);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    top->addWidget(label, 1);
    auto* close = new QPushButton(QStringLiteral("×"), toast);
    close->setFixedSize(24, 24);
    close->setStyleSheet("padding:0;background:transparent;border:none;color:#94a3b8;font-size:18px;");
    QObject::connect(close, &QPushButton::clicked, toast, &QWidget::close);
    top->addWidget(close, 0, Qt::AlignTop);
    layout->addLayout(top);
    if (!filePath.isEmpty()) {
        auto* name = new QLabel(QFileInfo(filePath).fileName(), toast);
        name->setStyleSheet("color:#94a3b8;");
        layout->addWidget(name);
        auto* open = new QPushButton(QStringLiteral("Открыть папку"), toast);
        open->setCursor(Qt::PointingHandCursor);
        QObject::connect(open, &QPushButton::clicked, toast, [toast, filePath] { revealFile(filePath); toast->close(); });
        layout->addWidget(open, 0, Qt::AlignLeft);
    }
    toast->setFixedWidth(340);
    toast->adjustSize();
    if (auto* screen = QGuiApplication::primaryScreen()) {
        const QRect area = screen->availableGeometry();
        toast->move(area.right() - toast->width() - 16, area.bottom() - toast->height() - 16);
    }
    toast->show();
    QTimer::singleShot(7000, toast, &QWidget::close);
}
}
