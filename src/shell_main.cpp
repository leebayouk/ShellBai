// ShellBai - Clean Semi-Transparent Win10 Taskbar Shell + Start, Search, Flyouts & ClipBai
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <wininet.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

constexpr int TASKBAR_HEIGHT = 40;
constexpr BYTE TASKBAR_ALPHA = 215; // Semi-transparent clean dark Windows 10 bar
constexpr UINT TIMER_REFRESH_ID = 1;
constexpr UINT HOTKEY_SEARCH_ID = 101;
constexpr UINT HOTKEY_EXPLORER_ID = 102;
constexpr UINT HOTKEY_START_ID = 103;
constexpr UINT HOTKEY_CLIP_ID = 104;

enum ShellControlId : int {
    ID_BTN_START = 1001,
    ID_BTN_SEARCH,
    ID_BTN_FILES,
    ID_BTN_CLIP,
    ID_BTN_NET,
    ID_BTN_VOL,
    ID_BTN_CLOCK,
    ID_TASK_BTN_BASE = 2000,

    ID_START_LIST = 3001,
    ID_START_EXPLORER,
    ID_START_REG,
    ID_START_HUB,
    ID_START_TASKMGR,
    ID_START_CMD,
    ID_START_LOCK,
    ID_START_RESTART,
    ID_START_SHUTDOWN,

    ID_SEARCH_INPUT = 4001,
    ID_SEARCH_LIST,

    ID_CLIP_LIST = 4501,
    ID_CLIP_COPY,
    ID_CLIP_PIN,
    ID_CLIP_CLEAR,

    ID_VOL_SLIDER = 5001,
    ID_VOL_MUTE,
    ID_NET_ADAPTERS = 5101,

    IDM_BAR_TASKMGR = 6001,
    IDM_BAR_HUB,
    IDM_BAR_EXPLORER,
    IDM_BAR_REG,
    IDM_BAR_REFRESH,
    IDM_BAR_EXIT
};

struct AppShortcut {
    std::wstring name;
    std::wstring nameLower;
    std::wstring path;
};

struct TaskItem {
    HWND hwnd = nullptr;
    HWND btn = nullptr;
    std::wstring title;
};

struct ClipEntry {
    std::wstring fullText;
    std::wstring preview;
    bool pinned = false;
};

struct ShellState {
    HWND hwndBar = nullptr;
    HWND hwndStartPopup = nullptr;
    HWND hwndSearchPopup = nullptr;
    HWND hwndClipPopup = nullptr;
    HWND hwndVolPopup = nullptr;
    HWND hwndCalPopup = nullptr;
    HWND hwndNetPopup = nullptr;

    HWND btnStart = nullptr;
    HWND btnSearch = nullptr;
    HWND btnFiles = nullptr;
    HWND btnClip = nullptr;
    HWND btnNet = nullptr;
    HWND btnVol = nullptr;
    HWND btnClock = nullptr;

    HWND startList = nullptr;
    HWND searchEdit = nullptr;
    HWND searchList = nullptr;
    HWND clipList = nullptr;
    HWND volSlider = nullptr;
    HWND volMute = nullptr;

    HFONT hFont = nullptr;
    HBRUSH hBarBrush = nullptr;
    bool appBarRegistered = false;
    bool ignoreNextClipboard = false;

    std::wstring exeDir;
    std::wstring iniPath;
    bool enableStartMenu = true;
    bool enableQuickSearch = true;
    bool enableTrayFlyouts = true;
    bool enableClipBai = true;

    std::vector<TaskItem> tasks;
    std::vector<AppShortcut> shortcuts;
    std::vector<size_t> searchResults;
    std::vector<ClipEntry> clips;
};

static ShellState g_shell;

static HMENU ToMenuId(int id) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

static std::wstring ToLower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& c : out) c = static_cast<wchar_t>(std::towlower(c));
    return out;
}

static std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path().wstring();
}

