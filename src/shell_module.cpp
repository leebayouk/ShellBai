#include "app_common.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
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

namespace {

constexpr int TASKBAR_HEIGHT = 42;
constexpr BYTE TASKBAR_ALPHA = 225;
constexpr UINT TIMER_REFRESH_ID = 1;
constexpr UINT HOTKEY_SEARCH_ID = 101;
constexpr UINT HOTKEY_START_ID = 103;
constexpr UINT HOTKEY_CLIP_ID = 104;
constexpr UINT WM_SHELLBAI_WINE = WM_APP + 99;

enum ShellControlId : int {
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

enum class BarSlotKind {
    Start,
    Search,
    Files,
    Clip,
    PinnedApp,
    RunningApp,
    TrayNet,
    TrayVol,
    TrayClock
};

struct BarSlot {
    BarSlotKind kind = BarSlotKind::Start;
    RECT rc{};
    std::wstring label;
    std::wstring path;
    HWND targetHwnd = nullptr;
    HICON hIcon = nullptr;
    bool ownsIcon = false;
    bool isActive = false;
};

struct AppShortcut {
    std::wstring name;
    std::wstring nameLower;
    std::wstring path;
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

    HWND startList = nullptr;
    HWND searchEdit = nullptr;
    HWND searchList = nullptr;
    HWND clipList = nullptr;
    HWND volSlider = nullptr;
    HWND volMute = nullptr;

    HFONT hFont = nullptr;
    HFONT hSmallFont = nullptr;
    HHOOK hKbHook = nullptr;
    bool appBarRegistered = false;
    bool hidStockTaskbar = false;
    bool ignoreNextClipboard = false;
    int hoverIndex = -1;

    std::wstring iniPath;
    bool enableStartMenu = true;
    bool enableQuickSearch = true;
    bool enableTrayFlyouts = true;
    bool enableClipBai = true;

    std::wstring clockText = L"00:00";
    std::wstring volText = L"Vol";
    std::wstring netText = L"Net";

    std::vector<BarSlot> slots;
    std::vector<AppShortcut> pinnedApps;
    std::vector<AppShortcut> shortcuts;
    std::vector<size_t> searchResults;
    std::vector<ClipEntry> clips;
};

ShellState g_shell;

std::wstring ToLower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& c : out) c = static_cast<wchar_t>(std::towlower(c));
    return out;
}

void SetStockTaskbarVisible(bool visible) {
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (tray) ShowWindow(tray, visible ? SW_SHOW : SW_HIDE);
    HWND secTray = nullptr;
    while ((secTray = FindWindowExW(nullptr, secTray, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        ShowWindow(secTray, visible ? SW_SHOW : SW_HIDE);
    }
    g_shell.hidStockTaskbar = !visible;
}

LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        if (kb->vkCode == 'E') {
            bool winDown = ((GetAsyncKeyState(VK_LWIN) & 0x8000) != 0) || ((GetAsyncKeyState(VK_RWIN) & 0x8000) != 0);
            if (winDown && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                PostMessageW(g_shell.hwndBar, WM_SHELLBAI_WINE, 0, 0);
                return 1; // Swallow so stock explorer.exe does not open
            }
        }
    }
    return CallNextHookEx(g_shell.hKbHook, nCode, wp, lp);
}

void ClearBarSlots() {
    for (auto& s : g_shell.slots) {
        if (s.ownsIcon && s.hIcon) DestroyIcon(s.hIcon);
    }
    g_shell.slots.clear();
}

void CloseAllPopups() {
    for (HWND p : {g_shell.hwndStartPopup, g_shell.hwndSearchPopup, g_shell.hwndClipPopup,
                   g_shell.hwndVolPopup, g_shell.hwndCalPopup, g_shell.hwndNetPopup}) {
        if (p) ShowWindow(p, SW_HIDE);
    }
    TrimProcessWorkingSet();
}

void LaunchPath(const std::wstring& path, const std::wstring& args = L"") {
    ShellExecuteW(g_shell.hwndBar, L"open", path.c_str(), args.empty() ? nullptr : args.c_str(), nullptr, SW_SHOWNORMAL);
}

HICON ExtractIconForFile(const std::wstring& path) {
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) && sfi.hIcon) {
        return sfi.hIcon;
    }
    return nullptr;
}

HICON ExtractIconForWindow(HWND hwnd) {
    HICON hIcon = reinterpret_cast<HICON>(SendMessageW(hwnd, WM_GETICON, ICON_BIG, 0));
    if (!hIcon) hIcon = reinterpret_cast<HICON>(SendMessageW(hwnd, WM_GETICON, ICON_SMALL2, 0));
    if (!hIcon) hIcon = reinterpret_cast<HICON>(SendMessageW(hwnd, WM_GETICON, ICON_SMALL, 0));
    if (!hIcon) hIcon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICON));
    if (!hIcon) hIcon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICONSM));
    if (!hIcon) hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    return hIcon;
}

