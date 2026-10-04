#include "InlineEditorSmoke.h"
#include "NodeHeaderSmoke.h"
#include "../app/Application.h"
#include "../app/MainWindow.h"
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QTemporaryDir>
#include <QDir>
#include <QJsonDocument>
#include <QFile>
#include <QTimer>
#include <iostream>

void runInlineEditorSmoke(App::Application& app, App::MainWindow& main) {
    auto* canvas = main.findChild<UI::CanvasWidget*>();
    auto* field = main.findChild<QPlainTextEdit*>("inlineNodeTextEditor");
    auto* overlay = static_cast<UI::NodeTextOverlay*>(field);
    auto fail = [&app](int line) { std::cerr << "FAIL inline editor checkpoint " << line << '\n'; app.exit(9); };
    main.addTextNode(false);
    auto node = overlay ? overlay->attachedNode() : nullptr;
    if (!canvas || !field || !node || field->isHidden() || field->parentWidget() != canvas ||
        !field->testAttribute(Qt::WA_NativeWindow) || field->winId() == canvas->winId()) { fail(__LINE__); return; }
    const auto original = field->geometry();
    const auto world = node->getBounds();
    const auto expected = canvas->getCamera().worldToScreen(world.x+12, world.y+node->getHeaderHeight()+12,
        static_cast<float>(canvas->width()), static_cast<float>(canvas->height()));
    if (original.x() != qRound(expected.x) || original.y() != qRound(expected.y) || original.width() != 436) { fail(__LINE__); return; }
    canvas->getCamera().setZoom(2); overlay->syncGeometry();
    if (field->width() != original.width()*2 || field->font().pixelSize() != 28) { fail(__LINE__); return; }
    const auto position = canvas->getCamera().getPosition();
    canvas->getCamera().setPosition(position.x+20, position.y); overlay->syncGeometry();
    if (field->x() != qRound(canvas->getCamera().worldToScreen(world.x+12, world.y+node->getHeaderHeight()+12,
        static_cast<float>(canvas->width()), static_cast<float>(canvas->height())).x)) { fail(__LINE__); return; }
    canvas->getCamera().setZoom(1);
    // Put the left side beyond the viewport; the control must keep its full layout but clip its native child window.
    canvas->getCamera().setPosition(world.x+12+canvas->width()/2.0f+30, position.y); overlay->syncGeometry();
    if (field->x() != -30 || field->mask().boundingRect().left() != 30 || field->isHidden()) { fail(__LINE__); return; }
    node->setCollapsed(true); overlay->syncGeometry(); if (!field->isHidden()) { fail(__LINE__); return; }
    node->setCollapsed(false); canvas->getCamera().setZoom(0.1f); overlay->syncGeometry();
    if (!field->isHidden()) { fail(__LINE__); return; }
    canvas->getCamera().setZoom(1); canvas->getCamera().setPosition(position); overlay->syncGeometry();
    if (field->isHidden()) { fail(__LINE__); return; }
    auto covering = std::make_shared<Canvas::NodeEntity>(canvas->getScene().generateId(), Canvas::NodeKind::Note, "Cover",
        Canvas::Rect{world.x+12, world.y+node->getHeaderHeight()+12, 100, 100});
    canvas->getScene().addEntity(covering); overlay->syncGeometry();
    if (field->mask().contains(QPoint(5, 5))) { fail(__LINE__); return; }
    canvas->getScene().removeEntity(covering->getId()); overlay->syncGeometry();
    if (!field->mask().contains(QPoint(5, 5))) { fail(__LINE__); return; }
    const auto local = QPointF(20, 20); const auto global = field->viewport()->mapToGlobal(local);
    QWheelEvent scroll(local, global, {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(field->viewport(), &scroll);
    if (canvas->getCamera().getZoom() != 1) { fail(__LINE__); return; }
    QWheelEvent zoomEvent(local, global, {}, {0, 120}, Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(field->viewport(), &zoomEvent);
    if (std::abs(canvas->getCamera().getZoom()-1.15f) > 0.001f) { fail(__LINE__); return; }
    canvas->getCamera().setZoom(1); canvas->getCamera().setPosition(position); overlay->syncGeometry();
    QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::MiddleButton, Qt::MiddleButton, Qt::NoModifier);
    QApplication::sendEvent(field->viewport(), &press);
    QMouseEvent move(QEvent::MouseMove, local+QPointF(20, 15), global+QPointF(20, 15), Qt::NoButton, Qt::MiddleButton, Qt::NoModifier);
    QApplication::sendEvent(field->viewport(), &move);
    QMouseEvent release(QEvent::MouseButtonRelease, local+QPointF(20, 15), global+QPointF(20, 15), Qt::MiddleButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(field->viewport(), &release);
    if (std::abs(canvas->getCamera().getPosition().x-position.x+20) > 0.001f ||
        std::abs(canvas->getCamera().getPosition().y-position.y+15) > 0.001f) { fail(__LINE__); return; }
    canvas->getCamera().setPosition(position); overlay->syncGeometry();
    QInputMethodEvent composition("中", {}); QApplication::sendEvent(field, &composition);
    if (!node->getContentText().empty()) { fail(__LINE__); return; }
    QInputMethodEvent committed; committed.setCommitString("中文 😀\nРусский"); QApplication::sendEvent(field, &committed);
    if (field->toPlainText() != "中文 😀\nРусский" || !node->getContentText().empty()) { fail(__LINE__); return; }
    QTimer::singleShot(400, &app, [canvas, overlay, field, node, &main, &app, fail]() {
        if (node->getContentText() != "中文 😀\nРусский") { fail(__LINE__); return; }
        QKeyEvent undo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier); QApplication::sendEvent(field, &undo);
        if (!node->getContentText().empty() || !field->toPlainText().isEmpty()) { fail(__LINE__); return; }
        QKeyEvent redo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier); QApplication::sendEvent(field, &redo);
        if (field->toPlainText() != "中文 😀\nРусский") { fail(__LINE__); return; }
        const auto scale = field->devicePixelRatioF();
        field->grab().save(QDir::current().filePath(scale > 1.5 ? "inline-editor-2x.png" : "inline-editor-1x.png"));
        field->setPlainText("Pending save 😀"); QTemporaryDir temp;
        if (!temp.isValid() || !main.saveCanvas(temp.filePath("inline.pmcx")) || node->getContentText() != "Pending save 😀") { fail(__LINE__); return; }
        const auto originalId = main.findChild<QTabBar*>()->tabData(0).toString();
        field->setPlainText("Pending switch 😀"); main.addTab();
        if (node->getContentText() != "Pending switch 😀" || !field->isHidden() || !main.activateWorkspaceTab(originalId) ||
            field->toPlainText() != "Pending switch 😀" || field->isHidden()) { fail(__LINE__); return; }
        canvas->deleteSelected(); overlay->syncGeometry();
        if (!field->isHidden()) { fail(__LINE__); return; }
        canvas->getCommandHistory().undo(); canvas->getScene().select(node->getId()); overlay->syncGeometry();
        if (field->isHidden() || overlay->attachedNode() != node) { fail(__LINE__); return; }
        if (!verifyNodeHeader(app, main)) return;
        std::cout << "PASS native inline editor geometry/zoom/pan/clipping/collapse/far zoom, IME events, debounce, keyboard Undo/Redo, save/tab flush/delete restore; DPR=" << scale << '\n';
        app.exit(0);
    });
}
