#include "app_common.hpp"
#include "updater.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <psapi.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <tlhelp32.h>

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
constexpr int HUB_W = 860;
constexpr int HUB_H = 610;
constexpr int TITLEBAR_H = 40;

enum HubControlId : int {
    ID_BTN_MINIMIZE = 90,
    ID_BTN_CLOSE,

    ID_CHK_FULL_SHELL = 101,
    ID_CHK_START_MENU,
    ID_CHK_QUICK_SEARCH,
    ID_CHK_TRAY_FLYOUTS,
    ID_CHK_CLIPBAI,

    ID_CHK_SVC_WSEARCH = 120,
    ID_CHK_SVC_SYSMAIN,
    ID_CHK_SVC_DIAGTRACK,
    ID_CHK_SVC_DOSVC,
    ID_CHK_SVC_MAPSBROKER,
    ID_CHK_SVC_SPOOLER,
    ID_CHK_TIWORKER_MANUAL,
    ID_CHK_DWM_LOW_LOAD,
    ID_CHK_RESTORE_POINT,

    ID_BTN_APPLY = 201,
    ID_BTN_RESTORE_STOCK,
    ID_BTN_LAUNCH_EXPLORER,
    ID_BTN_LAUNCH_REG,
    ID_BTN_PREVIEW_SHELL,
    ID_BTN_OPEN_BACKUPS,
    ID_BTN_CHECK_UPDATE,

    ID_PREVIEW_PANEL = 301,
    ID_EDIT_LOG
};

struct ManagedService {
    int checkboxId;
    const wchar_t* serviceName;
    const wchar_t* label;
    HWND hwndChk = nullptr;
};

ManagedService g_services[] = {
    {ID_CHK_SVC_WSEARCH,    L"WSearch",    L"WSearch (Disable Windows Search Indexer)"},
    {ID_CHK_SVC_SYSMAIN,    L"SysMain",    L"SysMain (Disable Superfetch preloading)"},
    {ID_CHK_SVC_DIAGTRACK,  L"DiagTrack",  L"DiagTrack (Disable background telemetry)"},
    {ID_CHK_SVC_DOSVC,      L"DoSvc",      L"DoSvc (Disable P2P update sharing)"},
    {ID_CHK_SVC_MAPSBROKER, L"MapsBroker", L"MapsBroker (Disable offline maps manager)"},
    {ID_CHK_SVC_SPOOLER,    L"Spooler",    L"Spooler (Disable Print Spooler)"},
};

struct HubState {
    HWND hwnd = nullptr;
    HFONT hFont = nullptr;
    HFONT hBoldFont = nullptr;
    HFONT hTitleFont = nullptr;
    HFONT hSmallFont = nullptr;
    HBRUSH hBgBrush = nullptr;

    HWND chkFullShell = nullptr;
    HWND chkStartMenu = nullptr;
    HWND chkQuickSearch = nullptr;
    HWND chkTrayFlyouts = nullptr;
    HWND chkClipBai = nullptr;
    HWND chkTiWorkerManual = nullptr;
    HWND chkDwmLowLoad = nullptr;
    HWND chkRestorePoint = nullptr;

    HWND btnApply = nullptr;
    HWND btnRestore = nullptr;
    HWND btnUpdate = nullptr;
    HWND previewPanel = nullptr;
    HWND ramStockLabel = nullptr;
    HWND ramSuiteLabel = nullptr;
    HWND ramDeltaLabel = nullptr;
    HWND statusPill = nullptr;
    HWND editLog = nullptr;

    UpdateCheckResult pendingUpdate;

    std::wstring exeDir;
    std::wstring iniPath;
    std::wstring svcDefaultsIni;
    std::wstring backupRoot;
    bool pathsInit = false;
};

HubState g_hub;

void InitHubPaths() {
    if (g_hub.pathsInit) return;
    g_hub.exeDir = GetExeDirectory();
    g_hub.iniPath = (fs::path(g_hub.exeDir) / L"ShellBai.ini").wstring();

    wchar_t progData[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"ProgramData", progData, MAX_PATH) > 0) {
        fs::path root = fs::path(progData) / L"ShellBai";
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

bool IsChecked(HWND chk) {
    return chk && (SendMessageW(chk, BM_GETCHECK, 0, 0) == BST_CHECKED);
}

void AppendLog(const std::wstring& line) {
    if (!g_hub.editLog) return;
    int len = GetWindowTextLengthW(g_hub.editLog);
    SendMessageW(g_hub.editLog, EM_SETSEL, len, len);
    std::wstring lineText = line + L"\r\n";
    SendMessageW(g_hub.editLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(lineText.c_str()));
}

bool RunCommandHidden(const std::wstring& cmdLine, DWORD* outExitCode = nullptr, DWORD timeoutMs = 45000) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }

    DWORD startTick = GetTickCount();
    while (true) {
        DWORD elapsed = GetTickCount() - startTick;
        if (elapsed >= timeoutMs) break;
        DWORD waitRes = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, timeoutMs - elapsed, QS_ALLINPUT);
        if (waitRes == WAIT_OBJECT_0) break;
        if (waitRes == WAIT_OBJECT_0 + 1) {
            MSG m{};
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        } else {
            break;
        }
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
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    DWORD type = 0;
    std::wstring out;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) {
        out = buf;
    }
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
    DWORD size = sizeof(DWORD);
    DWORD type = 0;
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
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, valueName);
        RegCloseKey(hKey);
    }
}

