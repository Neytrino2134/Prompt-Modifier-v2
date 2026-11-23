#include "ShortcutRegistry.h"
#include "CursorStyle.h"
#include "Localization.h"
#include <QSettings>
#include "NotificationPreferences.h"
#include <QSignalBlocker>
#include "HeaderActionRow.h"
#include "UiDesign.h"
#include "AppHeader.h"
#include "VectorIcons.h"
#include "ThemePalette.h"
#include "HeaderAppearance.h"
#include "Application.h"
#include <QMenu>
#include <QDesktopServices>
#include <QProcess>
#include <QUrl>
#include <QFileInfo>
#include <QDir>
#include "../services/StoragePaths.h"
#include <QFrame>
#include <QAction>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QWindow>
#include <QSvgRenderer>
#include <QPainter>
#include <QHBoxLayout>
#include <QStyleOptionButton>
#include "../services/BatchMode.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

HeaderModeButton::HeaderModeButton(QWidget* parent)
    : QPushButton(parent),
      m_directIcon(VectorIcons::get(IconType::GenerationBolt, 24, "#ffce6f", "#ffce6f", "#ffce6f")),
      m_batchIcon(VectorIcons::get(IconType::Cube3D, 24, "#5eead4", "#5eead4", "#5eead4")) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setProperty("i18nKeepText", true);
    m_animation.setDuration(150);
    m_animation.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_progress = value.toDouble();
        update();
    });
    connect(&I18n::Controller::instance(), &I18n::Controller::languageChanged, this, &HeaderModeButton::updateLanguage);
    updateLanguage();
}

void HeaderModeButton::updateLanguage() {
    const bool russian = I18n::Controller::instance().language() == "RU";
    m_directText = russian ? "Прямой" : "Direct";
    m_batchText = russian ? "Отложенный" : "Batch";
    setToolTip(russian ? "Переключить прямой / отложенный режим" : "Switch between Direct and Batch");
    setAccessibleName(m_batch ? m_batchText : m_directText);
    updateGeometry();
    update();
}

int HeaderModeButton::labelWidth() const {
    return qMax(fontMetrics().horizontalAdvance(m_directText), fontMetrics().horizontalAdvance(m_batchText)) + 6;
}

QSize HeaderModeButton::sizeHint() const {
    return {94 + (m_compact ? 0 : labelWidth()), minimumHeight()};
}

void HeaderModeButton::setBatch(bool batch, bool animate) {
    m_batch = batch;
    setAccessibleName(batch ? m_batchText : m_directText);
    m_animation.stop();
    const double target = batch ? 1.0 : 0.0;
    if (animate && isVisible() && m_progress != target) {
        m_animation.setStartValue(m_progress);
        m_animation.setEndValue(target);
        m_animation.start();
    } else {
        m_progress = target;
    }
    update();
}

void HeaderModeButton::paintEvent(QPaintEvent*) {
    // Paint both states within the same geometry so changing the mode never invalidates the row layout.
    QStyleOptionButton option;
    initStyleOption(&option);
    QPainter painter(this);
    style()->drawControl(QStyle::CE_PushButton, &option, &painter, this);
    painter.setRenderHint(QPainter::Antialiasing);

    if (m_progress > 0) {
        const QRectF border = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        painter.setBrush(QColor(13, 148, 136, qRound(64 * m_progress)));
        painter.setPen(QColor(13, 148, 136, qRound(255 * m_progress)));
        const qreal radius = qMin(8.0, height() / 2.0);
        painter.drawRoundedRect(border, radius, radius);
    }
    const int iconExtent = qMin(24, height() - 4);
    modeIcon().paint(&painter, QRect(12 + (24 - iconExtent) / 2, (height() - iconExtent) / 2, iconExtent, iconExtent));
    if (!m_compact) {
        painter.setPen(m_batch ? QColor("#b9f6ee") : option.palette.color(QPalette::ButtonText));
        painter.drawText(QRect(42, 0, width() - 100, height()), Qt::AlignLeft | Qt::AlignVCenter,
                         m_batch ? m_batchText : m_directText);
    }

    const qreal trackHeight = qMin(20, height() - 4);
    const qreal radius = trackHeight / 2;
    const QRectF track(width() - 50, (height() - trackHeight) / 2, 38, trackHeight);
    const QColor off("#33465c"), on = Theme::emerald();
    const auto mix = [this](int a, int b) { return qRound(a + (b - a) * m_progress); };
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(mix(off.red(), on.red()), mix(off.green(), on.green()), mix(off.blue(), on.blue())));
    painter.drawRoundedRect(track, radius, radius);
    painter.setBrush(QColor("#e2f1ff"));
    painter.drawEllipse(QPointF(track.left() + 11 + 16 * m_progress, track.center().y()), radius - 2, radius - 2);
}

namespace {
QIcon headerIcon(IconType type,int size=20,const QString& normal="#94a3b8",
                 const QString& active="#94a3b8",const QString& ="#94a3b8") {
    return VectorIcons::get(type,size,normal,active=="#ffffff"?normal:active,normal);
}
QIcon mediaPanelIcon() {
    QIcon icon;
    for(auto state:{QIcon::Off,QIcon::On}) {
        auto svg=VectorIcons::getSvgTemplate(IconType::MediaPlay);
        svg.replace("fill=\"COLOR\" stroke=\"none\"","fill=\"none\" stroke=\"COLOR\" stroke-width=\"1.8\" stroke-linejoin=\"round\"");
        svg.replace("COLOR",state==QIcon::On?Theme::icon(QColor("#38bdf8")).name():QString("#94a3b8"));
        QPixmap image(64,64);image.fill(Qt::transparent);
        QPainter painter(&image);QSvgRenderer renderer(svg.toUtf8());renderer.render(&painter);painter.end();
        for(auto mode:{QIcon::Normal,QIcon::Active,QIcon::Selected})icon.addPixmap(image,mode,state);
    }
    return icon;
}
}

