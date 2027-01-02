#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <uxtheme.h>
#include <filesystem>
#include <string>
#include "resource.h"

#ifndef SHELLBAI_VERSION_W
#define SHELLBAI_VERSION_W L"2.3.1"
#endif

#ifndef SHELLBAI_GITHUB_OWNER_W
#define SHELLBAI_GITHUB_OWNER_W L"leebayouk"
#endif

#ifndef SHELLBAI_GITHUB_REPO_W
#define SHELLBAI_GITHUB_REPO_W L"ShellBai"
#endif

constexpr UINT WM_SHELLBAI_IPC = WM_APP + 42;
constexpr UINT WM_SHELLBAI_UPDATE_RESULT = WM_APP + 43;
constexpr UINT WM_SHELLBAI_UPDATE_PROGRESS = WM_APP + 44;
constexpr UINT WM_SHELLBAI_UPDATE_DONE = WM_APP + 45;

enum ShellBaiIpcCmd : WPARAM {
    IPC_OPEN_HUB = 1,
    IPC_OPEN_SHELL = 2,
    IPC_OPEN_EXPLORER = 3,
    IPC_OPEN_REG = 4,
    IPC_RELOAD_CONFIG = 5,
    IPC_SHUTDOWN_SHELL = 6
};

inline HMENU ToMenuId(int id) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

inline HICON LoadAppIcon(bool smallIcon = false) {
    int sz = smallIcon ? GetSystemMetrics(SM_CXSMICON) : GetSystemMetrics(SM_CXICON);
    HICON h = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, sz, sz, LR_DEFAULTCOLOR | LR_SHARED));
    return h ? h : LoadIconW(nullptr, IDI_APPLICATION);
}

inline HICON LoadExplorerIcon(bool smallIcon = false) {
    int sz = smallIcon ? GetSystemMetrics(SM_CXSMICON) : GetSystemMetrics(SM_CXICON);
    HICON h = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_EXPLORER_ICON), IMAGE_ICON, sz, sz, LR_DEFAULTCOLOR | LR_SHARED));
    return h ? h : LoadAppIcon(smallIcon);
}

inline void AllowIpcMessages(HWND hwnd) {
    CHANGEFILTERSTRUCT cfs{sizeof(cfs), 0};
    ChangeWindowMessageFilterEx(hwnd, WM_SHELLBAI_IPC, MSGFLT_ALLOW, &cfs);
    ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW, &cfs);
}

inline void InitShellFileIcons() {
    HMODULE hShell = GetModuleHandleW(L"shell32.dll");
    if (!hShell) hShell = LoadLibraryExW(L"shell32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!hShell) return;
    using fnFileIconInit = BOOL(WINAPI*)(BOOL);
    if (auto initFn = reinterpret_cast<fnFileIconInit>(GetProcAddress(hShell, MAKEINTRESOURCEA(660)))) {
        initFn(TRUE);
    }
}

inline void InitWin32DarkMode() {
    HMODULE hUx = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!hUx) return;
    using fnSetPreferredAppMode = int(WINAPI*)(int);
    using fnFlushMenuThemes = void(WINAPI*)();
    if (auto setMode = reinterpret_cast<fnSetPreferredAppMode>(GetProcAddress(hUx, MAKEINTRESOURCEA(135)))) {
        setMode(2);
    }
    if (auto flushMenus = reinterpret_cast<fnFlushMenuThemes>(GetProcAddress(hUx, MAKEINTRESOURCEA(136)))) {
        flushMenus();
    }
}

inline void ApplyDarkModeToWindow(HWND hwnd) {
    if (!hwnd) return;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    HMODULE hUx = GetModuleHandleW(L"uxtheme.dll");
    if (hUx) {
        using fnAllowDark = bool(WINAPI*)(HWND, bool);
        if (auto allowDark = reinterpret_cast<fnAllowDark>(GetProcAddress(hUx, MAKEINTRESOURCEA(133)))) {
            allowDark(hwnd, true);
        }
    }
}

inline std::wstring GetExePath() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

inline std::wstring GetExeDirectory() {
    return std::filesystem::path(GetExePath()).parent_path().wstring();
}

inline std::wstring GetConfigIniPath() {
    namespace fs = std::filesystem;
    fs::path legacy = fs::path(GetExeDirectory()) / L"ShellBai.ini";
    PWSTR localApp = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localApp)) && localApp) {
        fs::path root = fs::path(localApp) / L"ShellBai";
        CoTaskMemFree(localApp);
        std::error_code ec;
        fs::create_directories(root, ec);
        fs::path target = root / L"ShellBai.ini";
        if (!fs::exists(target, ec) && fs::exists(legacy, ec)) {
            fs::copy_file(legacy, target, fs::copy_options::overwrite_existing, ec);
        }
        return target.wstring();
    }
    return legacy.wstring();
}

