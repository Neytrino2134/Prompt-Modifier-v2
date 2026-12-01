#include "ExplorerMoveHotkey.h"
#include <QtSystemDetection>

#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QDir>
#include <QTimer>
#include <iterator>

// IShellWindows needs the automation declarations excluded by the lean SDK headers.
#undef WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <exdisp.h>
#include <shlguid.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace ClipboardHubTool {
namespace {
using Microsoft::WRL::ComPtr;
constexpr int HotkeyId = 0x5320;

QString windowClass(HWND window) {
    wchar_t name[128]{};
    const auto length = GetClassNameW(window, name, int(std::size(name)));
    return QString::fromWCharArray(name, length);
}

struct ExplorerFocus {
    HWND frame{}, pane{};
};

ExplorerFocus focusedFilePane() {
    const auto active = GetForegroundWindow();
    const auto category = windowClass(active);
    if (category != "CabinetWClass" && category != "ExploreWClass") return {};
    GUITHREADINFO gui{sizeof(gui)};
    if (!GetGUIThreadInfo(0, &gui) || !gui.hwndFocus || gui.hwndCaret) return {};
    for (auto window = gui.hwndFocus; window && window != active; window = GetParent(window)) {
        const auto type = windowClass(window);
        if (type == "Edit" || type.startsWith("RichEdit", Qt::CaseInsensitive)) return {};
        if (type == "SHELLDLL_DefView") return {active, window};
    }
    return {};
}

QString activeDirectory(ExplorerFocus focus) {
    if (!focus.pane) return {};
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&windows)))) return {};
    long count = 0;
    if (FAILED(windows->get_Count(&count))) return {};
    for (long i = 0; i < count; ++i) {
        VARIANT index{};
        index.vt = VT_I4;
        index.lVal = i;
        ComPtr<IDispatch> dispatch;
        ComPtr<IServiceProvider> provider;
        ComPtr<IShellBrowser> browser;
        ComPtr<IShellView> view;
        ComPtr<IFolderView> folderView;
        ComPtr<IShellItem> item;
        HWND viewWindow = nullptr;
        if (FAILED(windows->Item(index, &dispatch)) || !dispatch ||
            FAILED(dispatch.As(&provider)) ||
            FAILED(provider->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) ||
            FAILED(browser->QueryActiveShellView(&view)) || !view ||
            FAILED(view->GetWindow(&viewWindow)) || !viewWindow ||
            GetAncestor(viewWindow, GA_ROOT) != focus.frame ||
            (viewWindow != focus.pane && !IsChild(viewWindow, focus.pane)) ||
            FAILED(view.As(&folderView)) || FAILED(folderView->GetFolder(IID_PPV_ARGS(&item)))) continue;
        PWSTR path = nullptr;
        if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) || !path) continue;
        const auto folder = QDir::fromNativeSeparators(QString::fromWCharArray(path));
        CoTaskMemFree(path);
        return folder;
    }
    return {};
}

class ExplorerMoveHotkey final : public QObject, public QAbstractNativeEventFilter {
public:
    ExplorerMoveHotkey(QObject* owner, std::function<void(const QString&)> move)
        : QObject(owner), m_move(std::move(move)) {
        s_instance = this;
        QCoreApplication::instance()->installNativeEventFilter(this);
        m_foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
            nullptr, eventChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
        m_focus = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS,
            nullptr, eventChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
        m_retry.setInterval(500);
        connect(&m_retry, &QTimer::timeout, this, [this] { sync(); });
        m_retry.start();
        sync();
    }

    ~ExplorerMoveHotkey() override {
        s_instance = nullptr;
        if (m_focus) UnhookWinEvent(m_focus);
        if (m_foreground) UnhookWinEvent(m_foreground);
        if (m_registered) UnregisterHotKey(nullptr, HotkeyId);
        if (QCoreApplication::instance()) QCoreApplication::instance()->removeNativeEventFilter(this);
    }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override {
        const auto* msg = static_cast<const MSG*>(message);
        if (msg->message != WM_HOTKEY || msg->wParam != HotkeyId) return false;
        const auto focus = focusedFilePane();
        if (!focus.pane) return true;
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const auto folder = activeDirectory(focus);
        if (SUCCEEDED(initialized)) CoUninitialize();
        if (focusedFilePane().pane != focus.pane) return true;
        m_move(folder);
        return true;
    }

private:
    void sync() {
        const bool wantsHotkey = focusedFilePane().pane != nullptr;
        if (wantsHotkey == m_registered) return;
        if (wantsHotkey) m_registered = RegisterHotKey(nullptr, HotkeyId, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'V');
        else {
            UnregisterHotKey(nullptr, HotkeyId);
            m_registered = false;
        }
    }

    static void CALLBACK eventChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
        if (s_instance) s_instance->sync();
    }

    inline static ExplorerMoveHotkey* s_instance{};
    std::function<void(const QString&)> m_move;
    HWINEVENTHOOK m_foreground{}, m_focus{};
    QTimer m_retry;
    bool m_registered{};
};
}

void installExplorerMoveHotkey(QObject* owner, std::function<void(const QString&)> move) {
    new ExplorerMoveHotkey(owner, std::move(move));
}
}
#else
namespace ClipboardHubTool {
void installExplorerMoveHotkey(QObject*, std::function<void(const QString&)>) {}
}
#endif