void LoadWindowsPinnedTaskbarApps() {
    g_shell.pinnedApps.clear();
    PWSTR roaming = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)) || !roaming) return;
    fs::path pinDir = fs::path(roaming) / L"Microsoft" / L"Internet Explorer" / L"Quick Launch" / L"User Pinned" / L"TaskBar";
    CoTaskMemFree(roaming);

    if (!fs::exists(pinDir)) return;
    std::error_code ec;
    for (auto it = fs::directory_iterator(pinDir, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::wstring ext = ToLower(it->path().extension().wstring());
        if (ext == L".lnk") {
            std::wstring stem = it->path().stem().wstring();
            g_shell.pinnedApps.push_back(AppShortcut{stem, ToLower(stem), it->path().wstring()});
        }
    }
    std::sort(g_shell.pinnedApps.begin(), g_shell.pinnedApps.end(), [](const AppShortcut& a, const AppShortcut& b) {
        return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
    });
}

void ReloadShellConfig() {
    g_shell.iniPath = (fs::path(GetExeDirectory()) / L"ShellBai.ini").wstring();
    g_shell.enableStartMenu = GetPrivateProfileIntW(L"Modules", L"StartMenu", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableQuickSearch = GetPrivateProfileIntW(L"Modules", L"QuickSearch", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableTrayFlyouts = GetPrivateProfileIntW(L"Modules", L"TrayFlyouts", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableClipBai = GetPrivateProfileIntW(L"Modules", L"ClipBai", 1, g_shell.iniPath.c_str()) != 0;
}

std::wstring MakeClipPreview(const std::wstring& raw, bool pinned) {
    std::wstring clean;
    clean.reserve(std::min<size_t>(raw.size(), 90));
    for (wchar_t c : raw) {
        if (c == L'\r' || c == L'\n' || c == L'\t') clean.push_back(L' ');
        else clean.push_back(c);
        if (clean.size() >= 82) { clean += L"..."; break; }
    }
    return pinned ? (L"[PIN] " + clean) : clean;
}

void RefreshClipListUI() {
    if (!g_shell.clipList) return;
    SendMessageW(g_shell.clipList, LB_RESETCONTENT, 0, 0);
    for (const auto& c : g_shell.clips) SendMessageW(g_shell.clipList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c.preview.c_str()));
    if (!g_shell.clips.empty()) SendMessageW(g_shell.clipList, LB_SETCURSEL, 0, 0);
}

void CaptureClipboardText() {
    if (!g_shell.enableClipBai) return;
    if (g_shell.ignoreNextClipboard) { g_shell.ignoreNextClipboard = false; return; }
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (!OpenClipboard(g_shell.hwndBar)) return;
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    std::wstring text;
    if (hData) {
        if (const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hData))) {
            text.assign(ptr, wcsnlen(ptr, 65536));
            GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    if (text.empty()) return;

    bool wasPinned = false;
    auto it = std::find_if(g_shell.clips.begin(), g_shell.clips.end(), [&](const ClipEntry& e) { return e.fullText == text; });
    if (it != g_shell.clips.end()) { wasPinned = it->pinned; g_shell.clips.erase(it); }

    ClipEntry entry{std::move(text), L"", wasPinned};
    entry.preview = MakeClipPreview(entry.fullText, entry.pinned);
    g_shell.clips.insert(g_shell.clips.begin(), std::move(entry));
    while (g_shell.clips.size() > 30) {
        auto unpinned = std::find_if(g_shell.clips.rbegin(), g_shell.clips.rend(), [](const ClipEntry& e) { return !e.pinned; });
        if (unpinned != g_shell.clips.rend()) g_shell.clips.erase(std::next(unpinned).base());
        else break;
    }
    if (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) RefreshClipListUI();
}

void CopyClipToClipboard(size_t index) {
    if (index >= g_shell.clips.size()) return;
    const std::wstring& txt = g_shell.clips[index].fullText;
    if (OpenClipboard(g_shell.hwndBar)) {
        g_shell.ignoreNextClipboard = true;
        EmptyClipboard();
        size_t bytes = (txt.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* ptr = GlobalLock(hMem)) { memcpy(ptr, txt.c_str(), bytes); GlobalUnlock(hMem); SetClipboardData(CF_UNICODETEXT, hMem); }
        }
        CloseClipboard();
    }
}

void ScanFolderShortcuts(const fs::path& root, int maxDepth, std::vector<AppShortcut>& out) {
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

void LoadShortcuts() {
    g_shell.shortcuts.clear();
    const KNOWNFOLDERID folders[] = {FOLDERID_CommonPrograms, FOLDERID_Programs, FOLDERID_Desktop};
    for (const auto& fid : folders) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) { ScanFolderShortcuts(p, 2, g_shell.shortcuts); CoTaskMemFree(p); }
    }
    std::sort(g_shell.shortcuts.begin(), g_shell.shortcuts.end(), [](const AppShortcut& a, const AppShortcut& b) {
        return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
    });
    g_shell.shortcuts.erase(std::unique(g_shell.shortcuts.begin(), g_shell.shortcuts.end(), [](const AppShortcut& a, const AppShortcut& b) {
        return a.nameLower == b.nameLower;
    }), g_shell.shortcuts.end());
}

