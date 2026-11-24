#include "imageviewer/PromptModifierBridgeClient.h"
#include "imageviewer/ViewerText.h"
#include "PasteAsFile.h"
#include "PasteAsFileMenu.h"
#include <QApplication>
#include <QMessageBox>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#endif

// Pinnable entry point for the Clipboard HUB. The hub itself lives inside
// PromptModifier2.exe (it shares the clipboard history and the canvas); this
// launcher asks the running instance to open it and starts PromptModifier2
// first when it is not running.
int main(int argc,char* argv[]) {
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"PromptModifier.ClipboardHub");
#endif
    QApplication app(argc,argv);
    app.setOrganizationName("PromptModifier2");
    app.setApplicationName("PromptModifierClipboardHub");
    UI::I18n::Controller::instance().load();

    // Explorer folder menu "Вставить как файл": save the clipboard and exit, PromptModifier2 is not needed.
    const auto arguments=app.arguments();
    const auto paste=arguments.indexOf(ClipboardHubTool::PasteAsFileMenu::ArgumentPasteAsFile);
    if(paste>=0) {
        // A drive root from the registry verb ("%V" -> "C:\") arrives as C:" after argv parsing.
        auto folder=arguments.value(paste+1);
        if(folder.endsWith('"'))folder.chop(1);
        return ClipboardHubTool::pasteClipboardAsFile(folder);
    }

    ImageViewerApp::PromptModifierBridgeClient client;
    int exitCode=0;
    client.send(ImageBridge::commandRequest(ImageBridge::ActionClipboardHub),[&](const auto& result) {
        if(!result.ok) {
            exitCode=1;
            QMessageBox::warning(nullptr,"Clipboard HUB",result.error);
        }
        app.quit();
    });
    app.exec();
    return exitCode;
}
