#include <cassert>
#include <iostream>
#include <QApplication>
#include "canvas/CanvasScene.h"
#include "canvas/NodeFactory.h"
#include "canvas/NodeLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"
#include "core/chat/ChatNodeState.h"
#include "core/text/TextNodeStates.h"

void testNodeLayoutGeometry() {
    std::cout << "[Test] testNodeLayoutGeometry..." << std::endl;
    auto nodeText = Canvas::NodeFactory::createTextInputNode(1, 0.0f, 0.0f, "Hello Canvas Text");
    auto fields = Canvas::NodeLayout::getTextFields(*nodeText);
    assert(fields.size() == 1);
    assert(fields[0].fieldKey == "content");
    assert(fields[0].bounds.width() > 100.0f);
    assert(fields[0].bounds.height() > 50.0f);

    // Hit test inside content field
    auto hit = Canvas::NodeLayout::hitTestTextField(*nodeText, QPointF(fields[0].bounds.center()));
    assert(hit.has_value());
    assert(hit->fieldKey == "content");

    // Hit test in header (should be nullopt)
    auto hitHdr = Canvas::NodeLayout::hitTestTextField(*nodeText, QPointF(10.0f, 10.0f));
    assert(!hitHdr.has_value());

    // ImageEditor node layout
    auto nodeEditor = Canvas::NodeFactory::createImageEditorNode(2, 0.0f, 0.0f);
    auto editorFields = Canvas::NodeLayout::getTextFields(*nodeEditor);
    assert(editorFields.size() == 1);
    assert(editorFields[0].fieldKey == "content");

    // PromptProcessor node layout (2 fields: content & instructions)
    auto nodeProc = Canvas::NodeFactory::createPromptProcessorNode(3, 0.0f, 0.0f);
    auto procFields = Canvas::NodeLayout::getTextFields(*nodeProc);
    assert(procFields.size() == 2);
    assert(procFields[0].fieldKey == "content");
    assert(procFields[1].fieldKey == "instructions");

    // Translator node layout (2 fields: content & translated_text)
    auto nodeTrans = Canvas::NodeFactory::createTranslatorNode(4, 0.0f, 0.0f);
    auto transFields = Canvas::NodeLayout::getTextFields(*nodeTrans);
    assert(transFields.size() == 2);
    assert(transFields[0].fieldKey == "content");
    assert(transFields[1].fieldKey == "translated_text");

    // PromptSanitizer node layout (1 field: content)
    auto nodeSan = Canvas::NodeFactory::createPromptSanitizerNode(5, 0.0f, 0.0f);
    auto sanFields = Canvas::NodeLayout::getTextFields(*nodeSan);
    assert(sanFields.size() == 1);
    assert(sanFields[0].fieldKey == "content");

    std::cout << "  -> PASSED" << std::endl;
}

