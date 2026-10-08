#include "../../src/pixflow/document/Document.h"
#include "../../src/pixflow/storage/ProjectSerializer.h"
#include <cassert>
#include <iostream>

int runSerializationTests() {
    std::cout << "[TEST] Project Serialization & Deserialization..." << std::endl;

    auto doc = QuickCanvas::Document::createEmpty(640, 480, "Сериализация Проекта");
    auto textLayer = std::make_shared<QuickCanvas::TextLayer>("Метка", "Тестовый текст");
    textLayer->setPosition(QPointF(50, 60));
    doc->getLayerStack().addLayer(textLayer);

    QByteArray serialized = QuickCanvas::ProjectSerializer::serializeDocument(*doc);
    assert(!serialized.isEmpty());

    auto restored = QuickCanvas::ProjectSerializer::deserializeDocument(serialized);
    assert(restored != nullptr);
    assert(restored->getWidth() == 640);
    assert(restored->getHeight() == 480);
    assert(restored->getTitle() == "Сериализация Проекта");
    assert(restored->getLayerStack().getLayerCount() == 2);

    auto restoredText = std::dynamic_pointer_cast<QuickCanvas::TextLayer>(restored->getLayerStack().getLayer(1));
    assert(restoredText != nullptr);
    assert(restoredText->getText() == "Тестовый текст");
    assert(restoredText->getPosition().x() == 50);
    assert(restoredText->getPosition().y() == 60);

    std::cout << "  -> Serialization tests passed." << std::endl;
    return 0;
}
