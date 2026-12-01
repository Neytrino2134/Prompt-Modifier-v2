# Standalone Explorer image viewer. It talks to PromptModifier2 through the
# local image bridge (src/imageviewer/ViewerBridgeProtocol.h) and is deployed
# next to PromptModifier2.exe, sharing its Qt runtime and image plugins.
set(IMAGE_VIEWER_APP_CORE_SOURCES
    src/imageviewer/ViewerBridgeProtocol.h
    src/imageviewer/ViewerText.h
    src/imageviewer/FolderImageList.h
    src/imageviewer/FolderImageList.cpp
    src/imageviewer/PromptModifierBridgeClient.h
    src/imageviewer/PromptModifierBridgeClient.cpp
)

set(IMAGE_VIEWER_WINDOW_SOURCES
    src/imageviewer/ImageViewerWindow.h
    src/imageviewer/ImageViewerWindow.cpp
    src/imageviewer/ImageDecodeCache.h
    src/imageviewer/ImageDecodeCache.cpp
    src/imageviewer/FileAssociations.h
    src/imageviewer/FileAssociations.cpp
    src/imageviewer/ViewerTitleBar.h
    src/imageviewer/ViewerTitleBar.cpp
    src/imageviewer/ExplorerSortOrder.h
    src/imageviewer/ExplorerSortOrder.cpp
    src/app/ImageViewerCanvas.h
    src/app/HeaderAppearance.h
    src/app/UiDesign.h
    src/app/WindowPin.h
)

add_executable(PromptModifierImageViewer WIN32
    ${IMAGE_VIEWER_APP_CORE_SOURCES}
    ${IMAGE_VIEWER_WINDOW_SOURCES}
    src/imageviewer/ViewerMain.cpp
    resources/ImageViewer.rc
    resources/ImageViewer.qrc
)
target_include_directories(PromptModifierImageViewer PRIVATE src)
target_link_libraries(PromptModifierImageViewer PRIVATE ShortcutSystem GlbViewer Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
if(WIN32)
    target_link_libraries(PromptModifierImageViewer PRIVATE shlwapi shell32 advapi32 dwmapi ole32 oleaut32 uuid)
endif()
if(MSVC)
    target_compile_options(PromptModifierImageViewer PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(PromptModifierImageViewer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(BUILD_TESTING)
    add_executable(ImageViewerAppTests tests/ImageViewerAppTests.cpp ${IMAGE_VIEWER_APP_CORE_SOURCES})
    target_include_directories(ImageViewerAppTests PRIVATE src)
    target_link_libraries(ImageViewerAppTests PRIVATE ShortcutSystem Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
    if(WIN32)
        target_link_libraries(ImageViewerAppTests PRIVATE shlwapi)
    endif()
    if(MSVC)
        target_compile_options(ImageViewerAppTests PRIVATE /utf-8)
        target_compile_definitions(ImageViewerAppTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_executable(GlbViewerTests tests/GlbViewerTests.cpp
        ${IMAGE_VIEWER_APP_CORE_SOURCES} ${IMAGE_VIEWER_WINDOW_SOURCES}
        tools/MeshFlowPipelineManager/ui/SourceAssetPreview.cpp)
    target_link_libraries(GlbViewerTests PRIVATE ShortcutSystem GlbViewer)
    if(WIN32)
        target_link_libraries(GlbViewerTests PRIVATE shlwapi shell32 advapi32 dwmapi ole32 oleaut32 uuid)
    endif()
    if(MSVC)
        target_compile_options(GlbViewerTests PRIVATE /utf-8)
        target_compile_definitions(GlbViewerTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME glb_viewer_integration COMMAND GlbViewerTests)
    add_test(NAME image_viewer_app COMMAND ImageViewerAppTests)
    set_tests_properties(image_viewer_app glb_viewer_integration PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()