bool GetMasterVolume(int& outPercent, bool& outMuted) {
    outPercent = 50; outMuted = false;
    IMMDeviceEnumerator* pEnum = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) || !pEnum) return false;
    IMMDevice* pDev = nullptr; bool ok = false;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
        IAudioEndpointVolume* pVol = nullptr;
        if (SUCCEEDED(pDev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pVol))) && pVol) {
            float scalar = 0.5f; BOOL muted = FALSE;
            if (SUCCEEDED(pVol->GetMasterVolumeLevelScalar(&scalar))) { outPercent = std::clamp(static_cast<int>(scalar * 100.0f + 0.5f), 0, 100); ok = true; }
            if (SUCCEEDED(pVol->GetMute(&muted))) outMuted = (muted != FALSE);
            pVol->Release();
        }
        pDev->Release();
    }
    pEnum->Release();
    return ok;
}

void SetMasterVolume(int percent, bool* setMute = nullptr) {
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

void RegisterTaskbarAppBar() {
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
    abd.rc = {0, screenH - TASKBAR_HEIGHT, screenW, screenH};
    SHAppBarMessage(ABM_QUERYPOS, &abd);
    abd.rc.top = abd.rc.bottom - TASKBAR_HEIGHT;
    SHAppBarMessage(ABM_SETPOS, &abd);

    SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, 0, screenH - TASKBAR_HEIGHT, screenW, TASKBAR_HEIGHT, SWP_SHOWWINDOW);
}

void UpdateTrayStrings() {
    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t clockBuf[64]{};
    swprintf_s(clockBuf, L"%02u:%02u\n%02u/%02u", st.wHour, st.wMinute, st.wMonth, st.wDay);
    g_shell.clockText = clockBuf;

    int vol = 50; bool muted = false;
    if (GetMasterVolume(vol, muted)) {
        wchar_t volBuf[32]{};
        if (muted) swprintf_s(volBuf, L"Mute");
        else swprintf_s(volBuf, L"%d%%", vol);
        g_shell.volText = volBuf;
    }
    DWORD flags = 0;
    g_shell.netText = InternetGetConnectedState(&flags, 0) ? L"Net" : L"Off";
}

void RebuildTaskbarSlots() {
    ClearBarSlots();
    RECT rc{};
    GetClientRect(g_shell.hwndBar, &rc);
    int w = rc.right;
    if (w <= 0) return;

    int x = 4;
    const int iconBtnW = 44;

    if (g_shell.enableStartMenu) {
        g_shell.slots.push_back(BarSlot{BarSlotKind::Start, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"Start"});
        x += iconBtnW + 2;
    }
    if (g_shell.enableQuickSearch) {
        g_shell.slots.push_back(BarSlot{BarSlotKind::Search, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"Search"});
        x += iconBtnW + 2;
    }
    g_shell.slots.push_back(BarSlot{BarSlotKind::Files, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"ExplorerBai"});
    x += iconBtnW + 2;

    if (g_shell.enableClipBai) {
        g_shell.slots.push_back(BarSlot{BarSlotKind::Clip, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"ClipBai"});
        x += iconBtnW + 6;
    }

    int rightLimit = g_shell.enableTrayFlyouts ? (w - 190) : (w - 8);

    // Windows Pinned Taskbar Icons (auto-read from User Pinned\TaskBar)
    for (const auto& pin : g_shell.pinnedApps) {
        if (x + iconBtnW > rightLimit) break;
        HICON ic = ExtractIconForFile(pin.path);
        g_shell.slots.push_back(BarSlot{BarSlotKind::PinnedApp, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, pin.name, pin.path, nullptr, ic, ic != nullptr, false});
        x += iconBtnW + 2;
    }

    if (!g_shell.pinnedApps.empty()) x += 6;

    // Running Top-Level App Icons
    HWND fg = GetForegroundWindow();
    std::vector<HWND> liveWindows;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(hwnd)) return TRUE;
        if (hwnd == g_shell.hwndBar || hwnd == g_shell.hwndStartPopup || hwnd == g_shell.hwndSearchPopup ||
            hwnd == g_shell.hwndClipPopup || hwnd == g_shell.hwndVolPopup ||
            hwnd == g_shell.hwndCalPopup || hwnd == g_shell.hwndNetPopup) return TRUE;
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (ex & WS_EX_TOOLWINDOW) return TRUE;
        if (GetWindow(hwnd, GW_OWNER) != nullptr && !(ex & WS_EX_APPWINDOW)) return TRUE;
        DWORD cloaked = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return TRUE;
        wchar_t title[64]{};
        if (GetWindowTextW(hwnd, title, 64) <= 0) return TRUE;
        reinterpret_cast<std::vector<HWND>*>(lp)->push_back(hwnd);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&liveWindows));

    for (HWND target : liveWindows) {
        if (x + iconBtnW > rightLimit) break;
        HICON ic = ExtractIconForWindow(target);
        g_shell.slots.push_back(BarSlot{BarSlotKind::RunningApp, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"", L"", target, ic, false, target == fg});
        x += iconBtnW + 2;
    }

    // Right-side clean borderless tray controls
    if (g_shell.enableTrayFlyouts) {
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayClock, {w - 72, 0, w - 4, TASKBAR_HEIGHT}, g_shell.clockText});
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayVol, {w - 124, 0, w - 74, TASKBAR_HEIGHT}, g_shell.volText});
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayNet, {w - 176, 0, w - 126, TASKBAR_HEIGHT}, g_shell.netText});
    }

    InvalidateRect(g_shell.hwndBar, nullptr, FALSE);
}

