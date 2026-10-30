#include "ViewerTitleBar.h"
#include "ViewerText.h"
#include "app/HeaderAppearance.h"
#include "app/VectorIcons.h"
#include <QAbstractButton>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>

namespace ImageViewerApp {
namespace {
using UI::IconType;
QIcon headerIcon(IconType type,const QString& checked="#94a3b8") {
    return UI::VectorIcons::get(type,24,"#94a3b8",checked,"#94a3b8");
}
QFrame* separator(QWidget* parent) {
    auto* line=new QFrame(parent);line->setObjectName("titleSeparator");
    line->setFixedSize(1,28);line->setStyleSheet("background:#304962;border:0;");
    return line;
}
}

ViewerTitleBar::ViewerTitleBar(QWidget* parent):QWidget(parent) {
    setObjectName("viewerTitleBar");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(std::max(44,UI::HeaderAppearance::size()+12));
    auto* layout=new QHBoxLayout(this);
    layout->setContentsMargins(10,0,6,0);layout->setSpacing(6);

    const auto button=[this,layout](IconType icon,const QString& tip,const char* name,QBoxLayout* target=nullptr) {
        auto* pushButton=new QPushButton(this);
        pushButton->setObjectName(name);pushButton->setIcon(headerIcon(icon));
        pushButton->setToolTip(tip);pushButton->setAccessibleName(tip);
        pushButton->setFocusPolicy(Qt::NoFocus);pushButton->setCursor(Qt::PointingHandCursor);pushButton->setAutoDefault(false);
        (target?target:layout)->addWidget(pushButton);
        return pushButton;
    };

    auto* logo=new QLabel(this);
    logo->setPixmap(QIcon(":/icons/ImageViewer.ico").pixmap(30,30));
    if(logo->pixmap().isNull())logo->setPixmap(QPixmap(":/icons/icon.png").scaled(30,30,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    if(logo->pixmap().isNull())logo->setPixmap(UI::VectorIcons::getPixmap(IconType::SparkleLogo,24,"#00d2ff"));
    layout->addWidget(logo);
    auto* title=new QLabel(this);title->setObjectName("viewerTitle");
    title->setTextFormat(Qt::RichText);
    // Rich text labels accept presses for link handling; let them reach the caption drag instead.
    title->setTextInteractionFlags(Qt::NoTextInteraction);
    title->setText("<span style=\"color:#ffffff;\">Prompt</span><span style=\"color:#00d2ff;\">Modifier</span>"
                   " <span style=\"color:#38bdf8;\">Image Viewer</span>");
    layout->addWidget(title);
    layout->addWidget(separator(this));

    auto* screenshot=button(IconType::Camera,L("Region screenshot in PromptModifier → Image Viewer + clipboard",
                                                "Скриншот области в PromptModifier → Image Viewer + буфер обмена"),"viewerScreenshotButton");
    connect(screenshot,&QPushButton::clicked,this,&ViewerTitleBar::screenshotRequested);
    auto* clipboard=button(IconType::Copy,L("Clipboard HUB","Центр буфера обмена (Clipboard HUB)"),"viewerClipboardHubButton");
    connect(clipboard,&QPushButton::clicked,this,&ViewerTitleBar::clipboardHubRequested);

    m_fileName=new QLabel(this);m_fileName->setObjectName("viewerFileName");
    m_fileName->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    m_fileName->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_fileName,1);
    layout->addWidget(separator(this));

    auto* controls=new QWidget(this);controls->setObjectName("windowControlsGroup");
    auto* row=new QHBoxLayout(controls);row->setContentsMargins(0,0,0,0);row->setSpacing(2);
    m_pin=button(IconType::PushPin,L("PIN — Always on Top","PIN — поверх всех окон"),"viewerPinButton",row);
    m_pin->setCheckable(true);m_pin->setIcon(headerIcon(IconType::PushPin,"#00d2ff"));
    connect(m_pin,&QPushButton::toggled,this,&ViewerTitleBar::pinToggled);
    connect(button(IconType::WinSizeCycle,L("Window size: 1024 x 768 / 1920 x 1080 / 960 x 1080","Размер окна: 1024 x 768 / 1920 x 1080 / 960 x 1080"),"viewerSizeCycleButton",row),
            &QPushButton::clicked,this,&ViewerTitleBar::sizeCycleRequested);
    connect(button(IconType::ChevronLeft,L("Previous screen half","Предыдущая половина экрана"),"viewerSnapLeftButton",row),
            &QPushButton::clicked,this,[this]{emit placementRequested(-1);});
    connect(button(IconType::ChevronRight,L("Next screen half","Следующая половина экрана"),"viewerSnapRightButton",row),
            &QPushButton::clicked,this,[this]{emit placementRequested(1);});
    connect(button(IconType::FullscreenBox,L("Full screen (F11)","Полный экран (F11)"),"viewerFullscreenButton",row),
            &QPushButton::clicked,this,&ViewerTitleBar::fullScreenRequested);
    m_cleanView=button(IconType::EyeOff,L("Hide panels — image only (Tab)","Скрыть панели — только изображение (Tab)"),"viewerCleanViewButton",row);
    m_cleanView->setCheckable(true);m_cleanView->setIcon(headerIcon(IconType::EyeOff,"#00d2ff"));
    connect(m_cleanView,&QPushButton::toggled,this,&ViewerTitleBar::cleanViewToggled);
    connect(button(IconType::WinMinimize,L("Minimize","Свернуть"),"viewerMinimizeButton",row),
            &QPushButton::clicked,this,&ViewerTitleBar::minimizeRequested);
    m_maximize=button(IconType::WinMaximize,L("Maximize / Restore","Развернуть / восстановить"),"viewerMaximizeButton",row);
    connect(m_maximize,&QPushButton::clicked,this,&ViewerTitleBar::maximizeRequested);
    auto* close=button(IconType::WinClose,L("Close","Закрыть"),"viewerCloseButton",row);
    connect(close,&QPushButton::clicked,this,&ViewerTitleBar::closeRequested);
    layout->addWidget(controls);

    for(auto* pushButton:findChildren<QPushButton*>()) {
        // Pin and clean view keep the cyan glyph as their "on" state, like the canvas header.
        if(pushButton->isCheckable())pushButton->setProperty("iconToggle",true);
        UI::HeaderAppearance::button(pushButton);
    }
    UI::Design::role(close,"danger");UI::Design::whiteIconOnHover(close,IconType::WinClose);
}

void ViewerTitleBar::setFileName(const QString& name) {
    m_fileName->setText(name);m_fileName->setToolTip(name);
}

void ViewerTitleBar::setWindowStates(bool maximized,bool pinned,bool cleanView) {
    m_maximize->setIcon(headerIcon(maximized?IconType::WinRestore:IconType::WinMaximize));
    const QSignalBlocker pinBlock(m_pin),cleanBlock(m_cleanView);
    m_pin->setChecked(pinned);m_cleanView->setChecked(cleanView);
}

bool ViewerTitleBar::isCaption(QPoint local) const {
    if(!rect().contains(local))return false;
    const auto* child=childAt(local);
    return !child||!qobject_cast<const QAbstractButton*>(child);
}
}
