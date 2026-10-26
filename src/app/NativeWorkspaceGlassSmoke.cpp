#include "GenerationPanels.h"
#include "PromptLibraryPanel.h"
#include "DictationDialog.h"
#include "canvas/TextInputLayout.h"
#include <QTemporaryDir>
#include "ClipboardHub.h"
#include "GenerationOptionPanel.h"
#include "services/ModelCatalog.h"
#include <QTreeWidget>
#include <QKeySequenceEdit>
#include <QElapsedTimer>
#include <iostream>
#include "../services/ClipboardHistory.h"
#include <QListWidget>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "HeaderActionRow.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
#include "NotificationCenter.h"
#include "ImageEditorModal.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "../canvas/ImageEditorLayout.h"
#include "../canvas/ImageOutputLayout.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "PromptLibraryDialog.h"
#include <QEventLoop>
#include <QTimer>
#include <QScrollBar>
#include <QSettings>
#include <QStyleOptionButton>
#include "rendering/NodeAppearance.h"
#include <QSlider>
#include <cmath>
#include "TaskQueueModal.h"
#include "StatisticsModal.h"
#include "WelcomeScreenDialog.h"
#include "ImageViewerModal.h"
#include "HelpModal.h"
#include "../commands/EntityCommands.h"
#include "../services/GraphExecutionEngine.h"
#include "../services/ImageRecipeRestore.h"
#include "../services/BatchImageService.h"
#include "../serialization/SceneSerializer.h"
#include "../canvas/NodeFactory.h"

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QScopeGuard>
#include "../pixflow/capture/CaptureOverlayWidget.h"
#include <QStyleFactory>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <QKeyEvent>
#include <QGraphicsDropShadowEffect>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace App {

