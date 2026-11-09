#include "ScreenshotSettingsPanel.h"
#include "ScreenshotSettings.h"
#include "app/ShortcutRegistry.h"
#include "app/DialogChrome.h"
#include <QShowEvent>
#include <QTimer>
#include <QButtonGroup>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QUrl>
#include <algorithm>
#include <QVBoxLayout>

namespace ScreenshotTool {
namespace {
// One hotkey row: label, editor bound to a registry command, reset to default.
void addHotkeyRow(QGridLayout* grid, int row, const QString& title, const QString& id, QLabel* status, QWidget* owner) {
    grid->addWidget(new QLabel(title, owner), row, 0);
    auto* edit = new QKeySequenceEdit(owner);
    edit->setMaximumSequenceLength(1);
    auto* reset = new QPushButton(QStringLiteral("Сбросить"), owner);
    grid->addWidget(edit, row, 1);
    grid->addWidget(reset, row, 2);
    auto& registry = UI::ShortcutRegistry::instance();
    const auto* command = registry.command(id);
    if (!command) { edit->setEnabled(false); reset->setEnabled(false); return; }
    const auto show = [edit, id] {
        const auto* current = UI::ShortcutRegistry::instance().command(id);
        QSignalBlocker block(edit);
        edit->setKeySequence(current && !current->keys.isEmpty() ? current->keys.first() : QKeySequence());
    };
    show();
    const auto assign = [&registry, id, status, show](const QList<QKeySequence>& keys) {
        QString error;
        if (registry.setKeys(id, keys, &error)) status->clear();
        else status->setText(error.isEmpty() ? QStringLiteral("Сочетание недоступно") : error);
        show();
    };
    QObject::connect(edit, &QKeySequenceEdit::editingFinished, owner, [edit, assign] {
        const auto keys = edit->keySequence();
        if (!keys.isEmpty()) assign({keys});
    });
    QObject::connect(reset, &QPushButton::clicked, owner, [id, assign] {
        const auto* current = UI::ShortcutRegistry::instance().command(id);
        if (current) assign(current->defaults);
    });
    QObject::connect(&registry, &UI::ShortcutRegistry::changed, owner, show);
}
}

ScreenshotSettingsPanel::ScreenshotSettingsPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto* keys = new QGroupBox(QStringLiteral("Глобальные горячие клавиши"), this);
    auto* keysLayout = new QGridLayout(keys);
    keysLayout->setColumnStretch(1, 1);
    auto* status = new QLabel(keys);
    status->setStyleSheet("color:#f87171;");
    status->setWordWrap(true);
    addHotkeyRow(keysLayout, 0, QStringLiteral("Скриншот области"), Settings::AreaCommandId, status, keys);
    addHotkeyRow(keysLayout, 1, QStringLiteral("Скриншот полного экрана"), Settings::ScreenCommandId, status, keys);
    keysLayout->addWidget(status, 2, 0, 1, 3);
    layout->addWidget(keys);

    auto* display = new QGroupBox(QStringLiteral("Полный экран: какой дисплей снимать"), this);
    auto* displayLayout = new QVBoxLayout(display);
    m_display = new QComboBox(display);
    m_display->addItem(QStringLiteral("Дисплей 1 (основной)"), Settings::DisplayFirst);
    m_display->addItem(QStringLiteral("Дисплей 2"), Settings::DisplaySecond);
    m_display->addItem(QStringLiteral("Оба дисплея"), Settings::DisplayBoth);
    m_display->setCurrentIndex(std::max(0, m_display->findData(Settings::display())));
    connect(m_display, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this] { Settings::setDisplay(m_display->currentData().toInt()); });
    displayLayout->addWidget(m_display);
    auto* note = new QLabel(QStringLiteral("Подключено дисплеев: %1. Если второго дисплея нет, снимается основной.")
                                .arg(QGuiApplication::screens().size()), display);
    note->setWordWrap(true);
    displayLayout->addWidget(note);
    layout->addWidget(display);

    auto* folder = new QGroupBox(QStringLiteral("Папка для скриншотов"), this);
    auto* folderLayout = new QGridLayout(folder);
    folderLayout->setColumnStretch(1, 1);
    m_defaultFolder = new QRadioButton(QStringLiteral("По умолчанию (Документы)"), folder);
    m_customFolder = new QRadioButton(QStringLiteral("Своя папка"), folder);
    auto* group = new QButtonGroup(folder);
    group->addButton(m_defaultFolder);
    group->addButton(m_customFolder);
    auto* defaultPath = new QLabel(Settings::defaultFolder(), folder);
    defaultPath->setWordWrap(true);
    defaultPath->setStyleSheet("color:#90abc7;");
    m_folderEdit = new QLineEdit(Settings::customFolder(), folder);
    auto* browse = new QPushButton(QStringLiteral("Обзор…"), folder);
    auto* open = new QPushButton(QStringLiteral("Открыть папку"), folder);
    folderLayout->addWidget(m_defaultFolder, 0, 0, 1, 3);
    folderLayout->addWidget(defaultPath, 1, 0, 1, 3);
    folderLayout->addWidget(m_customFolder, 2, 0, 1, 3);
    folderLayout->addWidget(m_folderEdit, 3, 0, 1, 2);
    folderLayout->addWidget(browse, 3, 2);
    folderLayout->addWidget(open, 4, 0, 1, 3, Qt::AlignLeft);
    layout->addWidget(folder);
    layout->addStretch();

    const bool custom = Settings::customFolderEnabled();
    m_customFolder->setChecked(custom);
    m_defaultFolder->setChecked(!custom);
    m_folderEdit->setEnabled(custom);
    browse->setEnabled(custom);
    connect(m_customFolder, &QRadioButton::toggled, this, [this, browse](bool on) {
        m_folderEdit->setEnabled(on);
        browse->setEnabled(on);
        applyFolder();
    });
    connect(m_folderEdit, &QLineEdit::editingFinished, this, &ScreenshotSettingsPanel::applyFolder);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString start = m_folderEdit->text().isEmpty() ? Settings::defaultFolder() : m_folderEdit->text();
        const QString chosen = QFileDialog::getExistingDirectory(this, QStringLiteral("Папка для скриншотов"), start);
        if (chosen.isEmpty()) return;
        m_folderEdit->setText(QDir::toNativeSeparators(chosen));
        applyFolder();
    });
    connect(open, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(Settings::folder())); });
}

