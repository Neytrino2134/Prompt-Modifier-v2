#include "ApiKeyDialog.h"
#include "../services/GeminiClient.h"
#include <QDesktopServices>
#include <QUrl>

namespace UI {

ApiKeyDialog::ApiKeyDialog(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("API Key & AI Settings");
    setMinimumWidth(480);
    setStyleSheet(
        "QDialog { background-color: #14171f; color: #d0d7de; font-family: 'Segoe UI', sans-serif; font-size: 13px; }"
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
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(14);

    auto* header = new QLabel("<h3>🔑 Google Gemini API Configuration</h3>", this);
    layout->addWidget(header);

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

} // namespace UI