static void TrimMemory() {
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

static void CloseAllPopups() {
    if (g_shell.hwndStartPopup) ShowWindow(g_shell.hwndStartPopup, SW_HIDE);
    if (g_shell.hwndSearchPopup) ShowWindow(g_shell.hwndSearchPopup, SW_HIDE);
    if (g_shell.hwndClipPopup) ShowWindow(g_shell.hwndClipPopup, SW_HIDE);
    if (g_shell.hwndVolPopup) ShowWindow(g_shell.hwndVolPopup, SW_HIDE);
    if (g_shell.hwndCalPopup) ShowWindow(g_shell.hwndCalPopup, SW_HIDE);
    if (g_shell.hwndNetPopup) ShowWindow(g_shell.hwndNetPopup, SW_HIDE);
    TrimMemory();
}

static void LaunchPath(const std::wstring& path, const std::wstring& args = L"") {
    ShellExecuteW(g_shell.hwndBar, L"open", path.c_str(), args.empty() ? nullptr : args.c_str(), nullptr, SW_SHOWNORMAL);
}

static void LaunchSibling(const wchar_t* exeName) {
    fs::path p = fs::path(g_shell.exeDir) / exeName;
    if (fs::exists(p)) LaunchPath(p.wstring());
    else LaunchPath(exeName);
}

static std::wstring MakeClipPreview(const std::wstring& raw, bool pinned) {
    std::wstring clean;
    clean.reserve(std::min<size_t>(raw.size(), 90));
    for (wchar_t c : raw) {
        if (c == L'\r' || c == L'\n' || c == L'\t') clean.push_back(L' ');
        else clean.push_back(c);
        if (clean.size() >= 82) { clean += L"..."; break; }
    }
    return pinned ? (L"[PIN] " + clean) : clean;
}

static void RefreshClipListUI() {
    if (!g_shell.clipList) return;
    SendMessageW(g_shell.clipList, LB_RESETCONTENT, 0, 0);
    for (const auto& c : g_shell.clips) {
        SendMessageW(g_shell.clipList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.preview.c_str()));
    }
    if (!g_shell.clips.empty()) {
        SendMessageW(g_shell.clipList, LB_SETCURSEL, 0, 0);
    }
}

static void CaptureClipboardText() {
    if (!g_shell.enableClipBai) return;
    if (g_shell.ignoreNextClipboard) {
        g_shell.ignoreNextClipboard = false;
        return;
    }
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (!OpenClipboard(g_shell.hwndBar)) return;

    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    std::wstring text;
    if (hData) {
        const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hData));
        if (ptr) {
            size_t maxLen = 65536;
            size_t len = wcsnlen(ptr, maxLen);
            text.assign(ptr, len);
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    if (text.empty()) return;

    bool wasPinned = false;
    auto it = std::find_if(g_shell.clips.begin(), g_shell.clips.end(), [&](const ClipEntry& e) { return e.fullText == text; });
    if (it != g_shell.clips.end()) {
        wasPinned = it->pinned;
        g_shell.clips.erase(it);
    }

    ClipEntry entry;
    entry.fullText = std::move(text);
    entry.pinned = wasPinned;
    entry.preview = MakeClipPreview(entry.fullText, entry.pinned);
    g_shell.clips.insert(g_shell.clips.begin(), std::move(entry));

    while (g_shell.clips.size() > 30) {
        auto unpinned = std::find_if(g_shell.clips.rbegin(), g_shell.clips.rend(), [](const ClipEntry& e) { return !e.pinned; });
        if (unpinned != g_shell.clips.rend()) {
            g_shell.clips.erase(std::next(unpinned).base());
        } else {
            break;
        }
    }
    if (IsWindowVisible(g_shell.hwndClipPopup)) RefreshClipListUI();
}

static void CopyClipToClipboard(size_t index) {
    if (index >= g_shell.clips.size()) return;
    const std::wstring& txt = g_shell.clips[index].fullText;
    if (OpenClipboard(g_shell.hwndBar)) {
        g_shell.ignoreNextClipboard = true;
        EmptyClipboard();
        size_t bytes = (txt.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem) {
            void* ptr = GlobalLock(hMem);
            if (ptr) {
                memcpy(ptr, txt.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            }
        }
        CloseClipboard();
    }
}

static void ScanFolderShortcuts(const fs::path& root, int maxDepth, std::vector<AppShortcut>& out) {
    if (maxDepth < 0 || !fs::exists(root)) return;
    std::error_code ec;
    for (auto it = fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const auto& p = it->path();
        if (it->is_directory(ec)) ScanFolderShortcuts(p, maxDepth - 1, out);
        else if (it->is_regular_file(ec)) {
            std::wstring ext = ToLower(p.extension().wstring());
            if (ext == L".lnk" || ext == L".exe" || ext == L".url") {
                std::wstring stem = p.stem().wstring();
                if (!stem.empty()) out.push_back(AppShortcut{stem, ToLower(stem), p.wstring()});
            }
        }
    }
}

static void LoadShortcuts() {
    g_shell.shortcuts.clear();
    const KNOWNFOLDERID folders[] = {FOLDERID_CommonPrograms, FOLDERID_Programs, FOLDERID_Desktop};
    for (const auto& fid : folders) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) {
            ScanFolderShortcuts(p, 2, g_shell.shortcuts);
            CoTaskMemFree(p);
        }
    }
    std::sort(g_shell.shortcuts.begin(), g_shell.shortcuts.end(), [](const AppShortcut& a, const AppShortcut& b) {
        return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
    });
    g_shell.shortcuts.erase(
        std::unique(g_shell.shortcuts.begin(), g_shell.shortcuts.end(), [](const AppShortcut& a, const AppShortcut& b) {
            return a.nameLower == b.nameLower;
        }),
        g_shell.shortcuts.end());
}

