#include "app_common.hpp"
#include "updater.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <psapi.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <tlhelp32.h>
#include <winsafer.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr UINT TIMER_RAM_ID = 1;
constexpr int HUB_W = 780;
constexpr int HUB_H = 684;
constexpr int TITLEBAR_H = 44;

struct ThemePalette {
    COLORREF bg;
    COLORREF card;
    COLORREF cardBorder;
    COLORREF text;
    COLORREF muted;
    COLORREF accent;
    COLORREF accentHover;
    COLORREF pillOff;
    COLORREF btnBg;
    COLORREF btnHover;
    COLORREF dangerBg;
    COLORREF dangerHover;
    COLORREF barTrack;
};

constexpr ThemePalette DARK_THEME = {
    RGB(15, 18, 24),   // bg
    RGB(23, 28, 37),   // card
    RGB(42, 50, 66),   // cardBorder
    RGB(238, 242, 248),// text
    RGB(148, 160, 178),// muted
    RGB(0, 184, 230),  // accent
    RGB(28, 204, 248), // accentHover
    RGB(56, 65, 82),   // pillOff
    RGB(32, 39, 52),   // btnBg
    RGB(46, 56, 74),   // btnHover
    RGB(135, 42, 52),  // dangerBg
    RGB(165, 52, 64),  // dangerHover
    RGB(36, 44, 58)    // barTrack
};

constexpr ThemePalette LIGHT_THEME = {
    RGB(244, 247, 250),// bg
    RGB(255, 255, 255),// card
    RGB(216, 224, 234),// cardBorder
    RGB(22, 30, 42),   // text
    RGB(102, 114, 130),// muted
    RGB(0, 148, 204),  // accent
    RGB(0, 168, 228),  // accentHover
    RGB(196, 206, 218),// pillOff
    RGB(234, 240, 246),// btnBg
    RGB(218, 228, 238),// btnHover
    RGB(220, 68, 76),  // dangerBg
    RGB(200, 52, 62),  // dangerHover
    RGB(224, 232, 240) // barTrack
};

enum class ToggleKey {
    FullShell,
    StartMenu,
    QuickSearch,
    TrayFlyouts,
    ClipBai,
    RestorePoint,
    VisualBestPerf,
    CenteredTaskbar,
    OledTheme,
    CompactTaskbar,
    ShowStatsPill,
    TiWorkerManual,
    ManualOptionalSvcs,
    SvcWSearch,
    SvcSysMain,
    SvcDiagTrack,
    SvcDoSvc,
    SvcMapsBroker,
    SvcSpooler,
    DisableMemComp,
    SvcHostMerge,
    TrimTextInput,
    ExtraDiagSvcs
};

struct ToggleItem {
    ToggleKey key;
    const wchar_t* iniSection;
    const wchar_t* iniName;
    const wchar_t* title;
    const wchar_t* subtitle;
    const wchar_t* serviceName; // non-null for individual services
    bool value = false;
    bool initialValue = false;
    int col = 0; // 0 = left, 1 = right
    RECT rc{};
};

enum class ActionId {
    None,
    ThemeToggle,
    UpdateBtn,
    MinimizeBtn,
    CloseBtn,
    OpenExplorer,
    OpenReg,
    OpenBackups,
    OpenCustomize,
    PreviewShell,
    ApplyBtn,
    RestoreShellBtn,
    RestoreServicesBtn,
    RestoreBtn
};

struct ActionButton {
    ActionId id;
    std::wstring label;
    RECT rc{};
    bool primary = false;
    bool danger = false;
};

struct HubState {
    HWND hwnd = nullptr;
    HWND hwndTooltip = nullptr;
    bool updating = false;
    int updatePercent = 0;
    HDC bufDC = nullptr;
    HBITMAP bufBmp = nullptr;
    HGDIOBJ bufOld = nullptr;
    int bufW = 0;
    int bufH = 0;
    HFONT hFont = nullptr;
    HFONT hBoldFont = nullptr;
    HFONT hTitleFont = nullptr;
    HFONT hSmallFont = nullptr;
    HICON hAppIcon = nullptr;

    bool darkMode = true;
    bool busy = false;
    int hoverToggle = -1;
    int hoverButton = -1;

    std::wstring statusText = L"Ready. Changes save cleanly with or without System Restore Point.";
    std::wstring shellPillText = L"Stock Shell (HKCU Ready)";
    std::wstring updateBtnText = L"Check Updates";
    double stockMB = 0.0;
    double suiteMB = 0.0;
    double svchostMB = 0.0;

    UpdateCheckResult pendingUpdate;

    std::wstring exeDir;
    std::wstring iniPath;
    std::wstring svcDefaultsIni;
    std::wstring backupRoot;
    bool pathsInit = false;

    std::vector<ToggleItem> toggles;
    std::vector<ActionButton> buttons;
};

HubState g_hub;

const ThemePalette& Palette() {
    return g_hub.darkMode ? DARK_THEME : LIGHT_THEME;
}

void InitHubPaths() {
    if (g_hub.pathsInit) return;
    g_hub.exeDir = GetExeDirectory();
    g_hub.iniPath = GetConfigIniPath();

    // Use %LocalAppData%\ShellBai so non-admin backups & defaults always succeed without permission errors
    PWSTR localApp = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localApp)) && localApp) {
        fs::path root = fs::path(localApp) / L"ShellBai";
        CoTaskMemFree(localApp);
        std::error_code ec;
        fs::create_directories(root, ec);
        g_hub.backupRoot = (root / L"Backups").wstring();
        g_hub.svcDefaultsIni = (root / L"service_defaults.ini").wstring();
    } else {
        g_hub.backupRoot = (fs::path(g_hub.exeDir) / L"Backups").wstring();
        g_hub.svcDefaultsIni = (fs::path(g_hub.exeDir) / L"service_defaults.ini").wstring();
    }
    g_hub.pathsInit = true;
}

void InitToggleDefinitions() {
    if (!g_hub.toggles.empty()) return;
    g_hub.toggles = {
        {ToggleKey::FullShell,          L"Modules",  L"FullShell",       L"Full Shell Replacement",      L"Per-user HKCU + IniFileMapping",         nullptr,     false, false, 0, {}},
        {ToggleKey::StartMenu,          L"Modules",  L"StartMenu",       L"Win32 Start Menu",            L"Replaces StartMenuExperienceHost",       nullptr,     true,  true,  0, {}},
        {ToggleKey::QuickSearch,        L"Modules",  L"QuickSearch",     L"Quick Search (Ctrl+Space)",   L"Lightweight app & shortcut launcher",    nullptr,     true,  true,  0, {}},
        {ToggleKey::TrayFlyouts,        L"Modules",  L"TrayFlyouts",     L"Win32 Tray Flyouts",          L"Volume, Clock/Calendar & Network",       nullptr,     true,  true,  0, {}},
        {ToggleKey::ClipBai,            L"Modules",  L"ClipBai",         L"ClipBai (Ctrl+Shift+B)",      L"Clipboard history with auto-paste",      nullptr,     true,  true,  0, {}},
        {ToggleKey::RestorePoint,       L"Modules",  L"RestorePoint",    L"System Restore Point",        L"Optional pre-apply Windows checkpoint",  nullptr,     false, false, 0, {}},
        {ToggleKey::VisualBestPerf,     L"Modules",  L"VisualBestPerf",  L"Visual Effects: Best Perf",   L"DWM transparency, Peek & animations off",nullptr,     false, false, 0, {}},
        {ToggleKey::CenteredTaskbar,    L"Taskbar",  L"CenteredTaskbar", L"Centered Taskbar Icons",      L"Windows 11 style centered app dock",     nullptr,     false, false, 0, {}},
        {ToggleKey::OledTheme,          L"Taskbar",  L"OledTheme",       L"True OLED Stealth Theme",     L"Pitch-black taskbar, menus & flyouts",   nullptr,     false, false, 0, {}},
        {ToggleKey::CompactTaskbar,     L"Taskbar",  L"CompactTaskbar",  L"Compact Taskbar (38px)",      L"Slimmer bar height for extra screen",    nullptr,     false, false, 0, {}},
        {ToggleKey::ShowStatsPill,      L"Taskbar",  L"ShowStatsPill",   L"Taskbar CPU / RAM Pill",      L"Live lightweight stats next to tray",    nullptr,     false, false, 0, {}},

        {ToggleKey::TiWorkerManual,     L"Modules",  L"TiWorkerManual",  L"TrustedInstaller Manual",     L"Stops background TiWorker CPU spikes",   nullptr,     false, false, 1, {}},
        {ToggleKey::ManualOptionalSvcs, L"Modules",  L"ManualOptSvcs",   L"Manual-First Optional Svcs",  L"Sets Fax, RemoteRegistry, WbioSrvc",     nullptr,     false, false, 1, {}},
        {ToggleKey::SvcWSearch,         L"Services", L"WSearch",         L"Disable WSearch",             L"Stops SearchIndexer disk & RAM load",    L"WSearch",  false, false, 1, {}},
        {ToggleKey::SvcSysMain,         L"Services", L"SysMain",         L"Disable SysMain",             L"Stops Superfetch RAM preloading",        L"SysMain",  false, false, 1, {}},
        {ToggleKey::SvcDiagTrack,       L"Services", L"DiagTrack",       L"Disable DiagTrack",           L"Stops background Windows telemetry",     L"DiagTrack",false, false, 1, {}},
        {ToggleKey::SvcDoSvc,           L"Services", L"DoSvc",           L"Disable DoSvc",               L"Stops P2P Windows Update sharing",       L"DoSvc",    false, false, 1, {}},
        {ToggleKey::SvcMapsBroker,      L"Services", L"MapsBroker",      L"Disable MapsBroker",          L"Stops offline maps background service",  L"MapsBroker",false,false, 1, {}},
        {ToggleKey::SvcSpooler,         L"Services", L"Spooler",         L"Disable Print Spooler",       L"Disable if no printer is connected",     L"Spooler",  false, false, 1, {}},
        {ToggleKey::DisableMemComp,     L"Modules",  L"DisableMemComp",  L"Disable Memory Compression",  L"Disable-MMAgent -mc (reboot to apply)",  nullptr,     false, false, 1, {}},
        {ToggleKey::SvcHostMerge,       L"Modules",  L"SvcHostMerge",    L"Combine Service Hosts",       L"Raises SvcHostSplitThreshold (saves RAM)",nullptr,    false, false, 1, {}},
        {ToggleKey::TrimTextInput,      L"Modules",  L"TrimTextInput",   L"Trim Text Input Host",        L"Disables TabletInput & typing predictions",nullptr,   false, false, 1, {}},
        {ToggleKey::ExtraDiagSvcs,      L"Modules",  L"ExtraDiagSvcs",   L"Trim Extra Diag Services",    L"Manual/off: DPS, WerSvc, TrkWks, PcaSvc",nullptr,     false, false, 1, {}},
    };
}

