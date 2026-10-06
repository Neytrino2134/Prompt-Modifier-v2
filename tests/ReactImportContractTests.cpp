// Scenario: React .PMC/.PMP canvas import (transactional rollback, JSON text
// preservation, React flags, editor settings/sparse slots, typed image edges,
// embedded data-URL assets, dynamic custom ports, camera compensation, broken
// asset rejection).
#include "serialization/SceneSerializer.h"
#include "canvas/NodeFactory.h"
#include <QApplication>
#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

int runReactImportContracts(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        QJsonObject reactCanvas;
        reactCanvas["type"] = "prompt-modifier-canvas";
        QJsonArray rNodes;
        QJsonObject rNode1;
        rNode1["id"] = "rn-1";
        rNode1["type"] = "TEXT_INPUT";
        rNode1["title"] = "Imported Text";
        rNode1["value"] = "sunset on mars";
        QJsonObject rPos1;
        rPos1["x"] = 150.0;
        rPos1["y"] = 250.0;
        rNode1["position"] = rPos1;
        rNode1["width"] = 320.0;
        rNode1["height"] = 200.0;
        rNodes.append(rNode1);

        QJsonObject rNode2;
        rNode2["id"] = "rn-2";
        rNode2["type"] = "PROMPT_SANITIZER";
        rNode2["title"] = "Imported Sanitizer";
        rNode2["value"] = "safe keywords";
        QJsonObject rPos2;
        rPos2["x"] = 550.0;
        rPos2["y"] = 250.0;
        rNode2["position"] = rPos2;
        rNode2["width"] = 280.0;
        rNode2["height"] = 180.0;
        rNodes.append(rNode2);

        QJsonObject rNode3;
        rNode3["id"] = "rn-3";
        rNode3["type"] = "COMFY_WORKFLOW";
        rNode3["title"] = "Imported Comfy";
        QJsonObject rPos3;
        rPos3["x"] = 850.0;
        rPos3["y"] = 250.0;
        rNode3["position"] = rPos3;
        rNode3["width"] = 340.0;
        rNode3["height"] = 280.0;
        rNodes.append(rNode3);

        reactCanvas["nodes"] = rNodes;
        QJsonArray rConns;
        QJsonObject rConn;
        rConn["id"] = "rc-1";
        rConn["fromNodeId"] = "rn-1";
        rConn["toNodeId"] = "rn-2";
        rConn["fromHandleId"] = "out_text";
        rConn["toHandleId"] = "in_prompt";
        rConns.append(rConn);
        reactCanvas["connections"] = rConns;

        Canvas::CanvasScene importedScene;
        Canvas::CanvasCamera importedCam;
        check(Serialization::SceneSerializer::deserializeFromByteArray(QJsonDocument(reactCanvas).toJson(),
                                                                       importedScene, importedCam),
              "React canvas import failed");
        check(importedScene.getAllEntities().size() == 3, "React canvas imported node count mismatch");
        check(importedScene.getAllConnections().size() == 1,
              "React canvas imported connection count mismatch");

        // Import is transactional, preserves JSON user text, and restores image port typing.
        auto invalid = reactCanvas;
        auto invalidNodes = rNodes;
        invalidNodes.append(rNode1);
        invalid["nodes"] = invalidNodes;
        const auto beforeImport =
            Serialization::SceneSerializer::serializeToByteArray(importedScene, importedCam);
        check(!Serialization::SceneSerializer::importReactCanvas(invalid, importedScene, importedCam),
              "duplicate React ID accepted");
        check(Serialization::SceneSerializer::serializeToByteArray(importedScene, importedCam) ==
                  beforeImport,
              "failed import damaged current document");
        auto jsonNode = rNode1;
        jsonNode["id"] = "1";
        jsonNode["value"] = "{\"text\":\"must remain JSON\"}";
        jsonNode["isPinned"] = true;
        jsonNode["isCollapsed"] = true;
        auto imageNode = rNode2;
        imageNode["id"] = "2";
        imageNode["type"] = "IMAGE_INPUT";
        auto sink = rNode2;
        sink["id"] = "foo";
        sink["type"] = "IMAGE_EDITOR";
        sink["model"] = "fixture-model";
        sink["value"] = QString::fromUtf8(
            QJsonDocument(QJsonObject{{"prompt", "fixture"},
                                      {"isSequenceMode", true},
                                      {"inputImages", QJsonArray{"a.png", QJsonValue::Null, "c.png"}},
                                      {"checkedInputIndices", QJsonArray{2}}})
                .toJson(QJsonDocument::Compact));
        auto edge = rConn;
        edge["fromNodeId"] = "2";
        edge["toNodeId"] = "foo";
        edge["fromHandleId"] = "out_image";
        edge["toHandleId"] = "in_image_a";
        auto exact = reactCanvas;
        exact["nodes"] = QJsonArray{jsonNode, imageNode, sink};
        exact["connections"] = QJsonArray{edge};
        check(Serialization::SceneSerializer::importReactCanvas(exact, importedScene, importedCam),
              "numeric and nonnumeric React ID import failed");
        for (const auto &[id, entity] : importedScene.getAllEntities()) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            check(bool(n), "imported non-node");
            if (n->getProperty("react_original_id", "") == "1")
                check(n->getContentText() == "{\"text\":\"must remain JSON\"}" && n->isPinned() &&
                          n->isCollapsed(),
                      "JSON text or React flags lost");
            if (n->getKind() == Canvas::NodeKind::ImageEditor)
                check(n->getModel() == "fixture-model" && n->isSequenceMode() &&
                          n->getEditorInputImages().size() == 3 && n->getEditorInputImages()[1].empty(),
                      "editor settings or sparse slots lost");
        }
        const auto importedConnection = importedScene.getAllConnections().begin()->second;
        check(importedConnection->getDataType() == Canvas::PortDataType::Image,
              "React image edge imported as text");
        auto full = QImage(32, 24, QImage::Format_RGB32);
        full.fill(Qt::green);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        check(full.save(&buffer, "PNG"), "import fixture encoding failed");
        const auto dataUrl = "data:image/png;base64," + QString::fromLatin1(png.toBase64());
        auto assetNode = imageNode;
        assetNode["title"] = "Restored title";
        assetNode["value"] = dataUrl;
        auto custom = sink;
        custom["type"] = "FUTURE_IMAGE_NODE";
        custom["value"] = "future settings";
        auto customEdge = edge;
        customEdge["toHandleId"] = "new_image_slot";
        exact["nodes"] = QJsonArray{assetNode, custom};
        exact["connections"] = QJsonArray{customEdge};
        exact["viewTransform"] = QJsonObject{{"scale", 2}, {"translate", QJsonObject{{"x", 40}, {"y", 60}}}};
        check(Serialization::SceneSerializer::importReactCanvas(exact, importedScene, importedCam,
                                                                QSizeF(800, 600)),
              "embedded asset/custom port import failed");
        for (const auto &[id, entity] : importedScene.getAllEntities()) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if (n->getKind() == Canvas::NodeKind::ImageInput)
                check(n->getTitle() == "Restored title" &&
                          QImage(QString::fromStdString(n->getImagePathA())).size() == QSize(32, 24),
                      "title or embedded image lost");
            if (n->getKind() == Canvas::NodeKind::Custom)
                check(n->findPort("new_image_slot") != nullptr, "dynamic port lost during native conversion");
        }
        const auto screen = importedCam.worldToScreen(0, 0, 800, 600);
        check(screen.x == 40 && screen.y == 60, "React camera viewport compensation failed");
        auto corruptAsset = assetNode;
        corruptAsset["value"] = "data:image/png;base64,broken";
        auto corrupt = exact;
        corrupt["nodes"] = QJsonArray{corruptAsset, custom};
        const auto beforeCorrupt =
            Serialization::SceneSerializer::serializeToByteArray(importedScene, importedCam);
        check(!Serialization::SceneSerializer::importReactCanvas(corrupt, importedScene, importedCam),
              "broken image accepted");
        check(Serialization::SceneSerializer::serializeToByteArray(importedScene, importedCam) ==
                  beforeCorrupt,
              "broken embedded asset changed document");

        std::cout << "PASS: react canvas import, transactional rollback, JSON text preservation, editor "
                     "settings, typed image edges, embedded assets, custom ports, camera compensation, "
                     "broken asset rejection\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "react_import_contracts: " << e.what() << '\n';
        return 1;
    }
}
