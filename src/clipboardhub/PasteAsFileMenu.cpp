#include "PasteAsFileMenu.h"
#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <string>
#ifdef _WIN32
#include <windows.h>
#endif

namespace ClipboardHubTool::PasteAsFileMenu {
#ifdef _WIN32
namespace {
struct Verb { const wchar_t* key; const wchar_t* label; QString argument; };
const Verb Verbs[] = {
    {L"PMPasteAsFile", L"Вставить как файл", ArgumentPasteAsFile},
    {L"PMMoveLastDownload", L"Переместить сюда последний файл", ArgumentMoveLastDownload}
};
const std::wstring Roots[]={L"Software\\Classes\\Directory\\Background\\shell\\",L"Software\\Classes\\Directory\\shell\\"};
std::wstring exePath(const QString& executable) {return QDir::toNativeSeparators(QFileInfo(executable).absoluteFilePath()).toStdWString();}
std::wstring command(const QString& executable, const Verb& verb) {
    return L"\""+exePath(executable)+L"\" "+verb.argument.toStdWString()+L" \"%V\"";
}
bool setString(const std::wstring& key,const wchar_t* name,const std::wstring& value,QString* error) {
    const LSTATUS status=RegSetKeyValueW(HKEY_CURRENT_USER,key.c_str(),name,REG_SZ,value.c_str(),DWORD((value.size()+1)*sizeof(wchar_t)));
    if(status!=ERROR_SUCCESS&&error)*error=QString::fromStdWString(key)+QStringLiteral(": Windows error %1").arg(status);
    return status==ERROR_SUCCESS;
}
}

bool registerMenu(const QString& executable,QString* error) {
    const auto icon=L"\""+exePath(executable)+L"\",0";
    bool ok=true;
    for(const auto& root:Roots) for (const auto& verb : Verbs) {
        const auto key=root+verb.key;
        ok=ok&&setString(key,nullptr,verb.label,error)
            &&setString(key,L"MUIVerb",verb.label,error)
            &&setString(key,L"Icon",icon,error)
            &&setString(key+L"\\command",nullptr,command(executable, verb),error);
    }
    if(!ok)unregisterMenu();
    return ok;
}

bool unregisterMenu(QString* error) {
    bool ok=true;
    for(const auto& root:Roots) for (const auto& verb : Verbs) {
        const auto key=root+verb.key;
        const LSTATUS status=RegDeleteTreeW(HKEY_CURRENT_USER,key.c_str());
        if(status==ERROR_SUCCESS)RegDeleteKeyW(HKEY_CURRENT_USER,key.c_str());
        ok=(status==ERROR_SUCCESS||status==ERROR_FILE_NOT_FOUND)&&ok;
    }
    if(!ok&&error)*error=QStringLiteral("Не удалось удалить пункт меню из реестра");
    return ok;
}

bool isRegistered(const QString& executable) {
    for(const auto& root:Roots) for (const auto& verb : Verbs) {
        const auto expected=QString::fromStdWString(command(executable, verb));
        wchar_t buffer[2048]{};DWORD bytes=sizeof(buffer);
        const auto key=root+verb.key+L"\\command";
        if(RegGetValueW(HKEY_CURRENT_USER,key.c_str(),nullptr,RRF_RT_REG_SZ,nullptr,buffer,&bytes)!=ERROR_SUCCESS)return false;
        if(QString::fromWCharArray(buffer).compare(expected,Qt::CaseInsensitive)!=0)return false;
    }
    return true;
}

static bool isPackageInstalledWithPrefix(const QString& prefix) {
    // Per-user package repository: one subkey per installed package full name.
    HKEY key=nullptr;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",0,KEY_READ,&key)!=ERROR_SUCCESS)return false;
    bool found=false;
    wchar_t name[512];
    for(DWORD index=0;!found;++index) {
        DWORD length=ARRAYSIZE(name);
        if(RegEnumKeyExW(key,index,name,&length,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS)break;
        found=QString::fromWCharArray(name,int(length)).startsWith(prefix,Qt::CaseInsensitive);
    }
    RegCloseKey(key);
    return found;
}
bool isPackageInstalled() { return isPackageInstalledWithPrefix(PackageName + "_"); }
bool isCurrentPackageInstalled() { return isPackageInstalledWithPrefix(PackageName + "_1.1.0.0_"); }
#else
bool isPackageInstalled(){return false;}
bool isCurrentPackageInstalled(){return false;}
#endif

namespace {
QString quoted(QString text) {return "'"+text.replace("'","''")+"'";}
QStringList powershell(const QString& script) {
    return {"-NoProfile","-NonInteractive","-Command","$ErrorActionPreference='Stop';"+script};
}
}
QStringList installPackageArguments(const QString& msix,const QString& appDirectory) {
    // Remove first: the same version with new content cannot be added over itself.
    return powershell(QStringLiteral("Get-AppxPackage -Name %1 | Remove-AppxPackage; Add-AppxPackage -Path %2 -ExternalLocation %3")
        .arg(quoted(PackageName),quoted(QDir::toNativeSeparators(msix)),quoted(QDir::toNativeSeparators(appDirectory))));
}
QStringList removePackageArguments() {
    return powershell(QStringLiteral("Get-AppxPackage -Name %1 | Remove-AppxPackage").arg(quoted(PackageName)));
}

#ifndef _WIN32
bool registerMenu(const QString&,QString* error){if(error)*error="Explorer integration is Windows-only";return false;}
bool unregisterMenu(QString*){return true;}
bool isRegistered(const QString&){return false;}
#endif
}
