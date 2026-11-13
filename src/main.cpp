#include "app/Application.h"
#include "app/UiDesign.h"
#include "app/StartupSplash.h"
#include "app/StartupSplashHost.h"
#include "debug/IdleCpuProfiler.h"
#include "canvas/CanvasWidget.h"
#include "app/TrayManager.h"
#include "app/ExternalImageBridge.h"
#include <QSettings>
#include <QDir>
#include <QFileInfo>
#include <iostream>
#include <QTimer>
#include <QStandardPaths>
#include <QIcon>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#include <QWinEventNotifier>
#pragma comment(lib, "shell32.lib")
#endif

int main(int argc, char *argv[]) {
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"PromptModifier.PromptModifier2.Canvas");
#endif
    // Node cards are rasterized at up to 4x. Qt's raster engine caches glyphs only below
    // 64 px (font pixel size x painter scale); bigger glyphs are filled as paths one by one,
    // so a Note (or a field with a larger font) with ~100 words took ~150 ms per keystroke.
    // Read once by Qt on first text draw, so it must be set before any painting.
    if (!qEnvironmentVariableIsSet("QT_MAX_CACHED_GLYPH_SIZE"))
        qputenv("QT_MAX_CACHED_GLYPH_SIZE", "256");

    bool smoke = false;
    bool imageProfile=false;QString imageDirectory;int imageCount=100;
    QString profileOutput;int profileSeconds=60;
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--idle-profile")==0&&i+1<argc) {
        profileOutput=QString::fromLocal8Bit(argv[++i]);
        if(i+1<argc)profileSeconds=std::max(1,QString::fromLocal8Bit(argv[i+1]).toInt());
    }
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--image-zoom-profile")==0&&i+2<argc) {
        imageProfile=true;profileOutput=QString::fromLocal8Bit(argv[i+1]);imageDirectory=QString::fromLocal8Bit(argv[i+2]);
        if(i+3<argc)imageCount=std::max(1,QString::fromLocal8Bit(argv[i+3]).toInt());
    }
    if(!profileOutput.isEmpty()) {
        profileOutput=QFileInfo(profileOutput).absoluteFilePath();
        QDir().mkpath(QFileInfo(profileOutput).absolutePath()+"/profile-settings");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,QFileInfo(profileOutput).absolutePath()+"/profile-settings");
        QStandardPaths::setTestModeEnabled(true);
    }
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--smoke-test") == 0)
            smoke = true;
    if (smoke)
        QStandardPaths::setTestModeEnabled(true);
#ifdef _WIN32
    bool splashHelperMode=false;
    for(int i=1;i<argc;++i)
        if(std::strcmp(argv[i],"--startup-splash-helper")==0)splashHelperMode=true;
    // The splash helper belongs to the primary instance and does not own the lock.
    const auto closeMutex=[](void* handle){if(handle)CloseHandle(handle);};
    std::unique_ptr<void,decltype(closeMutex)> instanceMutex(nullptr,closeMutex);
    std::unique_ptr<void,decltype(closeMutex)> activationEvent(nullptr,closeMutex);
    if(!splashHelperMode && !smoke && profileOutput.isEmpty()) {
        const HANDLE handle=CreateMutexW(nullptr,FALSE,L"Local\\PromptModifier2.Native.PrimaryInstance");
        const DWORD error=GetLastError();
        instanceMutex.reset(handle);
        if(!handle)return 0;
        activationEvent.reset(CreateEventW(nullptr,FALSE,FALSE,L"Local\\PromptModifier2.Native.Activate"));
        if(error==ERROR_ALREADY_EXISTS) {
            EnumWindows([](HWND window,LPARAM)->BOOL {
                if(GetPropW(window,L"PromptModifier2.Native.Window")) {
                    DWORD pid=0;GetWindowThreadProcessId(window,&pid);AllowSetForegroundWindow(pid);
                    return FALSE;
                }
                return TRUE;
            },0);
            if(activationEvent)SetEvent(activationEvent.get());
            return 0;
        }
    }
