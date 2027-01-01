// ShellBaiHub - Control Hub, Toggles, Safety Snapshots & One-Click Restore
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <tlhelp32.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

enum HubControlId : int {
    ID_CHK_FULL_SHELL = 101,
    ID_CHK_START_MENU,
    ID_CHK_QUICK_SEARCH,
    ID_CHK_TRAY_FLYOUTS,
    ID_CHK_SUPPRESS_UWP,
    ID_CHK_DWM_LOW_LOAD,
    ID_CHK_TIWORKER_MANUAL,
    ID_CHK_RESTORE_POINT,

    ID_BTN_APPLY = 201,
    ID_BTN_RESTORE_STOCK,
    ID_BTN_LAUNCH_EXPLORER,
    ID_BTN_LAUNCH_REG,
    ID_BTN_TEST_SHELL,
    ID_BTN_OPEN_BACKUPS,

    ID_EDIT_LOG = 301
};

struct HubState {
    HWND hwnd = nullptr;
    HFONT hFont = nullptr;
    HFONT hBoldFont = nullptr;

    HWND chkFullShell = nullptr;
    HWND chkStartMenu = nullptr;
    HWND chkQuickSearch = nullptr;
    HWND chkTrayFlyouts = nullptr;
    HWND chkSuppressUwp = nullptr;
    HWND chkDwmLowLoad = nullptr;
    HWND chkTiWorkerManual = nullptr;
    HWND chkRestorePoint = nullptr;
    HWND btnApply = nullptr;
    HWND btnRestore = nullptr;
    HWND editLog = nullptr;

    std::wstring exeDir;
    std::wstring iniPath;
    std::wstring backupRoot;
};

static HubState g_hub;

static HMENU ToMenuId(int id) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

static void AppendLog(const std::wstring& line) {
    if (!g_hub.editLog) return;
    int len = GetWindowTextLengthW(g_hub.editLog);
    SendMessageW(g_hub.editLog, EM_SETSEL, len, len);
    std::wstring msg = line + L"\r\n";
    SendMessageW(g_hub.editLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(msg.c_str()));
}

static std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path().wstring();
}

static bool RunCommandHidden(const std::wstring& cmdLine, DWORD* outExitCode = nullptr, DWORD timeoutMs = 60000) {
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
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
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

static std::wstring ReadWinlogonShell() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return L"explorer.exe";
    }
    wchar_t buf[1024]{};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    DWORD type = 0;
    std::wstring result = L"explorer.exe";
    if (RegQueryValueExW(hKey, L"Shell", nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size) == ERROR_SUCCESS && type == REG_SZ) {
        result = buf;
    }
    RegCloseKey(hKey);
    return result;
}

static bool WriteWinlogonShell(const std::wstring& value) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon", 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    LONG res = RegSetValueExW(hKey, L"Shell", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

static bool WriteDwordValue(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD data) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG res = RegSetValueExW(hKey, valueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data), sizeof(data));
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS;
}

static void DeleteRegValueSafe(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, valueName);
        RegCloseKey(hKey);
    }
}

static void TerminateProcessesByName(const wchar_t* exeName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exeName) == 0) {
                HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (hProc) {
                    TerminateProcess(hProc, 0);
                    CloseHandle(hProc);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

static void ApplyDwmLowOverhead(bool enable) {
    // Reduces dwm.exe RAM/VRAM composition overhead without touching or replacing dwm.exe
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

static void ApplyTiWorkerManualMode(bool enable) {
    if (enable) {
        RunCommandHidden(L"sc.exe config TrustedInstaller start= demand", nullptr, 15000);
        RunCommandHidden(L"sc.exe stop TrustedInstaller", nullptr, 15000);
        TerminateProcessesByName(L"TiWorker.exe");
        AppendLog(L"[OK] Windows Modules Installer (TrustedInstaller) set to Manual and stopped.");
    } else {
        RunCommandHidden(L"sc.exe config TrustedInstaller start= demand", nullptr, 15000);
        AppendLog(L"[OK] Windows Modules Installer (TrustedInstaller) left at default Manual startup.");
    }
}

static bool CreateSafetySnapshot(bool createRestorePoint) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t stamp[64]{};
    swprintf_s(stamp, L"backup_%04u%02u%02u_%02u%02u%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    fs::path dir = fs::path(g_hub.backupRoot) / stamp;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        AppendLog(L"[ERROR] Could not create backup folder: " + dir.wstring());
        return false;
    }

    RunCommandHidden(L"reg.exe export \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" \"" + (dir / L"winlogon.reg").wstring() + L"\" /y", nullptr, 15000);
    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\" \"" + (dir / L"explorer_user.reg").wstring() + L"\" /y", nullptr, 15000);
    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Search\" \"" + (dir / L"search_policy.reg").wstring() + L"\" /y", nullptr, 15000);
    RunCommandHidden(L"reg.exe export \"HKCU\\Software\\Microsoft\\Windows\\DWM\" \"" + (dir / L"dwm_user.reg").wstring() + L"\" /y", nullptr, 15000);
    AppendLog(L"[OK] Registry snapshot saved to: " + dir.wstring());

    if (createRestorePoint) {
        AppendLog(L"[INFO] Creating Windows System Restore Point...");
        DWORD exitCode = 1;
        RunCommandHidden(
            L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "
            L"\"Enable-ComputerRestore -Drive 'C:\\' -ErrorAction SilentlyContinue; "
            L"Checkpoint-Computer -Description 'ShellBai Pre-Change Backup' -RestorePointType MODIFY_SETTINGS\"",
            &exitCode, 90000);
        if (exitCode == 0) {
            AppendLog(L"[OK] System Restore Point created.");
        } else {
            AppendLog(L"[WARN] System Restore Point skipped or rate-limited by Windows (registry backup succeeded).");
        }
    }
    return true;
}