void TerminateProcessesByName(const wchar_t* exeName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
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

void RecordOriginalServiceStart(const wchar_t* svcName) {
    int existing = GetPrivateProfileIntW(L"OriginalStart", svcName, -1, g_hub.svcDefaultsIni.c_str());
    if (existing != -1) return;
    std::wstring keyPath = L"SYSTEM\\CurrentControlSet\\Services\\" + std::wstring(svcName);
    DWORD startVal = 3;
    if (ReadRegDword(HKEY_LOCAL_MACHINE, keyPath.c_str(), L"Start", startVal)) {
        std::wstring s = std::to_wstring(startVal);
        WritePrivateProfileStringW(L"OriginalStart", svcName, s.c_str(), g_hub.svcDefaultsIni.c_str());
    }
}

void ApplyServiceToggle(const wchar_t* svcName, bool disableService) {
    RecordOriginalServiceStart(svcName);
    if (disableService) {
        RunCommandHidden(L"sc.exe config " + std::wstring(svcName) + L" start= disabled", nullptr, 10000);
        RunCommandHidden(L"sc.exe stop " + std::wstring(svcName), nullptr, 10000);
    } else {
        int orig = GetPrivateProfileIntW(L"OriginalStart", svcName, 3, g_hub.svcDefaultsIni.c_str());
        const wchar_t* mode = (orig == 2) ? L"auto" : ((orig == 4) ? L"disabled" : L"demand");
        RunCommandHidden(L"sc.exe config " + std::wstring(svcName) + L" start= " + mode, nullptr, 10000);
        if (orig == 2) RunCommandHidden(L"sc.exe start " + std::wstring(svcName), nullptr, 10000);
    }
}

void ApplyDwmLowOverhead(bool enable) {
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"EnableTransparency", enable ? 0 : 1);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"EnableAeroPeek", enable ? 0 : 1);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AlwaysHibernateThumbnails", 0);
    WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"TaskbarAnimations", enable ? 0 : 1);

    ANIMATIONINFO ai{};
    ai.cbSize = sizeof(ai);
    ai.iMinAnimate = enable ? 0 : 1;
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(ai), &ai, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETDROPSHADOW, 0, reinterpret_cast<PVOID>(static_cast<INT_PTR>(enable ? 0 : 1)), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    SystemParametersInfoW(SPI_SETMENUANIMATION, 0, reinterpret_cast<PVOID>(static_cast<INT_PTR>(enable ? 0 : 1)), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
}

void ApplyTiWorkerManualMode(bool enable) {
    RunCommandHidden(L"sc.exe config TrustedInstaller start= demand", nullptr, 10000);
    if (enable) {
        RunCommandHidden(L"sc.exe stop TrustedInstaller", nullptr, 10000);
        TerminateProcessesByName(L"TiWorker.exe");
    }
}

bool CreateSafetySnapshot(bool createRestorePoint) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t stamp[64]{};
    swprintf_s(stamp, L"backup_%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    fs::path dir = fs::path(g_hub.backupRoot) / stamp;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) { AppendLog(L"[ERROR] Could not create backup folder."); return false; }

    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" \"" + (dir / L"winlogon_hkcu.reg").wstring() + L"\" /y", nullptr, 15000);
    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows\\DWM\" \"" + (dir / L"dwm_user.reg").wstring() + L"\" /y", nullptr, 15000);
    AppendLog(L"[OK] Registry snapshot saved: " + dir.filename().wstring());

    if (createRestorePoint && IsProcessElevated()) {
        AppendLog(L"[INFO] Creating Windows System Restore Point...");
        DWORD exitCode = 1;
        RunCommandHidden(
            L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "
            L"\"Enable-ComputerRestore -Drive 'C:\\' -ErrorAction SilentlyContinue; "
            L"Checkpoint-Computer -Description 'ShellBai Pre-Change Backup' -RestorePointType MODIFY_SETTINGS\"",
            &exitCode, 90000);
        AppendLog(exitCode == 0 ? L"[OK] System Restore Point created." : L"[WARN] Restore Point skipped/rate-limited (registry backup OK).");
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
        << "echo Restoring stock Windows Explorer shell and services...\n"
        << "reg delete \"HKCU\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v Shell /f >nul 2>&1\n"
        << "reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot\" /v Shell /t REG_SZ /d \"SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /f >nul 2>&1\n"
        << "reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v Shell /t REG_SZ /d \"explorer.exe\" /f >nul 2>&1\n"
        << "reg add \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize\" /v EnableTransparency /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "reg add \"HKCU\\Software\\Microsoft\\Windows\\DWM\" /v EnableAeroPeek /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "sc config WSearch start= delayed-auto >nul 2>&1\n"
        << "sc config SysMain start= auto >nul 2>&1\n"
        << "sc config DiagTrack start= auto >nul 2>&1\n"
        << "sc config DoSvc start= delayed-auto >nul 2>&1\n"
        << "sc config MapsBroker start= demand >nul 2>&1\n"
        << "sc config Spooler start= auto >nul 2>&1\n"
        << "sc config TrustedInstaller start= demand >nul 2>&1\n"
        << "taskkill /f /im ShellBai.exe >nul 2>&1\n"
        << "start explorer.exe\n"
        << "echo.\n"
        << "echo Stock Windows Explorer restored. Sign out or restart if needed.\n"
        << "pause\n";
    out.close();
}

