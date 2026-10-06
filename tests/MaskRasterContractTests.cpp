// Scenario: mask paint canvas raster contracts, editor modal mask history
// isolation, raster/transform parity, and ColorPickerWidget pixel contract.
#include "app/MaskPaintCanvas.h"
#include "app/ImageEditorModal.h"
#include "app/ColorPickerWidget.h"
#include <QApplication>
#include <QCoreApplication>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

int runMaskRasterContracts(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        QTemporaryDir dir;
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::white);
        const auto path = dir.path() + "/image.png";
        check(image.save(path), "fixture write failed");

        UI::MaskPaintCanvas painter;
        painter.setImage(image);
        painter.setBrushSize(5);
        painter.setBrushOpacity(1);
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(8, 6), QPointF(8, 6), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(8, 6), QPointF(8, 6), Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&painter, &press);
        QApplication::sendEvent(&painter, &release);
        check(qGray(painter.getMask().pixel(8, 6)) > 240 && painter.getMask().size() == image.size(),
              "mask brush or size contract failed");
        painter.undoMask();
        check(qGray(painter.getMask().pixel(8, 6)) == 0, "mask undo failed");
        painter.redoMask();
        check(qGray(painter.getMask().pixel(8, 6)) > 240, "mask redo failed");
        painter.clearMask();
        check(qGray(painter.getMask().pixel(8, 6)) == 0, "mask clear failed");
        painter.undoMask();
        check(qGray(painter.getMask().pixel(8, 6)) > 240, "clear was not undoable");
        auto painted = painter.getMask();
        painter.setMask(painted);
        check(painter.getMask() == painted, "saved mask did not round trip");
        QImage precision(128, 96, QImage::Format_RGB32);
        precision.fill(Qt::white);
        painter.setImage(precision);
        painter.resize(512, 384);
        painter.setBrushSize(6);
        painter.zoomAt(2, {0, 0});
        auto mouse = [&](QEvent::Type type, QPointF point, Qt::MouseButton button, Qt::MouseButtons buttons,
                         Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QMouseEvent event(type, point, point, button, buttons, modifiers);
            QApplication::sendEvent(&painter, &event);
        };
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({20, 20}), Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({20, 20}), Qt::LeftButton, Qt::NoButton);
        check(qGray(painter.getMask().pixel(20, 20)) > 240 && qGray(painter.getMask().pixel(40, 40)) == 0,
              "zoom painted viewport coordinates into mask");
        const auto exactMask = painter.getMask();
        const QPointF zoomAnchor(95, 75);
        const auto beforeAnchor = painter.imagePosition(zoomAnchor);
        painter.zoomAt(3, zoomAnchor);
        check(QLineF(painter.imagePosition(zoomAnchor), beforeAnchor).length() < 0.001 &&
                  painter.getMask() == exactMask,
              "zoom changed source mask or anchor");
        auto beforePan = painter.viewportPosition({20, 20});
        mouse(QEvent::MouseButtonPress, {100, 100}, Qt::MiddleButton, Qt::MiddleButton);
        mouse(QEvent::MouseMove, {140, 120}, Qt::NoButton, Qt::MiddleButton);
        mouse(QEvent::MouseButtonRelease, {140, 120}, Qt::MiddleButton, Qt::NoButton);
        check(QLineF(painter.viewportPosition({20, 20}), beforePan + QPointF(40, 20)).length() < 0.001 &&
                  painter.getMask() == exactMask,
              "middle pan changed mask or lost viewport offset");
        painter.clearMask();
        painter.setTool(UI::MaskPaintCanvas::Tool::Rectangle);
        painter.setBrushSize(4);
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({10, 10}), Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, painter.viewportPosition({50, 40}), Qt::NoButton, Qt::LeftButton);
        check(qGray(painter.getMask().pixel(30, 10)) == 0, "rectangle preview mutated saved mask");
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({50, 40}), Qt::LeftButton, Qt::NoButton);
        check(qGray(painter.getMask().pixel(30, 10)) > 240 && qGray(painter.getMask().pixel(30, 25)) == 0,
              "rectangle outline is not in source coordinates");
        painter.undoMask();
        check(qGray(painter.getMask().pixel(30, 10)) == 0 && painter.canRedo(), "rectangle undo failed");
        const auto beforeCancel = painter.getMask();
        painter.setTool(UI::MaskPaintCanvas::Tool::Brush);
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({80, 60}), Qt::LeftButton, Qt::LeftButton);
        QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&painter, &escape);
        check(painter.getMask() == beforeCancel && painter.canRedo(),
              "cancelled stroke damaged mask or redo history");
        painter.redoMask();
        painter.setEraser(true);
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({30, 10}), Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({30, 10}), Qt::LeftButton, Qt::NoButton);
        check(qGray(painter.getMask().pixel(30, 10)) == 0, "scaled eraser failed");
        painter.undoMask();
        check(qGray(painter.getMask().pixel(30, 10)) > 240, "eraser undo failed");
        const auto beforeFit = painter.getMask();
        painter.fitView();
        check(painter.getMask() == beforeFit && painter.zoom() == 4, "fit resampled mask");
        painter.actualSize();
        check(painter.zoom() == 1 && painter.getMask() == beforeFit, "100 percent view changed mask");
        const auto beforeWheel = painter.imagePosition({100, 100});
        QWheelEvent wheel({100, 100}, {100, 100}, {}, {0, 120}, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(&painter, &wheel);
        check(painter.zoom() > 1 && QLineF(beforeWheel, painter.imagePosition({100, 100})).length() < 0.001,
              "wheel zoom lost cursor anchor");
        painter.zoomAt(100, {0, 0});
        check(painter.zoom() == 8, "zoom upper limit failed");
        painter.zoomAt(0.001, {0, 0});
        check(painter.zoom() == 0.05, "zoom lower limit failed");
        QImage grayscale(128, 96, QImage::Format_Grayscale8);
        grayscale.fill(128);
        painter.setMask(grayscale);
        check(qGray(painter.getMask().pixel(40, 40)) == 128, "grayscale mask alpha import failed");
        painter.setEraser(false);
        painter.setBrushOpacity(0.25);
        painter.clearMask();
        painter.zoomAt(1, {0, 0});
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({40, 40}), Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({40, 40}), Qt::LeftButton, Qt::NoButton);
        check(qGray(painter.getMask().pixel(40, 40)) >= 60 && qGray(painter.getMask().pixel(40, 40)) <= 65,
              "brush opacity lost in exported mask");
        QImage visual(800, 450, QImage::Format_RGB32);
        visual.fill(QColor("#26364a"));
        {
            QPainter fixture(&visual);
            fixture.fillRect(QRect(120, 100, 240, 220), QColor("#38bdf8"));
            fixture.setPen(QPen(Qt::white, 4));
            fixture.drawEllipse(QPoint(560, 230), 110, 110);
            fixture.setPen(Qt::white);
            fixture.drawText(QPoint(20, 30), "Native mask viewport: source pixels remain unchanged");
        }
        const auto visualPath = dir.path() + "/mask-visual.png";
        visual.save(visualPath);
        UI::ImageEditorModal maskDialog(visualPath);
        maskDialog.show();
        QApplication::processEvents();
        auto *modalCanvas = maskDialog.findChild<UI::MaskPaintCanvas *>();
        check(modalCanvas && modalCanvas->zoom() > 0, "mask modal viewport missing");
        modalCanvas->setBrushSize(60);
        modalCanvas->setBrushOpacity(0.8);
        const auto mark = modalCanvas->viewportPosition({220, 180});
        QMouseEvent markPress(QEvent::MouseButtonPress, mark, mark, Qt::LeftButton, Qt::LeftButton,
                              Qt::NoModifier);
        QMouseEvent markRelease(QEvent::MouseButtonRelease, mark, mark, Qt::LeftButton, Qt::NoButton,
                                Qt::NoModifier);
        QApplication::sendEvent(modalCanvas, &markPress);
        QApplication::sendEvent(modalCanvas, &markRelease);
        auto *promptField = maskDialog.findChild<QLineEdit *>();
        promptField->setText("original");
        promptField->insert(" changed");
        const auto markedMask = modalCanvas->getMask();
        QKeyEvent textUndo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
        QApplication::sendEvent(promptField, &textUndo);
        check(promptField->text() == "original" && modalCanvas->getMask() == markedMask,
              "prompt Undo consumed mask history");
        maskDialog.grab().save(QCoreApplication::applicationDirPath() + "/mask-editor-viewport.png");
        maskDialog.hide();

        // Extended Raster & Transform Parity Contracts
        painter.setImage(visual);
        painter.setResolution("1920x1080");
        check(painter.canvasSize() == QSize(1920, 1080), "canvas resolution 1920x1080 failed");
        painter.setResolution("auto");
        painter.setAspectRatio("16:9");
        check(painter.canvasSize() == QSize(800, 450), "aspect ratio 16:9 auto sizing failed");
        painter.setBackgroundType("#000000");
        check(painter.backgroundType() == "#000000", "background type set failed");
        painter.setFlipped(true);
        check(painter.isFlipped(), "horizontal flip enable failed");
        painter.toggleFlip();
        check(!painter.isFlipped(), "horizontal flip toggle failed");
        painter.fitImageToCanvas();
        check(painter.imageState().width() == 800 && painter.imageState().height() == 450,
              "fit image to canvas failed");
        painter.fillImageToCanvas();
        check(painter.imageState().width() >= 800, "fill image to canvas failed");

        // Color Pencil & Color Rectangle raster tools
        painter.setTool(UI::MaskPaintCanvas::Tool::Pencil);
        painter.setDrawColor(QColor("#ef4444"));
        painter.setBrushSize(12);
        const auto pencilPt = painter.viewportPosition({150, 120});
        mouse(QEvent::MouseButtonPress, pencilPt, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, painter.viewportPosition({160, 120}), Qt::NoButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({160, 120}), Qt::LeftButton, Qt::NoButton);
        check(painter.getRasterEdits().pixelColor(150, 120).red() > 200, "color pencil raster draw failed");
        painter.undo();
        check(painter.getRasterEdits().pixelColor(150, 120).alpha() == 0, "color pencil undo failed");
        painter.redo();
        check(painter.getRasterEdits().pixelColor(150, 120).red() > 200, "color pencil redo failed");

        painter.setTool(UI::MaskPaintCanvas::Tool::ColorRectangle);
        painter.setDrawColor(QColor("#10b981"));
        mouse(QEvent::MouseButtonPress, painter.viewportPosition({200, 200}), Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, painter.viewportPosition({260, 260}), Qt::LeftButton, Qt::NoButton);
        check(painter.getRasterEdits().pixelColor(230, 200).green() > 150,
              "color rectangle outline raster draw failed");

        const auto renderedComp = painter.renderComposite();
        check(renderedComp.size() == painter.canvasSize() && !renderedComp.isNull(),
              "renderComposite output size mismatch");

        // ColorPickerWidget test
        UI::ColorPickerWidget colorPicker;
        colorPicker.setColor(QColor("#10b981"));
        check(colorPicker.color() == QColor("#10b981"), "ColorPickerWidget setColor failed");

        std::cout << "PASS: mask brush/undo/redo/clear, zoom/pan/wheel anchors, rectangle tool, eraser, "
                     "opacity, modal mask history isolation, resolution/aspect/flip/fit/fill parity, pencil "
                     "and rectangle raster tools, renderComposite, color picker\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "mask_raster_contracts: " << e.what() << '\n';
        return 1;
    }
}
