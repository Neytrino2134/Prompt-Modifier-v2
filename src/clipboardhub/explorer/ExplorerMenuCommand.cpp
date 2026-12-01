// "Вставить как файл" for the Windows 11 Explorer context menu.
// IExplorerCommand handler declared by the sparse package (packaging/explorer-menu/AppxManifest.xml).
// Plain Win32 + WRL, no Qt: Explorer loads it through a COM surrogate on every right click.
// It only decides whether to show the item and starts PromptModifierClipboardHub.exe --paste-as-file,
// which lives next to this DLL and does the real work (src/clipboardhub/PasteAsFile.cpp).
#include <windows.h>
#include <shlobj.h>
#include <shobjidl_core.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <wrl/module.h>
#include <string>

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

namespace {
HMODULE g_module=nullptr;

std::wstring launcherPath() {
    wchar_t path[MAX_PATH*4]{};
    GetModuleFileNameW(g_module,path,ARRAYSIZE(path));
    PathRemoveFileSpecW(path);
    return std::wstring(path)+L"\\PromptModifierClipboardHub.exe";
}

// Same order as PasteAsFile.cpp: copied files belong to the regular "Paste", anything
// it can save (image, text, HTML) shows the item. Synthesized formats count too.
bool clipboardHasSavableContent() {
    if(IsClipboardFormatAvailable(CF_HDROP))return false;
    static const UINT png=RegisterClipboardFormatW(L"PNG");
    static const UINT html=RegisterClipboardFormatW(L"HTML Format");
    return IsClipboardFormatAvailable(CF_UNICODETEXT)||IsClipboardFormatAvailable(CF_DIBV5)
        ||IsClipboardFormatAvailable(CF_DIB)||(png&&IsClipboardFormatAvailable(png))||(html&&IsClipboardFormatAvailable(html));
}

std::wstring filesystemPath(IShellItem* item) {
    std::wstring result;
    PWSTR path=nullptr;
    if(item&&SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))&&path) {result=path;CoTaskMemFree(path);}
    return result;
}
}

template<class Command>
class FolderCommand
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>,IExplorerCommand,IObjectWithSite> {
public:
    IFACEMETHODIMP GetTitle(IShellItemArray*,LPWSTR* name) override {return SHStrDupW(Command::Title,name);}
    IFACEMETHODIMP GetIcon(IShellItemArray*,LPWSTR* icon) override {return SHStrDupW((launcherPath()+L",0").c_str(),icon);}
    IFACEMETHODIMP GetToolTip(IShellItemArray*,LPWSTR* tip) override {*tip=nullptr;return E_NOTIMPL;}
    IFACEMETHODIMP GetCanonicalName(GUID* guid) override {*guid=__uuidof(Command);return S_OK;}
    IFACEMETHODIMP GetState(IShellItemArray* items,BOOL,EXPCMDSTATE* state) override {
        DWORD count=0;
        if(items)items->GetCount(&count);
        *state=(count<=1&&(!Command::RequiresClipboard || clipboardHasSavableContent()))?ECS_ENABLED:ECS_HIDDEN;
        return S_OK;
    }
    IFACEMETHODIMP Invoke(IShellItemArray* items,IBindCtx*) override {
        std::wstring folder;
        ComPtr<IShellItem> item;
        if(items&&SUCCEEDED(items->GetItemAt(0,&item)))folder=filesystemPath(item.Get());
        if(folder.empty())folder=siteFolder();
        if(folder.empty())return E_FAIL;
        // "C:\" would end in \" and escape the closing quote.
        if(folder.back()==L'\\')folder+=L'\\';
        const auto exe=launcherPath();
        std::wstring command=L"\""+exe+L"\" "+Command::Argument+L" \""+folder+L"\"";
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process))
            return HRESULT_FROM_WIN32(GetLastError());
        // The tool selects the new file in Explorer and may show a notice; let it come to the front.
        AllowSetForegroundWindow(process.dwProcessId);
        CloseHandle(process.hThread);CloseHandle(process.hProcess);
        return S_OK;
    }
    IFACEMETHODIMP GetFlags(EXPCMDFLAGS* flags) override {*flags=ECF_DEFAULT;return S_OK;}
    IFACEMETHODIMP EnumSubCommands(IEnumExplorerCommand** commands) override {*commands=nullptr;return E_NOTIMPL;}

    IFACEMETHODIMP SetSite(IUnknown* site) override {m_site=site;return S_OK;}
    IFACEMETHODIMP GetSite(REFIID riid,void** result) override {return m_site?m_site.CopyTo(riid,result):E_FAIL;}

private:
    ComPtr<IUnknown> m_site;
    // Background clicks may come without items: ask the Explorer view for its folder.
    std::wstring siteFolder() const {
        ComPtr<IServiceProvider> provider;ComPtr<IShellBrowser> browser;ComPtr<IShellView> view;ComPtr<IFolderView> folderView;ComPtr<IShellItem> folder;
        if(!m_site||FAILED(m_site.As(&provider)))return {};
        if(FAILED(provider->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser))))return {};
        if(FAILED(browser->QueryActiveShellView(&view))||FAILED(view.As(&folderView)))return {};
        if(FAILED(folderView->GetFolder(IID_PPV_ARGS(&folder))))return {};
        return filesystemPath(folder.Get());
    }
};

class __declspec(uuid("02d2e5b6-8587-4d00-b681-ab769aad41b3")) PasteAsFileCommand final
    : public FolderCommand<PasteAsFileCommand> {
public:
    static constexpr auto Title = L"Вставить как файл";
    static constexpr auto Argument = L"--paste-as-file";
    static constexpr bool RequiresClipboard = true;
};

class __declspec(uuid("67c89522-d9fa-4c2a-b22a-cc7f4766d4cc")) MoveLastDownloadCommand final
    : public FolderCommand<MoveLastDownloadCommand> {
public:
    static constexpr auto Title = L"Переместить сюда последний файл";
    static constexpr auto Argument = L"--move-last-download";
    static constexpr bool RequiresClipboard = false;
};

CoCreatableClass(PasteAsFileCommand)
CoCreatableClass(MoveLastDownloadCommand)

STDAPI DllGetClassObject(REFCLSID clsid,REFIID riid,void** result) {
    return Microsoft::WRL::Module<Microsoft::WRL::InProc>::GetModule().GetClassObject(clsid,riid,result);
}
STDAPI DllCanUnloadNow() {
    return Microsoft::WRL::Module<Microsoft::WRL::InProc>::GetModule().Terminate()?S_OK:S_FALSE;
}
BOOL APIENTRY DllMain(HMODULE module,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH){g_module=module;DisableThreadLibraryCalls(module);}
    return TRUE;
}
