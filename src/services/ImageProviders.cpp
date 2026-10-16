#include "ModelCatalog.h"
#include "OpenAiImageProvider.h"
#include "ImageExecutionService.h"
#include "GeminiClient.h"
#include "ComfyImageProvider.h"
#include <QStandardPaths>
namespace Services {
ImageExecutionService& ImageExecutionService::instance() {
    static ImageExecutionService service(GenerationQueue::instance());
    static const bool initialized=[&]{
        service.registerProvider("gemini",[](const ImageRequest& request,GenerationQueue::Done done){return GeminiClient::instance().dispatchImage(request,std::move(done));},
            [](ImageRequest& r){r.model=Models::normalize(r.model);});
        service.registerResultProvider("openai",OpenAiImageProvider::dispatch,{},true,OpenAiImageProvider::snapshot);
        static ComfyProfileRegistry profiles(service,QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        return true;
    }();
    (void)initialized;return service;
}
}
