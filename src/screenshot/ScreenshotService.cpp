#include "ScreenshotService.h"
#include "ScreenshotProtocol.h"
#include "app/ShortcutRegistry.h"
#include "app/WindowsAutostart.h"
#include "imageviewer/ViewerText.h"
#include "pixflow/capture/CaptureOverlayWidget.h"
#include "ScreenshotSettings.h"
#include "ScreenshotSettingsPanel.h"
#include "ScreenshotToast.h"
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalSocket>
#include <QMenu>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUuid>

namespace ScreenshotTool {
namespace {
const QString& CaptureCommandId=Settings::AreaCommandId;
const QString& ScreenCommandId=Settings::ScreenCommandId;
using ImageViewerApp::L;
}

ScreenshotService::ScreenshotService(QObject* parent):QObject(parent) {
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server,&QLocalServer::newConnection,this,[this] {
        while(auto* socket=m_server.nextPendingConnection()) {
            connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
            connect(socket,&QLocalSocket::readyRead,socket,[this,socket] {
                while(socket->canReadLine())handleCommand(socket->readLine().trimmed());
                if(socket->bytesAvailable()>4096)socket->abort();
            });
        }
    });
    connect(&m_bridge,&ImageViewerApp::PromptModifierBridgeClient::progress,this,[this](const QString& message){notify(message);});
    // Same catalog and stored bindings as PromptModifier2: right-click assignment works in the overlay too.
    UI::ShortcutRegistry::instance().install();
    createTray();
    registerHotkey();
}

ScreenshotService::~ScreenshotService() {
    delete m_overlay.data();
}

bool ScreenshotService::listen() {
    if(m_server.listen(serverName()))return true;
    qWarning("Screenshot tool channel is unavailable: %s",qPrintable(m_server.errorString()));
    return false;
}

void ScreenshotService::handleCommand(const QByteArray& command) {
    if(command==CommandCapture)startCapture();
    else if(command==CommandCaptureScreen)captureFullScreen();
    else if(command==CommandHubClosed)hubClosedByUser();
    else if(command==CommandReloadHotkeys)reloadHotkeys();
}

void ScreenshotService::createTray() {
    m_tray=new QSystemTrayIcon(QIcon(":/icons/icon.png"),this);
    auto* menu=new QMenu;
    connect(this,&QObject::destroyed,menu,&QObject::deleteLater);
    m_captureAction=menu->addAction(L("Area screenshot","Скриншот области"),this,&ScreenshotService::startCapture);
    m_screenAction=menu->addAction(L("Full screen screenshot","Скриншот полного экрана"),this,&ScreenshotService::captureFullScreen);
    menu->addAction(L("Screenshot settings…","Настройки скриншотов…"),this,&ScreenshotService::openSettings);
    menu->addSeparator();
    auto* autostart=menu->addAction(L("Launch at Windows startup","Запускать при старте Windows"));
    autostart->setCheckable(true);
    autostart->setChecked(WindowsAutostart::isEnabled(WindowsAutostart::ScreenshotEntry));
    connect(autostart,&QAction::toggled,this,[this,autostart](bool on) {
        const auto command=WindowsAutostart::command(QCoreApplication::applicationFilePath(),{ArgumentBackground});
        if(WindowsAutostart::setEnabled(WindowsAutostart::ScreenshotEntry,on,command))return;
        QSignalBlocker block(autostart);autostart->setChecked(!on);
        notify(L("Cannot change the Windows startup entry","Не удалось изменить автозапуск Windows"),true);
    });
    // The Run entry may change from PromptModifier2's settings while the tool runs.
    connect(menu,&QMenu::aboutToShow,autostart,[autostart] {
        QSignalBlocker block(autostart);
        autostart->setChecked(WindowsAutostart::isEnabled(WindowsAutostart::ScreenshotEntry));
    });
    menu->addSeparator();
    menu->addAction(L("Exit","Выход"),qApp,&QCoreApplication::quit);
    m_tray->setContextMenu(menu);
    connect(m_tray,&QSystemTrayIcon::activated,this,[this](QSystemTrayIcon::ActivationReason reason) {
        if(reason==QSystemTrayIcon::Trigger)startCapture();
    });
    m_tray->show();
}

void ScreenshotService::registerHotkey() {
    auto& registry=UI::ShortcutRegistry::instance();
    registry.add(CaptureCommandId,"Windows",L("Area screenshot","Скриншот области"),{QKeySequence("Ctrl+Print")},this,[this]{startCapture();},true);
    const auto* command=registry.command(CaptureCommandId);
    const auto badge=registry.badge(CaptureCommandId);
    m_captureAction->setText(L("Area screenshot","Скриншот области")+(badge.isEmpty()?QString():"\t"+badge));
    m_tray->setToolTip("PromptModifier Screenshot"+(badge.isEmpty()?QString():" ("+badge+")"));
    if(command&&!command->error.isEmpty())
        notify(L("Global hotkey %1 is unavailable: %2","Глобальная клавиша %1 недоступна: %2").arg(badge,command->error),true);
    registry.add(ScreenCommandId,"Windows",L("Full screen screenshot","Скриншот экрана"),{QKeySequence("Ctrl+Shift+Print")},this,[this]{captureFullScreen();},true);
    const auto* screen=registry.command(ScreenCommandId);
    const auto screenBadge=registry.badge(ScreenCommandId);
    m_screenAction->setText(L("Full screen screenshot","Скриншот полного экрана")+(screenBadge.isEmpty()?QString():"\t"+screenBadge));
    if(screen&&!screen->error.isEmpty())
        notify(L("Global hotkey %1 is unavailable: %2","Глобальная клавиша %1 недоступна: %2").arg(screenBadge,screen->error),true);
}

