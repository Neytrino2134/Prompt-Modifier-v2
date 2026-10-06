// Scenario: Tripo 3D payload/parse contracts, ThreeDViewerModal path contract,
// PromptSanitizer/Translator/DataReader factory contracts, and ComfyWorkflow
// node factory, ports, modal title, and scene serialization round trip.
#include "services/TripoClient.h"
#include "app/ThreeDViewerModal.h"
#include "app/ComfyWorkflowModal.h"
#include "canvas/NodeFactory.h"
#include "canvas/NodeLayout.h"
#include "serialization/SceneSerializer.h"
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

int runComfyTripoContracts(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        QTemporaryDir dir;

        // 3D Pipeline & Tripo API Contract Tests
        Services::TripoGenerateRequest tripoReq;
        tripoReq.prompt = "cyberpunk hovercar";
        tripoReq.pbr = true;
        tripoReq.textureQuality = "detailed";
        const auto payloadSingle =
            Services::TripoClient::buildImageToModelPayload("file_token_abc", tripoReq);
        check(payloadSingle["type"].toString() == "image_to_model", "tripo single type mismatch");
        check(payloadSingle["file"].toObject()["file_token"].toString() == "file_token_abc",
              "tripo file token mismatch");
        check(payloadSingle["prompt"].toString() == "cyberpunk hovercar", "tripo prompt mismatch");
        const auto payloadMulti =
            Services::TripoClient::buildMultiviewPayload({"tok_f", "tok_l", "tok_b", "tok_r"}, tripoReq);
        check(payloadMulti["type"].toString() == "multiview_to_model", "tripo multi type mismatch");
        check(payloadMulti["files"].toArray().size() == 4, "tripo files count mismatch");
        QJsonObject okObj;
        okObj["code"] = 0;
        QJsonObject dataObj;
        dataObj["task_id"] = "task_999";
        dataObj["status"] = "success";
        dataObj["progress"] = 100;
        QJsonObject outputObj;
        outputObj["model"] = "https://tripo3d.ai/mesh.glb";
        outputObj["rendered_image"] = "https://tripo3d.ai/preview.webp";
        dataObj["output"] = outputObj;
        okObj["data"] = dataObj;
        QString parseErr;
        const auto res = Services::TripoClient::parseTaskResponse(okObj, &parseErr);
        check(res.status == "success" && res.progress == 100 &&
                  res.output.modelUrl == "https://tripo3d.ai/mesh.glb" &&
                  res.output.renderedImageUrl == "https://tripo3d.ai/preview.webp",
              "parseTaskResponse success failed");
        QJsonObject failObj;
        failObj["code"] = 2001;
        failObj["message"] = "Invalid API key";
        const auto failRes = Services::TripoClient::parseTaskResponse(failObj, &parseErr);
        check(failRes.status == "failed" && failRes.errorMessage.contains("Invalid API key"),
              "parseTaskResponse fail handling mismatch");
        UI::ThreeDViewerModal viewerModal("https://tripo3d.ai/mesh.glb", dir.path() + "/preview.png");
        check(viewerModal.modelPath() == "https://tripo3d.ai/mesh.glb",
              "ThreeDViewerModal modelPath mismatch");

        // PromptSanitizer, DataReader, Translator factory contracts
        auto sanitizer = Canvas::NodeFactory::createNode(Canvas::NodeKind::PromptSanitizer, 1001, 10, 20);
        check(sanitizer != nullptr && sanitizer->getKind() == Canvas::NodeKind::PromptSanitizer,
              "PromptSanitizer creation failed");
        check(sanitizer->getInputPorts().size() == 1 && sanitizer->getOutputPorts().size() == 1,
              "PromptSanitizer ports mismatch");

        auto translator = Canvas::NodeFactory::createNode(Canvas::NodeKind::Translator, 1002, 30, 40);
        translator->setProperty("target_language", "Japanese");
        check(translator->getProperty("target_language", "") == "Japanese", "Translator property failed");

        auto dataReader = Canvas::NodeFactory::createNode(Canvas::NodeKind::DataReader, 1003, 50, 60);
        QString sampleTxt = dir.path() + "/data_sample.txt";
        QFile sf(sampleTxt);
        check(sf.open(QIODevice::WriteOnly | QIODevice::Text), "sample file create failed");
        sf.write("cyberpunk samurai prompt data");
        sf.close();
        dataReader->setProperty("file_path", sampleTxt.toStdString());
        check(dataReader->getProperty("file_path", "") == sampleTxt.toStdString(),
              "DataReader file_path failed");

        // ComfyWorkflow Node Factory, Properties, Ports & Modal Smoke Test
        auto comfyNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow, 1004, 80, 90);
        check(comfyNode != nullptr && comfyNode->getKind() == Canvas::NodeKind::ComfyWorkflow,
              "ComfyWorkflow creation failed");
        check(comfyNode->getTitle() == "ComfyUI Workflow", "ComfyWorkflow title mismatch");
        check(comfyNode->getProperty("comfy_server_url", "") == "http://127.0.0.1:8188",
              "ComfyWorkflow default server URL mismatch");
        check(comfyNode->getProperty("comfy_status", "") == "idle", "ComfyWorkflow default status mismatch");
        check(comfyNode->findPort("in_prompt") != nullptr, "ComfyWorkflow in_prompt port missing");
        check(comfyNode->findPort("in_image_a") != nullptr, "ComfyWorkflow in_image_a port missing");
        check(comfyNode->findPort("in_image_b") != nullptr, "ComfyWorkflow in_image_b port missing");
        check(comfyNode->findPort("in_mask") != nullptr, "ComfyWorkflow in_mask port missing");
        check(comfyNode->findPort("out_image") != nullptr, "ComfyWorkflow out_image port missing");
        check(comfyNode->findPort("out_images") != nullptr, "ComfyWorkflow out_images port missing");

        check(Canvas::NodeLayout::getTextFields(*comfyNode).empty(),
              "Comfy specialized card must not have a full-body text editor");
        UI::ComfyWorkflowModal comfyModal(comfyNode);
        check(comfyModal.windowTitle().contains("ComfyUI"), "ComfyWorkflowModal window title mismatch");

        // Native Scene Serialization Roundtrip for ComfyWorkflow
        comfyNode->setProperty("comfy_workflow_name", "test_workflow.json");
        comfyNode->setProperty("comfy_output_nodes", "461");
        Canvas::CanvasScene testScene;
        Canvas::CanvasCamera testCam;
        testScene.addEntity(comfyNode);
        QByteArray serialized = Serialization::SceneSerializer::serializeToByteArray(testScene, testCam);
        Canvas::CanvasScene deserializedScene;
        Canvas::CanvasCamera deserializedCam;
        check(Serialization::SceneSerializer::deserializeFromByteArray(serialized, deserializedScene,
                                                                       deserializedCam),
              "ComfyWorkflow scene deserialization failed");
        auto restoredComfy = std::dynamic_pointer_cast<Canvas::NodeEntity>(deserializedScene.getEntity(1004));
        check(restoredComfy != nullptr && restoredComfy->getKind() == Canvas::NodeKind::ComfyWorkflow,
              "ComfyWorkflow restored node mismatch");
        check(restoredComfy->getProperty("comfy_workflow_name", "") == "test_workflow.json",
              "ComfyWorkflow restored property mismatch");
        check(restoredComfy->getProperty("comfy_output_nodes", "") == "461",
              "ComfyWorkflow restored output nodes mismatch");

        std::cout << "PASS: tripo payloads and parse, 3D viewer modal path, sanitizer/translator/datareader "
                     "factories, comfy factory ports title modal, comfy scene round trip\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "comfy_tripo_contracts: " << e.what() << '\n';
        return 1;
    }
}