inline bool IsProcessElevated() {
    BOOL elevated = FALSE;
    HANDLE hToken = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        TOKEN_ELEVATION te{};
        DWORD retLen = 0;
        if (GetTokenInformation(hToken, TokenElevation, &te, sizeof(te), &retLen)) {
            elevated = (te.TokenIsElevated != 0);
        }
        CloseHandle(hToken);
    }
    return elevated != FALSE;
}

inline int ScaleDpi(int px, HWND hwnd = nullptr) {
    UINT dpi = 96;
    if (HMODULE hUser = GetModuleHandleW(L"user32.dll")) {
        using fnGetDpiWin = UINT(WINAPI*)(HWND);
        using fnGetDpiSys = UINT(WINAPI*)();
        if (hwnd) {
            if (auto f = reinterpret_cast<fnGetDpiWin>(GetProcAddress(hUser, "GetDpiForWindow"))) dpi = f(hwnd);
        } else if (auto f = reinterpret_cast<fnGetDpiSys>(GetProcAddress(hUser, "GetDpiForSystem"))) {
            dpi = f();
        }
    }
    if (dpi == 0) dpi = 96;
    return MulDiv(px, static_cast<int>(dpi), 96);
}

inline void OptimizeProcessHeap() {
#ifdef HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION
    HEAP_OPTIMIZE_RESOURCES_INFORMATION hori{};
    hori.Version = HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION;
    hori.Flags = 0;
    HeapSetInformation(GetProcessHeap(), HeapOptimizeResources, &hori, sizeof(hori));
#endif
}

inline void TrimProcessWorkingSet() {
    OptimizeProcessHeap();
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

inline void SetShellEcoMode(bool enable) {
    HANDLE hProc = GetCurrentProcess();
    DWORD throttleMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
#ifdef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
    throttleMask |= PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
#endif
    PROCESS_POWER_THROTTLING_STATE ppts{};
    ppts.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    ppts.ControlMask = throttleMask;
    ppts.StateMask = enable ? throttleMask : 0;
    SetProcessInformation(hProc, ProcessPowerThrottling, &ppts, sizeof(ppts));

    MEMORY_PRIORITY_INFORMATION mpi{};
    mpi.MemoryPriority = enable ? MEMORY_PRIORITY_LOW : MEMORY_PRIORITY_NORMAL;
    SetProcessInformation(hProc, ProcessMemoryPriority, &mpi, sizeof(mpi));

    SetPriorityClass(hProc, enable ? BELOW_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
}

inline void ForceWindowToForeground(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (IsIconic(hwnd)) {
        WINDOWPLACEMENT wp{sizeof(wp)};
        if (GetWindowPlacement(hwnd, &wp)) {
            if (wp.rcNormalPosition.right < -5000 || wp.rcNormalPosition.bottom < -5000) {
                int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
                wp.rcNormalPosition = {80, 60, (sw > 680 ? sw - 80 : 600), (sh > 520 ? sh - 100 : 420)};
                SetWindowPlacement(hwnd, &wp);
            }
        }
        ShowWindow(hwnd, SW_RESTORE);
    } else {
        ShowWindow(hwnd, SW_SHOW);
    }

    HWND fg = GetForegroundWindow();
    DWORD curTid = GetCurrentThreadId();
    DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    AllowSetForegroundWindow(ASFW_ANY);
    bool attached = (fgTid && fgTid != curTid) ? (AttachThreadInput(curTid, fgTid, TRUE) != FALSE) : false;

    BringWindowToTop(hwnd);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);

    if (attached) AttachThreadInput(curTid, fgTid, FALSE);
}

void OpenHubWindow(bool autoApplyPending = false);
void OpenShellTaskbar();
void CloseShellTaskbar();
void NotifyShellRecycleBinChanged();
void OpenShellCustomizeDialog();
void OpenExplorerWindow();
void OpenExplorerAtPath(const std::wstring& path);
void OpenRegWindow();
void RequestQuitIfNoWindows();

bool IsHubWindowOpen();
bool IsShellTaskbarOpen();
bool IsExplorerWindowOpen();
bool IsRegWindowOpen();

bool HandleExplorerAccelerator(const MSG& msg);
bool HandleShellAccelerator(const MSG& msg);
bool HandleRegAccelerator(const MSG& msg);

void RunPanicRestore(bool silent);
void RunRestoreShellVisuals(bool silent);
void RunRestoreServices(bool silent);