ToggleItem* FindToggle(ToggleKey k) {
    for (auto& t : g_hub.toggles) if (t.key == k) return &t;
    return nullptr;
}

bool GetToggleVal(ToggleKey k) {
    if (auto* t = FindToggle(k)) return t->value;
    return false;
}

void LayoutHubGeometry() {
    int leftX = 24, rightX = 402;
    int colW = 354;
    int leftY = 88, rightY = 88;
    const int leftRowH = 38;
    const int rightRowH = 38;

    for (auto& t : g_hub.toggles) {
        if (t.col == 0) {
            t.rc = {leftX, leftY, leftX + colW, leftY + leftRowH - 4};
            leftY += leftRowH;
        } else {
            t.rc = {rightX, rightY, rightX + colW, rightY + rightRowH - 3};
            rightY += rightRowH;
        }
    }

    g_hub.buttons = {
        {ActionId::ThemeToggle,        g_hub.darkMode ? L"Switch to Light Theme" : L"Switch to Dark Theme", {HUB_W - 246, 9, HUB_W - 214, 35}, false, false},
        {ActionId::UpdateBtn,          g_hub.updateBtnText,                                                   {HUB_W - 206, 9, HUB_W - 84,  35}, false, false},
        {ActionId::MinimizeBtn,        L"Minimize",                                                           {HUB_W - 76,  9, HUB_W - 44,  35}, false, false},
        {ActionId::CloseBtn,           L"Close",                                                              {HUB_W - 38,  9, HUB_W - 8,   35}, false, false},

        // Per-section dedicated Restore buttons in each card header
        {ActionId::RestoreShellBtn,    L"Restore Shell",    {274, 62, 378, 84}, false, false},
        {ActionId::RestoreServicesBtn, L"Restore Services", {642, 62, 756, 84}, false, false},

        {ActionId::OpenExplorer,       L"ExplorerBai",   {16,  HUB_H - 46, 108, HUB_H - 14}, false, false},
        {ActionId::OpenReg,            L"RegBai",        {114, HUB_H - 46, 184, HUB_H - 14}, false, false},
        {ActionId::OpenBackups,        L"Backups",       {190, HUB_H - 46, 268, HUB_H - 14}, false, false},
        {ActionId::OpenCustomize,      L"Customize",     {274, HUB_H - 46, 368, HUB_H - 14}, false, false},
        {ActionId::PreviewShell,       L"Preview Shell", {376, HUB_H - 46, 492, HUB_H - 14}, false, false},
        {ActionId::ApplyBtn,           L"Apply Changes", {500, HUB_H - 46, 628, HUB_H - 14}, true,  false},
        {ActionId::RestoreBtn,         L"Restore All",   {636, HUB_H - 46, 760, HUB_H - 14}, false, true },
    };
}

void SetStatus(const std::wstring& s) {
    g_hub.statusText = s;
    if (g_hub.hwnd) InvalidateRect(g_hub.hwnd, nullptr, FALSE);
}

bool RunCommandHidden(const std::wstring& cmdLine, DWORD* outExitCode = nullptr, DWORD timeoutMs = 45000) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;

    DWORD startTick = GetTickCount();
    while (true) {
        DWORD elapsed = GetTickCount() - startTick;
        if (elapsed >= timeoutMs) break;
        DWORD waitRes = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, timeoutMs - elapsed, QS_ALLINPUT);
        if (waitRes == WAIT_OBJECT_0) break;
        if (waitRes == WAIT_OBJECT_0 + 1) {
            MSG m{};
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        } else break;
    }

    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    if (outExitCode) *outExitCode = code;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

std::wstring ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return L"";
    wchar_t buf[1024]{};
    DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
    std::wstring out;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) out = buf;
    RegCloseKey(hKey);
    return out;
}

bool WriteRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, const std::wstring& value) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return false;
    DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    LONG res = RegSetValueExW(hKey, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

bool ReadRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD& outVal) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return false;
    DWORD size = sizeof(DWORD), type = 0;
    LONG res = RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(&outVal), &size);
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS && type == REG_DWORD);
}

bool WriteDwordValue(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD data) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return false;
    LONG res = RegSetValueExW(hKey, valueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data), sizeof(data));
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

void DeleteRegValueSafe(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    for (REGSAM view : {KEY_SET_VALUE | KEY_WOW64_64KEY, KEY_SET_VALUE | KEY_WOW64_32KEY}) {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(root, subKey, 0, view, &hKey) == ERROR_SUCCESS) {
            RegDeleteValueW(hKey, valueName);
            RegCloseKey(hKey);
        }
    }
}

void TerminateProcessesByName(const wchar_t* exeName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exeName) == 0 && pe.th32ProcessID != GetCurrentProcessId()) {
                HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (hProc) { TerminateProcess(hProc, 0); CloseHandle(hProc); }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

const wchar_t* FactoryDefaultStartMode(const wchar_t* svcName) {
    if (_wcsicmp(svcName, L"WSearch") == 0 || _wcsicmp(svcName, L"DoSvc") == 0) return L"delayed-auto";
    if (_wcsicmp(svcName, L"SysMain") == 0 || _wcsicmp(svcName, L"DiagTrack") == 0 || _wcsicmp(svcName, L"Spooler") == 0) return L"auto";
    return L"demand";
}

bool IsServiceCurrentlyDisabled(const wchar_t* svcName) {
    std::wstring keyPath = L"SYSTEM\\CurrentControlSet\\Services\\" + std::wstring(svcName);
    DWORD startVal = 3;
    return ReadRegDword(HKEY_LOCAL_MACHINE, keyPath.c_str(), L"Start", startVal) && startVal == 4;
}

void RecordOriginalServiceStart(const wchar_t* svcName) {
    int existing = GetPrivateProfileIntW(L"OriginalStart", svcName, -1, g_hub.svcDefaultsIni.c_str());
    if (existing != -1) return;
    std::wstring keyPath = L"SYSTEM\\CurrentControlSet\\Services\\" + std::wstring(svcName);
    DWORD startVal = 3, delayed = 0;
    if (ReadRegDword(HKEY_LOCAL_MACHINE, keyPath.c_str(), L"Start", startVal)) {
        // Don't lock in "4 (disabled)" as original if it was already disabled; fall back to factory default on restore
        if (startVal != 4) {
            WritePrivateProfileStringW(L"OriginalStart", svcName, std::to_wstring(startVal).c_str(), g_hub.svcDefaultsIni.c_str());
            if (startVal == 2 && ReadRegDword(HKEY_LOCAL_MACHINE, keyPath.c_str(), L"DelayedAutostart", delayed) && delayed != 0) {
                WritePrivateProfileStringW(L"OriginalDelayed", svcName, L"1", g_hub.svcDefaultsIni.c_str());
            }
        }
    }
}

void ApplyMemoryCompression(bool disableIt) {
    std::wstring psCmd = disableIt
        ? L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"Disable-MMAgent -mc\""
        : L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"Enable-MMAgent -mc\"";
    RunCommandHidden(psCmd, nullptr, 20000);
}

void ApplySvcHostMerge(bool enable) {
    // Stock Windows 10 threshold is 0x00380000 (~3.67 GB). Raising it to 64 GB (0x04000000) groups compatible services
    // into shared svchost.exe containers on next reboot, reducing per-host DLL/heap RAM overhead.
    DWORD val = enable ? 0x04000000UL : 0x00380000UL;
    WriteDwordValue(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control", L"SvcHostSplitThresholdInKB", val);
}

void ApplyTrimTextInput(bool enable) {
    RecordOriginalServiceStart(L"TabletInputService");
    if (enable) {
        RunCommandHidden(L"sc.exe config TabletInputService start= disabled", nullptr, 10000);
        RunCommandHidden(L"sc.exe stop TabletInputService", nullptr, 10000);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Input\\Settings", L"EnableHwkbTextPrediction", 0);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Input\\Settings", L"MultilingualEnabled", 0);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\TabletTip\\1.7", L"EnableAutocorrection", 0);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\TabletTip\\1.7", L"EnableSpellchecking", 0);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\TabletTip\\1.7", L"EnablePredictionSpaceInsertion", 0);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\TabletTip\\1.7", L"EnableTextPrediction", 0);
        TerminateProcessesByName(L"TextInputHost.exe");
    } else {
        int orig = GetPrivateProfileIntW(L"OriginalStart", L"TabletInputService", 3, g_hub.svcDefaultsIni.c_str());
        const wchar_t* mode = (orig == 2) ? L"auto" : L"demand";
        RunCommandHidden(L"sc.exe config TabletInputService start= " + std::wstring(mode), nullptr, 10000);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Input\\Settings", L"EnableHwkbTextPrediction", 1);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\TabletTip\\1.7", L"EnableAutocorrection", 1);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\TabletTip\\1.7", L"EnableSpellchecking", 1);
    }
}