void ScreenshotSettingsPanel::applyFolder() {
    Settings::setCustomFolder(m_customFolder->isChecked(), m_folderEdit->text());
}

ScreenshotSettingsWindow::ScreenshotSettingsWindow(QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setObjectName("screenshotSettingsWindow");
    setWindowTitle(QStringLiteral("Screenshot Settings"));
    setAttribute(Qt::WA_QuitOnClose, false);
    setMinimumWidth(540);
    // Dark from the very first frame: no white native background while the window is created.
    QPalette dark = palette();
    dark.setColor(QPalette::Window, QColor("#0f1926"));
    dark.setColor(QPalette::Base, QColor("#142438"));
    dark.setColor(QPalette::WindowText, QColor("#dce8f5"));
    dark.setColor(QPalette::Text, QColor("#dce8f5"));
    setPalette(dark);
    setAutoFillBackground(true);
    setWindowOpacity(0);
    setStyleSheet("QDialog#screenshotSettingsWindow {background:#0f1926;color:#dce8f5;}");
    // Same custom title bar, outline and rounded corners as the other Prompt Modifier windows.
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(new UI::DialogTitleBar(this));
    // Styles apply to the body only, so the title bar keeps its own look.
    auto* host = new QWidget(this);
    host->setObjectName("screenshotSettingsBody");
    host->setStyleSheet(
        "QWidget#screenshotSettingsBody {background:#0f1926;}"
        "#screenshotSettingsBody QLabel,#screenshotSettingsBody QRadioButton {color:#dce8f5;background:transparent;}"
        "#screenshotSettingsBody QGroupBox {border:1px solid #2a3f58;border-radius:8px;margin-top:14px;padding:12px 10px 10px 10px;color:#dce8f5;font-weight:600;}"
        "#screenshotSettingsBody QGroupBox::title {subcontrol-origin:margin;left:10px;padding:0 4px;}"
        "#screenshotSettingsBody QLineEdit,#screenshotSettingsBody QComboBox,#screenshotSettingsBody QKeySequenceEdit {background:#142438;color:#dce8f5;border:1px solid #354b64;border-radius:5px;padding:4px 6px;}"
        "#screenshotSettingsBody QComboBox QAbstractItemView {background:#142438;color:#dce8f5;selection-background-color:#007dbd;}"
        "#screenshotSettingsBody QPushButton {background:#17314a;color:#dce8f5;border:0;border-radius:5px;padding:6px 12px;}"
        "#screenshotSettingsBody QPushButton:hover {background:#007dbd;} #screenshotSettingsBody QPushButton:disabled {color:#6b7f95;}");
    auto* body = new QVBoxLayout(host);
    body->setContentsMargins(16, 14, 16, 14);
    body->addWidget(new ScreenshotSettingsPanel(host));
    auto* close = new QPushButton(QStringLiteral("Закрыть"), host);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    body->addWidget(close, 0, Qt::AlignRight);
    outer->addWidget(host, 1);
    resize(560, 620);
}

void ScreenshotSettingsWindow::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    // Reveal after the first paint, so the window never flashes white.
    QTimer::singleShot(40, this, [this] { setWindowOpacity(1); });
}
}
