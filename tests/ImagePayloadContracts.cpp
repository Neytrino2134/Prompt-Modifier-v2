#include "ImageContractStages.h"
void ImagePayloadContracts(ImageContractFixture &fixture) {
    auto &dir = fixture.dir;
    auto &path = fixture.path;
    auto &error = fixture.error;
    Services::ImageRequest r;
    r.prompt = "Replace selected area";
    r.images << path;
    r.maskPath = path;
    auto payload = Services::GeminiClient::buildImagePayload(r, &error);
    check(error.isEmpty(), "valid editor rejected");
    auto parts = payload["contents"].toArray()[0].toObject()["parts"].toArray();
    check(parts.size() == 4 && parts[1].toObject().contains("text"), "mask has no distinct role instruction");
    check(!payload["generationConfig"].toObject()["imageConfig"].toObject().contains("imageSize"),
          "Flash 2.5 received unsupported resolution");
    r.model = "gemini-3-pro-image-preview";
    r.resolution = "4K";
    payload = Services::GeminiClient::buildImagePayload(r, &error);
    check(payload["generationConfig"].toObject()["imageConfig"].toObject()["imageSize"].toString() == "4K",
          "Pro resolution lost");
    Services::BatchImageItem a;
    a.key = "frame-0";
    a.request = r;
    Services::BatchImageItem b = a;
    b.key = "frame-1";
    b.frame = 1;
    auto batch = Services::BatchImageService::buildPayload({a, b}, "Fixture", &error);
    check(error.isEmpty() && batch["batch"]
                                     .toObject()["inputConfig"]
                                     .toObject()["requests"]
                                     .toObject()["requests"]
                                     .toArray()
                                     .size() == 2,
          "batch request contract failed");
    Services::BatchImageService::buildPayload({a, a}, "Duplicate", &error);
    check(!error.isEmpty(), "duplicate batch keys accepted");
    r.images << dir.path() + "/missing.png";
    Services::GeminiClient::buildImagePayload(r, &error);
    check(!error.isEmpty(), "missing image silently omitted");
}