void ApplyExtraDiagServices(bool enable) {
    static const wchar_t* diagSvcs[] = {L"DPS", L"WerSvc", L"TrkWks", L"PcaSvc"};
    for (const wchar_t* s : diagSvcs) {
        RecordOriginalServiceStart(s);
        if (enable) {
            RunCommandHidden(L"sc.exe config " + std::wstring(s) + L" start= demand", nullptr, 10000);
            RunCommandHidden(L"sc.exe stop " + std::wstring(s), nullptr, 10000);
        } else {
            int orig = GetPrivateProfileIntW(L"OriginalStart", s, 3, g_hub.svcDefaultsIni.c_str());
            const wchar_t* mode = (orig == 2) ? L"auto" : L"demand";
            RunCommandHidden(L"sc.exe config " + std::wstring(s) + L" start= " + mode, nullptr, 10000);
            if (orig == 2) RunCommandHidden(L"sc.exe start " + std::wstring(s), nullptr, 10000);
        }
    }
}

bool IsWindowOwnedByExe(HWND hwnd, const wchar_t* targetExe) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return false;
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;
    wchar_t path[MAX_PATH]{};
    DWORD sz = MAX_PATH;
    bool match = false;
    if (QueryFullProcessImageNameW(hProc, 0, path, &sz)) {
        match = (_wcsicmp(fs::path(path).filename().c_str(), targetExe) == 0);
    }
    CloseHandle(hProc);
    return match;
}

void LaunchExplorerNonElevated() {
    wchar_t winDir[MAX_PATH]{};
    GetWindowsDirectoryW(winDir, MAX_PATH);
    std::wstring expPath = std::wstring(winDir) + L"\\explorer.exe";

    bool launched = false;
    if (IsProcessElevated()) {
        SAFER_LEVEL_HANDLE hLevel = nullptr;
        if (SaferCreateLevel(SAFER_SCOPEID_USER, SAFER_LEVELID_NORMALUSER, SAFER_LEVEL_OPEN, &hLevel, nullptr)) {
            HANDLE hToken = nullptr;
            if (SaferComputeTokenFromLevel(hLevel, nullptr, &hToken, 0, nullptr)) {
                STARTUPINFOW si{};
                si.cb = sizeof(si);
                wchar_t desktop[] = L"winsta0\\default";
                si.lpDesktop = desktop;
                PROCESS_INFORMATION pi{};
                std::wstring cmd = L"\"" + expPath + L"\"";
                if (CreateProcessAsUserW(hToken, expPath.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                                         CREATE_NEW_CONSOLE, nullptr, winDir, &si, &pi)) {
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                    launched = true;
                }
                CloseHandle(hToken);
            }
            SaferCloseLevel(hLevel);
        }
    }

    if (!launched) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + expPath + L"\"";
        if (CreateProcessW(expPath.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, winDir, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        } else {
            ShellExecuteW(nullptr, L"open", expPath.c_str(), nullptr, winDir, SW_SHOWNORMAL);
        }
    }
}

void ShutdownOtherShellInstancesAndStartExplorer() {
    // 1. Close in-process taskbar/desktop first
    CloseShellTaskbar();

    // 2. Ask any separate ShellBai.exe taskbar process to shut down cleanly (destroying its Shell_TrayWnd host)
    if (HWND bar = FindWindowW(L"ShellBaiTaskbar", nullptr)) {
        PostMessageW(bar, WM_SHELLBAI_IPC, IPC_SHUTDOWN_SHELL, 0);
    }

    // 3. Wait until ShellBaiTaskbar AND any ShellBai-owned Shell_TrayWnd are completely gone
    for (int i = 0; i < 15; ++i) {
        HWND bar = FindWindowW(L"ShellBaiTaskbar", nullptr);
        HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        bool shellBaiStillOwnsTray = (tray && IsWindowOwnedByExe(tray, L"ShellBai.exe"));
        if (!bar && !shellBaiStillOwnsTray) break;
        Sleep(100);
    }

    // If another ShellBai.exe process still holds Shell_TrayWnd, terminate it so explorer.exe can initialize cleanly
    if (HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr); tray && IsWindowOwnedByExe(tray, L"ShellBai.exe")) {
        TerminateProcessesByName(L"ShellBai.exe");
        Sleep(250);
    }

    // 4. Reset work area & minimized metrics so stock explorer.exe initializes its desktop and taskbar cleanly
    RECT fullScreen{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfoW(SPI_SETWORKAREA, 0, &fullScreen, SPIF_SENDCHANGE);
    MINIMIZEDMETRICS mm{}; mm.cbSize = sizeof(mm);
    if (SystemParametersInfoW(SPI_GETMINIMIZEDMETRICS, sizeof(mm), &mm, 0)) {
        mm.iArrange = ARW_BOTTOMLEFT;
        SystemParametersInfoW(SPI_SETMINIMIZEDMETRICS, sizeof(mm), &mm, SPIF_SENDCHANGE);
    }

    // 5. Launch real stock explorer.exe (non-elevated) if explorer's Shell_TrayWnd is not already present
    HWND existingTray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!existingTray || !IsWindowOwnedByExe(existingTray, L"explorer.exe")) {
        LaunchExplorerNonElevated();
        bool started = false;
        for (int i = 0; i < 30; ++i) {
            Sleep(150);
            HWND t = FindWindowW(L"Shell_TrayWnd", nullptr);
            if (t && IsWindowOwnedByExe(t, L"explorer.exe")) {
                ShowWindow(t, SW_SHOW);
                started = true;
                break;
            }
        }
        // One fallback retry in case first launch raced with teardown
        if (!started) {
            LaunchExplorerNonElevated();
            for (int i = 0; i < 20; ++i) {
                Sleep(150);
                HWND t = FindWindowW(L"Shell_TrayWnd", nullptr);
                if (t && IsWindowOwnedByExe(t, L"explorer.exe")) {
                    ShowWindow(t, SW_SHOW);
                    break;
                }
            }
        }
    } else {
        ShowWindow(existingTray, SW_SHOW);
    }
}

