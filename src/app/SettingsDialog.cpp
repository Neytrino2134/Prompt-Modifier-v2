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
#include "rendering/NodeAppearance.h"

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
    resize(1040, 720);
    setMinimumSize(920,600);
    setupUi();
    Design::applyDialog(this);
    loadSettings();
    connectLiveSettings();
}

void SettingsDialog::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 14);
    mainLayout->setSpacing(12);

    mainLayout->addWidget(new DialogTitleBar(this));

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

    m_cancelBtn = new QPushButton("Close", this);
    m_cancelBtn->setObjectName("secondaryBtn");
    connect(m_cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(m_cancelBtn);

    btnLayout->insertWidget(0,new QLabel("Changes are applied and saved automatically",this));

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

    grpLayout->addWidget(new QLabel("Panel Style:"), 1, 0);
    m_panelStyleCombo = new QComboBox(grp);
    m_panelStyleCombo->setObjectName("panelStyleCombo");
    m_panelStyleCombo->addItem("Flat / Gradient — Maximum performance", "flat");
    m_panelStyleCombo->addItem("Glass Effect — Blurred panels", "glass");
    grpLayout->addWidget(m_panelStyleCombo, 1, 1);

    grpLayout->addWidget(new QLabel("Cursor Skin:"), 2, 0);
    m_cursorSkinCombo = new QComboBox(grp);
    m_cursorSkinCombo->addItems({"Cyberpunk Cyan", "Neon Gold", "Minimal Glow", "Standard"});
    grpLayout->addWidget(m_cursorSkinCombo, 2, 1);

    grpLayout->addWidget(new QLabel("Connection Wire Style:"), 3, 0);
    m_wireStyleCombo = new QComboBox(grp);
    m_wireStyleCombo->addItems({"Cubic Bezier Spline", "Orthogonal (Right-Angle)", "Straight Line"});
    grpLayout->addWidget(m_wireStyleCombo, 3, 1);

    m_hoverHighlightCheck = new QCheckBox("Enable Node Hover Glow & Bring to Front", grp);
    m_hoverHighlightCheck->setObjectName("nodeGlowEnabled");
    m_hoverHighlightCheck->setChecked(true);
    grpLayout->addWidget(m_hoverHighlightCheck, 4, 0, 1, 2);
    m_nodeIconStyleCombo=new QComboBox(grp);
    m_nodeIconStyleCombo->setObjectName("nodeIconStyleCombo");
    m_nodeIconStyleCombo->addItem("Outline — Contour icons","outline");
    m_nodeIconStyleCombo->addItem("Flat Filled — Solid icons","filled");
    grpLayout->addWidget(new QLabel("Node Header Icons:"),5,0);
    grpLayout->addWidget(m_nodeIconStyleCombo,5,1);
    m_nodeButtonSizeCombo=new QComboBox(grp);m_nodeButtonSizeCombo->setObjectName("nodeButtonSizeCombo");
    for(int size:{32,24,18})m_nodeButtonSizeCombo->addItem(size==32?"Large — 32 × 32 px":size==24?"Medium — 24 × 24 px":"Small — 18 × 18 px",size);
    grpLayout->addWidget(new QLabel("Header Button Size:"),6,0);grpLayout->addWidget(m_nodeButtonSizeCombo,6,1);
    auto radiusCombo=[&](const QString& name,const QList<int>& radii) {
        auto* combo=new QComboBox(grp);combo->setObjectName(name);
        const QStringList labels{"Square","Small","Medium","Large"};
        for(int i=0;i<radii.size();++i)combo->addItem(labels[i]+QString(" — %1 px").arg(radii[i]),radii[i]);
        return combo;
    };
    m_nodeButtonRadiusCombo=radiusCombo("nodeButtonRadiusCombo",{0,3,7,10});
    m_nodeFrameRadiusCombo=radiusCombo("nodeFrameRadiusCombo",{0,8,15,22});
    grpLayout->addWidget(new QLabel("Button Corner Radius:"),7,0);grpLayout->addWidget(m_nodeButtonRadiusCombo,7,1);
    grpLayout->addWidget(new QLabel("Node Corner Radius:"),8,0);grpLayout->addWidget(m_nodeFrameRadiusCombo,8,1);

    m_windowHeaderSizeCombo=new QComboBox(grp);m_windowHeaderSizeCombo->setObjectName("windowHeaderSizeCombo");
    for(int size:{18,24,32})m_windowHeaderSizeCombo->addItem(QString("%1 × %1 px").arg(size),size);
    m_windowHeaderRadiusCombo=radiusCombo("windowHeaderRadiusCombo",{0,3,7,10});
    grpLayout->addWidget(new QLabel("App / Modal Header Button Size:"),9,0);grpLayout->addWidget(m_windowHeaderSizeCombo,9,1);
    grpLayout->addWidget(new QLabel("App / Modal Button Corner Radius:"),10,0);grpLayout->addWidget(m_windowHeaderRadiusCombo,10,1);
    m_glassBorderCheck=new QCheckBox("Show Glass Panel Outline",grp);m_glassBorderCheck->setObjectName("glassBorderEnabled");
    m_glassBorderColorCombo=new QComboBox(grp);m_glassBorderColorCombo->setObjectName("glassBorderColorCombo");
    for(const auto& pair:{qMakePair("White / Ice Blue","white"),qMakePair("Gray / Slate","gray"),qMakePair("Dark Blue","navy"),qMakePair("Black / Midnight","black")})m_glassBorderColorCombo->addItem(pair.first,pair.second);
    grpLayout->addWidget(m_glassBorderCheck,11,0,1,2);
    grpLayout->addWidget(new QLabel("Glass Outline Color:"),12,0);grpLayout->addWidget(m_glassBorderColorCombo,12,1);
    m_glassShimmerCheck=new QCheckBox("Enable Shared Window Shimmer",grp);m_glassShimmerCheck->setObjectName("glassShimmerEnabled");
    grpLayout->addWidget(m_glassShimmerCheck,13,0,1,2);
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
    auto* scroll=new QScrollArea();scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(w);
    return scroll;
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
    m_autosaveSlider->setObjectName("autosaveIntervalMinutes");
    m_autosaveSlider->setRange(1, 60);
    m_autosaveSlider->setValue(1);
    grpLayout->addWidget(m_autosaveSlider, 0, 1);

    m_autosaveLabel = new QLabel("1 min", grp);
    m_autosaveLabel->setFixedWidth(55);
    connect(m_autosaveSlider, &QSlider::valueChanged, [this](int val) {
        m_autosaveLabel->setText(QString("%1 min").arg(val));
    });
    grpLayout->addWidget(m_autosaveLabel, 0, 2);

    grpLayout->addWidget(new QLabel("Default Storage Folder:"), 1, 0);
    m_downloadPathEdit = new QLineEdit(grp);
    m_downloadPathEdit->setText(Services::StoragePaths::defaultRoot());
    m_downloadPathEdit->setObjectName("storageRootDirectory");
    grpLayout->addWidget(m_downloadPathEdit, 1, 1);

    auto* browseBtn = new QPushButton("Browse...", grp);
    browseBtn->setObjectName("secondaryBtn");
    connect(browseBtn, &QPushButton::clicked, this, &SettingsDialog::onBrowseDownloadPath);
    grpLayout->addWidget(browseBtn, 1, 2);

    auto* folders = new QLabel("Images / Projects / Canvas / ZIP / 3D Models / Screenshots\nDownloads save automatically. File pickers open in the matching folder.", grp);
    folders->setWordWrap(true);
    grpLayout->addWidget(folders, 2, 0, 1, 3);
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
        emit m_downloadPathEdit->editingFinished();
    }
}