void ScreenshotService::reloadHotkeys() {
    // PromptModifier2 edits the shared bindings; re-read the ones this tool uses.
    auto& registry=UI::ShortcutRegistry::instance();
    QSettings settings("PromptModifier2","PromptModifierApp");
    const auto commands=registry.commands();
    for(const auto& command:commands) {
        if(command.id!=CaptureCommandId&&command.id!=ScreenCommandId&&!command.id.startsWith("capture."))continue;
        QList<QKeySequence> keys=command.defaults;
        const QString path="shortcuts/bindings/"+command.id;
        if(settings.contains(path)) {
            keys.clear();
            for(const auto& value:settings.value(path).toStringList()) {
                const QKeySequence key(value,QKeySequence::PortableText);
                if(!key.isEmpty())keys<<key;
            }
        }
        if(keys!=command.keys)registry.setKeys(command.id,keys);
    }
    registerHotkey();
}

void ScreenshotService::createOverlay() {
    using QuickCanvas::CaptureOverlayWidget;
    m_overlay=new CaptureOverlayWidget();
    m_overlay->setObjectName("screenshotToolCapture");
    m_overlay->setImageToTextEnabled(true);
    m_overlay->setSaveEnabled(true);
    m_overlay->setSettingsEnabled(true);
    // The mini Clipboard HUB is a PromptModifier2 window: it opens there, always on top of this overlay.
    m_overlay->setBuiltInTooltips(true);
    // The button is an on/off switch: show the HUB right next to the frame, or hide it again.
    connect(m_overlay,&CaptureOverlayWidget::clipboardHubRequested,this,[this] {
        m_hubShown=!m_hubShown;
        m_overlay->setHubChecked(m_hubShown);
        if(m_hubShown)placeHub();else hideHub();
    });
    // The HUB follows the panels: it vanishes while the frame moves and reappears at the new place.
    connect(m_overlay,&CaptureOverlayWidget::panelsHidden,this,[this]{if(m_hubShown)hideHub();});
    connect(m_overlay,&CaptureOverlayWidget::panelsPlaced,this,[this]{if(m_hubShown)placeHub();});
    // The HUB belongs to the capture: it goes away with the overlay.
    connect(m_overlay,&CaptureOverlayWidget::overlayHidden,this,[this] {
        const bool open=m_hubShown||m_hubRemoteVisible;
        m_hubShown=false;
        m_overlay->setHubChecked(false);
        if(open)hideHub();
    });
    connect(m_overlay,&CaptureOverlayWidget::settingsRequested,this,&ScreenshotService::openSettings);
    connect(m_overlay,&CaptureOverlayWidget::regionSaved,this,[this](const QImage& image) {
        const auto path=saveScreenshot(image,false);
        if(!path.isEmpty())notifySaved(L("Screenshot saved","Скриншот сохранён"),path);
    });
    connect(m_overlay,&CaptureOverlayWidget::regionCopied,this,[this](const QImage& image){saveScreenshot(image,true);});
    connect(m_overlay,&CaptureOverlayWidget::regionCaptured,this,[this](const QImage& image) {
        QApplication::clipboard()->setImage(image);
        const auto path=saveScreenshot(image,false);
        if(path.isEmpty())return;
        notifySaved(L("Screenshot saved and copied to the clipboard","Скриншот сохранён и скопирован в буфер обмена"),path);
        ImageBridge::Request request;request.target=ImageBridge::TargetImageViewer;request.files={path};
        sendToPromptModifier(request,[this](const auto& result) {
            if(!result.ok)notify(L("Screenshot saved, but not sent to the canvas: ","Скриншот сохранён, но не отправлен на холст: ")+result.error,true);
        });
    });
    connect(m_overlay,&CaptureOverlayWidget::clipboardHistoryRequested,this,[this](const QImage& image) {
        auto request=ImageBridge::commandRequest(ImageBridge::ActionClipboardHistory);
        request.files={saveTemporary(image)};
        if(request.files.first().isEmpty()){if(m_overlay)m_overlay->reportHistoryResult(false,L("Cannot write a temporary file","Не удалось записать временный файл"));return;}
        sendToPromptModifier(request,[this,file=request.files.first()](const auto& result) {
            if(!result.queued)QFile::remove(file);
            if(m_overlay)m_overlay->reportHistoryResult(result.ok,result.error);
            if(result.ok)notify(L("Saved to Clipboard history","Сохранено в историю Clipboard"));
        });
    });
    connect(m_overlay,&CaptureOverlayWidget::imageToTextRequested,this,[this](const QImage& image) {
        auto request=ImageBridge::commandRequest(ImageBridge::ActionImageToText);
        request.files={saveTemporary(image)};
        if(request.files.first().isEmpty())return notify(L("Cannot write a temporary file","Не удалось записать временный файл"),true);
        notify(L("Recognizing text in PromptModifier…","Распознаём текст в PromptModifier…"));
        sendToPromptModifier(request,[this,file=request.files.first()](const auto& result) {
            if(!result.queued)QFile::remove(file);
            if(!result.ok)notify(L("Text recognition failed: ","Не удалось распознать текст: ")+result.error,true);
            // The answer itself is reported by PromptModifier2 once the model replies.
            else notify(L("Image sent for recognition, waiting for the answer…","Изображение отправлено на распознавание, ждём ответ…"));
        });
    });
}