bool ApplyServiceState(const wchar_t* svcName, bool disableIt) {
    RecordOriginalServiceStart(svcName);

    DWORD targetStart = SERVICE_DISABLED;
    bool targetDelayed = false;
    if (!disableIt) {
        int orig = GetPrivateProfileIntW(L"OriginalStart", svcName, -1, g_hub.svcDefaultsIni.c_str());
        int origDelayed = GetPrivateProfileIntW(L"OriginalDelayed", svcName, 0, g_hub.svcDefaultsIni.c_str());
        if (orig == 2) { targetStart = SERVICE_AUTO_START; targetDelayed = (origDelayed != 0); }
        else if (orig == 3) { targetStart = SERVICE_DEMAND_START; }
        else {
            const wchar_t* defMode = FactoryDefaultStartMode(svcName);
            if (_wcsicmp(defMode, L"delayed-auto") == 0) { targetStart = SERVICE_AUTO_START; targetDelayed = true; }
            else if (_wcsicmp(defMode, L"auto") == 0) { targetStart = SERVICE_AUTO_START; }
            else { targetStart = SERVICE_DEMAND_START; }
        }
    }

    bool scmOk = false;
    SC_HANDLE hScm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (hScm) {
        DWORD access = SERVICE_CHANGE_CONFIG | (disableIt ? SERVICE_STOP : SERVICE_START);
        SC_HANDLE hSvc = OpenServiceW(hScm, svcName, access);
        if (!hSvc) hSvc = OpenServiceW(hScm, svcName, SERVICE_CHANGE_CONFIG);
        if (hSvc) {
            if (ChangeServiceConfigW(hSvc, SERVICE_NO_CHANGE, targetStart, SERVICE_NO_CHANGE,
                                     nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) {
                scmOk = true;
                if (targetStart == SERVICE_AUTO_START) {
                    SERVICE_DELAYED_AUTO_START_INFO dInfo{targetDelayed ? TRUE : FALSE};
                    ChangeServiceConfig2W(hSvc, SERVICE_CONFIG_DELAYED_AUTO_START_INFO, &dInfo);
                }
            }
            if (disableIt) {
                SERVICE_STATUS st{};
                ControlService(hSvc, SERVICE_CONTROL_STOP, &st);
            } else if (targetStart == SERVICE_AUTO_START) {
                StartServiceW(hSvc, 0, nullptr);
            }
            CloseServiceHandle(hSvc);
        }
        CloseServiceHandle(hScm);
    }

    // Direct registry fallback for protected/stubborn services (e.g. DoSvc)
    if (!scmOk) {
        std::wstring keyPath = L"SYSTEM\\CurrentControlSet\\Services\\" + std::wstring(svcName);
        scmOk = WriteDwordValue(HKEY_LOCAL_MACHINE, keyPath.c_str(), L"Start", targetStart);
        if (scmOk && targetStart == SERVICE_AUTO_START) {
            WriteDwordValue(HKEY_LOCAL_MACHINE, keyPath.c_str(), L"DelayedAutostart", targetDelayed ? 1 : 0);
        }
    }
    return scmOk;
}

void ApplyManualFirstOptionalServices(bool enable) {
    static const wchar_t* optSvcs[] = {L"Fax", L"RemoteRegistry", L"WbioSrvc"};
    for (const wchar_t* s : optSvcs) {
        RecordOriginalServiceStart(s);
        if (enable) {
            RunCommandHidden(L"sc.exe config " + std::wstring(s) + L" start= demand", nullptr, 10000);
            RunCommandHidden(L"sc.exe stop " + std::wstring(s), nullptr, 10000);
        } else {
            int orig = GetPrivateProfileIntW(L"OriginalStart", s, 3, g_hub.svcDefaultsIni.c_str());
            const wchar_t* mode = (orig == 2) ? L"auto" : ((orig == 4) ? L"disabled" : L"demand");
            RunCommandHidden(L"sc.exe config " + std::wstring(s) + L" start= " + mode, nullptr, 10000);
        }
    }
}

void ApplyVisualBestPerformance(bool enable) {
    // Reversible Windows 10 Visual Effects "Best Performance" + DWM Low-Overhead
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"EnableTransparency", enable ? 0 : 1);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"EnableAeroPeek", enable ? 0 : 1);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AlwaysHibernateThumbnails", 0);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"TaskbarAnimations", enable ? 0 : 1);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VisualEffects", L"VisualFXSetting", enable ? 2 : 0);

    ANIMATIONINFO ai{sizeof(ai), enable ? 0 : 1};
    PVOID flag = reinterpret_cast<PVOID>(static_cast<INT_PTR>(enable ? 0 : 1));
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(ai), &ai, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETDROPSHADOW, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETMENUANIMATION, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETMENUFADE, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETTOOLTIPANIMATION, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETCOMBOBOXANIMATION, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETLISTBOXSMOOTHSCROLLING, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETSELECTIONFADE, 0, flag, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

void ApplyTiWorkerManualMode(bool enable) {
    RunCommandHidden(L"sc.exe config TrustedInstaller start= demand", nullptr, 10000);
    if (enable) {
        RunCommandHidden(L"sc.exe stop TrustedInstaller", nullptr, 10000);
        TerminateProcessesByName(L"TiWorker.exe");
    }
}

bool CreateSafetySnapshot(bool createRestorePoint) {
    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t stamp[64]{};
    swprintf_s(stamp, L"backup_%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    fs::path dir = fs::path(g_hub.backupRoot) / stamp;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return false;

    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" \"" + (dir / L"winlogon_hkcu.reg").wstring() + L"\" /y", nullptr, 15000);
    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows\\DWM\" \"" + (dir / L"dwm_user.reg").wstring() + L"\" /y", nullptr, 15000);

    if (createRestorePoint && IsProcessElevated()) {
        SetStatus(L"Creating Windows System Restore Point...");
        DWORD exitCode = 1;
        RunCommandHidden(
            L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "
            L"\"Enable-ComputerRestore -Drive 'C:\\' -ErrorAction SilentlyContinue; "
            L"Checkpoint-Computer -Description 'ShellBai Pre-Change Backup' -RestorePointType MODIFY_SETTINGS\"",
            &exitCode, 90000);
    }
    return true;
}

void WriteEmergencyDesktopScript() {
    PWSTR desktop = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) || !desktop) return;
    fs::path batPath = fs::path(desktop) / L"Emergency_Restore_Windows.bat";
    CoTaskMemFree(desktop);

    std::ofstream out(batPath, std::ios::out | std::ios::trunc);
    if (!out.is_open()) return;
    out << "@echo off\n"
        << "title ShellBai Emergency Windows Restore\n"
        << "echo Restoring stock Windows Explorer shell, visual effects, and services...\n"
        << "reg delete \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v Shell /f >nul 2>&1\n"
        << "reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot\" /v Shell /t REG_SZ /d \"SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /f >nul 2>&1\n"
        << "reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v AutoRestartShell /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v Shell /t REG_SZ /d \"explorer.exe\" /f >nul 2>&1\n"
        << "reg add \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize\" /v EnableTransparency /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "reg add \"HKCU\\Software\\Microsoft\\Windows\\DWM\" /v EnableAeroPeek /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "sc config WSearch start= delayed-auto >nul 2>&1\n"
        << "sc config SysMain start= auto >nul 2>&1\n"
        << "sc config DiagTrack start= auto >nul 2>&1\n"
        << "sc config DoSvc start= delayed-auto >nul 2>&1\n"
        << "sc config MapsBroker start= demand >nul 2>&1\n"
        << "sc config Spooler start= auto >nul 2>&1\n"
        << "reg add \"HKLM\\SYSTEM\\CurrentControlSet\\Control\" /v SvcHostSplitThresholdInKB /t REG_DWORD /d 3670016 /f >nul 2>&1\n"
        << "sc config TabletInputService start= demand >nul 2>&1\n"
        << "sc config DPS start= auto >nul 2>&1\n"
        << "sc config WerSvc start= demand >nul 2>&1\n"
        << "sc config TrkWks start= auto >nul 2>&1\n"
        << "sc config PcaSvc start= demand >nul 2>&1\n"
        << "sc config TrustedInstaller start= demand >nul 2>&1\n"
        << "taskkill /f /im ShellBai.exe >nul 2>&1\n"
        << "start explorer.exe\n"
        << "echo Stock Windows Explorer restored. Sign out or restart if needed.\n"
        << "pause\n";
}

void UpdateRamComparison() {
    static const wchar_t* const kStockNames[] = {
        L"explorer.exe", L"SearchHost.exe", L"SearchApp.exe",
        L"StartMenuExperienceHost.exe", L"ShellExperienceHost.exe",
        L"TextInputHost.exe", L"SearchIndexer.exe"
    };
    uint64_t stockBytes = 0, suiteBytes = 0, svcBytes = 0;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                int bucket = 0; // 1=stock, 2=suite, 3=svchost
                if (_wcsicmp(pe.szExeFile, L"ShellBai.exe") == 0) bucket = 2;
                else if (_wcsicmp(pe.szExeFile, L"svchost.exe") == 0) bucket = 3;
                else {
                    for (const wchar_t* n : kStockNames) {
                        if (_wcsicmp(pe.szExeFile, n) == 0) { bucket = 1; break; }
                    }
                }
                if (bucket != 0) {
                    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                    if (hProc) {
                        PROCESS_MEMORY_COUNTERS pmc{};
                        if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
                            if (bucket == 1) stockBytes += pmc.WorkingSetSize;
                            else if (bucket == 2) suiteBytes += pmc.WorkingSetSize;
                            else svcBytes += pmc.WorkingSetSize;
                        }
                        CloseHandle(hProc);
                    }
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    constexpr double kToMB = 1.0 / (1024.0 * 1024.0);
    g_hub.stockMB = static_cast<double>(stockBytes) * kToMB;
    g_hub.suiteMB = static_cast<double>(suiteBytes) * kToMB;
    g_hub.svchostMB = static_cast<double>(svcBytes) * kToMB;
    if (g_hub.hwnd) {
        RECT ramCard{16, 522, 386, 632};
        InvalidateRect(g_hub.hwnd, &ramCard, FALSE);
    }
}

bool IsFullShellActuallyActive() {
    std::wstring hkcuShell = ReadRegString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
    std::wstring mapping = ReadRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot", L"Shell");
    return (hkcuShell.find(L"ShellBai.exe") != std::wstring::npos) &&
           (_wcsnicmp(mapping.c_str(), L"USR:", 4) == 0);
}

void LoadSettingsFromSystemAndIni(bool loadPendingOverrides = false) {
    InitToggleDefinitions();
    g_hub.darkMode = GetPrivateProfileIntW(L"UI", L"DarkTheme", 1, g_hub.iniPath.c_str()) != 0;

    bool fullActive = IsFullShellActuallyActive();
    for (auto& t : g_hub.toggles) {
        if (t.key == ToggleKey::FullShell) {
            t.value = fullActive;
        } else if (t.key == ToggleKey::SvcHostMerge) {
            DWORD thresh = 0;
            t.value = ReadRegDword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control", L"SvcHostSplitThresholdInKB", thresh) && (thresh >= 0x01000000UL);
        } else if (t.serviceName != nullptr) {
            t.value = IsServiceCurrentlyDisabled(t.serviceName);
        } else {
            int defVal = (t.key == ToggleKey::StartMenu || t.key == ToggleKey::QuickSearch ||
                          t.key == ToggleKey::TrayFlyouts || t.key == ToggleKey::ClipBai) ? 1 : 0;
            t.value = GetPrivateProfileIntW(t.iniSection, t.iniName, defVal, g_hub.iniPath.c_str()) != 0;
        }
        t.initialValue = t.value;

        if (loadPendingOverrides) {
            int pend = GetPrivateProfileIntW(L"PendingApply", t.iniName, -1, g_hub.iniPath.c_str());
            if (pend != -1) t.value = (pend != 0);
        }
    }

    g_hub.shellPillText = fullActive ? L"HKCU ShellBai Active" : L"Stock Shell (HKCU Ready)";
    if (IsProcessElevated()) g_hub.shellPillText += L" [Admin]";
    LayoutHubGeometry();
}

