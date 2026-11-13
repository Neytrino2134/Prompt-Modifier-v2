#include "ExplorerSortOrder.h"
#include <QDir>
#ifdef _WIN32
// exdisp.h (IShellWindows) needs the OLE automation headers that WIN32_LEAN_AND_MEAN leaves out.
#undef WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <exdisp.h>
#include <shlguid.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <iterator>
// propkey.h only declares PKEY_* unless INITGUID is on; propkeydef.h re-evaluates it on every inclusion.
#include <initguid.h>
#include <propkey.h>
#endif

namespace ImageViewerApp {
#ifdef _WIN32
namespace {
using Microsoft::WRL::ComPtr;

std::optional<SortField> fieldFor(const PROPERTYKEY& key) {
    for(const auto& name:{PKEY_ItemNameDisplay,PKEY_ItemNameDisplayWithoutExtension,PKEY_FileName,PKEY_ItemNameSortOverride})
        if(IsEqualPropertyKey(key,name))return SortField::Name;
    // "Date" in picture folders is System.ItemDate; the viewer orders all of them by the modification time.
    for(const auto& date:{PKEY_DateModified,PKEY_ItemDate,PKEY_DateCreated,PKEY_Photo_DateTaken,PKEY_DateAccessed})
        if(IsEqualPropertyKey(key,date))return SortField::Date;
    for(const auto& type:{PKEY_ItemTypeText,PKEY_ItemType,PKEY_FileExtension})
        if(IsEqualPropertyKey(key,type))return SortField::Type;
    return std::nullopt;
}

QString folderPath(IFolderView2* view) {
    ComPtr<IPersistFolder2> persist;
    if(FAILED(view->GetFolder(IID_PPV_ARGS(&persist))))return {};
    PIDLIST_ABSOLUTE pidl=nullptr;
    if(FAILED(persist->GetCurFolder(&pidl))||!pidl)return {};
    wchar_t buffer[32768]{};
    const bool ok=SHGetPathFromIDListEx(pidl,buffer,DWORD(std::size(buffer)),GPFIDL_DEFAULT);
    CoTaskMemFree(pidl);
    return ok?QDir::cleanPath(QDir::fromNativeSeparators(QString::fromWCharArray(buffer))):QString();
}

std::optional<SortOrder> queryShellWindows(const QString& wanted) {
    ComPtr<IShellWindows> windows;
    if(FAILED(CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&windows))))return std::nullopt;
    long count=0;
    if(FAILED(windows->get_Count(&count)))return std::nullopt;
    const HWND foreground=GetForegroundWindow();
    std::optional<SortOrder> first;
    for(long i=0;i<count;++i) {
        VARIANT index;VariantInit(&index);index.vt=VT_I4;index.lVal=i;
        ComPtr<IDispatch> dispatch;
        if(FAILED(windows->Item(index,&dispatch))||!dispatch)continue;
        ComPtr<IServiceProvider> provider;
        ComPtr<IShellBrowser> browser;
        ComPtr<IShellView> view;
        ComPtr<IFolderView2> folderView;
        if(FAILED(dispatch.As(&provider))||FAILED(provider->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser))))continue;
        if(FAILED(browser->QueryActiveShellView(&view))||!view||FAILED(view.As(&folderView)))continue;
        if(folderPath(folderView.Get()).compare(wanted,Qt::CaseInsensitive)!=0)continue;
        int columns=0;
        SORTCOLUMN column{};
        if(FAILED(folderView->GetSortColumnCount(&columns))||columns<1||FAILED(folderView->GetSortColumns(&column,1)))continue;
        const auto field=fieldFor(column.propkey);
        if(!field)continue;
        const SortOrder order{*field,column.direction==SORT_DESCENDING};
        HWND window=nullptr;
        if(SUCCEEDED(browser->GetWindow(&window))&&window&&GetAncestor(window,GA_ROOT)==foreground)return order;
        if(!first)first=order;
    }
    return first;
}
}

std::optional<SortOrder> explorerSortOrder(const QString& folder) {
    const auto wanted=QDir::cleanPath(QDir::fromNativeSeparators(folder));
    if(wanted.isEmpty())return std::nullopt;
    const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    const auto order=queryShellWindows(wanted);
    if(SUCCEEDED(init))CoUninitialize();
    return order;
}
#else
std::optional<SortOrder> explorerSortOrder(const QString&) {return std::nullopt;}
#endif
}
