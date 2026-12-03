# MeshFlow Pipeline Manager v0.1 — standalone pipeline shell of the PM2 ecosystem.
# Built from the PM2 tree (it reuses the PM2 design tokens and vector icons from
# ShortcutSystem) and deployed next to PromptModifier2.exe so it shares the Qt runtime.
#
#   MeshFlowCore             core/ + modules/  (Qt Core only: tool registry, Package Builder)
#   MeshFlowPipelineManager  ui/ + main.cpp    (Qt Widgets shell)
#   MeshFlowTests            tests/            (QtTest, synthetic data only)

include(FetchContent)

# --- ZIP: minizip-ng (zlib licence) over zlib-ng (zlib licence), both pinned. ---
# minizip-ng fetches its zlib through FetchContent under the name "zlib"; declaring
# it here first pins the version (the first FetchContent_Declare of a name wins).
set(MESHFLOW_SAVED_BUILD_TESTING ${BUILD_TESTING})
set(MESHFLOW_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
FetchContent_Declare(zlib
    URL https://github.com/zlib-ng/zlib-ng/archive/refs/tags/2.3.3.tar.gz
    URL_HASH SHA256=F9C65AA9C852EB8255B636FD9F07CE1C406F061EC19A2E7D508B318CA0C907D1
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(minizip
    URL https://github.com/zlib-ng/minizip-ng/archive/refs/tags/4.2.2.tar.gz
    URL_HASH SHA256=71AF7B9799856D8B03619DF3949E9C1BE9703F8DE0795AF71399BA283CB27AAC
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(ZLIB_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(ZLIBNG_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(WITH_GTEST OFF CACHE BOOL "" FORCE)
set(WITH_GZFILEOP OFF CACHE BOOL "" FORCE)
set(MZ_COMPAT OFF CACHE BOOL "" FORCE)
set(MZ_ZLIB ON CACHE BOOL "" FORCE)
set(MZ_BZIP2 OFF CACHE BOOL "" FORCE)
set(MZ_LZMA OFF CACHE BOOL "" FORCE)
set(MZ_PPMD OFF CACHE BOOL "" FORCE)
set(MZ_ZSTD OFF CACHE BOOL "" FORCE)
set(MZ_PKCRYPT OFF CACHE BOOL "" FORCE)
set(MZ_WZAES OFF CACHE BOOL "" FORCE)
set(MZ_OPENSSL OFF CACHE BOOL "" FORCE)
set(MZ_ICONV OFF CACHE BOOL "" FORCE)
set(MZ_FETCH_LIBS ON CACHE BOOL "" FORCE)
set(MZ_FORCE_FETCH_LIBS ON CACHE BOOL "" FORCE)
set(MZ_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MZ_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON)
FetchContent_MakeAvailable(minizip)
# minizip-ng forces BUILD_TESTING OFF in the cache while it fetches zlib; restore
# the PM2 value so PM2's own tests keep configuring.
set(BUILD_TESTING ${MESHFLOW_SAVED_BUILD_TESTING} CACHE BOOL "Build the testing tree." FORCE)
set(BUILD_SHARED_LIBS ${MESHFLOW_SAVED_BUILD_SHARED_LIBS})

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent)

set(MESHFLOW_DIR ${CMAKE_CURRENT_SOURCE_DIR})

add_library(MeshFlowCore STATIC
    ${CMAKE_SOURCE_DIR}/src/meshflow/MeshFlowIpc.h
    core/ToolTypes.h
    core/ToolRegistry.h
    core/ToolRegistry.cpp
    core/ToolDispatcher.h
    core/ToolDispatcher.cpp
    core/ActivityTracker.h
    core/ActivityTracker.cpp
    core/PathPolicy.h
    core/PathPolicy.cpp
    core/McpAdapter.h
    core/McpAdapter.cpp
    core/AgentJobs.h
    core/AgentJobs.cpp
    core/PipelineCatalog.h
    core/PipelineCatalog.cpp
    core/PlannedTools.h
    core/PlannedTools.cpp
    core/LongPath.h
    modules/PackageBuilder/PackageTypes.h
    modules/PackageBuilder/PackageTypes.cpp
    modules/PackageBuilder/PackagePresets.h
    modules/PackageBuilder/PackagePresets.cpp
    modules/PackageBuilder/ExclusionRules.h
    modules/PackageBuilder/ExclusionRules.cpp
    modules/PackageBuilder/PackageScanner.h
    modules/PackageBuilder/PackageScanner.cpp
    modules/PackageBuilder/ZipArchiveWriter.h
    modules/PackageBuilder/ZipArchiveWriter.cpp
    modules/PackageBuilder/ArchiveValidator.h
    modules/PackageBuilder/ArchiveValidator.cpp
    modules/PackageBuilder/PackageBuildJob.h
    modules/PackageBuilder/PackageBuildJob.cpp
    modules/PackageBuilder/PackageBuilderTools.h
    modules/PackageBuilder/PackageBuilderTools.cpp
    modules/BlenderProcessing/RetopoBridge.h
    modules/BlenderProcessing/RetopoBridge.cpp
    modules/BlenderProcessing/BlenderJobStore.h
    modules/BlenderProcessing/BlenderJobStore.cpp
    modules/BlenderProcessing/BlenderTools.h
    modules/BlenderProcessing/JobReport.h
    modules/BlenderProcessing/JobReport.cpp
    modules/BlenderProcessing/BlenderTools.cpp
    modules/BlenderProcessing/SourceAssetNaming.cpp
    modules/MediaGallery/MediaGallery.h
    modules/MediaGallery/MediaGallery.cpp
    modules/Motion/MotionBridge.h
    modules/Motion/MotionBridge.cpp
    modules/Marketplace/FabPublisher.h
    modules/Marketplace/FabPublisher.cpp
    modules/Marketplace/ListingPresets.h
    modules/Marketplace/ListingPresets.cpp
    modules/Marketplace/ListingEditor.h
    modules/Marketplace/ListingEditor.cpp
    modules/UnrealIntegration/UnrealPipeline.h
    modules/UnrealIntegration/UnrealPipeline.cpp
    modules/Projects/PackInspector.h
    modules/Projects/PackInspector.cpp
    modules/Projects/ProjectStore.h
    modules/Projects/ProjectStore.cpp
    modules/Cleanup/CleanupCore.h
    modules/Cleanup/CleanupCore.cpp
    modules/Cleanup/PackBackup.h
    modules/Cleanup/PackBackup.cpp
    modules/Cleanup/CleanupTools.h
    modules/Cleanup/CleanupTools.cpp
    modules/Projects/PackCreator.h
    modules/Projects/PackCreator.cpp
    modules/Projects/ProductCatalog.h
    modules/Projects/ProductCatalog.cpp
    modules/Tripo/TripoPack.h
    modules/Tripo/TripoPack.cpp
    modules/Tripo/TripoTools.h
    modules/Tripo/TripoTools.cpp
    modules/EmergencyStop/EmergencyStop.h
    modules/EmergencyStop/EmergencyStop.cpp
    modules/Queue/TaskQueue.h
    modules/Queue/TaskQueue.cpp
    modules/Queue/QueueTools.h
    modules/Queue/QueueTools.cpp
    modules/Remote/TelegramBot.h
    modules/Remote/TelegramBot.cpp
    modules/Remote/RemoteService.h
    modules/Remote/RemoteService.cpp
)
target_include_directories(MeshFlowCore PUBLIC ${MESHFLOW_DIR} ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(MeshFlowCore PUBLIC Qt6::Core Qt6::Network PRIVATE MINIZIP::minizip-ng)
if(WIN32)
    target_link_libraries(MeshFlowCore PRIVATE advapi32) # Credential Manager (bot token)
endif()
set_target_properties(MeshFlowCore PROPERTIES AUTOMOC ON)

add_executable(MeshFlowPipelineManager WIN32
    main.cpp
    ui/MeshFlowTheme.h
    ui/MeshFlowTheme.cpp
    ui/MainWindow.h
    ui/MainWindow.cpp
    ui/NavigationPanel.h
    ui/NavigationPanel.cpp
    ui/PackSourceBar.h
    ui/PackSourceBar.cpp
    ui/NewPackDialog.h
    ui/NewPackDialog.cpp
    ui/GenerationPage.h
    ui/GenerationPage.cpp
    ui/MeshCheckPage.h
    ui/MeshCheckPage.cpp
    ui/TripoViewTile.h
    ui/TripoViewTile.cpp
    ui/ProductsPanel.h
    ui/ProductsPanel.cpp
    ui/PackBackupPanel.h
    ui/PackBackupPanel.cpp
    ui/ServicePage.h
    ui/ServicePage.cpp
    ui/ReferencePreview.h
    ui/SourceAssetPreview.cpp
    ui/ReferencePreview.cpp
    ui/DashboardPage.h
    ui/DashboardPage.cpp
    ui/PlaceholderPage.h
    ui/PlaceholderPage.cpp
    ui/AiAssistantPanel.h
    ui/AiAssistantPanel.cpp
    ui/SettingsPage.h
    ui/SettingsPage.cpp
    ui/PackageBuilderPage.h
    ui/PackageBuilderPage.cpp
    ui/BlenderProcessingPage.h
    ui/BlenderProcessingPage.cpp
    ui/MediaGalleryPage.h
    ui/MediaGalleryPage.cpp
    ui/MotionGalleryPanel.h
    ui/MotionGalleryPanel.cpp
    ui/MarketplacePage.h
    ui/MarketplacePage.cpp
    ui/UnrealIntegrationPage.h
    ui/UnrealIntegrationPage.cpp
    ui/Widgets.h
    ui/Widgets.cpp
    ui/SingleInstance.h
    ui/SingleInstance.cpp
    ui/TaskPanel.h
    ui/TaskPanel.cpp
    ui/FlowBar.h
    ui/FlowBar.cpp
    ui/Notifications.h
    ui/Notifications.cpp
    ui/MiniWindow.h
    ui/MiniWindow.cpp
    ui/BarChart.h
    ui/BarChart.cpp
    ui/ProjectsPage.h
    ui/ProjectsPage.cpp
    ui/StatisticsPage.h
    ui/StatisticsPage.cpp
    ui/TaskQueuePage.h
    ui/TaskQueuePage.cpp
    ui/TelegramPage.h
    ui/TelegramPage.cpp
    ui/BotActivityPage.h
    ui/BotActivityPage.cpp
    ui/ListingEditorPage.h
    ui/ListingEditorPage.cpp
    MeshFlow.qrc
    MeshFlow.rc
)
target_link_libraries(MeshFlowPipelineManager PRIVATE MeshFlowCore ShortcutSystem GlbViewer Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
if(WIN32)
    # Rounded corners and border colour of the frameless window (DwmSetWindowAttribute).
    target_link_libraries(MeshFlowPipelineManager PRIVATE dwmapi)
endif()
# Next to PromptModifier2.exe: PM2 finds it there and both share the deployed Qt runtime.
set_target_properties(MeshFlowPipelineManager PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

foreach(meshflow_target MeshFlowCore MeshFlowPipelineManager)
    if(MSVC)
        target_compile_options(${meshflow_target} PRIVATE /W4 /permissive- /utf-8)
        target_compile_definitions(${meshflow_target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    endif()
endforeach()

if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(MeshFlowTests tests/MeshFlowTests.cpp)
    target_link_libraries(MeshFlowTests PRIVATE MeshFlowCore MINIZIP::minizip-ng Qt6::Test)
    set_target_properties(MeshFlowTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
    if(MSVC)
        target_compile_options(MeshFlowTests PRIVATE /utf-8)
        target_compile_definitions(MeshFlowTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME meshflow_core COMMAND MeshFlowTests)
    set_tests_properties(meshflow_core PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()
