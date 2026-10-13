#include "NodeFingerprintReference.h"
#include "rendering/NodeRenderFingerprint.h"
#include "canvas/NodeFactory.h"
#include <QElapsedTimer>
#include <iostream>
#include <stdexcept>

void testNodeFingerprint() {
    const auto node = Canvas::NodeFactory::createImageEditorNode(9900, 0, 0);
    const auto initial = Rendering::computeContentHash(*node, nullptr);
    node->setSelected(true);
    node->setHovered(true);
    if (Rendering::computeContentHash(*node, nullptr) != initial)
        throw std::runtime_error("Selection/hover changed immutable card fingerprint");
    node->setHoveredHeaderButton(2);
    if (Rendering::computeContentHash(*node, nullptr) == initial)
        throw std::runtime_error("Header hover failed to invalidate card fingerprint");
    node->setHoveredHeaderButton(-1);
    node->setContentText("Changed UTF-8 content / текст");
    const auto changed = Rendering::computeContentHash(*node, nullptr);
    if (changed == initial || Rendering::computeContentHash(*node, nullptr) != changed)
        throw std::runtime_error("Content fingerprint is stale or unstable");
    if (!qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK"))
        return;
    for (int property = 0; property < 128; ++property)
        node->setProperty("editor_property_" + std::to_string(property),
                          std::string(256, char('a' + property % 26)));
    for (bool reference : {true, false}) {
        QElapsedTimer timer;
        timer.start();
        size_t accumulator = 0;
        for (int iteration = 0; iteration < 5000; ++iteration) {
            node->setHoveredHeaderButton(iteration % 13);
            accumulator ^= reference ? BenchmarkReference::legacyContentHash(*node, nullptr)
                                     : Rendering::computeContentHash(*node, nullptr);
        }
        std::cout << "Node fingerprint " << (reference ? "legacy string" : "component hash") << ": "
                  << timer.nsecsElapsed() / 5000000.0 << " us/call, checksum=" << accumulator << "\n";
    }
}