static bool GetMasterVolume(int& outPercent, bool& outMuted) {
    outPercent = 50;
    outMuted = false;
    IMMDeviceEnumerator* pEnum = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) || !pEnum) return false;
    IMMDevice* pDev = nullptr;
    bool ok = false;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
        IAudioEndpointVolume* pVol = nullptr;
        if (SUCCEEDED(pDev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pVol))) && pVol) {
            float scalar = 0.5f;
            BOOL muted = FALSE;
            if (SUCCEEDED(pVol->GetMasterVolumeLevelScalar(&scalar))) {
                outPercent = std::clamp(static_cast<int>(scalar * 100.0f + 0.5f), 0, 100);
                ok = true;
            }
            if (SUCCEEDED(pVol->GetMute(&muted))) outMuted = (muted != FALSE);
            pVol->Release();
        }
        pDev->Release();
    }
    pEnum->Release();
    return ok;
}

static void SetMasterVolume(int percent, bool* setMute = nullptr) {
    IMMDeviceEnumerator* pEnum = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) || !pEnum) return;
    IMMDevice* pDev = nullptr;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
        IAudioEndpointVolume* pVol = nullptr;
        if (SUCCEEDED(pDev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pVol))) && pVol) {
            if (percent >= 0) pVol->SetMasterVolumeLevelScalar(std::clamp(percent, 0, 100) / 100.0f, nullptr);
            if (setMute) pVol->SetMute(*setMute ? TRUE : FALSE, nullptr);
            pVol->Release();
        }
        pDev->Release();
    }
    pEnum->Release();
}

static void RegisterTaskbarAppBar() {
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);

    APPBARDATA abd{};
    abd.cbSize = sizeof(abd);
    abd.hWnd = g_shell.hwndBar;
    if (!g_shell.appBarRegistered) {
        abd.uCallbackMessage = WM_USER + 10;
        SHAppBarMessage(ABM_NEW, &abd);
        g_shell.appBarRegistered = true;
    }

    abd.uEdge = ABE_BOTTOM;
    abd.rc.left = 0;
    abd.rc.right = screenW;
    abd.rc.bottom = screenH;
    abd.rc.top = screenH - TASKBAR_HEIGHT;

    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.top = abd.rc.bottom - TASKBAR_HEIGHT;
    SHAppBarMessage(ABM_SETPOS, &abd);

    SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, abd.rc.left, abd.rc.top,
                 abd.rc.right - abd.rc.left, abd.rc.bottom - abd.rc.top, SWP_SHOWWINDOW);
}

static void UpdateTrayStatus() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t clockBuf[64]{};
    swprintf_s(clockBuf, L"%02u:%02u\n%02u/%02u", st.wHour, st.wMinute, st.wMonth, st.wDay);
    SetWindowTextW(g_shell.btnClock, clockBuf);

    int vol = 50;
    bool muted = false;
    if (GetMasterVolume(vol, muted)) {
        wchar_t volBuf[32]{};
        if (muted) swprintf_s(volBuf, L"Mute");
        else swprintf_s(volBuf, L"Vol %d%%", vol);
        SetWindowTextW(g_shell.btnVol, volBuf);
    }

    DWORD flags = 0;
    BOOL online = InternetGetConnectedState(&flags, 0);
    SetWindowTextW(g_shell.btnNet, online ? L"Net: ON" : L"Net: OFF");
}

