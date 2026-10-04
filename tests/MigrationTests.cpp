#include "document/ReactDocument.h"
#include "document/ProjectWorkspace.h"
#include "serialization/SceneSerializer.h"
#include "serialization/NativeFormat.h"
#include "commands/EntityCommands.h"
#include "commands/EditNodeTextCommand.h"
#include "commands/NodeHeaderCommands.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <iostream>
#include <stdexcept>
#include <limits>

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error("Check failed at line " + std::to_string(__LINE__) + ": " #condition); } while (false)

QByteArray read(const QString& path) {
    QFile file(path); CHECK(file.open(QIODevice::ReadOnly)); return file.readAll();
}
void write(const QString& path, const QJsonObject& object) {
    QFile file(path); CHECK(file.open(QIODevice::WriteOnly));
    const auto bytes = QJsonDocument(object).toJson(); CHECK(file.write(bytes) == bytes.size());
}
QString fixture(const char* name) { return QString::fromUtf8(FIXTURE_ROOT) + '/' + name; }

void reactRoundtrip() {
    QTemporaryDir temporary; CHECK(temporary.isValid());
    for (const auto* name : {"all-node-types.PMC", "multi-tab.PMP"}) {
        const auto original = QJsonDocument::fromJson(read(fixture(name))).object();
        auto decoded = Document::ReactDocumentCodec::load(fixture(name)); CHECK(decoded);
        CHECK(decoded.document->json() == original);
        CHECK(Document::ReactDocumentCodec::decode(Document::ReactDocumentCodec::encode(*decoded.document)).document->json() == original);
        QString error; const auto path = temporary.filePath(QString::fromLatin1(name));
        CHECK(Document::ReactDocumentCodec::save(path, *decoded.document, &error)); CHECK(error.isEmpty());
        CHECK(Document::ReactDocumentCodec::load(path).document->json() == original);
    }
    const auto canvas = Document::ReactDocumentCodec::load(fixture("all-node-types.PMC"));
    const auto nodes = canvas.document->canvas()[QLatin1String("nodes")].toArray(); CHECK(nodes.size() == 27);
    const auto contracts = QJsonDocument::fromJson(read(fixture("node-contracts.json"))).object()[QLatin1String("contracts")].toArray();
    CHECK(contracts.size() == 27);
    for (qsizetype i = 0; i < nodes.size(); ++i) {
        Document::NodeRecord record(nodes[i].toObject()); CHECK(record.type());
        CHECK(Document::nodeTypeName(*record.type()) == contracts[i][QLatin1String("type")].toString());
        CHECK(record.value() == contracts[i][QLatin1String("emptyValue")].toString());
    }
}
void reactMutation() {
    auto decoded = Document::ReactDocumentCodec::load(fixture("multi-tab.PMP")); CHECK(decoded);
    const auto original = decoded.document->json();
    const auto state = decoded.document->canvas();
    Document::NodeRecord node(state[QLatin1String("nodes")].toArray()[0].toObject());
    node.setValue("Новый текст 😀\nСтрока 2"); node.setPosition({12.5, -30});
    CHECK(decoded.document->replaceNode(node));
    const auto updated = decoded.document->json();
    CHECK(updated[QLatin1String("settings")] == original[QLatin1String("settings")]); CHECK(updated[QLatin1String("catalogs")] == original[QLatin1String("catalogs")]);
    CHECK(updated[QLatin1String("tabs")].toArray()[0] == original[QLatin1String("tabs")].toArray()[0]);
    CHECK(decoded.document->canvas()[QLatin1String("fullSizeImageCache")] == state[QLatin1String("fullSizeImageCache")]);
    CHECK(decoded.document->canvas()[QLatin1String("nodes")].toArray()[0][QLatin1String("migrationUnknown")] == state[QLatin1String("nodes")].toArray()[0][QLatin1String("migrationUnknown")]);
    CHECK(Document::ReactDocumentCodec::decode(Document::ReactDocumentCodec::encode(*decoded.document)));
    node.setPosition({std::numeric_limits<double>::quiet_NaN(), 0});
    CHECK(!decoded.document->replaceNode(node)); CHECK(decoded.document->json() == updated);
    CHECK(!decoded.document->replaceNode(Document::NodeRecord(QJsonObject{{"id", "missing"}})));
}
void reactValidation() {
    auto root = QJsonDocument::fromJson(read(fixture("all-node-types.PMC"))).object();
    auto decode = [](const QJsonObject& object) { return Document::ReactDocumentCodec::decode(QJsonDocument(object).toJson()); };
    CHECK(!Document::ReactDocumentCodec::decode("{")); CHECK(!Document::ReactDocumentCodec::decode("[]"));
    CHECK(!decode(QJsonObject{}));
    for (const auto* marker : {"script-modifier-canvas", "script-modifier-project", "random"}) { auto bad = root; bad[QLatin1String("type")] = marker; CHECK(!decode(bad)); }
    auto future = root; future[QLatin1String("version")] = 2; CHECK(!decode(future));
    auto duplicate = root; auto nodes = duplicate[QLatin1String("nodes")].toArray(); nodes.append(nodes[0]); duplicate[QLatin1String("nodes")] = nodes; CHECK(!decode(duplicate));
    auto unknown = root; nodes = unknown[QLatin1String("nodes")].toArray(); auto node = nodes[0].toObject(); node[QLatin1String("type")] = "FUTURE_NODE"; nodes[0] = node; unknown[QLatin1String("nodes")] = nodes;
    auto result = decode(unknown); CHECK(result); CHECK(!result.warnings.isEmpty()); CHECK(result.document->json() == unknown);
    auto broken = root; nodes = broken[QLatin1String("nodes")].toArray(); node = nodes[0].toObject(); node[QLatin1String("width")] = -1; nodes[0] = node; broken[QLatin1String("nodes")] = nodes; CHECK(!decode(broken));
    auto dangling = root; auto edges = dangling[QLatin1String("connections")].toArray(); auto edge = edges[0].toObject(); edge[QLatin1String("toNodeId")] = "missing"; edges[0] = edge; dangling[QLatin1String("connections")] = edges;
    result = decode(dangling); CHECK(result); CHECK(!result.warnings.isEmpty()); CHECK(result.document->json() == dangling);
    auto legacy = root; legacy.remove("type"); legacy.remove("version"); CHECK(decode(legacy));
    auto project = QJsonDocument::fromJson(read(fixture("multi-tab.PMP"))).object(); project[QLatin1String("activeTabId")] = "missing"; CHECK(!decode(project));
}

struct Graph {
    Canvas::CanvasScene scene;
    Canvas::CanvasCamera camera;
    std::shared_ptr<Canvas::NodeEntity> first, second;
    Graph() {
        first = std::make_shared<Canvas::NodeEntity>(9007199254740993ULL, Canvas::NodeKind::TextInput, "Текст 😀", Canvas::Rect{10, 20, 460, 300});
        second = std::make_shared<Canvas::NodeEntity>(9007199254740994ULL, Canvas::NodeKind::PromptProcessor, "Процессор", Canvas::Rect{600, -50, 460, 410});
        for (auto node : {first, second}) { node->addInputPort("", "Вход", Canvas::PortDataType::Text); node->addOutputPort("", "Выход", Canvas::PortDataType::Text); }
        first->setContentText("Unicode русский 😀\nline 2"); first->setProperty("nested", "{\"untouched\":true}");
        first->setHeaderHeight(40); first->setCollapsed(true); first->setSubtitle("Subtitle"); first->setZOrder(17);
        second->setZOrder(3); scene.addEntity(first, true); scene.addEntity(second, true);
        auto connection = std::make_shared<Canvas::ConnectionEntity>(300, first->getId(), "", second->getId(), "", Canvas::PortDataType::Text);
        connection->setColor({0.1f, 0.2f, 0.3f, 0.4f}); scene.addConnection(connection);
        scene.addEntity(std::make_shared<Canvas::ImageEntity>(8, "D:/изображения/тест.png", Canvas::Rect{-50, 100, 320, 200}, 1920, 1080));
        camera.setPosition(-100, 230); camera.setZoom(0.75f);
    }
};
void nativeRoundtrip() {
    QTemporaryDir temporary; CHECK(temporary.isValid()); Graph graph;
    const auto firstPath = temporary.filePath("first.pmproj"), secondPath = temporary.filePath("second.pmproj");
    std::string error;
    CHECK(Serialization::SceneSerializer::saveToFile(firstPath.toStdString(), graph.scene, graph.camera, &error)); CHECK(error.empty());
    Canvas::CanvasScene scene; Canvas::CanvasCamera camera;
    CHECK(Serialization::SceneSerializer::loadFromFile(firstPath.toStdString(), scene, camera, &error)); CHECK(error.empty());
    CHECK(scene.getTotalEntityCount() == 3); CHECK(scene.getAllConnections().size() == 1);
    auto first = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(graph.first->getId())); CHECK(first);
    CHECK(first->getContentText() == graph.first->getContentText()); CHECK(first->getProperties() == graph.first->getProperties());
    CHECK(first->isCollapsed()); CHECK(first->getBounds().height == 40); CHECK(first->getExpandedHeight() == 300); CHECK(first->getZOrder() == 17);
    CHECK(first->findPort("", Canvas::PortDirection::Output)->isConnected); CHECK(!first->findPort("", Canvas::PortDirection::Input)->isConnected);
    CHECK(first->getPortWorldPosition("", Canvas::PortDirection::Output).x == 470);
    CHECK(first->getPortWorldPosition("", Canvas::PortDirection::Input).x == 10);
    CHECK(scene.generateId() > graph.second->getId()); CHECK(scene.generateConnectionId() > 300);
    CHECK(camera.getPosition().x == -100); CHECK(camera.getZoom() == 0.75f);
    CHECK(Serialization::SceneSerializer::saveToFile(secondPath.toStdString(), scene, camera));
    CHECK(QJsonDocument::fromJson(read(firstPath)) == QJsonDocument::fromJson(read(secondPath)));
    first->setCollapsed(false); CHECK(first->getBounds().height == 300);
}
void nativeFormats() {
    Graph graph; QJsonObject scene; CHECK(Serialization::SceneSerializer::encode(graph.scene, graph.camera, scene));
    auto project = Serialization::NativeFormat::envelope(true);
    project["tabs"] = QJsonArray{QJsonObject{{"id", "first"}, {"name", "Первая 😀"}, {"canvas", scene}},
                                QJsonObject{{"id", "second"}, {"name", "Вторая"}, {"canvas", scene}}};
    project["activeTabId"] = "second";
    auto decoded = Serialization::NativeFormat::decode(project); CHECK(decoded); CHECK(decoded.project);
    CHECK(decoded.tabs.size() == 2 && decoded.activeId == "second");
    CHECK(decoded.tabs[0]->scene != decoded.tabs[1]->scene);
    CHECK(decoded.tabs[0]->scene->getAllConnections().size() == 1);
    QJsonObject roundtrip; CHECK(Serialization::SceneSerializer::encode(*decoded.tabs[0]->scene, *decoded.tabs[0]->camera, roundtrip)); CHECK(roundtrip == scene);
    QTemporaryDir temp; CHECK(temp.isValid()); QString error;
    CHECK(Serialization::NativeFormat::save(temp.filePath("project.pmpx"), project, &error));
    CHECK(QJsonDocument::fromJson(read(temp.filePath("project.pmpx"))).object() == project);
    const auto originalBytes = read(temp.filePath("project.pmpx"));
    auto bad = project; bad["version"] = 2;
    CHECK(!Serialization::NativeFormat::save(temp.filePath("project.pmpx"), bad, &error)); CHECK(!error.isEmpty());
    CHECK(read(temp.filePath("project.pmpx")) == originalBytes);
    bad = project; bad["activeTabId"] = "missing"; CHECK(!Serialization::NativeFormat::decode(bad));
    bad = project; auto records = bad["tabs"].toArray(); records.append(records[0]); bad["tabs"] = records; CHECK(!Serialization::NativeFormat::decode(bad));
    auto canvas = Serialization::NativeFormat::envelope(false); canvas["name"] = "Канвас"; canvas["canvas"] = scene;
    CHECK(Serialization::NativeFormat::save(temp.filePath("canvas.pmcx"), canvas));
    decoded = Serialization::NativeFormat::decode(canvas); CHECK(decoded && !decoded.project && decoded.tabs.size() == 1);
    CHECK(!Document::ReactDocumentCodec::decode(QJsonDocument(canvas).toJson()));
    for (const auto* name : {"all-node-types.PMC", "multi-tab.PMP"}) {
        const auto source = Document::ReactDocumentCodec::load(fixture(name)); CHECK(source);
        auto root = Serialization::NativeFormat::envelope(source.document->format() == Document::Format::Project);
        root["encoding"] = "retained-react-v1"; root["document"] = source.document->json();
        decoded = Serialization::NativeFormat::decode(root); CHECK(decoded && decoded.retained);
        CHECK(decoded.retained->json() == source.document->json());
        CHECK(!Serialization::NativeFormat::decode(source.document->json()));
        root["encoding"] = "future"; CHECK(!Serialization::NativeFormat::decode(root));
    }
}
void nodeHeaderCommands() {
    Graph graph; graph.first->setCollapsed(false); graph.scene.updateEntityBounds(graph.first->getId(), graph.first->getBounds());
    QJsonObject original; CHECK(Serialization::SceneSerializer::encode(graph.scene, graph.camera, original));
    Commands::CommandHistory history;
    history.executeCommand(std::make_unique<Commands::RenameNodeCommand>(graph.first, "Название 😀 中文"));
    history.executeCommand(std::make_unique<Commands::CollapseNodeCommand>(&graph.scene, graph.first));
    CHECK(graph.first->isCollapsed() && graph.first->getBounds().height == 40 && graph.first->getExpandedHeight() == 300);
    auto candidates = graph.scene.queryInRect({20, 280, 5, 5});
    CHECK(std::find(candidates.begin(), candidates.end(), graph.first) == candidates.end());
    history.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(&graph.scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{graph.first}));
    CHECK(!graph.scene.getEntity(graph.first->getId()) && graph.scene.getAllConnections().empty());
    history.undo(); CHECK(graph.scene.getAllConnections().size() == 1 && graph.first->isCollapsed());
    history.undo(); CHECK(!graph.first->isCollapsed() && graph.first->getBounds().height == 300);
    candidates = graph.scene.queryInRect({20, 280, 5, 5}); CHECK(std::find(candidates.begin(), candidates.end(), graph.first) != candidates.end());
    history.undo(); QJsonObject restored; CHECK(Serialization::SceneSerializer::encode(graph.scene, graph.camera, restored)); CHECK(restored == original);
    const auto source = Document::ReactDocumentCodec::load(fixture("multi-tab.PMP")); CHECK(source);
    auto workspace = Document::ProjectWorkspace::create(*source.document, {1200, 800}); CHECK(workspace);
    const auto baseline = workspace->snapshot().document->json(); auto tab = workspace->activeTab();
    auto node = std::dynamic_pointer_cast<Document::ReactNodeEntity>(tab->scene->getEntity(tab->nodeIds.value("node-1"))); CHECK(node);
    const QJsonValue fullHeight = node->sourceJson()[QLatin1String("height")];
    tab->history->executeCommand(std::make_unique<Commands::RenameNodeCommand>(node, "Импорт 😀"));
    tab->history->executeCommand(std::make_unique<Commands::CollapseNodeCommand>(tab->scene.get(), node));
    CHECK(node->isCollapsed() && node->getBounds().height == 44 && node->getHeaderHeight() == 40);
    auto changed = workspace->snapshot(); CHECK(changed);
    const auto record = changed.document->canvas()[QLatin1String("nodes")].toArray()[0].toObject();
    CHECK(record[QLatin1String("title")] == "Импорт 😀" && record[QLatin1String("height")] == fullHeight);
    CHECK(changed.document->json()[QLatin1String("settings")] == baseline[QLatin1String("settings")]);
    auto reloaded = Document::ProjectWorkspace::create(*changed.document, {1200, 800}); CHECK(reloaded);
    CHECK(reloaded->snapshot().document->json() == changed.document->json());
    tab->history->undo(); tab->history->undo(); CHECK(workspace->snapshot().document->json() == baseline);
}
void nativeValidation() {
    QTemporaryDir temporary; CHECK(temporary.isValid()); Graph graph;
    const auto path = temporary.filePath("scene.pmproj");
    CHECK(Serialization::SceneSerializer::saveToFile(path.toStdString(), graph.scene, graph.camera));
    const auto original = QJsonDocument::fromJson(read(path)).object();
    auto verifyRejected = [&](const QJsonObject& bad) {
        write(path, bad); std::string error;
        CHECK(!Serialization::SceneSerializer::loadFromFile(path.toStdString(), graph.scene, graph.camera, &error)); CHECK(!error.empty());
        CHECK(graph.scene.getEntity(graph.first->getId()) == graph.first); CHECK(graph.scene.getAllConnections().size() == 1);
        CHECK(graph.camera.getZoom() == 0.75f); CHECK(graph.camera.getPosition().x == -100);
    };
    verifyRejected(QJsonDocument::fromJson(read(fixture("all-node-types.PMC"))).object());
    auto bad = original; bad[QLatin1String("version")] = 999; verifyRejected(bad);
    bad = original; auto entities = bad[QLatin1String("entities")].toArray(); entities.append(entities[0]); bad[QLatin1String("entities")] = entities; verifyRejected(bad);
    bad = original; auto camera = bad[QLatin1String("camera")].toObject(); camera[QLatin1String("zoom")] = 0; bad[QLatin1String("camera")] = camera; verifyRejected(bad);
    bad = original; auto edges = bad[QLatin1String("connections")].toArray(); auto edge = edges[0].toObject(); edge[QLatin1String("toNodeId")] = "999"; edges[0] = edge; bad[QLatin1String("connections")] = edges; verifyRejected(bad);
    bad = original; entities = bad[QLatin1String("entities")].toArray(); auto entity = entities[0].toObject(); entity[QLatin1String("width")] = 0; entities[0] = entity; bad[QLatin1String("entities")] = entities; verifyRejected(bad);
    bad = original; entities = bad[QLatin1String("entities")].toArray(); entity = entities[0].toObject(); entity[QLatin1String("width")] = 1e30; entities[0] = entity; bad[QLatin1String("entities")] = entities; verifyRejected(bad);
    bad = original; entities = bad[QLatin1String("entities")].toArray(); entity = entities[0].toObject(); entity[QLatin1String("entityClass")] = "entity"; entities[0] = entity; bad[QLatin1String("entities")] = entities; verifyRejected(bad);
    const auto unchanged = read(path);
    graph.first->setSize(-1, 40); CHECK(!Serialization::SceneSerializer::saveToFile(path.toStdString(), graph.scene, graph.camera)); CHECK(read(path) == unchanged);
    CHECK(!Serialization::SceneSerializer::saveToFile(temporary.filePath("missing/scene.pmproj").toStdString(), graph.scene, graph.camera));
}
void sceneLifecycle() {
    Graph graph; auto& scene = graph.scene;
    CHECK(!scene.canConnect(graph.second->getId(), "missing", graph.first->getId(), ""));
    CHECK(!scene.addConnection(graph.first->getId(), "", graph.first->getId(), ""));
    auto secondEdge = scene.addConnection(graph.first->getId(), "", graph.second->getId(), ""); CHECK(secondEdge);
    scene.removeConnection(300); CHECK(graph.first->findPort("", Canvas::PortDirection::Output)->isConnected);
    scene.removeConnection(secondEdge->getId()); CHECK(!graph.first->findPort("", Canvas::PortDirection::Output)->isConnected);
    CHECK(!graph.second->findPort("", Canvas::PortDirection::Input)->isConnected);
    CHECK(scene.addConnection(graph.first->getId(), "", graph.second->getId(), ""));
    scene.removeEntity(graph.second->getId()); CHECK(scene.getAllConnections().empty()); CHECK(!graph.first->findPort("", Canvas::PortDirection::Output)->isConnected);
    scene.clear(); CHECK(scene.getAllConnections().empty()); CHECK(scene.getTotalEntityCount() == 0); CHECK(scene.getSelectedCount() == 0);
    scene.addEntity(graph.first); CHECK(!graph.first->findPort("", Canvas::PortDirection::Output)->isConnected);
}
void undoDelete() {
    Graph graph;
    Commands::DeleteEntitiesCommand command(&graph.scene, {graph.first, graph.second});
    for (int i = 0; i < 3; ++i) {
        command.execute(); CHECK(graph.scene.getAllConnections().empty()); CHECK(!graph.scene.getEntity(graph.first->getId()));
        command.undo(); CHECK(graph.scene.getAllConnections().size() == 1); CHECK(graph.scene.getEntity(graph.first->getId()) == graph.first);
        CHECK(graph.first->getZOrder() == 17); CHECK(graph.first->findPort("", Canvas::PortDirection::Output)->isConnected);
    }
}
void legacyScene() {
    QTemporaryDir temporary; CHECK(temporary.isValid()); Graph graph;
    auto legacy = QJsonObject{{"version", 1}, {"camera", QJsonObject{{"posX", 0}, {"posY", 0}, {"zoom", 1}}},
        {"entities", QJsonArray{QJsonObject{{"id", 42}, {"type", 0}, {"title", "Image"}, {"zOrder", 9},
            {"x", 0}, {"y", 0}, {"width", 320}, {"height", 200}, {"filePath", "test.png"}, {"origWidth", 640}, {"origHeight", 400}}}}};
    const auto path = temporary.filePath("legacy.pmproj"); write(path, legacy);
    CHECK(Serialization::SceneSerializer::loadFromFile(path.toStdString(), graph.scene, graph.camera));
    CHECK(graph.scene.getTotalEntityCount() == 1); CHECK(graph.scene.getAllConnections().empty()); CHECK(graph.scene.getEntity(42)->getZOrder() == 9);
    auto entities = legacy[QLatin1String("entities")].toArray(); auto bad = entities[0].toObject(); bad[QLatin1String("type")] = 5; entities[0] = bad; legacy[QLatin1String("entities")] = entities; write(path, legacy);
    CHECK(!Serialization::SceneSerializer::loadFromFile(path.toStdString(), graph.scene, graph.camera)); CHECK(graph.scene.getEntity(42));
}
void workspaceRoundtrip() {
    for (const auto* name : {"all-node-types.PMC", "multi-tab.PMP"}) {
        const auto document = Document::ReactDocumentCodec::load(fixture(name)); CHECK(document);
        QString error; auto workspace = Document::ProjectWorkspace::create(*document.document, {1200, 800}, &error); CHECK(workspace); CHECK(error.isEmpty());
        CHECK(workspace->snapshot()); CHECK(workspace->snapshot().document->json() == document.document->json()); CHECK(!workspace->isModified());
        auto tab = workspace->activeTab(); tab->scene->selectAll();
        CHECK(tab->scene->getSelectedCount() == static_cast<size_t>(tab->sourceState[QLatin1String("nodes")].toArray().size()));
        CHECK(!workspace->isModified());
        if (workspace->tabs().size() > 1) {
            CHECK(workspace->tabs().size() == 3);
            const auto firstRenderId = workspace->tabs()[0]->nodeIds.value("node-1");
            CHECK(firstRenderId != workspace->tabs()[1]->nodeIds.value("node-1"));
            CHECK(workspace->activate("tab-1")); CHECK(workspace->isModified());
            CHECK(workspace->activate("tab-3")); CHECK(workspace->activate("tab-2")); CHECK(!workspace->isModified());
            CHECK(!workspace->activate("missing")); CHECK(workspace->activeTab()->id == "tab-2");
        }
        QTemporaryDir temporary; CHECK(temporary.isValid());
        CHECK(Document::ReactDocumentCodec::save(temporary.filePath(name), *workspace->snapshot().document));
        CHECK(Document::ReactDocumentCodec::load(temporary.filePath(name)).document->json() == document.document->json());
    }
}
void workspaceAddTab() {
    for (const auto* name : {"all-node-types.PMC", "multi-tab.PMP"}) {
        const auto document = Document::ReactDocumentCodec::load(fixture(name)); CHECK(document);
        auto workspace = Document::ProjectWorkspace::create(*document.document, {1200, 800}); CHECK(workspace);
        const auto originalTab = workspace->activeTab();
        const auto original = workspace->snapshot().document->json();
        const auto count = workspace->tabs().size();
        auto added = workspace->addTab("Новая вкладка 😀");
        CHECK(added && workspace->activeTab() == added); CHECK(workspace->tabs().size() == count + 1);
        CHECK(added->scene->getTotalEntityCount() == 0 && !added->history->canUndo()); CHECK(workspace->isModified());
        auto snapshot = workspace->snapshot(); CHECK(snapshot); CHECK(snapshot.document->format() == Document::Format::Project);
        CHECK(snapshot.document->canvas() == added->sourceState);
        CHECK(workspace->activate(originalTab->id));
        CHECK(workspace->snapshot().document->canvas() == originalTab->sourceState);
        const auto savedRoot = workspace->snapshot().document->json();
        if (document.document->format() == Document::Format::Project) {
            CHECK(savedRoot[QLatin1String("settings")] == original[QLatin1String("settings")]);
            CHECK(savedRoot[QLatin1String("catalogs")] == original[QLatin1String("catalogs")]);
            const auto tabs = savedRoot[QLatin1String("tabs")].toArray();
            for (qsizetype i = 0; i < static_cast<qsizetype>(count); ++i) CHECK(tabs[i] == original[QLatin1String("tabs")].toArray()[i]);
        } else CHECK(savedRoot[QLatin1String("tabs")].toArray()[0][QLatin1String("state")] == original);
        QTemporaryDir temp; CHECK(temp.isValid());
        CHECK(Document::ReactDocumentCodec::save(temp.filePath("new.PMP"), *workspace->snapshot().document));
        const auto reopened = Document::ReactDocumentCodec::load(temp.filePath("new.PMP")); CHECK(reopened);
        auto reloaded = Document::ProjectWorkspace::create(*reopened.document, {1200, 800}); CHECK(reloaded);
        CHECK(reloaded->tabs().size() == count + 1); CHECK(reloaded->snapshot().document->json() == savedRoot);
    }
}
void workspaceCreateText() {
    const auto source = Document::ReactDocumentCodec::load(fixture("multi-tab.PMP")); CHECK(source);
    auto workspace = Document::ProjectWorkspace::create(*source.document, {1200, 800}); CHECK(workspace);
    const auto original = workspace->snapshot().document->json(); const auto tab = workspace->activeTab();
    const auto count = tab->scene->getTotalEntityCount();
    auto text = workspace->addTextNode(false, {700, 450}); CHECK(text && text->supportsTextEditing());
    CHECK(text->getBounds().width == 460 && text->getBounds().height == 300 && text->getBounds().x == 470);
    CHECK(workspace->editText(text->sourceId(), "Новый текст 😀\nстрока 2"));
    auto note = workspace->addTextNode(true, {100, 300}); CHECK(note && note->supportsTextEditing());
    CHECK(note->getBounds().height == 660); CHECK(workspace->editText(note->sourceId(), "Заметка 😀"));
    CHECK(tab->scene->getTotalEntityCount() == count + 2);
    const auto changed = workspace->snapshot(); CHECK(changed);
    CHECK(changed.document->json()[QLatin1String("settings")] == original[QLatin1String("settings")]);
    for (int i = 0; i < 4; ++i) tab->history->undo();
    CHECK(workspace->snapshot().document->json() == original); CHECK(tab->scene->getTotalEntityCount() == count);
    for (int i = 0; i < 4; ++i) tab->history->redo();
    CHECK(workspace->snapshot().document->json() == changed.document->json());
    // Command objects must not own their parent tab (history -> command -> tab cycle).
    auto disposable = Document::ProjectWorkspace::create(*source.document, {1200, 800});
    std::weak_ptr<Document::WorkspaceTab> released = disposable->activeTab();
    CHECK(disposable->addTextNode(false, {0, 0})); disposable.reset(); CHECK(released.expired());
    Canvas::CanvasScene nativeScene; Canvas::CanvasCamera camera;
    auto node = std::make_shared<Canvas::NodeEntity>(1, Canvas::NodeKind::TextInput, "Text", Canvas::Rect{0, 0, 460, 300});
    nativeScene.addEntity(node); Commands::CommandHistory history;
    history.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(node, "Unicode 😀\nвторая строка"));
    QJsonObject encoded; CHECK(Serialization::SceneSerializer::encode(nativeScene, camera, encoded));
    Canvas::CanvasScene loaded; Canvas::CanvasCamera loadedCamera; CHECK(Serialization::SceneSerializer::decode(encoded, loaded, loadedCamera));
    CHECK(std::dynamic_pointer_cast<Canvas::NodeEntity>(loaded.getEntity(1))->getContentText() == node->getContentText());
    history.undo(); CHECK(node->getContentText().empty()); history.redo(); CHECK(node->getContentText() == "Unicode 😀\nвторая строка");
}
void workspaceEdit() {
    auto root = QJsonDocument::fromJson(read(fixture("multi-tab.PMP"))).object();
    auto tabs = root[QLatin1String("tabs")].toArray(); auto noteTabRecord = tabs[2].toObject();
    auto noteState = noteTabRecord[QLatin1String("state")].toObject(); auto noteNodes = noteState[QLatin1String("nodes")].toArray();
    auto noteRecord = noteNodes[0].toObject();
    auto originalPayload = QJsonDocument::fromJson(noteRecord[QLatin1String("value")].toString().toUtf8()).object();
    originalPayload["futurePayload"] = QJsonObject{{"nested", QJsonArray{false, QJsonObject{{"preserve", "exact"}}}}};
    originalPayload["references"] = QJsonArray{QJsonObject{{"id", "reference-1"}, {"url", "data:image/png;base64,reference-fixture"}, {"unknown", 12}}};
    noteRecord["value"] = QString::fromUtf8(QJsonDocument(originalPayload).toJson(QJsonDocument::Indented));
    noteNodes[0] = noteRecord; noteState["nodes"] = noteNodes; noteTabRecord["state"] = noteState; tabs[2] = noteTabRecord; root["tabs"] = tabs;
    const auto document = Document::ReactDocumentCodec::decode(QJsonDocument(root).toJson()); CHECK(document);
    auto workspace = Document::ProjectWorkspace::create(*document.document, {1200, 800}); CHECK(workspace);
    auto firstTab = workspace->activeTab();
    CHECK(workspace->editText("node-1", "Новый текст 😀")); CHECK(firstTab->history->canUndo()); CHECK(workspace->isModified());
    CHECK(workspace->snapshot().document->canvas()[QLatin1String("nodes")].toArray()[0][QLatin1String("value")].toString() == "Новый текст 😀");
    CHECK(workspace->activate("tab-3")); auto noteTab = workspace->activeTab();
    CHECK(!noteTab->history->canUndo()); CHECK(workspace->editText("node-19", "Заметка\nвторая строка"));
    const auto note = workspace->snapshot().document->canvas()[QLatin1String("nodes")].toArray()[0].toObject();
    const auto payload = QJsonDocument::fromJson(note[QLatin1String("value")].toString().toUtf8()).object(); CHECK(payload[QLatin1String("text")].toString() == "Заметка\nвторая строка");
    CHECK(payload[QLatin1String("references")].isArray()); CHECK(payload[QLatin1String("activeTab")].toString() == "note");
    CHECK(payload["references"] == originalPayload["references"]); CHECK(payload["futurePayload"] == originalPayload["futurePayload"]);
    noteTab->history->undo(); CHECK(!noteTab->history->canUndo());
    CHECK(workspace->activate("tab-2")); firstTab->history->undo(); CHECK(!workspace->isModified());
    CHECK(workspace->snapshot().document->json() == document.document->json());
    firstTab->history->redo(); CHECK(workspace->isModified());
    auto snapshot = workspace->snapshot(); CHECK(snapshot);
    CHECK(snapshot.document->json()[QLatin1String("settings")] == document.document->json()[QLatin1String("settings")]);
    CHECK(snapshot.document->json()[QLatin1String("catalogs")] == document.document->json()[QLatin1String("catalogs")]);
    workspace->markSaved(*snapshot.document); CHECK(!workspace->isModified());
    CHECK(!workspace->editText("node-2", "unsupported"));
    auto node = std::dynamic_pointer_cast<Document::ReactNodeEntity>(firstTab->scene->getEntity(firstTab->nodeIds.value("node-1"))); CHECK(node);
    CHECK(!node->isMovable());
}
void workspaceCamera() {
    auto root = QJsonDocument::fromJson(read(fixture("all-node-types.PMC"))).object();
    auto nodes = root[QLatin1String("nodes")].toArray(); auto record = nodes[0].toObject();
    record[QLatin1String("position")] = QJsonObject{{"x", 0.123456789123}, {"y", -0.987654321987}, {"futurePoint", true}}; nodes[0] = record; root[QLatin1String("nodes")] = nodes;
    const auto document = Document::ReactDocumentCodec::decode(QJsonDocument(root).toJson()); CHECK(document);
    auto workspace = Document::ProjectWorkspace::create(*document.document, {1200, 800}); CHECK(workspace);
    auto tab = workspace->activeTab();
    const auto p = tab->camera->worldToScreen(0, 0, 1200, 800); CHECK(std::abs(p.x + 123) < 0.001f); CHECK(std::abs(p.y - 456) < 0.001f);
    workspace->setViewport({1600, 1000}); CHECK(!workspace->isModified()); CHECK(workspace->snapshot().document->json() == root);
    const auto q = tab->camera->worldToScreen(0, 0, 1600, 1000); CHECK(std::abs(q.x + 123) < 0.001f); CHECK(std::abs(q.y - 456) < 0.001f);
    tab->camera->pan(100, -50);
    auto exported = workspace->snapshot(); CHECK(exported);
    const auto transform = exported.document->canvas()[QLatin1String("viewTransform")].toObject();
    CHECK(std::abs(transform[QLatin1String("translate")][QLatin1String("x")].toDouble() + 23) < 0.001);
    CHECK(std::abs(transform[QLatin1String("translate")][QLatin1String("y")].toDouble() - 406) < 0.001);
    const auto id = tab->nodeIds.value("node-1"); const auto entity = tab->scene->getEntity(id); CHECK(entity);
    auto b = entity->getBounds(); b.x += 100; tab->scene->updateEntityBounds(id, b);
    exported = workspace->snapshot(); CHECK(exported);
    const auto position = exported.document->canvas()[QLatin1String("nodes")].toArray()[0][QLatin1String("position")];
    CHECK(position[QLatin1String("y")].toDouble() == record[QLatin1String("position")][QLatin1String("y")].toDouble());
    CHECK(position[QLatin1String("futurePoint")].toBool());
}
void workspaceDelete() {
    const auto document = Document::ReactDocumentCodec::load(fixture("all-node-types.PMC")); CHECK(document);
    auto workspace = Document::ProjectWorkspace::create(*document.document, {1200, 800}); CHECK(workspace);
    auto tab = workspace->activeTab(); const auto id = tab->nodeIds.value("node-1");
    tab->history->executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(tab->scene.get(), std::vector{tab->scene->getEntity(id)}));
    auto state = workspace->snapshot(); CHECK(state);
    CHECK(state.document->canvas()[QLatin1String("nodes")].toArray().size() == 26); CHECK(state.document->canvas()[QLatin1String("connections")].toArray().size() == 1);
    CHECK(state.document->canvas()[QLatin1String("groups")].toArray()[0][QLatin1String("nodeIds")].toArray().size() == 1);
    CHECK(state.document->canvas()[QLatin1String("fullSizeImageCache")] == document.document->canvas()[QLatin1String("fullSizeImageCache")]);
    tab->history->undo(); CHECK(workspace->snapshot().document->json() == document.document->json());
    tab->history->redo(); CHECK(workspace->snapshot().document->canvas()[QLatin1String("nodes")].toArray().size() == 26);
    tab->history->undo();
    std::vector<std::shared_ptr<Canvas::CanvasEntity>> all;
    for (const auto& [entityId, entity] : tab->scene->getAllEntities()) all.push_back(entity);
    tab->history->executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(tab->scene.get(), all));
    state = workspace->snapshot(); CHECK(state);
    CHECK(state.document->canvas()[QLatin1String("nodes")].toArray().isEmpty());
    CHECK(state.document->canvas()[QLatin1String("groups")].toArray().isEmpty());
    CHECK(state.document->canvas()[QLatin1String("connections")].toArray().isEmpty());
    tab->history->undo(); CHECK(workspace->snapshot().document->json() == document.document->json());
}
void workspaceValidation() {
    auto root = QJsonDocument::fromJson(read(fixture("all-node-types.PMC"))).object();
    auto nodes = root[QLatin1String("nodes")].toArray(); auto node = nodes[0].toObject(); node[QLatin1String("type")] = "FUTURE_NODE"; nodes[0] = node; root[QLatin1String("nodes")] = nodes;
    auto decoded = Document::ReactDocumentCodec::decode(QJsonDocument(root).toJson()); CHECK(decoded);
    auto workspace = Document::ProjectWorkspace::create(*decoded.document, {1200, 800}); CHECK(workspace); CHECK(!workspace->warnings().isEmpty());
    CHECK(workspace->snapshot().document->json() == root);
    auto edges = root[QLatin1String("connections")].toArray(); auto edge = edges[0].toObject(); edge[QLatin1String("toNodeId")] = "missing"; edge[QLatin1String("futureEdge")] = QJsonObject{{"untouched", true}};
    edges[0] = edge; root[QLatin1String("connections")] = edges;
    decoded = Document::ReactDocumentCodec::decode(QJsonDocument(root).toJson()); CHECK(decoded);
    workspace = Document::ProjectWorkspace::create(*decoded.document, {1200, 800}); CHECK(workspace); CHECK(workspace->snapshot().document->json() == root);
    nodes = root[QLatin1String("nodes")].toArray(); node = nodes[0].toObject(); node[QLatin1String("width")] = 1e30; nodes[0] = node; root[QLatin1String("nodes")] = nodes;
    decoded = Document::ReactDocumentCodec::decode(QJsonDocument(root).toJson()); CHECK(decoded);
    QString error; CHECK(!Document::ProjectWorkspace::create(*decoded.document, {1200, 800}, &error)); CHECK(!error.isEmpty());
    CHECK(workspace->snapshot().document->json()[QLatin1String("nodes")] != root[QLatin1String("nodes")]);
}
int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
    try {
        CHECK(argc == 2); const std::string scenario = argv[1];
        if (scenario == "react_roundtrip") reactRoundtrip();
        else if (scenario == "react_mutation") reactMutation();
        else if (scenario == "react_validation") reactValidation();
        else if (scenario == "native_roundtrip") nativeRoundtrip();
        else if (scenario == "native_validation") nativeValidation();
        else if (scenario == "native_formats") nativeFormats();
        else if (scenario == "node_header_commands") nodeHeaderCommands();
        else if (scenario == "scene_lifecycle") sceneLifecycle();
        else if (scenario == "undo_delete") undoDelete();
        else if (scenario == "legacy_scene") legacyScene();
        else if (scenario == "workspace_roundtrip") workspaceRoundtrip();
        else if (scenario == "workspace_edit") workspaceEdit();
        else if (scenario == "workspace_add_tab") workspaceAddTab();
        else if (scenario == "workspace_create_text") workspaceCreateText();
        else if (scenario == "workspace_camera") workspaceCamera();
        else if (scenario == "workspace_delete") workspaceDelete();
        else if (scenario == "workspace_validation") workspaceValidation();
        else throw std::runtime_error("Unknown scenario");
        std::cout << "PASS " << scenario << '\n'; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
