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

void testNodeLayoutGeometry();
void testCanvasTextDocumentMetrics();
void testCanvasTextControllerInteraction();
void testSceneReplacementAndIME();
void testGeminiChatEditorAndState();
void testTextProcessingNodesEditorAndState();
void testSequenceNodesEditorAndState();

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    testSceneReplacementAndIME();
    testNodeLayoutGeometry();
    testCanvasTextDocumentMetrics();
    testCanvasTextControllerInteraction();
    testGeminiChatEditorAndState();
    testTextProcessingNodesEditorAndState();
    testSequenceNodesEditorAndState();

    std::cout << "All In-Node Text Editor tests PASSED successfully!" << std::endl;
    return 0;
}
