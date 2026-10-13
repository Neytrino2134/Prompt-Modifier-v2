#include "ImageContractStages.h"
void ImageSceneMutationContracts(ImageContractFixture &fixture) {
    auto &scene = fixture.scene;
    auto &loaded = fixture.loaded;
    auto &loadedCamera = fixture.loadedCamera;
    auto &restored = fixture.restored;
    auto &lifetime = fixture.lifetime;
    scene.clear();
    check(lifetime.expired(), "clear did not invalidate old graph execution");
    const auto saved = Serialization::SceneSerializer::serializeToByteArray(loaded, loadedCamera);
    check(!Serialization::SceneSerializer::deserializeFromByteArray("{\"version\":3}", loaded, loadedCamera),
          "invalid canvas accepted");
    check(saved == Serialization::SceneSerializer::serializeToByteArray(loaded, loadedCamera),
          "invalid canvas erased current data");
    const auto version = restored->getVersion();
    restored->setContentText("cache changed");
    check(restored->getVersion() > version, "data setter failed to invalidate rendered texture");
    const auto stable = restored->getVersion();
    restored->setContentText("cache changed");
    check(restored->getVersion() == stable, "unchanged data invalidated texture");
}