void SettingsDialog::loadSettings() {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    m_geminiKeyEdit->setText(settings.value("gemini_api_key", "").toString());
    m_openaiKeyEdit->setText(settings.value("openai_api_key", "").toString());
    m_tripoKeyEdit->setText(settings.value("tripo_api_key", "").toString());
    m_themeCombo->setCurrentText(settings.value("theme", "Neon Cyberpunk").toString());
    m_panelStyleCombo->setCurrentIndex(settings.value("interface/panel_style", "glass").toString() == "glass" ? 1 : 0);
    m_glassShimmerCheck->setChecked(settings.value("interface/glass_shimmer_enabled",true).toBool());
    m_glassBorderCheck->setChecked(settings.value("interface/glass_border_enabled",true).toBool());
    const int glassColor=m_glassBorderColorCombo->findData(settings.value("interface/glass_border_color","white").toString());
    m_glassBorderColorCombo->setCurrentIndex(glassColor>=0?glassColor:0);
    m_hoverHighlightCheck->setChecked(settings.value("interface/node_glow",true).toBool());
    m_nodeIconStyleCombo->setCurrentIndex(settings.value("interface/node_icon_style","outline").toString()=="filled"?1:0);
    for(auto pair:{qMakePair(m_nodeButtonSizeCombo,settings.value("interface/node_button_size",32).toInt()),qMakePair(m_nodeButtonRadiusCombo,settings.value("interface/node_button_radius",7).toInt()),qMakePair(m_nodeFrameRadiusCombo,settings.value("interface/node_frame_radius",15).toInt())}) {
        const int index=pair.first->findData(pair.second);pair.first->setCurrentIndex(index>=0?index:pair.first==m_nodeButtonSizeCombo?0:2);
    }
    m_windowHeaderSizeCombo->setCurrentIndex(m_windowHeaderSizeCombo->findData(HeaderAppearance::size()));
    const int headerRadiusIndex=m_windowHeaderRadiusCombo->findData(settings.value("interface/window_header_button_radius",7).toInt());
    m_windowHeaderRadiusCombo->setCurrentIndex(headerRadiusIndex>=0?headerRadiusIndex:2);
    m_cursorSkinCombo->setCurrentIndex(settings.value("interface/cursor_skin",0).toInt());
    m_wireStyleCombo->setCurrentIndex(settings.value("interface/wire_style",0).toInt());
    m_defaultTextModelCombo->setCurrentText(settings.value("models/default_text",m_defaultTextModelCombo->currentText()).toString());
    m_defaultImageModelCombo->setCurrentText(settings.value("models/default_image",m_defaultImageModelCombo->currentText()).toString());
    m_temperatureSlider->setValue(settings.value("models/temperature",70).toInt());
    m_soundCompleteCheck->setChecked(settings.value("sound/complete",true).toBool());
    m_soundErrorCheck->setChecked(settings.value("sound/error",true).toBool());
    m_soundVolumeSlider->setValue(settings.value("sound/volume",75).toInt());
    m_autoBackupCheck->setChecked(settings.value("cloud/auto_backup",false).toBool());
    m_autosaveSlider->setValue(settings.value("autosave_interval_minutes",std::max(1,(settings.value("autosave_interval",30).toInt()+59)/60)).toInt());
    m_downloadPathEdit->setText(Services::StoragePaths::root());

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
    if(m_applying)return;
    m_applying=true;
    QSettings settings("PromptModifier2", "PromptModifierApp");
    settings.setValue("gemini_api_key", m_geminiKeyEdit->text().trimmed());
    settings.setValue("openai_api_key", m_openaiKeyEdit->text().trimmed());
    Services::TripoClient::instance().setApiKey(m_tripoKeyEdit->text().trimmed());
    settings.setValue("theme", m_themeCombo->currentText());
    settings.setValue("interface/panel_style", m_panelStyleCombo->currentData());
    settings.setValue("interface/glass_border_enabled",m_glassBorderCheck->isChecked());
    settings.setValue("interface/glass_border_color",m_glassBorderColorCombo->currentData());
    settings.setValue("interface/glass_shimmer_enabled",m_glassShimmerCheck->isChecked());
    GlassAppearance::load();
    settings.setValue("interface/node_glow",m_hoverHighlightCheck->isChecked());
    settings.setValue("interface/node_icon_style",m_nodeIconStyleCombo->currentData());
    Rendering::NodeAppearance::glowEnabled=m_hoverHighlightCheck->isChecked();
    Rendering::NodeAppearance::filledIcons=m_nodeIconStyleCombo->currentData()=="filled";
    const bool geometryChanged=Canvas::NodeVisualGeometry::buttonSize!=m_nodeButtonSizeCombo->currentData().toInt();
    Canvas::NodeVisualGeometry::buttonSize=m_nodeButtonSizeCombo->currentData().toInt();
    Canvas::NodeVisualGeometry::controlRadius=m_nodeButtonRadiusCombo->currentData().toInt();
    Canvas::NodeVisualGeometry::frameRadius=m_nodeFrameRadiusCombo->currentData().toInt();
    const bool headerChanged=HeaderAppearance::size()!=m_windowHeaderSizeCombo->currentData().toInt()
        || settings.value("interface/window_header_button_radius",7).toInt()!=m_windowHeaderRadiusCombo->currentData().toInt();
    settings.setValue("interface/window_header_button_size",m_windowHeaderSizeCombo->currentData());
    settings.setValue("interface/window_header_button_radius",m_windowHeaderRadiusCombo->currentData());
    if(headerChanged)HeaderAppearance::notify();
    settings.setValue("interface/node_button_size",Canvas::NodeVisualGeometry::buttonSize);
    settings.setValue("interface/node_button_radius",Canvas::NodeVisualGeometry::controlRadius);
    settings.setValue("interface/node_frame_radius",Canvas::NodeVisualGeometry::frameRadius);
    settings.setValue("interface/cursor_skin",m_cursorSkinCombo->currentIndex());
    settings.setValue("interface/wire_style",m_wireStyleCombo->currentIndex());
    settings.setValue("models/default_text",m_defaultTextModelCombo->currentText());
    settings.setValue("models/default_image",m_defaultImageModelCombo->currentText());
    settings.setValue("models/temperature",m_temperatureSlider->value());
    settings.setValue("sound/complete",m_soundCompleteCheck->isChecked());
    settings.setValue("sound/error",m_soundErrorCheck->isChecked());
    settings.setValue("sound/volume",m_soundVolumeSlider->value());
    settings.setValue("cloud/auto_backup",m_autoBackupCheck->isChecked());
    for (auto* widget : QApplication::allWidgets())
        if (auto* canvas = qobject_cast<CanvasWidget*>(widget)) {
            canvas->setGlassEnabled(m_panelStyleCombo->currentData().toString() == "glass");
            if(!Rendering::NodeAppearance::glowEnabled)for(const auto& [id,entity]:canvas->getScene().getAllEntities())entity->setHovered(false);
            if(geometryChanged)for(const auto& [id,entity]:canvas->getScene().getAllEntities())if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity)) {
                node->updatePortLayout();
                if(node->isCollapsed() && node->getKind()!=Canvas::NodeKind::RerouteDot) {
                    auto bounds=node->getBounds();bounds.height=node->getHeaderHeight();canvas->getScene().updateEntityBounds(id,bounds);
                }
            }
            canvas->update();
        }
    settings.setValue("autosave_interval_minutes", m_autosaveSlider->value());
    settings.setValue("autosave_interval", m_autosaveSlider->value()*60);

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

    if(chosenFamily!=App::Application::getMainFontFamily() || chosenSize!=App::Application::getMainFontSize())
        App::Application::setMainFontFamily(chosenFamily, chosenSize);
    if(chosenTitle!=App::Application::getTitleFontFamily())App::Application::setTitleFontFamily(chosenTitle);

    Services::GeminiClient::instance().setApiKey(m_geminiKeyEdit->text().trimmed());
    settings.sync();m_applying=false;emit preferencesChanged();
}

