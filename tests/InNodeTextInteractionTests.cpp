#include <cassert>
#include <iostream>
#include <QApplication>
#include "canvas/CanvasScene.h"
#include "canvas/NodeFactory.h"
#include "canvas/NodeLayout.h"
#include "canvas/ImageEditorLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"
#include "core/sequence/SequenceNodeStates.h"

void testCanvasTextControllerInteraction() {
    std::cout << "[Test] testCanvasTextControllerInteraction..." << std::endl;
    Canvas::CanvasScene scene;
    auto node = Canvas::NodeFactory::createTextInputNode(10, 100.0f, 100.0f, "Initial prompt text");
    scene.addEntity(node);

    Canvas::CanvasTextController controller;
    assert(!controller.isActive());

    // Start editing
    bool ok = controller.startEditing(scene, 10, "content");
    assert(ok);
    assert(controller.isActive());
    assert(controller.getActiveNodeId() == 10);
    assert(controller.getActiveFieldKey() == "content");

    // Select all
    controller.selectAll();
    const auto *session = controller.getSession();
    assert(session != nullptr);
    assert(session->cursorPosition == session->doc.toPlainText().length());
    assert(session->anchorPosition == 0);

    // Type new text
    QKeyEvent keyEventA(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "A");
    controller.handleKeyPress(scene, &keyEventA);

    assert(node->getContentText() == "A");

    // Type more characters
    QKeyEvent keyEventB(QEvent::KeyPress, Qt::Key_B, Qt::NoModifier, "B");
    controller.handleKeyPress(scene, &keyEventB);
    QKeyEvent keyEventC(QEvent::KeyPress, Qt::Key_C, Qt::NoModifier, "C");
    controller.handleKeyPress(scene, &keyEventC);

    assert(node->getContentText() == "ABC");

    // Backspace
    QKeyEvent keyBack(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
    controller.handleKeyPress(scene, &keyBack);
    assert(node->getContentText() == "AB");

    // Finish editing
    controller.finishEditing(scene);
    assert(!controller.isActive());
    assert(node->getContentText() == "AB");

    std::cout << "  -> PASSED" << std::endl;
}

void testSceneReplacementAndIME() {
    Canvas::CanvasScene scene;
    auto node = Canvas::NodeFactory::createTextInputNode(1, 0, 0, "ABCDE");
    scene.addEntity(node);
    Canvas::CanvasTextController controller;
    assert(controller.startEditing(scene, 1, "content"));
    QInputMethodEvent replacement;
    replacement.setCommitString("X", -2, 2);
    controller.handleInputMethod(scene, &replacement);
    assert(node->getContentText() == "ABCX");
    QInputMethodEvent deletion;
    deletion.setCommitString("", -1, 1);
    controller.handleInputMethod(scene, &deletion);
    assert(node->getContentText() == "ABC");
    scene.clear();
    auto newNode = Canvas::NodeFactory::createTextInputNode(1, 0, 0, "NEW");
    scene.addEntity(newNode);
    controller.finishEditing(scene);
    assert(newNode->getContentText() == "NEW" && !controller.isActive());
    auto editor = Canvas::NodeFactory::createImageEditorNode(2, 0, 0);
    auto fields = Canvas::NodeLayout::getTextFields(*editor);
    assert(fields[0].bounds == Canvas::ImageEditorLayout(*editor).prompt());
    const auto y = fields[0].bounds.y();
    editor->setSequenceMode(true);
    fields = Canvas::NodeLayout::getTextFields(*editor);
    assert(fields[0].bounds.y() == y + 84 && fields[0].bounds == Canvas::ImageEditorLayout(*editor).prompt());
}
