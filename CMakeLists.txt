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
include(cmake/NativeSourceGroups.cmake)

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
target_sources(${PROJECT_NAME} PRIVATE src/canvas/CanvasImageZoomProfile.cpp)
target_sources(${PROJECT_NAME} PRIVATE src/canvas/CanvasPanelCropProfile.cpp)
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

include(cmake/NativeTests.cmake)

foreach(shortcut_target PromptModifier2 PixFlowEditor TooltipTests CaptureOverlayTests ImageViewerInteractionTests)
    if(TARGET ${shortcut_target})
        target_link_libraries(${shortcut_target} PRIVATE ShortcutSystem)
    endif()
endforeach()

if(MSVC)
 target_compile_options(ShortcutSystem PRIVATE /utf-8)
 target_compile_definitions(ShortcutSystem PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
