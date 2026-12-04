# Contract and UI tests; one QApplication per process.
if(BUILD_TESTING)
    qt_add_executable(LocalizationTests tests/LocalizationTests.cpp)
    qt_add_resources(LocalizationTests localization_catalog
        PREFIX "/i18n" BASE "resources/i18n" FILES resources/i18n/en-ru.tsv)
    target_link_libraries(LocalizationTests PRIVATE ShortcutSystem)
    if(MSVC)
        target_compile_options(LocalizationTests PRIVATE /utf-8)
    endif()
    add_test(NAME localization_tabs_idle COMMAND LocalizationTests -platform offscreen)
    set_tests_properties(localization_tabs_idle PROPERTIES TIMEOUT 10 ENVIRONMENT
        "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::Core>/../plugins/platforms;PATH=$<TARGET_FILE_DIR:Qt6::Core>\;$ENV{PATH}")

    add_executable(TooltipTests tests/TooltipTests.cpp src/app/StyledTooltip.cpp src/app/StyledTooltip.h)
    target_include_directories(TooltipTests PRIVATE src)
    target_link_libraries(TooltipTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
    if(MSVC)
        target_compile_options(TooltipTests PRIVATE /utf-8)
        target_compile_definitions(TooltipTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME immediate_tooltip_placement COMMAND TooltipTests)
    set_tests_properties(immediate_tooltip_placement PROPERTIES TIMEOUT 15 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(CanvasSelectionTests tests/CanvasSelectionTests.cpp
        src/canvas/CanvasSelectionActions.cpp src/canvas/CanvasEntity.cpp
        src/canvas/ImageEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES} src/canvas/CanvasScene.cpp
        src/canvas/SpatialIndex.cpp src/commands/CommandHistory.cpp src/commands/EntityCommands.cpp)
    target_include_directories(CanvasSelectionTests PRIVATE src)
    target_link_libraries(CanvasSelectionTests PRIVATE Qt6::Core Qt6::Gui)
    if(MSVC)
        target_compile_options(CanvasSelectionTests PRIVATE /utf-8)
        target_compile_definitions(CanvasSelectionTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME canvas_selection_actions COMMAND CanvasSelectionTests)
    set_tests_properties(canvas_selection_actions PROPERTIES TIMEOUT 30
        ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(SpeechTranscriptionTests tests/SpeechTranscriptionTests.cpp)
    target_include_directories(SpeechTranscriptionTests PRIVATE src)
    target_link_libraries(SpeechTranscriptionTests PRIVATE Qt6::Core Qt6::Network)
    if(MSVC)
        target_compile_options(SpeechTranscriptionTests PRIVATE /utf-8)
    endif()
    add_test(NAME speech_transcription_protocol COMMAND SpeechTranscriptionTests)
    add_executable(NodeRenderingTests tests/NodeRenderingTests.cpp
        tests/NodeFingerprintTests.cpp
        ${NODE_UI_RENDERING_SOURCES} src/rendering/TextureManager.cpp
        src/services/PreviewImageCache.cpp
        ${NODE_LAYOUT_REFACTOR_SOURCES} src/canvas/CanvasTextDocument.cpp
        ${CANVAS_TEXT_CONTROLLER_REFACTOR_SOURCES} src/canvas/CanvasTextController.h
        src/canvas/CanvasEntity.cpp src/canvas/ImageEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES}
        ${NODE_FACTORY_REFACTOR_SOURCES} src/canvas/CanvasScene.cpp src/canvas/CanvasCamera.cpp
        src/canvas/SpatialIndex.cpp
        src/core/chat/ChatNodeState.cpp ${TEXT_NODE_STATES_REFACTOR_SOURCES}
        src/core/sequence/SequenceNodeStates.cpp src/core/batch/BatchPrepareNodeState.cpp)
    target_link_libraries(NodeRenderingTests PRIVATE GlbViewer)
    target_include_directories(NodeRenderingTests PRIVATE src)
    target_compile_definitions(NodeRenderingTests PRIVATE PM_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(NodeRenderingTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg d3d11)
    if(MSVC)
        target_compile_options(NodeRenderingTests PRIVATE /utf-8)
        target_compile_definitions(NodeRenderingTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME node_rendering_pixel_contracts COMMAND NodeRenderingTests --compare
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/node-rendering-baseline.json")
    set_tests_properties(node_rendering_pixel_contracts PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;QT_FONT_DPI=96;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(ImageExecutionTests tests/ImageExecutionTests.cpp src/services/ImageExecutionService.cpp src/services/GenerationQueue.cpp src/services/GenerationQueue.h)
    target_include_directories(ImageExecutionTests PRIVATE src)
    target_link_libraries(ImageExecutionTests PRIVATE Qt6::Core)
    if(MSVC)
        target_compile_options(ImageExecutionTests PRIVATE /utf-8)
    endif()
    add_test(NAME shared_image_execution COMMAND ImageExecutionTests)
    set_tests_properties(shared_image_execution PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(ComfyProtocolTests tests/ComfyProtocolTests.cpp
        ${COMFY_PROVIDER_SOURCES} src/services/ImageExecutionService.cpp src/services/GenerationQueue.cpp src/services/GenerationQueue.h
        src/core/assets/AssetStore.cpp
        src/services/ComfyWorkflow.cpp src/services/ComfyClient.cpp src/services/ComfyClient.h)
    target_include_directories(ComfyProtocolTests PRIVATE src)
    target_link_libraries(ComfyProtocolTests PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
    target_compile_definitions(ComfyProtocolTests PRIVATE PM_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options(ComfyProtocolTests PRIVATE /utf-8)
    endif()
    add_test(NAME comfy_http_protocol COMMAND ComfyProtocolTests)
    set_tests_properties(comfy_http_protocol PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(ClipboardHistoryTests tests/ClipboardHistoryTests.cpp src/services/ClipboardHistory.cpp src/services/ClipboardHistory.h)
    target_include_directories(ClipboardHistoryTests PRIVATE src)
    target_link_libraries(ClipboardHistoryTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
    if(WIN32)
        target_link_libraries(ClipboardHistoryTests PRIVATE user32)
    endif()
    add_test(NAME clipboard_history COMMAND ClipboardHistoryTests)
    set_tests_properties(clipboard_history PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(GenerationStatisticsTests tests/GenerationStatisticsTests.cpp src/services/GenerationStatistics.cpp src/services/GenerationStatistics.h src/services/GenerationQueue.cpp src/services/GenerationQueue.h)
    target_include_directories(GenerationStatisticsTests PRIVATE src)
    target_link_libraries(GenerationStatisticsTests PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME generation_statistics COMMAND GenerationStatisticsTests)
    add_executable(GenerationQueueTests tests/GenerationQueueTests.cpp src/services/GenerationQueue.h src/services/GenerationQueue.cpp)
    target_include_directories(GenerationQueueTests PRIVATE src)
    target_link_libraries(GenerationQueueTests PRIVATE Qt6::Core)
    if(MSVC)
        target_compile_options(GenerationQueueTests PRIVATE /utf-8)
    endif()
    add_test(NAME generation_queue_lifecycle COMMAND GenerationQueueTests)
    add_executable(ImageContractTests ${IMAGE_CONTRACT_TESTS_REFACTOR_SOURCES} ${NODE_LAYOUT_REFACTOR_SOURCES}
        ${IMAGE_EXECUTION_SOURCES}
        ${COMFY_PROVIDER_SOURCES} src/services/ComfyClient.cpp src/services/ComfyClient.h src/services/ComfyWorkflow.cpp src/core/assets/AssetStore.cpp
        src/services/PromptLibrary.cpp src/services/PromptLibrary.h
        src/services/FrameExport.cpp src/services/FrameExport.h
        src/services/PreviewImageCache.cpp src/services/PreviewImageCache.h
        src/services/ThumbnailCache.cpp src/services/ThumbnailCache.h
        src/app/ImageViewerModal.cpp src/app/ImageViewerModal.h ${VECTOR_ICON_SOURCES}
        src/app/ImageEditorSettingsDialog.cpp src/app/ImageEditorSettingsDialog.h
        src/app/PromptLibraryDialog.cpp src/app/PromptLibraryDialog.h
        ${IMAGE_EDITOR_MODAL_SOURCES}
        src/app/ThreeDViewerModal.cpp src/app/ThreeDViewerModal.h
        ${COMFY_WORKFLOW_MODAL_REFACTOR_SOURCES} src/app/ComfyWorkflowModal.h
        src/core/chat/ChatNodeState.h src/core/chat/ChatNodeState.cpp
        src/core/text/TextNodeStates.h ${TEXT_NODE_STATES_REFACTOR_SOURCES}
        src/core/sequence/SequenceNodeStates.h src/core/sequence/SequenceNodeStates.cpp
        src/core/batch/BatchPrepareNodeState.h src/core/batch/BatchPrepareNodeState.cpp
        src/services/Batch3DExecutionService.h src/services/Batch3DExecutionService.cpp
        src/services/GeminiChatService.h src/services/GeminiChatService.cpp
        src/services/TripoClient.cpp src/services/TripoClient.h
        src/services/ThreeDProvider.h src/services/ThreeDProviders.cpp src/services/TripoProvider.h src/services/TripoProvider.cpp src/services/TokenHub3DClient.h src/services/TokenHub3DClient.cpp src/services/TokenHub3DProvider.h src/services/TokenHub3DProvider.cpp

        ${GRAPH_EXECUTION_ENGINE_REFACTOR_SOURCES} src/services/GraphExecutionEngine.h
        src/services/AudioService.cpp src/services/AudioService.h
        ${GEMINI_CLIENT_REFACTOR_SOURCES} src/services/GeminiClient.h
        src/services/GenerationQueue.cpp src/services/GenerationQueue.h
        ${BATCH_IMAGE_SERVICE_REFACTOR_SOURCES} src/services/BatchImageService.h
        src/services/ImageEditorPlan.h src/services/ImageEditorPlan.cpp src/services/ImageInputService.cpp src/services/ImageInputService.h
        src/services/ImageProcessing.h src/services/ImageProcessing.cpp
        src/services/LogService.cpp src/services/LogService.h
        src/canvas/CanvasEntity.cpp src/canvas/ImageEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES}
        ${NODE_FACTORY_REFACTOR_SOURCES} src/canvas/CanvasScene.cpp src/canvas/CanvasCamera.cpp
        src/canvas/SpatialIndex.cpp ${SCENE_SERIALIZER_REFACTOR_SOURCES})
    target_link_libraries(ImageContractTests PRIVATE GlbViewer)
    target_include_directories(ImageContractTests PRIVATE src)
    target_link_libraries(ImageContractTests PRIVATE PixFlowEditor Qt6::Svg Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network winmm)
    if(MSVC)
        target_compile_options(ImageContractTests PRIVATE /utf-8)
        target_compile_definitions(ImageContractTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME pixflow_modal_integration COMMAND ImageContractTests PixFlow)
    set_tests_properties(pixflow_modal_integration PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME image_and_document_contracts COMMAND ImageContractTests)
    add_test(NAME supplemental_comfytripo_contracts COMMAND ImageContractTests ComfyTripo)
    set_tests_properties(supplemental_comfytripo_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME supplemental_editordocument_contracts COMMAND ImageContractTests EditorDocument)
    set_tests_properties(supplemental_editordocument_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME supplemental_graphexecution_contracts COMMAND ImageContractTests GraphExecution)
    set_tests_properties(supplemental_graphexecution_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME supplemental_imagepayload_contracts COMMAND ImageContractTests ImagePayload)
    set_tests_properties(supplemental_imagepayload_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME supplemental_maskraster_contracts COMMAND ImageContractTests MaskRaster)
    set_tests_properties(supplemental_maskraster_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME supplemental_promptlibrary_contracts COMMAND ImageContractTests PromptLibrary)
    set_tests_properties(supplemental_promptlibrary_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME supplemental_reactimport_contracts COMMAND ImageContractTests ReactImport)
    set_tests_properties(supplemental_reactimport_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    set_tests_properties(image_and_document_contracts PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(BatchProtocolTests tests/BatchProtocolTests.cpp
        ${IMAGE_EXECUTION_SOURCES}
        ${COMFY_PROVIDER_SOURCES} src/services/ComfyClient.cpp src/services/ComfyClient.h src/services/ComfyWorkflow.cpp src/core/assets/AssetStore.cpp
        src/core/batch/BatchPrepareNodeState.h src/core/batch/BatchPrepareNodeState.cpp
        src/services/Batch3DExecutionService.h src/services/Batch3DExecutionService.cpp
        src/services/TripoClient.cpp src/services/TripoClient.h
        src/services/ThreeDProvider.h src/services/ThreeDProviders.cpp src/services/TripoProvider.h src/services/TripoProvider.cpp src/services/TokenHub3DClient.h src/services/TokenHub3DClient.cpp src/services/TokenHub3DProvider.h src/services/TokenHub3DProvider.cpp
        ${BATCH_IMAGE_SERVICE_REFACTOR_SOURCES} src/services/BatchImageService.h
        ${GEMINI_CLIENT_REFACTOR_SOURCES} src/services/GeminiClient.h
        src/services/GenerationQueue.cpp src/services/GenerationQueue.h
        src/services/ImageProcessing.cpp src/services/ImageProcessing.h
        src/services/LogService.cpp src/services/LogService.h)
    target_include_directories(BatchProtocolTests PRIVATE src)
    target_link_libraries(BatchProtocolTests PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Svg)
    if(MSVC)
        target_compile_options(BatchProtocolTests PRIVATE /utf-8)
        target_compile_definitions(BatchProtocolTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME batch_http_protocol COMMAND BatchProtocolTests)
    set_tests_properties(batch_http_protocol PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(InNodeTextEditorTests tests/InNodeTextEditorTests.cpp
        tests/InNodeTextGeometryTests.cpp
        tests/InNodeTextInteractionTests.cpp
        tests/InNodeFamilyEditingTests.cpp
        ${NODE_LAYOUT_REFACTOR_SOURCES} src/canvas/NodeLayout.h
        src/canvas/CanvasTextDocument.cpp src/canvas/CanvasTextDocument.h
        ${CANVAS_TEXT_CONTROLLER_REFACTOR_SOURCES} src/canvas/CanvasTextController.h
        src/canvas/CanvasEntity.cpp src/canvas/ImageEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES}
        ${NODE_FACTORY_REFACTOR_SOURCES} src/canvas/CanvasScene.cpp src/canvas/CanvasCamera.cpp
        src/core/chat/ChatNodeState.cpp src/core/chat/ChatNodeState.h
        ${TEXT_NODE_STATES_REFACTOR_SOURCES} src/core/text/TextNodeStates.h
        src/core/sequence/SequenceNodeStates.cpp src/core/sequence/SequenceNodeStates.h
        src/core/batch/BatchPrepareNodeState.cpp src/core/batch/BatchPrepareNodeState.h
        src/canvas/SpatialIndex.cpp)
    target_include_directories(InNodeTextEditorTests PRIVATE src)
    target_link_libraries(InNodeTextEditorTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
    if(MSVC)
        target_compile_options(InNodeTextEditorTests PRIVATE /utf-8 /UNDEBUG)
        target_compile_definitions(InNodeTextEditorTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME in_node_text_editor COMMAND InNodeTextEditorTests)
    set_tests_properties(in_node_text_editor PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(TripoProtocolTests tests/TripoProtocolTests.cpp src/services/TripoClient.cpp src/services/TripoClient.h)
    target_link_libraries(TripoProtocolTests PRIVATE GlbViewer)
    target_include_directories(TripoProtocolTests PRIVATE src)
    target_link_libraries(TripoProtocolTests PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
    if(MSVC)
        target_compile_options(TripoProtocolTests PRIVATE /utf-8)
    endif()
    add_test(NAME tripo_http_protocol COMMAND TripoProtocolTests)
    set_tests_properties(tripo_http_protocol PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(ImageViewerInteractionTests tests/ImageViewerInteractionTests.cpp
        src/app/ImageViewerModal.cpp src/app/ImageViewerModal.h ${VECTOR_ICON_SOURCES})
    target_include_directories(ImageViewerInteractionTests PRIVATE src)
    target_link_libraries(ImageViewerInteractionTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
    if(MSVC)
        target_compile_options(ImageViewerInteractionTests PRIVATE /utf-8)
        target_compile_definitions(ImageViewerInteractionTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME image_viewer_interaction COMMAND ImageViewerInteractionTests)
    set_tests_properties(image_viewer_interaction PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(GlassSurfaceTests tests/GlassSurfaceTests.cpp)
    target_include_directories(GlassSurfaceTests PRIVATE src)
    target_link_libraries(GlassSurfaceTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
    if(MSVC)
        target_compile_options(GlassSurfaceTests PRIVATE /utf-8 /UNDEBUG)
    endif()
    add_test(NAME glass_qt_surfaces COMMAND GlassSurfaceTests)
    set_tests_properties(glass_qt_surfaces PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(GlassRenderingTests tests/GlassRenderingTests.cpp src/rendering/ShaderManager.cpp)
    target_include_directories(GlassRenderingTests PRIVATE src)
    target_link_libraries(GlassRenderingTests PRIVATE d3d11 dxgi d3dcompiler)
    if(MSVC)
        target_compile_options(GlassRenderingTests PRIVATE /utf-8 /UNDEBUG)
        target_compile_definitions(GlassRenderingTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME glass_rendering COMMAND GlassRenderingTests)
    set_tests_properties(glass_rendering PROPERTIES TIMEOUT 30)
    add_executable(StoragePathsTests tests/StoragePathsTests.cpp)
    target_include_directories(StoragePathsTests PRIVATE src)
    target_link_libraries(StoragePathsTests PRIVATE Qt6::Core Qt6::Gui)
    if(MSVC)
        target_compile_options(StoragePathsTests PRIVATE /utf-8)
    endif()
    add_test(NAME storage_paths COMMAND StoragePathsTests)
    set_tests_properties(storage_paths PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(NotificationCenterTests tests/NotificationCenterTests.cpp)
    target_include_directories(NotificationCenterTests PRIVATE src)
    target_link_libraries(NotificationCenterTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
    if(MSVC)
        target_compile_options(NotificationCenterTests PRIVATE /utf-8)
    endif()
    add_test(NAME canvas_notifications COMMAND NotificationCenterTests)
    set_tests_properties(canvas_notifications PROPERTIES TIMEOUT 15 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(CanvasHistoryTests tests/CanvasHistoryTests.cpp
        src/canvas/CanvasEntity.cpp src/canvas/ImageEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES}
        src/canvas/CanvasScene.cpp src/canvas/SpatialIndex.cpp src/commands/CommandHistory.cpp
        src/commands/EntityCommands.cpp src/commands/ConnectionCommands.cpp)
    target_include_directories(CanvasHistoryTests PRIVATE src)
    target_link_libraries(CanvasHistoryTests PRIVATE Qt6::Core Qt6::Gui)
    if(MSVC)
        target_compile_options(CanvasHistoryTests PRIVATE /utf-8)
        target_compile_definitions(CanvasHistoryTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME canvas_undo_redo COMMAND CanvasHistoryTests)
    set_tests_properties(canvas_undo_redo PROPERTIES TIMEOUT 15 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(CaptureOverlayTests tests/CaptureOverlayTests.cpp
        src/pixflow/capture/CaptureOverlayWidget.cpp src/pixflow/capture/CaptureOverlayWidget.h
        src/pixflow/capture/ScreenCaptureEngine.cpp)
    target_include_directories(CaptureOverlayTests PRIVATE src)
    target_link_libraries(CaptureOverlayTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets user32 gdi32)
    if(MSVC)
        target_compile_options(CaptureOverlayTests PRIVATE /utf-8)
        target_compile_definitions(CaptureOverlayTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME screenshot_mini_editor COMMAND CaptureOverlayTests)
    set_tests_properties(screenshot_mini_editor PROPERTIES TIMEOUT 20 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_test(NAME native_text_input_ui COMMAND PromptModifier2 --smoke-test --text-input-only)
    set_tests_properties(native_text_input_ui PROPERTIES TIMEOUT 30)
    add_test(NAME native_workspace_smoke COMMAND PromptModifier2 --smoke-test)
    add_test(NAME generation_panels_smoke COMMAND PromptModifier2 --smoke-test --generation-panels-only)
    add_test(NAME editor_batch_routing_smoke COMMAND PromptModifier2 --smoke-test --editor-batch-routing-only)
    add_test(NAME image_toolbar_smoke COMMAND PromptModifier2 --smoke-test --image-toolbar-only)
    add_test(NAME image_input_manifest_smoke COMMAND PromptModifier2 --smoke-test --image-manifest-only)
    add_test(NAME clipboard_download_sorter_ui COMMAND PromptModifier2 --smoke-test --download-sorter-only)
    set_tests_properties(clipboard_download_sorter_ui PROPERTIES TIMEOUT 30)
    add_test(NAME glb_node_smoke COMMAND PromptModifier2 --smoke-test --glb-node-only)
    set_tests_properties(native_workspace_smoke generation_panels_smoke editor_batch_routing_smoke image_toolbar_smoke glb_node_smoke PROPERTIES TIMEOUT 30)
    set_tests_properties(generation_queue_lifecycle PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()

if(BUILD_TESTING)
 add_executable(ShortcutRegistryTests tests/ShortcutRegistryTests.cpp src/pixflow/capture/CaptureOverlayWidget.cpp src/pixflow/capture/CaptureOverlayWidget.h src/pixflow/capture/ScreenCaptureEngine.cpp)
 target_link_libraries(ShortcutRegistryTests PRIVATE ShortcutSystem user32 gdi32)
 if(MSVC)
  target_compile_options(ShortcutRegistryTests PRIVATE /utf-8)
  target_compile_definitions(ShortcutRegistryTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 endif()
 add_test(NAME unified_shortcuts COMMAND ShortcutRegistryTests)
 set_tests_properties(unified_shortcuts PROPERTIES TIMEOUT 20 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()

if(BUILD_TESTING)
 add_executable(CatalogExplorerTests tests/CatalogExplorerTests.cpp src/app/CatalogExplorerPage.cpp src/services/PromptLibrary.cpp src/services/PromptLibrary.h ${VECTOR_ICON_SOURCES})
 target_include_directories(CatalogExplorerTests PRIVATE src)
 target_link_libraries(CatalogExplorerTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
 if(MSVC)
  target_compile_options(CatalogExplorerTests PRIVATE /utf-8)
  target_compile_definitions(CatalogExplorerTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
 endif()
 add_test(NAME catalog_explorer COMMAND CatalogExplorerTests)
 set_tests_properties(catalog_explorer PROPERTIES TIMEOUT 20 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()
