#pragma once
#include "app/Localization.h"
#include "services/TokenHub3DClient.h"
#include "services/TokenHub3DModels.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <functional>
#include <vector>

namespace UI {
// Keeps every editor of the API keys (Settings tab and the standalone window) in sync.
class ApiKeyStore final {
public:
    static ApiKeyStore& instance() { static ApiKeyStore store; return store; }
    void subscribe(QObject* owner, std::function<void()> refresh) { m_listeners.push_back({owner, std::move(refresh)}); }
    void publish(QObject* origin) {
        for (auto& listener : m_listeners)
            if (listener.owner && listener.owner != origin)
                listener.refresh();
    }
private:
    struct Listener { QPointer<QObject> owner; std::function<void()> refresh; };
    std::vector<Listener> m_listeners;
};

struct ApiKeyFields {
    QLineEdit *gemini{nullptr}, *openai{nullptr}, *tripo{nullptr}, *tokenhub{nullptr};
    QComboBox *tokenhubRegion{nullptr};
    QLabel *geminiStatus{nullptr}, *tokenhubStatus{nullptr};
    QPushButton *test{nullptr}, *tokenhubTest{nullptr};

    void reload() const {
        QSettings settings("PromptModifier2", "PromptModifierApp");
        const auto apply = [&](QLineEdit* edit, const char* key) {
            const auto value = settings.value(key).toString();
            if (edit && edit->text() != value) {
                const QSignalBlocker blocker(edit);
                edit->setText(value);
            }
        };
        apply(gemini, "gemini_api_key");
        apply(openai, "openai_api_key");
        apply(tripo, "tripo_api_key");
        apply(tokenhub, "tokenhub_api_key");
        if (tokenhubRegion) {
            const int index = tokenhubRegion->findData(Services::TokenHub3DClient::instance().getRegion());
            if (index >= 0 && index != tokenhubRegion->currentIndex()) {
                const QSignalBlocker blocker(tokenhubRegion);
                tokenhubRegion->setCurrentIndex(index);
            }
        }
    }

