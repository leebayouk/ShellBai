// sb-core-rev: leebayouk-win32
#include "app_common.hpp"

#include <commctrl.h>
#include <objbase.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cwchar>

void RequestQuitIfNoWindows() {
    if (!IsHubWindowOpen() && !IsShellTaskbarOpen() && !IsExplorerWindowOpen() && !IsRegWindowOpen()) {
        PostQuitMessage(0);
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR lpCmdLine, int) {
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);
    InitWin32DarkMode();
    InitShellFileIcons();
    { std::wstring oldExe = GetExePath() + L".old"; DeleteFileW(oldExe.c_str()); }
    std::wstring cmd = lpCmdLine ? lpCmdLine : L"";

    if (cmd.find(L"--panic") != std::wstring::npos) {
        if (!IsProcessElevated()) {
            ShellExecuteW(nullptr, L"runas", GetExePath().c_str(), L"--panic", GetExeDirectory().c_str(), SW_SHOWNORMAL);
            return 0;
        }
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        RunPanicRestore(true);
        CoUninitialize();
        return 0;
    }

    if (cmd.find(L"--restore-shell") != std::wstring::npos) {
        if (!IsProcessElevated()) {
            ShellExecuteW(nullptr, L"runas", GetExePath().c_str(), L"--restore-shell", GetExeDirectory().c_str(), SW_SHOWNORMAL);
            return 0;
        }
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        RunRestoreShellVisuals(true);
        CoUninitialize();
        return 0;
    }

    if (cmd.find(L"--restore-services") != std::wstring::npos) {
        if (!IsProcessElevated()) {
            ShellExecuteW(nullptr, L"runas", GetExePath().c_str(), L"--restore-services", GetExeDirectory().c_str(), SW_SHOWNORMAL);
            return 0;
        }
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        RunRestoreServices(true);
        CoUninitialize();
        return 0;
    }

    bool applyPending = (cmd.find(L"--apply-pending") != std::wstring::npos);

    bool wantShell = (cmd.find(L"--shell") != std::wstring::npos);
    bool wantHub = (cmd.find(L"--hub") != std::wstring::npos);
    bool wantExplorer = (cmd.find(L"--explorer") != std::wstring::npos);
    bool wantReg = (cmd.find(L"--reg") != std::wstring::npos);
    bool wasUpdated = (cmd.find(L"--updated") != std::wstring::npos);

    ShellBaiIpcCmd desiredCmd = IPC_OPEN_HUB;
    if (wantShell) desiredCmd = IPC_OPEN_SHELL;
    else if (wantExplorer) desiredCmd = IPC_OPEN_EXPLORER;
    else if (wantReg) desiredCmd = IPC_OPEN_REG;

    HANDLE hMutex = nullptr;
    if (!IsProcessElevated()) {
        hMutex = CreateMutexW(nullptr, TRUE, L"Local\\ShellBaiSingleProcessMutex");
        if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND existing = FindWindowW(L"ShellBaiTaskbar", nullptr);
            if (!existing) existing = FindWindowW(L"ShellBaiHubWindow", nullptr);
            if (existing) PostMessageW(existing, WM_SHELLBAI_IPC, desiredCmd, 0);
            CloseHandle(hMutex);
            return 0;
        }
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartupInput gdipIn;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);
    INITCOMMONCONTROLSEX icc{
        sizeof(icc),
        ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES | ICC_DATE_CLASSES | ICC_STANDARD_CLASSES
    };
    InitCommonControlsEx(&icc);

    if (wantShell) {
        OpenShellTaskbar();
        if (wantHub || wasUpdated) OpenHubWindow(applyPending);
    } else if (wantExplorer) {
        OpenExplorerWindow();
    } else if (wantReg) {
        OpenRegWindow();
    } else {
        OpenHubWindow(applyPending);
    }

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (HandleShellAccelerator(msg)) continue;
        if (HandleExplorerAccelerator(msg)) continue;
        if (HandleRegAccelerator(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (gdipToken) Gdiplus::GdiplusShutdown(gdipToken);
    CoUninitialize();
    if (hMutex) CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}
