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
set(QT_ADDITIONAL_PACKAGES_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/.deps/qt-multimedia/sdk")
find_package(Qt6Multimedia REQUIRED PATHS "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/lib/cmake/Qt6Multimedia")
find_package(Qt6MultimediaWidgets REQUIRED PATHS "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/lib/cmake/Qt6MultimediaWidgets")
include(cmake/NativeSourceGroups.cmake)
include(cmake/GlbViewer.cmake)

add_library(ShortcutSystem STATIC src/app/ShortcutRegistry.cpp src/app/ShortcutRegistry.h ${VECTOR_ICON_SOURCES})
target_sources(ShortcutSystem PRIVATE src/app/Localization.cpp src/app/Localization.h)
target_include_directories(ShortcutSystem PUBLIC src)
target_link_libraries(ShortcutSystem PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
if(WIN32)
    target_link_libraries(ShortcutSystem PUBLIC user32)
endif()
include(CTest)

include(cmake/PixFlowEditor.cmake)
add_executable(${PROJECT_NAME} ${SOURCES})
if(WIN32)
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_sources(${PROJECT_NAME} PRIVATE src/debug/IdleCpuProfiler.cpp)
target_sources(${PROJECT_NAME} PRIVATE src/services/MediaPlayback.cpp src/services/MediaPlayback.h src/canvas/CanvasMediaPlayer.cpp src/rendering/nodes/MediaViewerNodePainter.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Multimedia Qt6::MultimediaWidgets)
file(WRITE "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/bin/qt.conf" "[Paths]\nPrefix=..\n")
file(GLOB PM_MEDIA_DLLS "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/bin/av*.dll" "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/bin/sw*.dll")
set(PM_COPY_PLUGIN_DIRECTORY copy_directory)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(PM_COPY_PLUGIN_DIRECTORY copy_directory_if_different)
endif()
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Core> $<TARGET_FILE:Qt6::Gui> $<TARGET_FILE:Qt6::Widgets> $<TARGET_FILE:Qt6::Network> $<TARGET_FILE:Qt6::Svg> "$<TARGET_FILE_DIR:Qt6::Core>/qtpaths.exe" "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/bin"
    COMMAND ${CMAKE_COMMAND} -E ${PM_COPY_PLUGIN_DIRECTORY} "$<TARGET_FILE_DIR:Qt6::Core>/../plugins" "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Core> $<TARGET_FILE:Qt6::Gui> $<TARGET_FILE:Qt6::Widgets> $<TARGET_FILE:Qt6::Network> $<TARGET_FILE:Qt6::Svg> "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    COMMAND ${CMAKE_COMMAND} -E ${PM_COPY_PLUGIN_DIRECTORY} "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/plugins" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Multimedia> $<TARGET_FILE:Qt6::MultimediaWidgets> ${PM_MEDIA_DLLS} "$<TARGET_FILE_DIR:${PROJECT_NAME}>")
target_sources(${PROJECT_NAME} PRIVATE src/canvas/CanvasImageZoomProfile.cpp src/services/VectorClipboard.cpp src/services/VectorClipboard.h)
target_sources(${PROJECT_NAME} PRIVATE src/canvas/CanvasPanelCropProfile.cpp)
target_sources(${PROJECT_NAME} PRIVATE src/app/ExternalImageBridge.cpp src/app/ExternalImageBridge.h src/imageviewer/ViewerBridgeProtocol.h
    src/screenshot/ScreenshotSettings.h src/screenshot/ScreenshotSettingsPanel.h src/screenshot/ScreenshotSettingsPanel.cpp
    src/clipboardhub/PasteAsFileMenu.h src/clipboardhub/PasteAsFileMenu.cpp)
target_sources(${PROJECT_NAME} PRIVATE src/app/DownloadSorterPage.cpp
    src/clipboardhub/DownloadSorter.h src/clipboardhub/DownloadSorter.cpp
    src/clipboardhub/ExplorerMoveHotkey.cpp)
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE ole32 oleaut32 uuid)
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE ClipboardDownloadSortStore)
target_sources(${PROJECT_NAME} PRIVATE src/app/MeshFlowLauncher.cpp src/app/MeshFlowLauncher.h src/meshflow/MeshFlowIpc.h src/services/BatchMode.h)
target_link_libraries(${PROJECT_NAME} PRIVATE PixFlowEditor GlbViewer)
add_executable(VectorClipboardTests tests/VectorClipboardTests.cpp src/services/VectorClipboard.cpp)
target_include_directories(VectorClipboardTests PRIVATE src)
target_link_libraries(VectorClipboardTests PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
add_executable(IconReduceTool tests/IconReduceTool.cpp src/core/icon/IconEncoder.cpp)
target_include_directories(IconReduceTool PRIVATE src)
target_link_libraries(IconReduceTool PRIVATE Qt6::Core Qt6::Gui)
add_executable(IconEditorToolsTests tests/IconEditorToolsTests.cpp src/app/IconPixelEditor.cpp src/app/IconPixelEditor.h src/core/icon/IconEncoder.cpp)
target_include_directories(IconEditorToolsTests PRIVATE src)
target_link_libraries(IconEditorToolsTests PRIVATE ShortcutSystem Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
if(MSVC)
    target_compile_options(IconEditorToolsTests PRIVATE /utf-8)
    target_compile_definitions(IconEditorToolsTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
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
    file(MAKE_DIRECTORY "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/mkspecs")
    configure_file("${QT_BIN_DIR}/../mkspecs/qconfig.pri" "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/mkspecs/qconfig.pri" COPYONLY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${QT_BIN_DIR}")
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            # Multimedia is a local SDK overlay, deployed explicitly above.
            COMMAND "${WINDEPLOYQT_EXECUTABLE}" "$<TARGET_FILE:${PROJECT_NAME}>" --qtpaths "${QT_ADDITIONAL_PACKAGES_PREFIX_PATH}/bin/qtpaths.exe" --no-libraries --skip-plugin-types multimedia --no-translations --compiler-runtime
            COMMENT "Running windeployqt to copy required Qt DLLs..."
        )
    endif()
endif()

include(cmake/NativeTests.cmake)

foreach(shortcut_target PromptModifier2 PixFlowEditor TooltipTests CaptureOverlayTests ImageViewerInteractionTests)
    if(TARGET ${shortcut_target})
        target_link_libraries(${shortcut_target} PRIVATE ShortcutSystem)
    endif()
endforeach()

include(cmake/ImageViewerApp.cmake)
include(cmake/ClipboardHubLauncher.cmake)
include(cmake/ScreenshotApp.cmake)

# MeshFlow Pipeline Manager: standalone pipeline shell launched from Tools menu.
option(PM_BUILD_MESHFLOW "Build MeshFlow Pipeline Manager next to PromptModifier2" ON)
if(PM_BUILD_MESHFLOW)
    add_subdirectory(tools/MeshFlowPipelineManager)
    add_dependencies(${PROJECT_NAME} MeshFlowPipelineManager)
endif()

if(MSVC)
 target_compile_options(ShortcutSystem PRIVATE /utf-8)
 target_compile_definitions(ShortcutSystem PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
