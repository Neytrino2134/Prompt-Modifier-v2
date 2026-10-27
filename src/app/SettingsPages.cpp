#include "services/ModelCatalog.h"
#include "SpeechModelChoices.h"
#include "ShortcutRegistry.h"
#include "CollapsibleSection.h"
#include "NotificationPreferences.h"
#include <QSignalBlocker>
#include "SettingsControls.h"
#include "ModelSettingsCards.h"
#include <QListWidget>
#include <QTabBar>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "DialogChrome.h"
#include "services/StoragePaths.h"
#include "../services/TripoClient.h"
#include "SettingsDialog.h"
#include "VectorIcons.h"
#include "Application.h"
#include "../canvas/CanvasWidget.h"
#include "../services/GeminiClient.h"
#include <QSettings>
#include <QFileDialog>
#include <QDir>
#include <QMessageBox>
#include <QScrollArea>
#include <memory>
#include <vector>
#include "rendering/NodeAppearance.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

QWidget *SettingsDialog::createApiTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *grp = new QGroupBox("AI Engine Keys & Authentication", w);
    auto *grpLayout = new QVBoxLayout(grp);
    grpLayout->setSpacing(18);

    // Each provider: title and "get a key" link on one row, description, then the key field.
    const auto provider = [grp, grpLayout](const QString &title, const QString &description, const QString &linkText,
                                           const QString &url, QLineEdit *edit, const QString &placeholder) {
        auto *block = new QVBoxLayout;
        block->setSpacing(6);
        auto *row = new QHBoxLayout;
        auto *heading = new QLabel(title, grp);
        heading->setStyleSheet("font-size:14px;font-weight:600;color:#e2ecfa;");
        auto *link = new QLabel(QString("<a href=\"%1\" style=\"color:#38bdf8;\">%2</a>").arg(url, UI::I18n::text(linkText)), grp);
        link->setProperty("i18nKeepText", true);
        link->setOpenExternalLinks(true);
        row->addWidget(heading);
        row->addStretch();
        row->addWidget(link);
        auto *detail = new QLabel(description, grp);
        detail->setWordWrap(true);
        detail->setStyleSheet("color:#90abc7;font-size:11px;");
        edit->setEchoMode(QLineEdit::Password);
        edit->setStyleSheet("QLineEdit {lineedit-password-character:8226;font-size:11px;}");
        edit->setPlaceholderText(placeholder);
        block->addLayout(row);
        block->addWidget(detail);
        grpLayout->addLayout(block);
        return block;
    };
    m_geminiKeyEdit = new QLineEdit(grp);
    auto *geminiBlock = provider("Google Gemini API Key",
                                 "Primary AI engine for chat, prompt analysis, vision recognition and script generation across canvas nodes.",
                                 "Get an API Key here", "https://aistudio.google.com/apikey", m_geminiKeyEdit, "AIzaSy...");
    auto *geminiRow = new QHBoxLayout;
    geminiRow->addWidget(m_geminiKeyEdit, 1);
    auto *testGeminiBtn = new QPushButton("Test Key", grp);
    testGeminiBtn->setObjectName("secondaryBtn");
    connect(testGeminiBtn, &QPushButton::clicked, this, &SettingsDialog::onTestGeminiKey);
    geminiRow->addWidget(testGeminiBtn);
    geminiBlock->addLayout(geminiRow);
    m_geminiStatusLabel = new QLabel("Key stored securely in system settings.", grp);
    m_geminiStatusLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    geminiBlock->addWidget(m_geminiStatusLabel);

    m_openaiKeyEdit = new QLineEdit(grp);
    provider("OpenAI API Key (Optional)",
             "Enables OpenAI models for chat, image generation and speech recognition across canvas nodes.",
             "Get an OpenAI Key", "https://platform.openai.com/api-keys", m_openaiKeyEdit, "sk-proj-...")
        ->addWidget(m_openaiKeyEdit);

    m_tripoKeyEdit = new QLineEdit(grp);
    provider("Tripo3D API Key (3D Generation)",
             "Used by 3D nodes to turn images and prompts into 3D models.",
             "Get a Tripo3D Key", "https://platform.tripo3d.ai/api-keys", m_tripoKeyEdit, "tsk_...")
        ->addWidget(m_tripoKeyEdit);

    layout->addWidget(collapsibleGroup(grp, w, "Keys for AI providers and 3D generation. Stored securely in system settings.", VectorIcons::getPixmap(IconType::SparkleLogo, 28, "#52c5ec")));
    layout->addStretch();
    return w;
}

