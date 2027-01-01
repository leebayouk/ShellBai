#pragma once
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <string>

#ifndef SHELLBAI_VERSION_W
#define SHELLBAI_VERSION_W L"1.0.2"
#endif

#ifndef SHELLBAI_GITHUB_OWNER_W
#define SHELLBAI_GITHUB_OWNER_W L"leebayouk"
#endif

#ifndef SHELLBAI_GITHUB_REPO_W
#define SHELLBAI_GITHUB_REPO_W L"ShellBai"
#endif

constexpr UINT WM_SHELLBAI_IPC = WM_APP + 42;
constexpr UINT WM_SHELLBAI_UPDATE_RESULT = WM_APP + 43;

enum ShellBaiIpcCmd : WPARAM {
    IPC_OPEN_HUB = 1,
    IPC_OPEN_SHELL = 2,
    IPC_OPEN_EXPLORER = 3,
    IPC_OPEN_REG = 4,
    IPC_RELOAD_CONFIG = 5
};

inline HMENU ToMenuId(int id) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

inline std::wstring GetExePath() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

inline std::wstring GetExeDirectory() {
    return std::filesystem::path(GetExePath()).parent_path().wstring();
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

inline void TrimProcessWorkingSet() {
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

// Single-process module lifecycle coordination
void OpenHubWindow();
void OpenShellTaskbar();
void OpenExplorerWindow();
void OpenRegWindow();
void RequestQuitIfNoWindows();

bool IsHubWindowOpen();
bool IsShellTaskbarOpen();
bool IsExplorerWindowOpen();
bool IsRegWindowOpen();

bool HandleExplorerAccelerator(const MSG& msg);
bool HandleShellAccelerator(const MSG& msg);
bool HandleRegAccelerator(const MSG& msg);

// Panic restore entry point
void RunPanicRestore(bool silent);
