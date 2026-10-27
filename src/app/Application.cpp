#include "Application.h"
#include "Localization.h"
#include "BundledFontStyles.h"
#include "ThemeController.h"
#include "CursorStyle.h"
#include "debug/IdleCpuProfiler.h"
#include <QTimer>
#include <QThread>
#include <QFontDatabase>
#include <QFileInfo>
#include <QCoreApplication>
#include <QSettings>
#include <QSet>
#include <QDebug>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QScreen>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>
#include <QMouseEvent>
#include <algorithm>
#include <iostream>

#include "StyledTooltip.h"
#include "UnifiedMenuStyle.h"
#include "StartupWelcomeScreen.h"
#include <QPointer>

namespace App {

static QString s_mainFontFamily = "PT Root UI";
static float s_mainFontSize = 10.0f;
static QString s_titleFontFamily = "Outfit";
static QString s_mainFontStyle = "Regular";
static QStringList s_availableFontFamilies;

QString Application::getMainFontFamily() {
    return s_mainFontFamily;
}

float Application::getMainFontSize() {
    return s_mainFontSize;
}

void Application::setMainFontFamily(const QString& family, float pointSize) {
    if (!family.isEmpty()) {
        s_mainFontFamily = family;
    }
    if (pointSize > 0.0f) {
        s_mainFontSize = pointSize;
    }

    QSettings settings("PromptModifier2", "PromptModifierApp");
    settings.setValue("interface/ui_font_family", s_mainFontFamily);
    settings.setValue("interface/ui_font_size", s_mainFontSize);

    QFont font = getMainFont(s_mainFontSize, QFont::Normal);
    font.clearVariableAxes(); // Let widget styles override the inherited weight.
    setFont(font);
    UI::ThemeController::instance().refreshTypography();

    auto* appInstance = qobject_cast<Application*>(instance());
    if (appInstance) {
        emit appInstance->fontChanged(s_mainFontFamily, s_mainFontSize);
    }
}

QString Application::getMainFontStyle(){return s_mainFontStyle;}
void Application::setMainFontStyle(const QString& style) {
    s_mainFontStyle=style;QSettings("PromptModifier2","PromptModifierApp").setValue("interface/ui_font_style",style);
    auto font=getMainFont(s_mainFontSize);font.clearVariableAxes();setFont(font);
    if(auto* app=qobject_cast<Application*>(instance()))emit app->fontChanged(s_mainFontFamily,s_mainFontSize);
}

QString Application::getTitleFontFamily() {
    return s_titleFontFamily;
}

void Application::setTitleFontFamily(const QString&) { /* Logo typography is fixed. */ }

QStringList Application::getAvailableFontFamilies() {
    return s_availableFontFamilies;
}

QFont Application::getMainFont(float pointSize, QFont::Weight weight, bool italic) {
    float size = (pointSize > 0.0f) ? pointSize : s_mainFontSize;
    QFont font=QFontDatabase::font(s_mainFontFamily,s_mainFontStyle,qRound(size));
    if(BundledFonts::variable(s_mainFontFamily)) {
        font.setFamily(s_mainFontFamily);
        BundledFonts::weight(font,BundledFonts::styleWeight(s_mainFontStyle));
        font.setItalic(s_mainFontStyle.contains("Italic",Qt::CaseInsensitive));
    }
    font.setPointSizeF(size);
    if(weight!=QFont::Normal)BundledFonts::weight(font,weight);
    if(italic)font.setItalic(true);
    // High-performance ClearType subpixel smoothing & full hinting
    font.setStyleStrategy(static_cast<QFont::StyleStrategy>(
        QFont::PreferAntialias | QFont::PreferQuality
    ));
    font.setHintingPreference(QFont::PreferFullHinting);
    return font;
}

QFont Application::getTitleFont(float pointSize, QFont::Weight weight) {
    QFont font(s_titleFontFamily);
    // Do not inherit the UI font's named style (e.g. Light or Condensed).
    font.setStyleName(QString());
    font.setPointSizeF(pointSize);
    BundledFonts::weight(font,weight);
    // High-performance ClearType subpixel smoothing & full hinting
    font.setStyleStrategy(static_cast<QFont::StyleStrategy>(
        QFont::PreferAntialias | QFont::PreferQuality
    ));
    font.setHintingPreference(QFont::PreferFullHinting);
    return font;
}

void Application::loadApplicationFonts() {
    QSet<QString> discoveredFamilies;
    // Only font assets compiled into the executable are eligible for this list.
    const QList<QPair<QString,QString>> bundledFonts={
        {"PT Root UI",":/fonts/pt-root-ui-vf/PT-Root-UI_VF.ttf"},
        {"Inter",":/fonts/Inter/Inter-VariableFont_opsz,wght.ttf"},
        {"Inter",":/fonts/Inter/Inter-Italic-VariableFont_opsz,wght.ttf"},
        {"Manrope",":/fonts/Manrope/Manrope-VariableFont_wght.ttf"},
        {"Onest",":/fonts/Onest/Onest-VariableFont_wght.ttf"},
        {"Outfit",":/fonts/Outfit/Outfit-VariableFont_wght.ttf"},
        {"Golos Text",":/fonts/Golos_Text/GolosText-VariableFont_wght.ttf"}
    };
    QElapsedTimer fontSlice;fontSlice.start();
    for(const auto& [family,path]:bundledFonts) {
        const int id=QFontDatabase::addApplicationFont(path);
        if(id!=-1) {
            // Named variable instances may be exposed as separate Qt families.
            // The picker represents the asset's family once; styles live below it.
            if(!discoveredFamilies.contains(family)) {
                const auto aliases=QFontDatabase::applicationFontFamilies(id);
                if(!aliases.isEmpty() && !aliases.contains(family))
                    QFont::insertSubstitution(family,aliases.front());
            }
            discoveredFamilies.insert(family);
        }
        if(!m_mainWindow && fontSlice.elapsed()>=12) {
            processEvents(QEventLoop::ExcludeUserInputEvents);
            fontSlice.restart();
        }
    }
    // Sort and prioritize curated families
    QStringList preferredOrder = { "PT Root UI", "Inter", "Manrope", "Onest", "Outfit", "Golos Text" };
    s_availableFontFamilies.clear();

    for (const QString& pref : preferredOrder) {
        for (const QString& f : discoveredFamilies) {
            if (f.compare(pref, Qt::CaseInsensitive) == 0 && !s_availableFontFamilies.contains(f)) {
                s_availableFontFamilies.append(f);
            }
        }
    }

    for (const QString& f : discoveredFamilies) {
        if (!s_availableFontFamilies.contains(f)) {
            s_availableFontFamilies.append(f);
        }
    }



    // Determine starter default font (PT Root UI by default!)
    QString defaultStarter = s_availableFontFamilies.value(0,QGuiApplication::font().family());
    for (const QString& f : s_availableFontFamilies) {
        if (f.contains("PT Root UI", Qt::CaseInsensitive) || f.contains("Root", Qt::CaseInsensitive)) {
            defaultStarter = f;
            break;
        }
    }

    QString defaultTitle = "Outfit";
    for (const QString& f : s_availableFontFamilies) {
        if (f.contains("Outfit", Qt::CaseInsensitive)) {
            defaultTitle = f;
            break;
        }
    }

    QSettings settings("PromptModifier2", "PromptModifierApp");
    const auto savedFamily=settings.value("interface/ui_font_family", defaultStarter).toString();
    s_mainFontFamily = BundledFonts::familyName(savedFamily);
    s_mainFontSize = settings.value("interface/ui_font_size", 10.0f).toFloat();
    s_titleFontFamily = defaultTitle;
    s_mainFontStyle=settings.value("interface/ui_font_style","Regular").toString();
    if(savedFamily!=s_mainFontFamily) {
        const auto oldStyle=savedFamily.mid(s_mainFontFamily.size()).trimmed();
        const auto styles=BundledFonts::styles(s_mainFontFamily);
        if(s_mainFontStyle=="Regular")
            for(const auto& style:styles)if(style.compare(oldStyle,Qt::CaseInsensitive)==0){s_mainFontStyle=style;break;}
        settings.setValue("interface/ui_font_family",s_mainFontFamily);
        settings.setValue("interface/ui_font_style",s_mainFontStyle);
    }

    // Verify s_mainFontFamily is valid
    if(!s_availableFontFamilies.contains(s_mainFontFamily)) {
        for(const auto& family:s_availableFontFamilies) {
            const auto root=family.startsWith("PT Root UI")?QString("PT Root UI"):family.section(' ',0,0);
            if(BundledFonts::variable(family) && s_mainFontFamily.startsWith(root,Qt::CaseInsensitive)) {
                s_mainFontFamily=family;break;
            }
        }
    }
    if (!s_availableFontFamilies.contains(s_mainFontFamily)) {
        s_mainFontFamily = defaultStarter;
    }

    // Apply global UI font
    QFont defaultAppFont = getMainFont(s_mainFontSize, QFont::Normal);
    defaultAppFont.clearVariableAxes();
    setFont(defaultAppFont);
}

Application::Application(int& argc, char** argv)
    : QApplication(argc, argv) {
    setApplicationName("PromptModifier2");
    setApplicationVersion("0.1.0");
    setOrganizationName("PromptModifier2");
    UI::I18n::Controller::instance().load();

}

bool Application::initialize(bool restorePreviousSession) {
    UI::ThemeController::instance().load();
    UI::CursorStyle::instance();
    Canvas::NodePresentation::load();
    loadApplicationFonts();
    UI::StyledTooltip::installGlobalFilter();
    UI::UnifiedMenuStyle::instance();

    const auto profileIndex=arguments().contains("--image-zoom-profile")?arguments().indexOf("--image-zoom-profile"):arguments().indexOf("--idle-profile");
    const auto profileSession=profileIndex>=0?QFileInfo(arguments().value(profileIndex+1)).absolutePath()+"/profile-session.json":QString();
    m_mainWindow = std::make_unique<MainWindow>(nullptr, profileSession, restorePreviousSession);
    if (restorePreviousSession)
        m_mainWindow->show();
    return true;
}

void Application::showStartupWelcome(bool animateIn) {
    if (!m_mainWindow)
        return;
    // Heap-allocated: after the choice it dissolves over the loaded canvas and deletes itself.
    auto *welcomePtr = new UI::StartupWelcomeScreen(m_mainWindow->hasPreviousSession(), m_mainWindow.get());
    auto &welcome = *welcomePtr;
    welcome.setDeferredDismiss(true);
    QEventLoop choice;
    connect(&welcome, &UI::StartupWelcomeScreen::actionSelected, &choice, &QEventLoop::quit);
    connect(this, &QCoreApplication::aboutToQuit, &choice, &QEventLoop::quit);
    welcome.setGeometry(m_mainWindow->rect());
    welcome.show();
    welcome.raise();
    m_mainWindow->show();
    welcome.raise();
    if (animateIn) {
        // Reveal from a snapshot so the screen blurs and zooms into place instead of popping in.
        const QPixmap snapshot = welcome.grab();
        welcome.hide();
        UI::StartupWelcomeScreen::playTransition(m_mainWindow.get(), snapshot, true, [welcomePtr = QPointer<UI::StartupWelcomeScreen>(welcomePtr)] {
            if (welcomePtr) {
                welcomePtr->show();
                welcomePtr->raise();
            }
        });
    }
    setQuitOnLastWindowClosed(true);
    QTimer::singleShot(0, &welcome, [this] {
        // Flush the first welcome paint before dismissing the independent splash.
        processEvents(QEventLoop::ExcludeUserInputEvents);
        emit startupWelcomeVisible();
    });
    choice.exec();
    if (closingDown() || !m_mainWindow->isVisible()) {
        delete welcomePtr;
        return;
    }
    if (welcome.selectedAction() == UI::StartupWelcomeScreen::Action::Resume) {
        if (!m_mainWindow->resumePreviousSession())
            m_mainWindow->startNewWorkspace();
    } else if (welcome.selectedAction() == UI::StartupWelcomeScreen::Action::StartNew) {
        m_mainWindow->startNewWorkspace();
    } else if (m_mainWindow->hasPreviousSession()) {
        m_mainWindow->resumePreviousSession();
    } else {
        m_mainWindow->startNewWorkspace();
    }
    m_mainWindow->reloadAutosaveSettings();
    m_mainWindow->show();
    m_mainWindow->raise();
    m_mainWindow->activateWindow();
    setQuitOnLastWindowClosed(true);
    welcomePtr->dismissAnimated();
}

bool Application::notify(QObject* receiver,QEvent* event) {
    if(event->type()==QEvent::MouseButtonPress || event->type()==QEvent::MouseButtonDblClick) {
        const auto* mouse=static_cast<QMouseEvent*>(event);
        if(mouse->button()==Qt::LeftButton) {
            QWidget* editor=qobject_cast<QWidget*>(receiver);
            while(editor&&!qobject_cast<QLineEdit*>(editor)&&!qobject_cast<QTextEdit*>(editor)&&!qobject_cast<QPlainTextEdit*>(editor))editor=editor->parentWidget();
            if(event->type()==QEvent::MouseButtonDblClick&&editor) {
                m_nativeDoubleClickTarget=editor;m_nativeDoubleClickPosition=mouse->globalPosition().toPoint();m_nativeDoubleClickClock.start();
            } else if(m_nativeDoubleClickClock.isValid()) {
                const bool triple=editor&&m_nativeDoubleClickTarget==editor&&m_nativeDoubleClickClock.elapsed()<=doubleClickInterval()&&
                    (mouse->globalPosition().toPoint()-m_nativeDoubleClickPosition).manhattanLength()<=startDragDistance();
                m_nativeDoubleClickClock.invalidate();
                if(triple) {
                    if(auto* line=qobject_cast<QLineEdit*>(editor))line->selectAll();
                    else if(auto* text=qobject_cast<QTextEdit*>(editor)) {
                        auto cursor=text->cursorForPosition(text->viewport()->mapFromGlobal(mouse->globalPosition().toPoint()));cursor.select(QTextCursor::BlockUnderCursor);text->setTextCursor(cursor);
                    } else if(auto* text=qobject_cast<QPlainTextEdit*>(editor)) {
                        auto cursor=text->cursorForPosition(text->viewport()->mapFromGlobal(mouse->globalPosition().toPoint()));cursor.select(QTextCursor::BlockUnderCursor);text->setTextCursor(cursor);
                    }
                    event->accept();return true;
                }
            }
        }
    }
    using namespace Debug::IdleCpu;
    if(QThread::currentThread()!=thread()||!active)return QApplication::notify(receiver,event);
    switch(event->type()) {
    case QEvent::Timer: {
        const auto* timer=qobject_cast<QTimer*>(receiver);
        Scope scope(QString("QtTimer:%1:%2:%3ms").arg(receiver->metaObject()->className(),receiver->objectName()).arg(timer?timer->interval():-1));
        count("timer_callbacks");return QApplication::notify(receiver,event);
    }
    case QEvent::Paint:{Scope scope("Qt::dispatchPaint");count("qt_paint_events");return QApplication::notify(receiver,event);}
    case QEvent::LayoutRequest:{Scope scope("Qt::dispatchLayout");count("layout_requests");return QApplication::notify(receiver,event);}
    case QEvent::PolishRequest:count("polish_requests");break;
    case QEvent::UpdateRequest:{Scope scope("Qt::dispatchUpdateRequest");count("qt_update_requests");return QApplication::notify(receiver,event);}
    case QEvent::MouseMove:case QEvent::MouseButtonPress:case QEvent::Wheel:count("input_events");break;
    default:break;
    }
    return QApplication::notify(receiver,event);
}

} // namespace App
