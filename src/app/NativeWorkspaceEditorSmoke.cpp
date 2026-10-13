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

bool MainWindow::verifyNativeEditorWorkspace(QString *error, std::shared_ptr<Canvas::NodeEntity> &restored) {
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
    {
        auto output =
            Canvas::NodeFactory::createImageOutputNode(m_canvasWidget->getScene().generateId(), 20, 30);
        m_canvasWidget->getScene().addEntity(output);
        m_canvasWidget->getScene().bringToFront(output->getId());
        const auto camera = m_canvasWidget->getCamera();
        m_canvasWidget->getCamera().frameRect(output->getBounds(), m_canvasWidget->width(),
                                              m_canvasWidget->height());
        const Canvas::ImageOutputLayout layout(*output);
        auto click = [&](int id) {
            const auto local = layout.control(id).center();
            const auto bounds = output->getBounds();
            const auto screen = m_canvasWidget->getCamera().worldToScreen(
                bounds.x + float(local.x()), bounds.y + float(local.y()), m_canvasWidget->width(),
                m_canvasWidget->height());
            const QPointF point(screen.x, screen.y);
            for (auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                QMouseEvent event(type, point, QPointF(m_canvasWidget->mapToGlobal(point.toPoint())),
                                  type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                                  type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                                  Qt::NoModifier);
                QApplication::sendEvent(m_canvasWidget, &event);
            }
        };
        click(11);
        if (output->getAspectRatio() != "16:9")
            return fail("Output quick ratio did not update node.");
        click(22);
        if (output->getResolution() != "2K")
            return fail("Output quick resolution did not update node.");
        const bool download = output->isAutoDownload(), batch = output->isBatchApiMode();
        click(3);
        if (output->isAutoDownload() == download || output->isBatchApiMode() != batch)
            return fail("Output download switch changed wrong option.");
        click(4);
        if (output->isBatchApiMode() == batch || output->getHoveredEditorControl() != 4)
            return fail("Output batch switch/hover missing.");
        const auto model = output->getModel();
        output->setModel("gemini-3.1-flash-lite-image");
        output->setResolution("1K");
        click(23);
        if (output->getResolution() != "1K")
            return fail("Output quick resolution bypassed model limits.");
        output->setModel(model);
        output->setHoveredEditorControl(-1);
        m_canvasWidget->update();
        settleFrames(40);
        const auto review = qEnvironmentVariable("PM_UI_CAPTURE");
        if (!review.isEmpty())
            m_canvasWidget->grab().save(review + "/image-output-node.png");
        m_canvasWidget->getScene().removeEntity(output->getId());
        m_canvasWidget->getCamera() = camera;
    }
    const QString original = m_activeTabId;
    auto node = Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(), 20, 30);
    node->setEditorOutputImages({"fixture-frame.png"});
    // Resize through the base interface, as undo/restore code can do.
    std::shared_ptr<Canvas::CanvasEntity> resizedEntity = node;
    resizedEntity->setSize(640, 900);
    m_canvasWidget->getScene().addEntity(node);
    {
        const auto camera = m_canvasWidget->getCamera();
        node->setSize(1040, 700);
        m_canvasWidget->getScene().bringToFront(node->getId());
        m_canvasWidget->getCamera().frameRect(node->getBounds(), m_canvasWidget->width(),
                                              m_canvasWidget->height());
        const Canvas::ImageEditorLayout layout(*node);
        auto clickControl = [&](int id) {
            const auto local = layout.control(id).center();
            const auto bounds = node->getBounds();
            const auto screen = m_canvasWidget->getCamera().worldToScreen(
                bounds.x + float(local.x()), bounds.y + float(local.y()), m_canvasWidget->width(),
                m_canvasWidget->height());
            const QPointF point(screen.x, screen.y);
            for (auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                QMouseEvent event(type, point, QPointF(m_canvasWidget->mapToGlobal(point.toPoint())),
                                  type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                                  type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                                  Qt::NoModifier);
                QApplication::sendEvent(m_canvasWidget, &event);
            }
        };
        clickControl(13);
        if (node->getAspectRatio() != "4:3")
            return fail("Editor ratio button did not update node.");
        clickControl(22);
        if (node->getResolution() != "2K")
            return fail("Editor resolution button did not update node.");
        const bool download = node->isAutoDownload();
        clickControl(3);
        if (node->isAutoDownload() == download)
            return fail("Editor download card did not toggle.");
        if (node->getHoveredEditorControl() != 3)
            return fail("Editor hover does not follow visible control.");
        const auto model = node->getModel();
        node->setModel("gemini-3.1-flash-lite-image");
        node->setResolution("1K");
        clickControl(23);
        if (node->getResolution() != "1K")
            return fail("Editor accepted unsupported quick resolution.");
        node->setModel(model);
        node->setHoveredEditorControl(-1);
        node->setSize(640, 900);
        m_canvasWidget->getCamera() = camera;
    }
    onTabAdded();
    onTabAdded();
    const auto bytes = serializeWorkspace();
    if (QJsonDocument::fromJson(bytes).object()["tabs"].toArray().size() != 3)
        return fail("Workspace dropped tabs.");
    if (!loadWorkspace(bytes) || m_tabStates.size() != 3)
        return fail("Workspace reload failed.");
    onTabSwitched(original);
    restored =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(node->getId()));
    if (!restored || restored->getEditorOutputImages().size() != 1)
        return fail("Editor frame lost in project reload.");
    if (restored->getBounds().width != 640 || restored->getBounds().height != 900)
        return fail("Saved node size was not restored.");
    auto checkSockets = [&](const auto &ports, bool output) {
        const auto &bounds = restored->getBounds();
        for (size_t i = 0; i < ports.size(); ++i) {
            const auto &port = ports[i];
            const float expectedX = bounds.x + (output ? bounds.width - Canvas::NodeVisualGeometry::frameInset
                                                       : Canvas::NodeVisualGeometry::frameInset);
            const float expectedY = bounds.y + port.localPos.y;
            const auto point = restored->getPortWorldPosition(port.id);
            if (std::abs(point.x - expectedX) > 0.01f || std::abs(point.y - expectedY) > 0.01f ||
                restored->hitTestPort(point.x, point.y, 0) != restored->findPort(port.id))
                return false;
        }
        return true;
    };
    if (!checkSockets(restored->getInputPorts(), false) || !checkSockets(restored->getOutputPorts(), true))
        return fail("Restored sockets do not match saved node dimensions.");
    const auto before = serializeWorkspace();
    if (loadWorkspace("{\"format\":\"PromptModifier2.Project\",\"version\":1,\"tabs\":[{}]}"))
        return fail("Invalid project accepted.");
    if (before != serializeWorkspace())
        return fail("Invalid project modified live workspace.");
    return true;
}

} // namespace App