QWidget *SettingsDialog::createAutosaveTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *grp = new QGroupBox("Session Autosave & Default Folders", w);
    auto *grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    grpLayout->addWidget(new QLabel("Autosave Interval:"), 0, 0);
    m_autosaveSlider = new QSlider(Qt::Horizontal, grp);
    m_autosaveSlider->setObjectName("autosaveIntervalMinutes");
    m_autosaveSlider->setRange(1, 60);
    m_autosaveSlider->setValue(1);
    grpLayout->addWidget(m_autosaveSlider, 0, 1);

    m_autosaveLabel = new QLabel("1 min", grp);
    m_autosaveLabel->setFixedWidth(55);
    connect(m_autosaveSlider, &QSlider::valueChanged,
            [this](int val) { m_autosaveLabel->setText(QString("%1 min").arg(val)); });
    grpLayout->addWidget(m_autosaveLabel, 0, 2);

    grpLayout->addWidget(new QLabel("Default Storage Folder:"), 1, 0);
    m_downloadPathEdit = new QLineEdit(grp);
    m_downloadPathEdit->setText(Services::StoragePaths::defaultRoot());
    m_downloadPathEdit->setObjectName("storageRootDirectory");
    grpLayout->addWidget(m_downloadPathEdit, 1, 1);

    auto *browseBtn = new QPushButton("Browse...", grp);
    browseBtn->setObjectName("secondaryBtn");
    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::onBrowseDownloadPath);
    grpLayout->addWidget(browseBtn, 1, 2);

    auto *folders = new QLabel("Images / Projects / Canvas / ZIP / 3D Models / Screenshots\nDownloads save "
                               "automatically. File pickers open in the matching folder.",
                               grp);
    folders->setWordWrap(true);
    grpLayout->addWidget(folders, 2, 0, 1, 3);
    layout->addWidget(collapsibleGroup(grp, w, "How often the session is saved and where generated files go.", VectorIcons::getPixmap(IconType::Save, 28, "#52c5ec")));
    layout->addStretch();
    return w;
}

QWidget *SettingsDialog::createModelsTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    const auto addModels = [w, layout](const QString& title, const QString& description,
                                       QComboBox* source, bool speech = false) {
        auto* section = new QGroupBox(title, w);
        section->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
        auto* rows = new QVBoxLayout(section);
        rows->setAlignment(Qt::AlignTop);
        rows->setContentsMargins(16, 20, 16, 16);
        rows->setSpacing(14);
        rows->addWidget(new ModelSettingChoices(source, speech, section));
        layout->addWidget(collapsibleGroup(section, w, description, VectorIcons::getPixmap(speech ? IconType::ModelSpeech : IconType::ModelGemini, 28, "#52c5ec")));
    };
    m_defaultTextModelCombo = new QComboBox(w);
    m_defaultTextModelCombo->setObjectName("defaultTextModel");
    m_defaultTextModelCombo->addItems(Services::Models::flash());
    addModels("Flash / Промпты", "Модель по умолчанию для создания и улучшения промптов.", m_defaultTextModelCombo);
    m_defaultProModelCombo = new QComboBox(w);
    m_defaultProModelCombo->setObjectName("defaultProModel");
    m_defaultProModelCombo->addItems(Services::Models::pro());
    addModels("Pro / Рассуждение", "Модель по умолчанию для анализа и сложных инструкций.", m_defaultProModelCombo);
    auto* temperature = new QWidget(w);
    auto* temperatureRow = new QHBoxLayout(temperature);
    temperatureRow->setContentsMargins(0, 4, 0, 12);
    temperatureRow->addWidget(new QLabel("Температура", temperature));
    m_temperatureSlider = new QSlider(Qt::Horizontal, temperature);
    m_temperatureSlider->setRange(0, 100);
    m_temperatureSlider->setValue(70);
    m_temperatureLabel = new QLabel("0.70", temperature);
    m_temperatureLabel->setFixedWidth(40);
    connect(m_temperatureSlider, &QSlider::valueChanged, this,
            [this](int value) { m_temperatureLabel->setText(QString::number(value / 100.0, 'f', 2)); });
    temperatureRow->addWidget(m_temperatureSlider, 1);
    temperatureRow->addWidget(m_temperatureLabel);
    layout->addWidget(temperature);
    m_defaultImageModelCombo = new QComboBox(w);
    m_defaultImageModelCombo->setObjectName("defaultImageModel");
    m_defaultEditorModelCombo = new QComboBox(w);
    m_defaultEditorModelCombo->setObjectName("defaultEditorModel");
    for (const auto& entry : Services::Models::images()) {
        m_defaultImageModelCombo->addItem(entry.id);
        m_defaultEditorModelCombo->addItem(entry.id);
    }
    addModels("Image / Генерация", "Модель по умолчанию для создания изображений.", m_defaultImageModelCombo);
    addModels("Image / Редактирование", "Модель по умолчанию для редактирования изображений.", m_defaultEditorModelCombo);
    m_defaultSpeechModelCombo = new QComboBox(w);
    m_defaultSpeechModelCombo->setObjectName("speechTranscriptionModel");
    populateSpeechModels(m_defaultSpeechModelCombo);
    addModels("Speech / Речь и диктовка", "Модель по умолчанию для преобразования речи в текст.", m_defaultSpeechModelCombo, true);
    layout->addStretch();
    return w;
}

