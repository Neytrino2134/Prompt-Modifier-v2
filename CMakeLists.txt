cmake_minimum_required(VERSION 3.20)

project(PromptModifier2 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
if(MSVC AND DEFINED PM_MSVC_SHOWINCLUDES_PREFIX)
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${PM_MSVC_SHOWINCLUDES_PREFIX}")
endif()

if(NOT DEFINED CMAKE_PREFIX_PATH)
    set(CMAKE_PREFIX_PATH "D:/Qt/6.8.2/msvc2022_64")
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Svg)
set(GLB_MODEL_SOURCES
    src/services/GlbModelLoader.cpp
    src/services/GlbMeshPrimitives.cpp
    src/services/GlbMeshParser.cpp
    src/services/GlbMeshPreview.cpp
)

set(VECTOR_ICON_SOURCES
    src/app/VectorIcons.cpp
    src/app/VectorIconTemplates.cpp
)

add_library(ShortcutSystem STATIC src/app/ShortcutRegistry.cpp src/app/ShortcutRegistry.h ${VECTOR_ICON_SOURCES})
target_include_directories(ShortcutSystem PUBLIC src)
target_link_libraries(ShortcutSystem PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
if(WIN32)
    target_link_libraries(ShortcutSystem PUBLIC user32)
endif()
set(MAIN_WINDOW_UI_REFACTOR_SOURCES
    src/app/MainWindowUi.cpp
    src/app/MainWindowHeaderUi.cpp
    src/app/MainWindowToolsUi.cpp
    src/app/MainWindowDockUi.cpp
    src/app/MainWindowStatusUi.cpp
    src/app/MainWindowMenus.cpp
)

set(CANVAS_TEXT_NODE_ACTIONS_REFACTOR_SOURCES
    src/canvas/CanvasTextNodeActions.cpp
    src/canvas/CanvasPromptActions.cpp
    src/canvas/CanvasAnalysisActions.cpp
)

set(CANVAS_IMAGE_EDITOR_ACTIONS_REFACTOR_SOURCES
    src/canvas/CanvasImageEditorActions.cpp
    src/canvas/CanvasEditorControlPress.cpp
    src/canvas/CanvasEditorInputPress.cpp
    src/canvas/CanvasEditorOutputPress.cpp
    src/canvas/CanvasEditorExports.cpp
    src/canvas/CanvasEditorPromptActions.cpp
)

set(CANVAS_BATCH_ACTIONS_REFACTOR_SOURCES
    src/canvas/CanvasBatchActions.cpp
    src/canvas/CanvasBatchInputsPress.cpp
    src/canvas/CanvasBatchSlicePress.cpp
    src/canvas/CanvasBatchViewsPress.cpp
    src/canvas/CanvasBatchPacksPress.cpp
    src/canvas/BatchPreparePressContext.h
    src/canvas/CanvasBatchExecution.cpp
)

set(CANVAS_WIDGET_REFACTOR_SOURCES
    src/canvas/CanvasWidget.cpp
    src/canvas/CanvasWidgetSupport.h
    src/canvas/CanvasPointerPress.cpp
    src/canvas/CanvasToolPress.cpp
    src/canvas/CanvasConnectionPress.cpp
    src/canvas/CanvasNodePointerPress.cpp
    src/canvas/CanvasNodeHeaderPress.cpp
    src/canvas/CanvasConnectionHitTest.cpp
    src/canvas/CanvasDoubleClick.cpp
    src/canvas/CanvasPointerMove.cpp
    src/canvas/CanvasMediaDragGesture.cpp
    src/canvas/CanvasViewportGesture.cpp
    src/canvas/CanvasConnectionGesture.cpp
    src/canvas/CanvasNodeResizeGesture.cpp
    src/canvas/CanvasNodeMoveGesture.cpp
    src/canvas/CanvasPointerHover.cpp
    src/canvas/CanvasPointerRelease.cpp
    src/canvas/CanvasGestureTransactions.cpp
    src/canvas/CanvasInteractionSmoke.cpp
    src/canvas/CanvasFocus.cpp
    src/canvas/CanvasKeyboard.cpp
    src/canvas/CanvasControlKeys.cpp
    src/canvas/CanvasCreationKeys.cpp
    src/canvas/CanvasSelectionKeys.cpp
    src/canvas/CanvasTextInput.cpp
    src/canvas/CanvasNavigation.cpp
    src/canvas/CanvasShortcuts.cpp
    src/canvas/CanvasNodeMenus.cpp
    src/canvas/CanvasGenerationMenus.cpp
    src/canvas/CanvasPromptMenus.cpp
    src/canvas/CanvasConnectionMenus.cpp
    src/canvas/CanvasImageInputActions.cpp
    src/canvas/CanvasImageInputNotes.cpp
    src/canvas/CanvasImageInputSettings.cpp
    src/canvas/CanvasImageInputPreview.cpp
    ${CANVAS_IMAGE_EDITOR_ACTIONS_REFACTOR_SOURCES}
    src/canvas/CanvasImageOutputActions.cpp
    src/canvas/CanvasChatActions.cpp
    ${CANVAS_TEXT_NODE_ACTIONS_REFACTOR_SOURCES}
    src/canvas/CanvasSequenceActions.cpp
    src/canvas/CanvasThreeDActions.cpp
    ${CANVAS_BATCH_ACTIONS_REFACTOR_SOURCES}
    src/canvas/CanvasClipboardActions.cpp
    src/canvas/CanvasMediaTransfer.cpp
    src/canvas/CanvasSceneActions.cpp
)

set(GRAPH_EXECUTION_ENGINE_REFACTOR_SOURCES
    src/services/GraphExecutionEngine.cpp
    src/services/GraphExecutionPlan.cpp
    src/services/GraphExecutionContext.h
    src/services/GraphTextExecutors.cpp
    src/services/GraphImageExecutors.cpp
    src/services/GraphSequenceExecutors.cpp
    src/services/GraphThreeDExecutors.cpp
    src/services/GraphRelayExecutors.cpp
    src/services/GraphNodeInputs.cpp
)

set(NODE_LAYOUT_REFACTOR_SOURCES
    src/canvas/NodeLayout.cpp
    src/canvas/NodeLayoutFamilies.h
    src/canvas/NodeLayoutText.cpp
    src/canvas/NodeLayoutImages.cpp
    src/canvas/NodeLayoutSequences.cpp
    src/canvas/NodeLayoutMedia.cpp
)

set(MAIN_WINDOW_REFACTOR_SOURCES
    src/app/MainWindow.cpp
    ${MAIN_WINDOW_UI_REFACTOR_SOURCES}
    src/app/MainWindowWorkspace.cpp
    src/app/NativeWorkspaceSmoke.cpp
    src/app/NativeWorkspaceTextSmoke.cpp
    src/app/NativeWorkspaceGlassSmoke.cpp
    src/app/NativeWorkspacePreferencesSmoke.cpp
    src/app/NativeWorkspaceCatalogSmoke.cpp
    src/app/NativeWorkspaceClipboardSmoke.cpp
    src/app/NativeWorkspaceEditorSmoke.cpp
    src/app/NativeWorkspaceDesignSmoke.cpp
    src/app/NativeWorkspaceAutosaveSmoke.cpp
    src/app/MainWindowGenerationResults.cpp
    src/app/MainWindowProjectFiles.cpp
    src/app/MainWindowTabs.cpp
    src/app/MainWindowFrame.cpp
    src/app/MainWindowActions.cpp
)

set(APP_HEADER_REFACTOR_SOURCES
    src/app/AppHeader.cpp
    src/app/AppHeaderRows.cpp
    src/app/AppHeaderStatus.cpp
    src/app/AppHeaderActions.cpp
)

set(NODE_INSPECTOR_DIALOG_REFACTOR_SOURCES
    src/app/NodeInspectorDialog.cpp
    src/app/NodeInspectorPanels.cpp
    src/app/NodeInspectorImages.cpp
    src/app/NodeInspectorActions.cpp
)

set(COMFY_WORKFLOW_MODAL_REFACTOR_SOURCES
    src/app/ComfyWorkflowModal.cpp
    src/app/ComfyWorkflowModalSupport.h
    src/app/ComfyWorkflowUi.cpp
    src/app/ComfyWorkflowEditing.cpp
    src/app/ComfyWorkflowExecution.cpp
    src/app/ComfyWorkflowOutputs.cpp
)

set(IMAGE_EDITOR_MODAL_REFACTOR_SOURCES
    src/app/ImageEditorModal.cpp
    src/app/ImageEditorModalUi.cpp
    src/app/ImageEditorModalGeneration.cpp
    src/app/ImageEditorModalTools.cpp
    src/app/ImageEditorModalRaster.cpp
)

set(CANVAS_TEXT_CONTROLLER_REFACTOR_SOURCES
    src/canvas/CanvasTextController.cpp
    src/canvas/CanvasTextPointer.cpp
    src/canvas/CanvasTextKeyboard.cpp
    src/canvas/CanvasTextClipboard.cpp
    src/canvas/CanvasTextProjection.cpp
)

set(NODE_ENTITY_REFACTOR_SOURCES
    src/canvas/NodeEntity.cpp
    src/canvas/NodeEntityPorts.cpp
    src/canvas/NodeEntityGrid.cpp
    src/canvas/NodeEntityFrames.cpp
    src/canvas/NodeEntityGallery.cpp
)

set(NODE_FACTORY_REFACTOR_SOURCES
    src/canvas/NodeFactory.cpp
    src/canvas/NodeFactoryImages.cpp
    src/canvas/NodeFactoryText.cpp
    src/canvas/NodeFactorySequences.cpp
    src/canvas/NodeFactoryMedia.cpp
    src/canvas/NodeFactoryThreeD.cpp
)

set(SCENE_SERIALIZER_REFACTOR_SOURCES
    src/serialization/SceneSerializer.cpp
    src/serialization/SceneSerializerSupport.h
    src/serialization/NativeCanvasCodec.cpp
    src/serialization/ReactCanvasImporter.cpp
    src/serialization/ClipboardSceneCodec.cpp
)

set(GEMINI_CLIENT_REFACTOR_SOURCES
    src/services/GeminiClient.cpp
    src/services/GeminiText.cpp
    src/services/GeminiVisionChat.cpp
    src/services/GeminiImagePayload.cpp
    src/services/GeminiImageTransport.cpp
)

set(BATCH_IMAGE_SERVICE_REFACTOR_SOURCES
    src/services/BatchImageService.cpp
    src/services/BatchImageServiceSupport.h
    src/services/BatchSubmission.cpp
    src/services/BatchMonitoring.cpp
    src/services/BatchResults.cpp
    src/services/BatchJournal.cpp
)

set(TEXT_NODE_STATES_REFACTOR_SOURCES
    src/core/text/TextNodeStates.cpp
    src/core/text/TextNodeStatesSupport.h
    src/core/text/PromptProcessorNodeState.cpp
    src/core/text/PromptSanitizerNodeState.cpp
    src/core/text/TranslatorNodeState.cpp
    src/core/text/PromptAnalyzerNodeState.cpp
    src/core/text/ImageAnalyzerNodeState.cpp
    src/core/text/DataReaderNodeState.cpp
    src/core/text/NoteNodeState.cpp
)

set(MASK_PAINT_CANVAS_REFACTOR_SOURCES
    src/app/MaskPaintCanvas.cpp
    src/app/MaskPaintCanvasSupport.h
    src/app/MaskCanvasGestures.cpp
    src/app/MaskCanvasPainting.cpp
    src/app/MaskCanvasHistory.cpp
    src/app/MaskCanvasTransform.cpp
)

set(NODE_UI_RENDERER_REFACTOR_SOURCES
    src/rendering/NodeUiRenderer.cpp
    src/rendering/NodeRenderFingerprint.cpp
)

set(IMAGE_CONTRACT_TESTS_REFACTOR_SOURCES
    tests/ImageContractTests.cpp
    tests/ChatStateContracts.cpp
    tests/TextStateContracts.cpp
    tests/AnalysisStateContracts.cpp
    tests/SequenceStateContracts.cpp
    tests/ImageInputTransformContracts.cpp
    tests/EditorProviderContracts.cpp
    tests/ThreeDBatchStateContracts.cpp
    tests/CacheClipboardContracts.cpp
    tests/ComfyTripoContractTests.cpp
    tests/EditorDocumentContractTests.cpp
    tests/GraphExecutionContractTests.cpp
    tests/ImagePayloadContractTests.cpp
    tests/MaskRasterContractTests.cpp
    tests/PromptLibraryContractTests.cpp
    tests/ReactImportContractTests.cpp
    tests/PixFlowIntegrationTests.cpp
)

set(IMAGE_EXECUTION_SOURCES src/services/ImageExecutionService.h src/services/ImageExecutionService.cpp src/services/ImageProviders.cpp src/core/execution/ImageExecutionPlan.h)
set(COMFY_PROVIDER_SOURCES src/services/ComfyImageProvider.h src/services/ComfyImageProvider.cpp)

set(NODE_UI_RENDERING_SOURCES
    src/rendering/NodeUiRenderer.h
    ${NODE_UI_RENDERER_REFACTOR_SOURCES}
    src/rendering/nodes/BasicNodePainter.cpp
    src/rendering/nodes/BatchPrepareNodePainter.cpp
    src/rendering/nodes/ChatNodePainter.cpp
    src/rendering/nodes/ComfyNodePainter.cpp
    src/rendering/nodes/ImageEditorNodePainter.cpp
    src/rendering/nodes/EditorInputPanelPainter.cpp
    src/rendering/nodes/EditorOutputToolbarPainter.cpp
    src/rendering/nodes/EditorGenerationControlsPainter.cpp
    src/rendering/nodes/EditorOutputGalleryPainter.cpp
    src/rendering/nodes/ImageEditorPaintSupport.h
    src/rendering/nodes/ImageInputNodePainter.cpp
    src/rendering/nodes/ImageInputModesPainter.cpp
    src/rendering/nodes/ImageInputPreviewPainter.cpp
    src/rendering/nodes/ImageInputSettingsPainter.cpp
    src/rendering/nodes/ImageInputOptionsPainter.cpp
    src/rendering/nodes/ImageInputPaintSupport.h
    src/rendering/nodes/ImagePreviewNodePainter.cpp
    src/rendering/nodes/NodeChromePainter.cpp
    src/rendering/nodes/NodePaintContext.h
    src/rendering/nodes/NodePainters.h
    src/rendering/nodes/NodePaintPrimitives.cpp
    src/rendering/nodes/NodePaintPrimitives.h
    src/rendering/nodes/SequenceNodePainter.cpp
    src/rendering/nodes/TextNodePainter.cpp
    src/rendering/nodes/PromptProcessorNodePainter.cpp
    src/rendering/nodes/AnalyzerNodePainter.cpp
    src/rendering/nodes/ThreeDNodePainter.cpp
    src/rendering/nodes/ThreeDViewerNodePainter.cpp
)

set(IMAGE_EDITOR_MODAL_SOURCES
    src/app/ImageEditorModal.h ${IMAGE_EDITOR_MODAL_REFACTOR_SOURCES}
    src/app/ColorPickerWidget.h src/app/ColorPickerWidget.cpp
    src/app/MaskPaintCanvas.h ${MASK_PAINT_CANVAS_REFACTOR_SOURCES}
)

set(SOURCES
    ${NODE_UI_RENDERING_SOURCES}
    ${IMAGE_EXECUTION_SOURCES}
    ${COMFY_PROVIDER_SOURCES}
    resources.qrc
    resources/app.rc
    src/main.cpp
    src/app/Application.h
    src/app/Application.cpp
    src/app/TrayManager.h
    src/app/TrayManager.cpp
    src/app/VectorIcons.h
    ${VECTOR_ICON_SOURCES}
    src/app/MainWindow.h
    ${MAIN_WINDOW_REFACTOR_SOURCES}
    src/app/AppHeader.h
    ${APP_HEADER_REFACTOR_SOURCES}
    src/app/StyledTooltip.h
    src/app/StyledTooltip.cpp
    src/app/TabsBar.h
    src/app/TabsBar.cpp
    src/app/ApiKeyDialog.h
    src/app/ApiKeyDialog.cpp
    src/app/SettingsDialog.h
    src/app/SettingsDialog.cpp
    src/app/SettingsAppearancePage.cpp
    src/app/SettingsPages.cpp
    src/app/SettingsPersistence.cpp
    src/app/ImageViewerModal.h
    src/app/ImageViewerModal.cpp
    src/app/HistoryModal.h
    src/app/HistoryModal.cpp
    src/app/CatalogModal.h
    src/app/CatalogExplorerPage.cpp
    src/app/CatalogExplorerPage.h
    src/app/CatalogModal.cpp
    src/app/ClipboardHub.h
    src/app/ClipboardHub.cpp
    src/services/ClipboardHistory.h
    src/services/ClipboardHistory.cpp
    src/app/GenerationPanels.h
    src/app/GenerationPanels.cpp
    src/services/GenerationStatistics.h
    src/services/GenerationStatistics.cpp
    src/app/TaskQueueModal.h
    src/app/TaskQueueModal.cpp
    src/app/StatisticsModal.h
    src/app/StatisticsModal.cpp
    src/app/HelpModal.h
    src/app/HelpModal.cpp
    src/app/WelcomeScreenDialog.h
    src/app/WelcomeScreenDialog.cpp
    src/app/NodeInspectorDialog.h
    ${NODE_INSPECTOR_DIALOG_REFACTOR_SOURCES}
    src/app/PromptLibraryDialog.h
    src/app/PromptLibraryDialog.cpp
    src/services/PromptLibrary.h
    src/services/PromptLibrary.cpp
    src/services/FrameExport.h
    src/services/FrameExport.cpp
    src/services/TripoClient.h
    src/services/TripoClient.cpp
    src/services/GlbModelLoader.h
    ${GLB_MODEL_SOURCES}
    src/app/ImageEditorSettingsDialog.h
    src/app/ImageEditorSettingsDialog.cpp
    ${IMAGE_EDITOR_MODAL_SOURCES}
    src/app/ThreeDViewerModal.h
    src/app/ThreeDViewerModal.cpp
    src/app/ComfyWorkflowModal.h
    ${COMFY_WORKFLOW_MODAL_REFACTOR_SOURCES}
    src/app/LeftToolsPanel.h
    src/app/LeftToolsPanel.cpp
    src/app/BottomNodeDock.h
    src/app/BottomNodeDock.cpp
    src/app/QuickSearchOverlay.h
    src/app/QuickSearchOverlay.cpp
    src/app/DebugConsolePanel.h
    src/app/DebugConsolePanel.cpp
    src/app/BottomMediaDock.h
    src/app/BottomMediaDock.cpp
    src/app/ViewControlsBar.h
    src/app/ViewControlsBar.cpp
    src/canvas/CanvasCamera.h
    src/canvas/CanvasCamera.cpp
    src/canvas/CanvasEntity.h
    src/canvas/CanvasEntity.cpp
    src/canvas/ImageEntity.h
    src/canvas/ImageEntity.cpp
    src/canvas/NodePort.h
    src/canvas/ConnectionEntity.h
    src/canvas/NodeEntity.h
    ${NODE_ENTITY_REFACTOR_SOURCES}
    src/canvas/NodeFactory.h
    ${NODE_FACTORY_REFACTOR_SOURCES}
    src/canvas/CanvasScene.h
    src/canvas/CanvasScene.cpp
    src/canvas/SpatialIndex.h
    src/canvas/SpatialIndex.cpp
    src/canvas/NodeLayout.h
    ${NODE_LAYOUT_REFACTOR_SOURCES}
    src/canvas/CanvasTextDocument.h
    src/canvas/CanvasTextDocument.cpp
    src/canvas/CanvasTextController.h
    ${CANVAS_TEXT_CONTROLLER_REFACTOR_SOURCES}
    src/canvas/CanvasSelectionActions.h
    src/canvas/CanvasSelectionActions.cpp
    src/canvas/CanvasWidget.h
    ${CANVAS_WIDGET_REFACTOR_SOURCES}
    src/rendering/D3D11Device.h
    src/rendering/D3D11Device.cpp
    src/rendering/ShaderManager.h
    src/rendering/ShaderManager.cpp
    src/rendering/TextureManager.h
    src/rendering/TextureManager.cpp
    src/rendering/ImageRenderer.h
    src/rendering/ImageRenderer.cpp
    src/rendering/ImageRendererEntities.cpp
    src/rendering/ImageRendererSelection.cpp
    src/rendering/ImageRendererOverlays.cpp
    src/rendering/ConnectionRenderer.h
    src/rendering/ConnectionRenderer.cpp
    src/services/GeminiClient.h
    src/core/execution/ImageRequest.h
    src/core/execution/PortValue.h
    src/core/assets/AssetStore.h
    src/core/assets/AssetStore.cpp
    src/core/chat/ChatNodeState.h
    src/core/chat/ChatNodeState.cpp
    src/core/text/TextNodeStates.h
    ${TEXT_NODE_STATES_REFACTOR_SOURCES}
    src/core/sequence/SequenceNodeStates.h
    src/core/sequence/SequenceNodeStates.cpp
    src/core/batch/BatchPrepareNodeState.h
    src/core/batch/BatchPrepareNodeState.cpp
    src/services/Batch3DExecutionService.h
    src/services/Batch3DExecutionService.cpp
    src/services/GeminiChatService.h
    src/services/GeminiChatService.cpp
    src/services/ComfyWorkflow.h
    src/services/ComfyWorkflow.cpp
    src/services/ComfyClient.h
    src/services/ComfyClient.cpp
    src/services/GenerationQueue.h
    src/services/GenerationQueue.cpp
    src/services/BatchImageService.h
    ${BATCH_IMAGE_SERVICE_REFACTOR_SOURCES}
    src/services/ImageEditorPlan.h
    src/services/ImageEditorPlan.cpp
    src/services/ImageInputService.cpp src/services/ImageInputService.h
    src/services/ImageProcessing.h
    src/services/ImageProcessing.cpp
    ${GEMINI_CLIENT_REFACTOR_SOURCES}
    src/services/GraphExecutionEngine.h
    ${GRAPH_EXECUTION_ENGINE_REFACTOR_SOURCES}
    src/services/PreviewImageCache.h
    src/services/PreviewImageCache.cpp
    src/services/ThumbnailCache.h
    src/services/ThumbnailCache.cpp
    src/services/LogService.h
    src/services/LogService.cpp
    src/services/AudioService.h
    src/services/AudioService.cpp
    src/services/ImageLoader.h
    src/services/ImageLoader.cpp
    src/services/ClipboardService.h
    src/services/ClipboardService.cpp
    src/commands/ICommand.h
    src/commands/CommandHistory.h
    src/commands/CommandHistory.cpp
    src/commands/EntityCommands.h
    src/commands/EntityCommands.cpp
    src/commands/ConnectionCommands.h
    src/commands/ConnectionCommands.cpp
    src/serialization/SceneSerializer.h
    ${SCENE_SERIALIZER_REFACTOR_SOURCES}
    src/debug/PerformanceOverlay.h
    src/debug/PerformanceOverlay.cpp
    src/debug/BenchmarkGenerator.h
    src/debug/BenchmarkGenerator.cpp
)

include(cmake/PixFlowEditor.cmake)
add_executable(${PROJECT_NAME} ${SOURCES})
target_link_libraries(${PROJECT_NAME} PRIVATE PixFlowEditor)
add_executable(ComfyWorkflowRunner tools/ComfyWorkflowRunner.cpp
    ${COMFY_PROVIDER_SOURCES} src/services/ImageEditorPlan.cpp src/services/ImageExecutionService.cpp src/services/GenerationQueue.cpp src/services/GenerationQueue.h
    src/canvas/CanvasEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES}
    src/core/assets/AssetStore.cpp
    src/services/ComfyWorkflow.cpp src/services/ComfyClient.cpp src/services/ComfyClient.h)