void PaintTaskbar(HWND hwnd, HDC hdc) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    HBRUSH bgBr = CreateSolidBrush(RGB(18, 22, 30));
    FillRect(memDC, &rc, bgBr);
    DeleteObject(bgBr);

    // Subtle top divider line
    HPEN topPen = CreatePen(PS_SOLID, 1, RGB(42, 50, 64));
    HGDIOBJ oldPen = SelectObject(memDC, topPen);
    MoveToEx(memDC, 0, 0, nullptr);
    LineTo(memDC, w, 0);
    SelectObject(memDC, oldPen);
    DeleteObject(topPen);

    SetBkMode(memDC, TRANSPARENT);

    for (size_t i = 0; i < g_shell.slots.size(); ++i) {
        const auto& s = g_shell.slots[i];
        bool hovered = (static_cast<int>(i) == g_shell.hoverIndex);

        if (hovered || s.isActive) {
            HBRUSH hi = CreateSolidBrush(hovered ? RGB(44, 54, 70) : RGB(32, 40, 54));
            RECT hiRc{s.rc.left + 2, 3, s.rc.right - 2, h - 3};
            FillRect(memDC, &hiRc, hi);
            DeleteObject(hi);
        }

        int cx = (s.rc.left + s.rc.right) / 2;
        int cy = h / 2;

        if (s.kind == BarSlotKind::Start) {
            // Classic 4-pane Windows 10 vector icon
            HBRUSH wBr = CreateSolidBrush(hovered ? RGB(0, 180, 240) : RGB(235, 242, 250));
            RECT q1{cx - 8, cy - 8, cx - 1, cy - 1};
            RECT q2{cx + 1, cy - 8, cx + 8, cy - 1};
            RECT q3{cx - 8, cy + 1, cx - 1, cy + 8};
            RECT q4{cx + 1, cy + 1, cx + 8, cy + 8};
            FillRect(memDC, &q1, wBr); FillRect(memDC, &q2, wBr);
            FillRect(memDC, &q3, wBr); FillRect(memDC, &q4, wBr);
            DeleteObject(wBr);
        } else if (s.kind == BarSlotKind::Search) {
            HPEN p = CreatePen(PS_SOLID, 2, RGB(220, 230, 242));
            HGDIOBJ op = SelectObject(memDC, p);
            HGDIOBJ ob = SelectObject(memDC, GetStockObject(NULL_BRUSH));
            Ellipse(memDC, cx - 7, cy - 7, cx + 4, cy + 4);
            MoveToEx(memDC, cx + 3, cy + 3, nullptr);
            LineTo(memDC, cx + 8, cy + 8);
            SelectObject(memDC, ob); SelectObject(memDC, op); DeleteObject(p);
        } else if (s.kind == BarSlotKind::Files) {
            HBRUSH fBr = CreateSolidBrush(RGB(240, 196, 70));
            RECT tab{cx - 9, cy - 7, cx - 1, cy - 4};
            RECT body{cx - 9, cy - 4, cx + 9, cy + 7};
            FillRect(memDC, &tab, fBr); FillRect(memDC, &body, fBr);
            DeleteObject(fBr);
        } else if (s.kind == BarSlotKind::Clip) {
            HPEN p = CreatePen(PS_SOLID, 1, RGB(180, 220, 255));
            HGDIOBJ op = SelectObject(memDC, p);
            HGDIOBJ ob = SelectObject(memDC, GetStockObject(NULL_BRUSH));
            Rectangle(memDC, cx - 6, cy - 6, cx + 6, cy + 7);
            Rectangle(memDC, cx - 3, cy - 8, cx + 3, cy - 4);
            SelectObject(memDC, ob); SelectObject(memDC, op); DeleteObject(p);
        } else if ((s.kind == BarSlotKind::PinnedApp || s.kind == BarSlotKind::RunningApp) && s.hIcon) {
            DrawIconEx(memDC, cx - 12, cy - 12, s.hIcon, 24, 24, 0, nullptr, DI_NORMAL);
            if (s.kind == BarSlotKind::RunningApp) {
                HBRUSH ind = CreateSolidBrush(s.isActive ? RGB(0, 185, 245) : RGB(140, 155, 175));
                RECT indRc{s.rc.left + (s.isActive ? 6 : 14), h - 3, s.rc.right - (s.isActive ? 6 : 14), h};
                FillRect(memDC, &indRc, ind);
                DeleteObject(ind);
            }
        } else {
            SelectObject(memDC, g_shell.hSmallFont);
            SetTextColor(memDC, RGB(230, 238, 248));
            RECT txtRc = s.rc;
            DrawTextW(memDC, s.label.c_str(), -1, &txtRc, DT_CENTER | DT_VCENTER | (s.kind == BarSlotKind::TrayClock ? DT_WORDBREAK : DT_SINGLELINE));
        }
    }

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

