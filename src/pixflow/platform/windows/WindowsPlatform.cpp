#include "WindowsPlatform.h"
#include <QCoreApplication>
#include <dwmapi.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWCP_ROUND 2
#endif

namespace QuickCanvas {

WindowsPlatform& WindowsPlatform::instance() {
    static WindowsPlatform s_instance;
    return s_instance;
}

void WindowsPlatform::initialize() {
    if (!m_initialized) {
        if (QCoreApplication::instance()) {
            QCoreApplication::instance()->installNativeEventFilter(this);
        }
        m_initialized = true;
    }
}

void WindowsPlatform::shutdown() {
    unregisterAllHotkeys();
    if (m_initialized) {
        if (QCoreApplication::instance()) {
            QCoreApplication::instance()->removeNativeEventFilter(this);
        }
        m_initialized = false;
    }
}

void WindowsPlatform::applyDarkTitleBar(HWND hwnd) {
    if (!hwnd) return;
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));

    DWORD cornerPref = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
}

void WindowsPlatform::setClickThrough(HWND hwnd, bool enable) {
    if (!hwnd) return;
    LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (enable) {
        exStyle |= WS_EX_TRANSPARENT | WS_EX_LAYERED;
    } else {
        exStyle &= ~(WS_EX_TRANSPARENT);
    }
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle);
}

bool WindowsPlatform::registerHotkey(int id, UINT modifiers, UINT vk, const QString& name, std::function<void()> callback) {
    initialize();

    // Try registering hotkey
    if (RegisterHotKey(NULL, id, modifiers | MOD_NOREPEAT, vk)) {
        m_hotkeys.push_back({ id, modifiers, vk, name, callback });
        return true;
    }
    return false;
}

void WindowsPlatform::unregisterHotkey(int id) {
    UnregisterHotKey(NULL, id);
    std::erase_if(m_hotkeys, [id](const HotkeyAction& a) { return a.id == id; });
}

void WindowsPlatform::unregisterAllHotkeys() {
    for (const auto& action : m_hotkeys) {
        UnregisterHotKey(NULL, action.id);
    }
    m_hotkeys.clear();
}

bool WindowsPlatform::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) {
    Q_UNUSED(eventType);
    Q_UNUSED(result);

    MSG* msg = static_cast<MSG*>(message);
    if (msg->message == WM_HOTKEY) {
        int id = static_cast<int>(msg->wParam);
        for (const auto& action : m_hotkeys) {
            if (action.id == id && action.callback) {
                action.callback();
                emit hotkeyTriggered(id);
                return true;
            }
        }
    }
    return false;
}

} // namespace QuickCanvas
