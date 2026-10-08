#pragma once

#include <QObject>
#include <QWidget>
#include <QAbstractNativeEventFilter>
#include <windows.h>
#include <vector>
#include <functional>

namespace QuickCanvas {

struct HotkeyAction {
    int id;
    UINT modifiers;
    UINT vk;
    QString name;
    std::function<void()> callback;
};

class WindowsPlatform : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT

public:
    static WindowsPlatform& instance();

    void initialize();
    void shutdown();

    // Windows 11 Styling
    static void applyDarkTitleBar(HWND hwnd);
    static void setClickThrough(HWND hwnd, bool enable);

    // Global Hotkeys
    bool registerHotkey(int id, UINT modifiers, UINT vk, const QString& name, std::function<void()> callback);
    void unregisterHotkey(int id);
    void unregisterAllHotkeys();

    // Native Event Filter for global hotkeys
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

signals:
    void hotkeyTriggered(int id);

private:
    WindowsPlatform() = default;
    ~WindowsPlatform() override = default;

    std::vector<HotkeyAction> m_hotkeys;
    bool m_initialized{false};
};

} // namespace QuickCanvas
