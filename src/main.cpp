#include "app/Application.h"
#include "app/StartupSplash.h"
#include <iostream>
#include <QTimer>
#include <QStandardPaths>
#include <QIcon>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#pragma comment(lib, "shell32.lib")
#endif

int main(int argc, char *argv[]) {
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"PromptModifier.PromptModifier2.Canvas");
#endif

    bool smoke = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--smoke-test") == 0)
            smoke = true;
    if (smoke)
        QStandardPaths::setTestModeEnabled(true);
    // High DPI scaling is default in Qt 6
    App::Application app(argc, argv);

    QIcon appIcon;
    appIcon.addFile(":/icons/icon.png");
    appIcon.addFile(":/icons/icon.ico");
    app.setWindowIcon(appIcon);

    const auto initialize = [&app, smoke] {
        if (!app.initialize()) {
            std::cerr << "Failed to initialize PromptModifier2 application." << std::endl;
            app.exit(1);
            return;
        }
        if (smoke)
            QTimer::singleShot(1500, &app, [&app] {
                QString error;
                const bool ok = app.mainWindow()->verifyNativeWorkspace(&error);
                const auto passMessage = app.arguments().contains("--resize-benchmark-only")
                                             ? "PASS: native D3D11 resize benchmark and quality restoration"
                                             : "PASS: native D3D11, workspace tabs, editor round trip, "
                                               "damaged project rejection, queue/history dialogs";
                std::cout << (ok ? passMessage : "FAIL: " + error.toStdString()) << std::endl;
                app.exit(ok ? 0 : 2);
            });
    };
    std::unique_ptr<UI::StartupSplash> splash;
    if (smoke)
        initialize();
    else {
        splash = std::make_unique<UI::StartupSplash>();
        splash->show();
        // Paint feedback before font registration and native workspace construction.
        app.processEvents(QEventLoop::ExcludeUserInputEvents);
        QTimer::singleShot(0, &app, [&splash, initialize] {
            initialize();
            splash->close();
        });
    }
    return app.exec();
}
