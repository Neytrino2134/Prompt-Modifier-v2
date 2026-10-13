int runPixFlowIntegrationTests(int argc, char **argv);
int runReactImportContracts(int argc, char **argv);
int runPromptLibraryContracts(int argc, char **argv);
int runMaskRasterContracts(int argc, char **argv);
int runImagePayloadContracts(int argc, char **argv);
int runGraphExecutionContracts(int argc, char **argv);
int runEditorDocumentContracts(int argc, char **argv);
int runComfyTripoContracts(int argc, char **argv);
#include "ImageContractStages.h"
int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "ComfyTripo")
        return runComfyTripoContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "EditorDocument")
        return runEditorDocumentContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "GraphExecution")
        return runGraphExecutionContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "ImagePayload")
        return runImagePayloadContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "MaskRaster")
        return runMaskRasterContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "PromptLibrary")
        return runPromptLibraryContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "ReactImport")
        return runReactImportContracts(argc, argv);
    if (argc > 1 && std::string(argv[1]) == "PixFlow")
        return runPixFlowIntegrationTests(argc, argv);
    QApplication app(argc, argv);
    try {
        ImageContractFixture fixture;
        ImagePayloadContracts(fixture);
        ImageSceneRoundTripContracts(fixture);
        ImageEditorPlanningContracts(fixture);
        ImageRasterInteractionContracts(fixture);
        ImageSceneMutationContracts(fixture);
        ImageLibraryExportContracts(fixture);
        ImageModelTransportContracts(fixture);
        ImageReactImportContracts(fixture);
        ImageGraphLifecycleContracts(fixture);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
