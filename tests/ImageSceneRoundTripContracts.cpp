#include "ImageContractStages.h"
void ImageSceneRoundTripContracts(ImageContractFixture &fixture) {
    auto &path = fixture.path;
    auto &camera = fixture.camera;
    auto &scene = fixture.scene;
    auto &loaded = fixture.loaded;
    auto &loadedCamera = fixture.loadedCamera;
    auto &node = fixture.node;
    auto &restored = fixture.restored;
    auto &lifetime = fixture.lifetime;
    node = Canvas::NodeFactory::createImageEditorNode(900, 10, 20);
    node->setEditorInputImages({path.toStdString()});
    node->setEditorInputImagesB({path.toStdString()});
    node->setEditorOutputImages({"one.png", "two.png"});
    node->setBounds({10, 20, 1250, 810});
    node->setPinned(true);
    node->setBatchApiMode(true);
    node->setAutoDownload(true);
    node->setProperty("active_task_ids", "transient");
    node->setProperty("generation_token", "stable-origin");
    scene.addEntity(node);
    check(scene.generateId() > 900, "loaded ID collides with new node");
    lifetime = scene.lifetime();
    auto data = Serialization::SceneSerializer::serializeToByteArray(scene, camera);
    check(Serialization::SceneSerializer::deserializeFromByteArray(data, loaded, loadedCamera),
          "scene load failed");
    restored = std::dynamic_pointer_cast<Canvas::NodeEntity>(loaded.getEntity(900));
    check(restored && restored->getEditorOutputImages().size() == 2 &&
              restored->getEditorInputImages().size() == 1,
          "editor assets lost");
    check(restored->getEditorInputImagesB().size() == 1, "source B references lost");
    check(restored->getBounds().width == 1250 && restored->isPinned() && restored->isBatchApiMode() &&
              restored->isAutoDownload(),
          "editor flags or size lost");
    check(restored->getProperty("active_task_ids", "").empty() &&
              restored->getProperty("generation_token", "") == "stable-origin",
          "transient tasks persisted or origin lost");
}
