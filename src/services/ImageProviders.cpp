#include "ImageExecutionService.h"
#include "GeminiClient.h"
#include "ComfyImageProvider.h"
#include <QStandardPaths>
namespace Services {
ImageExecutionService& ImageExecutionService::instance() {
    static ImageExecutionService service(GenerationQueue::instance());
    static const bool initialized=[&]{
        service.registerProvider("gemini",[](const ImageRequest& request,GenerationQueue::Done done){return GeminiClient::instance().dispatchImage(request,std::move(done));},
            [](ImageRequest& r){if(r.model.isEmpty() || r.model=="imagen-3.0-generate-002")r.model="gemini-2.5-flash-image";});
        static ComfyProfileRegistry profiles(service,QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        return true;
    }();
    (void)initialized;return service;
}
}
