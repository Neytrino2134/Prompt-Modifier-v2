set(PIXFLOW_EDITOR_SOURCES
    src/pixflow/canvas/CanvasRenderer.cpp
    src/pixflow/canvas/CanvasRenderer.h
    src/pixflow/canvas/CanvasWidget.cpp
    src/pixflow/canvas/CanvasWidget.h
    src/pixflow/capture/CaptureOverlayWidget.cpp
    src/pixflow/capture/CaptureOverlayWidget.h
    src/pixflow/capture/ScreenCaptureEngine.cpp
    src/pixflow/capture/ScreenCaptureEngine.h
    src/pixflow/clipboard/ClipboardHistory.cpp
    src/pixflow/clipboard/ClipboardHistoryItems.cpp
    src/pixflow/clipboard/ClipboardHistoryStorage.cpp
    src/pixflow/clipboard/ClipboardHistory.h
    src/pixflow/clipboard/ClipboardManager.cpp
    src/pixflow/clipboard/ClipboardManager.h
    src/pixflow/commands/CanvasCommands.cpp
    src/pixflow/commands/CanvasCommands.h
    src/pixflow/document/Document.cpp
    src/pixflow/document/Document.h
    src/pixflow/document/DocumentManager.cpp
    src/pixflow/document/DocumentManager.h
    src/pixflow/hotkeys/AssignShortcutDialog.cpp
    src/pixflow/hotkeys/AssignShortcutDialog.h
    src/pixflow/hotkeys/BlenderContextMenu.cpp
    src/pixflow/hotkeys/BlenderContextMenu.h
    src/pixflow/hotkeys/HotkeyManager.cpp
    src/pixflow/hotkeys/HotkeyManager.h
    src/pixflow/hotkeys/QuickFavoritesPopup.cpp
    src/pixflow/hotkeys/QuickFavoritesPopup.h
    src/pixflow/layers/BitmapLayer.cpp
    src/pixflow/layers/BitmapLayer.h
    src/pixflow/layers/BlendModes.cpp
    src/pixflow/layers/BlendModes.h
    src/pixflow/layers/Layer.cpp
    src/pixflow/layers/Layer.h
    src/pixflow/layers/LayerStack.cpp
    src/pixflow/layers/LayerStack.h
    src/pixflow/layers/ShapeLayer.cpp
    src/pixflow/layers/ShapeLayer.h
    src/pixflow/layers/TextLayer.cpp
    src/pixflow/layers/TextLayer.h
    src/pixflow/platform/windows/WindowsPlatform.cpp
    src/pixflow/platform/windows/WindowsPlatform.h
    src/pixflow/selection/MagicWand.cpp
    src/pixflow/selection/MagicWand.h
    src/pixflow/selection/SelectionMask.cpp
    src/pixflow/selection/SelectionMask.h
    src/pixflow/selection/SelectionOps.cpp
    src/pixflow/selection/SelectionOps.h
    src/pixflow/storage/AutosaveManager.cpp
    src/pixflow/storage/AutosaveManager.h
    src/pixflow/storage/ProjectSerializer.cpp
    src/pixflow/storage/ProjectSerializer.h
    src/pixflow/tools/BlurPixelateTool.cpp
    src/pixflow/tools/BlurPixelateTool.h
    src/pixflow/tools/BrushTool.cpp
    src/pixflow/tools/BrushTool.h
    src/pixflow/tools/ColorPickerTool.cpp
    src/pixflow/tools/ColorPickerTool.h
    src/pixflow/tools/CropTool.cpp
    src/pixflow/tools/CropTool.h
    src/pixflow/tools/EraserTool.cpp
    src/pixflow/tools/EraserTool.h
    src/pixflow/tools/FillBucketTool.cpp
    src/pixflow/tools/FillBucketTool.h
    src/pixflow/tools/ITool.h
    src/pixflow/tools/MagicWandTool.cpp
    src/pixflow/tools/MagicWandTool.h
    src/pixflow/tools/MoveTool.cpp
    src/pixflow/tools/MoveTool.h
    src/pixflow/tools/NavigationTools.cpp
    src/pixflow/tools/NavigationTools.h
    src/pixflow/tools/SelectionTools.cpp
    src/pixflow/tools/SelectionTools.h
    src/pixflow/tools/ShapeTool.cpp
    src/pixflow/tools/ShapeTool.h
    src/pixflow/tools/TextTool.cpp
    src/pixflow/tools/TextTool.h
    src/pixflow/tools/ToolManager.cpp
    src/pixflow/tools/ToolManager.h
    src/pixflow/ui/ClipboardCardWidget.cpp
    src/pixflow/ui/ClipboardCardWidget.h
    src/pixflow/ui/ClipboardHistoryDialog.cpp
    src/pixflow/ui/ClipboardHistoryDialog.h
    src/pixflow/ui/FloatingQuickToolbar.cpp
    src/pixflow/ui/FloatingQuickToolbar.h
    src/pixflow/ui/KeymapWidget.cpp
    src/pixflow/ui/KeymapWidget.h
    src/pixflow/ui/LayersPanel.cpp
    src/pixflow/ui/LayersPanel.h
    src/pixflow/ui/MainWindow.cpp
    src/pixflow/ui/MainWindowCommands.cpp
    src/pixflow/ui/MainWindowToolbar.cpp
    src/pixflow/ui/MainWindowHeader.cpp
    src/pixflow/ui/MainWindowPanels.cpp
    src/pixflow/ui/MainWindowDocuments.cpp
    src/pixflow/ui/MainWindowClipboard.cpp
    src/pixflow/ui/EditorToolButtons.cpp
    src/pixflow/ui/MainWindow.h
    src/pixflow/ui/PropertiesPanel.cpp
    src/pixflow/ui/PropertiesPanel.h
    src/pixflow/ui/RecentCapturesDialog.cpp
    src/pixflow/ui/RecentCapturesDialog.h
    src/pixflow/ui/ToolOptionsBar.cpp
    src/pixflow/ui/ToolOptionsBar.h
    src/pixflow/viewer/MiniImageViewer.cpp
    src/pixflow/viewer/MiniImageViewer.h
    src/pixflow/viewer/ViewerManager.cpp
    src/pixflow/viewer/ViewerManager.h
)
add_library(PixFlowEditor STATIC ${PIXFLOW_EDITOR_SOURCES})
target_include_directories(PixFlowEditor PUBLIC src)
target_link_libraries(PixFlowEditor PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets PRIVATE dwmapi user32 gdi32 shell32 ole32 shcore)
target_link_libraries(PixFlowEditor PUBLIC ShortcutSystem)
if(MSVC)
    target_compile_options(PixFlowEditor PRIVATE /utf-8)
    target_compile_definitions(PixFlowEditor PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(BUILD_TESTING)
    add_executable(PixFlowCoreTests
        tests/pixflow/test_main.cpp tests/pixflow/test_document.cpp
        tests/pixflow/test_selection.cpp tests/pixflow/test_layers.cpp
        tests/pixflow/test_serialization.cpp tests/pixflow/test_hotkeys.cpp)
    target_link_libraries(PixFlowCoreTests PRIVATE PixFlowEditor)
    if(MSVC)
        target_compile_options(PixFlowCoreTests PRIVATE /utf-8 /UNDEBUG)
    endif()
    add_test(NAME pixflow_editor_core COMMAND PixFlowCoreTests)
    set_tests_properties(pixflow_editor_core PROPERTIES TIMEOUT 60
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=D:/Qt/6.8.2/msvc2022_64/plugins/platforms;PATH=D:/Qt/6.8.2/msvc2022_64/bin\;$ENV{PATH}")
endif()
