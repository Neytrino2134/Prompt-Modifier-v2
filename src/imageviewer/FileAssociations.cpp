#include "FileAssociations.h"
#include "FolderImageList.h"
#include <QDir>
#include <QFileInfo>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#endif

namespace ImageViewerApp::FileAssociations {
#ifdef _WIN32
namespace {
const std::wstring Classes=L"Software\\Classes\\";
const std::wstring CapabilitiesRoot=L"Software\\PromptModifier\\ImageViewer";
const std::wstring Capabilities=CapabilitiesRoot+L"\\Capabilities";
const std::wstring ExecutableName=L"PromptModifierImageViewer.exe";

std::wstring wide(const QString& text) {return text.toStdWString();}
QString systemMessage(LSTATUS status) {
    wchar_t* buffer=nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,DWORD(status),0,reinterpret_cast<LPWSTR>(&buffer),0,nullptr);
    const auto message=buffer?QString::fromWCharArray(buffer).trimmed():QString("Windows error %1").arg(status);
    LocalFree(buffer);return message;
}
bool setValue(const std::wstring& key,const wchar_t* name,DWORD type,const std::wstring& value,QString* error) {
    const auto* data=type==REG_NONE?nullptr:value.c_str();
    const DWORD bytes=type==REG_NONE?0:DWORD((value.size()+1)*sizeof(wchar_t));
    const LSTATUS status=RegSetKeyValueW(HKEY_CURRENT_USER,key.c_str(),name,type,data,bytes);
    if(status!=ERROR_SUCCESS&&error)*error=QString::fromStdWString(key)+": "+systemMessage(status);
    return status==ERROR_SUCCESS;
}
bool setString(const std::wstring& key,const wchar_t* name,const std::wstring& value,QString* error) {return setValue(key,name,REG_SZ,value,error);}
bool deleteTree(const std::wstring& key) {
    const LSTATUS status=RegDeleteTreeW(HKEY_CURRENT_USER,key.c_str());
    if(status==ERROR_SUCCESS)RegDeleteKeyW(HKEY_CURRENT_USER,key.c_str());
    return status==ERROR_SUCCESS||status==ERROR_FILE_NOT_FOUND;
}
bool deleteValue(const std::wstring& key,const wchar_t* name) {
    const LSTATUS status=RegDeleteKeyValueW(HKEY_CURRENT_USER,key.c_str(),name);
    return status==ERROR_SUCCESS||status==ERROR_FILE_NOT_FOUND;
}
QStringList registeredExtensions() {
    QStringList result;
    for(const auto& extension:associatedExtensions())if(isSupportedImage("probe."+extension))result<<extension;
    return result;
}
// File type per extension: {ProgId suffix, icon resource id in the exe, Explorer "Type" name}.
struct TypeIcon {std::wstring suffix;int resource;std::wstring name;};
TypeIcon typeIcon(const QString& extension) {
    if(extension=="png")return {L".png",101,L"PNG Image"};
    if(extension=="jpg"||extension=="jpe"||extension=="jfif")return {L".jpg",102,L"JPEG Image"};
    if(extension=="jpeg")return {L".jpeg",103,L"JPEG Image"};
    if(extension=="bmp"||extension=="dib")return {L".bmp",104,L"BMP Image"};
    if(extension=="gif")return {L".gif",105,L"GIF Image"};
    if(extension=="tif"||extension=="tiff")return {L".tiff",106,L"TIFF Image"};
    // The other formats share the generic icon but get a ProgId of their own, so each shows its own type name.
    return {L"."+wide(extension),107,wide(extension.toUpper())+L" Image"};
}
std::wstring openCommand(const QString& executable) {return L"\""+wide(QDir::toNativeSeparators(executable))+L"\" \"%1\"";}
}