static void RefreshTaskButtons() {
    std::vector<std::pair<HWND, std::wstring>> liveWindows;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(hwnd)) return TRUE;
        if (hwnd == g_shell.hwndBar || hwnd == g_shell.hwndStartPopup || hwnd == g_shell.hwndSearchPopup ||
            hwnd == g_shell.hwndClipPopup || hwnd == g_shell.hwndVolPopup ||
            hwnd == g_shell.hwndCalPopup || hwnd == g_shell.hwndNetPopup) {
            return TRUE;
        }
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (ex & WS_EX_TOOLWINDOW) return TRUE;
        if (GetWindow(hwnd, GW_OWNER) != nullptr && !(ex & WS_EX_APPWINDOW)) return TRUE;

        DWORD cloaked = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return TRUE;

        wchar_t title[256]{};
        if (GetWindowTextW(hwnd, title, 256) <= 0) return TRUE;
        reinterpret_cast<std::vector<std::pair<HWND, std::wstring>>*>(lp)->emplace_back(hwnd, title);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&liveWindows));

    bool changed = (liveWindows.size() != g_shell.tasks.size());
    if (!changed) {
        for (size_t i = 0; i < liveWindows.size(); ++i) {
            if (liveWindows[i].first != g_shell.tasks[i].hwnd || liveWindows[i].second != g_shell.tasks[i].title) {
                changed = true;
                break;
            }
        }
    }
    if (!changed) return;

    for (auto& t : g_shell.tasks) if (t.btn) DestroyWindow(t.btn);
    g_shell.tasks.clear();

    RECT barRc{};
    GetClientRect(g_shell.hwndBar, &barRc);
    int leftX = 270;
    int rightLimit = barRc.right - 224;
    int availW = std::max(0, rightLimit - leftX);
    int count = static_cast<int>(liveWindows.size());
    if (count == 0 || availW < 60) {
        InvalidateRect(g_shell.hwndBar, nullptr, TRUE);
        return;
    }

    int btnW = std::clamp(availW / count - 4, 70, 160);
    HINSTANCE hInst = GetModuleHandleW(nullptr);

    for (int i = 0; i < count; ++i) {
        int x = leftX + i * (btnW + 4);
        if (x + btnW > rightLimit) break;

        std::wstring label = liveWindows[static_cast<size_t>(i)].second;
        if (label.size() > 22) label = label.substr(0, 20) + L"..";

        HWND b = CreateWindowExW(0, L"BUTTON", label.c_str(),
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            x, 4, btnW, TASKBAR_HEIGHT - 8,
            g_shell.hwndBar, ToMenuId(ID_TASK_BTN_BASE + i), hInst, nullptr);
        SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
        g_shell.tasks.push_back(TaskItem{liveWindows[static_cast<size_t>(i)].first, b, liveWindows[static_cast<size_t>(i)].second});
    }
    InvalidateRect(g_shell.hwndBar, nullptr, TRUE);
}

static void TogglePopup(HWND popup, int x, int y, int w, int h) {
    bool wasVisible = IsWindowVisible(popup) != FALSE;
    CloseAllPopups();
    if (!wasVisible) {
        SetWindowPos(popup, HWND_TOPMOST, std::max(0, x), std::max(0, y), w, h, SWP_SHOWWINDOW);
        SetForegroundWindow(popup);
    }
}

static LRESULT CALLBACK StartPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_shell.startList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY,
                10, 10, 240, 380, hwnd, ToMenuId(ID_START_LIST), hInst, nullptr);
            SendMessageW(g_shell.startList, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);

            const struct { int id; const wchar_t* text; int y; } btns[] = {
                {ID_START_EXPLORER, L"ExplorerBai (Files)", 10},
                {ID_START_REG, L"RegBai (Registry)", 46},
                {ID_START_HUB, L"ShellBai Control Hub", 82},
                {ID_START_TASKMGR, L"Task Manager", 118},
                {ID_START_CMD, L"Command Prompt", 154},
                {ID_START_LOCK, L"Lock PC", 282},
                {ID_START_RESTART, L"Restart", 318},
                {ID_START_SHUTDOWN, L"Shut Down", 354},
            };
            for (const auto& b : btns) {
                HWND h = CreateWindowExW(0, L"BUTTON", b.text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                    262, b.y, 168, 30, hwnd, ToMenuId(b.id), hInst, nullptr);
                SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_START_LIST && HIWORD(wp) == LBN_DBLCLK) {
                int sel = static_cast<int>(SendMessageW(g_shell.startList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.shortcuts.size()) {
                    std::wstring target = g_shell.shortcuts[static_cast<size_t>(sel)].path;
                    CloseAllPopups();
                    LaunchPath(target);
                }
                return 0;
            }
            switch (id) {
                case ID_START_EXPLORER: CloseAllPopups(); LaunchSibling(L"ExplorerBai.exe"); return 0;
                case ID_START_REG: CloseAllPopups(); LaunchSibling(L"RegBai.exe"); return 0;
                case ID_START_HUB: CloseAllPopups(); LaunchSibling(L"ShellBaiHub.exe"); return 0;
                case ID_START_TASKMGR: CloseAllPopups(); LaunchPath(L"taskmgr.exe"); return 0;
                case ID_START_CMD: CloseAllPopups(); LaunchPath(L"cmd.exe"); return 0;
                case ID_START_LOCK: CloseAllPopups(); LockWorkStation(); return 0;
                case ID_START_RESTART: CloseAllPopups(); LaunchPath(L"shutdown.exe", L"/r /t 0"); return 0;
                case ID_START_SHUTDOWN: CloseAllPopups(); LaunchPath(L"shutdown.exe", L"/s /t 0"); return 0;
            }
            break;
        }
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void FilterQuickSearch() {
    int len = GetWindowTextLengthW(g_shell.searchEdit);
    std::wstring query(static_cast<size_t>(len), L'\0');
    if (len > 0) GetWindowTextW(g_shell.searchEdit, query.data(), len + 1);
    std::wstring qLower = ToLower(query);

    g_shell.searchResults.clear();
    SendMessageW(g_shell.searchList, LB_RESETCONTENT, 0, 0);

    for (size_t i = 0; i < g_shell.shortcuts.size(); ++i) {
        if (qLower.empty() || g_shell.shortcuts[i].nameLower.find(qLower) != std::wstring::npos) {
            g_shell.searchResults.push_back(i);
            SendMessageW(g_shell.searchList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_shell.shortcuts[i].name.c_str()));
            if (g_shell.searchResults.size() >= 60) break;
        }
    }
    if (!g_shell.searchResults.empty()) SendMessageW(g_shell.searchList, LB_SETCURSEL, 0, 0);
}