#endif
    // Qt-owned dialogs can follow EN/RU independently of the Windows language.
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    // High DPI scaling is default in Qt 6
    App::Application app(argc, argv);
    UI::Design::KeyboardFocusHighlight::install();
    bool activationPending=false;
#ifdef _WIN32
    std::unique_ptr<QWinEventNotifier> activationNotifier;
    if(activationEvent) {
        activationNotifier=std::make_unique<QWinEventNotifier>(activationEvent.get());
        QObject::connect(activationNotifier.get(),&QWinEventNotifier::activated,&app,[&app,&activationPending]{
            if(auto* window=app.mainWindow();window && window->trayManager())window->trayManager()->bringWindowToFront();
            else activationPending=true;
        });
    }
#endif

    QIcon appIcon;
    appIcon.addFile(":/icons/icon.png");
    appIcon.addFile(":/icons/icon.ico");
    app.setWindowIcon(appIcon);
    const int splashHelper=app.arguments().indexOf("--startup-splash-helper");
    if(splashHelper>=0)return UI::runStartupSplash(app,app.arguments().value(splashHelper+1));
    if(!profileOutput.isEmpty()) {
        QSettings profileSettings(QSettings::defaultFormat(),QSettings::UserScope,"PromptModifier2","PromptModifierApp");
        profileSettings.setValue("autosave_interval_minutes",60);
        if(imageProfile)profileSettings.setValue("notifications/enabled",false);
        auto profileSplash=std::make_unique<UI::StartupSplash>();
        profileSplash->show();app.processEvents(QEventLoop::ExcludeUserInputEvents);
        if(!app.initialize())return 1;
        profileSplash->close();
        profileSplash.reset();
        if(imageProfile) {
            auto* canvas=app.mainWindow()->findChild<UI::CanvasWidget*>();
            if(!canvas)return 2;
            canvas->startImageZoomProfile(profileOutput,imageDirectory,imageCount);return app.exec();
        }
        return Debug::IdleCpu::runProfile(app,profileOutput,profileSeconds);
    }

    const auto initialize = [&app, smoke,&activationPending](bool restorePreviousSession) {
        if (!app.initialize(restorePreviousSession)) {
            std::cerr << "Failed to initialize PromptModifier2 application." << std::endl;
            app.exit(1);
            return false;
        }
#ifdef _WIN32
        SetPropW(reinterpret_cast<HWND>(app.mainWindow()->winId()),L"PromptModifier2.Native.Window",HANDLE(1));
#endif
        if(activationPending && app.mainWindow()->trayManager()) {
            activationPending=false;app.mainWindow()->trayManager()->bringWindowToFront();
        }
        if (smoke)
            QTimer::singleShot(1500, &app, [&app] {
                QString error;
                const bool ok = app.mainWindow()->verifyNativeWorkspace(&error);
                const auto passMessage = app.arguments().contains("--glass-only")
                                             ? "PASS: native glass popup movement, header alignment and panel rendering"
                                             : app.arguments().contains("--resize-benchmark-only")
                                             ? "PASS: native D3D11 resize benchmark and quality restoration"
                                             : "PASS: native D3D11, workspace tabs, editor round trip, "
                                               "damaged project rejection, queue/history dialogs";
                std::cout << (ok ? passMessage : "FAIL: " + error.toStdString()) << std::endl;
                app.exit(ok ? 0 : 2);
            });
        return true;
    };
    UI::StartupSplashHost splash;
    QObject::connect(&app,&App::Application::startupWelcomeVisible,&splash,&UI::StartupSplashHost::dismiss);
    if (smoke)
        initialize(true);
    else {
        // Listen before the workspace exists: the standalone viewer may have started us.
        auto* imageBridge=new App::ExternalImageBridge(app);
        imageBridge->listen();
        app.setQuitOnLastWindowClosed(false);
        splash.start([&app,imageBridge]{app.showStartupWelcome();imageBridge->setReady();});
        QTimer::singleShot(0,&app,[&splash,initialize] {
            if(!initialize(false)){splash.cancel();return;}
            splash.markReady();
        });
    }
    return app.exec();
}
