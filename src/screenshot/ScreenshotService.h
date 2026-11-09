#pragma once
#include "imageviewer/PromptModifierBridgeClient.h"
#include <QImage>
#include <QLocalServer>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <functional>

#include <QDialog>
#include <QRect>
class QAction;
class QSystemTrayIcon;
namespace QuickCanvas {class CaptureOverlayWidget;}

namespace ScreenshotTool {
// Resident area-capture tool: owns the global capture hotkey, the tray icon and the
// capture overlay. "To canvas", "To clipboard history" and "Image to text" go to
// PromptModifier2 over its image bridge; PromptModifier2 starts on demand.
class ScreenshotService final:public QObject {
    Q_OBJECT
public:
    explicit ScreenshotService(QObject* parent=nullptr);
    ~ScreenshotService() override;
    bool listen();
    void startCapture();
    void reloadHotkeys();
    void captureFullScreen();
    void openSettings();

private:
    void notifySaved(const QString& message,const QString& path);
    void placeHub();
    void hideHub();
    void hubClosedByUser();
    void createTray();
    void registerHotkey();
    void createOverlay();
    void handleCommand(const QByteArray& command);
    QString saveScreenshot(const QImage& image,bool notify);
    QString saveTemporary(const QImage& image);
    using Done=ImageViewerApp::PromptModifierBridgeClient::Done;
    void sendToPromptModifier(const ImageBridge::Request& request,Done done);
    void sendNext();
    void notify(const QString& message,bool error=false);

    QLocalServer m_server;
    QSystemTrayIcon* m_tray{};
    QAction* m_captureAction{};
    QAction* m_screenAction{};
    QPointer<QDialog> m_settings;
    QPointer<QuickCanvas::CaptureOverlayWidget> m_overlay;
    ImageViewerApp::PromptModifierBridgeClient m_bridge;
    QQueue<QPair<ImageBridge::Request,Done>> m_outbox;
    bool m_capturing=false;
    bool m_hubShown=false;          // toggle state in the overlay
    bool m_hubRemoteVisible=false;  // the HUB window is up in PromptModifier2
    QRect m_hubRemoteArea;
};
}