void TogglePopup(HWND popup, int x, int y, int w, int h) {
    bool wasVisible = IsWindowVisible(popup) != FALSE;
    CloseAllPopups();
    if (!wasVisible) {
        SetWindowPos(popup, HWND_TOPMOST, std::max(0, x), std::max(0, y), w, h, SWP_SHOWWINDOW);
        SetForegroundWindow(popup);
    }
}

LRESULT CALLBACK StartPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_shell.startList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY, 10, 10, 240, 380, hwnd, ToMenuId(ID_START_LIST), hInst, nullptr);
            SendMessageW(g_shell.startList, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);

            const struct { int id; const wchar_t* text; int y; } btns[] = {
                {ID_START_EXPLORER, L"ExplorerBai (Files)", 10}, {ID_START_REG, L"RegBai (Registry)", 46},
                {ID_START_HUB, L"ShellBai Control Hub", 82}, {ID_START_TASKMGR, L"Task Manager", 118},
                {ID_START_CMD, L"Command Prompt", 154}, {ID_START_LOCK, L"Lock PC", 282},
                {ID_START_RESTART, L"Restart", 318}, {ID_START_SHUTDOWN, L"Shut Down", 354},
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
                    CloseAllPopups(); LaunchPath(target);
                }
                return 0;
            }
            switch (id) {
                case ID_START_EXPLORER: CloseAllPopups(); OpenExplorerWindow(); return 0;
                case ID_START_REG: CloseAllPopups(); OpenRegWindow(); return 0;
                case ID_START_HUB: CloseAllPopups(); OpenHubWindow(); return 0;
                case ID_START_TASKMGR: CloseAllPopups(); LaunchPath(L"taskmgr.exe"); return 0;
                case ID_START_CMD: CloseAllPopups(); LaunchPath(L"cmd.exe"); return 0;
                case ID_START_LOCK: CloseAllPopups(); LockWorkStation(); return 0;
                case ID_START_RESTART: CloseAllPopups(); LaunchPath(L"shutdown.exe", L"/r /t 0"); return 0;
                case ID_START_SHUTDOWN: CloseAllPopups(); LaunchPath(L"shutdown.exe", L"/s /t 0"); return 0;
            }
            break;
        }
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void FilterQuickSearch() {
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

LRESULT CALLBACK SearchPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_shell.searchEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                10, 10, 360, 26, hwnd, ToMenuId(ID_SEARCH_INPUT), hInst, nullptr);
            SendMessageW(g_shell.searchEdit, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Type to search apps & shortcuts..."));
            g_shell.searchList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY,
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
                    CloseAllPopups(); LaunchPath(target);
                }
                return 0;
            }
            break;
        }
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ClipPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"ClipBai Clipboard History (Ctrl+Shift+B)", WS_CHILD | WS_VISIBLE, 10, 8, 340, 18, hwnd, nullptr, hInst, nullptr);
            g_shell.clipList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY, 10, 30, 340, 240, hwnd, ToMenuId(ID_CLIP_LIST), hInst, nullptr);
            HWND bCopy = CreateWindowExW(0, L"BUTTON", L"Copy Selected", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 10, 278, 110, 26, hwnd, ToMenuId(ID_CLIP_COPY), hInst, nullptr);
            HWND bPin = CreateWindowExW(0, L"BUTTON", L"Pin / Unpin", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 128, 278, 100, 26, hwnd, ToMenuId(ID_CLIP_PIN), hInst, nullptr);
            HWND bClr = CreateWindowExW(0, L"BUTTON", L"Clear Unpinned", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 236, 278, 114, 26, hwnd, ToMenuId(ID_CLIP_CLEAR), hInst, nullptr);
            for (HWND c : {lbl, g_shell.clipList, bCopy, bPin, bClr}) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if ((id == ID_CLIP_LIST && HIWORD(wp) == LBN_DBLCLK) || id == ID_CLIP_COPY) {
                int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) { CopyClipToClipboard(static_cast<size_t>(sel)); CloseAllPopups(); }
                return 0;
            }
            if (id == ID_CLIP_PIN) {
                int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) {
                    auto& c = g_shell.clips[static_cast<size_t>(sel)];
                    c.pinned = !c.pinned; c.preview = MakeClipPreview(c.fullText, c.pinned);
                    RefreshClipListUI(); SendMessageW(g_shell.clipList, LB_SETCURSEL, sel, 0);
                }
                return 0;
            }
            if (id == ID_CLIP_CLEAR) {
                g_shell.clips.erase(std::remove_if(g_shell.clips.begin(), g_shell.clips.end(), [](const ClipEntry& e) { return !e.pinned; }), g_shell.clips.end());
                RefreshClipListUI();
                return 0;
            }
            break;
        }
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK VolPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"Master Volume", WS_CHILD | WS_VISIBLE, 12, 10, 200, 20, hwnd, nullptr, hInst, nullptr);
            g_shell.volSlider = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_AUTOTICKS, 10, 34, 210, 30, hwnd, ToMenuId(ID_VOL_SLIDER), hInst, nullptr);
            SendMessageW(g_shell.volSlider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(g_shell.volSlider, TBM_SETTICFREQ, 10, 0);
            g_shell.volMute = CreateWindowExW(0, L"BUTTON", L"Mute Audio", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 14, 70, 140, 22, hwnd, ToMenuId(ID_VOL_MUTE), hInst, nullptr);
            SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(g_shell.volMute, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            return 0;
        }
        case WM_HSCROLL: SetMasterVolume(static_cast<int>(SendMessageW(g_shell.volSlider, TBM_GETPOS, 0, 0)), nullptr); UpdateTrayStrings(); RebuildTaskbarSlots(); return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == ID_VOL_MUTE) {
                bool muted = (SendMessageW(g_shell.volMute, BM_GETCHECK, 0, 0) == BST_CHECKED);
                SetMasterVolume(-1, &muted); UpdateTrayStrings(); RebuildTaskbarSlots(); return 0;
            }
            break;
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK CalPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CREATE) { CreateWindowExW(0, MONTHCAL_CLASSW, L"", WS_CHILD | WS_VISIBLE, 6, 6, 238, 178, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr); return 0; }
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) { ShowWindow(hwnd, SW_HIDE); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK NetPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"Network Quick Controls", WS_CHILD | WS_VISIBLE, 12, 12, 200, 20, hwnd, nullptr, hInst, nullptr);
            HWND btn = CreateWindowExW(0, L"BUTTON", L"Open Network Connections (ncpa.cpl)", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 12, 42, 216, 30, hwnd, ToMenuId(ID_NET_ADAPTERS), hInst, nullptr);
            SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            return 0;
        }
        case WM_COMMAND: if (LOWORD(wp) == ID_NET_ADAPTERS) { CloseAllPopups(); LaunchPath(L"ncpa.cpl"); return 0; } break;
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) ShowWindow(hwnd, SW_HIDE); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void TriggerSlotAction(const BarSlot& s) {
    RECT barRc{};
    GetWindowRect(g_shell.hwndBar, &barRc);
    switch (s.kind) {
        case BarSlotKind::Start:
            if (g_shell.shortcuts.empty()) LoadShortcuts();
            SendMessageW(g_shell.startList, LB_RESETCONTENT, 0, 0);
            for (const auto& sc : g_shell.shortcuts) SendMessageW(g_shell.startList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(sc.name.c_str()));
            TogglePopup(g_shell.hwndStartPopup, 0, barRc.top - 404, 444, 404);
            break;
        case BarSlotKind::Search:
            if (g_shell.shortcuts.empty()) LoadShortcuts();
            SetWindowTextW(g_shell.searchEdit, L"");
            FilterQuickSearch();
            TogglePopup(g_shell.hwndSearchPopup, 48, barRc.top - 344, 384, 344);
            SetFocus(g_shell.searchEdit);
            break;
        case BarSlotKind::Files:
            OpenExplorerWindow();
            break;
        case BarSlotKind::Clip:
            RefreshClipListUI();
            TogglePopup(g_shell.hwndClipPopup, 140, barRc.top - 318, 362, 316);
            SetFocus(g_shell.clipList);
            break;
        case BarSlotKind::PinnedApp:
            LaunchPath(s.path);
            break;
        case BarSlotKind::RunningApp:
            if (IsWindow(s.targetHwnd)) {
                if (IsIconic(s.targetHwnd)) { ShowWindow(s.targetHwnd, SW_RESTORE); SetForegroundWindow(s.targetHwnd); }
                else if (GetForegroundWindow() == s.targetHwnd) ShowWindow(s.targetHwnd, SW_MINIMIZE);
                else SetForegroundWindow(s.targetHwnd);
            }
            break;
        case BarSlotKind::TrayVol: {
            int vol = 50; bool muted = false; GetMasterVolume(vol, muted);
            SendMessageW(g_shell.volSlider, TBM_SETPOS, TRUE, vol);
            SendMessageW(g_shell.volMute, BM_SETCHECK, muted ? BST_CHECKED : BST_UNCHECKED, 0);
            TogglePopup(g_shell.hwndVolPopup, barRc.right - 236, barRc.top - 108, 234, 106);
            break;
        }
        case BarSlotKind::TrayClock:
            TogglePopup(g_shell.hwndCalPopup, barRc.right - 254, barRc.top - 196, 252, 194);
            break;
        case BarSlotKind::TrayNet:
            TogglePopup(g_shell.hwndNetPopup, barRc.right - 246, barRc.top - 92, 244, 90);
            break;
    }
}

