#include "ApiKeysWindow.h"
#include "CollapsibleSection.h"
#include "DialogChrome.h"
#include "UiDesign.h"
#include "VectorIcons.h"
#include "../services/GeminiClient.h"
#include "../services/TripoClient.h"
#include <QSettings>

namespace UI {

ApiKeysWindow::ApiKeysWindow(QWidget* parent) : QDialog(parent) {
    setWindowTitle("API Keys & Authentication");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumWidth(640);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(12);
    layout->setSizeConstraint(QLayout::SetFixedSize); // window hugs its content
    layout->addWidget(new DialogTitleBar(this));

    auto* heading = new QLabel("API Keys", this);
    heading->setStyleSheet("font-size:24px;font-weight:600;color:#e2ecfa;");
    auto* detail = new QLabel("Keys for AI providers and 3D generation. Stored securely in system settings.", this);
    detail->setWordWrap(true);
    detail->setStyleSheet("color:#90abc7;font-size:12px;");
    layout->addWidget(heading);
    layout->addWidget(detail);

    auto* group = new QGroupBox("AI Engine Keys & Authentication", this);
    auto* groupLayout = new QVBoxLayout(group);
    groupLayout->setSpacing(18);
    m_fields = ApiKeyFields::build(group, groupLayout);
    layout->addWidget(collapsibleGroup(group, this,
        "Keys for AI providers and 3D generation. Stored securely in system settings.",
        VectorIcons::getPixmap(IconType::SparkleLogo, 28, "#52c5ec")));

    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* close = new QPushButton("Close", this);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    Design::applyDialog(this);
    m_fields.reload();

    // Every edit is stored at once and mirrored into any open Settings window.
    const auto store = [this](QLineEdit* edit, const char* key) {
        connect(edit, &QLineEdit::textChanged, this, [this, key](const QString& text) {
            QSettings("PromptModifier2", "PromptModifierApp").setValue(key, text.trimmed());
            if (QByteArray(key) == "gemini_api_key")
                Services::GeminiClient::instance().setApiKey(text.trimmed());
            else if (QByteArray(key) == "tripo_api_key")
                Services::TripoClient::instance().setApiKey(text.trimmed());
            ApiKeyStore::instance().publish(this);
        });
    };
    store(m_fields.gemini, "gemini_api_key");
    store(m_fields.openai, "openai_api_key");
    store(m_fields.tripo, "tripo_api_key");
    connect(m_fields.test, &QPushButton::clicked, this, &ApiKeysWindow::testGeminiKey);
    ApiKeyStore::instance().subscribe(this, [this] { m_fields.reload(); });
}

void ApiKeysWindow::testGeminiKey() {
    const auto key = m_fields.gemini->text().trimmed();
    auto* status = m_fields.geminiStatus;
    if (key.isEmpty()) {
        status->setStyleSheet("color: #f87171;");
        status->setText("Please enter a Gemini API key first.");
        return;
    }
    status->setStyleSheet("color: #38bdf8;");
    status->setText("Testing connection...");
    Services::GeminiClient::instance().setApiKey(key);
    QPointer<QLabel> target(status);
    Services::GeminiClient::instance().testConnection([target](bool success, const QString& message) {
        if (!target)
            return;
        target->setStyleSheet(success ? "color: #4ade80;" : "color: #f87171;");
        target->setText((success ? "✅ " : "❌ ") + message);
    });
}
}
