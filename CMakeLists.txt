cmake_minimum_required(VERSION 3.20)
project(ShellBai VERSION 2.3.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(ShellBai WIN32
    src/main.cpp
    src/hub_module.cpp
    src/shell/shell_core.cpp
    src/shell/shell_menus.cpp
    src/shell/shell_taskbar.cpp
    src/shell/shell_customize.cpp
    src/explorer_module.cpp
    src/reg_module.cpp
    src/updater.cpp
    resources/app.rc
    manifests/app.manifest
)

target_include_directories(ShellBai PRIVATE src src/shell resources)

target_compile_definitions(ShellBai PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
    PSAPI_VERSION=2
    SHELLBAI_VERSION_W=L"2.3.1"
    SHELLBAI_GITHUB_OWNER_W=L"leebayouk"
    SHELLBAI_GITHUB_REPO_W=L"ShellBai"
)

if(MSVC)
    target_compile_options(ShellBai PRIVATE
        /W4
        /permissive-
        /utf-8
        $<$<CONFIG:Release>:/O2 /Os /GL /Gy /Gw>
    )
    target_link_options(ShellBai PRIVATE
        /MANIFESTUAC:NO
        /DELAYLOAD:winhttp.dll
        /DELAYLOAD:bcrypt.dll
        /DELAYLOAD:comdlg32.dll
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF=5>
    )
endif()

target_link_libraries(ShellBai PRIVATE
    comctl32
    comdlg32
    shell32
    shlwapi
    uxtheme
    ole32
    uuid
    user32
    gdi32
    gdiplus
    advapi32
    iphlpapi
    winhttp
    delayimp
    dwmapi
    bcrypt
)

enable_testing()
add_executable(ShellBaiTests tests/shellbai_tests.cpp)
target_include_directories(ShellBaiTests PRIVATE src resources)
target_compile_definitions(ShellBaiTests PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
    PSAPI_VERSION=2
    SHELLBAI_VERSION_W=L"2.3.1"
)
if(MSVC)
    target_compile_options(ShellBaiTests PRIVATE /W4 /permissive- /utf-8)
endif()
target_link_libraries(ShellBaiTests PRIVATE
    user32
    gdi32
    gdiplus
    dwmapi
    iphlpapi
    shell32
    shlwapi
    advapi32
)
add_test(NAME ShellBaiUnitAndSmokeTests COMMAND ShellBaiTests)
