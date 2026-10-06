#include "../services/TripoClient.h"
#include "SettingsDialog.h"
#include "VectorIcons.h"
#include "Application.h"
#include "../services/GeminiClient.h"
#include <QSettings>
#include <QFileDialog>
#include <QDir>
#include <QMessageBox>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Preferences & System Settings (Ctrl + K)");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    resize(740, 560);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-size: 12px; border: 1px solid #334155; border-radius: 8px; }"
        "QTabWidget::pane { border: 1px solid #334155; background: #1e293b; border-radius: 6px; top: -1px; }"
        "QTabBar::tab { background: #0f172a; color: #94a3b8; border: 1px solid #334155; padding: 8px 16px; border-top-left-radius: 6px; border-top-right-radius: 6px; margin-right: 2px; font-weight: 600; }"
        "QTabBar::tab:selected { background: #1e293b; color: #00d2ff; border-bottom: 1px solid #1e293b; font-weight: bold; }"
        "QGroupBox { font-weight: bold; border: 1px solid #334155; border-radius: 6px; margin-top: 14px; padding-top: 10px; color: #38bdf8; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 5px; }"
        "QLineEdit, QComboBox { background-color: #0f172a; color: #f8fafc; border: 1px solid #334155; border-radius: 4px; padding: 6px; }"
        "QLineEdit:focus, QComboBox:focus { border-color: #00d2ff; }"
        "QPushButton { background-color: #0284c7; color: #ffffff; border: none; border-radius: 4px; padding: 7px 16px; font-weight: bold; }"
        "QPushButton:hover { background-color: #0369a1; }"
        "QPushButton#secondaryBtn { background-color: #334155; color: #cbd5e1; }"
        "QPushButton#secondaryBtn:hover { background-color: #475569; }"
        "QLabel { color: #cbd5e1; }"
        "QCheckBox { color: #f8fafc; spacing: 8px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; background-color: #0f172a; border: 1px solid #475569; border-radius: 3px; }"
        "QCheckBox::indicator:checked { background-color: #00d2ff; border-color: #38bdf8; }"
        "QSlider::groove:horizontal { height: 6px; background: #334155; border-radius: 3px; }"
        "QSlider::sub-page:horizontal { background: #00d2ff; border-radius: 3px; }"
        "QSlider::handle:horizontal { background: #38bdf8; border: 1px solid #0284c7; width: 14px; margin: -4px 0; border-radius: 7px; }"
    );

    setupUi();
    loadSettings();
}

void SettingsDialog::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 14);
    mainLayout->setSpacing(12);

    // Custom Flat Draggable Header
    auto* headerBox = new QWidget(this);
    headerBox->setFixedHeight(32);
    headerBox->setStyleSheet("background: transparent;");
    auto* headerLayout = new QHBoxLayout(headerBox);
    headerLayout->setContentsMargins(4, 0, 0, 0);
    headerLayout->setSpacing(8);

    auto* iconLabel = new QLabel(headerBox);
    iconLabel->setPixmap(VectorIcons::getPixmap(IconType::SettingsGear, 16, "#38bdf8"));
    headerLayout->addWidget(iconLabel);

    auto* titleLabel = new QLabel("Preferences & System Settings (Ctrl + K)", headerBox);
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

    mainLayout->addWidget(headerBox);

    m_tabWidget = new QTabWidget(this);
    m_tabWidget->addTab(createApiTab(), "🔑 API Keys");
    m_tabWidget->addTab(createAppearanceTab(), "🎨 Appearance");
    m_tabWidget->addTab(createAutosaveTab(), "💾 Autosave & Storage");
    m_tabWidget->addTab(createModelsTab(), "🧠 Models & AI");
    m_tabWidget->addTab(createSoundTab(), "🔊 Sound");
    m_tabWidget->addTab(createCloudTab(), "☁️ Cloud & Backup");
    m_tabWidget->addTab(createTrayTab(), "🗔 Tray & Window");
    mainLayout->addWidget(m_tabWidget, 1);

    // Bottom Action Row
    auto* btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setObjectName("secondaryBtn");
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(m_cancelBtn);

    m_saveBtn = new QPushButton("Save Preferences", this);
    connect(m_saveBtn, &QPushButton::clicked, this, &SettingsDialog::onSaveAndClose);
    btnLayout->addWidget(m_saveBtn);

    mainLayout->addLayout(btnLayout);
}

