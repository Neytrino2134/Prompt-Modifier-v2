#include "ShortcutRegistry.h"
#include "DialogChrome.h"
#include "HelpModal.h"
#include <QHeaderView>
#include <QScrollArea>
#include <QDesktopServices>
#include <QUrl>
#include <QGraphicsDropShadowEffect>
#include <QClipboard>
#include <QApplication>

#include "VectorIcons.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

HelpModal::HelpModal(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Help & Shortcuts Reference");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    resize(800, 760);
    setMinimumSize(720, 600);
    setupUI();
    Design::applyDialog(this);
}

void HelpModal::setupUI() {
    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 14);
    mainLayout->setSpacing(10);

    mainLayout->addWidget(new DialogTitleBar(this));

    // Tabs
    auto tabs = new QTabWidget(this);
    tabs->addTab(createShortcutsTab(), "⌨️ Keyboard Shortcuts");
    tabs->addTab(createLinksTab(), "🌐 Useful Links & Resources");
    mainLayout->addWidget(tabs, 1);
}

void HelpModal::mousePressEvent(QMouseEvent* event) {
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

void HelpModal::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragPos);
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void HelpModal::mouseReleaseEvent(QMouseEvent* event) {
    m_isDragging = false;
    QDialog::mouseReleaseEvent(event);
}

void HelpModal::addShortcutSection(QVBoxLayout* layout, const QString& title, const std::vector<std::pair<QString, QString>>& shortcuts) {
    auto secLabel = new QLabel(QString("<b>%1</b>").arg(Design::plainLabel(title)));
    secLabel->setStyleSheet("color: #00d2ff; font-size: 13px; margin-top: 12px; margin-bottom: 4px; border-bottom: 1px solid #1e293b; padding-bottom: 4px;");
    layout->addWidget(secLabel);

    for (const auto& pair : shortcuts) {
        auto row = new QWidget();
        auto rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(4, 2, 4, 2);

        auto descLabel = new QLabel(pair.first, row);
        descLabel->setStyleSheet("color: #cbd5e1; font-size: 12px;");
        rowLayout->addWidget(descLabel);

        rowLayout->addStretch();

        auto keyLabel = new QLabel(pair.second, row);
        keyLabel->setStyleSheet("background-color: #1e293b; color: #38bdf8; font-family: monospace; font-size: 11px; font-weight: bold; padding: 3px 8px; border-radius: 4px; border: 1px solid #334155;");
        rowLayout->addWidget(keyLabel);

        layout->addWidget(row);
    }
}

QWidget* HelpModal::createShortcutsTab() {
    return ShortcutRegistry::instance().createEditor(this,true);
}

QWidget* HelpModal::createLinksTab() {
    auto scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setStyleSheet("QScrollArea { border: none; background: transparent; }");

    auto container = new QWidget();
    auto layout = new QVBoxLayout(container);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    auto addLinkCard = [layout, this](const QString& title, const QString& desc, const QString& url, const QString& color) {
        auto card = new QWidget();
        card->setStyleSheet(
            QString("QWidget { background: #131926; border: 1px solid #1f293d; border-radius: 8px; padding: 6px; }"
                    "QWidget:hover { border-color: %1; background: #1a2234; }").arg(color)
        );

        auto cardLayout = new QHBoxLayout(card);
        cardLayout->setContentsMargins(10, 8, 10, 8);

        auto infoBox = new QVBoxLayout();
        infoBox->setSpacing(2);

        auto titleLabel = new QLabel(QString("<b>%1</b> <span style='color:#64748b; font-size:11px;'>[%2]</span>").arg(title, desc));
        titleLabel->setStyleSheet("color: #f1f5f9; font-size: 13px;");
        infoBox->addWidget(titleLabel);

        auto urlLabel = new QLabel(url);
        urlLabel->setStyleSheet("color: #38bdf8; font-family: monospace; font-size: 11px;");
        infoBox->addWidget(urlLabel);

        cardLayout->addLayout(infoBox, 1);

        auto copyBtn = new QPushButton("📋 Copy");
        copyBtn->setStyleSheet("QPushButton { background: #1e293b; color: #cbd5e1; border: 1px solid #334155; border-radius: 4px; padding: 4px 10px; font-size: 11px; font-weight: bold; } QPushButton:hover { background: #0284c7; color: #ffffff; }");
        connect(copyBtn, &QPushButton::clicked, [url, this]() {
            QApplication::clipboard()->setText(url);
        });
        cardLayout->addWidget(copyBtn);

        auto openBtn = new QPushButton("↗ Open");
        openBtn->setStyleSheet("QPushButton { background: #0284c7; color: #ffffff; border-radius: 4px; padding: 4px 12px; font-size: 11px; font-weight: bold; } QPushButton:hover { background: #0369a1; }");
        connect(openBtn, &QPushButton::clicked, [url]() {
            QDesktopServices::openUrl(QUrl(url));
        });
        cardLayout->addWidget(openBtn);

        layout->addWidget(card);
    };

    auto socHeader = new QLabel("<b>COMMUNITY & SOCIALS</b>");
    socHeader->setStyleSheet("color: #f43f5e; font-size: 12px; font-weight: bold; margin-top: 6px;");
    layout->addWidget(socHeader);

    addLinkCard("MurcelloNovaes", "YouTube Channel", "https://www.youtube.com/@MurcelloNovaes", "#f43f5e");
    addLinkCard("MeowMasterArt", "Linktree & Art Portfolio", "https://linktr.ee/meowmasterart", "#10b981");
    addLinkCard("Telegram Channel", "News & Updates", "https://t.me/+h0YEu0nx9QdhMDNi", "#38bdf8");
    addLinkCard("Telegram Group", "Discussion & Prompt Sharing", "https://t.me/+tyQLGFxiEbRhMDdi", "#0ea5e9");

    auto gitHeader = new QLabel("<b>PROJECTS & DOCUMENTATION</b>");
    gitHeader->setStyleSheet("color: #a855f7; font-size: 12px; font-weight: bold; margin-top: 14px;");
    layout->addWidget(gitHeader);

    addLinkCard("Script Modifier", "GitHub Pages Live App", "https://neytrino2134.github.io/Script-Modifier/", "#a855f7");
    addLinkCard("Prompt Modifier Repository", "GitHub Source Code", "https://github.com/Neytrino2134/Prompt-Modifier-v2", "#00d2ff");

    layout->addStretch();

    scrollArea->setWidget(container);
    return scrollArea;
}

} // namespace UI