bool MainWindow::verifyNativeGlass(QString *error) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    auto settleFrames = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    m_canvasWidget->setGlassEnabled(true);
    settleFrames(600);
    // A moved popup must acquire the crop for its new position on its FIRST
    // paint, without waiting for a timer. Compare it with the actual GPU frame.
    const bool savedShimmer = UI::GlassAppearance::shimmerEnabled;
    const auto restoreShimmer = qScopeGuard([savedShimmer] { UI::GlassAppearance::shimmerEnabled = savedShimmer; });
    UI::GlassAppearance::shimmerEnabled = false;
    const auto findGlass = [](QWidget* surface) -> UI::GlassSurfaceEffect* {
        for (auto* child : surface->children())
            if (auto* effect = dynamic_cast<UI::GlassSurfaceEffect*>(child)) return effect;
        return nullptr;
    };
    const auto matchesFrame = [&](QWidget* surface) {
        surface->grab();
        auto* effect = findGlass(surface);
        if (!effect || !effect->hasBackdrop()) return false;
        const auto firstPaintBackdrop = effect->backdropImage();
        const auto frame = m_canvasWidget->captureGpuFrame();
        const QPoint origin = m_canvasWidget->mapFromGlobal(surface->mapToGlobal(QPoint()));
        return firstPaintBackdrop.convertToFormat(QImage::Format_ARGB32) ==
               frame.copy(QRect(origin, surface->size())).convertToFormat(QImage::Format_ARGB32);
    };
    for (bool plain : {false, true}) {
        std::unique_ptr<QMenu> menu = plain ? std::make_unique<QMenu>(m_canvasWidget)
                                           : std::make_unique<UI::GlassMenu>(m_canvasWidget);
        menu->addAction("Glass backdrop alignment");
        menu->addAction("Second item");
        m_canvasWidget->applyGlassSurface(menu.get());
        menu->popup(m_canvasWidget->mapToGlobal(QPoint(180, 180)));
        for (const QPoint delta : {QPoint(0,0), QPoint(71,29), QPoint(123,47), QPoint(3,1)}) {
            menu->move(m_canvasWidget->mapToGlobal(QPoint(180,180) + delta));
            if (!matchesFrame(menu.get())) return fail("Menu first paint reused a displaced GPU backdrop.");
        }
        const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!review.isEmpty()) {
            QDir().mkpath(review);
            menu->grab().save(review + (plain ? "/plain-menu.png" : "/glass-menu.png"));
        }
        menu->hide();
    }
    UI::GlassPanel popup(m_canvasWidget, 10);
    popup.setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    popup.resize(220, 140);
    m_canvasWidget->applyGlassSurface(&popup);
    popup.move(m_canvasWidget->mapToGlobal(QPoint(210, 210)));
    popup.show();
    for (int delta : {0, 31, 79, 1}) {
        popup.move(m_canvasWidget->mapToGlobal(QPoint(210 + delta, 210 + delta)));
        if (!matchesFrame(&popup)) return fail("Popup panel first paint reused a displaced GPU backdrop.");
    }
    popup.hide();
    if (!matchesFrame(m_appHeader)) return fail("Header backdrop differs from the current GPU frame.");
    const auto originalCamera = m_canvasWidget->getCamera();
    const auto restoreCamera = qScopeGuard([&] { m_canvasWidget->getCamera() = originalCamera; m_canvasWidget->update(); });
    for (int step = 0; step < 4; ++step) {
        m_canvasWidget->getCamera().pan(37, 19);
        if (!QMetaObject::invokeMethod(m_canvasWidget, "onRenderTick", Qt::DirectConnection) || !matchesFrame(m_appHeader))
            return fail("Header backdrop lags behind the panned canvas.");
    }
    const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
    if (!review.isEmpty()) m_appHeader->grab().save(review + "/glass-header.png");
    std::cout << "PASS: menu/popup first-paint movement and header GPU pixel alignment\n";
    UI::GlassAppearance::shimmerEnabled = savedShimmer;
    m_canvasWidget->update();
    settleFrames(600);
    for (QWidget *surface : {static_cast<QWidget *>(m_appHeader), static_cast<QWidget *>(m_leftToolsPanel),
                             static_cast<QWidget *>(m_viewControlsBar), m_bottomNodeDock->getMainDockWidget(),
                             m_bottomNodeDock->getTopPillWidget(), m_canvasStatusHud}) {
        auto *panel = dynamic_cast<UI::ToolPanelSurface *>(surface);
        auto *glass = panel ? ([surface] {
            for (auto *child : surface->children())
                if (auto *effect = dynamic_cast<UI::GlassSurfaceEffect *>(child))
                    return effect;
            return static_cast<UI::GlassSurfaceEffect *>(nullptr);
        })()
                            : dynamic_cast<UI::GlassSurfaceEffect *>(surface->graphicsEffect());
        if (panel && surface->graphicsEffect())
            return fail("Tool panel still caches its controls in a graphics effect.");
        if (!glass || (surface->isVisible() && !glass->hasBackdrop()))
            return fail("Qt panel did not receive its Direct3D glass backdrop.");
        if (panel && surface->isVisible()) {
            const auto originalPosition = surface->pos();
            for (int delta : {1, 5, 11, 0}) {
                surface->move(originalPosition + QPoint(0, -delta));
                const auto frame = surface->grab(); // first paint must refresh after movement
                if (frame.isNull() || !glass->hasBackdrop())
                    return fail("Moved tool panel lost its GPU background.");
            }
            const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
            if (!review.isEmpty()) {
                QDir().mkpath(review);
                if (!surface->grab().save(review + "/glass-" + surface->objectName() + ".png"))
                    return fail("Tool glass capture failed.");
            }
        }
    }
    if (m_canvasWidget->geometry().top() != m_canvasWidget->geometry().left() ||
        m_appHeader->parentWidget() != m_canvasWidget || m_appHeader->pos() != QPoint(0, 0))
        return fail("Canvas does not extend beneath the glass header.");
    auto *headerGlass = dynamic_cast<UI::GlassSurfaceEffect *>(m_appHeader->graphicsEffect());
    if (!headerGlass || headerGlass->cornerRadius != 0.0f ||
        !m_appHeader->property("glassBorderless").toBool())
        return fail("Header glass has an extra rounded frame.");
    const auto *fpsLabel = m_appHeader->findChild<QLabel *>("canvasFpsDisplay");
    if (!fpsLabel || m_canvasWidget->getCurrentFps() < 0 ||
        fpsLabel->text() != QString("%1 FPS").arg(qRound(m_canvasWidget->getCurrentFps())))
        return fail(QString("Header FPS mismatch: value=%1 label=%2 visible=%3 minimized=%4")
                        .arg(m_canvasWidget->getCurrentFps())
                        .arg(fpsLabel ? fpsLabel->text() : "missing")
                        .arg(m_canvasWidget->isVisible())
                        .arg(isMinimized()));
    if (m_canvasWidget->glassReadbackBytes() == 0 || fpsLabel->toolTip().isEmpty())
        return fail("Glass staging capture or FPS diagnostics missing.");
    qInfo("Glass: %.1f FPS, worst %.2f ms, capture %.2f ms, %llu bytes/frame",
          m_canvasWidget->getCurrentFps(), m_canvasWidget->worstFrameTimeMs(),
          m_canvasWidget->glassCaptureTimeMs(),
          static_cast<unsigned long long>(m_canvasWidget->glassReadbackBytes()));
    std::cout << "Glass capture: " << m_canvasWidget->glassCaptureTimeMs() << " ms, "
              << m_canvasWidget->glassReadbackBytes() << " bytes/frame\n";
    m_canvasWidget->setGlassEnabled(false);
    settleFrames(600);
    if (headerGlass->isEnabled() || headerGlass->hasBackdrop())
        return fail("Flat header still runs a glass effect.");
    for (auto *surface : {static_cast<QWidget *>(m_leftToolsPanel), static_cast<QWidget *>(m_viewControlsBar),
                          m_bottomNodeDock->getMainDockWidget(), m_bottomNodeDock->getTopPillWidget()}) {
        UI::GlassSurfaceEffect *backing = nullptr;
        for (auto *child : surface->children())
            if (auto *effect = dynamic_cast<UI::GlassSurfaceEffect *>(child))
                backing = effect;
        if (!backing || backing->cornerRadius != 10 || !backing->hasBackdrop() || surface->graphicsEffect())
            return fail("Flat panel lost unified GPU edges/radius.");
        const auto original = surface->pos();
        surface->move(original + QPoint(0, -3));
        surface->grab();
        surface->move(original);
        surface->grab();
        const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!review.isEmpty())
            surface->grab().save(review + "/flat-" + surface->objectName() + ".png");
    }
    qInfo("Flat: %.1f FPS, worst %.2f ms, capture %.2f ms", m_canvasWidget->getCurrentFps(),
          m_canvasWidget->worstFrameTimeMs(), m_canvasWidget->glassCaptureTimeMs());
    // Exercise the production GPU path, not only the standalone Qt fallback.
    while (m_notifications->count())
        m_notifications->findChild<QPushButton *>("toastClose")->click();
    settleFrames(300);
    activateWindow();
    QApplication::setActiveWindow(this);
    m_notifications->showNotification("GPU notification - first card", "success");
    m_notifications->showNotification("Second card below the first", "info");
    for (bool glass : {true, false}) {
        m_canvasWidget->setGlassEnabled(glass);
        settleFrames(400);
        const auto frames = m_notifications->gpuOverlays();
        if (m_notifications->isVisible() || frames.size() != 2 || frames[0].content.isNull())
            return fail("Production notification GPU frames missing or Qt overlay is still visible.");
        const auto image = m_canvasWidget->captureGpuFrame();
        if (image.isNull())
            return fail("GPU notification frame readback failed.");
        int brightPixels = 0;
        const auto &bounds = frames[0].rect;
        for (int y = int(bounds.y) + 12; y < int(bounds.bottom()) - 8; ++y)
            for (int x = int(bounds.x) + 12; x < int(bounds.right()) - 35; ++x) {
                const auto pixel = image.pixelColor(x, y);
                if (pixel.red() > 150 && pixel.green() > 150 && pixel.blue() > 150)
                    ++brightPixels;
            }
        if (brightPixels < 20)
            return fail("Notification text was not drawn into the GPU frame.");
        const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!review.isEmpty()) {
            QDir().mkpath(review);
            if (!image.save(review + (glass ? "/notifications-glass.png" : "/notifications-flat.png")))
                return fail("GPU notification screenshot failed.");
        }
    }
    while (m_notifications->count())
        m_notifications->findChild<QPushButton *>("toastClose")->click();
    settleFrames(300);
    if (!m_notifications->gpuOverlays().empty())
        return fail("Completed notification animations leave GPU frames behind.");
    return true;
}

} // namespace App