void SettingsDialog::connectLiveSettings() {
    for(auto* combo:findChildren<QComboBox*>())connect(combo,&QComboBox::currentIndexChanged,this,[this]{saveSettings();});
    for(auto* check:findChildren<QCheckBox*>())connect(check,&QCheckBox::toggled,this,[this]{saveSettings();});
    for(auto* slider:findChildren<QSlider*>())connect(slider,&QSlider::valueChanged,this,[this]{saveSettings();});
    for(auto* edit:{m_geminiKeyEdit,m_openaiKeyEdit,m_tripoKeyEdit})connect(edit,&QLineEdit::textChanged,this,[this]{saveSettings();});
    connect(m_downloadPathEdit,&QLineEdit::editingFinished,this,[this]{
        QString error;if(Services::StoragePaths::prepareRoot(m_downloadPathEdit->text().trimmed(),&error)) {
            QSettings settings("PromptModifier2","PromptModifierApp");
            const auto path=QDir::cleanPath(m_downloadPathEdit->text().trimmed());
            settings.setValue("storage/root_directory",path);settings.setValue("download_path",path);
            saveSettings();
        }
        else {m_downloadPathEdit->setToolTip(error);m_downloadPathEdit->setText(Services::StoragePaths::root());}
    });
}

void SettingsDialog::onSaveAndClose() {
    QString error;
    if (!Services::StoragePaths::prepareRoot(m_downloadPathEdit->text().trimmed(), &error)) {
        QMessageBox::warning(this, "Storage folder", error);
        return;
    }
    saveSettings();
    accept();
}

} // namespace UI
