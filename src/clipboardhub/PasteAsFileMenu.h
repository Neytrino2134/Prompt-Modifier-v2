#pragma once
#include <QString>

// "Вставить как файл" in the classic Explorer folder menu (folder background and folder item).
// Per-user (HKCU\Software\Classes), no admin rights. The command runs
// PromptModifierClipboardHub.exe --paste-as-file "<folder>" (see PasteAsFile.h).
// A static registry verb cannot hide itself when the clipboard is empty.
namespace ClipboardHubTool::PasteAsFileMenu {
inline const QString ArgumentPasteAsFile=QStringLiteral("--paste-as-file");
inline const QString LauncherName=QStringLiteral("PromptModifierClipboardHub.exe");
bool registerMenu(const QString& executable,QString* error=nullptr);
bool unregisterMenu(QString* error=nullptr);
// True when the verb exists and points at this executable.
bool isRegistered(const QString& executable);
}
