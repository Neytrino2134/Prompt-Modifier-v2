#include "ApiKeyDialog.h"
#include "VectorIcons.h"
#include "../services/GeminiClient.h"
#include <QDesktopServices>
#include <QUrl>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

ApiKeyDialog::ApiKeyDialog(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("API Key & AI Settings");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumWidth(500);
    setStyleSheet(
        "QDialog { background-color: #14171f; color: #d0d7de; font-family: 'Segoe UI', sans-serif; font-size: 13px; border: 1px solid #334155; border-radius: 8px; }"
        "QLineEdit { background-color: #1e2433; color: #e2e8f0; border: 1px solid #334155; border-radius: 4px; padding: 8px; font-family: monospace; }"
        "QLineEdit:focus { border: 1px solid #38bdf8; }"
        "QPushButton { background-color: #0284c7; color: #ffffff; border: none; border-radius: 4px; padding: 8px 18px; font-weight: bold; }"
        "QPushButton:hover { background-color: #0369a1; }"
        "QPushButton#secondaryBtn { background-color: #334155; color: #cbd5e1; }"
        "QPushButton#secondaryBtn:hover { background-color: #475569; }"
        "QLabel { color: #94a3b8; }"
    );

    setupUi();
}

void ApiKeyDialog::setupUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 16);
    layout->setSpacing(12);

    // Custom Flat Draggable Header
    auto* headerBox = new QWidget(this);
    headerBox->setFixedHeight(32);
    headerBox->setStyleSheet("background: transparent;");
    auto* headerLayout = new QHBoxLayout(headerBox);
    headerLayout->setContentsMargins(4, 0, 0, 0);
    headerLayout->setSpacing(8);

    auto* iconLabel = new QLabel(headerBox);
    iconLabel->setPixmap(VectorIcons::getPixmap(IconType::SparkleLogo, 16, "#38bdf8"));
    headerLayout->addWidget(iconLabel);

    auto* titleLabel = new QLabel("Google Gemini API Configuration", headerBox);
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
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    headerLayout->addWidget(closeBtn);

    layout->addWidget(headerBox);

    auto* desc = new QLabel("Enter your Google Gemini API key to enable AI image generation (Imagen 3), prompt enhancement, vision analysis and inpainting.", this);
    desc->setWordWrap(true);
    layout->addWidget(desc);

    layout->addWidget(new QLabel("Gemini API Key:", this));
    m_apiKeyEdit = new QLineEdit(this);
    m_apiKeyEdit->setEchoMode(QLineEdit::Password);
    m_apiKeyEdit->setPlaceholderText("AIzaSy...");
    m_apiKeyEdit->setText(Services::GeminiClient::instance().getApiKey());
    layout->addWidget(m_apiKeyEdit);

    auto* linkBtn = new QPushButton("🌐 Get Free API Key (Google AI Studio)", this);
    linkBtn->setObjectName("secondaryBtn");
    connect(linkBtn, &QPushButton::clicked, []() {
        QDesktopServices::openUrl(QUrl("https://aistudio.google.com/app/apikey"));
    });
    layout->addWidget(linkBtn);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    layout->addStretch();

    auto* btnLayout = new QHBoxLayout();
    m_testBtn = new QPushButton("⚡ Test Connection", this);
    m_testBtn->setObjectName("secondaryBtn");
    connect(m_testBtn, &QPushButton::clicked, this, &ApiKeyDialog::onTestConnection);
    btnLayout->addWidget(m_testBtn);

    btnLayout->addStretch();

    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setObjectName("secondaryBtn");
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(m_cancelBtn);

    m_saveBtn = new QPushButton("Save Key", this);
    connect(m_saveBtn, &QPushButton::clicked, this, &ApiKeyDialog::onSaveAndClose);
    btnLayout->addWidget(m_saveBtn);

    layout->addLayout(btnLayout);
}

void ApiKeyDialog::onTestConnection() {
    QString key = m_apiKeyEdit->text().trimmed();
    if (key.isEmpty()) {
        m_statusLabel->setStyleSheet("color: #f87171;");
        m_statusLabel->setText("Please enter an API key first.");
        return;
    }

    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("Connecting to Google Gemini 2.0 API...");
    m_testBtn->setEnabled(false);

    Services::GeminiClient::instance().setApiKey(key);
    Services::GeminiClient::instance().testConnection([this](bool success, const QString& msg) {
        m_testBtn->setEnabled(true);
        if (success) {
            m_statusLabel->setStyleSheet("color: #4ade80;");
            m_statusLabel->setText("✅ " + msg);
        } else {
            m_statusLabel->setStyleSheet("color: #f87171;");
            m_statusLabel->setText("❌ " + msg);
        }
    });
}

void ApiKeyDialog::onSaveAndClose() {
    Services::GeminiClient::instance().setApiKey(m_apiKeyEdit->text().trimmed());
    accept();
}

void ApiKeyDialog::mousePressEvent(QMouseEvent* event) {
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

void ApiKeyDialog::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragPos);
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void ApiKeyDialog::mouseReleaseEvent(QMouseEvent* event) {
    m_isDragging = false;
    QDialog::mouseReleaseEvent(event);
}

} // namespace UI
