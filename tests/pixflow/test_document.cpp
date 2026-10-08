#include "../../src/pixflow/document/Document.h"
#include "../../src/pixflow/document/DocumentManager.h"
#include <cassert>
#include <iostream>

int runDocumentTests() {
    std::cout << "[TEST] Document & DocumentManager..." << std::endl;

    // 1. Create document
    auto doc = QuickCanvas::Document::createEmpty(800, 600, "Тест Документ");
    assert(doc != nullptr);
    assert(doc->getWidth() == 800);
    assert(doc->getHeight() == 600);
    assert(doc->getTitle() == "Тест Документ");
    assert(doc->getLayerStack().getLayerCount() == 1);

    // 2. Document Manager
    QuickCanvas::DocumentManager mgr;
    assert(mgr.isEmpty());

    auto d1 = mgr.createDocument(1920, 1080, "Док 1");
    auto d2 = mgr.createDocument(1280, 720, "Док 2");
    assert(mgr.getDocumentCount() == 2);
    assert(mgr.getActiveDocument() == d2);

    mgr.setActiveIndex(0);
    assert(mgr.getActiveDocument() == d1);

    mgr.closeDocument(0);
    assert(mgr.getDocumentCount() == 1);
    assert(mgr.getActiveDocument() == d2);

    std::cout << "  -> Document tests passed." << std::endl;
    return 0;
}
