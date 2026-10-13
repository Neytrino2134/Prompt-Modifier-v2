#include "services/ModelCatalog.h"
#include "SpeechModelChoices.h"
#include "ShortcutRegistry.h"
#include "NotificationPreferences.h"
#include <QSignalBlocker>
#include "SettingsControls.h"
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
    auto *grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    grpLayout->addWidget(new QLabel("Google Gemini API Key:"), 0, 0);
    m_geminiKeyEdit = new QLineEdit(grp);
    m_geminiKeyEdit->setEchoMode(QLineEdit::Password);
    m_geminiKeyEdit->setPlaceholderText("AIzaSy...");
    grpLayout->addWidget(m_geminiKeyEdit, 0, 1);

    auto *testGeminiBtn = new QPushButton("Test Key", grp);
    testGeminiBtn->setObjectName("secondaryBtn");
    connect(testGeminiBtn, &QPushButton::clicked, this, &SettingsDialog::onTestGeminiKey);
    grpLayout->addWidget(testGeminiBtn, 0, 2);

    m_geminiStatusLabel = new QLabel("Key stored securely in system settings.", grp);
    m_geminiStatusLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    grpLayout->addWidget(m_geminiStatusLabel, 1, 1, 1, 2);

    grpLayout->addWidget(new QLabel("OpenAI API Key (Optional):"), 2, 0);
    m_openaiKeyEdit = new QLineEdit(grp);
    m_openaiKeyEdit->setEchoMode(QLineEdit::Password);
    m_openaiKeyEdit->setPlaceholderText("sk-proj-...");
    grpLayout->addWidget(m_openaiKeyEdit, 2, 1, 1, 2);

    grpLayout->addWidget(new QLabel("Tripo3D API Key (3D Generation):"), 3, 0);
    m_tripoKeyEdit = new QLineEdit(grp);
    m_tripoKeyEdit->setEchoMode(QLineEdit::Password);
    m_tripoKeyEdit->setPlaceholderText("tsk_...");
    grpLayout->addWidget(m_tripoKeyEdit, 3, 1, 1, 2);

    layout->addWidget(grp);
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
    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

QWidget *SettingsDialog::createModelsTab() {
    auto *w = new QWidget();
    auto *layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto *grp = new QGroupBox("Текст и рассуждение", w);
    auto *grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(12);
    m_defaultTextModelCombo = new QComboBox(grp);
    m_defaultTextModelCombo->setObjectName("defaultTextModel");
    m_defaultTextModelCombo->addItems(Services::Models::flash());
    m_defaultProModelCombo = new QComboBox(grp);
    m_defaultProModelCombo->addItems(Services::Models::pro());
    grpLayout->addWidget(new QLabel("Flash / промпты:"), 0, 0);
    grpLayout->addWidget(m_defaultTextModelCombo, 0, 1);
    grpLayout->addWidget(new QLabel("Pro / рассуждение:"), 1, 0);
    grpLayout->addWidget(m_defaultProModelCombo, 1, 1);
    m_temperatureSlider = new QSlider(Qt::Horizontal, grp);
    m_temperatureSlider->setRange(0, 100);
    m_temperatureSlider->setValue(70);
    m_temperatureLabel = new QLabel("0.70", grp);
    m_temperatureLabel->setFixedWidth(40);
    connect(m_temperatureSlider, &QSlider::valueChanged, this,
            [this](int value) { m_temperatureLabel->setText(QString::number(value / 100.0, 'f', 2)); });
    grpLayout->addWidget(new QLabel("Температура:"), 2, 0);
    grpLayout->addWidget(m_temperatureSlider, 2, 1);
    grpLayout->addWidget(m_temperatureLabel, 2, 2);
    layout->addWidget(grp);
    auto *images = new QGroupBox("Изображения", w);
    auto *imageRows = new QGridLayout(images);
    imageRows->setSpacing(12);
    m_defaultImageModelCombo = new QComboBox(images);
    m_defaultEditorModelCombo = new QComboBox(images);
    for (const auto &entry : Services::Models::images()) {
        m_defaultImageModelCombo->addItem(entry.id);
        m_defaultEditorModelCombo->addItem(entry.id);
    }
    imageRows->addWidget(new QLabel("Генерация:"), 0, 0);
    imageRows->addWidget(m_defaultImageModelCombo, 0, 1);
    imageRows->addWidget(new QLabel("Редактирование:"), 1, 0);
    imageRows->addWidget(m_defaultEditorModelCombo, 1, 1);
    layout->addWidget(images);
    auto *speech = new QGroupBox("Речь и диктовка", w);
    auto *speechRows = new QVBoxLayout(speech);
    speechRows->addWidget(new QLabel("Модель распознавания речи по умолчанию:"));
    m_defaultSpeechModelCombo = new QComboBox(speech);
    m_defaultSpeechModelCombo->setObjectName("speechTranscriptionModel");
    populateSpeechModels(m_defaultSpeechModelCombo);
    speechRows->addWidget(m_defaultSpeechModelCombo);
    layout->addWidget(speech);
    for (auto *combo : {m_defaultTextModelCombo, m_defaultProModelCombo, m_defaultImageModelCombo,
                        m_defaultEditorModelCombo, m_defaultSpeechModelCombo})
        combo->setMinimumHeight(40);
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

    layout->addWidget(grp);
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

    layout->addWidget(grp);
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

    m_minimizeToTrayCheck = new SwitchSetting("Сворачивать в трей при закрытии (крестик)", grp);
    grpLayout->addWidget(m_minimizeToTrayCheck, 0, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Действие при закрытии окна:"), 1, 0);
    m_closeActionCombo = new QComboBox(grp);
    m_closeActionCombo->addItems(
        {"Спрашивать действие (Диалог)", "Сворачивать в трей", "Закрывать приложение"});
    grpLayout->addWidget(m_closeActionCombo, 1, 1);

    m_minimizeToTrayOnMinCheck = new SwitchSetting("Сворачивать в трей при сворачивании окна", grp);
    grpLayout->addWidget(m_minimizeToTrayOnMinCheck, 2, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Действие при сворачивании окна:"), 3, 0);
    m_minimizeActionCombo = new QComboBox(grp);
    m_minimizeActionCombo->addItems({"Сворачивать на панель задач", "Сворачивать в трей"});
    grpLayout->addWidget(m_minimizeActionCombo, 3, 1);

    connect(m_minimizeToTrayCheck, &QCheckBox::toggled,
            [this](bool checked) { m_closeActionCombo->setCurrentIndex(checked ? 1 : 0); });

    connect(m_closeActionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx) { m_minimizeToTrayCheck->setChecked(idx == 1); });

    connect(m_minimizeToTrayOnMinCheck, &QCheckBox::toggled,
            [this](bool checked) { m_minimizeActionCombo->setCurrentIndex(checked ? 1 : 0); });

    connect(m_minimizeActionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            [this](int idx) { m_minimizeToTrayOnMinCheck->setChecked(idx == 1); });

    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

} // namespace UI
