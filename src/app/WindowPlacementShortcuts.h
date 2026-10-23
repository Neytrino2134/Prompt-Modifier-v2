#pragma once
#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <functional>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace UI {
// Register only while this window is active; other apps retain Windows Snap.
class WindowPlacementShortcuts final : public QObject, public QAbstractNativeEventFilter {
public:
    WindowPlacementShortcuts(QWidget* owner,std::function<void(int)> action)
        : QObject(owner),m_window(owner),m_action(std::move(action)) {
        owner->installEventFilter(this);
        qApp->installNativeEventFilter(this);
        QTimer::singleShot(0,this,[this]{refresh();});
    }
    ~WindowPlacementShortcuts() override {
        qApp->removeNativeEventFilter(this);
        release();
    }
protected:
    bool eventFilter(QObject*,QEvent* event) override {
        switch(event->type()) {
        case QEvent::WindowDeactivate:case QEvent::Hide:release();break;
        case QEvent::WindowActivate:case QEvent::Show:case QEvent::WindowStateChange:
            QTimer::singleShot(0,this,[this]{refresh();});break;
        default:break;
        }
        return false;
    }
    bool nativeEventFilter(const QByteArray&,void* message,qintptr* result) override {
#ifdef _WIN32
        const auto* msg=static_cast<MSG*>(message);
        if(msg->message==WM_HOTKEY && msg->hwnd==m_handle &&
           (((m_left||m_hook)&&msg->wParam==LeftId)||((m_right||m_hook)&&msg->wParam==RightId))) {
            const int direction=msg->wParam==LeftId?-1:1;
            QTimer::singleShot(0,this,[this,direction]{
                if(m_window&&m_window->isActiveWindow())m_action(direction);
            });
            *result=0;return true;
        }
#endif
        return false;
    }
private:
    void release() {
#ifdef _WIN32
        if(m_hook)UnhookWindowsHookEx(m_hook);
        m_hook=nullptr;
        if(s_active==this)s_active=nullptr;
        m_held[0]=m_held[1]=false;
        if(m_left)UnregisterHotKey(m_handle,LeftId);
        if(m_right)UnregisterHotKey(m_handle,RightId);
        if(m_handle)RemovePropW(m_handle,L"PromptModifier2.WindowPlacementHotkeys");
        m_handle=nullptr;m_left=m_right=false;
#endif
    }
    void refresh() {
        release();
#ifdef _WIN32
        if(!m_window||!m_window->isVisible()||m_window->isMinimized()||!m_window->isActiveWindow())return;
        m_handle=reinterpret_cast<HWND>(m_window->winId());
        m_left=RegisterHotKey(m_handle,LeftId,MOD_WIN|MOD_NOREPEAT,VK_LEFT);
        m_right=RegisterHotKey(m_handle,RightId,MOD_WIN|MOD_NOREPEAT,VK_RIGHT);
        // Windows reserves Snap keys on some hosts. Keep the fallback scoped to
        // this active window and independent of MainWindow's object layout.
        if(!m_left||!m_right) {
            s_active=this;
            m_hook=SetWindowsHookExW(WH_KEYBOARD_LL,keyboardHook,GetModuleHandleW(nullptr),0);
            if(!m_hook)s_active=nullptr;
        }
        const int available=((m_left||m_hook)?1:0)|((m_right||m_hook)?2:0);
        SetPropW(m_handle,L"PromptModifier2.WindowPlacementHotkeys",reinterpret_cast<HANDLE>(INT_PTR(available)));
        m_window->setProperty("windowPlacementHotkeysAvailable",available==3);
#endif
    }
    QPointer<QWidget> m_window;
    std::function<void(int)> m_action;
#ifdef _WIN32
    static LRESULT CALLBACK keyboardHook(int code,WPARAM message,LPARAM data) {
        auto* self=s_active;
        if(code==HC_ACTION && self) {
            const auto* key=reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
            if(!(key->flags&LLKHF_INJECTED)&&(key->vkCode==VK_LEFT||key->vkCode==VK_RIGHT)) {
                const int index=key->vkCode==VK_LEFT?0:1;
                if((message==WM_KEYUP||message==WM_SYSKEYUP)&&self->m_held[index]) {
                    self->m_held[index]=false;return 1;
                }
                const bool registered=index==0?self->m_left:self->m_right;
                if(!registered&&(message==WM_KEYDOWN||message==WM_SYSKEYDOWN)&&
                   GetForegroundWindow()==self->m_handle&&
                   ((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000)&&
                   !(GetAsyncKeyState(VK_CONTROL)&0x8000)&&!(GetAsyncKeyState(VK_MENU)&0x8000)&&
                   !(GetAsyncKeyState(VK_SHIFT)&0x8000)) {
                    if(!self->m_held[index]) {
                        self->m_held[index]=true;
                        INPUT inputs[2]={};inputs[0].type=inputs[1].type=INPUT_KEYBOARD;
                        inputs[0].ki.wVk=inputs[1].ki.wVk=VK_NONAME;
                        inputs[1].ki.dwFlags=KEYEVENTF_KEYUP;
                        SendInput(2,inputs,sizeof(INPUT));
                        PostMessageW(self->m_handle,WM_HOTKEY,index==0?LeftId:RightId,0);
                    }
                    return 1;
                }
            }
        }
        return CallNextHookEx(nullptr,code,message,data);
    }
    inline static WindowPlacementShortcuts* s_active=nullptr;
    HHOOK m_hook=nullptr;
    bool m_held[2]={false,false};
    static constexpr int LeftId=0x5050,RightId=0x5051;
    HWND m_handle=nullptr;
    bool m_left=false,m_right=false;
#endif
};
}
