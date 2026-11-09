# Standalone area-screenshot tool. It lives in the tray, owns the global capture
# hotkey and sends captures to PromptModifier2 over the image bridge
# (src/imageviewer/ViewerBridgeProtocol.h). PromptModifier2 starts it and talks
# to it over src/screenshot/ScreenshotProtocol.h. Deployed next to PromptModifier2.exe.
add_executable(PromptModifierScreenshot WIN32
    src/screenshot/ScreenshotMain.cpp
    src/screenshot/ScreenshotService.h
    src/screenshot/ScreenshotService.cpp
    src/screenshot/ScreenshotProtocol.h
    src/screenshot/ScreenshotSettings.h
    src/screenshot/ScreenshotSettingsPanel.h
    src/screenshot/ScreenshotSettingsPanel.cpp
    src/screenshot/ScreenshotToast.h
    src/screenshot/ScreenshotToast.cpp
    src/app/WindowsAutostart.h
    src/imageviewer/ViewerBridgeProtocol.h
    src/imageviewer/ViewerText.h
    src/imageviewer/PromptModifierBridgeClient.h
    src/imageviewer/PromptModifierBridgeClient.cpp
    resources/ScreenshotTool.rc
    resources/ScreenshotTool.qrc
)
target_include_directories(PromptModifierScreenshot PRIVATE src)
target_link_libraries(PromptModifierScreenshot PRIVATE PixFlowEditor ShortcutSystem Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
if(WIN32)
    target_link_libraries(PromptModifierScreenshot PRIVATE shell32 ole32 user32)
endif()
if(MSVC)
    target_compile_options(PromptModifierScreenshot PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(PromptModifierScreenshot PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
# PromptModifier2 launches it for screenshots and the capture hotkey; keep both builds in step.
add_dependencies(${PROJECT_NAME} PromptModifierScreenshot)
