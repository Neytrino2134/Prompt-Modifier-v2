#include <QScopeGuard>
#include "ImageInputLayout.h"
#include "ImageInputPreviewGeometry.h"
#include "DataReaderLayout.h"
#include <QImageReader>
#include <iostream>
#include "../serialization/SceneSerializer.h"
#include "CanvasWidgetSupport.h"
#include <QTemporaryDir>
#include "services/ImageDrop.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QEventLoop>
#include <QLabel>

namespace UI {

bool CanvasWidget::verifyResizePerformance(QString *error) {
    const auto snapshot = Serialization::SceneSerializer::serializeToByteArray(m_scene, m_camera);
    const auto restore = qScopeGuard([&] {
        m_imageRenderer->getNodeUiRenderer().setInteractiveResize(0);
        Serialization::SceneSerializer::deserializeFromByteArray(snapshot, m_scene, m_camera);
    });
    m_scene.clear();
    m_camera.setPosition(width() * 0.5f, height() * 0.5f);
    m_camera.setZoom(1);
    auto node = Canvas::NodeFactory::createImageEditorNode(m_scene.generateId(), 20, 100);
    m_scene.addEntity(node);
    auto &renderer = m_imageRenderer->getNodeUiRenderer();
    for (bool interactive : {false, true}) {
        renderer.setInteractiveResize(interactive ? node->getId() : 0, float(devicePixelRatioF()));
        onRenderTick(); // Warm shaders/caches before measuring presented frames.
        QElapsedTimer timer;
        timer.start();
        for (int frame = 0; frame < 60; ++frame) {
            m_scene.updateEntityBounds(node->getId(), {20, 100, 1040.f + frame * 2, 700.f + frame});
            onRenderTick();
        }
        const double milliseconds = timer.nsecsElapsed() / 60000000.0;
        std::cout << "D3D11 resize " << (interactive ? "interactive" : "4x baseline") << ": " << milliseconds
                  << " ms/frame, " << 1000.0 / milliseconds << " presented FPS\n";
    }
    renderer.setInteractiveResize(0);
    onRenderTick();
    if (renderer.rasterScale(node->getId()) != 4.0f) {
        if (error)
            *error = "Resize benchmark did not restore full quality";
        return false;
    }
    return true;
}

bool CanvasWidget::verifyUndoRedoInteractions(QString *error) {
    const auto snapshot = Serialization::SceneSerializer::serializeToByteArray(m_scene, m_camera);
    const auto oldTool = m_baseTool;
    const auto restore = qScopeGuard([&] {
        finishNodeGeometryGesture();
        finishConnectionGesture();
        m_commandHistory.clear();
        Serialization::SceneSerializer::deserializeFromByteArray(snapshot, m_scene, m_camera);
        setActiveTool(oldTool);
    });
    auto fail = [&](const char *message) {
        if (error)
            *error = QString::fromUtf8(message);
        return false;
    };
    m_scene.clear();
    m_commandHistory.clear();
    m_camera.setPosition(width() * 0.5f, height() * 0.5f);
    m_camera.setZoom(1);
    setActiveTool(CanvasTool::Edit);
    if (QCoreApplication::arguments().contains("--image-toolbar-only")) {
        QTemporaryDir fixture;
        const auto path = fixture.filePath("toolbar.png");
        QImage image(20, 12, QImage::Format_RGB32);
        image.fill(Qt::blue);
        if (!image.save(path)) return fail("Cannot write toolbar image fixture.");
        auto frame = std::make_shared<Canvas::ImageEntity>(
            m_scene.generateId(), path.toStdString(), Canvas::Rect{60, 100, 155, 110}, image.width(), image.height());
        m_scene.addEntity(frame);
        const auto pointer = [&](QEvent::Type type, const Canvas::Point2D& world) {
            const auto screen = m_camera.worldToScreen(world.x, world.y, float(width()), float(height()));
            const QPointF local(screen.x, screen.y);
            const auto button = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
            return QMouseEvent(type, local, mapToGlobal(local.toPoint()), button, button, Qt::NoModifier);
        };
        const Canvas::Point2D frameCenter{110, 155};
        auto hover = pointer(QEvent::MouseMove, frameCenter);
        imageBarPointerHover(&hover, frameCenter);
        const auto bar = imageEntityBar();
        if (!bar || bar->pill.width > frame->getBounds().width)
            return fail("The frame toolbar does not fit the picture frame.");
        const auto embed = bar->buttons[5];
        const auto world = m_camera.screenToWorld(embed.x + embed.width / 2, embed.y + embed.height / 2,
                                                  float(width()), float(height()));
        auto embedPress = pointer(QEvent::MouseButtonPress, world);
        if (!imageBarPress(&embedPress) || m_scene.getEntity(frame->getId()) || m_scene.getAllEntities().size() != 1)
            return fail("Embed in Image Input did not replace the frame.");
        const auto input = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getAllEntities().begin()->second);
        if (!input || input->getKind() != Canvas::NodeKind::ImageInput ||
            input->getBatchFiles() != std::vector<std::string>{path.toStdString()})
            return fail("The new Image Input did not retain its source image.");

        const auto& bounds = input->getBounds();
        const Canvas::ImageInputLayout layout(*input);
        const auto copy = layout.previewActionButton(Canvas::ImageInputLayout::PreviewCopy).center();
        const Canvas::Point2D copyWorld{bounds.x + float(copy.x()), bounds.y + float(copy.y())};
        auto copyHover = pointer(QEvent::MouseMove, copyWorld);
        updatePointerHover(&copyHover, copyWorld);
        if (!input->isImageAreaHovered() || input->getHoveredEditorControl() != Canvas::ImageInputLayout::PreviewCopy)
            return fail("Image Input did not reveal its toolbar on hover.");

        auto clipboardBackup = std::make_unique<QMimeData>();
        if (const auto* previous = QApplication::clipboard()->mimeData())
            for (const auto& format : previous->formats()) clipboardBackup->setData(format, previous->data(format));
        const auto restoreClipboard = qScopeGuard([&] { QApplication::clipboard()->setMimeData(clipboardBackup.release()); });
        auto copyPress = pointer(QEvent::MouseButtonPress, copyWorld);
        if (!handleImageInputBodyPress(input, float(copy.x()), float(copy.y()), &copyPress, copyWorld) ||
            QApplication::clipboard()->image().size() != image.size() ||
            QApplication::clipboard()->image().pixelColor(0, 0) != Qt::blue)
            return fail("The Image Input toolbar did not copy the original image.");
        const Canvas::Point2D outside{20, 65};
        auto leave = pointer(QEvent::MouseMove, outside);
        updatePointerHover(&leave, outside);
        if (input->isImageAreaHovered()) return fail("Image Input toolbar stayed visible after pointer leave.");

        m_commandHistory.undo();
        if (m_scene.getEntity(input->getId()) || m_scene.getEntity(frame->getId()) != frame)
            return fail("Embedding a frame in Image Input did not undo in one step.");
        return true;
    }
    auto makeNode = [&](float x, float y) {
        auto node = std::make_shared<Canvas::NodeEntity>(m_scene.generateId(), Canvas::NodeKind::Custom,
                                                         "Undo fixture", Canvas::Rect{x, y, 320, 160});
        node->addInputPort("in_data", "Input", Canvas::PortDataType::Image);
        node->addOutputPort("out_data", "Output", Canvas::PortDataType::Image);
        m_scene.addEntity(node);
        return node;
    };
    auto a = makeNode(120, 200), b = makeNode(600, 400), c = makeNode(600, 200);
    auto send = [&](QEvent::Type type, Canvas::Point2D point) {
        QPointF local(point.x, point.y);
        QMouseEvent event(type, local, mapToGlobal(local.toPoint()),
                          type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        if (type == QEvent::MouseButtonPress)
            mousePressEvent(&event);
        else if (type == QEvent::MouseMove)
            mouseMoveEvent(&event);
        else
            mouseReleaseEvent(&event);
    };
    auto drag = [&](Canvas::Point2D from, Canvas::Point2D to) {
        send(QEvent::MouseButtonPress, from);
        send(QEvent::MouseMove, to);
        send(QEvent::MouseButtonRelease, to);
    };
    auto click = [&](Canvas::Point2D point) {
        send(QEvent::MouseButtonPress, point);
        send(QEvent::MouseButtonRelease, point);
    };
    auto headerPoint = [](const std::shared_ptr<Canvas::NodeEntity> &node, int id) {
        const auto c = Canvas::NodeHeaderLayout(node->getBounds().width).button(id).center();
        return Canvas::Point2D{node->getBounds().x + float(c.x()), node->getBounds().y + float(c.y())};
    };
    drag(a->getPortWorldPosition("out_data"), b->getPortWorldPosition("in_data"));
    if (m_scene.getAllConnections().size() != 1 || !m_commandHistory.canUndo())
        return fail("Mouse connection was not recorded");
    const auto original = m_scene.getAllConnections().begin()->second;
    m_commandHistory.undo();
    if (!m_scene.getAllConnections().empty() || m_commandHistory.canUndo())
        return fail("Mouse connection undo is not one step");
    m_commandHistory.redo();
    m_commandHistory.clear();
    drag(b->getPortWorldPosition("in_data"), c->getPortWorldPosition("in_data"));
    if (m_scene.getAllConnections().size() != 1 ||
        m_scene.getAllConnections().begin()->second->getToNodeId() != c->getId())
        return fail("Mouse rewire failed");
    m_commandHistory.undo();
    if (m_scene.getConnection(original->getId()) != original || m_commandHistory.canUndo())
        return fail("Mouse rewire undo did not restore original in one step");
    m_commandHistory.redo();
    m_commandHistory.undo();
    m_commandHistory.clear();
    drag(b->getPortWorldPosition("in_data"), {950, 650});
    if (!m_scene.getAllConnections().empty())
        return fail("Mouse detach failed");
    m_commandHistory.undo();
    if (!m_scene.getConnection(original->getId()) || m_commandHistory.canUndo())
        return fail("Mouse detach undo failed");
    m_commandHistory.clear();
    click(headerPoint(b, 0));
    if (m_scene.getEntity(b->getId()))
        return fail("Header close failed");
    m_commandHistory.undo();
    if (m_scene.getEntity(b->getId()) != b || !m_scene.getConnection(original->getId()) ||
        m_commandHistory.canUndo())
        return fail("Header close undo lost node or wire");
    m_commandHistory.redo();
    if (m_scene.getEntity(b->getId()))
        return fail("Header close redo failed");
    m_commandHistory.undo();
    m_commandHistory.clear();
    click(headerPoint(a, 2));
    if (!m_scene.getAllConnections().empty())
        return fail("Header disconnect failed");
    m_commandHistory.undo();
    if (!m_scene.getConnection(original->getId()) || m_commandHistory.canUndo())
        return fail("Header disconnect undo failed");
    m_commandHistory.clear();
    const auto before = a->getBounds();
    drag({before.x + 145, before.y + 25}, {before.x + 185, before.y + 55});
    const auto moved = a->getBounds();
    if (moved.x == before.x && moved.y == before.y)
        return fail("Mouse node movement failed");
    m_commandHistory.undo();
    if (a->getBounds().x != before.x || a->getBounds().y != before.y || m_commandHistory.canUndo())
        return fail("Mouse move undo failed");
    m_commandHistory.redo();
    if (a->getBounds().x != moved.x || a->getBounds().y != moved.y)
        return fail("Mouse move redo failed");
    m_commandHistory.undo();
    m_commandHistory.clear();
    drag({before.right() - 4, before.bottom() - 4}, {before.right() + 46, before.bottom() + 36});
    if (a->getBounds().width == before.width)
        return fail("Mouse resize failed");
    if (m_imageRenderer->getNodeUiRenderer().rasterScale(a->getId()) != 4.0f)
        return fail("Mouse resize retained reduced raster quality");
    m_commandHistory.undo();
    if (a->getBounds().width != before.width || a->getBounds().height != before.height ||
        m_commandHistory.canUndo())
        return fail("Mouse resize undo failed");
    m_commandHistory.clear();
    click(headerPoint(a, 10));
    if (!a->isCollapsed())
        return fail("Header collapse failed");
    m_commandHistory.undo();
    if (a->isCollapsed() || a->getBounds().height != before.height)
        return fail("Header collapse undo failed");
    m_commandHistory.clear();
    send(QEvent::MouseButtonPress, {before.x + 145, before.y + 25});
    send(QEvent::MouseMove, {before.x + 195, before.y + 65});
    QFocusEvent focus(QEvent::FocusOut, Qt::OtherFocusReason);
    focusOutEvent(&focus);
    if (!m_commandHistory.canUndo())
        return fail("Interrupted mouse drag was not recorded");
    m_commandHistory.undo();
    if (a->getBounds().x != before.x || a->getBounds().y != before.y)
        return fail("Interrupted drag undo failed");
    m_commandHistory.clear();
    click(headerPoint(a, 12));
    if (!a->isHeaderHidden() || a->getHeaderHeight() != Canvas::NodeHeaderLayout::hiddenHeight ||
        a->getBounds().height != before.height)
        return fail("Hide Panel button changed node size or failed");
    m_commandHistory.undo();
    if (a->isHeaderHidden())
        return fail("Hide Panel undo failed");
    m_commandHistory.redo();
    m_commandHistory.clear();
    const auto hiddenBounds = a->getBounds();
    drag({hiddenBounds.x + 145, hiddenBounds.y + 10}, {hiddenBounds.x + 190, hiddenBounds.y + 40});
    if (!a->isHeaderHidden() || a->getBounds().x == hiddenBounds.x || !m_commandHistory.canUndo())
        return fail("Hidden header drag strip failed");
    m_commandHistory.undo();
    if (a->getBounds().x != hiddenBounds.x || a->getBounds().y != hiddenBounds.y)
        return fail("Hidden header drag undo failed");
    m_commandHistory.clear();
    const auto eye = Canvas::NodeHeaderLayout::restoreButton().center();
    click({a->getBounds().x + float(eye.x()), a->getBounds().y + float(eye.y())});
    if (a->isHeaderHidden())
        return fail("Show Panel hover button failed");
    m_commandHistory.clear();
    m_scene.clearSelection();
    m_scene.select(a->getId());
    m_scene.select(b->getId(), false);
    QKeyEvent hide(QEvent::KeyPress, Qt::Key_H, Qt::NoModifier);
    keyPressEvent(&hide);
    if (!a->isHeaderHidden() || !b->isHeaderHidden())
        return fail("H did not hide selected panels");
    m_commandHistory.undo();
    if (a->isHeaderHidden() || b->isHeaderHidden() || m_commandHistory.canUndo())
        return fail("H undo was not a single group step");
    m_commandHistory.redo();
    keyPressEvent(&hide);
    if (a->isHeaderHidden() || b->isHeaderHidden())
        return fail("H did not show hidden panels");
    a->setHeaderHidden(true);
    const auto stored = Serialization::SceneSerializer::serializeToByteArray(m_scene, m_camera);
    Canvas::CanvasScene restoredScene;
    Canvas::CanvasCamera restoredCamera;
    Serialization::SceneSerializer::deserializeFromByteArray(stored, restoredScene, restoredCamera);
    const auto restored = std::dynamic_pointer_cast<Canvas::NodeEntity>(restoredScene.getEntity(a->getId()));
    if (!restored || !restored->isHeaderHidden() ||
        restored->getHeaderHeight() != Canvas::NodeHeaderLayout::hiddenHeight ||
        restored->getPortWorldPosition("out_data").y != a->getPortWorldPosition("out_data").y)
        return fail("Hidden panel state or sockets were lost on restore");
    QTemporaryDir importFixtures;
    QImage tiny(8, 8, QImage::Format_RGBA8888);
    tiny.fill(Qt::cyan);
    const auto first = importFixtures.filePath("first.png"), second = importFixtures.filePath("second.png");
    if (!tiny.save(first) || !tiny.save(second))
        return fail("Cannot prepare image import fixtures");
    m_scene.clear();
    m_commandHistory.clear();
    importImageFiles({first, second}, {0, 0});
    if (m_scene.getTotalEntityCount() != 2)
        return fail("Group image import duplicated nodes");
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        const auto viewer = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!viewer || viewer->getKind() != Canvas::NodeKind::ImageViewer || !viewer->isHeaderHidden())
            return fail("Group image import did not hide viewer panels");
    }
    m_commandHistory.undo();
    if (m_scene.getTotalEntityCount() != 0)
        return fail("Group image import cannot be undone in one step");
    m_commandHistory.redo();
    if (m_scene.getTotalEntityCount() != 2)
        return fail("Group image import redo lost nodes");
    m_scene.clear();
    m_commandHistory.clear();
    importImageFiles({first}, {0, 0});
    const auto single =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getAllEntities().begin()->second);
    if (!single || single->isHeaderHidden())
        return fail("Single image import unexpectedly hid the panel");
    QByteArray pngBytes;
    QBuffer pngBuffer(&pngBytes);
    pngBuffer.open(QIODevice::WriteOnly);
    tiny.save(&pngBuffer, "PNG");
    const QString dataUrl = "data:image/png;base64," + QString::fromLatin1(pngBytes.toBase64());
    QMimeData htmlDrop;
    htmlDrop.setUrls({QUrl("https://example.invalid/page")});
    htmlDrop.setHtml("<a href='https://example.invalid/page'><img src='" + dataUrl + "'></a>");
    const auto extracted = Services::ImageDrop::extract(htmlDrop);
    if (extracted.urls.size() != 1 || extracted.urls.front().scheme() != "data")
        return fail("Browser drop picked the linked webpage instead of the image");
    m_scene.clear();
    m_commandHistory.clear();
    QDropEvent browserDrop(QPointF(width() / 2, height() / 2), Qt::CopyAction, &htmlDrop, Qt::LeftButton,
                           Qt::NoModifier);
    dropEvent(&browserDrop);
    if (!browserDrop.isAccepted() || m_scene.getTotalEntityCount() != 1)
        return fail("Browser data-image drop did not create a viewer");
    const auto webViewer =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getAllEntities().begin()->second);
    if (!webViewer || QImage(QString::fromStdString(webViewer->getImagePathA())).size() != tiny.size())
        return fail("Browser image drop lost pixels");
    const auto importedWebPath = QString::fromStdString(webViewer->getImagePathA());
    m_commandHistory.undo();
    if (m_scene.getTotalEntityCount() != 0)
        return fail("Browser drop cannot be undone");
    QFile::remove(importedWebPath);
    QMimeData pixelsDrop;
    pixelsDrop.setImageData(tiny);
    QStringList pixelPaths;
    Services::ImageDrop::materialize(
        pixelsDrop, this, [&](QStringList paths) { pixelPaths = paths; }, [](QString) {},
        importFixtures.path());
    if (pixelPaths.size() != 1 || QImage(pixelPaths.front()).size() != tiny.size())
        return fail("Electron bitmap drop failed");
    QMimeData virtualFile;
    virtualFile.setData("application/x-qt-windows-mime;value=\"FileContents\";index=0", pngBytes);
    if (Services::ImageDrop::extract(virtualFile).bytes != pngBytes)
        return fail("Browser virtual image file was ignored");
    const auto unsupportedPath = importFixtures.filePath("unsupported.txt");
    QFile unsupportedFile(unsupportedPath);
    unsupportedFile.open(QIODevice::WriteOnly);
    unsupportedFile.write("not an image");
    unsupportedFile.close();
    QMimeData unsupportedDrop;
    unsupportedDrop.setUrls({QUrl::fromLocalFile(unsupportedPath)});
    bool unsupportedImported = false;
    Services::ImageDrop::materialize(
        unsupportedDrop, this, [&](QStringList) { unsupportedImported = true; }, [](QString) {},
        importFixtures.path());
    if (unsupportedImported)
        return fail("Unsupported file entered the image drop import loop");
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0))
        return fail("Cannot start image drop HTTP fixture");
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, pngBytes] {
            socket->readAll();
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: " +
                          QByteArray::number(pngBytes.size()) + "\r\nConnection: close\r\n\r\n" + pngBytes);
            socket->disconnectFromHost();
        });
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    });
    QMimeData remoteDrop;
    remoteDrop.setUrls(
        {QUrl("http://127.0.0.1:" + QString::number(server.serverPort()) + "/image-without-extension")});
    QEventLoop downloads;
    QStringList downloaded;
    QString downloadError;
    QObject downloadOwner;
    Services::ImageDrop::materialize(
        remoteDrop, &downloadOwner,
        [&](QStringList paths) {
            downloaded = paths;
            downloads.quit();
        },
        [&](QString reason) {
            downloadError = reason;
            downloads.quit();
        },
        importFixtures.path());
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &downloads, &QEventLoop::quit);
    deadline.start(3000);
    downloads.exec();
    if (!downloadError.isEmpty() || downloaded.size() != 1 ||
        QImage(downloaded.front()).size() != tiny.size())
        return fail("Asynchronous HTTP image drop failed");
    // Five-mode Image Input: exercise native event geometry and background output preparation.
    auto input = Canvas::NodeFactory::createImageInputNode(m_scene.generateId(), 20, 100);
    m_scene.clear();
    m_scene.addEntity(input);
    QImage inputImage(120, 80, QImage::Format_RGB32);
    inputImage.fill(Qt::red);
    const auto inputA = importFixtures.filePath("input-a.png"),
               inputB = importFixtures.filePath("input-b.png");
    inputImage.save(inputA);
    inputImage.fill(Qt::blue);
    inputImage.save(inputB);
    appendImageInputFiles(input, {inputA, inputB});
    if (input->getBatchFiles().size() != 2)
        return fail("Input did not retain all added sources");
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(0, 0), QPointF(0, 0), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    auto clickInput = [&](const QRectF &r) {
        auto p = r.center();
        return handleImageInputBodyPress(
            input, float(p.x()), float(p.y()), &press,
            {float(input->getBounds().x + p.x()), float(input->getBounds().y + p.y())});
    };
    for (int mode = 0; mode < 5; ++mode) {
        clickInput(Canvas::ImageInputLayout(*input).modeTab(mode));
        if (input->getImageInputMode() != mode)
            return fail("Input mode switch is not independently selectable");
    }
    auto l = Canvas::ImageInputLayout(*input);
    clickInput(l.batchSubMode(0));
    if (input->getBatchSubMode() != 0)
        return fail("Batch Crop switch failed");
    clickInput(Canvas::ImageInputLayout(*input).batchSubMode(1));
    clickInput(Canvas::ImageInputLayout(*input).batchOption(0));
    clickInput(Canvas::ImageInputLayout(*input).rowsPlusBtn());
    if (!input->isIndividualGridSettings() || input->getGridRows() != 3)
        return fail("Batch individual controls failed");
    clickInput(Canvas::ImageInputLayout(*input).sourceThumb(1));
    if (input->getSelectedBatchIndex() != 1 || input->getGridRows() != 2)
        return fail("Batch selection lost per-image settings");
    clickInput(Canvas::ImageInputLayout(*input).sourceThumb(0));
    if (input->getGridRows() != 3)
        return fail("Returning to a source lost its individual settings");
    clickInput(Canvas::ImageInputLayout(*input).modeTab(2));
    input->clearAllFrames();
    if (!input->getFrames().empty())
        return fail("Frames clear resurrected a default rectangle");
    clickInput(Canvas::ImageInputLayout(*input).frameAction(0));
    input->updateSelectedFrameGrid(2, 1);
    l = Canvas::ImageInputLayout(*input);
    QRectF imageRect = l.imageRect(QSize(120, 80));
    const auto initialFrame = input->getFrameItems().front().rect;
    const auto cropBefore =
        QRectF(input->getCropX(), input->getCropY(), input->getCropW(), input->getCropH());
    QPointF frameCenter(imageRect.x() + initialFrame.center().x() * imageRect.width(),
                        imageRect.y() + initialFrame.center().y() * imageRect.height());
    handleImageInputPreviewPress(
        input, float(frameCenter.x()), float(frameCenter.y()), &press,
        {float(input->getBounds().x + frameCenter.x()), float(input->getBounds().y + frameCenter.y())});
    updateNodeResizeCropGesture(&press,
                                {float(input->getBounds().x + frameCenter.x() + imageRect.width() * .1),
                                 float(input->getBounds().y + frameCenter.y())});
    m_draggingCropNodeId = 0;
    m_draggingCropHandle = -1;
    if (std::abs(input->getFrameItems().front().rect.x() - initialFrame.x() - .1) > .001 ||
        input->getFrameItems().front().cols != 2 ||
        QRectF(input->getCropX(), input->getCropY(), input->getCropW(), input->getCropH()) != cropBefore)
        return fail("Frame drag changed global crop, lost its grid or used node-sized coordinates");
    // Rubber-band a new frame from the bottom-right toward the top-left: the frame must
    // grow leftward and upward, not collapse, in every drag direction.
    input->clearAllFrames();
    const QRectF bandImage = Canvas::ImageInputLayout(*input).imageRect(QSize(120, 80));
    const auto bandStart = QPointF(bandImage.x() + .75f * bandImage.width(),
                                   bandImage.y() + .75f * bandImage.height());
    handleImageInputPreviewPress(
        input, float(bandStart.x()), float(bandStart.y()), &press,
        {float(input->getBounds().x + bandStart.x()), float(input->getBounds().y + bandStart.y())});
    if (input->getFrameItems().size() != 1)
        return fail("Frame rubber-band press did not seed a frame");
    updateNodeResizeCropGesture(&press,
                                {float(input->getBounds().x + bandImage.x() + .25f * bandImage.width()),
                                 float(input->getBounds().y + bandImage.y() + .25f * bandImage.height())});
    m_draggingCropNodeId = 0;
    m_draggingCropHandle = -1;
    const auto bandRect = input->getFrameItems().front().rect;
    if (std::abs(bandRect.x() - .25f) > .01f || std::abs(bandRect.y() - .25f) > .01f ||
        std::abs(bandRect.width() - .5f) > .01f || std::abs(bandRect.height() - .5f) > .01f)
        return fail("Frame rubber-band drag did not span both drag directions");
    clickInput(Canvas::ImageInputLayout(*input).modeTab(3));
    input->setGridRows(1);
    input->setGridCols(2);
    input->setCropBounds(0, 0, 1, 1);
    clickInput(Canvas::ImageInputLayout(*input).gridModeToggle());
    l = Canvas::ImageInputLayout(*input);
    imageRect = l.imageRect(QSize(120, 80));
    QPointF split(imageRect.center());
    handleImageInputPreviewPress(
        input, float(split.x()), float(split.y()), &press,
        {float(input->getBounds().x + split.x()), float(input->getBounds().y + split.y())});
    updateNodeResizeCropGesture(&press, {float(input->getBounds().x + split.x() - imageRect.width() * .25),
                                         float(input->getBounds().y + split.y())});
    m_draggingCropNodeId = 0;
    m_draggingCropHandle = -1;
    const auto cuts =
        QJsonDocument::fromJson(QByteArray::fromStdString(input->getImageInputSetting("grid_col_dividers")))
            .array();
    if (cuts.size() != 1 || std::abs(cuts[0].toDouble() - .25) > .001)
        return fail("Direct grid-divider drag failed");
    prepareImageInputAssets(input);
    QElapsedTimer inputWait;
    inputWait.start();
    while (input->isGenerating() && inputWait.elapsed() < 5000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    if (input->getGeneratedSlicePaths().size() != 3 ||
        QImage(QString::fromStdString(input->getGeneratedSlicePaths()[1])).width() != 30)
        return fail("Input worker did not prepare original plus actual custom-grid outputs");
    l = Canvas::ImageInputLayout(*input);
    clickInput(l.outputIncludeToggle());
    if (input->isIncludeOriginal() || !input->getGeneratedSlicePaths().empty())
        return fail("Output option did not switch to processed-only results and invalidate stale output");
    clickInput(Canvas::ImageInputLayout(*input).modeTab(4));
    l = Canvas::ImageInputLayout(*input);
    if (!clickInput(l.processBatchOutput()))
        return fail("Batch Output process-all button was not handled");
    inputWait.restart();
    while (input->isGenerating() && inputWait.elapsed() < 5000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    if (input->isGenerating() || input->getGeneratedSlicePaths().empty() ||
        input->getProperty("input_prepared_revision", "") != input->getProperty("input_revision", "0"))
        return fail("Batch Output process-all did not prepare and display the current image collection");
    clickInput(Canvas::ImageInputLayout(*input).modeTab(3));
    // Verify actual cursor dispatch, beyond the pure geometry contract.
    setActiveTool(CanvasTool::Edit);
    auto hoverInput = [&](const QPointF &local) {
        const Canvas::Point2D world{float(input->getBounds().x + local.x()),
                                    float(input->getBounds().y + local.y())};
        const auto screen = m_camera.worldToScreen(world.x, world.y, float(width()), float(height()));
        const QPointF position(screen.x, screen.y);
        QMouseEvent hover(QEvent::MouseMove, position, QPointF(mapToGlobal(position.toPoint())), Qt::NoButton,
                          Qt::NoButton, Qt::NoModifier);
        updatePointerHover(&hover, world);
    };
    const Canvas::ImageInputPreviewGeometry geometry(*input, QSize(120, 80));
    hoverInput(geometry.image.topLeft());
    if (cursor().shape() != Qt::SizeFDiagCursor)
        return fail("Crop corner hover did not select the diagonal resize cursor");
    hoverInput(QPointF(geometry.image.x() + geometry.image.width() * .25, geometry.image.center().y()));
    if (cursor().shape() != Qt::SizeHorCursor)
        return fail("Grid-divider hover did not select its resize cursor");

    // Every mode reserves exactly the same lower section and preview height.
    const auto originalMode = input->getImageInputMode();
    const auto previewBottom = Canvas::ImageInputLayout(*input).dropZone().bottom();
    for (int mode = 0; mode < 5; ++mode) {
        input->setImageInputMode(mode);
        const Canvas::ImageInputLayout layout(*input);
        if (std::abs(input->getBounds().height - 16 - layout.settingsY - 530) > .01 ||
            std::abs(layout.dropZone().bottom() - previewBottom) > .01)
            return fail("Image Input lower section or preview height changes with mode");
        if (mode && layout.sourcePanel().intersects(layout.resultPanel()))
            return fail("Image Input source/output columns overlap");
        if (!mode && layout.sourcePanel().width() != layout.contentW)
            return fail("Original mode does not use the full-width image collection");
        if (layout.sourceThumb(layout.columns()).y() <= layout.sourceThumb(0).y())
            return fail("Image Input thumbnails are not arranged in grid rows");
    }
    input->setImageInputMode(originalMode);
    const auto tooltipTab = Canvas::ImageInputLayout(*input).modeTab(2);
    hoverInput(tooltipTab.center());
    auto *modeTooltip = StyledTooltip::instance();
    QStringList tooltipText;
    for (auto *label : modeTooltip->findChildren<QLabel *>())
        if (label->isVisible())
            tooltipText << label->text();
    const auto tabScreen = m_camera.worldToScreen(input->getBounds().x + float(tooltipTab.center().x()),
                                                  input->getBounds().y + float(tooltipTab.top()),
                                                  float(width()), float(height()));
    const auto tabAnchor = mapToGlobal(QPoint(qRound(tabScreen.x), qRound(tabScreen.y)));
    if (!modeTooltip->isVisible() || !tooltipText.contains("Multiple Frames") ||
        !tooltipText.contains("Draw several frames and produce one output image for every region.") ||
        modeTooltip->geometry().bottom() >= tabAnchor.y())
        return fail("Image Input icon tab tooltip lacks its title, description or top placement");
    StyledTooltip::hideTooltip();
    input->setImageInputMode(1);
    input->setProperty("input_lower_height", "530");
    auto dividerLayout = Canvas::ImageInputLayout(*input);
    const auto dividerStartHeight = dividerLayout.lowerSectionHeight;
    const auto dividerStartPreviewHeight = dividerLayout.dropZoneH;
    const auto dividerStartCollectionHeight = dividerLayout.sourcePanel().height();
    const auto divider = dividerLayout.previewSettingsDivider().center();
    const Canvas::Point2D dividerWorld{float(input->getBounds().x + divider.x()),
                                       float(input->getBounds().y + divider.y())};
    const auto dividerScreen =
        m_camera.worldToScreen(dividerWorld.x, dividerWorld.y, float(width()), float(height()));
    QMouseEvent dividerPress(QEvent::MouseButtonPress, QPointF(dividerScreen.x, dividerScreen.y),
                             QPointF(mapToGlobal(QPoint(qRound(dividerScreen.x), qRound(dividerScreen.y)))),
                             Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    if (!handleImageInputBodyPress(input, float(divider.x()), float(divider.y()), &dividerPress,
                                   dividerWorld))
        return fail("Image Input shared preview/settings divider press was not handled");
    const Canvas::Point2D dividerMovedWorld{dividerWorld.x, dividerWorld.y + 45};
    const auto dividerMovedScreen =
        m_camera.worldToScreen(dividerMovedWorld.x, dividerMovedWorld.y, float(width()), float(height()));
    QMouseEvent dividerMove(
        QEvent::MouseMove, QPointF(dividerMovedScreen.x, dividerMovedScreen.y),
        QPointF(mapToGlobal(QPoint(qRound(dividerMovedScreen.x), qRound(dividerMovedScreen.y)))),
        Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    mouseMoveEvent(&dividerMove);
    QMouseEvent dividerRelease(
        QEvent::MouseButtonRelease, QPointF(dividerMovedScreen.x, dividerMovedScreen.y),
        QPointF(mapToGlobal(QPoint(qRound(dividerMovedScreen.x), qRound(dividerMovedScreen.y)))),
        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    mouseReleaseEvent(&dividerRelease);
    dividerLayout = Canvas::ImageInputLayout(*input);
    if (std::abs(dividerLayout.lowerSectionHeight - (dividerStartHeight - 45)) > 1 ||
        std::abs(dividerLayout.dropZoneH - (dividerStartPreviewHeight + 45)) > 1 ||
        std::abs(dividerLayout.sourcePanel().height() - (dividerStartCollectionHeight - 45)) > 1 ||
        property("inputLowerResizeNode").toULongLong())
        return fail("Image Input shared divider did not resize both image areas or release its drag");
    const auto resizedLowerHeight = dividerLayout.lowerSectionHeight;
    const auto resizedCollectionHeight = dividerLayout.sourcePanel().height();
    const auto resizedPreviewHeight = dividerLayout.dropZoneH;
    const auto boundsBeforeResize = input->getBounds();
    input->setSize(boundsBeforeResize.width, boundsBeforeResize.height + 100);
    const Canvas::ImageInputLayout tallerLayout(*input);
    if (std::abs(tallerLayout.lowerSectionHeight - resizedLowerHeight) > .01 ||
        std::abs(tallerLayout.sourcePanel().height() - resizedCollectionHeight) > .01 ||
        std::abs(tallerLayout.dropZoneH - (resizedPreviewHeight + 100)) > .01)
        return fail("Image Input node resize changed its fixed lower section instead of the preview");
    input->setSize(boundsBeforeResize.width, boundsBeforeResize.height);
    input->setProperty("input_lower_height", "0");
    input->setImageInputMode(originalMode);
    class CursorChangeCounter : public QObject {
      public:
        int changes = 0;
        bool eventFilter(QObject *, QEvent *event) override {
            if (event->type() == QEvent::CursorChange)
                ++changes;
            return false;
        }
    } cursorChanges;
    installEventFilter(&cursorChanges);
    hoverInput(geometry.image.topLeft());
    cursorChanges.changes = 0;
    for (int i = 0; i < 12; ++i)
        hoverInput(geometry.image.topLeft() + QPointF(i % 2, 0));
    removeEventFilter(&cursorChanges);
    if (cursorChanges.changes != 0)
        return fail("Image Input repeats conflicting cursor changes over the same crop handle");

    // Wheel pages references, including high-resolution trackpad deltas, without changing zoom.
    std::vector<std::string> scrollPaths(20, inputA.toStdString());
    input->setBatchFiles(scrollPaths);
    input->setGeneratedSlicePaths(scrollPaths);
    input->setProperty("input_page", "0");
    input->setProperty("input_result_page", "0");
    auto wheelInput = [&](const QPointF &local, QPoint angle, QPoint pixels = QPoint()) {
        const auto screen =
            m_camera.worldToScreen(input->getBounds().x + float(local.x()),
                                   input->getBounds().y + float(local.y()), float(width()), float(height()));
        const QPointF position(screen.x, screen.y);
        QWheelEvent wheel(position, QPointF(mapToGlobal(position.toPoint())), pixels, angle, Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false);
        wheelEvent(&wheel);
        return wheel.isAccepted();
    };
    const auto zoomBefore = m_camera.getZoom();
    l = Canvas::ImageInputLayout(*input);
    if (!wheelInput(l.sourcePanel().center(), QPoint(0, -120)) ||
        input->getProperty("input_page", "0") != std::to_string(l.columns()) ||
        m_camera.getZoom() != zoomBefore)
        return fail("Source wheel did not scroll one reference or changed canvas zoom");
    input->setProperty("input_page", std::to_string(l.maxOffset(false)));
    wheelInput(l.sourcePanel().center(), QPoint(0, -120));
    if (input->getProperty("input_page", "0") != std::to_string(l.maxOffset(false)) ||
        m_camera.getZoom() != zoomBefore)
        return fail("Source wheel escaped into canvas zoom at the list boundary");
    if (!wheelInput(l.resultPanel().center(), QPoint(0, -120)) ||
        input->getProperty("input_result_page", "0") != std::to_string(l.columns(true)) ||
        m_camera.getZoom() != zoomBefore)
        return fail("Output wheel changed source pagination or canvas zoom");
    input->setProperty("input_result_page", "0");
    wheelInput(l.resultPanel().center(), QPoint(), QPoint(0, -20));
    if (input->getProperty("input_result_page", "0") != "0")
        return fail("Trackpad fractional scroll was not retained");
    wheelInput(l.resultPanel().center(), QPoint(), QPoint(0, -20));
    if (input->getProperty("input_result_page", "0") != std::to_string(l.columns(true)) ||
        m_camera.getZoom() != zoomBefore)
        return fail("Trackpad did not scroll outputs without zooming");
    // Dragging a vertical output scrollbar must not pan the canvas or change inputs.
    l = Canvas::ImageInputLayout(*input);
    const auto sourceOffsetBeforeDrag = input->getProperty("input_page", "0");
    auto scrollEvent = [&](QEvent::Type type, const QPointF &local, Qt::MouseButton button,
                           Qt::MouseButtons buttons) {
        const auto screen =
            m_camera.worldToScreen(input->getBounds().x + float(local.x()),
                                   input->getBounds().y + float(local.y()), float(width()), float(height()));
        const QPointF position(screen.x, screen.y);
        return QMouseEvent(type, position, QPointF(mapToGlobal(position.toPoint())), button, buttons,
                           Qt::NoModifier);
    };
    const auto grab = l.scrollThumb(true).center();
    auto scrollPress = scrollEvent(QEvent::MouseButtonPress, grab, Qt::LeftButton, Qt::LeftButton);
    handleImageInputBodyPress(
        input, float(grab.x()), float(grab.y()), &scrollPress,
        {input->getBounds().x + float(grab.x()), input->getBounds().y + float(grab.y())});
    auto scrollMove =
        scrollEvent(QEvent::MouseMove, l.scrollTrack(true).bottomLeft(), Qt::NoButton, Qt::LeftButton);
    mouseMoveEvent(&scrollMove);
    auto scrollRelease = scrollEvent(QEvent::MouseButtonRelease, l.scrollTrack(true).bottomLeft(),
                                     Qt::LeftButton, Qt::NoButton);
    mouseReleaseEvent(&scrollRelease);
    if (input->getProperty("input_result_page", "0") != std::to_string(l.maxOffset(true)) ||
        input->getProperty("input_page", "0") != sourceOffsetBeforeDrag ||
        property("inputScrollNode").toULongLong() || m_camera.getZoom() != zoomBefore)
        return fail("Vertical scrollbar drag did not remain isolated to its image collection");
    wheelInput(l.dropZone().center(), QPoint(0, 120));
    if (m_camera.getZoom() <= zoomBefore)
        return fail("Wheel outside the image lists no longer zooms the canvas");
    std::cout
        << "PASS Image Input padded preview, resize cursors and isolated source/output wheel scrolling\n";
    m_scene.clear();
    m_camera.setZoom(1);
    m_camera.setPosition(width() * .5f, height() * .5f);
    auto source =
        Canvas::NodeFactory::createImageInputNode(m_scene.generateId(), 650, 100, inputA.toStdString());
    source->setImageInputMode(0);
    std::vector<std::string> readerFiles(50, inputA.toStdString());
    source->setBatchFiles(readerFiles);
    auto reader = Canvas::NodeFactory::createDataReaderNode(m_scene.generateId(), 100, 100);
    m_scene.addEntity(source);
    m_scene.addEntity(reader);
    const auto link = m_scene.addConnection(source->getId(), "out_image", reader->getId(), "in_data",
                                            Canvas::PortDataType::Any);
    update();
    onRenderTick();
    auto readerState = Core::Text::DataReaderNodeState::fromNode(*reader);
    if (readerState.images.size() != 50)
        return fail("Data Reader did not project a connected image collection");
    Canvas::DataReaderLayout readerLayout(*reader);
    auto readerPoint =
        readerLayout.footer(0).center() + QPointF(reader->getBounds().x, reader->getBounds().y);
    QMouseEvent hover(QEvent::MouseMove, readerPoint, mapToGlobal(readerPoint.toPoint()), Qt::NoButton,
                      Qt::NoButton, Qt::NoModifier);
    updatePointerHover(&hover, {float(readerPoint.x()), float(readerPoint.y())});
    if (cursor().shape() != Qt::PointingHandCursor)
        return fail("Data Reader refresh button cursor");
    const auto next = readerLayout.arrow(true).center();
    handleDataReaderMousePress(reader, float(next.x()), float(next.y()));
    if (Core::Text::DataReaderNodeState::fromNode(*reader).selectedImageIndex != 1)
        return fail("Data Reader next image action");
    const auto point = readerLayout.media().center() + QPointF(reader->getBounds().x, reader->getBounds().y);
    QWheelEvent readerWheel(point, mapToGlobal(point.toPoint()), QPoint(), QPoint(0, -120), Qt::NoButton,
                            Qt::NoModifier, Qt::NoScrollPhase, false);
    wheelEvent(&readerWheel);
    if (Core::Text::DataReaderNodeState::fromNode(*reader).selectedImageIndex != 2 || m_camera.getZoom() != 1)
        return fail("Data Reader wheel did not browse images independently of canvas zoom");
    source->setBatchFiles({inputB.toStdString()});
    update();
    onRenderTick();
    readerState = Core::Text::DataReaderNodeState::fromNode(*reader);
    if (readerState.images != std::vector<std::string>{inputB.toStdString()} ||
        readerState.selectedImageIndex != 0)
        return fail("Data Reader did not refresh/clamp a changed collection");
    auto textSource =
        Canvas::NodeFactory::createTextInputNode(m_scene.generateId(), 650, 600, "Current text");
    m_scene.addEntity(textSource);
    const auto textLink = m_scene.addConnection(textSource->getId(), "out_text", reader->getId(), "in_data",
                                                Canvas::PortDataType::Any);
    update();
    onRenderTick();
    const auto readerField = Canvas::NodeLayout::findTextField(*reader, "content");
    if (!readerField || !readerField->readOnly ||
        !m_textController.startEditing(m_scene, reader->getId(), "content"))
        return fail("Connected Data Reader must support read-only text selection");
    textSource->setContentText("Updated text");
    update();
    onRenderTick();
    if (m_textController.isActive() || reader->getContentText() != "Updated text")
        return fail("Data Reader retained stale active text");
    m_scene.removeConnection(link->getId());
    update();
    onRenderTick();
    if (!Core::Text::DataReaderNodeState::fromNode(*reader).images.empty())
        return fail("Disconnected Data Reader retained stale images");
    m_scene.removeConnection(textLink->getId());
    update();
    onRenderTick();
    if (!reader->getContentText().empty())
        return fail("Disconnected Data Reader retained stale text");
    std::cout << "PASS Data Reader live collections, controls, cursors, wheel and disconnect clearing\n";
    std::cout << "PASS Image Input five modes, collection, per-file settings, frame and divider drag, "
                 "asynchronous originals\n";
    return true;
}

} // namespace UI
