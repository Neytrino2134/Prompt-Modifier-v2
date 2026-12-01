# One viewer implementation for the canvas, Image Viewer and MeshFlow.
add_library(GlbViewer STATIC
    src/services/GlbModelLoader.cpp
    src/services/GlbMeshPrimitives.cpp
    src/services/GlbMeshParser.cpp
    src/services/GlbMeshPreview.cpp
    src/modelviewer/GlbGpuRenderer.cpp
    src/modelviewer/GlbPreviewSession.cpp
    src/modelviewer/GlbPreviewSession.h
    src/modelviewer/GlbViewport.cpp
    src/modelviewer/GlbViewport.h
)
target_include_directories(GlbViewer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(GlbViewer PUBLIC Qt6::Gui Qt6::Widgets Qt6::Network)
if(WIN32)
    target_link_libraries(GlbViewer PRIVATE d3d11 d3dcompiler)
endif()
if(MSVC)
    target_compile_options(GlbViewer PRIVATE /utf-8)
    target_compile_definitions(GlbViewer PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
