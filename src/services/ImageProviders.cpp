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
        ComfyOptions options;const auto root=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/comfy-local/";
        options.journalPath=root+"jobs.json";options.outputDirectory=root+"originals";
        static ComfyImageProvider comfy(options);comfy.attach(service,"comfy-local","comfy-local-gpu");
        return true;
    }();
    (void)initialized;return service;
}
}
