cmake_minimum_required(VERSION 3.20)
project(ShellBai VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(configure_win32_target target_name manifest_file)
    target_compile_definitions(${target_name} PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
    )
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4
            /permissive-
            /utf-8
            $<$<CONFIG:Release>:/O2 /Os /GL /Gy>
        )
        target_link_options(${target_name} PRIVATE
            /MANIFESTUAC:NO
            $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
        )
    endif()
    target_sources(${target_name} PRIVATE ${manifest_file})
endfunction()

# 1. ShellBaiHub (Frameless Control Hub, Service Toggles, Live Preview, RAM Monitor, Restore)
add_executable(ShellBaiHub WIN32 src/hub_main.cpp)
configure_win32_target(ShellBaiHub manifests/admin.manifest)
target_link_libraries(ShellBaiHub PRIVATE
    comctl32 shell32 shlwapi uxtheme ole32 user32 gdi32 advapi32 dwmapi psapi
)

# 2. ShellBai (Clean Semi-Transparent Taskbar Shell, Start Menu, Quick Search, Tray Flyouts, ClipBai)
add_executable(ShellBai WIN32 src/shell_main.cpp)
configure_win32_target(ShellBai manifests/user.manifest)
target_link_libraries(ShellBai PRIVATE
    comctl32 shell32 shlwapi uxtheme ole32 uuid user32 gdi32 advapi32 wininet dwmapi
)

# 3. ExplorerBai (Lightweight Win10 File Explorer with Tabs, Autocomplete, Clipboard & Drag-Drop)
add_executable(ExplorerBai WIN32 src/explorer_main.cpp)
configure_win32_target(ExplorerBai manifests/user.manifest)
target_link_libraries(ExplorerBai PRIVATE
    comctl32 shell32 shlwapi uxtheme ole32 user32 gdi32
)

# 4. RegBai (Lightweight Win10 Registry Editor)
add_executable(RegBai WIN32 src/reg_main.cpp)
configure_win32_target(RegBai manifests/admin.manifest)
target_link_libraries(RegBai PRIVATE
    comctl32 shell32 shlwapi uxtheme ole32 user32 gdi32 advapi32
)
