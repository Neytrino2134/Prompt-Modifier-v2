#pragma once
#include <QDir>
#include <QSettings>
#include <QString>
#include <QStringList>

// "Launch at Windows startup" entries under HKCU\...\CurrentVersion\Run.
// Shared by PromptModifier2 and PromptModifierScreenshot.
namespace WindowsAutostart {
inline constexpr char RunKey[]="HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline const QString PromptModifierEntry=QStringLiteral("PromptModifier2");
inline const QString ScreenshotEntry=QStringLiteral("PromptModifierScreenshot");

inline QString command(const QString& executable,const QStringList& arguments={}) {
    QString line="\""+QDir::toNativeSeparators(executable)+"\"";
    for(const auto& argument:arguments)line+=" "+argument;
    return line;
}
inline bool isEnabled(const QString& entry) {
    return QSettings(QString::fromLatin1(RunKey),QSettings::NativeFormat).contains(entry);
}
// Returns true when the Run entry ends up in the requested state.
inline bool setEnabled(const QString& entry,bool enabled,const QString& commandLine) {
    {
        QSettings run(QString::fromLatin1(RunKey),QSettings::NativeFormat);
        if(enabled)run.setValue(entry,commandLine);
        else run.remove(entry);
        run.sync();
    }
    return isEnabled(entry)==enabled;
}
}