LRESULT CALLBACK TaskbarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_shell.hwndBar = hwnd;
            SetLayeredWindowAttributes(hwnd, 0, TASKBAR_ALPHA, LWA_ALPHA);

            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_shell.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lfSmall = ncm.lfMessageFont; lfSmall.lfHeight = -12;
                g_shell.hSmallFont = CreateFontIndirectW(&lfSmall);
            } else {
                g_shell.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_shell.hSmallFont = g_shell.hFont;
            }

            SetStockTaskbarVisible(false);
            LoadWindowsPinnedTaskbarApps();

            RegisterHotKey(hwnd, HOTKEY_SEARCH_ID, MOD_CONTROL, VK_SPACE);
            RegisterHotKey(hwnd, HOTKEY_START_ID, MOD_CONTROL | MOD_SHIFT, VK_SPACE);
            RegisterHotKey(hwnd, HOTKEY_CLIP_ID, MOD_CONTROL | MOD_SHIFT, 'B');
            if (g_shell.enableClipBai) AddClipboardFormatListener(hwnd);

            g_shell.hKbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);

            RegisterTaskbarAppBar();
            SetTimer(hwnd, TIMER_REFRESH_ID, 1000, nullptr);
            UpdateTrayStrings();
            RebuildTaskbarSlots();
            return 0;
        }

        case WM_SHELLBAI_WINE:
            OpenExplorerWindow();
            return 0;

        case WM_SHELLBAI_IPC:
            if (wp == IPC_OPEN_HUB) OpenHubWindow();
            else if (wp == IPC_OPEN_EXPLORER) OpenExplorerWindow();
            else if (wp == IPC_OPEN_REG) OpenRegWindow();
            else if (wp == IPC_RELOAD_CONFIG) { ReloadShellConfig(); RebuildTaskbarSlots(); }
            return 0;

        case WM_CLIPBOARDUPDATE: CaptureClipboardText(); return 0;
        case WM_DISPLAYCHANGE: RegisterTaskbarAppBar(); RebuildTaskbarSlots(); return 0;
        case WM_SIZE: RebuildTaskbarSlots(); return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintTaskbar(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int found = -1;
            for (size_t i = 0; i < g_shell.slots.size(); ++i) {
                if (PtInRect(&g_shell.slots[i].rc, pt)) { found = static_cast<int>(i); break; }
            }
            if (found != g_shell.hoverIndex) {
                g_shell.hoverIndex = found;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (g_shell.hoverIndex != -1) {
                g_shell.hoverIndex = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& s : g_shell.slots) {
                if (PtInRect(&s.rc, pt)) { TriggerSlotAction(s); break; }
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            POINT pt{}; GetCursorPos(&pt);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, IDM_BAR_TASKMGR, L"Task Manager");
            AppendMenuW(m, MF_STRING, IDM_BAR_HUB, L"ShellBai Control Hub");
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(m, MF_STRING, IDM_BAR_EXPLORER, L"Open ExplorerBai (Win+E)");
            AppendMenuW(m, MF_STRING, IDM_BAR_REG, L"Open RegBai");
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(m, MF_STRING, IDM_BAR_REFRESH, L"Refresh Taskbar");
            AppendMenuW(m, MF_STRING, IDM_BAR_EXIT, L"Close Taskbar & Restore Stock Bar");
            TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(m);
            return 0;
        }

        case WM_TIMER:
            if (wp == TIMER_REFRESH_ID) { UpdateTrayStrings(); RebuildTaskbarSlots(); }
            return 0;

        case WM_HOTKEY:
            if (wp == HOTKEY_SEARCH_ID && g_shell.enableQuickSearch) {
                for (const auto& s : g_shell.slots) if (s.kind == BarSlotKind::Search) { TriggerSlotAction(s); break; }
            } else if (wp == HOTKEY_START_ID && g_shell.enableStartMenu) {
                for (const auto& s : g_shell.slots) if (s.kind == BarSlotKind::Start) { TriggerSlotAction(s); break; }
            } else if (wp == HOTKEY_CLIP_ID && g_shell.enableClipBai) {
                for (const auto& s : g_shell.slots) if (s.kind == BarSlotKind::Clip) { TriggerSlotAction(s); break; }
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDM_BAR_TASKMGR: LaunchPath(L"taskmgr.exe"); return 0;
                case IDM_BAR_HUB: OpenHubWindow(); return 0;
                case IDM_BAR_EXPLORER: OpenExplorerWindow(); return 0;
                case IDM_BAR_REG: OpenRegWindow(); return 0;
                case IDM_BAR_REFRESH: LoadWindowsPinnedTaskbarApps(); UpdateTrayStrings(); RebuildTaskbarSlots(); return 0;
                case IDM_BAR_EXIT: DestroyWindow(hwnd); return 0;
            }
            break;

        case WM_DESTROY: {
            KillTimer(hwnd, TIMER_REFRESH_ID);
            if (g_shell.hKbHook) { UnhookWindowsHookEx(g_shell.hKbHook); g_shell.hKbHook = nullptr; }
            if (g_shell.enableClipBai) RemoveClipboardFormatListener(hwnd);
            UnregisterHotKey(hwnd, HOTKEY_SEARCH_ID);
            UnregisterHotKey(hwnd, HOTKEY_START_ID);
            UnregisterHotKey(hwnd, HOTKEY_CLIP_ID);
            if (g_shell.appBarRegistered) {
                APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = hwnd;
                SHAppBarMessage(ABM_REMOVE, &abd);
                g_shell.appBarRegistered = false;
            }
            if (g_shell.hidStockTaskbar) SetStockTaskbarVisible(true);
            for (HWND p : {g_shell.hwndStartPopup, g_shell.hwndSearchPopup, g_shell.hwndClipPopup,
                           g_shell.hwndVolPopup, g_shell.hwndCalPopup, g_shell.hwndNetPopup}) {
                if (p && IsWindow(p)) DestroyWindow(p);
            }
            g_shell.hwndStartPopup = g_shell.hwndSearchPopup = g_shell.hwndClipPopup = nullptr;
            g_shell.hwndVolPopup = g_shell.hwndCalPopup = g_shell.hwndNetPopup = nullptr;
            ClearBarSlots();
            if (g_shell.hFont) { DeleteObject(g_shell.hFont); g_shell.hFont = nullptr; }
            if (g_shell.hSmallFont && g_shell.hSmallFont != g_shell.hFont) { DeleteObject(g_shell.hSmallFont); g_shell.hSmallFont = nullptr; }
            g_shell.hwndBar = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool IsShellTaskbarOpen() {
    return g_shell.hwndBar != nullptr && IsWindow(g_shell.hwndBar);
}

void OpenShellTaskbar() {
    if (IsShellTaskbarOpen()) { ShowWindow(g_shell.hwndBar, SW_SHOW); return; }
    ReloadShellConfig();

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        auto regClass = [&](const wchar_t* name, WNDPROC proc, HBRUSH bg) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = proc; wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = bg; wc.lpszClassName = name;
            RegisterClassExW(&wc);
        };
        regClass(L"ShellBaiTaskbar", TaskbarWndProc, nullptr);
        regClass(L"ShellBaiStartPopup", StartPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
        regClass(L"ShellBaiSearchPopup", SearchPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
        regClass(L"ShellBaiClipPopup", ClipPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
        regClass(L"ShellBaiVolPopup", VolPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
        regClass(L"ShellBaiCalPopup", CalPopupProc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
        regClass(L"ShellBaiNetPopup", NetPopupProc, reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1));
        registered = true;
    }

    g_shell.hwndBar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"ShellBaiTaskbar", L"ShellBai",
        WS_POPUP | WS_CLIPCHILDREN, 0, 0, 800, TASKBAR_HEIGHT, nullptr, nullptr, hInst, nullptr);
    g_shell.hwndStartPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiStartPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 444, 404, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndSearchPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiSearchPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 384, 344, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndClipPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiClipPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 362, 316, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndVolPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiVolPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 234, 106, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndCalPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiCalPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 252, 194, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndNetPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiNetPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 244, 90, g_shell.hwndBar, nullptr, hInst, nullptr);
    TrimProcessWorkingSet();
}

bool HandleShellAccelerator(const MSG& msg) {
    if (!IsShellTaskbarOpen()) return false;
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
        if ((g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) ||
            (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) ||
            (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) ||
            (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) ||
            (g_shell.hwndCalPopup && IsWindowVisible(g_shell.hwndCalPopup)) ||
            (g_shell.hwndNetPopup && IsWindowVisible(g_shell.hwndNetPopup))) {
            CloseAllPopups();
            return true;
        }
    }
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
        if (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) {
            int sel = static_cast<int>(SendMessageW(g_shell.searchList, LB_GETCURSEL, 0, 0));
            if (sel >= 0 && static_cast<size_t>(sel) < g_shell.searchResults.size()) {
                std::wstring target = g_shell.shortcuts[g_shell.searchResults[static_cast<size_t>(sel)]].path;
                CloseAllPopups(); LaunchPath(target);
                return true;
            }
        } else if (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) {
            int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
            if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) {
                CopyClipToClipboard(static_cast<size_t>(sel)); CloseAllPopups();
                return true;
            }
        }
    }
    return false;
}
