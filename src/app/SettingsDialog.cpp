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

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Preferences & System Settings (Ctrl + K)");
    setWindowFlags(Qt::FramelessWindowHint | Qt::Dialog);
    setAttribute(Qt::WA_StyledBackground, true);
    resize(1280, 860);
    setMinimumSize(920,600);
    setupUi();
    Design::applyDialog(this);
    loadSettings();
    connectLiveSettings();
    new NotificationPreferences::Observer(this,[this]{
        const QSignalBlocker a(m_notificationsCheck),b(m_notificationDurationSlider);
        m_notificationsCheck->setChecked(NotificationPreferences::enabled());
        m_notificationDurationSlider->setValue(NotificationPreferences::seconds());
        m_notificationDurationLabel->setText(QString("%1 s").arg(NotificationPreferences::seconds()));
    });
}

void SettingsDialog::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 14);
    mainLayout->setSpacing(12);

    mainLayout->addWidget(new DialogTitleBar(this));

    m_tabWidget = new QTabWidget(this);
    const auto addPage=[this](QWidget* page,const QString& title) {
        if(!qobject_cast<QScrollArea*>(page)) {
            auto* scroll=new QScrollArea;scroll->setFrameShape(QFrame::NoFrame);scroll->setWidgetResizable(true);scroll->setWidget(page);page=scroll;
        }
        m_tabWidget->addTab(page,title);
    };
    addPage(createApiTab(), "🔑 API Keys");
    addPage(createAppearanceTab(), "🎨 Appearance");
    addPage(createAutosaveTab(), "💾 Autosave & Storage");
    addPage(createModelsTab(), "🧠 Models & AI");
    addPage(createSoundTab(), "🔊 Sound");
    addPage(createCloudTab(), "☁️ Cloud & Backup");
    addPage(createTrayTab(), "🗔 Tray & Window");
    auto* shortcuts=new QWidget(this);
    auto* shortcutsLayout=new QVBoxLayout(shortcuts);shortcutsLayout->setContentsMargins(0,0,0,0);
    m_tabWidget->addTab(shortcuts, "Горячие клавиши");
    connect(m_tabWidget,&QTabWidget::currentChanged,shortcuts,[shortcuts,shortcutsLayout](int index){
        if(index==7 && shortcutsLayout->count()==0)
            shortcutsLayout->addWidget(ShortcutRegistry::instance().createEditor(shortcuts));
    });
    for(auto* source:{m_defaultTextModelCombo,m_defaultImageModelCombo,m_defaultProModelCombo,m_defaultEditorModelCombo,m_defaultSpeechModelCombo,m_closeActionCombo,m_minimizeActionCombo}) {
        auto* grid=qobject_cast<QGridLayout*>(source->parentWidget()->layout());
        if(!grid)continue;
        int row,column,rowSpan,columnSpan;grid->getItemPosition(grid->indexOf(source),&row,&column,&rowSpan,&columnSpan);
        grid->removeWidget(source);auto* cards=settingChoices(source,IconType::SettingsGear,source->parentWidget(),2);
        grid->addWidget(cards,row,column,rowSpan,columnSpan);
    }
    m_tabWidget->tabBar()->hide();
    auto* categories=new QListWidget(this);categories->setObjectName("settingsCategoryList");categories->setFixedWidth(206);
    categories->setIconSize(QSize(22,22));categories->setSpacing(3);
    categories->setStyleSheet("QListWidget {background:#0d1725;border:0;} QListWidget::item {padding:12px 10px;border:0;border-radius:8px;color:#afc7e0;} QListWidget::item:selected {background:#075782;color:#e4f5ff;} QListWidget::item:hover {background:#172e44;}");
    const QList<IconType> icons{IconType::SettingsGear,IconType::PalettePicker,IconType::Save,IconType::GenerationBolt,IconType::StatusToggleBars,IconType::ArchiveBox,IconType::WinMinimize};
    for(int i=0;i<m_tabWidget->count();++i) {
        auto* item=new QListWidgetItem(VectorIcons::get(icons.value(i,IconType::SettingsGear),22,"#57bfe9"),Design::plainLabel(m_tabWidget->tabText(i)),categories);item->setSizeHint(QSize(186,50));
    }
    connect(categories,&QListWidget::currentRowChanged,m_tabWidget,&QTabWidget::setCurrentIndex);
    connect(m_tabWidget,&QTabWidget::currentChanged,categories,[categories](int row){categories->setCurrentRow(row);});categories->setCurrentRow(1);
    auto* body=new QHBoxLayout;body->setSpacing(12);body->addWidget(categories);body->addWidget(m_tabWidget,1);mainLayout->addLayout(body,1);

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
    auto* w=new QWidget;w->setObjectName("appearanceSettingsPage");
    auto* layout=new QVBoxLayout(w);layout->setContentsMargins(12,12,12,12);layout->setSpacing(12);
    auto* title=new QLabel("Appearance",w);title->setStyleSheet("font-size:24px;font-weight:600;color:#e2ecfa;");layout->addWidget(title);
    auto* subtitle=new QLabel("Themes, panel rendering, cursors, node controls and typography. Changes apply immediately.",w);subtitle->setWordWrap(true);subtitle->setStyleSheet("color:#90abc7;font-size:12px;");layout->addWidget(subtitle);
    const auto combo=[w](const QString& name,const QStringList& values) {auto* c=new QComboBox(w);c->setObjectName(name);c->addItems(values);return c;};
    const auto numbers=[w](const QString& name,const QList<int>& values) {auto* c=new QComboBox(w);c->setObjectName(name);for(int v:values)c->addItem(QString("%1 px").arg(v),v);return c;};
    const auto section=[&](const QString& name,const QString& description,IconType icon) {QVBoxLayout* content=nullptr;layout->addWidget(settingSection(name,description,icon,w,&content));return content;};
    const auto choices=[&](QVBoxLayout* section,const QString& label,QComboBox* value,IconType icon,int columns=3,bool themes=false) {
        if(!label.isEmpty()){auto* heading=new QLabel(label,w);heading->setStyleSheet("font-size:12px;font-weight:600;color:#afc7e0;");section->addWidget(heading);}
        section->addWidget(settingChoices(value,icon,w,columns,themes));
    };
    auto* notices=section("Notifications","Popup visibility and duration. The header bell controls the same setting.",IconType::NotificationBell);
    m_notificationsCheck=new SwitchSetting("Show popup notifications",w);m_notificationsCheck->setObjectName("notificationsEnabled");notices->addWidget(m_notificationsCheck);
    auto* timing=new QHBoxLayout;timing->addWidget(new QLabel("Display duration",w));
    m_notificationDurationSlider=new QSlider(Qt::Horizontal,w);m_notificationDurationSlider->setObjectName("notificationDurationSeconds");m_notificationDurationSlider->setRange(1,30);m_notificationDurationSlider->setSingleStep(1);timing->addWidget(m_notificationDurationSlider,1);
    m_notificationDurationLabel=new QLabel(w);m_notificationDurationLabel->setMinimumWidth(40);timing->addWidget(m_notificationDurationLabel);
    connect(m_notificationDurationSlider,&QSlider::valueChanged,this,[this](int value){m_notificationDurationLabel->setText(QString("%1 s").arg(value));});notices->addLayout(timing);
    auto* visual=section("Visual Theme","Choose the application color palette.",IconType::PalettePicker);
    m_themeCombo=combo("themeCombo",{"Neon Cyberpunk","Midnight Blue","Obsidian Dark","Emerald Matrix","Deep Violet","Solarized Dark","Slate Minimal"});
    choices(visual,{},m_themeCombo,IconType::PalettePicker,4,true);
    auto* panels=section("Panels & Glass","Choose the panel material and its shared visual effects.",IconType::Cube3D);
    m_panelStyleCombo=new QComboBox(w);m_panelStyleCombo->setObjectName("panelStyleCombo");
    m_panelStyleCombo->addItem("Flat / Gradient — Opaque panels","flat");m_panelStyleCombo->addItem("Glass Effect — Blurred panels","glass");
    choices(panels,{},m_panelStyleCombo,IconType::TwoCapsules,2);
    m_glassBorderCheck=new SwitchSetting("Show Glass Panel Outline",w);m_glassBorderCheck->setObjectName("glassBorderEnabled");panels->addWidget(m_glassBorderCheck);
    m_glassBorderColorCombo=new QComboBox(w);m_glassBorderColorCombo->setObjectName("glassBorderColorCombo");
    for(const auto& pair:{qMakePair("White / Ice Blue","white"),qMakePair("Gray / Slate","gray"),qMakePair("Dark Blue","navy"),qMakePair("Black / Midnight","black")})m_glassBorderColorCombo->addItem(pair.first,pair.second);
    choices(panels,"Outline color",m_glassBorderColorCombo,IconType::Grid2x2,4);
    m_glassShimmerCheck=new SwitchSetting("Enable Shared Window Shimmer",w);m_glassShimmerCheck->setObjectName("glassShimmerEnabled");panels->addWidget(m_glassShimmerCheck);
    auto* cursors=section("Cursor Style","Choose the canvas pointer appearance.",IconType::CursorSkinArrow);
    m_cursorSkinCombo=combo("cursorSkinCombo",{"Cyberpunk Cyan","Neon Gold","Minimal Glow","Standard"});choices(cursors,{},m_cursorSkinCombo,IconType::CursorSkinArrow,4);
    auto* wires=section("Connections","Choose how connections travel between nodes.",IconType::SplineWire);
    m_wireStyleCombo=combo("wireStyleCombo",{"Cubic Bezier Spline","Orthogonal (Right-Angle)","Straight Line"});choices(wires,{},m_wireStyleCombo,IconType::SplineWire);
    auto* nodes=section("Node Appearance","Node icons, controls, corners and hover behavior.",IconType::Grid2x2);
    m_nodeIconStyleCombo=new QComboBox(w);m_nodeIconStyleCombo->setObjectName("nodeIconStyleCombo");
    m_nodeIconStyleCombo->addItem("Outline — Contour icons","outline");m_nodeIconStyleCombo->addItem("Flat Filled — Solid icons","filled");choices(nodes,"Header icons",m_nodeIconStyleCombo,IconType::Cube3D,2);
    m_nodeButtonSizeCombo=numbers("nodeButtonSizeCombo",{32,24,18});choices(nodes,"Header button size",m_nodeButtonSizeCombo,IconType::Grid2x2);
    m_nodeButtonRadiusCombo=numbers("nodeButtonRadiusCombo",{0,3,7,10});choices(nodes,"Button corner radius",m_nodeButtonRadiusCombo,IconType::TwoCapsules,4);
    m_nodeFrameRadiusCombo=numbers("nodeFrameRadiusCombo",{0,8,15,22});choices(nodes,"Node corner radius",m_nodeFrameRadiusCombo,IconType::Grid2x2,4);
    m_hoverHighlightCheck=new SwitchSetting("Enable Node Hover Glow & Bring to Front",w);m_hoverHighlightCheck->setObjectName("nodeGlowEnabled");nodes->addWidget(m_hoverHighlightCheck);
    auto* headers=section("App & Modal Headers","Shared control sizes for the main window and modal title bars.",IconType::WinMaximize);
    m_windowHeaderSizeCombo=numbers("windowHeaderSizeCombo",{18,24,32});choices(headers,"Button size",m_windowHeaderSizeCombo,IconType::Grid2x2);
    m_windowHeaderRadiusCombo=numbers("windowHeaderRadiusCombo",{0,3,7,10});choices(headers,"Button corner radius",m_windowHeaderRadiusCombo,IconType::TwoCapsules,4);
    auto* fonts=section("Typography","Choose text fonts and size independently from the panel controls.",IconType::LetterT);
    m_fontFamilyCombo=combo("fontFamilyCombo",App::Application::getAvailableFontFamilies());choices(fonts,"Interface font",m_fontFamilyCombo,IconType::LetterT);
    m_fontSizeCombo=combo("fontSizeCombo",{"9 pt (Compact)","9.5 pt","10 pt (Default)","10.5 pt","11 pt (Medium)","12 pt (Large)","13 pt","14 pt (Extra Large)"});choices(fonts,"Interface font size",m_fontSizeCombo,IconType::LetterT,4);
    m_titleFontCombo=combo("titleFontCombo",App::Application::getAvailableFontFamilies());choices(fonts,"Title / logo font",m_titleFontCombo,IconType::LetterT);
    layout->addStretch();auto* scroll=new QScrollArea;scroll->setObjectName("appearanceSettingsScroll");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setWidget(w);return scroll;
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

    auto* grp = new QGroupBox("Текст и рассуждение", w);
    auto* grpLayout = new QGridLayout(grp);grpLayout->setSpacing(12);
    m_defaultTextModelCombo = new QComboBox(grp);m_defaultTextModelCombo->setObjectName("defaultTextModel");m_defaultTextModelCombo->addItems(Services::Models::flash());
    m_defaultProModelCombo = new QComboBox(grp);m_defaultProModelCombo->addItems(Services::Models::pro());
    grpLayout->addWidget(new QLabel("Flash / промпты:"),0,0);grpLayout->addWidget(m_defaultTextModelCombo,0,1);
    grpLayout->addWidget(new QLabel("Pro / рассуждение:"),1,0);grpLayout->addWidget(m_defaultProModelCombo,1,1);
    m_temperatureSlider = new QSlider(Qt::Horizontal,grp);m_temperatureSlider->setRange(0,100);m_temperatureSlider->setValue(70);
    m_temperatureLabel = new QLabel("0.70",grp);m_temperatureLabel->setFixedWidth(40);
    connect(m_temperatureSlider,&QSlider::valueChanged,this,[this](int value){m_temperatureLabel->setText(QString::number(value/100.0,'f',2));});
    grpLayout->addWidget(new QLabel("Температура:"),2,0);grpLayout->addWidget(m_temperatureSlider,2,1);grpLayout->addWidget(m_temperatureLabel,2,2);
    layout->addWidget(grp);
    auto* images = new QGroupBox("Изображения",w);auto* imageRows = new QGridLayout(images);imageRows->setSpacing(12);
    m_defaultImageModelCombo = new QComboBox(images);m_defaultEditorModelCombo = new QComboBox(images);
    for(const auto& entry:Services::Models::images()){m_defaultImageModelCombo->addItem(entry.id);m_defaultEditorModelCombo->addItem(entry.id);}
    imageRows->addWidget(new QLabel("Генерация:"),0,0);imageRows->addWidget(m_defaultImageModelCombo,0,1);
    imageRows->addWidget(new QLabel("Редактирование:"),1,0);imageRows->addWidget(m_defaultEditorModelCombo,1,1);layout->addWidget(images);
    auto* speech = new QGroupBox("Речь и диктовка",w);auto* speechRows = new QVBoxLayout(speech);
    speechRows->addWidget(new QLabel("Модель распознавания речи по умолчанию:"));
    m_defaultSpeechModelCombo = new QComboBox(speech);m_defaultSpeechModelCombo->setObjectName("speechTranscriptionModel");
    populateSpeechModels(m_defaultSpeechModelCombo);
    speechRows->addWidget(m_defaultSpeechModelCombo);layout->addWidget(speech);
    for(auto* combo:{m_defaultTextModelCombo,m_defaultProModelCombo,m_defaultImageModelCombo,m_defaultEditorModelCombo,m_defaultSpeechModelCombo})combo->setMinimumHeight(40);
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

    m_autoBackupCheck = new SwitchSetting("Enable automatic daily local project backup (.PMP)", grp);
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

    m_minimizeToTrayCheck = new SwitchSetting("Сворачивать в трей при закрытии (крестик)", grp);
    grpLayout->addWidget(m_minimizeToTrayCheck, 0, 0, 1, 2);

    grpLayout->addWidget(new QLabel("Действие при закрытии окна:"), 1, 0);
    m_closeActionCombo = new QComboBox(grp);
    m_closeActionCombo->addItems({"Спрашивать действие (Диалог)", "Сворачивать в трей", "Закрывать приложение"});
    grpLayout->addWidget(m_closeActionCombo, 1, 1);

    m_minimizeToTrayOnMinCheck = new SwitchSetting("Сворачивать в трей при сворачивании окна", grp);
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

