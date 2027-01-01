#pragma once
#include <windows.h>
#include <string>

struct UpdateCheckResult {
    bool success = false;
    bool updateAvailable = false;
    std::wstring latestTag;
    std::wstring latestVersion;
    std::wstring exeDownloadUrl;
    std::wstring shaDownloadUrl;
    std::wstring errorMessage;
};

void StartAsyncUpdateCheck(HWND notifyHwnd);
void StartAsyncUpdateInstall(HWND notifyHwnd, const UpdateCheckResult& info, bool relaunchShellMode, bool relaunchHub);