void SavePendingSelectionsForElevation() {
    for (const auto& t : g_hub.toggles) {
        WritePrivateProfileStringW(L"PendingApply", t.iniName, t.value ? L"1" : L"0", g_hub.iniPath.c_str());
    }
}

void ClearPendingSelections() {
    WritePrivateProfileStringW(L"PendingApply", nullptr, nullptr, g_hub.iniPath.c_str());
}

bool NeedsElevationForCurrentChanges() {
    for (const auto& t : g_hub.toggles) {
        bool changed = (t.value != t.initialValue);
        if (t.key == ToggleKey::FullShell && changed) return true;
        if (t.key == ToggleKey::TiWorkerManual && (changed || t.value)) return true;
        if (t.key == ToggleKey::ManualOptionalSvcs && changed) return true;
        if (t.key == ToggleKey::DisableMemComp && changed) return true;
        if (t.key == ToggleKey::SvcHostMerge && changed) return true;
        if (t.key == ToggleKey::TrimTextInput && changed) return true;
        if (t.key == ToggleKey::ExtraDiagSvcs && changed) return true;
        if (t.serviceName != nullptr && changed) return true;
        if (t.key == ToggleKey::RestorePoint && t.value) return true;
    }
    return false;
}

void ApplyToggles() {
    if (g_hub.busy) return;
    if (NeedsElevationForCurrentChanges() && !IsProcessElevated()) {
        int ans = MessageBoxW(g_hub.hwnd,
            L"One or more selected changes (Shell mapping, Windows services, or Restore Point) require Administrator rights.\n\n"
            L"Relaunch ShellBai as Administrator and apply your exact selections automatically?",
            L"Administrator Required", MB_ICONQUESTION | MB_YESNO);
        if (ans == IDYES) {
            SavePendingSelectionsForElevation();
            ShellExecuteW(g_hub.hwnd, L"runas", GetExePath().c_str(), L"--hub --apply-pending", GetExeDirectory().c_str(), SW_SHOWNORMAL);
            if (g_hub.hwnd && !IsShellTaskbarOpen()) DestroyWindow(g_hub.hwnd);
        }
        return;
    }

    g_hub.busy = true;
    SetStatus(L"Applying changes & saving safety backup...");

    bool restorePt = GetToggleVal(ToggleKey::RestorePoint);
    CreateSafetySnapshot(restorePt);

    for (const auto& t : g_hub.toggles) {
        WritePrivateProfileStringW(t.iniSection, t.iniName, t.value ? L"1" : L"0", g_hub.iniPath.c_str());
    }

    if (IsProcessElevated()) {
        for (const auto& t : g_hub.toggles) {
            if (t.serviceName && (t.value != t.initialValue || t.value)) {
                ApplyServiceState(t.serviceName, t.value);
            }
        }
        if (auto* tOpt = FindToggle(ToggleKey::ManualOptionalSvcs); tOpt && tOpt->value != tOpt->initialValue) {
            ApplyManualFirstOptionalServices(tOpt->value);
        }
        if (auto* tTi = FindToggle(ToggleKey::TiWorkerManual); tTi && (tTi->value != tTi->initialValue || tTi->value)) {
            ApplyTiWorkerManualMode(tTi->value);
        }
        if (auto* tMc = FindToggle(ToggleKey::DisableMemComp); tMc && tMc->value != tMc->initialValue) {
            ApplyMemoryCompression(tMc->value);
        }
        if (auto* tSh = FindToggle(ToggleKey::SvcHostMerge); tSh && tSh->value != tSh->initialValue) {
            ApplySvcHostMerge(tSh->value);
        }
        if (auto* tTi2 = FindToggle(ToggleKey::TrimTextInput); tTi2 && tTi2->value != tTi2->initialValue) {
            ApplyTrimTextInput(tTi2->value);
        }
        if (auto* tEd = FindToggle(ToggleKey::ExtraDiagSvcs); tEd && tEd->value != tEd->initialValue) {
            ApplyExtraDiagServices(tEd->value);
        }
    }

    if (auto* tVis = FindToggle(ToggleKey::VisualBestPerf); tVis && tVis->value != tVis->initialValue) {
        ApplyVisualBestPerformance(tVis->value);
    }

    if (auto* tShell = FindToggle(ToggleKey::FullShell); tShell && tShell->value != tShell->initialValue) {
        if (tShell->value) {
            WriteEmergencyDesktopScript();
            std::wstring shellCmd = L"\"" + GetExePath() + L"\" --shell";
            bool okAuto = WriteDwordValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"AutoRestartShell", 0);
            bool okMap = WriteRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot",
                                        L"Shell", L"USR:Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
            bool okUsr = WriteRegString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell", shellCmd);
            if (okAuto && okMap && okUsr) {
                // Live switch: kill stock explorer.exe (won't auto-respawn now that AutoRestartShell=0) and launch ShellBai taskbar
                TerminateProcessesByName(L"explorer.exe");
                OpenShellTaskbar();
                MessageBoxW(g_hub.hwnd,
                    L"Full Shell Replacement is now LIVE!\n\n"
                    L"- Stock explorer.exe has been stopped (AutoRestartShell=0).\n"
                    L"- HKCU + IniFileMapping set to ShellBai.exe --shell for future logins.\n"
                    L"- Emergency_Restore_Windows.bat was saved to your Desktop.\n\n"
                    L"Verify in Task Manager: explorer.exe is no longer running.",
                    L"ShellBai", MB_ICONINFORMATION | MB_OK);
            }
        } else {
            WriteDwordValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"AutoRestartShell", 1);
            DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
            WriteRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot",
                           L"Shell", L"SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
            ShutdownOtherShellInstancesAndStartExplorer();
        }
    }

    ClearPendingSelections();
    if (HWND bar = FindWindowW(L"ShellBaiTaskbar", nullptr)) {
        PostMessageW(bar, WM_SHELLBAI_IPC, IPC_RELOAD_CONFIG, 0);
    }

    LoadSettingsFromSystemAndIni(false);
    UpdateRamComparison();
    g_hub.busy = false;
    SetStatus(restorePt ? L"Applied with System Restore Point & registry backup." : L"Applied cleanly (registry backup saved, Restore Point skipped).");
}

