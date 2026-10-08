#include "../../src/pixflow/layers/LayerStack.h"
#include "../../src/pixflow/layers/BitmapLayer.h"
#include "../../src/pixflow/layers/TextLayer.h"
#include "../../src/pixflow/layers/ShapeLayer.h"
#include <cassert>
#include <iostream>

int runLayersTests() {
    std::cout << "[TEST] LayerStack & Polymorphic Layers..." << std::endl;

    QuickCanvas::LayerStack stack;
    assert(stack.isEmpty());

    // 1. Add Bitmap Layer
    QImage bmp(100, 100, QImage::Format_ARGB32_Premultiplied);
    bmp.fill(Qt::blue);
    auto l1 = std::make_shared<QuickCanvas::BitmapLayer>("Фон", bmp);
    stack.addLayer(l1);
    assert(stack.getLayerCount() == 1);
    assert(stack.getActiveLayer() == l1);

    // 2. Add Text Layer
    auto l2 = std::make_shared<QuickCanvas::TextLayer>("Заголовок", "Hello QuickCanvas");
    stack.addLayer(l2);
    assert(stack.getLayerCount() == 2);
    assert(stack.getActiveLayer() == l2);

    // 3. Add Shape Layer
    auto l3 = std::make_shared<QuickCanvas::ShapeLayer>("Прямоугольник", QuickCanvas::ShapeType::Rectangle, QRectF(10, 10, 50, 50));
    stack.addLayer(l3);
    assert(stack.getLayerCount() == 3);

    // 4. Reorder layers
    stack.moveLayer(2, 0); // move top shape to bottom
    assert(stack.getLayer(0) == l3);

    // 5. Duplicate layer
    auto dup = stack.duplicateLayer(0);
    assert(stack.getLayerCount() == 4);
    assert(dup != nullptr);

    // 6. Composite Rendering
    QImage composite = stack.renderComposite(QSize(100, 100));
    assert(!composite.isNull());
    assert(composite.width() == 100);

    std::cout << "  -> Layer tests passed." << std::endl;
    return 0;
}
