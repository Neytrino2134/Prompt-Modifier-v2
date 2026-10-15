// Scenario: graph execution engine contracts — typed image routing through
// Any relays, DataReader propagation/failure isolation, graph editor sparse
// frame planning/provenance/cancellation, late-reply replacement identity,
// whole-run snapshot freezing, Comfy graph projection, and inspector modal
// run/stop/reattach lifecycle.
#include "services/GraphExecutionEngine.h"
#include "services/DataReaderPayload.h"
#include "canvas/DataReaderLayout.h"
#include "services/ImageExecutionService.h"
#include "canvas/NodeFactory.h"
#include "app/ComfyWorkflowModal.h"
#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

int runGraphExecutionContracts(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        QTemporaryDir dir;
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::white);
        const auto path = dir.path() + "/image.png";
        check(image.save(path), "fixture write failed");
        QString sampleTxt = dir.path() + "/data_sample.txt";
        QFile sf(sampleTxt);
        check(sf.open(QIODevice::WriteOnly | QIODevice::Text), "sample file create failed");
        sf.write("cyberpunk samurai prompt data");
        sf.close();

        // Execute real DataReader path and verify failures never pass stale content downstream.
        // Paths containing separators must survive image routing as one typed asset.
        Canvas::CanvasScene imageScene;
        auto imageSource = Canvas::NodeFactory::createImageInputNode(1, 0, 0);
        auto imageRelay = Canvas::NodeFactory::createRerouteDotNode(2, 0, 0, Canvas::PortDataType::Any);
        auto imageSink = Canvas::NodeFactory::createImageViewerNode(3, 0, 0);
        const auto semicolonPath = dir.filePath("original;unicode.png");
        check(image.save(semicolonPath, "PNG"), "semicolon source write");
        imageSource->setImagePathA(semicolonPath.toStdString());
        imageSource->setImageInputMode(0);
        imageSink->addInputPort("in_image", "Image", Canvas::PortDataType::Image);
        imageSink->setGeneratedSlicePaths({"stale.png"});
        imageScene.addEntity(imageSource);
        imageScene.addEntity(imageRelay);
        imageScene.addEntity(imageSink);
        imageScene.addConnection(1, "out_image", 2, "in", Canvas::PortDataType::Any);
        imageScene.addConnection(2, "out", 3, "in_image", Canvas::PortDataType::Any);
        bool imageGraphOK = false, imageGraphDone = false;
        Services::GraphExecutionEngine::instance().executeGraph(imageScene, [&](bool ok, const QString &) {
            imageGraphOK = ok;
            imageGraphDone = true;
        });
        QElapsedTimer imageGraphWait;
        imageGraphWait.start();
        while (!imageGraphDone && imageGraphWait.elapsed() < 3000) {
            QCoreApplication::processEvents();
            QThread::msleep(1);
        }
        check(imageGraphOK && imageSink->getImagePathA() == semicolonPath.toStdString(),
              "typed image/Any relay split a filename or dropped an image");
        check(imageSink->getGeneratedSlicePaths().size() == 1, "single image must reset stale collections");
        Canvas::CanvasScene dataScene;
        auto reader = Canvas::NodeFactory::createDataReaderNode(1, 0, 0);
        auto textSink = Canvas::NodeFactory::createRerouteDotNode(2, 0, 0, Canvas::PortDataType::Text);
        reader->setProperty("file_path", sampleTxt.toStdString());
        dataScene.addEntity(reader);
        dataScene.addEntity(textSink);
        dataScene.addConnection(1, "out_data", 2, "in", Canvas::PortDataType::Text);
        bool completed = false, graphOK = false;
        Services::GraphExecutionEngine::instance().executeGraph(dataScene, [&](bool ok, const QString &) {
            completed = true;
            graphOK = ok;
        });
        check(completed && graphOK && textSink->getContentText() == "cyberpunk samurai prompt data",
              "DataReader execution did not propagate file contents");
        reader->setProperty("file_path", dir.filePath("missing.txt").toStdString());
        textSink->setContentText("unchanged");
        completed = false;
        Services::GraphExecutionEngine::instance().executeGraph(dataScene, [&](bool ok, const QString &) {
            completed = true;
            graphOK = ok;
        });
        check(completed && !graphOK && textSink->getContentText() == "unchanged",
              "missing file falsely succeeded or changed downstream");

        // Universal reader: deterministic typed fan-in, separate outputs, empty-input
        // clearing, and reference-only image collections (including semicolons).
        Core::Text::DataReaderNodeState scalar;
        Services::DataReaderPayload::append(scalar,Services::PortValue::typed(qint64(0)));
        Services::DataReaderPayload::append(scalar,Services::PortValue::typed(false));
        check(scalar.text=="0\nfalse","Reader dropped false/zero values");
        Canvas::CanvasScene universal;
        auto text=Canvas::NodeFactory::createTextInputNode(21,0,0);
        text->setContentText("Live text");
        auto photos=Canvas::NodeFactory::createImageInputNode(22,0,0);
        photos->setImageInputMode(0);
        photos->setBatchFiles({semicolonPath.toStdString(),path.toStdString()});
        auto inspect=Canvas::NodeFactory::createDataReaderNode(23,0,0);
        auto inspectAgain=Canvas::NodeFactory::createDataReaderNode(24,0,0);
        auto onlyText=Canvas::NodeFactory::createRerouteDotNode(25,0,0,Canvas::PortDataType::Text);
        auto onlyImages=Canvas::NodeFactory::createImageViewerNode(26,0,0);
        onlyImages->addInputPort("in_image","Image",Canvas::PortDataType::Image);
        for(const auto& node:{text,photos,inspect,inspectAgain,onlyText,onlyImages})universal.addEntity(node);
        universal.addConnection(21,"out_text",23,"in_data",Canvas::PortDataType::Any);
        universal.addConnection(22,"out_image",23,"in_data",Canvas::PortDataType::Any);
        universal.addConnection(23,"out_data",24,"in_data",Canvas::PortDataType::Any);
        universal.addConnection(23,"out_text",25,"in",Canvas::PortDataType::Text);
        universal.addConnection(23,"out_images",26,"in_image",Canvas::PortDataType::Image);
        const auto projected=Services::DataReaderPayload::connected(universal,23);
        check(projected.text=="Live text"&&projected.images.size()==2,"Passive reader lost mixed input");
        auto execute=[&] {
            bool done=false,ok=false;
            Services::GraphExecutionEngine::instance().executeGraph(universal,[&](bool success,const QString&){done=true;ok=success;});
            QElapsedTimer wait;wait.start();
            while(!done&&wait.elapsed()<3000){QCoreApplication::processEvents();QThread::msleep(1);}
            check(done&&ok,"Universal reader graph failed");
        };
        execute();
        auto received=Core::Text::DataReaderNodeState::fromNode(*inspectAgain);
        check(received.text=="Live text"&&received.images==projected.images,"Reader-to-reader mixed payload lost data");
        check(onlyText->getContentText()=="Live text","Reader text output returned image paths");
        check(onlyImages->getGeneratedSlicePaths()==projected.images,"Reader image output lost collection");
        photos->setBatchFiles({});photos->setImagePathA("");text->setContentText("");
        // An explicit empty image collection from a reader is valid input, whereas
        // an empty ImageInput is an execution error; use an empty text-only graph.
        universal.removeEntity(22);execute();
        received=Core::Text::DataReaderNodeState::fromNode(*inspect);
        check(received.text.empty()&&received.images.empty(),"Reader retained stale data after empty input");
        const auto layout=Canvas::DataReaderLayout(*inspect);
        check(layout.cursor(layout.footer(0).center())==Qt::PointingHandCursor,"Reader action cursor");
        check(inspect->findPort("out_data")->dataType==Canvas::PortDataType::Any,"Reader universal output type");
        const auto top=inspect->getPortWorldPosition("out_data").y,bottom=inspect->getPortWorldPosition("out_images").y;
        check(bottom-top==56,"Reader outputs are not clustered around the center");

        // Graph editor uses the same sparse frame plan and provenance as direct generation.
        // Cancel queued work synchronously before processing events: no external requests.
        Canvas::CanvasScene editorScene;
        auto plannedEditor = Canvas::NodeFactory::createImageEditorNode(77, 0, 0);
        plannedEditor->setContentText("fixture prompt");
        plannedEditor->setSequenceMode(true);
        plannedEditor->setSequenceFrameCount(3);
        plannedEditor->setEditorRangeStart(2);
        plannedEditor->setEditorRangeEnd(3);
        plannedEditor->setEditorOutputChecked(1, false);
        editorScene.addEntity(plannedEditor);
        int editorCompletion = 0;
        Services::GraphExecutionEngine::instance().executeGraph(
            editorScene,
            [&](bool ok, const QString &) {
                check(!ok, "cancelled graph editor succeeded");
                ++editorCompletion;
            },
            "audit-tab");
        check(Services::GraphExecutionEngine::instance().isRunning() && plannedEditor->isGenerating(),
              "graph editor plan did not enqueue");
        const auto ids = QString::fromStdString(plannedEditor->getProperty("active_task_ids", ""))
                             .split(';', Qt::SkipEmptyParts);
        check(ids.size() == 1, "graph ignored sparse frame selection");
        bool foundTask = false;
        for (const auto &task : Services::GenerationQueue::instance().tasks())
            if (task.id == ids.first()) {
                foundTask = true;
                check(task.owner == "audit-tab:77" && task.frame == 2 && task.prompt == "fixture prompt",
                      "graph editor provenance or frame lost");
            }
        check(foundTask, "graph editor task missing");
        Services::GraphExecutionEngine::instance().cancelExecution();
        check(editorCompletion == 1 && !plannedEditor->isGenerating() &&
                  plannedEditor->getProperty("active_task_ids", "").empty(),
              "graph editor cancellation left active state");

        // A late successful reply must not target a replacement node with the same numeric ID.
        Services::GenerationQueue::Done lateReply;
        Services::ImageExecutionService::instance().registerProvider(
            "gemini", [&](const Services::ImageRequest &, Services::GenerationQueue::Done done) {
                lateReply = done;
                return Services::GenerationQueue::Cancel{};
            });
        Canvas::CanvasScene replacedScene;
        auto originalOutput = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput, 20, 0, 0);
        originalOutput->setContentText("offline fixture");
        replacedScene.addEntity(originalOutput);
        bool originFinished = false, originOK = true;
        Services::GraphExecutionEngine::instance().executeGraph(
            replacedScene,
            [&](bool ok, const QString &) {
                originFinished = true;
                originOK = ok;
            },
            "replacement-test");
        for (int i = 0; i < 15; ++i)
            QCoreApplication::processEvents();
        check(bool(lateReply), "shared graph dispatch did not start");
        replacedScene.removeEntity(20);
        auto replacementOutput = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput, 20, 0, 0);
        replacedScene.addEntity(replacementOutput);
        lateReply(true, semicolonPath, {});
        check(originFinished && !originOK && replacementOutput->getOutputImagePath().empty(),
              "late result was attached to replacement node");

        // Whole-run configuration/edges are captured before the first async node.
        QVector<Services::ImageRequest> snapshots;
        Services::GenerationQueue::Done pendingSnapshot;
        Services::ImageExecutionService::instance().registerProvider(
            "gemini", [&](const Services::ImageRequest &request, Services::GenerationQueue::Done done) {
                snapshots << request;
                pendingSnapshot = done;
                return Services::GenerationQueue::Cancel{};
            });
        Canvas::CanvasScene snapshotScene;
        auto sourceOutput = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput, 1, 0, 0);
        sourceOutput->setContentText("first stage");
        auto frozenText = Canvas::NodeFactory::createNode(Canvas::NodeKind::TextInput, 2, 0, 0);
        frozenText->setContentText("frozen text");
        auto targetOutput = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageOutput, 3, 0, 0);
        targetOutput->setModel("frozen-model");
        targetOutput->addInputPort("in_image", "Image", Canvas::PortDataType::Image);
        auto unrelated = Canvas::NodeFactory::createNode(Canvas::NodeKind::VideoEditor, 9, 0, 0);
        for (const auto &n : {sourceOutput, frozenText, targetOutput, unrelated})
            snapshotScene.addEntity(n);
        snapshotScene.addConnection(1, "out_image", 3, "in_image", Canvas::PortDataType::Image);
        auto frozenEdge =
            snapshotScene.addConnection(2, "out_text", 3, "in_prompt", Canvas::PortDataType::Text);
        bool snapshotFinished = false, snapshotOK = false;
        Services::GraphExecutionEngine::instance().executeGraph(
            snapshotScene,
            [&](bool ok, const QString &) {
                snapshotFinished = true;
                snapshotOK = ok;
            },
            "snapshot-test", 3);
        for (int i = 0; i < 15; ++i)
            QCoreApplication::processEvents();
        check(snapshots.size() == 1, "snapshot first stage");
        frozenText->setContentText("edited while running");
        targetOutput->setModel("edited-model");
        snapshotScene.removeConnection(frozenEdge->getId());
        pendingSnapshot(true, semicolonPath, {});
        for (int i = 0; i < 15; ++i)
            QCoreApplication::processEvents();
        check(snapshots.size() == 2 && snapshots[1].prompt == "frozen text" &&
                  snapshots[1].model == "frozen-model",
              "whole graph snapshot drifted after UI edits");
        pendingSnapshot(true, semicolonPath, {});
        check(snapshotFinished && snapshotOK, "selected target ran unrelated unsupported nodes");

        // Shared graph builder preserves all input references and endpoint, rather than silently dropping
        // them.
        auto &imageService = Services::ImageExecutionService::instance();
        imageService.registerResolver("comfy-local", {});
        Services::ImageRequest capturedComfy;
        Services::GenerationQueue::Done pendingComfy;
        Services::ImageExecutionService::ResultDone pendingComfyResult;
        imageService.registerResultProvider(
            "comfy-local",
            [&](const Services::ImageRequest &r, Services::ImageExecutionService::ResultDone done) {
                capturedComfy = r;
                pendingComfyResult = done;
                return Services::GenerationQueue::Cancel{};
            });
        Canvas::CanvasScene comfyScene;
        auto reference = Canvas::NodeFactory::createNode(Canvas::NodeKind::ImageInput, 11, 0, 0);
        reference->setImagePathA(path.toStdString());
        reference->setImageInputMode(0);
        auto comfyTarget = Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow, 12, 0, 0);
        comfyTarget->setImagePathA("stale-local-A.png");
        comfyTarget->setImagePathB(semicolonPath.toStdString());
        comfyTarget->setProperty("comfy_server_url", "http://127.0.0.1:9191/proxy");
        comfyTarget->setProperty(
            "comfy_workflow_json",
            R"({"1":{"class_type":"LoadImage","inputs":{"image":"a.png"}},"2":{"class_type":"LoadImage","inputs":{"image":"b.png"}},"9":{"class_type":"PreviewImage","inputs":{"images":["1",0]}}})");
        comfyTarget->setProperty(
            "comfy_image_bindings",
            R"({"a":{"nodeId":"1","input":"image"},"b":{"nodeId":"2","input":"image"}})");
        comfyScene.addEntity(reference);
        comfyScene.addEntity(comfyTarget);
        comfyScene.addConnection(11, "out_image", 12, "in_image_a", Canvas::PortDataType::Image);
        auto collectionRelay = Canvas::NodeFactory::createNode(Canvas::NodeKind::RerouteDot, 20, 0, 0);
        auto primaryRelay = Canvas::NodeFactory::createNode(Canvas::NodeKind::RerouteDot, 21, 0, 0);
        comfyScene.addEntity(collectionRelay);
        comfyScene.addEntity(primaryRelay);
        comfyScene.addConnection(12, "out_images", 20, "in", Canvas::PortDataType::Image);
        comfyScene.addConnection(12, "out_image", 21, "in", Canvas::PortDataType::Image);
        bool comfyFinished = false;
        Services::GraphExecutionEngine::instance().executeGraph(
            comfyScene,
            [&](bool ok, const QString &) {
                check(ok, "Comfy graph projection");
                comfyFinished = true;
            },
            "comfy-document");
        QElapsedTimer inputWorkerWait;
        inputWorkerWait.start();
        while (!pendingComfyResult && inputWorkerWait.elapsed() < 3000) {
            QCoreApplication::processEvents();
            QThread::msleep(1);
        }
        check(bool(pendingComfyResult) && !capturedComfy.images.contains("stale-local-A.png") &&
                  capturedComfy.images.contains(path) && capturedComfy.images.contains(semicolonPath),
              "Comfy graph dropped upstream A or local B");
        check(capturedComfy.providerOptions["serverUrl"].toString() == "http://127.0.0.1:9191/proxy/" &&
                  capturedComfy.owner == "comfy-document:12",
              "Comfy graph profile or origin drifted");
        Services::ImageResult outputs;
        outputs.paths = {path, semicolonPath};
        pendingComfyResult(true, outputs, {});
        check(comfyFinished && comfyTarget->getOutputImagePath() == path.toStdString(),
              "Comfy result projection missing");
        check(collectionRelay->getGeneratedSlicePaths().size() == 2 &&
                  primaryRelay->getGeneratedSlicePaths().size() == 1,
              "out_images and out_image must have distinct collection semantics");
        check(QJsonDocument::fromJson(
                  QByteArray::fromStdString(comfyTarget->getProperty("comfy_outputs", "[]")))
                      .array()
                      .size() == 2,
              "all Comfy outputs must survive native node serialization");

        // Inspector cancellation retains Run lock until remote completion, even after a Stop click.
        auto modalNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow, 13, 0, 0);
        modalNode->setProperty("comfy_workflow_json", comfyTarget->getProperty("comfy_workflow_json", ""));
        UI::ComfyWorkflowModal cancellingModal(modalNode, nullptr, "comfy-document:13");
        imageService.registerProvider(
            "comfy-local",
            [&](const Services::ImageRequest &, Services::GenerationQueue::Done done) {
                pendingComfy = done;
                return [] {};
            },
            {}, "modal-test-gpu", true);
        check(QMetaObject::invokeMethod(&cancellingModal, "onRunWorkflow", Qt::DirectConnection),
              "invoke inspector Run");
        for (int i = 0; i < 15; ++i)
            QCoreApplication::processEvents();
        auto runButton = cancellingModal.findChild<QPushButton *>("runBtn");
        check(runButton && !runButton->isEnabled(), "Run should lock during execution");
        check(QMetaObject::invokeMethod(&cancellingModal, "onStopWorkflow", Qt::DirectConnection),
              "invoke inspector Stop");
        check(!runButton->isEnabled() && modalNode->getProperty("comfy_status", "") == "cancelling",
              "Stop unlocked before confirmation");
        pendingComfy(false, {}, "Cancelled");
        check(runButton->isEnabled() && modalNode->getProperty("comfy_status", "") == "cancelled",
              "confirmed cancellation did not settle UI");
        check(QMetaObject::invokeMethod(&cancellingModal, "onRunWorkflow", Qt::DirectConnection),
              "run again after terminal cancellation");
        for (int i = 0; i < 15; ++i)
            QCoreApplication::processEvents();
        pendingComfy(true, path, {});
        check(modalNode->getOutputImagePath() == path.toStdString(),
              "inspector must project result to node without Apply");
        auto closingNode = Canvas::NodeFactory::createNode(Canvas::NodeKind::ComfyWorkflow, 14, 0, 0);
        closingNode->setProperty("comfy_workflow_json", comfyTarget->getProperty("comfy_workflow_json", ""));
        auto closingModal = new UI::ComfyWorkflowModal(closingNode, nullptr, "comfy-document:14");
        check(QMetaObject::invokeMethod(closingModal, "onRunWorkflow", Qt::DirectConnection),
              "run from closing inspector");
        for (int i = 0; i < 15; ++i)
            QCoreApplication::processEvents();
        auto closedCompletion = pendingComfy;
        delete closingModal;
        UI::ComfyWorkflowModal reopenedModal(closingNode, nullptr, "comfy-document:14");
        check(!reopenedModal.findChild<QPushButton *>("runBtn")->isEnabled(),
              "reopening must reattach busy UI");
        check(QMetaObject::invokeMethod(&reopenedModal, "onRunWorkflow", Qt::DirectConnection),
              "invoke busy inspector");
        closedCompletion(true, path, {});
        check(closingNode->getOutputImagePath() == path.toStdString() &&
                  reopenedModal.findChild<QPushButton *>("runBtn")->isEnabled(),
              "closed inspector lost projection or reopened state");

        std::cout << "PASS: typed image routing, datareader propagation and failure isolation, graph editor "
                     "provenance and cancellation, late reply identity, snapshot freezing, comfy projection, "
                     "inspector lifecycle\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "graph_execution_contracts: " << e.what() << '\n';
        return 1;
    }
}