void DrawRoundedRect(HDC hdc, const RECT& r, int radius, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

void FreeHubBackBuffer() {
    if (g_hub.bufDC) {
        if (g_hub.bufOld) SelectObject(g_hub.bufDC, g_hub.bufOld);
        DeleteDC(g_hub.bufDC);
        g_hub.bufDC = nullptr;
        g_hub.bufOld = nullptr;
    }
    if (g_hub.bufBmp) { DeleteObject(g_hub.bufBmp); g_hub.bufBmp = nullptr; }
    g_hub.bufW = g_hub.bufH = 0;
}

void PaintHub(HWND hwnd, HDC hdc) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_hub.bufDC || g_hub.bufW != w || g_hub.bufH != h) {
        FreeHubBackBuffer();
        g_hub.bufDC = CreateCompatibleDC(hdc);
        g_hub.bufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_hub.bufOld = SelectObject(g_hub.bufDC, g_hub.bufBmp);
        g_hub.bufW = w;
        g_hub.bufH = h;
    }
    HDC mem = g_hub.bufDC;

    const auto& pal = Palette();
    HBRUSH bgBr = CreateSolidBrush(pal.bg);
    FillRect(mem, &rc, bgBr);
    DeleteObject(bgBr);

    SetBkMode(mem, TRANSPARENT);

    // Header icon + title + status pill
    if (g_hub.hAppIcon) DrawIconEx(mem, 16, 10, g_hub.hAppIcon, 24, 24, 0, nullptr, DI_NORMAL);
    SelectObject(mem, g_hub.hTitleFont);
    SetTextColor(mem, pal.text);
    RECT titleRc{48, 10, 196, 34};
    DrawTextW(mem, L"ShellBai v" SHELLBAI_VERSION_W, -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT pillRc{202, 11, 444, 33};
    DrawRoundedRect(mem, pillRc, 12, pal.card, pal.cardBorder);
    SelectObject(mem, g_hub.hSmallFont);
    SetTextColor(mem, pal.accent);
    DrawTextW(mem, g_hub.shellPillText.c_str(), -1, &pillRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Top divider
    HPEN divPen = CreatePen(PS_SOLID, 1, pal.cardBorder);
    HGDIOBJ oldPen = SelectObject(mem, divPen);
    MoveToEx(mem, 0, TITLEBAR_H, nullptr);
    LineTo(mem, w, TITLEBAR_H);
    SelectObject(mem, oldPen);
    DeleteObject(divPen);

    // Column cards
    DrawRoundedRect(mem, {16, 56, 386, 514}, 12, pal.card, pal.cardBorder);
    DrawRoundedRect(mem, {394, 56, 764, 548}, 12, pal.card, pal.cardBorder);

    SelectObject(mem, g_hub.hBoldFont);
    SetTextColor(mem, pal.accent);
    RECT h1{28, 64, 268, 84};
    DrawTextW(mem, L"SHELL & VISUAL MODULES", -1, &h1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT h2{406, 64, 636, 84};
    DrawTextW(mem, L"SERVICES & SYSTEM LIGHTENING", -1, &h2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Toggles with custom pill switches
    for (size_t i = 0; i < g_hub.toggles.size(); ++i) {
        const auto& t = g_hub.toggles[i];
        bool hov = (static_cast<int>(i) == g_hub.hoverToggle);
        if (hov) DrawRoundedRect(mem, t.rc, 8, pal.btnBg, pal.cardBorder);

        // Pill switch on left
        int swTop = t.rc.top + ((t.rc.bottom - t.rc.top) - 20) / 2;
        RECT sw{t.rc.left + 8, swTop, t.rc.left + 44, swTop + 20};
        DrawRoundedRect(mem, sw, 18, t.value ? pal.accent : pal.pillOff, t.value ? pal.accent : pal.pillOff);
        int knobX = t.value ? (sw.right - 17) : (sw.left + 3);
        DrawRoundedRect(mem, {knobX, sw.top + 3, knobX + 14, sw.top + 17}, 14, RGB(255, 255, 255), RGB(255, 255, 255));

        SelectObject(mem, g_hub.hBoldFont);
        SetTextColor(mem, pal.text);
        RECT tr{t.rc.left + 54, t.rc.top + 2, t.rc.right - 6, t.rc.top + 18};
        DrawTextW(mem, t.title, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        SelectObject(mem, g_hub.hSmallFont);
        SetTextColor(mem, pal.muted);
        RECT sr{t.rc.left + 54, t.rc.top + 18, t.rc.right - 6, t.rc.bottom - 1};
        DrawTextW(mem, t.subtitle, -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    // Compact live RAM comparison card under left column (522..632)
    RECT ramCard{16, 522, 386, 632};
    DrawRoundedRect(mem, ramCard, 10, pal.card, pal.cardBorder);
    wchar_t ramLine[128]{};
    swprintf_s(ramLine, L"Shell RAM: Stock %.0f MB  vs  ShellBai %.1f MB", g_hub.stockMB, g_hub.suiteMB);
    SelectObject(mem, g_hub.hBoldFont);
    SetTextColor(mem, pal.text);
    RECT rl{28, 530, 374, 548};
    DrawTextW(mem, ramLine, -1, &rl, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    RECT track{28, 554, 374, 564};
    DrawRoundedRect(mem, track, 5, pal.barTrack, pal.barTrack);
    double ratio = (g_hub.stockMB > 1.0) ? std::clamp(g_hub.suiteMB / g_hub.stockMB, 0.04, 1.0) : 0.08;
    RECT fill{track.left, track.top, track.left + static_cast<int>((track.right - track.left) * ratio), track.bottom};
    DrawRoundedRect(mem, fill, 5, pal.accent, pal.accent);

    wchar_t svcLine[128]{};
    swprintf_s(svcLine, L"Service Hosts (svchost.exe) total: %.0f MB", g_hub.svchostMB);
    SelectObject(mem, g_hub.hSmallFont);
    SetTextColor(mem, pal.muted);
    RECT rSvc{28, 570, 374, 588};
    DrawTextW(mem, svcLine, -1, &rSvc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    RECT rKeys{28, 594, 374, 622};
    DrawRoundedRect(mem, rKeys, 6, pal.barTrack, pal.cardBorder);
    SetTextColor(mem, pal.accent);
    DrawTextW(mem, L"Win+E Files | Win+R Run | Win+D Desk | Win+Shift+S Snip", -1, &rKeys, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Status & live update progress card under right column (556..632)
    RECT stCard{394, 556, 764, 632};
    DrawRoundedRect(mem, stCard, 10, pal.card, pal.cardBorder);
    SelectObject(mem, g_hub.hSmallFont);
    if (g_hub.updating) {
        SetTextColor(mem, pal.text);
        RECT stTxt{406, 568, 754, 588};
        DrawTextW(mem, g_hub.statusText.c_str(), -1, &stTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT pTrack{406, 596, 754, 608};
        DrawRoundedRect(mem, pTrack, 6, pal.barTrack, pal.barTrack);
        int fillW = ((pTrack.right - pTrack.left) * std::clamp<int>(g_hub.updatePercent, 2, 100)) / 100;
        RECT pFill{pTrack.left, pTrack.top, pTrack.left + std::max<int>(8, fillW), pTrack.bottom};
        DrawRoundedRect(mem, pFill, 6, pal.accent, pal.accent);
    } else {
        SetTextColor(mem, pal.muted);
        RECT stTxt{406, 564, 754, 624};
        DrawTextW(mem, g_hub.statusText.c_str(), -1, &stTxt, DT_LEFT | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX);
    }

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_hub.buttons.size(); ++i) {
            const auto& b = g_hub.buttons[i];
            bool hov = (static_cast<int>(i) == g_hub.hoverButton);
            COLORREF fillCol = b.primary ? (hov ? pal.accentHover : pal.accent)
                             : (b.danger ? (hov ? pal.dangerHover : pal.dangerBg)
                                         : ((b.id == ActionId::CloseBtn && hov) ? pal.dangerBg : (hov ? pal.btnHover : pal.btnBg)));
            COLORREF borderCol = (b.primary || b.danger || (b.id == ActionId::CloseBtn && hov)) ? fillCol : pal.cardBorder;
            DrawRoundedRect(mem, b.rc, 8, fillCol, borderCol);

            float cx = (b.rc.left + b.rc.right) * 0.5f;
            float cy = (b.rc.top + b.rc.bottom) * 0.5f;
            COLORREF txtRgb = (b.primary || b.danger || (b.id == ActionId::CloseBtn && hov)) ? RGB(255, 255, 255) : pal.text;
            Gdiplus::Color icCol(255, GetRValue(txtRgb), GetGValue(txtRgb), GetBValue(txtRgb));
            Gdiplus::Pen gp(icCol, 1.65f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);

            if (b.id == ActionId::ThemeToggle) {
                if (g_hub.darkMode) {
                    Gdiplus::Pen sp(Gdiplus::Color(255, 250, 206, 86), 1.55f);
                    sp.SetStartCap(Gdiplus::LineCapRound); sp.SetEndCap(Gdiplus::LineCapRound);
                    g.DrawEllipse(&sp, cx - 3.6f, cy - 3.6f, 7.2f, 7.2f);
                    g.DrawLine(&sp, cx, cy - 7.0f, cx, cy - 5.4f);
                    g.DrawLine(&sp, cx, cy + 5.4f, cx, cy + 7.0f);
                    g.DrawLine(&sp, cx - 7.0f, cy, cx - 5.4f, cy);
                    g.DrawLine(&sp, cx + 5.4f, cy, cx + 7.0f, cy);
                    g.DrawLine(&sp, cx - 4.9f, cy - 4.9f, cx - 3.8f, cy - 3.8f);
                    g.DrawLine(&sp, cx + 3.8f, cy + 3.8f, cx + 4.9f, cy + 4.9f);
                    g.DrawLine(&sp, cx + 4.9f, cy - 4.9f, cx + 3.8f, cy - 3.8f);
                    g.DrawLine(&sp, cx - 3.8f, cy + 3.8f, cx - 4.9f, cy + 4.9f);
                } else {
                    g.DrawArc(&gp, cx - 5.4f, cy - 5.4f, 10.8f, 10.8f, 35.0f, 250.0f);
                    g.DrawArc(&gp, cx - 2.0f, cy - 4.8f, 7.6f, 9.6f, 80.0f, 190.0f);
                }
                continue;
            }
            if (b.id == ActionId::MinimizeBtn) {
                g.DrawLine(&gp, cx - 5.0f, cy + 1.0f, cx + 5.0f, cy + 1.0f);
                continue;
            }
            if (b.id == ActionId::CloseBtn) {
                g.DrawLine(&gp, cx - 4.4f, cy - 4.4f, cx + 4.4f, cy + 4.4f);
                g.DrawLine(&gp, cx + 4.4f, cy - 4.4f, cx - 4.4f, cy + 4.4f);
                continue;
            }

            bool isHeaderBtn = (b.id == ActionId::RestoreShellBtn || b.id == ActionId::RestoreServicesBtn);
            SelectObject(mem, (b.primary || b.danger) ? g_hub.hBoldFont : (isHeaderBtn ? g_hub.hSmallFont : g_hub.hFont));
            SetTextColor(mem, txtRgb);
            RECT tr = b.rc;

            if (b.id == ActionId::OpenExplorer || b.id == ActionId::OpenReg || b.id == ActionId::OpenBackups || b.id == ActionId::OpenCustomize) {
                float ix = static_cast<float>(b.rc.left + 15);
                if (b.id == ActionId::OpenExplorer) {
                    Gdiplus::SolidBrush fb(Gdiplus::Color(255, 240, 196, 74));
                    g.FillRectangle(&fb, ix - 5.5f, cy - 4.8f, 4.8f, 2.5f);
                    g.FillRectangle(&fb, ix - 5.5f, cy - 2.6f, 11.0f, 7.4f);
                } else if (b.id == ActionId::OpenReg) {
                    Gdiplus::Pen rp(icCol, 1.35f);
                    g.DrawRectangle(&rp, ix - 4.6f, cy - 4.6f, 3.6f, 3.6f);
                    g.DrawRectangle(&rp, ix + 1.0f, cy - 4.6f, 3.6f, 3.6f);
                    g.DrawRectangle(&rp, ix - 4.6f, cy + 1.0f, 3.6f, 3.6f);
                    g.DrawRectangle(&rp, ix + 1.0f, cy + 1.0f, 3.6f, 3.6f);
                } else if (b.id == ActionId::OpenCustomize) {
                    Gdiplus::Pen cp(icCol, 1.4f);
                    g.DrawLine(&cp, ix - 5.0f, cy - 2.4f, ix + 5.0f, cy - 2.4f);
                    g.DrawLine(&cp, ix - 5.0f, cy + 2.4f, ix + 5.0f, cy + 2.4f);
                    g.DrawEllipse(&cp, ix - 3.2f, cy - 4.2f, 3.6f, 3.6f);
                    g.DrawEllipse(&cp, ix - 0.4f, cy + 0.6f, 3.6f, 3.6f);
                } else {
                    Gdiplus::Pen bp(icCol, 1.45f);
                    g.DrawEllipse(&bp, ix - 5.0f, cy - 5.0f, 10.0f, 10.0f);
                    g.DrawLine(&bp, ix, cy - 3.0f, ix, cy + 0.5f);
                    g.DrawLine(&bp, ix, cy + 0.5f, ix + 2.6f, cy + 1.8f);
                }
                tr.left += 18;
            }
            DrawTextW(mem, b.label.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    // Outer frameless rounded border
    HPEN outPen = CreatePen(PS_SOLID, 1, pal.cardBorder);
    HGDIOBJ op2 = SelectObject(mem, outPen);
    HGDIOBJ ob2 = SelectObject(mem, GetStockObject(NULL_BRUSH));
    RoundRect(mem, 0, 0, w, h, 14, 14);
    SelectObject(mem, ob2);
    SelectObject(mem, op2);
    DeleteObject(outPen);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

void HandleHubButtonClick(HWND hwnd, ActionId id) {
    switch (id) {
        case ActionId::ThemeToggle:
            g_hub.darkMode = !g_hub.darkMode;
            WritePrivateProfileStringW(L"UI", L"DarkTheme", g_hub.darkMode ? L"1" : L"0", g_hub.iniPath.c_str());
            LayoutHubGeometry();
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        case ActionId::MinimizeBtn: ShowWindow(hwnd, SW_MINIMIZE); break;
        case ActionId::CloseBtn: DestroyWindow(hwnd); break;
        case ActionId::OpenExplorer: OpenExplorerWindow(); break;
        case ActionId::OpenReg: OpenRegWindow(); break;
        case ActionId::OpenCustomize: OpenShellCustomizeDialog(); break;
        case ActionId::PreviewShell: OpenShellTaskbar(); break;
        case ActionId::OpenBackups: {
            std::error_code ec;
            fs::create_directories(g_hub.backupRoot, ec);
            OpenExplorerAtPath(g_hub.backupRoot);
            break;
        }
        case ActionId::ApplyBtn:
            ApplyToggles();
            break;
        case ActionId::RestoreShellBtn:
            if (!IsProcessElevated()) {
                if (MessageBoxW(hwnd, L"Restoring Shell & Visual Modules (explorer.exe + Win10 visuals) requires Administrator rights.\nRelaunch as Administrator and restore Shell & Visuals now?", L"Restore Shell & Visuals", MB_ICONQUESTION | MB_YESNO) == IDYES) {
                    HINSTANCE res = ShellExecuteW(hwnd, L"runas", GetExePath().c_str(), L"--restore-shell", GetExeDirectory().c_str(), SW_SHOWNORMAL);
                    if (reinterpret_cast<INT_PTR>(res) > 32) DestroyWindow(hwnd);
                }
            } else {
                RunRestoreShellVisuals(false);
                LoadSettingsFromSystemAndIni(false);
                UpdateRamComparison();
                SetStatus(L"Shell & Visual Modules restored (your service settings were kept).");
            }
            break;
        case ActionId::RestoreServicesBtn:
            if (!IsProcessElevated()) {
                if (MessageBoxW(hwnd, L"Restoring Windows Services & System Lightening requires Administrator rights.\nRelaunch as Administrator and restore Services now?", L"Restore Services", MB_ICONQUESTION | MB_YESNO) == IDYES) {
                    HINSTANCE res = ShellExecuteW(hwnd, L"runas", GetExePath().c_str(), L"--restore-services", GetExeDirectory().c_str(), SW_SHOWNORMAL);
                    if (reinterpret_cast<INT_PTR>(res) > 32 && !IsShellTaskbarOpen()) DestroyWindow(hwnd);
                }
            } else {
                RunRestoreServices(false);
                LoadSettingsFromSystemAndIni(false);
                UpdateRamComparison();
                SetStatus(L"All Windows Services & System Lightening restored to stock defaults.");
            }
            break;
        case ActionId::RestoreBtn:
            if (!IsProcessElevated()) {
                if (MessageBoxW(hwnd, L"Restoring ALL stock Windows settings (Shell, Visuals, and Services) requires Administrator rights.\nRelaunch as Administrator and restore all now?", L"Restore All Stock", MB_ICONQUESTION | MB_YESNO) == IDYES) {
                    HINSTANCE res = ShellExecuteW(hwnd, L"runas", GetExePath().c_str(), L"--panic", GetExeDirectory().c_str(), SW_SHOWNORMAL);
                    if (reinterpret_cast<INT_PTR>(res) > 32) DestroyWindow(hwnd);
                }
            } else {
                RunPanicRestore(false);
                LoadSettingsFromSystemAndIni(false);
                UpdateRamComparison();
                SetStatus(L"All stock Windows Explorer, visuals, and services restored.");
            }
            break;
        case ActionId::UpdateBtn:
            if (g_hub.updating) break;
            if (g_hub.pendingUpdate.success && g_hub.pendingUpdate.updateAvailable) {
                std::wstring prompt = L"Download and install ShellBai " + g_hub.pendingUpdate.latestTag + L" now?\nShellBai will restart automatically.";
                if (MessageBoxW(hwnd, prompt.c_str(), L"ShellBai Auto-Updater", MB_ICONQUESTION | MB_YESNO) == IDYES) {
                    g_hub.updating = true;
                    g_hub.updatePercent = 5;
                    g_hub.updateBtnText = L"Updating...";
                    g_hub.statusText = L"Starting download...";
                    LayoutHubGeometry();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    bool relaunchShell = IsShellTaskbarOpen() || IsFullShellActuallyActive() || (FindWindowW(L"ShellBaiTaskbar", nullptr) != nullptr);
                    StartAsyncUpdateInstall(hwnd, g_hub.pendingUpdate, relaunchShell, true);
                }
            } else {
                g_hub.updateBtnText = L"Checking...";
                LayoutHubGeometry();
                InvalidateRect(hwnd, nullptr, FALSE);
                StartAsyncUpdateCheck(hwnd);
            }
            break;
        case ActionId::None: break;
    }
}

LRESULT CALLBACK HubWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_hub.hwnd = hwnd;
            AllowIpcMessages(hwnd);
            g_hub.hwndTooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (g_hub.hwndTooltip) {
                SetWindowPos(g_hub.hwndTooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                const struct { RECT r; const wchar_t* t; } tips[3] = {
                    {{HUB_W - 246, 9, HUB_W - 214, 35}, L"Toggle Light / Dark Theme"},
                    {{HUB_W - 76,  9, HUB_W - 44,  35}, L"Minimize"},
                    {{HUB_W - 38,  9, HUB_W - 8,   35}, L"Close"},
                };
                for (int i = 0; i < 3; ++i) {
                    TOOLINFOW ti{sizeof(ti)}; ti.uFlags = TTF_SUBCLASS; ti.hwnd = hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
                    ti.rect = tips[i].r; ti.lpszText = const_cast<wchar_t*>(tips[i].t);
                    SendMessageW(g_hub.hwndTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
                }
            }
            g_hub.hAppIcon = LoadAppIcon(false);

            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_hub.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lfB = ncm.lfMessageFont; lfB.lfWeight = FW_SEMIBOLD;
                g_hub.hBoldFont = CreateFontIndirectW(&lfB);
                LOGFONTW lfT = ncm.lfMessageFont; lfT.lfWeight = FW_BOLD; lfT.lfHeight = -16;
                g_hub.hTitleFont = CreateFontIndirectW(&lfT);
                LOGFONTW lfS = ncm.lfMessageFont; lfS.lfHeight = -11;
                g_hub.hSmallFont = CreateFontIndirectW(&lfS);
            } else {
                g_hub.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_hub.hBoldFont = g_hub.hTitleFont = g_hub.hSmallFont = g_hub.hFont;
            }

            SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, HUB_W + 1, HUB_H + 1, 14, 14), TRUE);
            DWORD cornerPref = 2;
            DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));

            auto* autoApplyFlag = reinterpret_cast<bool*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            bool autoApply = autoApplyFlag && *autoApplyFlag;
            LoadSettingsFromSystemAndIni(autoApply);
            UpdateRamComparison();
            SetTimer(hwnd, TIMER_RAM_ID, 2000, nullptr);
            StartAsyncUpdateCheck(hwnd);

            if (autoApply) {
                PostMessageW(hwnd, WM_APP + 55, 0, 0);
            }
            return 0;
        }

        case WM_APP + 55:
            ApplyToggles();
            return 0;

        case WM_SHELLBAI_IPC:
            if (wp == IPC_OPEN_HUB) { ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
            else if (wp == IPC_OPEN_SHELL) OpenShellTaskbar();
            else if (wp == IPC_OPEN_EXPLORER) OpenExplorerWindow();
            else if (wp == IPC_OPEN_REG) OpenRegWindow();
            return 0;

        case WM_SHELLBAI_UPDATE_RESULT: {
            if (auto* res = reinterpret_cast<UpdateCheckResult*>(lp)) {
                g_hub.pendingUpdate = *res;
                if (res->success && res->updateAvailable) {
                    g_hub.updateBtnText = L"Update " + res->latestTag;
                    SetStatus(L"New version available on GitHub: " + res->latestTag);
                } else if (res->success) {
                    g_hub.updateBtnText = L"Up to Date";
                } else {
                    g_hub.updateBtnText = L"Check Updates";
                }
                LayoutHubGeometry();
                InvalidateRect(hwnd, nullptr, FALSE);
                delete res;
            }
            return 0;
        }

        case WM_SHELLBAI_UPDATE_PROGRESS: {
            g_hub.updating = true;
            g_hub.updatePercent = std::clamp<int>(static_cast<int>(wp), 0, 100);
            if (auto* txt = reinterpret_cast<std::wstring*>(lp)) {
                g_hub.statusText = *txt;
                delete txt;
            }
            g_hub.updateBtnText = std::to_wstring(g_hub.updatePercent) + L"%";
            LayoutHubGeometry();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_SHELLBAI_UPDATE_DONE: {
            bool ok = (wp != 0);
            std::wstring errText;
            if (auto* ep = reinterpret_cast<std::wstring*>(lp)) {
                errText = *ep;
                delete ep;
            }
            if (ok) {
                if (HWND bar = FindWindowW(L"ShellBaiTaskbar", nullptr)) {
                    PostMessageW(bar, WM_SHELLBAI_IPC, IPC_SHUTDOWN_SHELL, 0);
                }
                CloseShellTaskbar();
                PostQuitMessage(0);
            } else {
                g_hub.updating = false;
                g_hub.updatePercent = 0;
                g_hub.updateBtnText = L"Retry Update";
                g_hub.statusText = errText.empty() ? L"Update failed." : errText;
                LayoutHubGeometry();
                InvalidateRect(hwnd, nullptr, FALSE);
                MessageBoxW(hwnd, g_hub.statusText.c_str(), L"Update Failed", MB_ICONERROR | MB_OK);
            }
            return 0;
        }

        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            if (pt.y >= 0 && pt.y < TITLEBAR_H && pt.x < HUB_W - 280) return HTCAPTION;
            return HTCLIENT;
        }

        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) { FreeHubBackBuffer(); TrimProcessWorkingSet(); }
            return 0;
        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintHub(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int newHT = -1, newHB = -1;
            for (size_t i = 0; i < g_hub.toggles.size(); ++i) {
                if (PtInRect(&g_hub.toggles[i].rc, pt)) { newHT = static_cast<int>(i); break; }
            }
            for (size_t i = 0; i < g_hub.buttons.size(); ++i) {
                if (PtInRect(&g_hub.buttons[i].rc, pt)) { newHB = static_cast<int>(i); break; }
            }
            if (newHT != g_hub.hoverToggle || newHB != g_hub.hoverButton) {
                g_hub.hoverToggle = newHT;
                g_hub.hoverButton = newHB;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (g_hub.hoverToggle != -1 || g_hub.hoverButton != -1) {
                g_hub.hoverToggle = -1;
                g_hub.hoverButton = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (auto& t : g_hub.toggles) {
                if (PtInRect(&t.rc, pt)) {
                    t.value = !t.value;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
            for (const auto& b : g_hub.buttons) {
                if (PtInRect(&b.rc, pt)) {
                    HandleHubButtonClick(hwnd, b.id);
                    return 0;
                }
            }
            return 0;
        }

        case WM_TIMER:
            if (wp == TIMER_RAM_ID && !IsIconic(hwnd)) UpdateRamComparison();
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_RAM_ID);
            FreeHubBackBuffer();
            if (g_hub.hFont) { DeleteObject(g_hub.hFont); g_hub.hFont = nullptr; }
            if (g_hub.hBoldFont) { DeleteObject(g_hub.hBoldFont); g_hub.hBoldFont = nullptr; }
            if (g_hub.hTitleFont) { DeleteObject(g_hub.hTitleFont); g_hub.hTitleFont = nullptr; }
            if (g_hub.hSmallFont) { DeleteObject(g_hub.hSmallFont); g_hub.hSmallFont = nullptr; }
            if (g_hub.hwndTooltip && IsWindow(g_hub.hwndTooltip)) { DestroyWindow(g_hub.hwndTooltip); g_hub.hwndTooltip = nullptr; }
            g_hub.hwnd = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void RunRestoreShellVisuals(bool silent) {
    InitHubPaths();
    InitToggleDefinitions();
    if (!silent) {
        int ans = MessageBoxW(g_hub.hwnd,
            L"Restore stock Windows Explorer shell (HKCU + IniFileMapping) and Windows visual effects?\n(Your Services & System Lightening toggles will remain untouched.)",
            L"Restore Shell & Visual Modules", MB_ICONQUESTION | MB_YESNO);
        if (ans != IDYES) return;
    }

    DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
    WriteRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot",
                   L"Shell", L"SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
    WriteDwordValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"AutoRestartShell", 1);
    WriteRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell", L"explorer.exe");

    ApplyVisualBestPerformance(false);

    WritePrivateProfileStringW(L"Modules", L"FullShell", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"VisualBestPerf", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"StartMenu", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"QuickSearch", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TrayFlyouts", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"ClipBai", L"1", g_hub.iniPath.c_str());
    ClearPendingSelections();

    ShutdownOtherShellInstancesAndStartExplorer();
}

void RunRestoreServices(bool silent) {
    InitHubPaths();
    InitToggleDefinitions();
    if (!silent) {
        int ans = MessageBoxW(g_hub.hwnd,
            L"Restore all managed Windows services (WSearch, SysMain, DiagTrack, DoSvc, MapsBroker, Spooler, TrustedInstaller, and Optional Services) to their stock startup types?\n(Your Shell & Visual Modules will remain untouched.)",
            L"Restore Services & System Lightening", MB_ICONQUESTION | MB_YESNO);
        if (ans != IDYES) return;
    }

    for (const auto& t : g_hub.toggles) {
        if (t.serviceName) {
            ApplyServiceState(t.serviceName, false);
            WritePrivateProfileStringW(t.iniSection, t.iniName, L"0", g_hub.iniPath.c_str());
        }
    }
    ApplyManualFirstOptionalServices(false);
    ApplyTiWorkerManualMode(false);
    ApplyMemoryCompression(false);
    ApplySvcHostMerge(false);
    ApplyTrimTextInput(false);
    ApplyExtraDiagServices(false);

    WritePrivateProfileStringW(L"Modules", L"TiWorkerManual", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"ManualOptSvcs", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"DisableMemComp", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"SvcHostMerge", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TrimTextInput", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"ExtraDiagSvcs", L"0", g_hub.iniPath.c_str());
    ClearPendingSelections();
}

void RunPanicRestore(bool silent) {
    InitHubPaths();
    InitToggleDefinitions();
    if (!silent) {
        int ans = MessageBoxW(g_hub.hwnd,
            L"Restore ALL stock Windows settings (Shell, Visual Effects, and all modified Services)?",
            L"Restore All Stock Windows", MB_ICONQUESTION | MB_YESNO);
        if (ans != IDYES) return;
    }
    RunRestoreServices(true);
    RunRestoreShellVisuals(true);
}

bool IsHubWindowOpen() {
    return g_hub.hwnd != nullptr && IsWindow(g_hub.hwnd);
}

void OpenHubWindow(bool autoApplyPending) {
    InitHubPaths();
    if (IsHubWindowOpen()) {
        ForceWindowToForeground(g_hub.hwnd);
        if (autoApplyPending) { LoadSettingsFromSystemAndIni(true); ApplyToggles(); }
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = HubWndProc;
        wc.hInstance = hInst;
        wc.hIcon = LoadAppIcon(false);
        wc.hIconSm = LoadAppIcon(true);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ShellBaiHubWindow";
        RegisterClassExW(&wc);
        registered = true;
    }

    int sx = (GetSystemMetrics(SM_CXSCREEN) - HUB_W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - HUB_H) / 2;
    bool flag = autoApplyPending;

    HWND hwnd = CreateWindowExW(
        0, L"ShellBaiHubWindow", L"ShellBai Hub",
        WS_POPUP | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        std::max(0, sx), std::max(0, sy), HUB_W, HUB_H,
        nullptr, nullptr, hInst, &flag);

    if (hwnd) {
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }
}