bool registerViewer(const QString& executable,QString* error) {
    const auto exe=wide(QDir::toNativeSeparators(QFileInfo(executable).absoluteFilePath()));
    const auto command=openCommand(QFileInfo(executable).absoluteFilePath());
    const auto icon=L"\""+exe+L"\",0";
    const auto application=Classes+L"Applications\\"+ExecutableName;
    const auto writeProgId=[&](const std::wstring& suffix,int resource,const std::wstring& name) {
        const auto progId=Classes+ProgId+suffix;
        const auto typeIconPath=L"\""+exe+L"\",-"+std::to_wstring(resource);
        return setString(progId,nullptr,name,error)
            &&setString(progId,L"FriendlyTypeName",name,error)
            &&setString(progId+L"\\DefaultIcon",nullptr,typeIconPath,error)
            &&setString(progId+L"\\shell\\open",L"FriendlyAppName",ApplicationName,error)
            &&setString(progId+L"\\shell\\open\\command",nullptr,command,error);
    };
    bool ok=writeProgId(L"",107,L"Image")
        &&setString(application,L"FriendlyAppName",ApplicationName,error)
        &&setString(application+L"\\DefaultIcon",nullptr,icon,error)
        &&setString(application+L"\\shell\\open\\command",nullptr,command,error)
        &&setString(Capabilities,L"ApplicationName",ApplicationName,error)
        &&setString(Capabilities,L"ApplicationDescription",L"Fast image viewer that sends pictures to the PromptModifier canvas",error)
        &&setString(Capabilities,L"ApplicationIcon",icon,error)
        &&setString(L"Software\\RegisteredApplications",ApplicationName,Capabilities,error);
    for(const auto& extension:registeredExtensions()) {
        if(!ok)break;
        const auto dotted=L"."+wide(extension);
        const auto type=typeIcon(extension);
        const auto typeProgId=std::wstring(ProgId)+type.suffix;
        ok=writeProgId(type.suffix,type.resource,type.name)
            &&setString(application+L"\\SupportedTypes",dotted.c_str(),L"",error)
            // An older registration offered the shared generic ProgId for this extension.
            &&deleteValue(Classes+dotted+L"\\OpenWithProgids",ProgId)
            &&setValue(Classes+dotted+L"\\OpenWithProgids",typeProgId.c_str(),REG_NONE,{},error)
            &&setString(Capabilities+L"\\FileAssociations",dotted.c_str(),typeProgId,error);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    return ok;
}

bool unregisterViewer(QString* error) {
    bool ok=deleteTree(Classes+ProgId)&&deleteTree(Classes+L"Applications\\"+ExecutableName)
        &&deleteTree(CapabilitiesRoot)&&deleteValue(L"Software\\RegisteredApplications",ApplicationName);
    for(const auto& extension:associatedExtensions()) {
        const auto suffix=typeIcon(extension).suffix;
        const auto typeProgId=std::wstring(ProgId)+suffix;
        ok=deleteTree(Classes+typeProgId)&&ok;
        ok=deleteValue(Classes+L"."+wide(extension)+L"\\OpenWithProgids",typeProgId.c_str())&&ok;
        ok=deleteValue(Classes+L"."+wide(extension)+L"\\OpenWithProgids",ProgId)&&ok;
    }
    RegDeleteKeyW(HKEY_CURRENT_USER,L"Software\\PromptModifier");  // only succeeds when empty
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    if(!ok&&error)*error="Some registry entries could not be removed";
    return ok;
}

bool isRegistered(const QString& executable) {
    wchar_t buffer[2048]{};DWORD bytes=sizeof(buffer);
    const auto key=Classes+ProgId+L"\\shell\\open\\command";
    if(RegGetValueW(HKEY_CURRENT_USER,key.c_str(),nullptr,RRF_RT_REG_SZ,nullptr,buffer,&bytes)!=ERROR_SUCCESS)return false;
    return QString::fromWCharArray(buffer).compare(QString::fromStdWString(openCommand(QFileInfo(executable).absoluteFilePath())),Qt::CaseInsensitive)==0;
}

void openDefaultAppsSettings() {
    ShellExecuteW(nullptr,L"open",L"ms-settings:defaultapps?registeredAppUser=PromptModifier%20Image%20Viewer",nullptr,nullptr,SW_SHOWNORMAL);
}
#else
bool registerViewer(const QString&,QString* error){if(error)*error="Explorer integration is Windows-only";return false;}
bool unregisterViewer(QString*){return true;}
bool isRegistered(const QString&){return false;}
void openDefaultAppsSettings(){}
#endif
}