    // Provider blocks: title and "get a key" link on one row, description, then the key field.
    static ApiKeyFields build(QWidget* parent, QVBoxLayout* into) {
        ApiKeyFields fields;
        const auto provider = [parent, into](const QString& title, const QString& description, const QString& linkText,
                                             const QString& url, QLineEdit* edit, const QString& placeholder) {
            auto* block = new QVBoxLayout;
            block->setSpacing(6);
            auto* row = new QHBoxLayout;
            auto* heading = new QLabel(title, parent);
            heading->setStyleSheet("font-size:14px;font-weight:600;color:#e2ecfa;");
            auto* link = new QLabel(QString("<a href=\"%1\" style=\"color:#38bdf8;\">%2</a>").arg(url, I18n::text(linkText)), parent);
            link->setProperty("i18nKeepText", true);
            link->setOpenExternalLinks(true);
            row->addWidget(heading);
            row->addStretch();
            row->addWidget(link);
            auto* detail = new QLabel(description, parent);
            detail->setWordWrap(true);
            detail->setStyleSheet("color:#90abc7;font-size:11px;");
            edit->setEchoMode(QLineEdit::Password);
            edit->setStyleSheet("QLineEdit {lineedit-password-character:8226;font-size:11px;}");
            edit->setPlaceholderText(placeholder);
            block->addLayout(row);
            block->addWidget(detail);
            into->addLayout(block);
            return block;
        };
        fields.gemini = new QLineEdit(parent);
        auto* geminiBlock = provider("Google Gemini API Key",
                                     "Primary AI engine for chat, prompt analysis, vision recognition and script generation across canvas nodes.",
                                     "Get an API Key here", "https://aistudio.google.com/apikey", fields.gemini, "AIzaSy...");
        auto* geminiRow = new QHBoxLayout;
        geminiRow->addWidget(fields.gemini, 1);
        fields.test = new QPushButton("Test Key", parent);
        fields.test->setObjectName("secondaryBtn");
        geminiRow->addWidget(fields.test);
        geminiBlock->addLayout(geminiRow);
        fields.geminiStatus = new QLabel("Key stored securely in system settings.", parent);
        fields.geminiStatus->setStyleSheet("color: #64748b; font-size: 11px;");
        geminiBlock->addWidget(fields.geminiStatus);

        fields.openai = new QLineEdit(parent);
        provider("OpenAI API Key (Optional)",
                 "Enables OpenAI models for chat, image generation and speech recognition across canvas nodes.",
                 "Get an OpenAI Key", "https://platform.openai.com/api-keys", fields.openai, "sk-proj-...")
            ->addWidget(fields.openai);

        fields.tripo = new QLineEdit(parent);
        provider("Tripo3D API Key (3D Generation)",
                 "Used by 3D nodes to turn images and prompts into 3D models.",
                 "Get a Tripo3D Key", "https://platform.tripo3d.ai/api-keys", fields.tripo, "tsk_...")
            ->addWidget(fields.tripo);

        // Tencent Hy3D: key and region are stored as soon as they change, in both editors.
        fields.tokenhub = new QLineEdit(parent);
        auto* tokenhubBlock = provider("Tencent Hy3D API Key (TokenHub, 3D Generation)",
                                       "Tencent LLM Service TokenHub key for Hy3D 3.6 in the 3D Generation node. The region must match the key.",
                                       "How to get a TokenHub key", "https://www.tencentcloud.com/document/product/1300/78941",
                                       fields.tokenhub, "TokenHub API key");
        auto* tokenhubRow = new QHBoxLayout;
        tokenhubRow->addWidget(fields.tokenhub, 1);
        fields.tokenhubRegion = new QComboBox(parent);
        for (const auto& region : Services::TokenHub3D::regions())
            fields.tokenhubRegion->addItem(QString::fromLatin1(region.label), QString::fromLatin1(region.id));
        fields.tokenhubRegion->setToolTip("TokenHub region (API host). Singapore is the global default.");
        tokenhubRow->addWidget(fields.tokenhubRegion);
        fields.tokenhubTest = new QPushButton("Check", parent);
        fields.tokenhubTest->setObjectName("secondaryBtn");
        fields.tokenhubTest->setToolTip("Free check: asks TokenHub for a task that does not exist. No credits are spent.");
        tokenhubRow->addWidget(fields.tokenhubTest);
        tokenhubBlock->addLayout(tokenhubRow);
        fields.tokenhubStatus = new QLabel("Key stored securely in system settings.", parent);
        fields.tokenhubStatus->setWordWrap(true);
        fields.tokenhubStatus->setStyleSheet("color: #64748b; font-size: 11px;");
        tokenhubBlock->addWidget(fields.tokenhubStatus);
        fields.reload();

        QLineEdit* key = fields.tokenhub;
        QComboBox* region = fields.tokenhubRegion;
        QLabel* status = fields.tokenhubStatus;
        QObject::connect(key, &QLineEdit::textChanged, key, [key](const QString& text) {
            Services::TokenHub3DClient::instance().setApiKey(text.trimmed());
            ApiKeyStore::instance().publish(key->window());
        });
        QObject::connect(region, &QComboBox::currentIndexChanged, region, [region] {
            Services::TokenHub3DClient::instance().setRegion(region->currentData().toString());
            ApiKeyStore::instance().publish(region->window());
        });
        ApiKeyStore::instance().subscribe(key, [key, region] {
            ApiKeyFields mirror;
            mirror.tokenhub = key;
            mirror.tokenhubRegion = region;
            mirror.reload();
        });
        QObject::connect(fields.tokenhubTest, &QPushButton::clicked, status, [key, region, status] {
            status->setStyleSheet("color: #38bdf8; font-size: 11px;");
            status->setText("Checking the key...");
            QPointer<QLabel> target(status);
            Services::TokenHub3DClient::instance().verifyKey(key->text(), region->currentData().toString(),
                                                             [target](bool ok, const QString& message) {
                if (!target) return;
                target->setStyleSheet(ok ? "color: #4ade80; font-size: 11px;" : "color: #f87171; font-size: 11px;");
                target->setText((ok ? "✅ " : "❌ ") + message);
            });
        });
        return fields;
    }
};
}
