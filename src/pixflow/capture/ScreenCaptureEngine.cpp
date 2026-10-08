#include "ScreenCaptureEngine.h"
#include <QPainter>
#include <QtMath>

namespace QuickCanvas {

QImage ScreenCaptureEngine::captureVirtualScreen(QRect* outVirtualGeometry) {
    const auto screens = QGuiApplication::screens();
    if (screens.isEmpty()) return QImage();

    // Compute bounding rect of all screens
    QRect virtualGeometry;
    for (QScreen* screen : screens) {
        virtualGeometry = virtualGeometry.united(screen->geometry());
    }

    if (outVirtualGeometry) {
        *outVirtualGeometry = virtualGeometry;
    }

    qreal captureScale = 1.0;
    for (QScreen* screen : screens) captureScale = qMax(captureScale, screen->devicePixelRatio());
    QImage fullImage(QSize(qCeil(virtualGeometry.width() * captureScale), qCeil(virtualGeometry.height() * captureScale)), QImage::Format_ARGB32_Premultiplied);
    fullImage.setDevicePixelRatio(captureScale);
    fullImage.fill(Qt::black);

    QPainter painter(&fullImage);
    for (QScreen* screen : screens) {
        QRect screenGeo = screen->geometry();
        QPixmap screenPix = screen->grabWindow(0);
        painter.drawPixmap(QRectF(screenGeo.translated(-virtualGeometry.topLeft())), screenPix, QRectF(screenPix.rect()));
    }
    painter.end();

    return fullImage;
}

QImage ScreenCaptureEngine::capturePrimaryScreen() {
    QScreen* primary = QGuiApplication::primaryScreen();
    if (!primary) return QImage();
    return primary->grabWindow(0).toImage();
}

QImage ScreenCaptureEngine::captureWindow(HWND hwnd) {
    if (!hwnd) return QImage();

    RECT rc;
    GetWindowRect(hwnd, &rc);
    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;

    if (width <= 0 || height <= 0) return QImage();

    HDC hdcScreen = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hbm = CreateCompatibleBitmap(hdcScreen, width, height);
    SelectObject(hdcMem, hbm);

    PrintWindow(hwnd, hdcMem, PW_RENDERFULLCONTENT);

    BITMAPINFOHEADER bi;
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = width;
    bi.biHeight = -height;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = 0;
    bi.biXPelsPerMeter = 0;
    bi.biYPelsPerMeter = 0;
    bi.biClrUsed = 0;
    bi.biClrImportant = 0;

    QImage img(width, height, QImage::Format_ARGB32_Premultiplied);
    GetDIBits(hdcMem, hbm, 0, height, img.bits(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);

    DeleteObject(hbm);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdcScreen);

    return img;
}

QImage ScreenCaptureEngine::captureRect(const QRect& rect) {
    if (rect.isEmpty()) return QImage();
    QRect virtualGeo;
    QImage full = captureVirtualScreen(&virtualGeo);
    if (full.isNull()) return QImage();

    QRect relativeRect = rect.translated(-virtualGeo.topLeft());
    const qreal scale = full.devicePixelRatio();
    QRect pixels(qRound(relativeRect.x() * scale), qRound(relativeRect.y() * scale),
                 qRound(relativeRect.width() * scale), qRound(relativeRect.height() * scale));
    QImage result = full.copy(pixels.intersected(full.rect()));
    result.setDevicePixelRatio(1.0);
    return result;
}

} // namespace QuickCanvas
