#pragma once
#include <QString>
#include <QStringList>

// "Вставить как файл" in the classic Explorer folder menu (folder background and folder item).
// Per-user (HKCU\Software\Classes), no admin rights. The command runs
// PromptModifierClipboardHub.exe --paste-as-file "<folder>" (see PasteAsFile.h).
// A static registry verb cannot hide itself when the clipboard is empty.
namespace ClipboardHubTool::PasteAsFileMenu {
inline const QString ArgumentPasteAsFile=QStringLiteral("--paste-as-file");
inline const QString ArgumentMoveLastDownload=QStringLiteral("--move-last-download");
inline const QString LauncherName=QStringLiteral("PromptModifierClipboardHub.exe");
bool registerMenu(const QString& executable,QString* error=nullptr);
bool unregisterMenu(QString* error=nullptr);
// True when the verb exists and points at this executable.
bool isRegistered(const QString& executable);

// Windows 11 menu: a signed sparse package (packaging/explorer-menu) declares the
// IExplorerCommand in PromptModifierExplorerMenu.dll, which also hides the item on an empty clipboard.
// Packaged verbs show in the classic menu too, so the registry verb is dropped once it installs.
inline const QString PackageName=QStringLiteral("PromptModifier.ClipboardHub.ExplorerMenu");
inline const QString PackageFileName=QStringLiteral("PromptModifierExplorerMenu.msix");
bool isPackageInstalled();
bool isCurrentPackageInstalled();
// powershell.exe arguments; exit code 0 on success, the error text on stderr.
QStringList installPackageArguments(const QString& msix,const QString& appDirectory);
QStringList removePackageArguments();
}