void SettingsDialog::refreshSettings() {
    // Reuse the dialog, but read current preferences without triggering live saves.
    m_applying=true;
    std::vector<std::unique_ptr<QSignalBlocker>> blockers;
    for(auto* combo:findChildren<QComboBox*>())blockers.push_back(std::make_unique<QSignalBlocker>(combo));
    for(auto* check:findChildren<QCheckBox*>())blockers.push_back(std::make_unique<QSignalBlocker>(check));
    for(auto* slider:findChildren<QSlider*>())blockers.push_back(std::make_unique<QSignalBlocker>(slider));
    for(auto* edit:findChildren<QLineEdit*>())blockers.push_back(std::make_unique<QSignalBlocker>(edit));
    loadSettings();
    // Choice groups and value labels also need the refreshed values.
    blockers.clear();
    for(auto* combo:findChildren<QComboBox*>())emit combo->currentIndexChanged(combo->currentIndex());
    for(auto* slider:findChildren<QSlider*>())emit slider->valueChanged(slider->value());
    m_applying=false;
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
    m_defaultImageModelCombo->setCurrentText(Services::Models::normalize(settings.value("models/default_image",m_defaultImageModelCombo->currentText()).toString()));
    m_defaultProModelCombo->setCurrentText(settings.value("models/default_pro","gemini-3.1-pro-preview").toString());
    m_defaultEditorModelCombo->setCurrentText(Services::Models::normalize(settings.value("models/default_editor","gemini-nano-banana-2.1").toString()));
    m_defaultSpeechModelCombo->setCurrentIndex(qMax(0,m_defaultSpeechModelCombo->findData(Services::Models::speechDefault())));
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

    m_notificationsCheck->setChecked(NotificationPreferences::enabled());
    m_notificationDurationSlider->setValue(NotificationPreferences::seconds());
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
    settings.setValue("models/default_pro",m_defaultProModelCombo->currentText());
    settings.setValue("models/default_editor",m_defaultEditorModelCombo->currentText());
    settings.setValue("models/default_speech",m_defaultSpeechModelCombo->currentData());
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
    settings.sync();
    NotificationPreferences::set(m_notificationsCheck->isChecked(),m_notificationDurationSlider->value());
    m_applying=false;emit preferencesChanged();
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