static LRESULT CALLBACK SearchPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_shell.searchEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                10, 10, 360, 26, hwnd, ToMenuId(ID_SEARCH_INPUT), hInst, nullptr);
            SendMessageW(g_shell.searchEdit, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Type to search apps & shortcuts..."));
            g_shell.searchList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY,
                10, 44, 360, 286, hwnd, ToMenuId(ID_SEARCH_LIST), hInst, nullptr);
            SendMessageW(g_shell.searchEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(g_shell.searchList, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_SEARCH_INPUT && HIWORD(wp) == EN_CHANGE) { FilterQuickSearch(); return 0; }
            if (id == ID_SEARCH_LIST && HIWORD(wp) == LBN_DBLCLK) {
                int sel = static_cast<int>(SendMessageW(g_shell.searchList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.searchResults.size()) {
                    std::wstring target = g_shell.shortcuts[g_shell.searchResults[static_cast<size_t>(sel)]].path;
                    CloseAllPopups();
                    LaunchPath(target);
                }
                return 0;
            }
            break;
        }
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ClipPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"ClipBai Clipboard History (Ctrl+Shift+B)",
                WS_CHILD | WS_VISIBLE, 10, 8, 340, 18, hwnd, nullptr, hInst, nullptr);
            g_shell.clipList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY,
                10, 30, 340, 240, hwnd, ToMenuId(ID_CLIP_LIST), hInst, nullptr);

            HWND bCopy = CreateWindowExW(0, L"BUTTON", L"Copy Selected", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                10, 278, 110, 26, hwnd, ToMenuId(ID_CLIP_COPY), hInst, nullptr);
            HWND bPin = CreateWindowExW(0, L"BUTTON", L"Pin / Unpin", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                128, 278, 100, 26, hwnd, ToMenuId(ID_CLIP_PIN), hInst, nullptr);
            HWND bClr = CreateWindowExW(0, L"BUTTON", L"Clear Unpinned", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                236, 278, 114, 26, hwnd, ToMenuId(ID_CLIP_CLEAR), hInst, nullptr);

            for (HWND c : {lbl, g_shell.clipList, bCopy, bPin, bClr}) {
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if ((id == ID_CLIP_LIST && HIWORD(wp) == LBN_DBLCLK) || id == ID_CLIP_COPY) {
                int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) {
                    CopyClipToClipboard(static_cast<size_t>(sel));
                    CloseAllPopups();
                }
                return 0;
            }
            if (id == ID_CLIP_PIN) {
                int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) {
                    auto& c = g_shell.clips[static_cast<size_t>(sel)];
                    c.pinned = !c.pinned;
                    c.preview = MakeClipPreview(c.fullText, c.pinned);
                    RefreshClipListUI();
                    SendMessageW(g_shell.clipList, LB_SETCURSEL, sel, 0);
                }
                return 0;
            }
            if (id == ID_CLIP_CLEAR) {
                g_shell.clips.erase(
                    std::remove_if(g_shell.clips.begin(), g_shell.clips.end(), [](const ClipEntry& e) { return !e.pinned; }),
                    g_shell.clips.end());
                RefreshClipListUI();
                return 0;
            }
            break;
        }
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK VolPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"Master Volume", WS_CHILD | WS_VISIBLE, 12, 10, 200, 20, hwnd, nullptr, hInst, nullptr);
            g_shell.volSlider = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS,
                10, 34, 210, 30, hwnd, ToMenuId(ID_VOL_SLIDER), hInst, nullptr);
            SendMessageW(g_shell.volSlider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(g_shell.volSlider, TBM_SETTICFREQ, 10, 0);

            g_shell.volMute = CreateWindowExW(0, L"BUTTON", L"Mute Audio", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                14, 70, 140, 22, hwnd, ToMenuId(ID_VOL_MUTE), hInst, nullptr);
            SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(g_shell.volMute, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            return 0;
        }
        case WM_HSCROLL: {
            int pos = static_cast<int>(SendMessageW(g_shell.volSlider, TBM_GETPOS, 0, 0));
            SetMasterVolume(pos, nullptr);
            UpdateTrayStatus();
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == ID_VOL_MUTE) {
                bool muted = (SendMessageW(g_shell.volMute, BM_GETCHECK, 0, 0) == BST_CHECKED);
                SetMasterVolume(-1, &muted);
                UpdateTrayStatus();
                return 0;
            }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK CalPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            CreateWindowExW(0, MONTHCAL_CLASSW, L"", WS_CHILD | WS_VISIBLE,
                6, 6, 238, 178, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK NetPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"Network Quick Controls", WS_CHILD | WS_VISIBLE, 12, 12, 200, 20, hwnd, nullptr, hInst, nullptr);
            HWND btn = CreateWindowExW(0, L"BUTTON", L"Open Network Connections (ncpa.cpl)", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                12, 42, 216, 30, hwnd, ToMenuId(ID_NET_ADAPTERS), hInst, nullptr);
            SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == ID_NET_ADAPTERS) { CloseAllPopups(); LaunchPath(L"ncpa.cpl"); return 0; }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK TaskbarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_shell.hwndBar = hwnd;
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            SetLayeredWindowAttributes(hwnd, 0, TASKBAR_ALPHA, LWA_ALPHA);

            NONCLIENTMETRICSW ncm{};
            ncm.cbSize = sizeof(ncm);
            g_shell.hFont = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)
                ? CreateFontIndirectW(&ncm.lfMessageFont)
                : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            g_shell.hBarBrush = CreateSolidBrush(RGB(16, 20, 28));

            g_shell.btnStart = CreateWindowExW(0, L"BUTTON", L"Start", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 4, 4, 62, 32, hwnd, ToMenuId(ID_BTN_START), hInst, nullptr);
            g_shell.btnSearch = CreateWindowExW(0, L"BUTTON", L"Search", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 70, 4, 64, 32, hwnd, ToMenuId(ID_BTN_SEARCH), hInst, nullptr);
            g_shell.btnFiles = CreateWindowExW(0, L"BUTTON", L"Files", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 138, 4, 58, 32, hwnd, ToMenuId(ID_BTN_FILES), hInst, nullptr);
            g_shell.btnClip = CreateWindowExW(0, L"BUTTON", L"Clip", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 200, 4, 56, 32, hwnd, ToMenuId(ID_BTN_CLIP), hInst, nullptr);

            g_shell.btnNet = CreateWindowExW(0, L"BUTTON", L"Net", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 4, 64, 32, hwnd, ToMenuId(ID_BTN_NET), hInst, nullptr);
            g_shell.btnVol = CreateWindowExW(0, L"BUTTON", L"Vol", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 4, 64, 32, hwnd, ToMenuId(ID_BTN_VOL), hInst, nullptr);
            g_shell.btnClock = CreateWindowExW(0, L"BUTTON", L"00:00", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_MULTILINE, 0, 2, 74, 36, hwnd, ToMenuId(ID_BTN_CLOCK), hInst, nullptr);

            for (HWND b : {g_shell.btnStart, g_shell.btnSearch, g_shell.btnFiles, g_shell.btnClip, g_shell.btnNet, g_shell.btnVol, g_shell.btnClock}) {
                SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            }

            if (!g_shell.enableStartMenu) ShowWindow(g_shell.btnStart, SW_HIDE);
            if (!g_shell.enableQuickSearch) ShowWindow(g_shell.btnSearch, SW_HIDE);
            if (!g_shell.enableClipBai) ShowWindow(g_shell.btnClip, SW_HIDE);
            if (!g_shell.enableTrayFlyouts) {
                ShowWindow(g_shell.btnNet, SW_HIDE);
                ShowWindow(g_shell.btnVol, SW_HIDE);
            }

            RegisterHotKey(hwnd, HOTKEY_SEARCH_ID, MOD_CONTROL, VK_SPACE);
            RegisterHotKey(hwnd, HOTKEY_EXPLORER_ID, MOD_WIN, 'E');
            RegisterHotKey(hwnd, HOTKEY_START_ID, MOD_CONTROL | MOD_SHIFT, VK_SPACE);
            RegisterHotKey(hwnd, HOTKEY_CLIP_ID, MOD_CONTROL | MOD_SHIFT, 'B');
            if (g_shell.enableClipBai) AddClipboardFormatListener(hwnd);

            RegisterTaskbarAppBar();
            SetTimer(hwnd, TIMER_REFRESH_ID, 1000, nullptr);
            UpdateTrayStatus();
            RefreshTaskButtons();
            return 0;
        }

        case WM_CLIPBOARDUPDATE:
            CaptureClipboardText();
            return 0;

        case WM_DISPLAYCHANGE:
            RegisterTaskbarAppBar();
            return 0;

        case WM_SIZE: {
            int w = LOWORD(lp);
            MoveWindow(g_shell.btnClock, w - 78, 2, 74, 36, TRUE);
            MoveWindow(g_shell.btnVol, w - 146, 4, 64, 32, TRUE);
            MoveWindow(g_shell.btnNet, w - 214, 4, 64, 32, TRUE);
            return 0;
        }

        case WM_ERASEBKGND: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_shell.hBarBrush);
            return 1;
        }

        case WM_RBUTTONUP: {
            POINT pt{};
            GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, IDM_BAR_TASKMGR, L"Task Manager");
            AppendMenuW(m, MF_STRING, IDM_BAR_HUB, L"ShellBai Control Hub");
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(m, MF_STRING, IDM_BAR_EXPLORER, L"Open ExplorerBai");
            AppendMenuW(m, MF_STRING, IDM_BAR_REG, L"Open RegBai");
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(m, MF_STRING, IDM_BAR_REFRESH, L"Refresh Taskbar");
            AppendMenuW(m, MF_STRING, IDM_BAR_EXIT, L"Exit ShellBai");
            TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(m);
            return 0;
        }

        case WM_TIMER:
            if (wp == TIMER_REFRESH_ID) {
                UpdateTrayStatus();
                RefreshTaskButtons();
            }
            return 0;

        case WM_HOTKEY:
            if (wp == HOTKEY_SEARCH_ID && g_shell.enableQuickSearch) SendMessageW(hwnd, WM_COMMAND, ID_BTN_SEARCH, 0);
            else if (wp == HOTKEY_EXPLORER_ID) LaunchSibling(L"ExplorerBai.exe");
            else if (wp == HOTKEY_START_ID && g_shell.enableStartMenu) SendMessageW(hwnd, WM_COMMAND, ID_BTN_START, 0);
            else if (wp == HOTKEY_CLIP_ID && g_shell.enableClipBai) SendMessageW(hwnd, WM_COMMAND, ID_BTN_CLIP, 0);
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            RECT barRc{};
            GetWindowRect(hwnd, &barRc);

            switch (id) {
                case IDM_BAR_TASKMGR: LaunchPath(L"taskmgr.exe"); return 0;
                case IDM_BAR_HUB: LaunchSibling(L"ShellBaiHub.exe"); return 0;
                case IDM_BAR_EXPLORER: LaunchSibling(L"ExplorerBai.exe"); return 0;
                case IDM_BAR_REG: LaunchSibling(L"RegBai.exe"); return 0;
                case IDM_BAR_REFRESH: RefreshTaskButtons(); UpdateTrayStatus(); return 0;
                case IDM_BAR_EXIT: PostMessageW(hwnd, WM_CLOSE, 0, 0); return 0;
            }

            if (id == ID_BTN_START && g_shell.enableStartMenu) {
                if (g_shell.shortcuts.empty()) LoadShortcuts();
                SendMessageW(g_shell.startList, LB_RESETCONTENT, 0, 0);
                for (const auto& s : g_shell.shortcuts) SendMessageW(g_shell.startList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.name.c_str()));
                TogglePopup(g_shell.hwndStartPopup, 0, barRc.top - 404, 444, 404);
                return 0;
            }
            if (id == ID_BTN_SEARCH && g_shell.enableQuickSearch) {
                if (g_shell.shortcuts.empty()) LoadShortcuts();
                SetWindowTextW(g_shell.searchEdit, L"");
                FilterQuickSearch();
                TogglePopup(g_shell.hwndSearchPopup, 68, barRc.top - 344, 384, 344);
                SetFocus(g_shell.searchEdit);
                return 0;
            }
            if (id == ID_BTN_FILES) { LaunchSibling(L"ExplorerBai.exe"); return 0; }
            if (id == ID_BTN_CLIP && g_shell.enableClipBai) {
                RefreshClipListUI();
                TogglePopup(g_shell.hwndClipPopup, 196, barRc.top - 318, 362, 316);
                SetFocus(g_shell.clipList);
                return 0;
            }
            if (id == ID_BTN_VOL && g_shell.enableTrayFlyouts) {
                int vol = 50; bool muted = false;
                GetMasterVolume(vol, muted);
                SendMessageW(g_shell.volSlider, TBM_SETPOS, TRUE, vol);
                SendMessageW(g_shell.volMute, BM_SETCHECK, muted ? BST_CHECKED : BST_UNCHECKED, 0);
                TogglePopup(g_shell.hwndVolPopup, barRc.right - 236, barRc.top - 108, 234, 106);
                return 0;
            }
            if (id == ID_BTN_CLOCK && g_shell.enableTrayFlyouts) {
                TogglePopup(g_shell.hwndCalPopup, barRc.right - 254, barRc.top - 196, 252, 194);
                return 0;
            }
            if (id == ID_BTN_NET && g_shell.enableTrayFlyouts) {
                TogglePopup(g_shell.hwndNetPopup, barRc.right - 246, barRc.top - 92, 244, 90);
                return 0;
            }
            if (id >= ID_TASK_BTN_BASE && static_cast<size_t>(id - ID_TASK_BTN_BASE) < g_shell.tasks.size()) {
                HWND target = g_shell.tasks[static_cast<size_t>(id - ID_TASK_BTN_BASE)].hwnd;
                if (IsWindow(target)) {
                    if (IsIconic(target)) { ShowWindow(target, SW_RESTORE); SetForegroundWindow(target); }
                    else if (GetForegroundWindow() == target) ShowWindow(target, SW_MINIMIZE);
                    else SetForegroundWindow(target);
                }
                return 0;
            }
            break;
        }

        case WM_DESTROY: {
            KillTimer(hwnd, TIMER_REFRESH_ID);
            if (g_shell.enableClipBai) RemoveClipboardFormatListener(hwnd);
            UnregisterHotKey(hwnd, HOTKEY_SEARCH_ID);
            UnregisterHotKey(hwnd, HOTKEY_EXPLORER_ID);
            UnregisterHotKey(hwnd, HOTKEY_START_ID);
            UnregisterHotKey(hwnd, HOTKEY_CLIP_ID);
            if (g_shell.appBarRegistered) {
                APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = hwnd;
                SHAppBarMessage(ABM_REMOVE, &abd);
            }
            if (g_shell.hFont) DeleteObject(g_shell.hFont);
            if (g_shell.hBarBrush) DeleteObject(g_shell.hBarBrush);
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\ShellBaiTaskbarSingleInstance");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(hMutex);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_BAR_CLASSES | ICC_DATE_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    g_shell.exeDir = GetExeDirectory();
    g_shell.iniPath = (fs::path(g_shell.exeDir) / L"ShellBai.ini").wstring();
    g_shell.enableStartMenu = GetPrivateProfileIntW(L"Modules", L"StartMenu", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableQuickSearch = GetPrivateProfileIntW(L"Modules", L"QuickSearch", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableTrayFlyouts = GetPrivateProfileIntW(L"Modules", L"TrayFlyouts", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableClipBai = GetPrivateProfileIntW(L"Modules", L"ClipBai", 1, g_shell.iniPath.c_str()) != 0;

    auto regClass = [&](const wchar_t* name, WNDPROC proc, HBRUSH bg) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = proc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = bg;
        wc.lpszClassName = name;
        RegisterClassExW(&wc);
    };

    regClass(L"ShellBaiTaskbar", TaskbarWndProc, nullptr);
    regClass(L"ShellBaiStartPopup", StartPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
    regClass(L"ShellBaiSearchPopup", SearchPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
    regClass(L"ShellBaiClipPopup", ClipPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
    regClass(L"ShellBaiVolPopup", VolPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
    regClass(L"ShellBaiCalPopup", CalPopupProc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
    regClass(L"ShellBaiNetPopup", NetPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));

    g_shell.hwndBar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"ShellBaiTaskbar", L"ShellBai",
        WS_POPUP | WS_CLIPCHILDREN, 0, 0, 800, TASKBAR_HEIGHT, nullptr, nullptr, hInst, nullptr);

    g_shell.hwndStartPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiStartPopup", L"",
        WS_POPUP | WS_BORDER, 0, 0, 444, 404, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndSearchPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiSearchPopup", L"",
        WS_POPUP | WS_BORDER, 0, 0, 384, 344, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndClipPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiClipPopup", L"",
        WS_POPUP | WS_BORDER, 0, 0, 362, 316, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndVolPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiVolPopup", L"",
        WS_POPUP | WS_BORDER, 0, 0, 234, 106, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndCalPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiCalPopup", L"",
        WS_POPUP | WS_BORDER, 0, 0, 252, 194, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndNetPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiNetPopup", L"",
        WS_POPUP | WS_BORDER, 0, 0, 244, 90, g_shell.hwndBar, nullptr, hInst, nullptr);

    TrimMemory();

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            CloseAllPopups();
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            if (IsWindowVisible(g_shell.hwndSearchPopup)) {
                int sel = static_cast<int>(SendMessageW(g_shell.searchList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.searchResults.size()) {
                    std::wstring target = g_shell.shortcuts[g_shell.searchResults[static_cast<size_t>(sel)]].path;
                    CloseAllPopups();
                    LaunchPath(target);
                    continue;
                }
            } else if (IsWindowVisible(g_shell.hwndClipPopup)) {
                int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) {
                    CopyClipToClipboard(static_cast<size_t>(sel));
                    CloseAllPopups();
                    continue;
                }
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    if (hMutex) CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}
