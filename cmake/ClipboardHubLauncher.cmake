add_library(ClipboardDownloadSortStore STATIC
    src/clipboardhub/DownloadSortStore.cpp
    src/clipboardhub/DownloadSortNotice.cpp)
target_link_libraries(ClipboardDownloadSortStore PUBLIC Qt6::Widgets)
if(MSVC)
    target_compile_options(ClipboardDownloadSortStore PRIVATE /utf-8)
    target_compile_definitions(ClipboardDownloadSortStore PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(BUILD_TESTING)
    add_executable(DownloadSorterTests tests/DownloadSorterTests.cpp
        src/clipboardhub/DownloadSorter.h src/clipboardhub/DownloadSorter.cpp)
    target_include_directories(DownloadSorterTests PRIVATE src)
    target_link_libraries(DownloadSorterTests PRIVATE ClipboardDownloadSortStore)
    if(MSVC)
        target_compile_options(DownloadSorterTests PRIVATE /utf-8)
        target_compile_definitions(DownloadSorterTests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()
    add_test(NAME clipboard_download_sorter COMMAND DownloadSorterTests)
    set_tests_properties(clipboard_download_sorter PROPERTIES TIMEOUT 45)
endif()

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
target_link_libraries(PromptModifierClipboardHub PRIVATE ClipboardDownloadSortStore ShortcutSystem Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
if(WIN32)
    target_link_libraries(PromptModifierClipboardHub PRIVATE shell32 ole32 advapi32 user32)
endif()
if(MSVC)
    target_compile_options(PromptModifierClipboardHub PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(PromptModifierClipboardHub PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Windows 11 context menu item "Вставить как файл": an IExplorerCommand DLL (no Qt, static CRT,
# it runs in a COM surrogate) plus a signed sparse package that declares it
# (packaging/explorer-menu). Clipboard Hub settings install / remove the package.
if(WIN32)
    add_library(PromptModifierExplorerMenu SHARED
        src/clipboardhub/explorer/ExplorerMenuCommand.cpp
        src/clipboardhub/explorer/ExplorerMenu.def)
    set_target_properties(PromptModifierExplorerMenu PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
    target_link_libraries(PromptModifierExplorerMenu PRIVATE shlwapi shell32 ole32 user32 runtimeobject)
    if(MSVC)
        # C4324: padding inside the WRL module storage (SDK header).
        target_compile_options(PromptModifierExplorerMenu PRIVATE /W4 /permissive- /utf-8 /wd4324)
        target_compile_definitions(PromptModifierExplorerMenu PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    endif()
    add_dependencies(PromptModifierClipboardHub PromptModifierExplorerMenu)

    file(GLOB PM_WINSDK_BIN_DIRS LIST_DIRECTORIES true "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/10.*")
    list(SORT PM_WINSDK_BIN_DIRS COMPARE NATURAL ORDER DESCENDING)
    find_program(PM_MAKEAPPX makeappx.exe PATHS ${PM_WINSDK_BIN_DIRS} PATH_SUFFIXES x64 NO_DEFAULT_PATH)
    find_program(PM_SIGNTOOL signtool.exe PATHS ${PM_WINSDK_BIN_DIRS} PATH_SUFFIXES x64 NO_DEFAULT_PATH)
    if(PM_MAKEAPPX AND PM_SIGNTOOL)
        set(PM_EXPLORER_MENU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/packaging/explorer-menu")
        add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/PromptModifierExplorerMenu.msix"
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${PM_EXPLORER_MENU_DIR}/build-package.ps1"
                -OutDir "${CMAKE_CURRENT_BINARY_DIR}" -Makeappx "${PM_MAKEAPPX}" -Signtool "${PM_SIGNTOOL}"
            DEPENDS "${PM_EXPLORER_MENU_DIR}/AppxManifest.xml" "${PM_EXPLORER_MENU_DIR}/build-package.ps1"
                "${PM_EXPLORER_MENU_DIR}/Assets/StoreLogo.png" "${PM_EXPLORER_MENU_DIR}/Assets/Square150x150Logo.png" "${PM_EXPLORER_MENU_DIR}/Assets/Square44x44Logo.png"
            COMMENT "Packing the Explorer menu sparse package"
            VERBATIM)
        add_custom_target(PromptModifierExplorerMenuPackage DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/PromptModifierExplorerMenu.msix")
        add_dependencies(PromptModifierClipboardHub PromptModifierExplorerMenuPackage)
    else()
        message(STATUS "makeappx/signtool not found: the Windows 11 Explorer menu package is not built")
    endif()
endif()