void testCanvasTextDocumentMetrics() {
    std::cout << "[Test] testCanvasTextDocumentMetrics..." << std::endl;
    Canvas::NodeTextFieldSpec spec;
    spec.fieldKey = "content";
    spec.bounds = QRectF(10, 50, 300, 150);
    spec.font = QFont("Segoe UI", 10);
    spec.padding = QMarginsF(8, 8, 8, 8);
    spec.multiline = true;

    Canvas::CanvasTextDocument doc;
    doc.setup(spec, "Line 1: The quick brown fox\nLine 2: jumps over the lazy dog");

    assert(doc.toPlainText() == "Line 1: The quick brown fox\nLine 2: jumps over the lazy dog");
    assert(doc.documentHeight() > 20.0f);

    // Cursor rect test
    QRectF r0 = doc.cursorRect(0);
    assert(r0.isValid());
    assert(r0.top() >= 0.0f);

    // Hit test test
    int pos0 = doc.hitTest(QPointF(2, 2));
    assert(pos0 == 0);

    std::cout << "  -> PASSED" << std::endl;
}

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
    const auto* session = controller.getSession();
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
    Canvas::CanvasScene scene;auto node=Canvas::NodeFactory::createTextInputNode(1,0,0,"ABCDE");scene.addEntity(node);
    Canvas::CanvasTextController controller;assert(controller.startEditing(scene,1,"content"));
    QInputMethodEvent replacement;replacement.setCommitString("X",-2,2);controller.handleInputMethod(scene,&replacement);assert(node->getContentText()=="ABCX");
    QInputMethodEvent deletion;deletion.setCommitString("",-1,1);controller.handleInputMethod(scene,&deletion);assert(node->getContentText()=="ABC");
    scene.clear();auto newNode=Canvas::NodeFactory::createTextInputNode(1,0,0,"NEW");scene.addEntity(newNode);
    controller.finishEditing(scene);assert(newNode->getContentText()=="NEW" && !controller.isActive());
    auto editor=Canvas::NodeFactory::createImageEditorNode(2,0,0);auto fields=Canvas::NodeLayout::getTextFields(*editor);
    assert(fields[0].bounds.width()==380 && fields[0].bounds.x()==10);
    const auto y=fields[0].bounds.y();editor->setSequenceMode(true);fields=Canvas::NodeLayout::getTextFields(*editor);assert(fields[0].bounds.y()==y+60);
}