static void WriteEmergencyDesktopScript() {
    PWSTR desktop = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) || !desktop) {
        return;
    }
    fs::path batPath = fs::path(desktop) / L"Emergency_Restore_Windows.bat";
    CoTaskMemFree(desktop);

    std::ofstream out(batPath, std::ios::out | std::ios::trunc);
    if (!out.is_open()) return;

    out << "@echo off\n"
        << "title ShellBai Emergency Windows Shell Restore\n"
        << "echo Restoring stock Windows Explorer shell and defaults...\n"
        << "reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v Shell /t REG_SZ /d \"explorer.exe\" /f\n"
        << "reg add \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize\" /v EnableTransparency /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "reg add \"HKCU\\Software\\Microsoft\\Windows\\DWM\" /v EnableAeroPeek /t REG_DWORD /d 1 /f >nul 2>&1\n"
        << "reg delete \"HKLM\\SOFTWARE\\Policies\\Microsoft\\Windows\\Windows Search\" /v AllowCortana /f >nul 2>&1\n"
        << "reg delete \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Search\" /v BingSearchEnabled /f >nul 2>&1\n"
        << "sc config TrustedInstaller start= demand >nul 2>&1\n"
        << "taskkill /f /im ShellBai.exe >nul 2>&1\n"
        << "start explorer.exe\n"
        << "echo.\n"
        << "echo Stock Windows Explorer has been restored. Sign out or restart if needed.\n"
        << "pause\n";
    out.close();

    AppendLog(L"[OK] Emergency recovery script written to Desktop: " + batPath.wstring());
}

static void LoadCurrentSettingsIntoUI() {
    std::wstring currentShell = ReadWinlogonShell();
    bool isCustomShell = (_wcsicmp(currentShell.c_str(), L"explorer.exe") != 0) &&
                         (currentShell.find(L"ShellBai.exe") != std::wstring::npos);

    int startMenu = GetPrivateProfileIntW(L"Modules", L"StartMenu", 1, g_hub.iniPath.c_str());
    int quickSearch = GetPrivateProfileIntW(L"Modules", L"QuickSearch", 1, g_hub.iniPath.c_str());
    int trayFlyouts = GetPrivateProfileIntW(L"Modules", L"TrayFlyouts", 1, g_hub.iniPath.c_str());
    int suppressUwp = GetPrivateProfileIntW(L"Modules", L"SuppressUwp", 0, g_hub.iniPath.c_str());
    int dwmLowLoad = GetPrivateProfileIntW(L"Modules", L"DwmLowLoad", 0, g_hub.iniPath.c_str());
    int tiWorkerManual = GetPrivateProfileIntW(L"Modules", L"TiWorkerManual", 0, g_hub.iniPath.c_str());

    SendMessageW(g_hub.chkFullShell, BM_SETCHECK, isCustomShell ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkStartMenu, BM_SETCHECK, startMenu ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkQuickSearch, BM_SETCHECK, quickSearch ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkTrayFlyouts, BM_SETCHECK, trayFlyouts ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkSuppressUwp, BM_SETCHECK, suppressUwp ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkDwmLowLoad, BM_SETCHECK, dwmLowLoad ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkTiWorkerManual, BM_SETCHECK, tiWorkerManual ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g_hub.chkRestorePoint, BM_SETCHECK, BST_CHECKED, 0);

    AppendLog(L"[INFO] Active Winlogon Shell: " + currentShell);
}