uint64_t MeasureProcessGroupBytes(const std::vector<const wchar_t*>& names) {
    uint64_t total = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            bool match = false;
            for (const wchar_t* n : names) if (_wcsicmp(pe.szExeFile, n) == 0) { match = true; break; }
            if (match) {
                HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                if (hProc) {
                    PROCESS_MEMORY_COUNTERS pmc{};
                    if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) total += pmc.WorkingSetSize;
                    CloseHandle(hProc);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return total;
}

void UpdateRamComparison() {
    static const std::vector<const wchar_t*> stockNames = {
        L"explorer.exe", L"SearchHost.exe", L"SearchApp.exe",
        L"StartMenuExperienceHost.exe", L"ShellExperienceHost.exe",
        L"TextInputHost.exe", L"SearchIndexer.exe"
    };
    static const std::vector<const wchar_t*> suiteNames = {L"ShellBai.exe"};

    double stockMB = static_cast<double>(MeasureProcessGroupBytes(stockNames)) / (1024.0 * 1024.0);
    double suiteMB = static_cast<double>(MeasureProcessGroupBytes(suiteNames)) / (1024.0 * 1024.0);

    wchar_t b1[96]{}, b2[96]{}, b3[128]{};
    swprintf_s(b1, L"Stock Windows Shell Processes:  %.1f MB", stockMB);
    swprintf_s(b2, L"ShellBai Single Process:        %.1f MB", suiteMB);
    if (stockMB > 1.0 && suiteMB > 0.1) {
        double diff = stockMB - suiteMB;
        swprintf_s(b3, L"Measured Difference: %.1f MB (%.0f%% lighter footprint)", diff, std::clamp((diff / stockMB) * 100.0, 0.0, 99.0));
    } else {
        swprintf_s(b3, L"Status: Running lightweight single-process ShellBai");
    }

    if (g_hub.ramStockLabel) SetWindowTextW(g_hub.ramStockLabel, b1);
    if (g_hub.ramSuiteLabel) SetWindowTextW(g_hub.ramSuiteLabel, b2);
    if (g_hub.ramDeltaLabel) SetWindowTextW(g_hub.ramDeltaLabel, b3);
}

bool EnsureElevatedOrRelaunch(const wchar_t* args) {
    if (IsProcessElevated()) return true;
    int ans = MessageBoxW(g_hub.hwnd,
        L"This action modifies Windows services or system settings and requires Administrator rights.\n\nRelaunch ShellBai Hub with Administrator privileges now?",
        L"Administrator Required", MB_ICONQUESTION | MB_YESNO);
    if (ans == IDYES) {
        ShellExecuteW(g_hub.hwnd, L"runas", GetExePath().c_str(), args, GetExeDirectory().c_str(), SW_SHOWNORMAL);
        if (g_hub.hwnd && !IsShellTaskbarOpen()) PostMessageW(g_hub.hwnd, WM_CLOSE, 0, 0);
    }
    return false;
}

void LoadCurrentSettingsIntoUI() {
    std::wstring hkcuShell = ReadRegString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
    bool isCustomShell = (hkcuShell.find(L"ShellBai.exe") != std::wstring::npos);

    SendMessageW(g_hub.chkFullShell, BM_SETCHECK, isCustomShell ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkStartMenu, BM_SETCHECK, GetPrivateProfileIntW(L"Modules", L"StartMenu", 1, g_hub.iniPath.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkQuickSearch, BM_SETCHECK, GetPrivateProfileIntW(L"Modules", L"QuickSearch", 1, g_hub.iniPath.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkTrayFlyouts, BM_SETCHECK, GetPrivateProfileIntW(L"Modules", L"TrayFlyouts", 1, g_hub.iniPath.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkClipBai, BM_SETCHECK, GetPrivateProfileIntW(L"Modules", L"ClipBai", 1, g_hub.iniPath.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkTiWorkerManual, BM_SETCHECK, GetPrivateProfileIntW(L"Modules", L"TiWorkerManual", 0, g_hub.iniPath.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkDwmLowLoad, BM_SETCHECK, GetPrivateProfileIntW(L"Modules", L"DwmLowLoad", 0, g_hub.iniPath.c_str()) ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkRestorePoint, BM_SETCHECK, BST_CHECKED, 0);

    for (auto& svc : g_services) {
        int val = GetPrivateProfileIntW(L"Services", svc.serviceName, 0, g_hub.iniPath.c_str());
        SendMessageW(svc.hwndChk, BM_SETCHECK, val ? BST_CHECKED : BST_UNCHECKED, 0);
    }

    std::wstring status = isCustomShell ? L"HKCU ShellBai Active" : L"Stock Windows Shell (HKCU Ready)";
    if (IsProcessElevated()) status += L" [Admin]";
    SetWindowTextW(g_hub.statusPill, status.c_str());
    if (g_hub.previewPanel) InvalidateRect(g_hub.previewPanel, nullptr, FALSE);
}

void ApplyToggles() {
    bool needsAdmin = IsChecked(g_hub.chkFullShell) || IsChecked(g_hub.chkTiWorkerManual) || IsChecked(g_hub.chkRestorePoint);
    for (const auto& svc : g_services) {
        if (IsChecked(svc.hwndChk)) needsAdmin = true;
    }
    if (needsAdmin && !EnsureElevatedOrRelaunch(L"--hub")) return;

    EnableWindow(g_hub.btnApply, FALSE);
    EnableWindow(g_hub.btnRestore, FALSE);

    bool fullShell = IsChecked(g_hub.chkFullShell);
    bool startMenu = IsChecked(g_hub.chkStartMenu);
    bool quickSearch = IsChecked(g_hub.chkQuickSearch);
    bool trayFlyouts = IsChecked(g_hub.chkTrayFlyouts);
    bool clipBai = IsChecked(g_hub.chkClipBai);
    bool tiWorker = IsChecked(g_hub.chkTiWorkerManual);
    bool dwmLow = IsChecked(g_hub.chkDwmLowLoad);
    bool restorePt = IsChecked(g_hub.chkRestorePoint);

    CreateSafetySnapshot(restorePt);

    WritePrivateProfileStringW(L"Modules", L"StartMenu", startMenu ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"QuickSearch", quickSearch ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TrayFlyouts", trayFlyouts ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"ClipBai", clipBai ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TiWorkerManual", tiWorker ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"DwmLowLoad", dwmLow ? L"1" : L"0", g_hub.iniPath.c_str());

    if (IsProcessElevated()) {
        for (const auto& svc : g_services) {
            bool disableIt = IsChecked(svc.hwndChk);
            ApplyServiceToggle(svc.serviceName, disableIt);
            WritePrivateProfileStringW(L"Services", svc.serviceName, disableIt ? L"1" : L"0", g_hub.iniPath.c_str());
        }
        ApplyTiWorkerManualMode(tiWorker);
        AppendLog(L"[OK] Service toggles & TrustedInstaller settings applied.");
    }

    ApplyDwmLowOverhead(dwmLow);
    AppendLog(L"[OK] DWM visual preferences updated.");

    if (fullShell) {
        WriteEmergencyDesktopScript();
        std::wstring shellCmd = L"\"" + GetExePath() + L"\" --shell";
        bool okMap = WriteRegString(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot",
            L"Shell",
            L"USR:Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
        bool okUsr = WriteRegString(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon",
            L"Shell",
            shellCmd);
        if (okMap && okUsr) {
            AppendLog(L"[OK] HKCU Shell + IniFileMapping set -> ShellBai.exe --shell");
            MessageBoxW(g_hub.hwnd,
                L"Settings applied!\n\nPer-user (HKCU) Shell + IniFileMapping are now set to ShellBai.exe --shell.\n"
                L"Emergency_Restore_Windows.bat was saved to your Desktop.\n"
                L"You can also run 'ShellBai.exe --panic' from Task Manager anytime.\n\n"
                L"Sign out and sign back in to switch cleanly to ShellBai.",
                L"ShellBai Hub", MB_ICONINFORMATION | MB_OK);
        } else {
            AppendLog(L"[ERROR] Failed to write Shell or IniFileMapping registry keys.");
        }
    } else {
        DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
        WriteRegString(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot",
            L"Shell",
            L"SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
        AppendLog(L"[OK] HKCU Shell & IniFileMapping restored to stock explorer.exe.");
    }

    if (HWND bar = FindWindowW(L"ShellBaiTaskbar", nullptr)) {
        PostMessageW(bar, WM_SHELLBAI_IPC, IPC_RELOAD_CONFIG, 0);
    }

    LoadCurrentSettingsIntoUI();
    EnableWindow(g_hub.btnApply, TRUE);
    EnableWindow(g_hub.btnRestore, TRUE);
    UpdateRamComparison();
}

LRESULT CALLBACK PreviewPanelProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        int w = rc.right, h = rc.bottom;

        HBRUSH bg = CreateSolidBrush(RGB(16, 42, 74));
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);

        HBRUSH accent = CreateSolidBrush(RGB(22, 74, 128));
        RECT panelGlow{w / 3, 0, w, h};
        FillRect(hdc, &panelGlow, accent);
        DeleteObject(accent);

        RECT expRc{44, 18, w - 44, h - 42};
        HBRUSH whiteBr = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(hdc, &expRc, whiteBr);
        DeleteObject(whiteBr);

        RECT expTitle{expRc.left, expRc.top, expRc.right, expRc.top + 18};
        HBRUSH titleBr = CreateSolidBrush(RGB(240, 244, 248));
        FillRect(hdc, &expTitle, titleBr);
        DeleteObject(titleBr);

        RECT expSide{expRc.left, expRc.top + 18, expRc.left + 64, expRc.bottom};
        HBRUSH sideBr = CreateSolidBrush(RGB(248, 250, 252));
        FillRect(hdc, &expSide, sideBr);
        DeleteObject(sideBr);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_hub.hSmallFont);
        SetTextColor(hdc, RGB(30, 41, 59));
        TextOutW(hdc, expRc.left + 8, expRc.top + 3, L"ExplorerBai (Single Process) [This PC | +]", 42);
        TextOutW(hdc, expSide.left + 6, expSide.top + 8, L"Quick access", 12);
        TextOutW(hdc, expSide.left + 6, expSide.top + 24, L"This PC", 7);
        TextOutW(hdc, expSide.right + 10, expSide.top + 8, L"Name                  Size", 26);
        TextOutW(hdc, expSide.right + 10, expSide.top + 26, L"Documents             Folder", 28);
        TextOutW(hdc, expSide.right + 10, expSide.top + 42, L"Downloads             Folder", 28);

        if (IsChecked(g_hub.chkClipBai)) {
            RECT clipRc{w - 135, h - 108, w - 12, h - 32};
            HBRUSH clipBr = CreateSolidBrush(RGB(250, 252, 255));
            FillRect(hdc, &clipRc, clipBr);
            DeleteObject(clipBr);
            FrameRect(hdc, &clipRc, static_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
            SetTextColor(hdc, RGB(0, 120, 215));
            TextOutW(hdc, clipRc.left + 6, clipRc.top + 4, L"ClipBai (Ctrl+Shift+B)", 22);
            SetTextColor(hdc, RGB(60, 60, 60));
            TextOutW(hdc, clipRc.left + 6, clipRc.top + 22, L"- Recent clip #1", 16);
            TextOutW(hdc, clipRc.left + 6, clipRc.top + 38, L"- Recent clip #2", 16);
        }

        RECT barRc{0, h - 26, w, h};
        HBRUSH barBr = CreateSolidBrush(RGB(22, 34, 52));
        FillRect(hdc, &barRc, barBr);
        DeleteObject(barBr);

        int bx = 6;
        auto drawBarChip = [&](const wchar_t* txt, int cw, COLORREF col) {
            RECT r{bx, h - 22, bx + cw, h - 4};
            HBRUSH b = CreateSolidBrush(col);
            FillRect(hdc, &r, b);
            DeleteObject(b);
            SetTextColor(hdc, RGB(240, 248, 255));
            DrawTextW(hdc, txt, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            bx += cw + 4;
        };

        if (IsChecked(g_hub.chkStartMenu)) drawBarChip(L"Start", 38, RGB(0, 130, 210));
        if (IsChecked(g_hub.chkQuickSearch)) drawBarChip(L"Search", 44, RGB(40, 58, 82));
        drawBarChip(L"Files", 36, RGB(40, 58, 82));
        if (IsChecked(g_hub.chkClipBai)) drawBarChip(L"Clip", 32, RGB(40, 58, 82));

        if (IsChecked(g_hub.chkTrayFlyouts)) {
            RECT trayRc{w - 110, h - 22, w - 6, h - 4};
            SetTextColor(hdc, RGB(215, 230, 245));
            DrawTextW(hdc, L"Net | Vol | 19:00", -1, &trayRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }

        FrameRect(hdc, &rc, static_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK HubWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_hub.hwnd = hwnd;
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_hub.hBgBrush = CreateSolidBrush(RGB(246, 248, 250));

            NONCLIENTMETRICSW ncm{};
            ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_hub.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lfBold = ncm.lfMessageFont; lfBold.lfWeight = FW_SEMIBOLD;
                g_hub.hBoldFont = CreateFontIndirectW(&lfBold);
                LOGFONTW lfTitle = ncm.lfMessageFont; lfTitle.lfWeight = FW_BOLD; lfTitle.lfHeight = -15;
                g_hub.hTitleFont = CreateFontIndirectW(&lfTitle);
                LOGFONTW lfSmall = ncm.lfMessageFont; lfSmall.lfHeight = -11;
                g_hub.hSmallFont = CreateFontIndirectW(&lfSmall);
            } else {
                g_hub.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_hub.hBoldFont = g_hub.hFont;
                g_hub.hTitleFont = g_hub.hFont;
                g_hub.hSmallFont = g_hub.hFont;
            }

            SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, HUB_W + 1, HUB_H + 1, 14, 14), TRUE);
            DWORD cornerPref = 2;
            DwmSetWindowAttribute(hwnd, 33, &cornerPref, sizeof(cornerPref));

            HWND hTitle = CreateWindowExW(0, L"STATIC", L"ShellBai v" SHELLBAI_VERSION_W,
                WS_CHILD | WS_VISIBLE, 16, 11, 145, 20, hwnd, nullptr, hInst, nullptr);
            SendMessageW(hTitle, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hTitleFont), TRUE);

            g_hub.statusPill = CreateWindowExW(0, L"STATIC", L"Stock Windows Shell (HKCU Ready)",
                WS_CHILD | WS_VISIBLE, 165, 13, 300, 18, hwnd, nullptr, hInst, nullptr);
            SendMessageW(g_hub.statusPill, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hSmallFont), TRUE);

            g_hub.btnUpdate = CreateWindowExW(0, L"BUTTON", L"Check Updates", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                HUB_W - 210, 7, 130, 26, hwnd, ToMenuId(ID_BTN_CHECK_UPDATE), hInst, nullptr);
            HWND btnMin = CreateWindowExW(0, L"BUTTON", L"-", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                HUB_W - 72, 7, 30, 26, hwnd, ToMenuId(ID_BTN_MINIMIZE), hInst, nullptr);
            HWND btnCls = CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                HUB_W - 38, 7, 30, 26, hwnd, ToMenuId(ID_BTN_CLOSE), hInst, nullptr);
            SendMessageW(g_hub.btnUpdate, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hSmallFont), TRUE);
            SendMessageW(btnMin, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);
            SendMessageW(btnCls, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);

            HWND lblMod = CreateWindowExW(0, L"STATIC", L"SHELL MODULES (SINGLE PROCESS)",
                WS_CHILD | WS_VISIBLE, 18, 52, 360, 18, hwnd, nullptr, hInst, nullptr);
            SendMessageW(lblMod, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);

            g_hub.chkFullShell = CreateWindowExW(0, L"BUTTON", L"Full Shell Replacement (HKCU current user)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, 74, 370, 22, hwnd, ToMenuId(ID_CHK_FULL_SHELL), hInst, nullptr);
            g_hub.chkStartMenu = CreateWindowExW(0, L"BUTTON", L"Win32 Start Menu (replaces StartMenuExperienceHost)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, 98, 370, 22, hwnd, ToMenuId(ID_CHK_START_MENU), hInst, nullptr);
            g_hub.chkQuickSearch = CreateWindowExW(0, L"BUTTON", L"Win32 Quick Search (Ctrl+Space)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, 122, 370, 22, hwnd, ToMenuId(ID_CHK_QUICK_SEARCH), hInst, nullptr);
            g_hub.chkTrayFlyouts = CreateWindowExW(0, L"BUTTON", L"Win32 Tray Flyouts (Volume, Clock, Network)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, 146, 370, 22, hwnd, ToMenuId(ID_CHK_TRAY_FLYOUTS), hInst, nullptr);
            g_hub.chkClipBai = CreateWindowExW(0, L"BUTTON", L"ClipBai Clipboard History (Ctrl+Shift+B)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, 170, 370, 22, hwnd, ToMenuId(ID_CHK_CLIPBAI), hInst, nullptr);

            HWND lblSvc = CreateWindowExW(0, L"STATIC", L"BACKGROUND SERVICES & OPTIMIZATIONS (REVERSIBLE)",
                WS_CHILD | WS_VISIBLE, 18, 204, 380, 18, hwnd, nullptr, hInst, nullptr);
            SendMessageW(lblSvc, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);

            int sy = 226;
            for (auto& svc : g_services) {
                svc.hwndChk = CreateWindowExW(0, L"BUTTON", svc.label,
                    WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, sy, 370, 22, hwnd, ToMenuId(svc.checkboxId), hInst, nullptr);
                SendMessageW(svc.hwndChk, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hFont), TRUE);
                sy += 24;
            }

            g_hub.chkTiWorkerManual = CreateWindowExW(0, L"BUTTON", L"TrustedInstaller Manual (stop TiWorker spikes)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, sy, 370, 22, hwnd, ToMenuId(ID_CHK_TIWORKER_MANUAL), hInst, nullptr);
            sy += 24;
            g_hub.chkDwmLowLoad = CreateWindowExW(0, L"BUTTON", L"DWM Low-Overhead Visuals (animations/Peek off)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, sy, 370, 22, hwnd, ToMenuId(ID_CHK_DWM_LOW_LOAD), hInst, nullptr);
            sy += 28;
            g_hub.chkRestorePoint = CreateWindowExW(0, L"BUTTON", L"Create Windows System Restore Point before Apply",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 18, sy, 370, 22, hwnd, ToMenuId(ID_CHK_RESTORE_POINT), hInst, nullptr);

            HWND lblPrev = CreateWindowExW(0, L"STATIC", L"LIVE LAYOUT PREVIEW (UPDATES WITH TOGGLES)",
                WS_CHILD | WS_VISIBLE, 412, 52, 430, 18, hwnd, nullptr, hInst, nullptr);
            SendMessageW(lblPrev, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);

            g_hub.previewPanel = CreateWindowExW(0, L"ShellBaiPreviewCanvas", L"",
                WS_CHILD | WS_VISIBLE, 412, 74, 430, 210, hwnd, ToMenuId(ID_PREVIEW_PANEL), hInst, nullptr);

            HWND lblRam = CreateWindowExW(0, L"STATIC", L"LIVE RAM COMPARISON (REAL WORKING SET)",
                WS_CHILD | WS_VISIBLE, 412, 296, 430, 18, hwnd, nullptr, hInst, nullptr);
            SendMessageW(lblRam, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);

            g_hub.ramStockLabel = CreateWindowExW(0, L"STATIC", L"Stock Windows Shell Processes:  measuring...",
                WS_CHILD | WS_VISIBLE, 412, 318, 430, 18, hwnd, nullptr, hInst, nullptr);
            g_hub.ramSuiteLabel = CreateWindowExW(0, L"STATIC", L"ShellBai Single Process:        measuring...",
                WS_CHILD | WS_VISIBLE, 412, 338, 430, 18, hwnd, nullptr, hInst, nullptr);
            g_hub.ramDeltaLabel = CreateWindowExW(0, L"STATIC", L"Measured Difference: ...",
                WS_CHILD | WS_VISIBLE, 412, 358, 430, 18, hwnd, nullptr, hInst, nullptr);

            g_hub.editLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
                412, 386, 430, 156, hwnd, ToMenuId(ID_EDIT_LOG), hInst, nullptr);

            HWND btnExp = CreateWindowExW(0, L"BUTTON", L"ExplorerBai", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                18, HUB_H - 46, 100, 30, hwnd, ToMenuId(ID_BTN_LAUNCH_EXPLORER), hInst, nullptr);
            HWND btnReg = CreateWindowExW(0, L"BUTTON", L"RegBai", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                126, HUB_H - 46, 86, 30, hwnd, ToMenuId(ID_BTN_LAUNCH_REG), hInst, nullptr);
            HWND btnBkp = CreateWindowExW(0, L"BUTTON", L"Backups", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                220, HUB_H - 46, 86, 30, hwnd, ToMenuId(ID_BTN_OPEN_BACKUPS), hInst, nullptr);

            HWND btnPrev = CreateWindowExW(0, L"BUTTON", L"Preview Shell", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                412, HUB_H - 46, 126, 30, hwnd, ToMenuId(ID_BTN_PREVIEW_SHELL), hInst, nullptr);
            g_hub.btnApply = CreateWindowExW(0, L"BUTTON", L"Apply & Snapshot", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                546, HUB_H - 46, 144, 30, hwnd, ToMenuId(ID_BTN_APPLY), hInst, nullptr);
            g_hub.btnRestore = CreateWindowExW(0, L"BUTTON", L"Restore Stock", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                698, HUB_H - 46, 144, 30, hwnd, ToMenuId(ID_BTN_RESTORE_STOCK), hInst, nullptr);

            HWND fontList[] = {
                g_hub.chkFullShell, g_hub.chkStartMenu, g_hub.chkQuickSearch, g_hub.chkTrayFlyouts,
                g_hub.chkClipBai, g_hub.chkTiWorkerManual, g_hub.chkDwmLowLoad, g_hub.chkRestorePoint,
                g_hub.ramStockLabel, g_hub.ramSuiteLabel, g_hub.ramDeltaLabel, g_hub.editLog,
                btnExp, btnReg, btnBkp, btnPrev, g_hub.btnApply, g_hub.btnRestore
            };
            for (HWND c : fontList) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hFont), TRUE);

            LoadCurrentSettingsIntoUI();
            UpdateRamComparison();
            SetTimer(hwnd, TIMER_RAM_ID, 2000, nullptr);
            AppendLog(L"[READY] ShellBai v" SHELLBAI_VERSION_W L" single-process Hub loaded.");
            StartAsyncUpdateCheck(hwnd);
            return 0;
        }

        case WM_SHELLBAI_IPC: {
            if (wp == IPC_OPEN_HUB) { ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
            else if (wp == IPC_OPEN_SHELL) OpenShellTaskbar();
            else if (wp == IPC_OPEN_EXPLORER) OpenExplorerWindow();
            else if (wp == IPC_OPEN_REG) OpenRegWindow();
            return 0;
        }

        case WM_SHELLBAI_UPDATE_RESULT: {
            auto* res = reinterpret_cast<UpdateCheckResult*>(lp);
            if (res) {
                g_hub.pendingUpdate = *res;
                if (res->success && res->updateAvailable) {
                    std::wstring btnTxt = L"Update to " + res->latestTag;
                    SetWindowTextW(g_hub.btnUpdate, btnTxt.c_str());
                    AppendLog(L"[UPDATE] New version available on GitHub: " + res->latestTag);
                } else if (res->success) {
                    SetWindowTextW(g_hub.btnUpdate, L"Up to Date");
                    AppendLog(L"[UPDATE] Running latest version (v" SHELLBAI_VERSION_W L").");
                } else {
                    SetWindowTextW(g_hub.btnUpdate, L"Check Updates");
                    AppendLog(L"[UPDATE] " + res->errorMessage);
                }
                EnableWindow(g_hub.btnUpdate, TRUE);
                delete res;
            }
            return 0;
        }

        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            if (pt.y >= 0 && pt.y < TITLEBAR_H && pt.x < HUB_W - 220) return HTCAPTION;
            return HTCLIENT;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_hub.hBgBrush);

            HPEN pen = CreatePen(PS_SOLID, 1, RGB(215, 222, 230));
            HGDIOBJ oldPen = SelectObject(hdc, pen);
            MoveToEx(hdc, 0, TITLEBAR_H, nullptr);
            LineTo(hdc, rc.right, TITLEBAR_H);

            HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            RoundRect(hdc, 0, 0, rc.right, rc.bottom, 14, 14);
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(pen);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetBkColor(hdc, RGB(246, 248, 250));
            SetTextColor(hdc, RGB(28, 36, 48));
            return reinterpret_cast<LRESULT>(g_hub.hBgBrush);
        }

        case WM_TIMER:
            if (wp == TIMER_RAM_ID) UpdateRamComparison();
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id >= ID_CHK_FULL_SHELL && id <= ID_CHK_RESTORE_POINT) {
                if (g_hub.previewPanel) InvalidateRect(g_hub.previewPanel, nullptr, FALSE);
                return 0;
            }
            switch (id) {
                case ID_BTN_MINIMIZE: ShowWindow(hwnd, SW_MINIMIZE); return 0;
                case ID_BTN_CLOSE: DestroyWindow(hwnd); return 0;
                case ID_BTN_APPLY: ApplyToggles(); return 0;
                case ID_BTN_RESTORE_STOCK:
                    if (EnsureElevatedOrRelaunch(L"--hub")) {
                        RunPanicRestore(false);
                        LoadCurrentSettingsIntoUI();
                        UpdateRamComparison();
                    }
                    return 0;
                case ID_BTN_LAUNCH_EXPLORER: OpenExplorerWindow(); return 0;
                case ID_BTN_LAUNCH_REG: OpenRegWindow(); return 0;
                case ID_BTN_PREVIEW_SHELL: OpenShellTaskbar(); return 0;
                case ID_BTN_OPEN_BACKUPS: {
                    std::error_code ec;
                    fs::create_directories(g_hub.backupRoot, ec);
                    ShellExecuteW(hwnd, L"open", g_hub.backupRoot.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                case ID_BTN_CHECK_UPDATE: {
                    if (g_hub.pendingUpdate.success && g_hub.pendingUpdate.updateAvailable) {
                        std::wstring prompt = L"Download and install ShellBai " + g_hub.pendingUpdate.latestTag + L" now?\nShellBai will restart automatically.";
                        if (MessageBoxW(hwnd, prompt.c_str(), L"ShellBai Auto-Updater", MB_ICONQUESTION | MB_YESNO) == IDYES) {
                            EnableWindow(g_hub.btnUpdate, FALSE);
                            SetWindowTextW(g_hub.btnUpdate, L"Updating...");
                            std::wstring err;
                            if (DownloadAndInstallUpdate(hwnd, g_hub.pendingUpdate, IsShellTaskbarOpen(), err)) {
                                PostQuitMessage(0);
                            } else {
                                MessageBoxW(hwnd, err.c_str(), L"Update Failed", MB_ICONERROR | MB_OK);
                                SetWindowTextW(g_hub.btnUpdate, L"Retry Update");
                                EnableWindow(g_hub.btnUpdate, TRUE);
                            }
                        }
                    } else {
                        EnableWindow(g_hub.btnUpdate, FALSE);
                        SetWindowTextW(g_hub.btnUpdate, L"Checking...");
                        StartAsyncUpdateCheck(hwnd);
                    }
                    return 0;
                }
            }
            break;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_RAM_ID);
            if (g_hub.hFont) { DeleteObject(g_hub.hFont); g_hub.hFont = nullptr; }
            if (g_hub.hBoldFont) { DeleteObject(g_hub.hBoldFont); g_hub.hBoldFont = nullptr; }
            if (g_hub.hTitleFont) { DeleteObject(g_hub.hTitleFont); g_hub.hTitleFont = nullptr; }
            if (g_hub.hSmallFont) { DeleteObject(g_hub.hSmallFont); g_hub.hSmallFont = nullptr; }
            if (g_hub.hBgBrush) { DeleteObject(g_hub.hBgBrush); g_hub.hBgBrush = nullptr; }
            g_hub.hwnd = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void RunPanicRestore(bool silent) {
    InitHubPaths();
    if (!silent) {
        int ans = MessageBoxW(g_hub.hwnd,
            L"Restore stock Windows Explorer (HKCU/HKLM), revert all service toggles, and restore DWM defaults?",
            L"Restore Stock Windows", MB_ICONQUESTION | MB_YESNO);
        if (ans != IDYES) return;
    }

    DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell");
    WriteRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\system.ini\\boot", L"Shell", L"SYS:Microsoft\\Windows NT\\CurrentVersion\\Winlogon");
    WriteRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", L"Shell", L"explorer.exe");

    for (const auto& svc : g_services) {
        ApplyServiceToggle(svc.serviceName, false);
        WritePrivateProfileStringW(L"Services", svc.serviceName, L"0", g_hub.iniPath.c_str());
    }
    ApplyDwmLowOverhead(false);
    ApplyTiWorkerManualMode(false);

    WritePrivateProfileStringW(L"Modules", L"StartMenu", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"QuickSearch", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TrayFlyouts", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"ClipBai", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"DwmLowLoad", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TiWorkerManual", L"0", g_hub.iniPath.c_str());

    ShellExecuteW(nullptr, L"open", L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL);
    if (!silent && g_hub.hwnd) AppendLog(L"[OK] Stock Windows Explorer and original services restored.");
}

bool IsHubWindowOpen() {
    return g_hub.hwnd != nullptr && IsWindow(g_hub.hwnd);
}

void OpenHubWindow() {
    InitHubPaths();
    if (IsHubWindowOpen()) {
        ShowWindow(g_hub.hwnd, SW_RESTORE);
        SetForegroundWindow(g_hub.hwnd);
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW pc{};
        pc.cbSize = sizeof(pc);
        pc.lpfnWndProc = PreviewPanelProc;
        pc.hInstance = hInst;
        pc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        pc.lpszClassName = L"ShellBaiPreviewCanvas";
        RegisterClassExW(&pc);

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = HubWndProc;
        wc.hInstance = hInst;
        wc.hIcon = LoadIconW(nullptr, IDI_SHIELD);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ShellBaiHubWindow";
        RegisterClassExW(&wc);
        registered = true;
    }

    int sx = (GetSystemMetrics(SM_CXSCREEN) - HUB_W) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - HUB_H) / 2;

    HWND hwnd = CreateWindowExW(
        0, L"ShellBaiHubWindow", L"ShellBai Hub",
        WS_POPUP | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        std::max(0, sx), std::max(0, sy), HUB_W, HUB_H,
        nullptr, nullptr, hInst, nullptr);

    if (hwnd) {
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }
}
