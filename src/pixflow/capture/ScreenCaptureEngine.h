#pragma once

#include <QImage>
#include <QPixmap>
#include <QRect>
#include <QGuiApplication>
#include <QScreen>
#include <windows.h>

namespace QuickCanvas {

class ScreenCaptureEngine {
public:
    static QImage captureVirtualScreen(QRect* outVirtualGeometry = nullptr);
    static QImage capturePrimaryScreen();
    static QImage captureWindow(HWND hwnd);
    static QImage captureRect(const QRect& rect);
};

} // namespace QuickCanvas