void testGeminiChatEditorAndState() {
    std::cout << "[Test] testGeminiChatEditorAndState..." << std::endl;
    Canvas::CanvasScene scene;
    auto chatNode = Canvas::NodeFactory::createGeminiChatNode(42, 100.0f, 100.0f);
    assert(chatNode != nullptr);
    assert(chatNode->getBounds().width == 400.0f);
    assert(chatNode->getBounds().height == 640.0f);
    scene.addEntity(chatNode);

    // Verify text field geometry: only chat_input in composer at bottom
    auto fields = Canvas::NodeLayout::getTextFields(*chatNode);
    assert(fields.size() == 1);
    assert(fields[0].fieldKey == "chat_input");
    assert(fields[0].bounds.y() > 500.0f);
    assert(fields[0].bounds.height() < 100.0f);

    // Initial state
    auto state = Core::Chat::ChatNodeState::fromNode(*chatNode);
    assert(state.style == "general");
    assert(state.model == "flash");
    assert(state.messages.empty());
    assert(state.currentInput.empty());

    // Start in-node text editing on chat_input
    Canvas::CanvasTextController controller;
    bool started = controller.startEditing(scene, 42, "chat_input");
    assert(started);
    assert(controller.isActive());
    assert(controller.getActiveFieldKey() == "chat_input");

    // Type a prompt
    QKeyEvent keyH(QEvent::KeyPress, Qt::Key_H, Qt::NoModifier, "H");
    controller.handleKeyPress(scene, &keyH);
    QKeyEvent keyI(QEvent::KeyPress, Qt::Key_I, Qt::NoModifier, "i");
    controller.handleKeyPress(scene, &keyI);

    auto typingState = Core::Chat::ChatNodeState::fromNode(*chatNode);
    assert(typingState.currentInput == "Hi");

    // Press Enter without shift -> triggers submitRequested and finishes editing
    bool submitted = false;
    QObject::connect(&controller, &Canvas::CanvasTextController::submitRequested, [&](Canvas::EntityId nid, const std::string& fkey) {
        if (nid == 42 && fkey == "chat_input") submitted = true;
    });

    QKeyEvent enterKey(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    controller.handleKeyPress(scene, &enterKey);

    assert(submitted);
    assert(!controller.isActive());

    std::cout << "  -> PASSED" << std::endl;
}

void testTextProcessingNodesEditorAndState() {
    std::cout << "[Test] testTextProcessingNodesEditorAndState..." << std::endl;
    Canvas::CanvasScene scene;

    // 1. PromptProcessor node state & in-node editing
    auto procNode = Canvas::NodeFactory::createPromptProcessorNode(100, 0.0f, 0.0f);
    scene.addEntity(procNode);

    auto procState = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
    assert(procState.safePrompt == true);
    assert(procState.technicalPrompt == false);
    assert(procState.model == "flash");

    // Random word generation
    std::string rndWord = Core::Text::PromptProcessorNodeState::getRandomWord("en");
    assert(!rndWord.empty());

    // Edit input prompt ("content")
    Canvas::CanvasTextController controller;
    bool editInOk = controller.startEditing(scene, 100, "content");
    assert(editInOk);
    QKeyEvent keyP(QEvent::KeyPress, Qt::Key_P, Qt::NoModifier, "Prompt");
    controller.handleKeyPress(scene, &keyP);
    controller.finishEditing(scene);

    auto stateAfterIn = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
    assert(stateAfterIn.inputPrompt == "Prompt");

    // Edit enhanced result ("instructions")
    bool editOutOk = controller.startEditing(scene, 100, "instructions");
    assert(editOutOk);
    QKeyEvent keyE(QEvent::KeyPress, Qt::Key_E, Qt::NoModifier, "Enhanced");
    controller.handleKeyPress(scene, &keyE);
    controller.finishEditing(scene);

    auto stateAfterOut = Core::Text::PromptProcessorNodeState::fromNode(*procNode);
    assert(stateAfterOut.prompt == "Enhanced");
    assert(stateAfterOut.inputPrompt == "Prompt");

    // 2. Translator node state & language cycling
    auto transNode = Canvas::NodeFactory::createTranslatorNode(101, 0.0f, 0.0f);
    scene.addEntity(transNode);

    auto transState = Core::Text::TranslatorNodeState::fromNode(*transNode);
    assert(transState.targetLanguage == "ru");
    std::string nextLang = Core::Text::TranslatorNodeState::getNextLanguageCode("ru");
    assert(nextLang == "en");

    // Edit source text ("content")
    bool editSrcOk = controller.startEditing(scene, 101, "content");
    assert(editSrcOk);
    QKeyEvent keyS(QEvent::KeyPress, Qt::Key_S, Qt::NoModifier, "Source");
    controller.handleKeyPress(scene, &keyS);
    controller.finishEditing(scene);

    auto stateAfterSrc = Core::Text::TranslatorNodeState::fromNode(*transNode);
    assert(stateAfterSrc.inputText == "Source");

    // Edit translated text ("translated_text")
    bool editTransOk = controller.startEditing(scene, 101, "translated_text");
    assert(editTransOk);
    QKeyEvent keyT(QEvent::KeyPress, Qt::Key_T, Qt::NoModifier, "Translated");
    controller.handleKeyPress(scene, &keyT);
    controller.finishEditing(scene);

    auto stateAfterTrans = Core::Text::TranslatorNodeState::fromNode(*transNode);
    assert(stateAfterTrans.translatedText == "Translated");
    assert(stateAfterTrans.inputText == "Source");

    // 3. PromptSanitizer node state
    auto sanNode = Canvas::NodeFactory::createPromptSanitizerNode(102, 0.0f, 0.0f);
    scene.addEntity(sanNode);

    auto sanState = Core::Text::PromptSanitizerNodeState::fromNode(*sanNode);
    sanState.sanitizedPrompt = "Safe Artistic Prompt";
    sanState.saveToNode(*sanNode);

    auto loadedSanState = Core::Text::PromptSanitizerNodeState::fromNode(*sanNode);
    assert(loadedSanState.sanitizedPrompt == "Safe Artistic Prompt");

    std::cout << "  -> PASSED" << std::endl;
}

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    testSceneReplacementAndIME();
    testNodeLayoutGeometry();
    testCanvasTextDocumentMetrics();
    testCanvasTextControllerInteraction();
    testGeminiChatEditorAndState();
    testTextProcessingNodesEditorAndState();

    std::cout << "All In-Node Text Editor tests PASSED successfully!" << std::endl;
    return 0;
}