QWidget *SettingsDialog::createSoundTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *grp = new QGroupBox("Audio Feedback & Notifications", w);
    auto *grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    m_soundCompleteCheck = new SwitchSetting("Play chime sound on generation complete", grp);
    m_soundCompleteCheck->setChecked(true);
    grpLayout->addWidget(m_soundCompleteCheck, 0, 0, 1, 2);

    m_soundErrorCheck = new SwitchSetting("Play alert sound on generation error", grp);
    m_soundErrorCheck->setChecked(true);
    grpLayout->addWidget(m_soundErrorCheck, 1, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Sound Volume:"), 2, 0);
    m_soundVolumeSlider = new QSlider(Qt::Horizontal, grp);
    m_soundVolumeSlider->setRange(0, 100);
    m_soundVolumeSlider->setValue(75);
    grpLayout->addWidget(m_soundVolumeSlider, 2, 1);

    m_soundVolumeLabel = new QLabel("75%", grp);
    connect(m_soundVolumeSlider, &QSlider::valueChanged,
            [this](int val) { m_soundVolumeLabel->setText(QString("%1%").arg(val)); });
    grpLayout->addWidget(m_soundVolumeLabel, 2, 2);

    layout->addWidget(collapsibleGroup(grp, w, "Sounds for finished and failed generations and their volume.", VectorIcons::getPixmap(IconType::MediaVolume, 28, "#52c5ec")));
    layout->addStretch();
    return w;
}

QWidget *SettingsDialog::createCloudTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *grp = new QGroupBox("Cloud Sync & Project Backups", w);
    auto *grpLayout = new QVBoxLayout(grp);
    grpLayout->setSpacing(10);

    m_autoBackupCheck = new SwitchSetting("Enable automatic daily local project backup (.PMP)", grp);
    m_autoBackupCheck->setChecked(true);
    grpLayout->addWidget(m_autoBackupCheck);

    auto *infoLabel =
        new QLabel("Project backups are stored in %USERPROFILE%/PromptModifier2/Backups/.", grp);
    infoLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    grpLayout->addWidget(infoLabel);

    layout->addWidget(collapsibleGroup(grp, w, "Daily local project copies and cloud synchronization.", VectorIcons::getPixmap(IconType::ArchiveBox, 28, "#52c5ec")));
    layout->addStretch();
    return w;
}

QWidget *SettingsDialog::createTrayTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *grp = new QGroupBox("Windows Tray & Exit Behavior", w);
    auto *grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    // Titles sit above their controls, like the provider blocks on the API tab.
    const auto heading = [grp, grpLayout](const QString &title, const QString &description, int row) {
        auto *box = new QWidget(grp);
        auto *boxLayout = new QVBoxLayout(box);
        boxLayout->setContentsMargins(0, 8, 0, 0);
        boxLayout->setSpacing(4);
        auto *label = new QLabel(title, box);
        label->setStyleSheet("font-size:14px;font-weight:600;color:#e2ecfa;");
        auto *detail = new QLabel(description, box);
        detail->setWordWrap(true);
        detail->setStyleSheet("color:#90abc7;font-size:11px;");
        boxLayout->addWidget(label);
        boxLayout->addWidget(detail);
        grpLayout->addWidget(box, row, 0, 1, 2);
    };
    m_minimizeToTrayCheck = new SwitchSetting("Сворачивать в трей при закрытии (крестик)", grp);
    grpLayout->addWidget(m_minimizeToTrayCheck, 0, 0, 1, 2);

    heading("Действие при закрытии окна", "Что делает кнопка закрытия: спросить, свернуть в трей или завершить приложение.", 1);
    m_closeActionCombo = new QComboBox(grp);
    m_closeActionCombo->addItems(
        {"Спрашивать действие (Диалог)", "Сворачивать в трей", "Закрывать приложение"});
    grpLayout->addWidget(m_closeActionCombo, 2, 0, 1, 2);

    m_minimizeToTrayOnMinCheck = new SwitchSetting("Сворачивать в трей при сворачивании окна", grp);
    grpLayout->addWidget(m_minimizeToTrayOnMinCheck, 3, 0, 1, 2);

    heading("Действие при сворачивании окна", "Куда уходит окно при сворачивании: на панель задач или в системный трей.", 4);
    m_minimizeActionCombo = new QComboBox(grp);
    m_minimizeActionCombo->addItems({"Сворачивать на панель задач", "Сворачивать в трей"});
    grpLayout->addWidget(m_minimizeActionCombo, 5, 0, 1, 2);

    connect(m_minimizeToTrayCheck, &QCheckBox::toggled,
            [this](bool checked) { m_closeActionCombo->setCurrentIndex(checked ? 1 : 0); });

    connect(m_closeActionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx) { m_minimizeToTrayCheck->setChecked(idx == 1); });

    connect(m_minimizeToTrayOnMinCheck, &QCheckBox::toggled,
            [this](bool checked) { m_minimizeActionCombo->setCurrentIndex(checked ? 1 : 0); });

    connect(m_minimizeActionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx) { m_minimizeToTrayOnMinCheck->setChecked(idx == 1); });

    layout->addWidget(collapsibleGroup(grp, w, "What happens to the window when it is closed or minimized.", VectorIcons::getPixmap(IconType::FullscreenBox, 28, "#52c5ec")));
    layout->addStretch();
    return w;
}

} // namespace UI
