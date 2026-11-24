# Pinnable taskbar entry for the Clipboard HUB. It asks PromptModifier2 to open
# the hub over the image bridge and starts it first when needed.
add_executable(PromptModifierClipboardHub WIN32
    src/clipboardhub/ClipboardHubLauncher.cpp
    src/clipboardhub/PasteAsFile.h
    src/clipboardhub/PasteAsFile.cpp
    src/clipboardhub/PasteAsFileMenu.h
    src/clipboardhub/PasteAsFileMenu.cpp
    src/imageviewer/ViewerBridgeProtocol.h
    src/imageviewer/ViewerText.h
    src/imageviewer/PromptModifierBridgeClient.h
    src/imageviewer/PromptModifierBridgeClient.cpp
    resources/ClipboardHubLauncher.rc
)
target_include_directories(PromptModifierClipboardHub PRIVATE src)
target_link_libraries(PromptModifierClipboardHub PRIVATE ShortcutSystem Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
if(WIN32)
    target_link_libraries(PromptModifierClipboardHub PRIVATE shell32 ole32 advapi32 user32)
endif()
if(MSVC)
    target_compile_options(PromptModifierClipboardHub PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(PromptModifierClipboardHub PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
