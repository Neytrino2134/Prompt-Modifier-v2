#pragma once
#include "app/Localization.h"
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
    QLineEdit *gemini{nullptr}, *openai{nullptr}, *tripo{nullptr};
    QLabel *geminiStatus{nullptr};
    QPushButton *test{nullptr};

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
        return fields;
    }
};
}