void ScreenshotService::startCapture() {
    if(m_capturing||(m_overlay&&m_overlay->isVisible()))return;
    if(!m_overlay)createOverlay();
    m_capturing=true;
    // Let the tray menu or the launching window disappear before the desktop is grabbed.
    QTimer::singleShot(200,this,[this] {
        m_capturing=false;
        if(m_overlay&&!m_overlay->isVisible())m_overlay->startCapture();
    });
}

void ScreenshotService::placeHub() {
    if(!m_overlay)return;
    const auto area=m_overlay->hubGeometry(QSize(420,540));
    if(m_hubRemoteVisible&&area==m_hubRemoteArea)return;
    m_hubRemoteVisible=true;m_hubRemoteArea=area;
    auto request=ImageBridge::commandRequest(ImageBridge::ActionCaptureHub);
    request.area=area;
    sendToPromptModifier(request,[this](const auto& result) {
        if(!result.ok)notify(L("Cannot open the Clipboard HUB: ","Не удалось открыть Clipboard HUB: ")+result.error,true);
    });
}

void ScreenshotService::hideHub() {
    if(!m_hubRemoteVisible)return;
    m_hubRemoteVisible=false;m_hubRemoteArea=QRect();
    sendToPromptModifier(ImageBridge::commandRequest(ImageBridge::ActionCaptureHubHide),{});
}

// The user closed the HUB window itself: the toggle goes back to "off".
void ScreenshotService::hubClosedByUser() {
    m_hubShown=false;m_hubRemoteVisible=false;m_hubRemoteArea=QRect();
    if(m_overlay)m_overlay->setHubChecked(false);
}

void ScreenshotService::captureFullScreen() {
    // Let the tray menu or the launching window disappear before the desktop is grabbed.
    QTimer::singleShot(200,this,[this] {
        const auto image=Settings::grabScreens();
        if(image.isNull())return notify(L("Cannot capture the screen","Не удалось снять экран"),true);
        const auto path=Settings::save(image);
        if(path.isEmpty())return notify(L("Cannot save the screenshot","Не удалось сохранить скриншот"),true);
        notifySaved(L("Full screen screenshot saved","Снимок экрана сохранён"),path);
    });
}

void ScreenshotService::openSettings() {
    if(m_settings){m_settings->show();m_settings->raise();m_settings->activateWindow();return;}
    m_settings=new ScreenshotSettingsWindow;
    m_settings->setAttribute(Qt::WA_DeleteOnClose);
    m_settings->show();m_settings->raise();m_settings->activateWindow();
}

QString ScreenshotService::saveScreenshot(const QImage& image,bool notifyUser) {
    const auto path=Settings::save(image);
    if(path.isEmpty()) {
        notify(L("Cannot save the screenshot. The image is in the clipboard.","Не удалось сохранить скриншот. Изображение скопировано в буфер обмена."),true);
        return {};
    }
    if(notifyUser)notifySaved(L("Screenshot saved and copied to the clipboard","Скриншот сохранён и скопирован в буфер обмена"),path);
    return path;
}

void ScreenshotService::notifySaved(const QString& message,const QString& path) {
    showSavedToast(message,path);
}

QString ScreenshotService::saveTemporary(const QImage& image) {
    const QString folder=QDir::temp().filePath("PromptModifierScreenshot");
    const QString path=QDir(folder).filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".png");
    QSaveFile file(path);
    if(image.isNull()||!QDir().mkpath(folder)||!file.open(QIODevice::WriteOnly)||!image.save(&file,"PNG")||!file.commit())return {};
    return path;
}

void ScreenshotService::sendToPromptModifier(const ImageBridge::Request& request,Done done) {
    m_outbox.enqueue({request,std::move(done)});
    sendNext();
}

void ScreenshotService::sendNext() {
    if(m_outbox.isEmpty()||m_bridge.busy())return;
    auto [request,done]=m_outbox.dequeue();
    m_bridge.send(request,[this,done=std::move(done)](const auto& result) {
        if(done)done(result);
        QTimer::singleShot(0,this,&ScreenshotService::sendNext);
    });
}

void ScreenshotService::notify(const QString& message,bool error) {
    if(m_tray)m_tray->showMessage("PromptModifier Screenshot",message,error?QSystemTrayIcon::Warning:QSystemTrayIcon::Information,error?6000:2500);
}
}
