#pragma once
#include "ImageContractSupport.h"

struct ImageContractFixture {
    QTemporaryDir dir;
    QImage image;
    QString path;
    QString error;
    QString sampleTxt;
    Canvas::CanvasCamera camera;
    Canvas::CanvasScene scene;
    Canvas::CanvasScene loaded;
    Canvas::CanvasCamera loadedCamera;
    std::shared_ptr<Canvas::NodeEntity> node;
    std::shared_ptr<Canvas::NodeEntity> restored;
    std::shared_ptr<Canvas::NodeEntity> editor;
    std::weak_ptr<int> lifetime;
    ImageContractFixture() : image(16, 12, QImage::Format_RGB32), path(dir.path() + "/image.png") {
        image.fill(Qt::white);
        check(image.save(path), "fixture write failed");
    }
};
void ImagePayloadContracts(ImageContractFixture &fixture);
void ImageSceneRoundTripContracts(ImageContractFixture &fixture);
void ImageEditorPlanningContracts(ImageContractFixture &fixture);
void ImageRasterInteractionContracts(ImageContractFixture &fixture);
void ImageSceneMutationContracts(ImageContractFixture &fixture);
void ImageLibraryExportContracts(ImageContractFixture &fixture);
void ImageModelTransportContracts(ImageContractFixture &fixture);
void ImageReactImportContracts(ImageContractFixture &fixture);
void ImageGraphLifecycleContracts(ImageContractFixture &fixture);
