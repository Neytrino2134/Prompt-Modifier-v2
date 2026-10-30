#include "FileAssociations.h"
#include "ImageViewerWindow.h"
#include "ViewerText.h"
#include <QApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QMessageBox>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#endif

namespace {
const char* Style=R"(
QMainWindow, QWidget#emptyPage, QStackedWidget { background:#080d16; color:#dbe6f5; }
QWidget#viewerHeader { background:#0d1725; border-bottom:1px solid #304962; }
QWidget#viewerTitleBar { background:transparent; }
QLabel#viewerTitle { font-family:'Segoe UI'; font-size:16px; font-weight:700; }
QLabel#viewerFileName { color:#7f93ad; font-size:12px; padding:0 8px; }
QWidget#viewerToolbar { background:transparent; border-top:1px solid #1b2a3d; }
QToolButton { color:#dbe6f5; border:1px solid transparent; border-radius:6px; padding:4px 6px; font-size:12px; }
QToolButton:hover { background:#1b2a3d; border-color:#2c4360; }
QToolButton:pressed { background:#0369a1; }
QToolButton:disabled { color:#4b5d75; }
QToolButton::menu-indicator { image:none; }
QToolButton#sendButton { background:#0b2e4a; border:1px solid #1f5f8f; color:#e6f4ff; font-weight:600; padding:4px 10px; }
QToolButton#sendButton:hover { background:#0284c7; border-color:#38bdf8; }
QToolButton#sendButton:disabled { background:#111b29; border-color:#1e2c3d; color:#4b5d75; }
QFrame#toolbarSeparator { background:#22344a; margin:0 4px; }
QLabel { color:#94a3b8; font-size:12px; }
QLabel#indexBadge { color:#38bdf8; font-family:Consolas,monospace; font-weight:bold; background:#0b1422; border:1px solid #1e2c3d; border-radius:4px; padding:2px 6px; }
QLabel#zoomLabel { color:#00d2ff; font-family:Consolas,monospace; font-weight:bold; }
QLabel#sendLabel { color:#7f93ad; padding-right:4px; }
QLabel#emptyText { color:#5b708b; font-size:15px; padding:8px; }
QFrame#registrationBanner { background:#0f2a40; border-bottom:1px solid #1f5f8f; }
QFrame#registrationBanner QLabel { color:#cfe6fa; }
QPushButton { background:#1e293b; color:#f8fafc; border:1px solid #334155; border-radius:6px; padding:5px 14px; font-weight:600; }
QPushButton:hover { background:#0284c7; border-color:transparent; }
QPushButton#accentButton { background:#0369a1; border-color:#0ea5e9; }
QListWidget#filmstrip { background:#0a111c; border:none; border-top:1px solid #1b2a3d; outline:0; }
QListWidget#filmstrip[overlay="true"] { background:rgba(8,13,22,225); border-top:1px solid #304962; }
QListWidget#filmstrip::item { border-radius:6px; margin:2px; }
QListWidget#filmstrip::item:hover { background:#14223a; }
QListWidget#filmstrip::item:selected { background:#0b3a5c; border:1px solid #38bdf8; }
QScrollBar:horizontal { background:#0a111c; height:8px; margin:0; }
QScrollBar::handle:horizontal { background:#24364d; border-radius:4px; min-width:30px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
QSlider::groove:horizontal { height:4px; background:#1e293b; border-radius:2px; }
QSlider::sub-page:horizontal { background:#00b4e6; border-radius:2px; }
QSlider::handle:horizontal { background:#38bdf8; border:1px solid #0284c7; width:12px; margin:-5px 0; border-radius:6px; }
QStatusBar { background:#0d1320; color:#7f93ad; border-top:1px solid #1b2a3d; }
QStatusBar QLabel { color:#7f93ad; padding:0 8px; font-family:Consolas,monospace; }
QMenu { background:#0f1826; color:#dbe6f5; border:1px solid #2c4360; padding:4px; }
QMenu::item { padding:6px 22px 6px 14px; border-radius:4px; }
QMenu::item:selected { background:#0369a1; }
QMenu::separator { height:1px; background:#22344a; margin:4px 6px; }
QToolTip { background:#0f1826; color:#dbe6f5; border:1px solid #2c4360; padding:4px 6px; }
)";

int runRegistration(bool registering,bool silent) {
    using namespace ImageViewerApp;
    QString error;
    const bool ok=registering?FileAssociations::registerViewer(QCoreApplication::applicationFilePath(),&error)
                             :FileAssociations::unregisterViewer(&error);
    if(!silent) {
        if(ok)QMessageBox::information(nullptr,"PromptModifier Image Viewer",registering
            ?L("Registered in Explorer's \"Open with\" menu.","Добавлен в меню проводника «Открыть с помощью».")
            :L("Explorer registration removed.","Регистрация в проводнике удалена."));
        else QMessageBox::warning(nullptr,"PromptModifier Image Viewer",error);
    }
    return ok?0:1;
}
}

int main(int argc,char* argv[]) {
#ifdef _WIN32
    // Its own taskbar group: the viewer is a separate app from the canvas.
    SetCurrentProcessExplicitAppUserModelID(L"PromptModifier.ImageViewer");
#endif
    QApplication app(argc,argv);
    app.setOrganizationName("PromptModifier2");
    app.setApplicationName("PromptModifierImageViewer");
    app.setApplicationDisplayName("PromptModifier Image Viewer");
    app.setWindowIcon(QIcon(":/icons/ImageViewer.ico"));  // taskbar button; the exe resource covers Explorer
    UI::I18n::Controller::instance().load();
    // Large photos and scans exceed Qt's default 256 MB decode guard.
    QImageReader::setAllocationLimit(2048);

    const auto arguments=app.arguments();
    const bool silent=arguments.contains("--silent");
    if(arguments.contains("--register"))return runRegistration(true,silent);
    if(arguments.contains("--unregister"))return runRegistration(false,silent);

    app.setStyleSheet(QString::fromLatin1(Style));
    ImageViewerApp::ImageViewerWindow window;
    window.show();
    for(int i=1;i<arguments.size();++i)
        if(!arguments[i].startsWith("--")){window.openPath(arguments[i]);break;}
    return app.exec();
}
