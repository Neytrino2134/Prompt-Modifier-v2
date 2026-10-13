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

    // PromptAnalyzer node layout (5 fields: environment, characters, action, emotion, style)
    auto nodeAnalyzer = Canvas::NodeFactory::createPromptAnalyzerNode(6, 0.0f, 0.0f);
    auto analyzerFields = Canvas::NodeLayout::getTextFields(*nodeAnalyzer);
    assert(analyzerFields.size() == 5);
    assert(analyzerFields[0].fieldKey == "environment");
    assert(analyzerFields[1].fieldKey == "characters");
    assert(analyzerFields[2].fieldKey == "action");
    assert(analyzerFields[3].fieldKey == "emotion");
    assert(analyzerFields[4].fieldKey == "style");

    // ImageAnalyzer node layout (1 field: content)
    auto nodeImgAnalyzer = Canvas::NodeFactory::createImageAnalyzerNode(7, 0.0f, 0.0f);
    auto imgAnalyzerFields = Canvas::NodeLayout::getTextFields(*nodeImgAnalyzer);
    assert(imgAnalyzerFields.size() == 1);
    assert(imgAnalyzerFields[0].fieldKey == "content");

    // DataReader node layout (1 field: content)
    auto nodeDataReader = Canvas::NodeFactory::createDataReaderNode(8, 0.0f, 0.0f);
    auto dataReaderFields = Canvas::NodeLayout::getTextFields(*nodeDataReader);
    assert(dataReaderFields.size() == 1);
    assert(dataReaderFields[0].fieldKey == "content");

    // Note node layout (1 field: content)
    auto nodeNote = Canvas::NodeFactory::createNoteNode(9, 0.0f, 0.0f);
    auto noteFields = Canvas::NodeLayout::getTextFields(*nodeNote);
    assert(noteFields.size() == 1);
    assert(noteFields[0].fieldKey == "content");

    // RerouteDot node layout (0 fields)
    auto nodeReroute = Canvas::NodeFactory::createRerouteDotNode(10, 0.0f, 0.0f);
    auto rerouteFields = Canvas::NodeLayout::getTextFields(*nodeReroute);
    assert(rerouteFields.empty());

    // PromptSequenceEditor node layout (2 fields: instructions, content)
    auto nodeSeqEdit = Canvas::NodeFactory::createPromptSequenceEditorNode(11, 0.0f, 0.0f);
    auto seqEditFields = Canvas::NodeLayout::getTextFields(*nodeSeqEdit);
    assert(seqEditFields.size() == 2);
    assert(seqEditFields[0].fieldKey == "instructions");
    assert(seqEditFields[1].fieldKey == "content");

    // ImageSequenceGenerator node layout (1 field: content)
    auto nodeImgSeq = Canvas::NodeFactory::createImageSequenceGeneratorNode(12, 0.0f, 0.0f);
    auto imgSeqFields = Canvas::NodeLayout::getTextFields(*nodeImgSeq);
    assert(imgSeqFields.size() == 1);
    assert(imgSeqFields[0].fieldKey == "content");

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
