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
bool DownloadAndInstallUpdate(HWND parentHwnd, const UpdateCheckResult& info, bool relaunchShellMode, bool relaunchHub, std::wstring& outError);