void AppHeader::createRow1Titlebar() {
    m_row1Widget = new HeaderActionRow(this);
    m_row1Widget->setFixedHeight(44);
    m_row1Widget->installEventFilter(this);
    auto *layout = new QHBoxLayout(m_row1Widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    // 1. Logo & App Title (Vector Sparkle + Prompt bold white + Modifier cyan)
    auto *logoBox = new QWidget(m_row1Widget);
    auto *logoLayout = new QHBoxLayout(logoBox);
    logoLayout->setContentsMargins(0, 0, 0, 0);
    logoLayout->setSpacing(6);

    auto *iconLabel = new QLabel(logoBox);
    QPixmap appLogoPix(":/icons/icon.png");
    if (!appLogoPix.isNull()) {
        iconLabel->setPixmap(appLogoPix.scaled(40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        iconLabel->setPixmap(VectorIcons::getPixmap(IconType::SparkleLogo, 24, "#00d2ff"));
    }
    logoLayout->addWidget(iconLabel);

    m_logoLabel = new QLabel(logoBox);
    m_logoLabel->setProperty("i18nKeepText", true);
    m_logoLabel->setFont(App::Application::getTitleFont(16.0f, QFont::Bold));
    m_logoLabel->setTextFormat(Qt::RichText);
    m_logoLabel->setText(
        QString("<span style=\"font-family:'%1'; color:#ffffff; font-size:16px; "
                "font-weight:700;\">Prompt</span><span style=\"font-family:'%1'; color:#00d2ff; "
                "font-size:16px; font-weight:700;\">Modifier</span> <span style=\"font-family:'%1'; "
                "color:#38bdf8; font-size:16px; font-weight:700;\">2</span>")
            .arg(App::Application::getTitleFontFamily()));
    logoLayout->addWidget(m_logoLabel);

    auto *verLabel = new QLabel("v0.1.0", logoBox);
    verLabel->setObjectName("headerVersionLabel");
    verLabel->setStyleSheet("background: #182232; color: #9ca3af; border: 1px solid #28374d; border-radius: "
                            "8px; padding: 0 10px; font-size: 11px; font-family: 'Consolas', monospace;");
    verLabel->setFixedHeight(40); // Same height as the header buttons beside it.
    verLabel->setAlignment(Qt::AlignCenter);
    logoLayout->addWidget(verLabel);

    layout->addWidget(logoBox);

    auto *sep1 = new QFrame(m_row1Widget);
    sep1->setFixedSize(1,28);
    sep1->setStyleSheet("background:#304962;border:0;");
    layout->addWidget(sep1);

    // 2. Quick Actions (Lang, Help, Clear Cache, Settings)
    m_currentLanguage=I18n::Controller::instance().language();
    m_langBtn = new QPushButton(m_currentLanguage, m_row1Widget);
    m_langBtn->setFixedSize(40, 40);m_langBtn->setProperty("grayText",true);
    m_langBtn->setToolTip("Toggle Language (RU / EN)");
    connect(m_langBtn, &QPushButton::clicked, this, [this]() {
        I18n::Controller::instance().setLanguage(I18n::Controller::instance().language()=="RU"?"EN":"RU");
        emit languageToggleRequested();
    });
    connect(&I18n::Controller::instance(),&I18n::Controller::languageChanged,this,[this] {
        m_currentLanguage=I18n::Controller::instance().language();m_langBtn->setText(m_currentLanguage);
    });
    layout->addWidget(m_langBtn);

    m_helpBtn = new QPushButton(m_row1Widget);
    m_helpBtn->setFixedSize(40, 40);
    m_helpBtn->setIcon(headerIcon(IconType::HelpQuestion, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_helpBtn->setToolTip("Help & Shortcuts (F1)");
    connect(m_helpBtn, &QPushButton::clicked, this, &AppHeader::helpRequested);
    layout->addWidget(m_helpBtn);



    m_settingsBtn = new QPushButton(m_row1Widget);
    m_settingsBtn->setObjectName("settingsButton");
    m_settingsBtn->setFixedSize(40, 40);
    m_settingsBtn->setIcon(headerIcon(IconType::SettingsGear, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_settingsBtn->setToolTip("Settings");
    connect(m_settingsBtn, &QPushButton::clicked, this, &AppHeader::settingsRequested);
    layout->addWidget(m_settingsBtn);
    auto* mediaBtn=new QPushButton(m_row1Widget);
    mediaBtn->setObjectName("mediaPanelToggleButton");
    Design::iconButton(mediaBtn,IconType::MediaPlay,40);
    new HeaderAppearance::Observer(mediaBtn,[mediaBtn]{mediaBtn->setIcon(mediaPanelIcon());});mediaBtn->setCheckable(true);
    mediaBtn->setProperty("iconToggle",true);
    mediaBtn->setToolTip("Показать / скрыть медиапанель");
    mediaBtn->setAccessibleName(mediaBtn->toolTip());
    connect(mediaBtn,&QPushButton::clicked,this,&AppHeader::mediaPanelToggleRequested);

    auto *editorBtn = new QPushButton(m_row1Widget);
    editorBtn->setObjectName("openImageEditorButton");
    editorBtn->setFixedSize(40,40);

    editorBtn->setCursor(Qt::PointingHandCursor);
    editorBtn->setIcon(headerIcon(IconType::CropPen, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    editorBtn->setToolTip("Открыть Image Editor");
    connect(editorBtn, &QPushButton::clicked, this, &AppHeader::imageEditorRequested);
    layout->addWidget(editorBtn);
    auto *captureBtn = new QPushButton(m_row1Widget);
    captureBtn->setObjectName("screenCaptureButton");
    captureBtn->setFixedSize(40,40);

    captureBtn->setCursor(Qt::PointingHandCursor);
    captureBtn->setIcon(headerIcon(IconType::Camera, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    captureBtn->setToolTip("Скриншот области → Image Viewer + буфер обмена");ShortcutRegistry::instance().bindWidget(captureBtn,"global.capture");
    connect(captureBtn, &QPushButton::clicked, this, &AppHeader::screenCaptureRequested);
    layout->addWidget(captureBtn);
    auto* clipboardBtn=new QPushButton(m_row1Widget);clipboardBtn->setObjectName("clipboardHubButton");
    Design::iconButton(clipboardBtn,IconType::Copy);clipboardBtn->setToolTip("Clipboard HUB");ShortcutRegistry::instance().bindWidget(clipboardBtn,"global.clipboard");
    connect(clipboardBtn,&QPushButton::clicked,this,&AppHeader::clipboardHubRequested);layout->addWidget(clipboardBtn);
    auto* meshFlowBtn=new QPushButton(m_row1Widget);meshFlowBtn->setObjectName("meshFlowButton");
    Design::iconButton(meshFlowBtn,IconType::Cube3D);meshFlowBtn->setToolTip("Открыть MeshFlow Pipeline Manager");
    meshFlowBtn->setAccessibleName(meshFlowBtn->toolTip());
    connect(meshFlowBtn,&QPushButton::clicked,this,&AppHeader::meshFlowRequested);layout->addWidget(meshFlowBtn);



    layout->addStretch();

    // 3. Center mode switch
    auto* modeButton = new HeaderModeButton(m_row1Widget);
    m_modePillBtn = modeButton;
    m_modePillBtn->setFixedHeight(40);
    m_modePillBtn->setCursor(Qt::PointingHandCursor);
    connect(m_modePillBtn, &QPushButton::clicked, this, &AppHeader::onModePillClicked);
    layout->addWidget(m_modePillBtn);

    layout->addStretch();

    // 4. Right Controls (Menu toggle, Status toggle, History, Queue, Theme, Bg, Cursor, Fullscreen, Reload,
    // Pin, Win Controls)
    m_notificationsBtn=new QPushButton(m_row1Widget);m_notificationsBtn->setObjectName("notificationsToggleButton");m_notificationsBtn->setFixedSize(40,40);m_notificationsBtn->setCheckable(true);
    m_notificationsBtn->setIcon(headerIcon(IconType::NotificationBell,24,"#94a3b8","#00d2ff","#ffffff"));
    connect(m_notificationsBtn,&QPushButton::clicked,this,[]{NotificationPreferences::set(NotificationPreferences::Mode((int(NotificationPreferences::mode())+1)%3),NotificationPreferences::seconds());});
    const auto refreshNotificationIcon=[this]{
        const QSignalBlocker blocker(m_notificationsBtn);const auto mode=NotificationPreferences::mode();
        m_notificationsBtn->setCheckable(false);
        m_notificationsBtn->setProperty("notificationMode",int(mode));
        const QStringList tips={"All notifications","No notifications","Important notifications only"};
        m_notificationsBtn->setToolTip(tips[int(mode)]);m_notificationsBtn->setAccessibleName(tips[int(mode)]);
        const auto icon=mode==NotificationPreferences::Mode::Important?IconType::NotificationBellCheck:
            mode==NotificationPreferences::Mode::None?IconType::NotificationBellMinus:IconType::NotificationBell;
        // Muted stays red; the important state follows the theme accent.
        const QString color=mode==NotificationPreferences::Mode::None?"#ef4444":
            mode==NotificationPreferences::Mode::Important?Theme::primary().name():"#94a3b8";
        auto svg=VectorIcons::getSvgTemplate(icon);svg.replace("COLOR",color);
        QPixmap image(64,64);image.fill(Qt::transparent);
        QPainter painter(&image);QSvgRenderer renderer(svg.toUtf8());renderer.render(&painter);painter.end();
        QIcon stateIcon;
        for(auto state:{QIcon::Off,QIcon::On})
            for(auto appearance:{QIcon::Normal,QIcon::Active,QIcon::Selected})stateIcon.addPixmap(image,appearance,state);
        m_notificationsBtn->setIcon(stateIcon);
    };
    new NotificationPreferences::Observer(m_notificationsBtn,refreshNotificationIcon);
    new HeaderAppearance::Observer(m_notificationsBtn,refreshNotificationIcon);
    layout->addWidget(m_notificationsBtn);
    m_mainMenuToggleBtn = new QPushButton(m_row1Widget);
    m_mainMenuToggleBtn->setFixedSize(40, 40);
    m_mainMenuToggleBtn->setIcon(headerIcon(IconType::MenuBurger, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_mainMenuToggleBtn->setToolTip("Toggle Main Menu Bar");
    m_mainMenuToggleBtn->setCheckable(true);
    m_mainMenuToggleBtn->setChecked(false);
    connect(m_mainMenuToggleBtn, &QPushButton::clicked, this, &AppHeader::onMainMenuToggleClicked);
    layout->addWidget(m_mainMenuToggleBtn);

    m_statusLineToggleBtn = new QPushButton(m_row1Widget);
    m_statusLineToggleBtn->setFixedSize(40, 40);
    m_statusLineToggleBtn->setIcon(
        headerIcon(IconType::StatusToggleBars, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_statusLineToggleBtn->setToolTip("Toggle Queue & Batch Status Line");
    m_statusLineToggleBtn->setCheckable(true);
    m_statusLineToggleBtn->setChecked(true);
    connect(m_statusLineToggleBtn, &QPushButton::clicked, this, &AppHeader::onStatusLineToggleClicked);
    layout->addWidget(m_statusLineToggleBtn);


    m_historyBtn = new QPushButton(m_row1Widget);
    m_historyBtn->setFixedSize(40, 40);
    m_historyBtn->setIcon(headerIcon(IconType::HistoryClock, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_historyBtn->setToolTip("Generation History & Statistics (Ctrl+H)");
    connect(m_historyBtn, &QPushButton::clicked, this, &AppHeader::historyRequested);
    ShortcutRegistry::instance().bindWidget(m_historyBtn,"app.history_panel");


    m_queueDrawerBtn = new QPushButton(m_row1Widget);
    m_queueDrawerBtn->setFixedSize(40, 40);
    m_queueDrawerBtn->setIcon(
        headerIcon(IconType::QueueDrawerDoc, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_queueDrawerBtn->setToolTip("Task Queue Drawer (Ctrl + T)");
    connect(m_queueDrawerBtn, &QPushButton::clicked, this, &AppHeader::taskQueueRequested);
    ShortcutRegistry::instance().bindWidget(m_queueDrawerBtn,"app.task_panel");


    auto* downloadsBtn=new QPushButton(m_row1Widget);
    downloadsBtn->setObjectName("openDownloadsButton");downloadsBtn->setFixedSize(40,40);
    downloadsBtn->setIcon(headerIcon(IconType::Folder,24,"#94a3b8","#ffffff","#ffffff"));
    downloadsBtn->setToolTip("Open downloads folder\nShows the last saved file, or the default storage folder");
    connect(downloadsBtn,&QPushButton::clicked,this,[]{
        const QString last=Services::Notifications::lastSavedPath();
        const QFileInfo info(last);
        if(!last.isEmpty()&&info.exists()){
            if(info.isDir())QDesktopServices::openUrl(QUrl::fromLocalFile(info.absoluteFilePath()));
            else QProcess::startDetached("explorer.exe",{"/select,"+QDir::toNativeSeparators(info.absoluteFilePath())});
            return;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(Services::StoragePaths::directory(Services::StoragePaths::Category::Images)));
    });
    layout->addWidget(downloadsBtn);
    layout->addWidget(m_queueDrawerBtn);
    layout->addWidget(m_historyBtn);

    m_themeBtn = new QPushButton(m_row1Widget);
    m_themeBtn->setFixedSize(40, 40);
    m_themeBtn->setIcon(headerIcon(IconType::PalettePicker, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_themeBtn->setToolTip("Theme Palette");
    auto *themeMenu = new QMenu(this);
    themeMenu->setStyleSheet(Design::content());
    for(const auto& palette:Theme::palettes())themeMenu->addAction(palette.name,[this,id=palette.id]{emit themeChanged(id);});
    m_themeBtn->setMenu(themeMenu);


    m_panelBgBtn = new QPushButton(m_row1Widget);
    m_panelBgBtn->setFixedSize(40, 40);
    m_panelBgBtn->setIcon(headerIcon(IconType::PanelAnimationBg, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_panelBgBtn->setToolTip("Panel Animation Background");
    auto *bgMenu = new QMenu(this);
    bgMenu->setStyleSheet(Design::content());
    bgMenu->addAction("Cyber Grid", [this]() { emit panelBgChanged("cyber-grid"); });
    bgMenu->addAction("Procedural Bubbles", [this]() { emit panelBgChanged("bubbles"); });
    bgMenu->addAction("Gradient Pulse", [this]() { emit panelBgChanged("pulse"); });
    bgMenu->addAction("Static Glass", [this]() { emit panelBgChanged("static"); });
    m_panelBgBtn->setMenu(bgMenu);


    m_cursorSkinBtn = new QPushButton(m_row1Widget);
    m_cursorSkinBtn->setFixedSize(40, 40);
    m_cursorSkinBtn->setIcon(
        headerIcon(IconType::CursorSkinArrow, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_cursorSkinBtn->setToolTip("Cursor Skin");
    auto *cursorMenu = new QMenu(this);
    cursorMenu->setStyleSheet(Design::content());
    cursorMenu->addAction("System", [] { CursorStyle::instance().setRounded(false); });
    cursorMenu->addAction("Rounded Gradient", [] { CursorStyle::instance().setRounded(true); });
    m_cursorSkinBtn->setMenu(cursorMenu);


    m_fullscreenBtn = new QPushButton(m_row1Widget);
    m_fullscreenBtn->setFixedSize(40, 40);
    m_fullscreenBtn->setIcon(headerIcon(IconType::FullscreenBox, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_fullscreenBtn->setToolTip("Fullscreen (F11)");
    connect(m_fullscreenBtn, &QPushButton::clicked, this, &AppHeader::fullscreenToggled);




    for (auto *tool : {mediaBtn, m_themeBtn, m_panelBgBtn, m_cursorSkinBtn})
        layout->addWidget(tool);
    auto* hideToolsBtn=new QPushButton(m_row1Widget);
    hideToolsBtn->setObjectName("hideToolsButton");hideToolsBtn->setFixedSize(40,40);
    hideToolsBtn->setIcon(headerIcon(IconType::HideTools,24,"#94a3b8","#ffffff","#ffffff"));
    hideToolsBtn->setToolTip("Hide tools\nKeep only the folder and More tools buttons");
    layout->addWidget(hideToolsBtn);

    auto *sep2 = new QFrame(m_row1Widget);
    sep2->setFixedSize(1,28);
    sep2->setStyleSheet("background:#304962;border:0;");
    layout->addWidget(sep2);

    auto* windowControls=new QWidget(m_row1Widget);
    windowControls->setObjectName("windowControlsGroup");
    auto* controlsLayout=new QHBoxLayout(windowControls);
    controlsLayout->setContentsMargins(0,0,0,0);controlsLayout->setSpacing(2);
    controlsLayout->setSizeConstraint(QLayout::SetFixedSize);
    // PIN (Always on Top)
    m_pinBtn = new QPushButton(m_row1Widget);
    m_pinBtn->setObjectName("mainWindowPinButton");
    m_pinBtn->setFixedSize(40, 40);
    m_pinBtn->setCheckable(true);
    m_pinBtn->setIcon(headerIcon(IconType::PushPin, 24, "#94a3b8", "#00d2ff", "#00d2ff"));
    m_pinBtn->setToolTip("PIN — Always on Top");
    connect(m_pinBtn, &QPushButton::clicked, this, &AppHeader::onPinClicked);

    // Window controls
    auto* sizeCycle=new QPushButton(m_row1Widget);
    sizeCycle->setObjectName("windowSizeCycleButton");sizeCycle->setFixedSize(40,40);
    sizeCycle->setIcon(headerIcon(IconType::WinSizeCycle,24,"#94a3b8","#ffffff","#ffffff"));
    sizeCycle->setToolTip("Window size: 1024 x 768 / 1920 x 1080 / 960 x 1080");
    ShortcutRegistry::instance().bindWidget(sizeCycle,"app.window_size"); // the tooltip shows its key
    connect(sizeCycle,&QPushButton::clicked,this,&AppHeader::windowSizeCycleRequested);
    for(int direction:{-1,1}) {
        auto* position=new QPushButton(m_row1Widget);position->setFixedSize(40,40);
        position->setObjectName(direction<0?"windowSnapLeftButton":"windowSnapRightButton");
        position->setIcon(headerIcon(direction<0?IconType::ChevronLeft:IconType::ChevronRight,24,"#94a3b8","#ffffff","#ffffff"));
        position->setToolTip(direction<0?"Previous screen half":"Next screen half");
        connect(position,&QPushButton::clicked,this,[this,direction]{emit windowPlacementRequested(direction);});
        controlsLayout->addWidget(position);
        if(direction<0){controlsLayout->addWidget(sizeCycle);controlsLayout->addWidget(m_fullscreenBtn);}
    }
    auto* cleanViewBtn=new QPushButton(m_row1Widget);
    cleanViewBtn->setObjectName("cleanViewButton");cleanViewBtn->setFixedSize(40,40);
    cleanViewBtn->setIcon(headerIcon(IconType::EyeOff,24,"#94a3b8","#ffffff","#ffffff"));
    cleanViewBtn->setToolTip("Hide panels — canvas only");
    connect(cleanViewBtn,&QPushButton::clicked,this,&AppHeader::cleanViewRequested);
    controlsLayout->addWidget(cleanViewBtn);
    controlsLayout->addWidget(m_pinBtn);
    m_minBtn = new QPushButton(m_row1Widget);
    m_minBtn->setFixedSize(40, 40);
    m_minBtn->setToolTip("Minimize Window");
    m_minBtn->setIcon(headerIcon(IconType::WinMinimize, 24, "#94a3b8", "#ffffff", "#ffffff"));
    connect(m_minBtn, &QPushButton::clicked, this, &AppHeader::minimizeRequested);
    controlsLayout->addWidget(m_minBtn);

    m_maxBtn = new QPushButton(m_row1Widget);
    m_maxBtn->setFixedSize(40, 40);
    m_maxBtn->setToolTip("Maximize / Restore Window");
    m_maxBtn->setIcon(headerIcon(IconType::WinMaximize, 24, "#94a3b8", "#ffffff", "#ffffff"));
    connect(m_maxBtn, &QPushButton::clicked, this, &AppHeader::maximizeRequested);
    controlsLayout->addWidget(m_maxBtn);

    m_closeBtn = new QPushButton(m_row1Widget);
    m_closeBtn->setFixedSize(40, 40);
    m_closeBtn->setToolTip("Close Application");
    m_closeBtn->setIcon(headerIcon(IconType::WinClose, 24, "#94a3b8", "#ffffff", "#ffffff"));
    connect(m_closeBtn, &QPushButton::clicked, this, &AppHeader::closeRequested);
    controlsLayout->addWidget(m_closeBtn);
    layout->addWidget(windowControls);

    // Hints with a short description; minimize / maximize also show their hotkeys.
    m_pinBtn->setToolTip("Pin Window (Always on Top)\nKeep the application above other windows");
    sizeCycle->setToolTip("Window size\nCycle 1024 x 768 / 1920 x 1080 / 960 x 1080");
    if(auto* left=windowControls->findChild<QPushButton*>("windowSnapLeftButton"))left->setToolTip("Previous screen half\nSnap the window to the previous half of the screen");
    if(auto* right=windowControls->findChild<QPushButton*>("windowSnapRightButton"))right->setToolTip("Next screen half\nSnap the window to the next half of the screen");
    cleanViewBtn->setToolTip("Hide panels\nShow the canvas only");
    m_minBtn->setToolTip("Minimize Window\nCollapse the application to the taskbar");
    m_maxBtn->setToolTip("Maximize / Restore Window\nExpand to the full screen or return to the previous size");
    m_closeBtn->setToolTip("Close Application\nQuit Prompt Modifier 2");
    {
        // Keys are dispatched by MainWindow::eventFilter (it skips text editing); here they are only listed and badged.
        auto& registry=ShortcutRegistry::instance();
        const auto hotkey=[&](const QString& id,const QString& title,const char* keys,QPushButton* button){
            registry.add(id,"Общие",title,{QKeySequence(QString::fromLatin1(keys))});registry.bindWidget(button,id);
        };
        hotkey("app.window.minimize","Minimize Window","Shift+Down",m_minBtn);
        hotkey("app.window.maximize","Maximize Window","Shift+Up",m_maxBtn);
        hotkey("app.window.snapLeft","Previous screen half","Shift+Left",windowControls->findChild<QPushButton*>("windowSnapLeftButton"));
        hotkey("app.window.snapRight","Next screen half","Shift+Right",windowControls->findChild<QPushButton*>("windowSnapRightButton"));
    }

    for(auto* button:m_row1Widget->findChildren<QPushButton*>()) {
        button->setStyleSheet(Design::buttons()+(button->text().isEmpty()?"QPushButton {padding:0;}":"QPushButton {padding:0 10px;}"));
        button->setIconSize(QSize(24,24));button->setCursor(Qt::PointingHandCursor);
        button->setAutoDefault(false);
    }
    for(auto* button:{m_mainMenuToggleBtn,m_statusLineToggleBtn,m_queueDrawerBtn,m_historyBtn,m_pinBtn})button->setProperty("iconToggle",true);
    m_mainMenuToggleBtn->setIcon(headerIcon(IconType::MenuBurger,24,"#94a3b8","#00d2ff","#ffffff"));
    m_statusLineToggleBtn->setIcon(headerIcon(IconType::StatusToggleBars,24,"#94a3b8","#00d2ff","#ffffff"));
    m_queueDrawerBtn->setIcon(headerIcon(IconType::QueueDrawerDoc,24,"#94a3b8","#00d2ff","#ffffff"));
    m_historyBtn->setIcon(headerIcon(IconType::HistoryClock,24,"#94a3b8","#00d2ff","#ffffff"));
    for(auto* button:{m_themeBtn,m_panelBgBtn,m_cursorSkinBtn})button->setProperty("hideMenuIndicator",true);
    Design::role(m_closeBtn,"danger");Design::whiteIconOnHover(m_closeBtn,IconType::WinClose);
    m_isBatchMode = Services::BatchMode::instance().enabled();
    modeButton->setBatch(m_isBatchMode, false);
    connect(&Services::BatchMode::instance(), &Services::BatchMode::changed, this, [this, modeButton](bool on) {
        m_isBatchMode = on;
        modeButton->setBatch(on, true);
        emit batchModeToggled(on);
    });
    static_cast<HeaderActionRow*>(m_row1Widget)->enableOverflow({m_themeBtn,m_panelBgBtn,m_cursorSkinBtn,m_queueDrawerBtn,m_historyBtn,editorBtn,captureBtn,clipboardBtn,m_statusLineToggleBtn,m_helpBtn,m_langBtn,m_notificationsBtn,m_settingsBtn,m_mainMenuToggleBtn,m_modePillBtn},downloadsBtn,logoBox,mediaBtn,
        {m_notificationsBtn,m_mainMenuToggleBtn,m_statusLineToggleBtn,m_queueDrawerBtn,m_historyBtn,m_themeBtn,m_panelBgBtn,m_cursorSkinBtn,hideToolsBtn},hideToolsBtn,modeButton);
    m_mainLayout->addWidget(m_row1Widget);
}

void AppHeader::createRow2StatusLine() {
    m_row2Widget = new HeaderActionRow(this);
    m_row2Widget->setFixedHeight(44);
    m_row2Widget->installEventFilter(this);
    auto *layout = new QHBoxLayout(m_row2Widget);
    layout->setContentsMargins(2, 0, 2, 0);
    layout->setSpacing(8);

    // Realtime Section
    auto* generationModule=new HeaderModuleButton(m_row2Widget);generationModule->setCursor(Qt::PointingHandCursor);
    generationModule->setFixedHeight(40);
    generationModule->setToolTip("Open generation queue");generationModule->setAutoDefault(false);
    connect(generationModule,&QPushButton::clicked,this,&AppHeader::taskQueueRequested);
    m_realtimeStatusBox = generationModule;
    auto *rtLayout = new QHBoxLayout(m_realtimeStatusBox);
    rtLayout->setContentsMargins(10, 4, 10, 4);
    rtLayout->setSpacing(6);
    m_realtimeStatusBox->setStyleSheet("background: #141d2b; border: 1px solid #28374d; border-radius: 8px;");

    m_realtimePulseDot = new QLabel(m_realtimeStatusBox);
    m_realtimePulseDot->setStyleSheet(
        "color: #00d2ff; font-weight: bold; font-size: 12px; background: transparent; border: none;");
    m_realtimePulseDot->setPixmap(VectorIcons::getPixmap(IconType::GenerationBolt,26,"#ffce6f"));
    rtLayout->addWidget(m_realtimePulseDot);

    auto *rtTitle =
        new QLabel("<b style='color:#e2e8f0; font-size:12px;'>Generation (Queue)</b>", m_realtimeStatusBox);
    rtTitle->setTextFormat(Qt::RichText);
    rtTitle->setStyleSheet("background: transparent; border: none;");
    rtLayout->addWidget(rtTitle);

    m_realtimeCountsLabel = new QLabel("Queue idle", m_realtimeStatusBox);
    m_realtimeCountsLabel->setStyleSheet(
        "color: #94a3b8; font-size: 11px; background: transparent; border: none;");
    rtLayout->addWidget(m_realtimeCountsLabel);

    m_activeSnippetLabel = new QLabel("", m_realtimeStatusBox);
    m_activeSnippetLabel->setStyleSheet("color: #38bdf8; font-size: 11px; font-family: 'Consolas', "
                                        "monospace; background: transparent; border: none;");
    rtLayout->addWidget(m_activeSnippetLabel);

    layout->addWidget(m_realtimeStatusBox);

    // Batch API Section
    auto* batchModule=new HeaderModuleButton(m_row2Widget);batchModule->setCursor(Qt::PointingHandCursor);
    batchModule->setFixedHeight(40);
    batchModule->setToolTip("Open task queue and Batch jobs");batchModule->setAutoDefault(false);
    connect(batchModule,&QPushButton::clicked,this,&AppHeader::batchJobsRequested);
    m_batchStatusBox = batchModule;
    auto *batchLayout = new QHBoxLayout(m_batchStatusBox);
    batchLayout->setContentsMargins(10, 4, 10, 4);
    batchLayout->setSpacing(6);
    m_batchStatusBox->setStyleSheet("background: #141d2b; border: 1px solid #28374d; border-radius: 8px;");

    m_batchPulseDot = new QLabel(m_batchStatusBox);
    m_batchPulseDot->setStyleSheet("background: transparent; border: none;");
    m_batchPulseDot->setPixmap(VectorIcons::getPixmap(IconType::Cube3D,26,"#ffce6f"));
    batchLayout->addWidget(m_batchPulseDot);

    auto *batchTitle =
        new QLabel("<b style='color:#e2e8f0; font-size:12px;'>Deferred Batch API</b>", m_batchStatusBox);
    batchTitle->setTextFormat(Qt::RichText);
    batchTitle->setStyleSheet("background: transparent; border: none;");
    batchLayout->addWidget(batchTitle);

    m_batchCountsLabel = new QLabel("No active batches", m_batchStatusBox);
    m_batchCountsLabel->setStyleSheet(
        "color: #94a3b8; font-size: 11px; background: transparent; border: none;");
    batchLayout->addWidget(m_batchCountsLabel);

    m_pollBatchBtn = new QPushButton(m_batchStatusBox);
    m_pollBatchBtn->setFixedSize(26, 26); // Inset inside the 40 px module, not flush with its border.
    m_pollBatchBtn->setIcon(headerIcon(IconType::ReloadArrow, 24, "#818cf8", "#ffffff", "#ffffff"));
    m_pollBatchBtn->setToolTip("Poll Batch Status on Server");
    connect(m_pollBatchBtn, &QPushButton::clicked, this, &AppHeader::pollBatchRequested);
    batchLayout->addWidget(m_pollBatchBtn);

    layout->addWidget(m_batchStatusBox);

    layout->addStretch();

    // Toast Notification Label (in row 2)
    m_toastNotificationLabel = new QLabel("", m_row2Widget);
    m_toastNotificationLabel->setVisible(false);
    m_toastNotificationLabel->setStyleSheet(
        "background: #0c4a6e; color: #7dd3fc; border: 1px solid #0284c7; border-radius: 6px; padding: 4px "
        "12px; font-size: 11px; font-weight: 600;");
    layout->addWidget(m_toastNotificationLabel);

    // Entities and zoom, then the save indicator.
    m_canvasInfoLabel = new QLabel(m_row2Widget);
    m_canvasInfoLabel->setProperty("i18nKeepText", true);  // already localized; the translation pass would flicker it
    m_canvasInfoLabel->setStyleSheet(Design::badge());
    m_canvasInfoLabel->setFixedHeight(40);
    layout->addWidget(m_canvasInfoLabel);

    // Auto-Save Indicator: "Saved: N min ago" (see AppHeader::markSaved)
    m_autoSaveLabel = new QLabel(I18n::text("Not saved yet"), m_row2Widget);
    m_autoSaveLabel->setProperty("i18nKeepText", true);
    layout->addWidget(m_autoSaveLabel);

    m_autoSaveLabel->setStyleSheet(Design::badge("#00dbc4"));
    m_autoSaveLabel->setFixedHeight(40);

    m_realtimeStatusBox->setObjectName("generationModule");
    m_realtimeStatusBox->setAttribute(Qt::WA_StyledBackground);
    m_realtimeStatusBox->setStyleSheet("#generationModule {background:#102034;border:1px solid transparent;border-radius:8px;padding:0;} #generationModule:hover {background:#17304d;} QLabel {background:transparent;border:0;}");
    m_batchStatusBox->setObjectName("batchModule");m_batchStatusBox->setAttribute(Qt::WA_StyledBackground);
    m_batchStatusBox->setStyleSheet("#batchModule {background:#102034;border:1px solid transparent;border-radius:8px;padding:0;} #batchModule:hover {background:#17304d;} QLabel {background:transparent;border:0;}");
    m_realtimeCountsLabel->setMaximumWidth(240);m_activeSnippetLabel->setMaximumWidth(140);
    m_batchCountsLabel->setMaximumWidth(220);
    for(auto* module:{m_realtimeStatusBox,m_batchStatusBox}) {
        for(auto* label:module->findChildren<QLabel*>())label->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    m_mainLayout->addWidget(m_row2Widget);
}

void AppHeader::setGenerationPanelState(bool history,bool tasks) {
    m_historyBtn->setCheckable(true);m_historyBtn->setChecked(history);
    m_queueDrawerBtn->setCheckable(true);m_queueDrawerBtn->setChecked(tasks);
}

void AppHeader::setHistoryAvailability(bool canUndo, bool canRedo) {
    m_undoBtn->setEnabled(canUndo);
    m_redoBtn->setEnabled(canRedo);
}

void AppHeader::createRow3Toolbar() {
    m_row3Widget = new QWidget(this);
    m_row3Widget->setFixedHeight(44);
    m_row3Widget->installEventFilter(this);
    auto *layout = new QHBoxLayout(m_row3Widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    m_collapseToolbarBtn = new QPushButton(m_row3Widget);
    m_collapseToolbarBtn->setFixedSize(40, 40);
    m_collapseToolbarBtn->setIcon(
        headerIcon(IconType::ChevronLeft, 24, "#94a3b8", "#ffffff", "#ffffff"));
    m_collapseToolbarBtn->setToolTip("Expand / Collapse Toolbar");
    connect(m_collapseToolbarBtn, &QPushButton::clicked, this, [this]() {
        m_isToolbarCollapsed = !m_isToolbarCollapsed;
        m_collapseToolbarBtn->setIcon(
            headerIcon(m_isToolbarCollapsed ? IconType::ChevronRight : IconType::ChevronLeft, 24,
                             "#94a3b8", "#ffffff", "#ffffff"));
        m_homeBtn->setVisible(!m_isToolbarCollapsed);
        if (m_saveBtn)
            m_saveBtn->setVisible(!m_isToolbarCollapsed);
        m_resetCanvasBtn->setVisible(!m_isToolbarCollapsed);
        m_clearCanvasBtn->setVisible(!m_isToolbarCollapsed);
        m_undoBtn->setVisible(!m_isToolbarCollapsed);
        m_redoBtn->setVisible(!m_isToolbarCollapsed);
    });
    auto *mainMenuBtn = new QPushButton(m_row3Widget);
    mainMenuBtn->setObjectName("mainMenuBtn");
    mainMenuBtn->setFixedSize(40, 40);
    mainMenuBtn->setIcon(headerIcon(IconType::MenuBurger, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    mainMenuBtn->setToolTip("Main Menu");
    layout->addWidget(mainMenuBtn);
    layout->addWidget(m_collapseToolbarBtn);

    m_homeBtn = new QPushButton(m_row3Widget);
    m_homeBtn->setFixedSize(40, 40);
    m_homeBtn->setIcon(headerIcon(IconType::HomeHouse, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_homeBtn->setToolTip("Home / Welcome Screen");
    connect(m_homeBtn, &QPushButton::clicked, this, &AppHeader::homeRequested);
    layout->addWidget(m_homeBtn);

    m_saveBtn = new QPushButton(m_row3Widget);
    m_saveBtn->setObjectName("saveProjectBtn");
    m_saveBtn->setFixedSize(40, 40);
    m_saveBtn->setIcon(headerIcon(IconType::Save, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_saveBtn->setToolTip("Save Project (Ctrl+S)");
    connect(m_saveBtn, &QPushButton::clicked, this, &AppHeader::saveRequested);
    layout->addWidget(m_saveBtn);

    m_resetCanvasBtn = new QPushButton(m_row3Widget);
    m_resetCanvasBtn->setFixedSize(40, 40);
    m_resetCanvasBtn->setIcon(
        headerIcon(IconType::ResetCanvasLoop, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_resetCanvasBtn->setToolTip("Reset Canvas View");
    connect(m_resetCanvasBtn, &QPushButton::clicked, this, &AppHeader::resetCanvasRequested);
    layout->addWidget(m_resetCanvasBtn);

    m_clearCanvasBtn = new QPushButton(m_row3Widget);
    m_clearCanvasBtn->setFixedSize(40, 40);
    m_clearCanvasBtn->setIcon(headerIcon(IconType::TrashCan, 24, "#94a3b8", "#ffffff", "#ef4444"));
    m_clearCanvasBtn->setToolTip("Clear Canvas Content");
    connect(m_clearCanvasBtn, &QPushButton::clicked, this, &AppHeader::clearCanvasRequested);
    layout->addWidget(m_clearCanvasBtn);

    m_undoBtn = new QPushButton(m_row3Widget);
    m_redoBtn = new QPushButton(m_row3Widget);
    for (auto* button : {m_undoBtn, m_redoBtn}) {
        button->setFixedSize(40, 40);
        button->setCursor(Qt::PointingHandCursor);
        button->setEnabled(false);

    }
    m_undoBtn->setObjectName("canvasUndoButton");
    m_redoBtn->setObjectName("canvasRedoButton");
    m_undoBtn->setIcon(headerIcon(IconType::Undo, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_redoBtn->setIcon(headerIcon(IconType::Redo, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_undoBtn->setToolTip("Undo / Отменить (Ctrl+Z)");
    m_redoBtn->setToolTip("Redo / Повторить (Ctrl+Y / Ctrl+Shift+Z)");
    connect(m_undoBtn, &QPushButton::clicked, this, &AppHeader::undoRequested);
    connect(m_redoBtn, &QPushButton::clicked, this, &AppHeader::redoRequested);
    layout->addWidget(m_undoBtn);
    layout->addWidget(m_redoBtn);

    layout->addSpacing(10);
    // Multi-project TabsBar
    m_tabsBar = new TabsBar(m_row3Widget);
    layout->addWidget(m_tabsBar,1);

    layout->addStretch();

    // Canvas status (moved here from the canvas corner): message, then entities and zoom.
    m_canvasMessageLabel = new QLabel(I18n::text("Ready"), m_row3Widget);
    m_canvasMessageLabel->setProperty("i18nKeepText", true);  // text is already localized; the translation pass would flicker it
    m_canvasMessageLabel->setFixedWidth(190);
    layout->addWidget(m_canvasMessageLabel);

    // Telemetry: System Status
    m_systemStatusLabel = new QLabel("System: Ready", m_row3Widget);
    layout->addWidget(m_systemStatusLabel);

    // Telemetry: Execution Time
    m_timerDisplayLabel = new QLabel("0.00s", m_row3Widget);
    layout->addWidget(m_timerDisplayLabel);

    // Telemetry: Live FPS
    m_fpsDisplayLabel = new QLabel("— FPS", m_row3Widget);
    m_fpsDisplayLabel->setObjectName("canvasFpsDisplay");
    layout->addWidget(m_fpsDisplayLabel);

    // Eye: hides the status pills next to it (remembered between runs).
    m_statusToggleBtn = new QPushButton(m_row3Widget);
    m_statusToggleBtn->setObjectName("statusToggleButton");
    m_statusToggleBtn->setFixedSize(40, 40);
    m_statusToggleBtn->setIconSize(QSize(18, 18));
    m_statusToggleBtn->setCursor(Qt::PointingHandCursor);
    m_statusHidden = QSettings("PromptModifier2", "PromptModifierApp").value("header/status_hidden", false).toBool();
    connect(m_statusToggleBtn, &QPushButton::clicked, this, [this] {
        m_statusHidden = !m_statusHidden;
        QSettings("PromptModifier2", "PromptModifierApp").setValue("header/status_hidden", m_statusHidden);
        applyStatusToggle();
    });
    m_statusToggleBtn->setStyleSheet("QPushButton {background:transparent;border:0;padding:0;border-radius:6px;}"
                                     "QPushButton:hover {background:#17253a;} QPushButton:pressed {background:#1c2c44;}");
    layout->addWidget(m_statusToggleBtn);

    // Debug Console Button
    m_debugConsoleBtn = new QPushButton(m_row3Widget);
    m_debugConsoleBtn->setFixedSize(40, 40);
    m_debugConsoleBtn->setIcon(
        headerIcon(IconType::TerminalConsole, 24, "#94a3b8", "#ffffff", "#00d2ff"));
    m_debugConsoleBtn->setToolTip("Open Debug Console Log");
    connect(m_debugConsoleBtn, &QPushButton::clicked, this, &AppHeader::debugConsoleRequested);
    layout->addWidget(m_debugConsoleBtn);

    for(auto* button:{m_collapseToolbarBtn,m_homeBtn,m_saveBtn,mainMenuBtn,m_resetCanvasBtn,m_clearCanvasBtn,m_undoBtn,m_redoBtn,m_debugConsoleBtn}) {
        button->setStyleSheet(Design::buttons()+"QPushButton {padding:0;}");
        button->setIconSize(QSize(24,24));button->setCursor(Qt::PointingHandCursor);
    }
    Design::role(m_clearCanvasBtn,"danger");Design::whiteIconOnHover(m_clearCanvasBtn,IconType::TrashCan);
    m_canvasMessageLabel->setStyleSheet(Design::badge("#38bdf8"));
    m_canvasMessageLabel->setFixedHeight(40);
    m_systemStatusLabel->setStyleSheet(Design::badge("#00dbc4"));
    m_timerDisplayLabel->setStyleSheet(Design::badge());
    m_fpsDisplayLabel->setStyleSheet(Design::badge("#00d2ff"));
    for(auto* label:{m_systemStatusLabel,m_timerDisplayLabel,m_fpsDisplayLabel})label->setFixedHeight(40);
    // Fixed widths: changing FPS / timer values never move the neighbouring pills.
    for(auto* label:{m_timerDisplayLabel,m_fpsDisplayLabel})label->setAlignment(Qt::AlignCenter);
    m_fpsDisplayLabel->setFixedWidth(m_fpsDisplayLabel->fontMetrics().horizontalAdvance("999 FPS")+36);
    m_timerDisplayLabel->setFixedWidth(m_timerDisplayLabel->fontMetrics().horizontalAdvance("999.99s")+36);
    applyStatusToggle();
    m_mainLayout->addWidget(m_row3Widget);
}

} // namespace UI
