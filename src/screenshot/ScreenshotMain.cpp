#include "ScreenshotProtocol.h"
#include "ScreenshotService.h"
#include "app/Localization.h"
#include <QApplication>
#include <QIcon>
#include <QThread>
#include <QTimer>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#endif

// PromptModifierScreenshot: a resident tray tool for area screenshots.
//   (no arguments)  start, or capture when an instance is already running
//   --background    start silently in the tray (PromptModifier2, Windows Run entry)
//   --capture       capture now, starting the tool first when needed
int main(int argc,char* argv[]) {
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"PromptModifier.Screenshot");
#endif
    QApplication app(argc,argv);
    app.setOrganizationName("PromptModifier2");
    app.setApplicationName("PromptModifierScreenshot");
    app.setApplicationDisplayName("PromptModifier Screenshot");
    app.setWindowIcon(QIcon(":/icons/icon.ico"));
    app.setQuitOnLastWindowClosed(false);
    UI::I18n::Controller::instance().load();

    const auto arguments=app.arguments();
    const bool background=arguments.contains(ScreenshotTool::ArgumentBackground);
    const bool capture=arguments.contains(ScreenshotTool::ArgumentCapture);
    const bool captureScreen=arguments.contains(ScreenshotTool::ArgumentCaptureScreen);

#ifdef _WIN32
    // One resident instance per session: it owns the global hotkey. Later launches hand over and exit.
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\PromptModifier2-Screenshot-Instance");
    if(instance&&GetLastError()==ERROR_ALREADY_EXISTS) {
        const auto command=background?ScreenshotTool::CommandNoop
            :captureScreen?ScreenshotTool::CommandCaptureScreen:ScreenshotTool::CommandCapture;
        // The running instance may still be starting up and not listening yet.
        for(int attempt=0;attempt<15;++attempt) {
            if(ScreenshotTool::sendToRunning(command))return 0;
            QThread::msleep(200);
        }
        CloseHandle(instance);
        return 1;
    }
#endif

    ScreenshotTool::ScreenshotService service;
    service.listen();
    if(capture)QTimer::singleShot(0,&service,&ScreenshotTool::ScreenshotService::startCapture);
    if(captureScreen)QTimer::singleShot(0,&service,&ScreenshotTool::ScreenshotService::captureFullScreen);
    const int result=app.exec();
#ifdef _WIN32
    if(instance)CloseHandle(instance);
#endif
    return result;
}
