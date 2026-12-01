#include "imageviewer/PromptModifierBridgeClient.h"
#include "imageviewer/ViewerText.h"
#include "PasteAsFile.h"
#include "PasteAsFileMenu.h"
#include "DownloadSortStore.h"
#include "DownloadSortNotice.h"
#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QTimer>
#include <QWidget>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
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
    const auto move = arguments.indexOf(ClipboardHubTool::PasteAsFileMenu::ArgumentMoveLastDownload);
    if (move >= 0) {
        auto folder = arguments.value(move + 1);
        if (folder.endsWith('"')) folder.chop(1);
        if (folder.size() == 2 && folder.back() == ':') folder += '/';
        QString error;
        const auto target = ClipboardHubTool::DownloadSort::moveLast(
            ClipboardHubTool::DownloadSort::storageDirectory(), folder, &error);
        if (!target.isEmpty()) {
#ifdef _WIN32
            const auto native = QDir::toNativeSeparators(folder).toStdWString();
            SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, native.c_str(), nullptr);
#endif
            ClipboardHubTool::showDownloadSortNotice("Перемещён файл " + QFileInfo(target).fileName(), target);
        } else {
            ClipboardHubTool::showDownloadSortNotice(error);
        }
        QTimer::singleShot(6700, &app, &QCoreApplication::quit);
        app.exec();
        return target.isEmpty() ? 1 : 0;
    }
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
