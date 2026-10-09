#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <QWidget>
#include <QVariant>
#ifdef _WIN32
#include <windows.h>
#endif
namespace UI::WindowPin {
inline bool enabled(const QWidget* window) {return window->property("nativeWindowPinned").toBool();}
inline bool apply(QWidget* window,bool pinned) {
#ifdef _WIN32
    // Change only native z-order: Qt window flags would hide/recreate the HWND.
    if(!SetWindowPos(reinterpret_cast<HWND>(window->winId()),pinned?HWND_TOPMOST:HWND_NOTOPMOST,
                     0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER))return false;
#else
    const bool visible=window->isVisible();
    window->setWindowFlag(Qt::WindowStaysOnTopHint,pinned);
    if(visible)window->show();
#endif
    window->setProperty("nativeWindowPinned",pinned);return true;
}
}