void SettingsDialog::mousePressEvent(QMouseEvent* event) {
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

void SettingsDialog::mouseMoveEvent(QMouseEvent* event) {
    if (m_isDragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragPos);
        event->accept();
        return;
    }
    QDialog::mouseMoveEvent(event);
}

void SettingsDialog::mouseReleaseEvent(QMouseEvent* event) {
    m_isDragging = false;
    QDialog::mouseReleaseEvent(event);
}

QWidget* SettingsDialog::createApiTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("AI Engine Keys & Authentication", w);
    auto* grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    grpLayout->addWidget(new QLabel("Google Gemini API Key:"), 0, 0);
    m_geminiKeyEdit = new QLineEdit(grp);
    m_geminiKeyEdit->setEchoMode(QLineEdit::Password);
    m_geminiKeyEdit->setPlaceholderText("AIzaSy...");
    grpLayout->addWidget(m_geminiKeyEdit, 0, 1);

    auto* testGeminiBtn = new QPushButton("Test Key", grp);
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

QWidget* SettingsDialog::createAppearanceTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("Visual Styling & Canvas Themes", w);
    auto* grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    grpLayout->addWidget(new QLabel("Color Theme:"), 0, 0);
    m_themeCombo = new QComboBox(grp);
    m_themeCombo->addItems({"Neon Cyberpunk", "Midnight Blue", "Obsidian Dark", "Emerald Matrix", "Deep Violet", "Solarized Dark", "Slate Minimal"});
    grpLayout->addWidget(m_themeCombo, 0, 1);

    grpLayout->addWidget(new QLabel("Panel Background Effect:"), 1, 0);
    m_panelAnimCombo = new QComboBox(grp);
    m_panelAnimCombo->addItems({"Cyber Grid", "Procedural Bubbles", "Gradient Pulse", "Static Glass"});
    grpLayout->addWidget(m_panelAnimCombo, 1, 1);

    grpLayout->addWidget(new QLabel("Cursor Skin:"), 2, 0);
    m_cursorSkinCombo = new QComboBox(grp);
    m_cursorSkinCombo->addItems({"Cyberpunk Cyan", "Neon Gold", "Minimal Glow", "Standard"});
    grpLayout->addWidget(m_cursorSkinCombo, 2, 1);

    grpLayout->addWidget(new QLabel("Connection Wire Style:"), 3, 0);
    m_wireStyleCombo = new QComboBox(grp);
    m_wireStyleCombo->addItems({"Cubic Bezier Spline", "Orthogonal (Right-Angle)", "Straight Line"});
    grpLayout->addWidget(m_wireStyleCombo, 3, 1);

    m_hoverHighlightCheck = new QCheckBox("Enable Node Hover Glow & Bring to Front", grp);
    m_hoverHighlightCheck->setChecked(true);
    grpLayout->addWidget(m_hoverHighlightCheck, 4, 0, 1, 2);

    layout->addWidget(grp);

    // Typography & Font System
    auto* fontGrp = new QGroupBox("Typography & Font Engine", w);
    auto* fontLayout = new QGridLayout(fontGrp);
    fontLayout->setSpacing(10);

    fontLayout->addWidget(new QLabel("Main UI Font:"), 0, 0);
    m_fontFamilyCombo = new QComboBox(fontGrp);
    m_fontFamilyCombo->addItems(App::Application::getAvailableFontFamilies());
    fontLayout->addWidget(m_fontFamilyCombo, 0, 1);

    fontLayout->addWidget(new QLabel("UI Font Size:"), 1, 0);
    m_fontSizeCombo = new QComboBox(fontGrp);
    m_fontSizeCombo->addItems({"9 pt (Compact)", "9.5 pt", "10 pt (Default)", "10.5 pt", "11 pt (Medium)", "12 pt (Large)", "13 pt", "14 pt (Extra Large)"});
    fontLayout->addWidget(m_fontSizeCombo, 1, 1);

    fontLayout->addWidget(new QLabel("Header Title / Logo Font:"), 2, 0);
    m_titleFontCombo = new QComboBox(fontGrp);
    m_titleFontCombo->addItems(App::Application::getAvailableFontFamilies());
    fontLayout->addWidget(m_titleFontCombo, 2, 1);

    layout->addWidget(fontGrp);
    layout->addStretch();
    return w;
}

