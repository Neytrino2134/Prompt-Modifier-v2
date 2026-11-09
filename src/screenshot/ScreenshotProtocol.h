#pragma once
#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>
#include <QProcess>
#include <QString>
#include <QStringList>

// Shared by PromptModifierScreenshot (server, one resident instance per user) and
// PromptModifier2 (client). Transport: QLocalSocket, one command word per line:
//   "capture"        start an area capture now
//   "capture_screen" capture the configured monitor(s) and save the file at once
//   "reload_hotkeys" re-read the global hotkey from the shared shortcut settings
//   "noop"           only wakes / checks the running instance
// Captures travel back to PromptModifier2 over the image bridge (ViewerBridgeProtocol.h).
namespace ScreenshotTool {
inline const QString ExecutableName=QStringLiteral("PromptModifierScreenshot.exe");
inline const QByteArray CommandCapture="capture";
inline const QByteArray CommandCaptureScreen="capture_screen";
inline const QByteArray CommandReloadHotkeys="reload_hotkeys";
// PromptModifier2 -> tool: the user closed the Clipboard HUB window shown for the capture overlay.
inline const QByteArray CommandHubClosed="hub_closed";
inline const QByteArray CommandNoop="noop";
// Starts minimized to the tray (used by PromptModifier2 and the Windows Run entry).
inline const QString ArgumentBackground=QStringLiteral("--background");
inline const QString ArgumentCapture=QStringLiteral("--capture");
inline const QString ArgumentCaptureScreen=QStringLiteral("--capture-screen");

inline QString serverName() {
    QString user=qEnvironmentVariable("USERNAME");
    user.removeIf([](QChar c){return !c.isLetterOrNumber();});
    return QStringLiteral("PromptModifier2-Screenshot-")+(user.isEmpty()?QStringLiteral("default"):user.toLower());
}
// The screenshot tool is deployed next to PromptModifier2.exe.
inline QString executablePath() {
    return QDir(QCoreApplication::applicationDirPath()).filePath(ExecutableName);
}
inline bool available() {return QFileInfo(executablePath()).isFile();}
inline bool launch(const QStringList& arguments) {
    const QFileInfo exe(executablePath());
    return exe.isFile()&&QProcess::startDetached(exe.absoluteFilePath(),arguments,exe.absolutePath());
}
// Delivers a command to the running instance only; returns false when none listens.
inline bool sendToRunning(const QByteArray& command,int timeoutMs=300) {
    QLocalSocket socket;
    socket.connectToServer(serverName());
    if(!socket.waitForConnected(timeoutMs))return false;
    socket.write(command+'\n');
    const bool written=socket.waitForBytesWritten(timeoutMs);
    socket.disconnectFromServer();
    return written;
}
}