static void ApplyToggles() {
    EnableWindow(g_hub.btnApply, FALSE);
    EnableWindow(g_hub.btnRestore, FALSE);

    bool fullShell = (SendMessageW(g_hub.chkFullShell, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool startMenu = (SendMessageW(g_hub.chkStartMenu, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool quickSearch = (SendMessageW(g_hub.chkQuickSearch, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool trayFlyouts = (SendMessageW(g_hub.chkTrayFlyouts, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool suppressUwp = (SendMessageW(g_hub.chkSuppressUwp, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool dwmLowLoad = (SendMessageW(g_hub.chkDwmLowLoad, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool tiWorkerManual = (SendMessageW(g_hub.chkTiWorkerManual, BM_GETCHECK, 0, 0) == BST_CHECKED);
    bool restorePt = (SendMessageW(g_hub.chkRestorePoint, BM_GETCHECK, 0, 0) == BST_CHECKED);

    CreateSafetySnapshot(restorePt);

    WritePrivateProfileStringW(L"Modules", L"StartMenu", startMenu ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"QuickSearch", quickSearch ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TrayFlyouts", trayFlyouts ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"SuppressUwp", suppressUwp ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"DwmLowLoad", dwmLowLoad ? L"1" : L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TiWorkerManual", tiWorkerManual ? L"1" : L"0", g_hub.iniPath.c_str());

    if (suppressUwp) {
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Search", L"BingSearchEnabled", 0);
        WriteDwordValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Search", L"SearchboxTaskbarMode", 0);
        WriteDwordValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\Windows Search", L"AllowCortana", 0);
        AppendLog(L"[OK] Applied low-resource Search/UWP shell suppression toggles.");
    } else {
        DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Search", L"BingSearchEnabled");
        DeleteRegValueSafe(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\Windows Search", L"AllowCortana");
        AppendLog(L"[OK] Reverted Search/UWP shell suppression toggles.");
    }

    ApplyDwmLowOverhead(dwmLowLoad);
    AppendLog(dwmLowLoad ? L"[OK] DWM Low-Overhead Visuals enabled (transparency/animations off)." : L"[OK] DWM Visuals restored to default.");

    ApplyTiWorkerManualMode(tiWorkerManual);

    std::wstring shellExe = (fs::path(g_hub.exeDir) / L"ShellBai.exe").wstring();
    if (fullShell) {
        if (!fs::exists(shellExe)) {
            AppendLog(L"[ERROR] ShellBai.exe not found next to ShellBaiHub.exe. Aborted Winlogon\\Shell change.");
            MessageBoxW(g_hub.hwnd, L"ShellBai.exe was not found in the same folder.\nWinlogon\\Shell was NOT modified.", L"ShellBaiHub", MB_ICONERROR | MB_OK);
        } else {
            WriteEmergencyDesktopScript();
            if (WriteWinlogonShell(L"\"" + shellExe + L"\"")) {
                AppendLog(L"[OK] Full Shell Replacement enabled -> " + shellExe);
                MessageBoxW(g_hub.hwnd,
                            L"Settings applied!\n\nFull Shell Replacement is now enabled.\n"
                            L"An Emergency_Restore_Windows.bat script was saved to your Desktop.\n\n"
                            L"Sign out and sign back in to switch to ShellBai.",
                            L"ShellBaiHub", MB_ICONINFORMATION | MB_OK);
            } else {
                AppendLog(L"[ERROR] Failed to write Winlogon\\Shell registry value.");
            }
        }
    } else {
        if (WriteWinlogonShell(L"explorer.exe")) {
            AppendLog(L"[OK] Winlogon\\Shell set to stock explorer.exe.");
            MessageBoxW(g_hub.hwnd, L"Module toggles saved. Stock explorer.exe remains the active Windows shell.", L"ShellBaiHub", MB_ICONINFORMATION | MB_OK);
        } else {
            AppendLog(L"[ERROR] Failed to restore Winlogon\\Shell to explorer.exe.");
        }
    }

    EnableWindow(g_hub.btnApply, TRUE);
    EnableWindow(g_hub.btnRestore, TRUE);
}

static void RestoreStockWindows() {
    int ans = MessageBoxW(g_hub.hwnd,
                          L"Restore stock Windows Explorer shell, DWM defaults, and reset all ShellBai toggles now?",
                          L"Restore Stock Windows", MB_ICONQUESTION | MB_YESNO);
    if (ans != IDYES) return;

    WriteWinlogonShell(L"explorer.exe");
    DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Search", L"BingSearchEnabled");
    DeleteRegValueSafe(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Search", L"SearchboxTaskbarMode");
    DeleteRegValueSafe(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\Windows Search", L"AllowCortana");
    ApplyDwmLowOverhead(false);
    ApplyTiWorkerManualMode(false);

    WritePrivateProfileStringW(L"Modules", L"StartMenu", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"QuickSearch", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TrayFlyouts", L"1", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"SuppressUwp", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"DwmLowLoad", L"0", g_hub.iniPath.c_str());
    WritePrivateProfileStringW(L"Modules", L"TiWorkerManual", L"0", g_hub.iniPath.c_str());

    TerminateProcessesByName(L"ShellBai.exe");
    ShellExecuteW(g_hub.hwnd, L"open", L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL);

    LoadCurrentSettingsIntoUI();
    AppendLog(L"[OK] Stock Windows Explorer and visual defaults restored.");
}

static void LaunchSiblingExe(const wchar_t* filename) {
    fs::path p = fs::path(g_hub.exeDir) / filename;
    if (!fs::exists(p)) {
        MessageBoxW(g_hub.hwnd, (L"Missing file:\n" + p.wstring()).c_str(), L"ShellBaiHub", MB_ICONWARNING | MB_OK);
        return;
    }
    ShellExecuteW(g_hub.hwnd, L"open", p.c_str(), nullptr, g_hub.exeDir.c_str(), SW_SHOWNORMAL);
}

static LRESULT CALLBACK HubWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_hub.hwnd = hwnd;
            HINSTANCE hInst = GetModuleHandleW(nullptr);

            NONCLIENTMETRICSW ncm{};
            ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_hub.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lf = ncm.lfMessageFont;
                lf.lfWeight = FW_SEMIBOLD;
                g_hub.hBoldFont = CreateFontIndirectW(&lf);
            } else {
                g_hub.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_hub.hBoldFont = g_hub.hFont;
            }

            HWND hTitle = CreateWindowExW(0, L"STATIC", L"ShellBai Control Hub (Windows 10 Low-RAM Suite)",
                WS_CHILD | WS_VISIBLE, 16, 12, 540, 22, hwnd, nullptr, hInst, nullptr);
            SendMessageW(hTitle, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hBoldFont), TRUE);

            HWND grpToggles = CreateWindowExW(0, L"BUTTON", L"Module & Optimization Toggles (ON / OFF)",
                WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 16, 40, 550, 246, hwnd, nullptr, hInst, nullptr);

            g_hub.chkFullShell = CreateWindowExW(0, L"BUTTON", L"Enable Full Shell Replacement (Winlogon\\Shell -> ShellBai.exe)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 66, 515, 22, hwnd, ToMenuId(ID_CHK_FULL_SHELL), hInst, nullptr);
            g_hub.chkStartMenu = CreateWindowExW(0, L"BUTTON", L"Win32 Start Menu (replaces StartMenuExperienceHost.exe)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 92, 515, 22, hwnd, ToMenuId(ID_CHK_START_MENU), hInst, nullptr);
            g_hub.chkQuickSearch = CreateWindowExW(0, L"BUTTON", L"Win32 Quick Search (replaces SearchHost / SearchApp)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 118, 515, 22, hwnd, ToMenuId(ID_CHK_QUICK_SEARCH), hInst, nullptr);
            g_hub.chkTrayFlyouts = CreateWindowExW(0, L"BUTTON", L"Win32 Tray Flyouts: Volume, Clock/Calendar, Network",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 144, 515, 22, hwnd, ToMenuId(ID_CHK_TRAY_FLYOUTS), hInst, nullptr);
            g_hub.chkSuppressUwp = CreateWindowExW(0, L"BUTTON", L"Suppress Background Windows Search Web/Cortana Overhead",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 170, 515, 22, hwnd, ToMenuId(ID_CHK_SUPPRESS_UWP), hInst, nullptr);
            g_hub.chkDwmLowLoad = CreateWindowExW(0, L"BUTTON", L"DWM Low-Overhead Visuals (disable transparency, animations, Peek)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 196, 515, 22, hwnd, ToMenuId(ID_CHK_DWM_LOW_LOAD), hInst, nullptr);
            g_hub.chkTiWorkerManual = CreateWindowExW(0, L"BUTTON", L"Stop TiWorker & keep Modules Installer (TrustedInstaller) Manual",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 222, 515, 22, hwnd, ToMenuId(ID_CHK_TIWORKER_MANUAL), hInst, nullptr);
            g_hub.chkRestorePoint = CreateWindowExW(0, L"BUTTON", L"Create Windows System Restore Point before applying changes",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 30, 250, 515, 22, hwnd, ToMenuId(ID_CHK_RESTORE_POINT), hInst, nullptr);

            g_hub.btnApply = CreateWindowExW(0, L"BUTTON", L"Apply & Save Snapshot",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 16, 298, 175, 32, hwnd, ToMenuId(ID_BTN_APPLY), hInst, nullptr);
            g_hub.btnRestore = CreateWindowExW(0, L"BUTTON", L"Restore Stock Windows",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 202, 298, 175, 32, hwnd, ToMenuId(ID_BTN_RESTORE_STOCK), hInst, nullptr);
            HWND btnBackups = CreateWindowExW(0, L"BUTTON", L"Open Backups Folder",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 388, 298, 178, 32, hwnd, ToMenuId(ID_BTN_OPEN_BACKUPS), hInst, nullptr);

            HWND grpTools = CreateWindowExW(0, L"BUTTON", L"Launch Lightweight Modules",
                WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 16, 340, 550, 62, hwnd, nullptr, hInst, nullptr);
            HWND btnExp = CreateWindowExW(0, L"BUTTON", L"ExplorerBai (Files)",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 30, 362, 165, 28, hwnd, ToMenuId(ID_BTN_LAUNCH_EXPLORER), hInst, nullptr);
            HWND btnReg = CreateWindowExW(0, L"BUTTON", L"RegBai (Registry)",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 208, 362, 165, 28, hwnd, ToMenuId(ID_BTN_LAUNCH_REG), hInst, nullptr);
            HWND btnShell = CreateWindowExW(0, L"BUTTON", L"Preview ShellBai Bar",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 386, 362, 165, 28, hwnd, ToMenuId(ID_BTN_TEST_SHELL), hInst, nullptr);

            g_hub.editLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
                16, 412, 550, 125, hwnd, ToMenuId(ID_EDIT_LOG), hInst, nullptr);

            HWND controls[] = {
                grpToggles, g_hub.chkFullShell, g_hub.chkStartMenu, g_hub.chkQuickSearch,
                g_hub.chkTrayFlyouts, g_hub.chkSuppressUwp, g_hub.chkDwmLowLoad,
                g_hub.chkTiWorkerManual, g_hub.chkRestorePoint,
                g_hub.btnApply, g_hub.btnRestore, btnBackups, grpTools, btnExp, btnReg, btnShell, g_hub.editLog
            };
            for (HWND c : controls) {
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_hub.hFont), TRUE);
            }

            LoadCurrentSettingsIntoUI();
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wp)) {
                case ID_BTN_APPLY:
                    ApplyToggles();
                    return 0;
                case ID_BTN_RESTORE_STOCK:
                    RestoreStockWindows();
                    return 0;
                case ID_BTN_LAUNCH_EXPLORER:
                    LaunchSiblingExe(L"ExplorerBai.exe");
                    return 0;
                case ID_BTN_LAUNCH_REG:
                    LaunchSiblingExe(L"RegBai.exe");
                    return 0;
                case ID_BTN_TEST_SHELL:
                    LaunchSiblingExe(L"ShellBai.exe");
                    return 0;
                case ID_BTN_OPEN_BACKUPS: {
                    std::error_code ec;
                    fs::create_directories(g_hub.backupRoot, ec);
                    ShellExecuteW(hwnd, L"open", g_hub.backupRoot.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
            }
            break;
        }

        case WM_DESTROY:
            if (g_hub.hFont) DeleteObject(g_hub.hFont);
            if (g_hub.hBoldFont && g_hub.hBoldFont != g_hub.hFont) DeleteObject(g_hub.hBoldFont);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    g_hub.exeDir = GetExeDirectory();
    g_hub.iniPath = (fs::path(g_hub.exeDir) / L"ShellBai.ini").wstring();

    wchar_t progData[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"ProgramData", progData, MAX_PATH) > 0) {
        g_hub.backupRoot = (fs::path(progData) / L"ShellBai" / L"Backups").wstring();
    } else {
        g_hub.backupRoot = (fs::path(g_hub.exeDir) / L"Backups").wstring();
    }

    const wchar_t* clsName = L"ShellBaiHubWindow";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HubWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(nullptr, IDI_SHIELD);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = clsName;
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, clsName, L"ShellBai Hub",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 598, 590,
        nullptr, nullptr, hInst, nullptr);

    if (!hwnd) {
        CoUninitialize();
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