QWidget* SettingsDialog::createAutosaveTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("Session Autosave & Default Folders", w);
    auto* grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    grpLayout->addWidget(new QLabel("Autosave Interval:"), 0, 0);
    m_autosaveSlider = new QSlider(Qt::Horizontal, grp);
    m_autosaveSlider->setRange(10, 300);
    m_autosaveSlider->setValue(30);
    grpLayout->addWidget(m_autosaveSlider, 0, 1);

    m_autosaveLabel = new QLabel("30s", grp);
    m_autosaveLabel->setFixedWidth(40);
    connect(m_autosaveSlider, &QSlider::valueChanged, [this](int val) {
        m_autosaveLabel->setText(QString("%1s").arg(val));
    });
    grpLayout->addWidget(m_autosaveLabel, 0, 2);

    grpLayout->addWidget(new QLabel("Output Export Directory:"), 1, 0);
    m_downloadPathEdit = new QLineEdit(grp);
    m_downloadPathEdit->setText(QDir::homePath() + "/PromptModifier2/Outputs");
    grpLayout->addWidget(m_downloadPathEdit, 1, 1);

    auto* browseBtn = new QPushButton("Browse...", grp);
    browseBtn->setObjectName("secondaryBtn");
    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::onBrowseDownloadPath);
    grpLayout->addWidget(browseBtn, 1, 2);

    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

QWidget* SettingsDialog::createModelsTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("Default AI Models & Sampling", w);
    auto* grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    grpLayout->addWidget(new QLabel("Default Text / Prompt Model:"), 0, 0);
    m_defaultTextModelCombo = new QComboBox(grp);
    m_defaultTextModelCombo->addItems({"gemini-2.0-flash", "gemini-2.0-pro-exp", "gpt-4o"});
    grpLayout->addWidget(m_defaultTextModelCombo, 0, 1);

    grpLayout->addWidget(new QLabel("Default Image Generation Model:"), 1, 0);
    m_defaultImageModelCombo = new QComboBox(grp);
    m_defaultImageModelCombo->addItems({"imagen-3.0-generate-002", "gemini-2.0-flash-exp (Multimodal)", "dall-e-3"});
    grpLayout->addWidget(m_defaultImageModelCombo, 1, 1);

    grpLayout->addWidget(new QLabel("Sampling Temperature:"), 2, 0);
    m_temperatureSlider = new QSlider(Qt::Horizontal, grp);
    m_temperatureSlider->setRange(0, 100);
    m_temperatureSlider->setValue(70);
    grpLayout->addWidget(m_temperatureSlider, 2, 1);

    m_temperatureLabel = new QLabel("0.70", grp);
    m_temperatureLabel->setFixedWidth(40);
    connect(m_temperatureSlider, &QSlider::valueChanged, [this](int val) {
        m_temperatureLabel->setText(QString("%1").arg(val / 100.0f, 0, 'f', 2));
    });
    grpLayout->addWidget(m_temperatureLabel, 2, 2);

    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