target_include_directories(ComfyWorkflowRunner PRIVATE src)
target_link_libraries(ComfyWorkflowRunner PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
if(MSVC)
    target_compile_options(ComfyWorkflowRunner PRIVATE /utf-8)
    target_compile_definitions(ComfyWorkflowRunner PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
include(CTest)
if(BUILD_TESTING)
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
        src/services/PreviewImageCache.cpp ${GLB_MODEL_SOURCES}
        ${NODE_LAYOUT_REFACTOR_SOURCES} src/canvas/CanvasTextDocument.cpp
        ${CANVAS_TEXT_CONTROLLER_REFACTOR_SOURCES} src/canvas/CanvasTextController.h
        src/canvas/CanvasEntity.cpp src/canvas/ImageEntity.cpp ${NODE_ENTITY_REFACTOR_SOURCES}
        ${NODE_FACTORY_REFACTOR_SOURCES} src/canvas/CanvasScene.cpp src/canvas/CanvasCamera.cpp
        src/canvas/SpatialIndex.cpp
        src/core/chat/ChatNodeState.cpp ${TEXT_NODE_STATES_REFACTOR_SOURCES}
        src/core/sequence/SequenceNodeStates.cpp src/core/batch/BatchPrepareNodeState.cpp)
    target_include_directories(NodeRenderingTests PRIVATE src)
    target_compile_definitions(NodeRenderingTests PRIVATE PM_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(NodeRenderingTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets d3d11)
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
        ${GLB_MODEL_SOURCES} src/services/GlbModelLoader.h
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
        ${BATCH_IMAGE_SERVICE_REFACTOR_SOURCES} src/services/BatchImageService.h
        ${GEMINI_CLIENT_REFACTOR_SOURCES} src/services/GeminiClient.h
        src/services/GenerationQueue.cpp src/services/GenerationQueue.h
        src/services/ImageProcessing.cpp src/services/ImageProcessing.h
        src/services/LogService.cpp src/services/LogService.h)
    target_include_directories(BatchProtocolTests PRIVATE src)
    target_link_libraries(BatchProtocolTests PRIVATE Qt6::Core Qt6::Gui Qt6::Network)
    if(MSVC)
        target_compile_options(BatchProtocolTests PRIVATE /utf-8)
        target_compile_definitions(BatchProtocolTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME batch_http_protocol COMMAND BatchProtocolTests)
    set_tests_properties(batch_http_protocol PROPERTIES TIMEOUT 30 ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
    add_executable(InNodeTextEditorTests tests/InNodeTextEditorTests.cpp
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
    add_executable(TripoProtocolTests tests/TripoProtocolTests.cpp src/services/TripoClient.cpp src/services/TripoClient.h ${GLB_MODEL_SOURCES} src/services/GlbModelLoader.h)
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
    set_tests_properties(native_workspace_smoke PROPERTIES TIMEOUT 30)
    set_tests_properties(generation_queue_lifecycle PROPERTIES ENVIRONMENT "PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/resources
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Svg
    d3d11
    dxgi
    d3dcompiler
    winmm
    shell32
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Deploy Qt DLLs automatically on Windows
if(WIN32)
    get_target_property(QT_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(QT_BIN_DIR "${QT_QMAKE_EXECUTABLE}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${QT_BIN_DIR}")
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}" "$<TARGET_FILE:${PROJECT_NAME}>" --no-translations --compiler-runtime
            COMMENT "Running windeployqt to copy required Qt DLLs..."
        )
    endif()
endif()

foreach(shortcut_target PromptModifier2 PixFlowEditor TooltipTests CaptureOverlayTests ImageViewerInteractionTests)
    if(TARGET ${shortcut_target})
        target_link_libraries(${shortcut_target} PRIVATE ShortcutSystem)
    endif()
endforeach()

if(MSVC)
 target_compile_options(ShortcutSystem PRIVATE /utf-8)
 target_compile_definitions(ShortcutSystem PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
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