QWidget* SettingsDialog::createSoundTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("Audio Feedback & Notifications", w);
    auto* grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    m_soundCompleteCheck = new QCheckBox("Play chime sound on generation complete", grp);
    m_soundCompleteCheck->setChecked(true);
    grpLayout->addWidget(m_soundCompleteCheck, 0, 0, 1, 2);

    m_soundErrorCheck = new QCheckBox("Play alert sound on generation error", grp);
    m_soundErrorCheck->setChecked(true);
    grpLayout->addWidget(m_soundErrorCheck, 1, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Sound Volume:"), 2, 0);
    m_soundVolumeSlider = new QSlider(Qt::Horizontal, grp);
    m_soundVolumeSlider->setRange(0, 100);
    m_soundVolumeSlider->setValue(75);
    grpLayout->addWidget(m_soundVolumeSlider, 2, 1);

    m_soundVolumeLabel = new QLabel("75%", grp);
    connect(m_soundVolumeSlider, &QSlider::valueChanged, [this](int val) {
        m_soundVolumeLabel->setText(QString("%1%").arg(val));
    });
    grpLayout->addWidget(m_soundVolumeLabel, 2, 2);

    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

QWidget* SettingsDialog::createCloudTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("Cloud Sync & Project Backups", w);
    auto* grpLayout = new QVBoxLayout(grp);
    grpLayout->setSpacing(10);

    m_autoBackupCheck = new QCheckBox("Enable automatic daily local project backup (.PMP)", grp);
    m_autoBackupCheck->setChecked(true);
    grpLayout->addWidget(m_autoBackupCheck);

    auto* infoLabel = new QLabel("Project backups are stored in %USERPROFILE%/PromptModifier2/Backups/.", grp);
    infoLabel->setStyleSheet("color: #64748b; font-size: 11px;");
    grpLayout->addWidget(infoLabel);

    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

QWidget* SettingsDialog::createTrayTab() {
    auto* w = new QWidget();
    auto* layout = new QVBoxLayout(w);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(12);

    auto* grp = new QGroupBox("Windows Tray & Exit Behavior", w);
    auto* grpLayout = new QGridLayout(grp);
    grpLayout->setSpacing(10);

    m_minimizeToTrayCheck = new QCheckBox("Сворачивать в трей при закрытии (крестик)", grp);
    grpLayout->addWidget(m_minimizeToTrayCheck, 0, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Действие при закрытии окна:"), 1, 0);
    m_closeActionCombo = new QComboBox(grp);
    m_closeActionCombo->addItems({"Спрашивать действие (Диалог)", "Сворачивать в трей", "Закрывать приложение"});
    grpLayout->addWidget(m_closeActionCombo, 1, 1);

    m_minimizeToTrayOnMinCheck = new QCheckBox("Сворачивать в трей при сворачивании окна", grp);
    grpLayout->addWidget(m_minimizeToTrayOnMinCheck, 2, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Действие при сворачивании окна:"), 3, 0);
    m_minimizeActionCombo = new QComboBox(grp);
    m_minimizeActionCombo->addItems({"Сворачивать на панель задач", "Сворачивать в трей"});
    grpLayout->addWidget(m_minimizeActionCombo, 3, 1);

    connect(m_minimizeToTrayCheck, &QCheckBox::toggled, [this](bool checked) {
        m_closeActionCombo->setCurrentIndex(checked ? 1 : 0);
    });

    connect(m_closeActionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this](int idx) {
        m_minimizeToTrayCheck->setChecked(idx == 1);
    });

    connect(m_minimizeToTrayOnMinCheck, &QCheckBox::toggled, [this](bool checked) {
        m_minimizeActionCombo->setCurrentIndex(checked ? 1 : 0);
    });

    connect(m_minimizeActionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this](int idx) {
        m_minimizeToTrayOnMinCheck->setChecked(idx == 1);
    });

    layout->addWidget(grp);
    layout->addStretch();
    return w;
}

void SettingsDialog::onTestGeminiKey() {
    QString key = m_geminiKeyEdit->text().trimmed();
    if (key.isEmpty()) {
        m_geminiStatusLabel->setStyleSheet("color: #f87171;");
        m_geminiStatusLabel->setText("Please enter a Gemini API key first.");
        return;
    }

    m_geminiStatusLabel->setStyleSheet("color: #38bdf8;");
    m_geminiStatusLabel->setText("Testing connection...");

    Services::GeminiClient::instance().setApiKey(key);
    Services::GeminiClient::instance().testConnection([this](bool success, const QString& msg) {
        if (success) {
            m_geminiStatusLabel->setStyleSheet("color: #4ade80;");
            m_geminiStatusLabel->setText("✅ " + msg);
        } else {
            m_geminiStatusLabel->setStyleSheet("color: #f87171;");
            m_geminiStatusLabel->setText("❌ " + msg);
        }
    });
}

void SettingsDialog::onBrowseDownloadPath() {
    QString dir = QFileDialog::getExistingDirectory(this, "Select Output Directory", m_downloadPathEdit->text());
    if (!dir.isEmpty()) {
        m_downloadPathEdit->setText(dir);
    }
}

void SettingsDialog::loadSettings() {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    m_geminiKeyEdit->setText(settings.value("gemini_api_key", "").toString());
    m_openaiKeyEdit->setText(settings.value("openai_api_key", "").toString());
    m_tripoKeyEdit->setText(settings.value("tripo_api_key", "").toString());
    m_themeCombo->setCurrentText(settings.value("theme", "Neon Cyberpunk").toString());
    m_autosaveSlider->setValue(settings.value("autosave_interval", 30).toInt());
    m_downloadPathEdit->setText(settings.value("download_path", QDir::homePath() + "/PromptModifier2/Outputs").toString());

    // Typography loading
    QString curMain = App::Application::getMainFontFamily();
    int idx = m_fontFamilyCombo->findText(curMain);
    if (idx >= 0) m_fontFamilyCombo->setCurrentIndex(idx);

    float curSize = App::Application::getMainFontSize();
    if (std::abs(curSize - 9.0f) < 0.2f) m_fontSizeCombo->setCurrentIndex(0);
    else if (std::abs(curSize - 9.5f) < 0.2f) m_fontSizeCombo->setCurrentIndex(1);
    else if (std::abs(curSize - 10.0f) < 0.2f) m_fontSizeCombo->setCurrentIndex(2);
    else if (std::abs(curSize - 10.5f) < 0.2f) m_fontSizeCombo->setCurrentIndex(3);
    else if (std::abs(curSize - 11.0f) < 0.2f) m_fontSizeCombo->setCurrentIndex(4);
    else if (std::abs(curSize - 12.0f) < 0.2f) m_fontSizeCombo->setCurrentIndex(5);
    else if (std::abs(curSize - 13.0f) < 0.2f) m_fontSizeCombo->setCurrentIndex(6);
    else if (std::abs(curSize - 14.0f) < 0.2f) m_fontSizeCombo->setCurrentIndex(7);
    else m_fontSizeCombo->setCurrentIndex(2);

    QString curTitle = App::Application::getTitleFontFamily();
    int tIdx = m_titleFontCombo->findText(curTitle);
    if (tIdx >= 0) m_titleFontCombo->setCurrentIndex(tIdx);

    // Tray loading
    QString closeAct = settings.value("tray/close_action", "ask").toString();
    bool minOnClose = settings.value("tray/minimize_to_tray_on_close", closeAct == "tray").toBool();
    m_minimizeToTrayCheck->setChecked(minOnClose);
    if (closeAct == "tray") m_closeActionCombo->setCurrentIndex(1);
    else if (closeAct == "quit") m_closeActionCombo->setCurrentIndex(2);
    else m_closeActionCombo->setCurrentIndex(0);

    QString minAct = settings.value("tray/minimize_action", "taskbar").toString();
    bool minOnMin = settings.value("tray/minimize_to_tray_on_minimize", minAct == "tray").toBool();
    m_minimizeToTrayOnMinCheck->setChecked(minOnMin);
    if (minAct == "tray") m_minimizeActionCombo->setCurrentIndex(1);
    else m_minimizeActionCombo->setCurrentIndex(0);
}

void SettingsDialog::saveSettings() {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    settings.setValue("gemini_api_key", m_geminiKeyEdit->text().trimmed());
    settings.setValue("openai_api_key", m_openaiKeyEdit->text().trimmed());
    Services::TripoClient::instance().setApiKey(m_tripoKeyEdit->text().trimmed());
    settings.setValue("theme", m_themeCombo->currentText());
    settings.setValue("autosave_interval", m_autosaveSlider->value());
    settings.setValue("download_path", m_downloadPathEdit->text().trimmed());

    // Tray saving
    QString closeStr = "ask";
    if (m_closeActionCombo->currentIndex() == 1) closeStr = "tray";
    else if (m_closeActionCombo->currentIndex() == 2) closeStr = "quit";
    settings.setValue("tray/close_action", closeStr);
    settings.setValue("tray/minimize_to_tray_on_close", m_minimizeToTrayCheck->isChecked());

    QString minStr = (m_minimizeActionCombo->currentIndex() == 1) ? "tray" : "taskbar";
    settings.setValue("tray/minimize_action", minStr);
    settings.setValue("tray/minimize_to_tray_on_minimize", m_minimizeToTrayOnMinCheck->isChecked());

    // Save & apply typography
    QString chosenFamily = m_fontFamilyCombo->currentText();
    float chosenSize = 10.0f;
    int sIdx = m_fontSizeCombo->currentIndex();
    if (sIdx == 0) chosenSize = 9.0f;
    else if (sIdx == 1) chosenSize = 9.5f;
    else if (sIdx == 2) chosenSize = 10.0f;
    else if (sIdx == 3) chosenSize = 10.5f;
    else if (sIdx == 4) chosenSize = 11.0f;
    else if (sIdx == 5) chosenSize = 12.0f;
    else if (sIdx == 6) chosenSize = 13.0f;
    else if (sIdx == 7) chosenSize = 14.0f;

    QString chosenTitle = m_titleFontCombo->currentText();

    App::Application::setMainFontFamily(chosenFamily, chosenSize);
    App::Application::setTitleFontFamily(chosenTitle);

    Services::GeminiClient::instance().setApiKey(m_geminiKeyEdit->text().trimmed());
}

void SettingsDialog::onSaveAndClose() {
    saveSettings();
    accept();
}

} // namespace UI
