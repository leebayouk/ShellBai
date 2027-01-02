#include "shell_internal.hpp"

namespace shellbai {

ShellState g_shell;


int ComputeTaskbarHeight() {
    int base = std::clamp<int>(g_shell.taskbarHeightCustom, 36, 56);
    return ScaleDpi(base, g_shell.hwndBar);
}

int ComputePopupYForTaskbar(const RECT& barRc, int popupH, int gap) {
    int sh = GetSystemMetrics(SM_CYSCREEN);
    if (g_shell.taskbarOnTop) {
        return std::clamp<int>(static_cast<int>(barRc.bottom) + gap, 4, std::max<int>(4, sh - popupH - 4));
    }
    return std::max<int>(4, static_cast<int>(barRc.top) - popupH - gap);
}

static COLORREF AdjustRgb(COLORREF c, int delta) {
    int r = std::clamp<int>(static_cast<int>(GetRValue(c)) + delta, 0, 255);
    int g = std::clamp<int>(static_cast<int>(GetGValue(c)) + delta, 0, 255);
    int b = std::clamp<int>(static_cast<int>(GetBValue(c)) + delta, 0, 255);
    return RGB(r, g, b);
}

COLORREF ShellBarBgColor() {
    if (g_shell.customBgEnabled) return g_shell.customBgColor;
    switch (g_shell.themePreset) {
        case 1: return RGB(6, 7, 10);     // True OLED Stealth
        case 2: return RGB(11, 18, 34);   // Midnight Blue
        case 3: return RGB(22, 22, 25);   // Graphite Carbon
        case 4: return RGB(28, 34, 46);   // Nordic Frost
        default: return RGB(16, 20, 28);  // Dark Slate
    }
}

COLORREF ShellPopupBgColor() {
    if (g_shell.customBgEnabled) return AdjustRgb(g_shell.customBgColor, 3);
    switch (g_shell.themePreset) {
        case 1: return RGB(8, 10, 14);
        case 2: return RGB(14, 22, 40);
        case 3: return RGB(26, 26, 30);
        case 4: return RGB(34, 41, 54);
        default: return RGB(18, 22, 30);
    }
}

COLORREF ShellRailBgColor() {
    if (g_shell.customBgEnabled) return AdjustRgb(g_shell.customBgColor, -5);
    switch (g_shell.themePreset) {
        case 1: return RGB(4, 5, 7);
        case 2: return RGB(9, 14, 28);
        case 3: return RGB(18, 18, 21);
        case 4: return RGB(24, 30, 40);
        default: return RGB(13, 16, 22);
    }
}

COLORREF ShellSurfaceColor() {
    if (g_shell.customBgEnabled) return AdjustRgb(g_shell.customBgColor, 14);
    switch (g_shell.themePreset) {
        case 1: return RGB(15, 18, 24);
        case 2: return RGB(22, 34, 58);
        case 3: return RGB(38, 38, 43);
        case 4: return RGB(44, 52, 68);
        default: return RGB(28, 34, 46);
    }
}

COLORREF ShellHoverColor() {
    if (g_shell.customBgEnabled) return AdjustRgb(g_shell.customBgColor, 26);
    switch (g_shell.themePreset) {
        case 1: return RGB(26, 32, 42);
        case 2: return RGB(32, 48, 80);
        case 3: return RGB(52, 52, 58);
        case 4: return RGB(56, 66, 86);
        default: return RGB(42, 52, 68);
    }
}

COLORREF ShellBorderColor() {
    if (g_shell.customBgEnabled) return AdjustRgb(g_shell.customBgColor, 34);
    switch (g_shell.themePreset) {
        case 1: return RGB(30, 36, 48);
        case 2: return RGB(40, 62, 100);
        case 3: return RGB(60, 60, 68);
        case 4: return RGB(66, 78, 100);
        default: return RGB(48, 58, 76);
    }
}

COLORREF ShellAccentColor() {
    return g_shell.accentColor;
}

Gdiplus::Color GdipColor(COLORREF c, BYTE alpha) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

Gdiplus::Color GdipAccent(BYTE alpha) {
    COLORREF a = ShellAccentColor();
    return Gdiplus::Color(alpha, GetRValue(a), GetGValue(a), GetBValue(a));
}

void GetDesktopCellMetrics(int& outCellW, int& outCellH, int& outIconPx) {
    outIconPx = std::clamp<int>(g_shell.deskIconPx, 20, 64);
    int gx = std::clamp<int>(g_shell.deskGapX, 4, 40);
    int gy = std::clamp<int>(g_shell.deskGapY, 4, 40);
    int fontExtra = std::max<int>(0, (g_shell.fontSizePx - 12) * 3);
    int tileW = std::max<int>(64, outIconPx + 42 + fontExtra);
    int tileH = std::max<int>(64, outIconPx + 44 + fontExtra);
    outCellW = tileW + gx;
    outCellH = tileH + gy;
}

void FreeShellFonts() {
    if (g_shell.ownsFonts) {
        if (g_shell.hFont) DeleteObject(g_shell.hFont);
        if (g_shell.hBoldFont && g_shell.hBoldFont != g_shell.hFont) DeleteObject(g_shell.hBoldFont);
        if (g_shell.hSmallFont && g_shell.hSmallFont != g_shell.hFont && g_shell.hSmallFont != g_shell.hBoldFont) DeleteObject(g_shell.hSmallFont);
    }
    g_shell.hFont = nullptr;
    g_shell.hBoldFont = nullptr;
    g_shell.hSmallFont = nullptr;
    g_shell.ownsFonts = false;
}

void RebuildShellFonts() {
    FreeShellFonts();
    int basePx = std::clamp<int>(g_shell.fontSizePx, 10, 16);
    int smallPx = std::max<int>(9, basePx - 1);

    NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
    LOGFONTW lf{};
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        lf = ncm.lfMessageFont;
    } else {
        wcscpy_s(lf.lfFaceName, L"Segoe UI");
    }
    lf.lfHeight = -ScaleDpi(basePx, g_shell.hwndBar);
    lf.lfWeight = FW_NORMAL;
    g_shell.hFont = CreateFontIndirectW(&lf);

    LOGFONTW lfB = lf;
    lfB.lfWeight = FW_SEMIBOLD;
    g_shell.hBoldFont = CreateFontIndirectW(&lfB);

    LOGFONTW lfS = lf;
    lfS.lfHeight = -ScaleDpi(smallPx, g_shell.hwndBar);
    lfS.lfWeight = FW_NORMAL;
    g_shell.hSmallFont = CreateFontIndirectW(&lfS);

    if (g_shell.hFont && g_shell.hBoldFont && g_shell.hSmallFont) {
        g_shell.ownsFonts = true;
    } else {
        if (g_shell.hFont) DeleteObject(g_shell.hFont);
        if (g_shell.hBoldFont) DeleteObject(g_shell.hBoldFont);
        if (g_shell.hSmallFont) DeleteObject(g_shell.hSmallFont);
        g_shell.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        g_shell.hBoldFont = g_shell.hSmallFont = g_shell.hFont;
        g_shell.ownsFonts = false;
    }

    for (HWND ctrl : {g_shell.startSearchEdit, g_shell.searchEdit, g_shell.searchList, g_shell.clipList}) {
        if (ctrl && IsWindow(ctrl)) {
            SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
        }
    }
}

void FreeShellThemeBrushes() {
    auto freeObj = [](auto& obj) { if (obj) { DeleteObject(obj); obj = nullptr; } };
    freeObj(g_shell.hPopupBg);
    freeObj(g_shell.hPopupInput);
    freeObj(g_shell.hBarBgBrush);
    freeObj(g_shell.hRailBgBrush);
    freeObj(g_shell.hHoverBrush);
    freeObj(g_shell.hAccentBrush);
    freeObj(g_shell.hBorderPen);
    freeObj(g_shell.hAccentPen);
}

void RebuildShellThemeBrushes() {
    FreeShellThemeBrushes();
    g_shell.hPopupBg     = CreateSolidBrush(ShellPopupBgColor());
    g_shell.hPopupInput  = CreateSolidBrush(ShellSurfaceColor());
    g_shell.hBarBgBrush  = CreateSolidBrush(ShellBarBgColor());
    g_shell.hRailBgBrush = CreateSolidBrush(ShellRailBgColor());
    g_shell.hHoverBrush  = CreateSolidBrush(ShellHoverColor());
    g_shell.hAccentBrush = CreateSolidBrush(ShellAccentColor());
    g_shell.hBorderPen   = CreatePen(PS_SOLID, 1, ShellBorderColor());
    g_shell.hAccentPen   = CreatePen(PS_SOLID, 1, ShellAccentColor());
}

std::wstring ToLower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& c : out) c = static_cast<wchar_t>(std::towlower(c));
    return out;
}

std::wstring GetWindowProcessExePath(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return L"";
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"";
    wchar_t buf[MAX_PATH]{};
    DWORD sz = MAX_PATH;
    std::wstring out;
    if (QueryFullProcessImageNameW(hProc, 0, buf, &sz)) out = buf;
    CloseHandle(hProc);
    return out;
}

std::wstring ExeBaseNameLower(const std::wstring& path) {
    if (path.empty()) return L"";
    return ToLower(fs::path(path).stem().wstring());
}

const std::pair<std::wstring, std::wstring>& GetCachedWindowExeInfo(HWND hwnd) {
    auto it = g_shell.windowExeCache.find(hwnd);
    if (it != g_shell.windowExeCache.end()) return it->second;
    std::wstring full = GetWindowProcessExePath(hwnd);
    std::wstring base = ExeBaseNameLower(full);
    auto [insIt, _] = g_shell.windowExeCache.emplace(hwnd, std::make_pair(std::move(full), std::move(base)));
    return insIt->second;
}

bool IsGenericRuntimeExe(const std::wstring& exeLower) {
    return exeLower == L"python" || exeLower == L"pythonw" || exeLower == L"cmd" ||
           exeLower == L"powershell" || exeLower == L"pwsh" || exeLower == L"javaw" ||
           exeLower == L"java" || exeLower == L"wscript" || exeLower == L"cscript" ||
           exeLower == L"conhost" || exeLower == L"applicationframehost" || exeLower == L"py";
}

const std::wstring& GetCachedWindowAumidLower(HWND hwnd) {
    auto it = g_shell.windowAumidCache.find(hwnd);
    if (it != g_shell.windowAumidCache.end()) return it->second;
    std::wstring aumid;
    IPropertyStore* pStore = nullptr;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&pStore))) && pStore) {
        PROPVARIANT pv{};
        PropVariantInit(&pv);
        if (SUCCEEDED(pStore->GetValue(kPkeyAppUserModelId, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
            aumid = ToLower(pv.pwszVal);
        }
        PropVariantClear(&pv);
        pStore->Release();
    }
    auto [insIt, _] = g_shell.windowAumidCache.emplace(hwnd, std::move(aumid));
    return insIt->second;
}

void ResolveShortcutMeta(const std::wstring& pathStr, std::wstring& outTargetExeLower, std::wstring& outAumidLower) {
    outTargetExeLower.clear();
    outAumidLower.clear();
    if (ToLower(fs::path(pathStr).extension().wstring()) != L".lnk") {
        outTargetExeLower = ExeBaseNameLower(pathStr);
        return;
    }
    IShellLinkW* psl = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl))) && psl) {
        IPersistFile* ppf = nullptr;
        if (SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&ppf))) && ppf) {
            if (SUCCEEDED(ppf->Load(pathStr.c_str(), STGM_READ))) {
                wchar_t targetBuf[MAX_PATH]{};
                if (SUCCEEDED(psl->GetPath(targetBuf, MAX_PATH, nullptr, SLGP_RAWPATH)) && targetBuf[0]) {
                    wchar_t expBuf[MAX_PATH]{};
                    DWORD n = ExpandEnvironmentStringsW(targetBuf, expBuf, MAX_PATH);
                    std::wstring resolved = (n > 0 && n < MAX_PATH) ? std::wstring(expBuf) : std::wstring(targetBuf);
                    outTargetExeLower = ExeBaseNameLower(resolved);
                }
                IPropertyStore* pStore = nullptr;
                if (SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&pStore))) && pStore) {
                    PROPVARIANT pv{};
                    PropVariantInit(&pv);
                    if (SUCCEEDED(pStore->GetValue(kPkeyAppUserModelId, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
                        outAumidLower = ToLower(pv.pwszVal);
                    }
                    PropVariantClear(&pv);
                    pStore->Release();
                }
            }
            ppf->Release();
        }
        psl->Release();
    }
}

void AddRoundedRectPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void ApplyDarkPopupStyle(HWND hwnd) {
    ApplyDarkModeToWindow(hwnd);
    DWORD corner = 2;
    DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
}

LRESULT HandleDarkCtlColor(UINT msg, WPARAM wp) {
    HDC hdc = reinterpret_cast<HDC>(wp);
    SetTextColor(hdc, RGB(236, 242, 248));
    if (msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX) {
        SetBkColor(hdc, ShellSurfaceColor());
        return reinterpret_cast<LRESULT>(g_shell.hPopupInput);
    }
    SetBkColor(hdc, ShellPopupBgColor());
    return reinterpret_cast<LRESULT>(g_shell.hPopupBg);
}

void SetStockTaskbarVisible(bool visible) {
    HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (tray && tray != g_shell.hwndTrayHost) ShowWindow(tray, visible ? SW_SHOW : SW_HIDE);
    HWND secTray = nullptr;
    while ((secTray = FindWindowExW(nullptr, secTray, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        ShowWindow(secTray, visible ? SW_SHOW : SW_HIDE);
    }
    g_shell.hidStockTaskbar = !visible;
}

void SyncHookAtomics() {
    g_shell.hwndBarAtomic.store(g_shell.hwndBar);
    g_shell.hwndDesktopAtomic.store(g_shell.hwndDesktop);
    g_shell.hwndTrayHostAtomic.store(g_shell.hwndTrayHost);
    bool owns = (g_shell.hwndTrayHost != nullptr) || (FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr);
    g_shell.ownsShellAtomic.store(owns);
    g_shell.enableStartMenuAtomic.store(g_shell.enableStartMenu);
}

void SendDummyKeyUpCancelMenu() {
    INPUT dummy{};
    dummy.type = INPUT_KEYBOARD;
    dummy.ki.wVk = 0xFF;
    dummy.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &dummy, sizeof(dummy));
}

LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wp, LPARAM lp) {
    // Dedicated KeyboardHookThread: zero SendInput, zero FindWindowW, zero blocking calls
    if (nCode == HC_ACTION) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        HWND bar = g_shell.hwndBarAtomic.load(std::memory_order_relaxed);
        bool ownsShell = g_shell.ownsShellAtomic.load(std::memory_order_relaxed);

        if ((wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && ownsShell && bar) {
            if (kb->vkCode == VK_VOLUME_MUTE || kb->vkCode == VK_VOLUME_DOWN || kb->vkCode == VK_VOLUME_UP) {
                PostMessageW(bar, WM_SHELLBAI_VOLUME_KEY, static_cast<WPARAM>(kb->vkCode), 1);
                return 1;
            }
            if (kb->vkCode == VK_MEDIA_PLAY_PAUSE || kb->vkCode == VK_MEDIA_NEXT_TRACK ||
                kb->vkCode == VK_MEDIA_PREV_TRACK || kb->vkCode == VK_MEDIA_STOP) {
                PostMessageW(bar, WM_SHELLBAI_MEDIA_KEY, static_cast<WPARAM>(kb->vkCode), 0);
            }
        }

        if (kb->flags & LLKHF_INJECTED) {
            return CallNextHookEx(nullptr, nCode, wp, lp);
        }
        bool isWinKey = (kb->vkCode == VK_LWIN || kb->vkCode == VK_RWIN);
        bool isAltKey = (kb->vkCode == VK_LMENU || kb->vkCode == VK_RMENU);

        if (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) {
            if (isAltKey) g_shell.altKeyDownAtomic.store(true, std::memory_order_relaxed);

            if (ownsShell && bar && kb->vkCode == VK_TAB) {
                bool altHeld = g_shell.altKeyDownAtomic.load(std::memory_order_relaxed) || ((kb->flags & LLKHF_ALTDOWN) != 0);
                bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                if (altHeld && !ctrlHeld && !g_shell.winKeyDown) {
                    bool shiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
                    g_shell.altTabPending.store(true, std::memory_order_release);
                    PostMessageW(bar, WM_SHELLBAI_ALTTAB_STEP, shiftHeld ? 1 : 0, 0);
                    return 1;
                }
            }

            if (bar && kb->vkCode == VK_F4) {
                bool altHeld = g_shell.altKeyDownAtomic.load(std::memory_order_relaxed) || ((kb->flags & LLKHF_ALTDOWN) != 0);
                bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                bool shiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
                if (altHeld && !ctrlHeld && !shiftHeld && !g_shell.winKeyDown) {
                    HWND fg = GetForegroundWindow();
                    HWND desk = g_shell.hwndDesktopAtomic.load(std::memory_order_relaxed);
                    HWND tray = g_shell.hwndTrayHostAtomic.load(std::memory_order_relaxed);
                    bool onDesktopOrBar = (fg == nullptr || fg == desk || fg == bar || fg == tray);
                    if (!onDesktopOrBar && fg) {
                        wchar_t cls[64]{};
                        if (GetClassNameW(fg, cls, 64) > 0) {
                            onDesktopOrBar = (_wcsicmp(cls, L"Progman") == 0 || _wcsicmp(cls, L"WorkerW") == 0 ||
                                              _wcsicmp(cls, L"ShellBaiDesktopHost") == 0 || _wcsicmp(cls, L"ShellBaiTaskbar") == 0);
                        }
                    }
                    if (onDesktopOrBar) {
                        PostMessageW(bar, WM_SHELLBAI_POWER_DLG, 0, 0);
                        return 1;
                    }
                }
            }

            if (kb->vkCode == VK_ESCAPE && bar) {
                if (g_shell.altTabActiveAtomic.load(std::memory_order_acquire) || g_shell.altTabPending.load(std::memory_order_acquire)) {
                    g_shell.altTabPending.store(false, std::memory_order_release);
                    PostMessageW(bar, WM_SHELLBAI_ALTTAB_CANCEL, 0, 0);
                    return 1;
                }
                bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
                bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
                if (ctrlDown && shiftDown && !altDown) {
                    PostMessageW(bar, WM_SHELLBAI_TASKMGR, 0, 0);
                    return 1;
                }
            }

            if (isWinKey) {
                if (!g_shell.winKeyDown) { g_shell.winKeyDown = true; g_shell.winComboUsed = false; }
            } else if (g_shell.winKeyDown && bar) {
                g_shell.winComboUsed = true;
                if (kb->vkCode == 'E') { PostMessageW(bar, WM_SHELLBAI_WINE, 0, 0); return 1; }
                if (kb->vkCode == 'R') { PostMessageW(bar, WM_SHELLBAI_RUN_DLG, 0, 0); return 1; }
                if (kb->vkCode == 'D') { PostMessageW(bar, WM_SHELLBAI_WIND, 0, 0); return 1; }
                if (kb->vkCode == VK_LEFT || kb->vkCode == VK_RIGHT || kb->vkCode == VK_UP || kb->vkCode == VK_DOWN) {
                    PostMessageW(bar, WM_SHELLBAI_SNAP, static_cast<WPARAM>(kb->vkCode), 0);
                    return 1;
                }
                if (kb->vkCode == 'S' && ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0)) {
                    PostMessageW(bar, WM_SHELLBAI_SNIP, 0, 0);
                    return 1;
                }
                if (kb->vkCode == VK_SNAPSHOT) {
                    PostMessageW(bar, WM_SHELLBAI_PRINTSCREEN, 0, 0);
                    return 1;
                }
            }
        } else if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
            if (isAltKey) {
                g_shell.altKeyDownAtomic.store(false, std::memory_order_release);
                bool wasPending = g_shell.altTabPending.exchange(false, std::memory_order_acq_rel);
                if ((g_shell.altTabActiveAtomic.load(std::memory_order_acquire) || wasPending) && bar) {
                    PostMessageW(bar, WM_SHELLBAI_ALTTAB_COMMIT, 0, 0);
                }
            }
            if (isWinKey) {
                bool shouldToggleStart = (g_shell.winKeyDown && !g_shell.winComboUsed);
                g_shell.winKeyDown = false;
                g_shell.winComboUsed = false;
                if (shouldToggleStart && g_shell.enableStartMenuAtomic.load(std::memory_order_relaxed) && bar) {
                    PostMessageW(bar, WM_SHELLBAI_TOGGLE_START, 0, 0);
                }
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wp, lp);
}

void StartKeyboardHookThread() {
    if (g_shell.kbHookThread.joinable()) return;
    SyncHookAtomics();
    g_shell.kbHookThreadId.store(0);
    g_shell.kbHookThread = std::thread([]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        MSG dummyMsg{};
        PeekMessageW(&dummyMsg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
        g_shell.kbHookThreadId.store(GetCurrentThreadId(), std::memory_order_release);

        HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
        g_shell.hKbHook = hook;

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (hook) UnhookWindowsHookEx(hook);
        g_shell.hKbHook = nullptr;
        g_shell.kbHookThreadId.store(0, std::memory_order_release);
    });
}

void StopKeyboardHookThread() {
    DWORD tid = g_shell.kbHookThreadId.load(std::memory_order_acquire);
    if (tid != 0) {
        PostThreadMessageW(tid, WM_QUIT, 0, 0);
    } else if (g_shell.kbHookThread.joinable()) {
        for (int i = 0; i < 40 && tid == 0; ++i) {
            Sleep(5);
            tid = g_shell.kbHookThreadId.load(std::memory_order_acquire);
        }
        if (tid != 0) PostThreadMessageW(tid, WM_QUIT, 0, 0);
    }
    if (g_shell.kbHookThread.joinable()) {
        g_shell.kbHookThread.join();
    }
    g_shell.hKbHook = nullptr;
}


void CloseAllPopups() {
    for (HWND p : {g_shell.hwndStartPopup, g_shell.hwndSearchPopup, g_shell.hwndClipPopup,
                   g_shell.hwndVolPopup, g_shell.hwndCalPopup}) {
        if (p && IsWindowVisible(p)) ShowWindow(p, SW_HIDE);
    }
    FreeStartMenuBackBuffer();
    FreeVolPopupBackBuffer();
    FreeCalPopupBackBuffer();
    ClearAppAudioSessions();
}

std::wstring GetUserProfileDir() {
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &p)) && p) {
        std::wstring out = p;
        CoTaskMemFree(p);
        return out;
    }
    wchar_t buf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH) > 0) return buf;
    return L"C:\\";
}

void LaunchPath(const std::wstring& path, const std::wstring& args, const std::wstring& workDir) {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_ASYNCOK | SEE_MASK_FLAG_NO_UI;
    sei.hwnd = g_shell.hwndBar;
    sei.lpVerb = L"open";
    sei.lpFile = path.c_str();
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.lpDirectory = workDir.empty() ? nullptr : workDir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&sei);
}

void LaunchTerminalAtProfile() {
    LaunchPath(L"cmd.exe", L"", GetUserProfileDir());
}

void LaunchControlApplet(const std::wstring& cplArgs) {
    std::wstring cmd = L"rundll32.exe shell32.dll,Control_RunDLL " + cplArgs;
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

int GetIconPixelWidth(HICON hIcon) {
    if (!hIcon) return 0;
    ICONINFO ii{};
    if (!GetIconInfo(hIcon, &ii)) return 0;
    int w = 0;
    BITMAP bm{};
    if (ii.hbmColor && GetObjectW(ii.hbmColor, sizeof(bm), &bm)) w = bm.bmWidth;
    else if (ii.hbmMask && GetObjectW(ii.hbmMask, sizeof(bm), &bm)) w = bm.bmWidth;
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return w;
}

HICON ExtractHighResIconForPath(const std::wstring& pathStr) {
    if (pathStr.empty()) return nullptr;
    HICON ic = nullptr;
    // 1. Direct PE icon extraction at 48x48 (fast, bypasses stale shell icon cache)
    UINT iconId = 0;
    if (PrivateExtractIconsW(pathStr.c_str(), 0, 48, 48, &ic, &iconId, 1, 0) > 0 && ic) {
        return ic;
    }
    // 2. Shell 48x48 SHIL_EXTRALARGE image list
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(pathStr.c_str(), 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX)) {
        IImageList* pImgList = nullptr;
        if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&pImgList))) && pImgList) {
            pImgList->GetIcon(sfi.iIcon, ILD_TRANSPARENT, &ic);
            pImgList->Release();
        }
    }
    // 3. Standard SHGFI_LARGEICON fallback
    if (!ic && SHGetFileInfoW(pathStr.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) {
        ic = sfi.hIcon;
    }
    return ic;
}

std::unique_ptr<Gdiplus::Bitmap> CreateCrispScaledBitmapFromIcon(HICON hIcon, int targetPx) {
    if (!hIcon || targetPx <= 0) return nullptr;
    ICONINFO ii{};
    if (!GetIconInfo(hIcon, &ii)) return nullptr;

    BITMAP bm{};
    bool hasColor = (ii.hbmColor != nullptr && GetObjectW(ii.hbmColor, sizeof(bm), &bm) != 0);
    if (!hasColor) {
        if (!ii.hbmMask || !GetObjectW(ii.hbmMask, sizeof(bm), &bm)) {
            if (ii.hbmColor) DeleteObject(ii.hbmColor);
            if (ii.hbmMask) DeleteObject(ii.hbmMask);
            return nullptr;
        }
    }

    int sw = bm.bmWidth;
    int sh = hasColor ? bm.bmHeight : (bm.bmHeight / 2);
    if (sw <= 0 || sh <= 0) {
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        return nullptr;
    }

    std::vector<uint32_t> pixels(static_cast<size_t>(sw) * static_cast<size_t>(sh), 0);
    HDC screenDC = GetDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = sw;
    bi.bmiHeader.biHeight = -sh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    bool gotBits = false;
    if (hasColor) {
        gotBits = (GetDIBits(screenDC, ii.hbmColor, 0, static_cast<UINT>(sh), pixels.data(), &bi, DIB_RGB_COLORS) != 0);
        if (gotBits) {
            bool anyAlpha = false;
            for (uint32_t px : pixels) {
                if ((px & 0xFF000000U) != 0) { anyAlpha = true; break; }
            }
            if (!anyAlpha && ii.hbmMask) {
                std::vector<uint32_t> mask(static_cast<size_t>(sw) * static_cast<size_t>(sh), 0);
                if (GetDIBits(screenDC, ii.hbmMask, 0, static_cast<UINT>(sh), mask.data(), &bi, DIB_RGB_COLORS) != 0) {
                    for (size_t i = 0; i < pixels.size(); ++i) {
                        pixels[i] = ((mask[i] & 0x00FFFFFFU) == 0) ? (pixels[i] | 0xFF000000U) : 0x00000000U;
                    }
                }
            }
        }
    }
    ReleaseDC(nullptr, screenDC);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);

    if (!gotBits) return nullptr;

    Gdiplus::Bitmap srcBmp(sw, sh, PixelFormat32bppARGB);
    Gdiplus::Rect lockRc(0, 0, sw, sh);
    Gdiplus::BitmapData bd{};
    if (srcBmp.LockBits(&lockRc, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &bd) == Gdiplus::Ok) {
        for (int y = 0; y < sh; ++y) {
            memcpy(static_cast<BYTE*>(bd.Scan0) + y * bd.Stride, &pixels[static_cast<size_t>(y) * static_cast<size_t>(sw)], static_cast<size_t>(sw) * 4);
        }
        srcBmp.UnlockBits(&bd);
    }

    auto scaled = std::make_unique<Gdiplus::Bitmap>(targetPx, targetPx, PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(scaled.get());
        g.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        g.DrawImage(&srcBmp, 0, 0, targetPx, targetPx);
    }
    return scaled;
}

Gdiplus::Bitmap* GetCachedCrispIcon(HICON hIcon, int targetPx) {
    if (!hIcon || targetPx <= 0) return nullptr;
    auto it = g_shell.crispIconCache.find(hIcon);
    if (it != g_shell.crispIconCache.end() && it->second && static_cast<int>(it->second->GetWidth()) == targetPx) {
        return it->second.get();
    }
    if (g_shell.crispIconCache.size() > 48) g_shell.crispIconCache.clear();
    auto bmp = CreateCrispScaledBitmapFromIcon(hIcon, targetPx);
    Gdiplus::Bitmap* raw = bmp.get();
    if (bmp) g_shell.crispIconCache[hIcon] = std::move(bmp);
    return raw;
}

std::wstring ResolveRealWindowExePath(HWND hwnd) {
    std::wstring exe = GetWindowProcessExePath(hwnd);
    if (_wcsicmp(ExeBaseNameLower(exe).c_str(), L"applicationframehost") == 0) {
        // UWP apps are hosted by ApplicationFrameHost.exe; find the real child CoreWindow process
        DWORD hostPid = 0;
        GetWindowThreadProcessId(hwnd, &hostPid);
        struct ChildSearch { DWORD hostPid; std::wstring foundExe; } cs{hostPid, L""};
        EnumChildWindows(hwnd, [](HWND ch, LPARAM lp) -> BOOL {
            auto* s = reinterpret_cast<ChildSearch*>(lp);
            DWORD pid = 0;
            GetWindowThreadProcessId(ch, &pid);
            if (pid && pid != s->hostPid) {
                std::wstring p = GetWindowProcessExePath(ch);
                if (!p.empty()) { s->foundExe = std::move(p); return FALSE; }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&cs));
        if (!cs.foundExe.empty()) return cs.foundExe;
    }
    return exe;
}

HICON ExtractIconForWindow(HWND hwnd) {
    ULONGLONG now = GetTickCount64();
    auto it = g_shell.windowIconCache.find(hwnd);
    if (it != g_shell.windowIconCache.end() && it->second) {
        auto fbIt = g_shell.windowIconFallbackTick.find(hwnd);
        if (fbIt == g_shell.windowIconFallbackTick.end() || (now - fbIt->second) < 1800) {
            return it->second;
        }
        // Retry resolving real icon for a window that previously fell back during startup
        g_shell.crispIconCache.erase(it->second);
        if (g_shell.windowIconOwned[hwnd]) DestroyIcon(it->second);
        g_shell.windowIconCache.erase(it);
        g_shell.windowIconOwned.erase(hwnd);
        g_shell.windowIconFallbackTick.erase(fbIt);
    }

    HICON hIcon = nullptr;
    HICON smallWinIcon = nullptr;
    bool owns = false;
    bool isFallback = false;
    DWORD_PTR res = 0;

    // 1. Prefer high-res window-supplied icon (>= 32px), and remember any smaller valid window icon
    auto tryWinIcon = [&](HICON cand) {
        if (!cand) return;
        int w = GetIconPixelWidth(cand);
        if (w >= 32) {
            if (!hIcon) hIcon = cand;
        } else if (w > 0 && !smallWinIcon) {
            smallWinIcon = cand;
        }
    };

    if (SendMessageTimeoutW(hwnd, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 80, &res) && res) {
        tryWinIcon(reinterpret_cast<HICON>(res));
    }
    if (!hIcon) tryWinIcon(reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICON)));
    if (!hIcon && SendMessageTimeoutW(hwnd, WM_GETICON, ICON_SMALL2, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &res) && res) {
        tryWinIcon(reinterpret_cast<HICON>(res));
    }
    if (!hIcon && SendMessageTimeoutW(hwnd, WM_GETICON, ICON_SMALL, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &res) && res) {
        tryWinIcon(reinterpret_cast<HICON>(res));
    }
    if (!hIcon) tryWinIcon(reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICONSM)));

    // 2. Check executable's own embedded PE icon (skip generic runtimes like pythonw.exe / cmd.exe!)
    std::wstring exe = ResolveRealWindowExePath(hwnd);
    std::wstring exeLow = ExeBaseNameLower(exe);
    if (!hIcon && !exe.empty() && !IsGenericRuntimeExe(exeLow)) {
        UINT iconId = 0;
        HICON peIcon = nullptr;
        if (PrivateExtractIconsW(exe.c_str(), 0, 48, 48, &peIcon, &iconId, 1, 0) > 0 && peIcon) {
            hIcon = peIcon;
            owns = true;
        }
    }

    // 3. Prefer a real window-supplied smaller icon (e.g. PySide6/Qt/Electron) over generic shell fallback
    if (!hIcon && smallWinIcon) {
        hIcon = smallWinIcon;
        owns = false;
    }

    // 4. Check already-scanned Start Menu / Desktop shortcuts by window title (catches pythonw/wrapper apps!)
    if (!hIcon) {
        wchar_t tBuf[128]{};
        if (InternalGetWindowText(hwnd, tBuf, 128) > 0) {
            std::wstring tLow = ToLower(tBuf);
            for (const auto& sc : g_shell.shortcuts) {
                if (sc.isFolder || sc.nameLower.size() < 4) continue;
                if (tLow.find(sc.nameLower) != std::wstring::npos || sc.nameLower.find(tLow) != std::wstring::npos) {
                    if (HICON scIc = ExtractHighResIconForPath(sc.path)) {
                        hIcon = scIc;
                        owns = true;
                        break;
                    }
                }
            }
        }
    }

    // 5. Non-generic exe shell fallback (marked fallback so we still retry if window sets a real icon later)
    if (!hIcon && !exe.empty() && !IsGenericRuntimeExe(exeLow)) {
        hIcon = ExtractHighResIconForPath(exe);
        if (hIcon) { owns = true; isFallback = true; }
    }

    // 6. Last resort: IDI_APPLICATION (retried every 1.8s until the app sets its real icon)
    if (!hIcon) {
        hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        owns = false;
        isFallback = true;
    }

    g_shell.windowIconCache[hwnd] = hIcon;
    g_shell.windowIconOwned[hwnd] = owns;
    if (isFallback) g_shell.windowIconFallbackTick[hwnd] = now;
    return hIcon;
}

void ClearPinnedApps() {
    for (auto& p : g_shell.pinnedApps) {
        if (p.hIcon) { g_shell.crispIconCache.erase(p.hIcon); DestroyIcon(p.hIcon); }
    }
    g_shell.pinnedApps.clear();
}

void SavePinnedAppsToIni() {
    WritePrivateProfileStringW(L"PinnedApps", nullptr, nullptr, g_shell.iniPath.c_str());
    WritePrivateProfileStringW(L"PinnedApps", L"Initialized", L"1", g_shell.iniPath.c_str());
    WritePrivateProfileStringW(L"PinnedApps", L"Count", std::to_wstring(g_shell.pinnedApps.size()).c_str(), g_shell.iniPath.c_str());
    for (size_t i = 0; i < g_shell.pinnedApps.size(); ++i) {
        std::wstring key = L"Item" + std::to_wstring(i);
        WritePrivateProfileStringW(L"PinnedApps", key.c_str(), g_shell.pinnedApps[i].path.c_str(), g_shell.iniPath.c_str());
    }
}

void AddPinnedItemFromPath(const std::wstring& pathStr) {
    if (pathStr.empty() || !fs::exists(pathStr)) return;
    std::wstring dispName = fs::path(pathStr).stem().wstring();
    std::wstring nameLow = ToLower(dispName);
    std::wstring base = ExeBaseNameLower(pathStr);
    std::wstring targetExeLow, aumidLow;
    ResolveShortcutMeta(pathStr, targetExeLow, aumidLow);
    for (const auto& existing : g_shell.pinnedApps) {
        if (_wcsicmp(existing.path.c_str(), pathStr.c_str()) == 0) return;
        if (!aumidLow.empty() && existing.aumidLower == aumidLow) return;
        if (!targetExeLow.empty() && !IsGenericRuntimeExe(targetExeLow) && existing.targetExeLower == targetExeLow) return;
        if (existing.nameLower == nameLow) return;
    }
    HICON ic = ExtractHighResIconForPath(pathStr);
    g_shell.pinnedApps.push_back(PinnedItem{dispName, nameLow, base, targetExeLow, aumidLow, pathStr, ic});
}

void LoadPinnedAppsOnceOrFromIni() {
    ClearPinnedApps();
    int initialized = GetPrivateProfileIntW(L"PinnedApps", L"Initialized", 0, g_shell.iniPath.c_str());
    if (!initialized) {
        PWSTR roaming = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)) && roaming) {
            fs::path pinDir = fs::path(roaming) / L"Microsoft" / L"Internet Explorer" / L"Quick Launch" / L"User Pinned" / L"TaskBar";
            CoTaskMemFree(roaming);
            if (fs::exists(pinDir)) {
                std::error_code ec;
                for (auto it = fs::directory_iterator(pinDir, fs::directory_options::skip_permission_denied, ec);
                     !ec && it != fs::directory_iterator(); it.increment(ec)) {
                    if (it->is_regular_file(ec) && ToLower(it->path().extension().wstring()) == L".lnk") {
                        AddPinnedItemFromPath(it->path().wstring());
                    }
                }
            }
        }
        SavePinnedAppsToIni();
    } else {
        int count = GetPrivateProfileIntW(L"PinnedApps", L"Count", 0, g_shell.iniPath.c_str());
        for (int i = 0; i < count && i < 64; ++i) {
            wchar_t buf[MAX_PATH]{};
            std::wstring key = L"Item" + std::to_wstring(i);
            GetPrivateProfileStringW(L"PinnedApps", key.c_str(), L"", buf, MAX_PATH, g_shell.iniPath.c_str());
            if (buf[0]) AddPinnedItemFromPath(buf);
        }
    }
}

void SyncClipListener() {
    if (!g_shell.hwndBar) return;
    if (g_shell.enableClipBai && !g_shell.clipListenerActive) {
        if (AddClipboardFormatListener(g_shell.hwndBar)) g_shell.clipListenerActive = true;
    } else if (!g_shell.enableClipBai && g_shell.clipListenerActive) {
        RemoveClipboardFormatListener(g_shell.hwndBar);
        g_shell.clipListenerActive = false;
    }
}

void ReloadShellConfig() {
    g_shell.iniPath = GetConfigIniPath();
    g_shell.enableStartMenu = GetPrivateProfileIntW(L"Modules", L"StartMenu", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableQuickSearch = GetPrivateProfileIntW(L"Modules", L"QuickSearch", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableTrayFlyouts = GetPrivateProfileIntW(L"Modules", L"TrayFlyouts", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.enableClipBai = GetPrivateProfileIntW(L"Modules", L"ClipBai", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.showSearchBtn = GetPrivateProfileIntW(L"Taskbar", L"ShowSearchBtn", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.showFilesBtn = GetPrivateProfileIntW(L"Taskbar", L"ShowFilesBtn", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.showClipBtn = GetPrivateProfileIntW(L"Taskbar", L"ShowClipBtn", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.deskIconSizeMode = std::clamp<int>(GetPrivateProfileIntW(L"Desktop", L"IconSize", 1, g_shell.iniPath.c_str()), 0, 2);
    g_shell.showRecycleBin = GetPrivateProfileIntW(L"Desktop", L"ShowRecycleBin", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.centeredTaskbar = GetPrivateProfileIntW(L"Taskbar", L"CenteredTaskbar", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.oledTheme = GetPrivateProfileIntW(L"Taskbar", L"OledTheme", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.compactTaskbar = GetPrivateProfileIntW(L"Taskbar", L"CompactTaskbar", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.showStatsPill = GetPrivateProfileIntW(L"Taskbar", L"ShowStatsPill", 0, g_shell.iniPath.c_str()) != 0;

    int defaultPreset = g_shell.oledTheme ? 1 : 0;
    g_shell.themePreset = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"ThemePreset", defaultPreset, g_shell.iniPath.c_str()), 0, 4);
    g_shell.oledTheme = (g_shell.themePreset == 1);
    g_shell.accentColor = static_cast<COLORREF>(GetPrivateProfileIntW(L"Customize", L"AccentColor", static_cast<int>(RGB(0, 198, 248)), g_shell.iniPath.c_str()));
    g_shell.customBgEnabled = GetPrivateProfileIntW(L"Customize", L"CustomBgEnabled", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.customBgColor = static_cast<COLORREF>(GetPrivateProfileIntW(L"Customize", L"CustomBgColor", static_cast<int>(RGB(16, 20, 28)), g_shell.iniPath.c_str()));

    int defBarH = g_shell.compactTaskbar ? TASKBAR_HEIGHT_COMPACT : TASKBAR_HEIGHT_STD;
    g_shell.taskbarHeightCustom = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"TaskbarHeight", defBarH, g_shell.iniPath.c_str()), 36, 56);
    g_shell.taskbarIconSize = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"TaskbarIconSize", 26, g_shell.iniPath.c_str()), 18, 34);
    g_shell.taskbarIconGap = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"TaskbarIconGap", 1, g_shell.iniPath.c_str()), 0, 12);
    g_shell.trayIconSize = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"TrayIconSize", 16, g_shell.iniPath.c_str()), 14, 22);
    g_shell.trayIconGap = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"TrayIconGap", 4, g_shell.iniPath.c_str()), 0, 12);
    g_shell.taskbarAlpha = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"TaskbarAlpha", TASKBAR_ALPHA, g_shell.iniPath.c_str()), 165, 255);

    int defDeskPx = (g_shell.deskIconSizeMode == 0) ? 24 : ((g_shell.deskIconSizeMode == 2) ? 48 : 32);
    g_shell.deskIconPx = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"DeskIconPx", defDeskPx, g_shell.iniPath.c_str()), 20, 64);
    g_shell.deskGapX = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"DeskGapX", 12, g_shell.iniPath.c_str()), 4, 40);
    g_shell.deskGapY = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"DeskGapY", 12, g_shell.iniPath.c_str()), 4, 40);
    g_shell.fontSizePx = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"FontSizePx", 12, g_shell.iniPath.c_str()), 10, 16);
    g_shell.ultraLiteMode = GetPrivateProfileIntW(L"Customize", L"UltraLiteMode", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.taskbarOnTop = GetPrivateProfileIntW(L"Customize", L"TaskbarOnTop", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.clock12Hour = GetPrivateProfileIntW(L"Customize", L"Clock12Hour", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.clockShowSeconds = GetPrivateProfileIntW(L"Customize", L"ClockShowSeconds", 0, g_shell.iniPath.c_str()) != 0;
    g_shell.showDesktopIcons = GetPrivateProfileIntW(L"Desktop", L"ShowDesktopIcons", 1, g_shell.iniPath.c_str()) != 0;
    g_shell.indicatorStyle = std::clamp<int>(GetPrivateProfileIntW(L"Customize", L"IndicatorStyle", 0, g_shell.iniPath.c_str()), 0, 2);

    g_shell.taskbarHeight = ComputeTaskbarHeight();
    SyncClipListener();
    SyncHookAtomics();
}

void SaveShellCustomizationsToIni() {
    if (g_shell.iniPath.empty()) g_shell.iniPath = GetConfigIniPath();
    auto putInt = [&](const wchar_t* sec, const wchar_t* key, int val) {
        WritePrivateProfileStringW(sec, key, std::to_wstring(val).c_str(), g_shell.iniPath.c_str());
    };
    g_shell.oledTheme = (g_shell.themePreset == 1);
    g_shell.compactTaskbar = (g_shell.taskbarHeightCustom <= 40);
    g_shell.deskIconSizeMode = (g_shell.deskIconPx <= 26) ? 0 : ((g_shell.deskIconPx >= 44) ? 2 : 1);

    putInt(L"Taskbar", L"CenteredTaskbar", g_shell.centeredTaskbar ? 1 : 0);
    putInt(L"Taskbar", L"OledTheme", g_shell.oledTheme ? 1 : 0);
    putInt(L"Taskbar", L"CompactTaskbar", g_shell.compactTaskbar ? 1 : 0);
    putInt(L"Taskbar", L"ShowStatsPill", g_shell.showStatsPill ? 1 : 0);
    putInt(L"Desktop", L"IconSize", g_shell.deskIconSizeMode);

    putInt(L"Customize", L"ThemePreset", g_shell.themePreset);
    putInt(L"Customize", L"AccentColor", static_cast<int>(g_shell.accentColor));
    putInt(L"Customize", L"CustomBgEnabled", g_shell.customBgEnabled ? 1 : 0);
    putInt(L"Customize", L"CustomBgColor", static_cast<int>(g_shell.customBgColor));
    putInt(L"Customize", L"TaskbarHeight", g_shell.taskbarHeightCustom);
    putInt(L"Customize", L"TaskbarIconSize", g_shell.taskbarIconSize);
    putInt(L"Customize", L"TaskbarIconGap", g_shell.taskbarIconGap);
    putInt(L"Customize", L"TrayIconSize", g_shell.trayIconSize);
    putInt(L"Customize", L"TrayIconGap", g_shell.trayIconGap);
    putInt(L"Customize", L"TaskbarAlpha", g_shell.taskbarAlpha);
    putInt(L"Customize", L"DeskIconPx", g_shell.deskIconPx);
    putInt(L"Customize", L"DeskGapX", g_shell.deskGapX);
    putInt(L"Customize", L"DeskGapY", g_shell.deskGapY);
    putInt(L"Customize", L"FontSizePx", g_shell.fontSizePx);
    putInt(L"Customize", L"UltraLiteMode", g_shell.ultraLiteMode ? 1 : 0);
    putInt(L"Customize", L"TaskbarOnTop", g_shell.taskbarOnTop ? 1 : 0);
    putInt(L"Customize", L"Clock12Hour", g_shell.clock12Hour ? 1 : 0);
    putInt(L"Customize", L"ClockShowSeconds", g_shell.clockShowSeconds ? 1 : 0);
    putInt(L"Desktop", L"ShowDesktopIcons", g_shell.showDesktopIcons ? 1 : 0);
    putInt(L"Customize", L"IndicatorStyle", g_shell.indicatorStyle);
}

void ResetShellCustomizationsToDefaults() {
    g_shell.themePreset = 0;
    g_shell.oledTheme = false;
    g_shell.accentColor = RGB(0, 198, 248);
    g_shell.customBgEnabled = false;
    g_shell.customBgColor = RGB(16, 20, 28);
    g_shell.centeredTaskbar = false;
    g_shell.compactTaskbar = false;
    g_shell.showStatsPill = false;
    g_shell.taskbarHeightCustom = 44;
    g_shell.taskbarIconSize = 26;
    g_shell.taskbarIconGap = 1;
    g_shell.trayIconSize = 16;
    g_shell.trayIconGap = 4;
    g_shell.taskbarAlpha = TASKBAR_ALPHA;
    g_shell.deskIconPx = 32;
    g_shell.deskIconSizeMode = 1;
    g_shell.deskGapX = 12;
    g_shell.deskGapY = 12;
    g_shell.fontSizePx = 12;
    g_shell.ultraLiteMode = false;
    g_shell.taskbarOnTop = false;
    g_shell.clock12Hour = false;
    g_shell.clockShowSeconds = false;
    g_shell.showDesktopIcons = true;
    g_shell.indicatorStyle = 0;
    SaveShellCustomizationsToIni();
    ApplyShellAppearanceLive(true);
}

void ApplyShellAppearanceLive(bool refreshDesktop) {
    RebuildShellThemeBrushes();
    RebuildShellFonts();
    g_shell.taskbarHeight = ComputeTaskbarHeight();
    if (g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
        FreeTaskbarBackBuffer();
        SetLayeredWindowAttributes(g_shell.hwndBar, 0, static_cast<BYTE>(std::clamp<int>(g_shell.taskbarAlpha, 165, 255)), LWA_ALPHA);
        RegisterTaskbarAppBar();
        SyncTaskbarRefreshTimer();
        UpdateTrayStrings(false);
        RebuildTaskbarSlots(true);
        RedrawWindow(g_shell.hwndBar, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    }
    if (refreshDesktop && g_shell.hwndDesktop && IsWindow(g_shell.hwndDesktop)) {
        LoadWallpaperAndDesktopIcons();
    }
    if (g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) InvalidateRect(g_shell.hwndStartPopup, nullptr, FALSE);
    if (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) InvalidateRect(g_shell.hwndVolPopup, nullptr, FALSE);
    if (g_shell.hwndCalPopup && IsWindowVisible(g_shell.hwndCalPopup)) InvalidateRect(g_shell.hwndCalPopup, nullptr, FALSE);
}

// ==============================================================================
// Desktop Wallpaper & Desktop Icons Host (HWND_BOTTOM)
// ==============================================================================
void FreeDesktopWallpaperCache() {
    if (g_shell.deskWallDC) {
        if (g_shell.deskWallOld) SelectObject(g_shell.deskWallDC, g_shell.deskWallOld);
        DeleteDC(g_shell.deskWallDC);
        g_shell.deskWallDC = nullptr;
        g_shell.deskWallOld = nullptr;
    }
    if (g_shell.deskWallBmp) { DeleteObject(g_shell.deskWallBmp); g_shell.deskWallBmp = nullptr; }
    g_shell.deskWallW = g_shell.deskWallH = 0;
}

void BuildDesktopWallpaperCache(int w, int h, bool forceReload) {
    if (w <= 0 || h <= 0) return;
    wchar_t wpPath[MAX_PATH]{};
    std::wstring pathStr;
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, wpPath, 0) && wpPath[0] && fs::exists(wpPath)) {
        pathStr = wpPath;
    }
    if (!forceReload && g_shell.deskWallDC && g_shell.deskWallW == w && g_shell.deskWallH == h && pathStr == g_shell.cachedWallpaperPath) {
        return;
    }

    FreeDesktopWallpaperCache();
    g_shell.cachedWallpaperPath = pathStr;
    if (pathStr.empty()) {
        // Solid color desktop: skip allocating an 8-15 MB full-screen bitmap!
        return;
    }

    Gdiplus::Image img(pathStr.c_str());
    if (img.GetLastStatus() != Gdiplus::Ok || img.GetWidth() == 0 || img.GetHeight() == 0) {
        return;
    }

    HDC screenDC = GetDC(nullptr);
    g_shell.deskWallDC = CreateCompatibleDC(screenDC);
    g_shell.deskWallBmp = CreateCompatibleBitmap(screenDC, w, h);
    g_shell.deskWallOld = SelectObject(g_shell.deskWallDC, g_shell.deskWallBmp);
    g_shell.deskWallW = w;
    g_shell.deskWallH = h;
    ReleaseDC(nullptr, screenDC);

    Gdiplus::Graphics g(g_shell.deskWallDC);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    double iw = static_cast<double>(img.GetWidth());
    double ih = static_cast<double>(img.GetHeight());
    double scale = std::max<double>(static_cast<double>(w) / iw, static_cast<double>(h) / ih);
    int dw = static_cast<int>(iw * scale);
    int dh = static_cast<int>(ih * scale);
    g.DrawImage(&img, (w - dw) / 2, (h - dh) / 2, dw, dh);
}

bool IsRecycleBinNonEmpty() {
    // Query NTFS $Recycle.Bin metadata directly across fixed/removable drives (sub-ms, zero shell cache lag)
    wchar_t drives[512]{};
    DWORD len = GetLogicalDriveStringsW(511, drives);
    if (len > 0 && len < 512) {
        bool queriedAny = false;
        for (const wchar_t* d = drives; *d; d += wcslen(d) + 1) {
            UINT dt = GetDriveTypeW(d);
            if (dt != DRIVE_FIXED && dt != DRIVE_REMOVABLE) continue;
            SHQUERYRBINFO rb{};
            rb.cbSize = sizeof(rb);
            if (SUCCEEDED(SHQueryRecycleBinW(d, &rb))) {
                queriedAny = true;
                if (rb.i64NumItems > 0) return true;
            }
        }
        if (queriedAny) return false;
    }

    SHQUERYRBINFO rb{};
    rb.cbSize = sizeof(rb);
    return SUCCEEDED(SHQueryRecycleBinW(nullptr, &rb)) && rb.i64NumItems > 0;
}

HWND FindOpenRecycleBinWindow() {
    HWND found = nullptr;
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(h)) return TRUE;
        wchar_t cls[64]{};
        if (GetClassNameW(h, cls, 64) <= 0 || _wcsicmp(cls, L"CabinetWClass") != 0) return TRUE;
        wchar_t title[128]{};
        if (InternalGetWindowText(h, title, 128) > 0 && _wcsicmp(title, L"Recycle Bin") == 0) {
            *reinterpret_cast<HWND*>(lp) = h;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}

void OpenRecycleBinFolder() {
    if (HWND existing = FindOpenRecycleBinWindow()) {
        ActivateWindowCleanly(existing);
        return;
    }

    AllowSetForegroundWindow(ASFW_ANY);
    bool weOwnShell = (g_shell.hwndTrayHost != nullptr) || (FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr);
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.hwnd = g_shell.hwndBar;
    sei.lpVerb = L"open";
    sei.lpFile = L"explorer.exe";
    sei.lpParameters = L"/separate,::{645FF040-5081-101B-9F08-00AA002F954E}";
    sei.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&sei);
    HANDLE hSpawnedProc = sei.hProcess;

    // Watch for the Recycle Bin window, foreground it, and when closed terminate the spawned explorer.exe (only in full shell mode)
    HWND targetBar = g_shell.hwndBar;
    std::thread([targetBar, hSpawnedProc, weOwnShell]() {
        HWND rb = nullptr;
        DWORD rbPid = 0;
        for (int attempt = 0; attempt < 25; ++attempt) {
            Sleep(60);
            rb = FindOpenRecycleBinWindow();
            if (rb && IsWindow(rb)) {
                GetWindowThreadProcessId(rb, &rbPid);
                if (targetBar && IsWindow(targetBar)) {
                    PostMessageW(targetBar, WM_SHELLBAI_ACTIVATE_HWND, 0, reinterpret_cast<LPARAM>(rb));
                }
                break;
            }
        }
        if (weOwnShell && rb && IsWindow(rb)) {
            while (IsWindow(rb) && IsWindowVisible(rb) && (!targetBar || IsWindow(targetBar))) {
                Sleep(250);
            }
            if (rbPid != 0 && (!targetBar || IsWindow(targetBar))) {
                // Only terminate the temporary explorer.exe if no other visible Explorer folder belongs to it
                struct PidWinCheck { DWORD pid; bool hasOther; } check{rbPid, false};
                EnumWindows([](HWND h, LPARAM lp) -> BOOL {
                    if (!IsWindowVisible(h)) return TRUE;
                    auto* c = reinterpret_cast<PidWinCheck*>(lp);
                    DWORD p = 0;
                    GetWindowThreadProcessId(h, &p);
                    if (p == c->pid) {
                        wchar_t cls[64]{};
                        if (GetClassNameW(h, cls, 64) > 0 && _wcsicmp(cls, L"CabinetWClass") == 0) {
                            c->hasOther = true;
                            return FALSE;
                        }
                    }
                    return TRUE;
                }, reinterpret_cast<LPARAM>(&check));
                if (!check.hasOther) {
                    if (HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, rbPid)) {
                        TerminateProcess(h, 0);
                        CloseHandle(h);
                    }
                }
            }
        }
        if (hSpawnedProc) CloseHandle(hSpawnedProc);
    }).detach();
}

HICON ExtractStockIconHD(SHSTOCKICONID siid) {
    SHSTOCKICONINFO sii{};
    sii.cbSize = sizeof(sii);
    if (SUCCEEDED(SHGetStockIconInfo(siid, SHGSI_SYSICONINDEX, &sii))) {
        IImageList* pImgList = nullptr;
        if (SUCCEEDED(SHGetImageList(SHIL_JUMBO, IID_PPV_ARGS(&pImgList))) && pImgList) {
            HICON ic = nullptr;
            pImgList->GetIcon(sii.iSysImageIndex, ILD_TRANSPARENT, &ic);
            pImgList->Release();
            if (ic) return ic;
        }
        if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&pImgList))) && pImgList) {
            HICON ic = nullptr;
            pImgList->GetIcon(sii.iSysImageIndex, ILD_TRANSPARENT, &ic);
            pImgList->Release();
            if (ic) return ic;
        }
    }
    SHSTOCKICONINFO fallback{};
    fallback.cbSize = sizeof(fallback);
    if (SUCCEEDED(SHGetStockIconInfo(siid, SHGSI_ICON | SHGSI_LARGEICON, &fallback))) {
        return fallback.hIcon;
    }
    return nullptr;
}

Gdiplus::Bitmap* GetCachedDeskCrispIcon(HICON hIcon, int targetPx) {
    if (!hIcon || targetPx <= 0) return nullptr;
    auto it = g_shell.deskCrispIconCache.find(hIcon);
    if (it != g_shell.deskCrispIconCache.end() && it->second && static_cast<int>(it->second->GetWidth()) == targetPx) {
        return it->second.get();
    }
    auto bmp = CreateCrispScaledBitmapFromIcon(hIcon, targetPx);
    Gdiplus::Bitmap* raw = bmp.get();
    if (bmp) g_shell.deskCrispIconCache[hIcon] = std::move(bmp);
    return raw;
}

void ClearDesktopItems() {
    g_shell.deskCrispIconCache.clear();
    for (auto& d : g_shell.desktopItems) if (d.hIcon) DestroyIcon(d.hIcon);
    g_shell.desktopItems.clear();
}

void RefreshRecycleBinIconOnly() {
    if (!g_shell.showRecycleBin || g_shell.desktopItems.empty()) return;
    bool nowFull = IsRecycleBinNonEmpty();
    if (nowFull == g_shell.recycleBinWasFull) return;
    g_shell.recycleBinWasFull = nowFull;
    if (g_shell.showDesktopIcons) for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
        auto& d = g_shell.desktopItems[i];
        if (!d.isRecycleBin) continue;
        if (d.hIcon) {
            g_shell.deskCrispIconCache.erase(d.hIcon);
            DestroyIcon(d.hIcon);
            d.hIcon = nullptr;
        }
        d.hIcon = ExtractStockIconHD(nowFull ? SIID_RECYCLERFULL : SIID_RECYCLER);
        if (g_shell.hwndDesktop) {
            RECT r = d.rc; InflateRect(&r, 3, 3);
            InvalidateRect(g_shell.hwndDesktop, &r, FALSE);
        }
        break;
    }
}

void LoadWallpaperAndDesktopIcons() {
    if (!g_shell.hwndDesktop || !IsWindow(g_shell.hwndDesktop)) {
        FreeDesktopWallpaperCache();
        ClearDesktopItems();
        return;
    }
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = std::max<int>(100, GetSystemMetrics(SM_CYSCREEN) - g_shell.taskbarHeight);
    BuildDesktopWallpaperCache(sw, sh, true);

    ClearDesktopItems();
    const KNOWNFOLDERID dirs[] = {FOLDERID_Desktop, FOLDERID_PublicDesktop};
    for (const auto& fid : dirs) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) {
            std::error_code ec;
            for (auto it = fs::directory_iterator(p, fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::directory_iterator(); it.increment(ec)) {
                DWORD attrs = GetFileAttributesW(it->path().c_str());
                if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) continue;
                std::wstring full = it->path().wstring();
                std::wstring name = it->path().filename().wstring();
                if (ToLower(it->path().extension().wstring()) == L".lnk") name = it->path().stem().wstring();
                SHFILEINFOW sfi{};
                HICON ic = nullptr;
                if (SHGetFileInfoW(full.c_str(), attrs, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX)) {
                    IImageList* pImgList = nullptr;
                    if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&pImgList))) && pImgList) {
                        pImgList->GetIcon(sfi.iIcon, ILD_TRANSPARENT, &ic);
                        pImgList->Release();
                    }
                }
                if (!ic && SHGetFileInfoW(full.c_str(), attrs, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) ic = sfi.hIcon;
                g_shell.desktopItems.push_back(DesktopEntry{name, full, (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0, ic, {}});
            }
            CoTaskMemFree(p);
        }
    }
    std::sort(g_shell.desktopItems.begin(), g_shell.desktopItems.end(), [](const DesktopEntry& a, const DesktopEntry& b) {
        if (a.isDir != b.isDir) return a.isDir > b.isDir;
        return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
    });

    if (g_shell.showRecycleBin) {
        bool isFull = IsRecycleBinNonEmpty();
        g_shell.recycleBinWasFull = isFull;
        DesktopEntry rb{};
        rb.name = L"Recycle Bin";
        rb.path = L"shell:RecycleBinFolder";
        rb.isDir = false;
        rb.hIcon = ExtractStockIconHD(isFull ? SIID_RECYCLERFULL : SIID_RECYCLER);
        rb.isRecycleBin = true;
        g_shell.desktopItems.insert(g_shell.desktopItems.begin(), std::move(rb));
    }
    g_shell.deskSelectedSet.clear();

    int screenW = GetSystemMetrics(SM_CXSCREEN) - 24;
    int screenH = GetSystemMetrics(SM_CYSCREEN) - g_shell.taskbarHeight - 16;
    int cellW = 88, cellH = 88, dummyIc = 32;
    GetDesktopCellMetrics(cellW, cellH, dummyIc);
    int tileW = std::max<int>(56, cellW - g_shell.deskGapX);
    int tileH = std::max<int>(56, cellH - g_shell.deskGapY);
    int maxCols = std::max<int>(1, screenW / cellW);
    int maxRows = std::max<int>(1, screenH / cellH);

    std::vector<bool> occupied(static_cast<size_t>(maxCols) * static_cast<size_t>(maxRows), false);
    std::vector<bool> placed(g_shell.desktopItems.size(), false);

    for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
        auto& d = g_shell.desktopItems[i];
        std::wstring key = d.isRecycleBin ? std::wstring(L"__RecycleBin__") : fs::path(d.path).filename().wstring();
        wchar_t posBuf[64]{};
        if (GetPrivateProfileStringW(L"DesktopPositions", key.c_str(), L"", posBuf, 64, g_shell.iniPath.c_str()) > 0) {
            int c = -1, r = -1;
            if (swscanf_s(posBuf, L"%d,%d", &c, &r) == 2 && c >= 0 && r >= 0) {
                c = std::clamp<int>(c, 0, maxCols - 1);
                r = std::clamp<int>(r, 0, maxRows - 1);
                size_t cellIdx = static_cast<size_t>(c) * static_cast<size_t>(maxRows) + static_cast<size_t>(r);
                if (!occupied[cellIdx]) {
                    occupied[cellIdx] = true;
                    placed[i] = true;
                    d.gridCol = c;
                    d.gridRow = r;
                    int x = 14 + c * cellW;
                    int y = 14 + r * cellH;
                    d.rc = {x, y, x + tileW, y + tileH};
                }
            }
        }
    }

    int nextCol = 0, nextRow = 0;
    for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
        if (placed[i]) continue;
        while (nextCol < maxCols) {
            size_t cellIdx = static_cast<size_t>(nextCol) * static_cast<size_t>(maxRows) + static_cast<size_t>(nextRow);
            if (!occupied[cellIdx]) {
                occupied[cellIdx] = true;
                break;
            }
            if (++nextRow >= maxRows) { nextRow = 0; ++nextCol; }
        }
        int c = std::min<int>(nextCol, maxCols - 1);
        int r = std::min<int>(nextRow, maxRows - 1);
        auto& d = g_shell.desktopItems[i];
        d.gridCol = c;
        d.gridRow = r;
        int x = 14 + c * cellW;
        int y = 14 + r * cellH;
        d.rc = {x, y, x + tileW, y + tileH};
        if (++nextRow >= maxRows) { nextRow = 0; ++nextCol; }
    }
    if (g_shell.hwndDesktop) InvalidateRect(g_shell.hwndDesktop, nullptr, FALSE);
}


void OpenNativeWallpaperPicker(HWND owner) {
    wchar_t fileBuf[MAX_PATH]{};
    std::wstring initDir = GetUserProfileDir() + L"\\Pictures";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Images (*.jpg;*.jpeg;*.png;*.bmp)\0*.jpg;*.jpeg;*.png;*.bmp\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = fs::exists(initDir) ? initDir.c_str() : nullptr;
    ofn.lpstrTitle = L"Choose Desktop Wallpaper - ShellBai";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn) && fileBuf[0]) {
        SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, fileBuf, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        LoadWallpaperAndDesktopIcons();
    }
}

void OpenNativeDisplaySettingsDialog(HWND owner) {
    struct DispMode { DWORD w; DWORD h; DWORD hz; std::wstring label; };
    struct DispDlgData {
        std::vector<DispMode> modes;
        HWND hCombo = nullptr;
        HBRUSH hBg = nullptr;
        HBRUSH hEdit = nullptr;
    } data;

    DEVMODEW cur{}; cur.dmSize = sizeof(cur);
    EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &cur);

    DEVMODEW dm{}; dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i) {
        if (dm.dmBitsPerPel < 32 || dm.dmPelsWidth < 800 || dm.dmPelsHeight < 600) continue;
        bool dup = false;
        for (const auto& m : data.modes) {
            if (m.w == dm.dmPelsWidth && m.h == dm.dmPelsHeight && m.hz == dm.dmDisplayFrequency) { dup = true; break; }
        }
        if (!dup) {
            wchar_t lbl[64]{};
            swprintf_s(lbl, L"%u x %u  @ %u Hz", dm.dmPelsWidth, dm.dmPelsHeight, dm.dmDisplayFrequency);
            data.modes.push_back(DispMode{dm.dmPelsWidth, dm.dmPelsHeight, dm.dmDisplayFrequency, lbl});
        }
    }
    std::sort(data.modes.begin(), data.modes.end(), [](const DispMode& a, const DispMode& b) {
        if (a.w != b.w) return a.w > b.w;
        if (a.h != b.h) return a.h > b.h;
        return a.hz > b.hz;
    });

    data.hBg = CreateSolidBrush(RGB(20, 24, 32));
    data.hEdit = CreateSolidBrush(RGB(32, 38, 50));

    const wchar_t* cls = L"ShellBaiDisplaySettingsDlg";
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = data.hBg;
    wc.lpszClassName = cls;
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<DispDlgData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_CREATE) {
            ApplyDarkPopupStyle(hwnd);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
            return 0;
        }
        if (msg == WM_CTLCOLORLISTBOX || msg == WM_CTLCOLOREDIT) {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(236, 242, 248)); SetBkColor(hdc, RGB(32, 38, 50));
            return reinterpret_cast<LRESULT>(d ? d->hEdit : GetStockObject(BLACK_BRUSH));
        }
        if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN) {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(236, 242, 248)); SetBkColor(hdc, RGB(20, 24, 32));
            return reinterpret_cast<LRESULT>(d ? d->hBg : GetStockObject(BLACK_BRUSH));
        }
        if (msg == WM_COMMAND && d) {
            int id = LOWORD(wp);
            if (id == IDOK) {
                int sel = static_cast<int>(SendMessageW(d->hCombo, CB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < d->modes.size()) {
                    const auto& m = d->modes[static_cast<size_t>(sel)];
                    DEVMODEW target{}; target.dmSize = sizeof(target);
                    target.dmPelsWidth = m.w; target.dmPelsHeight = m.h; target.dmDisplayFrequency = m.hz;
                    target.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
                    if (ChangeDisplaySettingsW(&target, CDS_UPDATEREGISTRY) == DISP_CHANGE_SUCCESSFUL) {
                        RegisterTaskbarAppBar();
                        LoadWallpaperAndDesktopIcons();
                    }
                }
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == 7101) { LaunchControlApplet(L"desk.cpl,,0"); return 0; }
            if (id == 7102) { LaunchControlApplet(L"desk.cpl,,1"); return 0; }
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        }
        if (msg == WM_CLOSE) { DestroyWindow(hwnd); return 0; }
        return DefWindowProcW(hwnd, msg, wp, lp);
    };
    RegisterClassExW(&wc);

    int sx = (GetSystemMetrics(SM_CXSCREEN) - 360) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - 186) / 2;
    HWND dlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, cls, L"Display Settings - ShellBai",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, sx, sy, 360, 186, owner, nullptr, wc.hInstance, &data);
    if (dlg) {
        HWND lbl = CreateWindowExW(0, L"STATIC", L"Resolution & Refresh Rate:", WS_CHILD | WS_VISIBLE, 14, 14, 320, 20, dlg, nullptr, wc.hInstance, nullptr);
        data.hCombo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, 14, 38, 316, 220, dlg, nullptr, wc.hInstance, nullptr);
        int curIdx = 0;
        for (size_t i = 0; i < data.modes.size(); ++i) {
            SendMessageW(data.hCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(data.modes[i].label.c_str()));
            if (data.modes[i].w == cur.dmPelsWidth && data.modes[i].h == cur.dmPelsHeight && data.modes[i].hz == cur.dmDisplayFrequency) curIdx = static_cast<int>(i);
        }
        if (!data.modes.empty()) SendMessageW(data.hCombo, CB_SETCURSEL, curIdx, 0);

        HWND bIcons = CreateWindowExW(0, L"BUTTON", L"Desktop Icons", WS_CHILD | WS_VISIBLE, 14, 74, 110, 26, dlg, ToMenuId(7101), wc.hInstance, nullptr);
        HWND bSaver = CreateWindowExW(0, L"BUTTON", L"Screen Saver", WS_CHILD | WS_VISIBLE, 130, 74, 100, 26, dlg, ToMenuId(7102), wc.hInstance, nullptr);
        HWND bOk = CreateWindowExW(0, L"BUTTON", L"Apply", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 166, 114, 78, 28, dlg, ToMenuId(IDOK), wc.hInstance, nullptr);
        HWND bCancel = CreateWindowExW(0, L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE, 252, 114, 78, 28, dlg, ToMenuId(IDCANCEL), wc.hInstance, nullptr);
        for (HWND c : {lbl, data.hCombo, bIcons, bSaver, bOk, bCancel}) {
            SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
        }

        MSG m{};
        while (IsWindow(dlg) && GetMessageW(&m, nullptr, 0, 0)) {
            if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { DestroyWindow(dlg); continue; }
            TranslateMessage(&m); DispatchMessageW(&m);
        }
    }
    DeleteObject(data.hBg);
    DeleteObject(data.hEdit);
    TrimProcessWorkingSet();
}

struct SnipOverlayState {
    HWND hwnd = nullptr;
    HBITMAP hFullBmp = nullptr;
    HBITMAP hDimBmp = nullptr;
    int vx = 0, vy = 0, vw = 0, vh = 0;
    bool dragging = false;
    POINT startPt{};
    POINT curPt{};
};

SnipOverlayState g_snip;

void CleanupSnipOverlay() {
    if (g_snip.hwnd && IsWindow(g_snip.hwnd)) DestroyWindow(g_snip.hwnd);
    g_snip.hwnd = nullptr;
    if (g_snip.hFullBmp) { DeleteObject(g_snip.hFullBmp); g_snip.hFullBmp = nullptr; }
    if (g_snip.hDimBmp) { DeleteObject(g_snip.hDimBmp); g_snip.hDimBmp = nullptr; }
    g_snip.dragging = false;
    TrimProcessWorkingSet();
}

void CopySnipRectToClipboard(const RECT& sel) {
    int sw = sel.right - sel.left;
    int sh = sel.bottom - sel.top;
    if (sw < 4 || sh < 4 || !g_snip.hFullBmp) return;

    HDC screenDC = GetDC(nullptr);
    HDC srcDC = CreateCompatibleDC(screenDC);
    HDC dstDC = CreateCompatibleDC(screenDC);
    HBITMAP hCrop = CreateCompatibleBitmap(screenDC, sw, sh);
    HGDIOBJ oldSrc = SelectObject(srcDC, g_snip.hFullBmp);
    HGDIOBJ oldDst = SelectObject(dstDC, hCrop);
    BitBlt(dstDC, 0, 0, sw, sh, srcDC, sel.left, sel.top, SRCCOPY);
    SelectObject(srcDC, oldSrc);
    SelectObject(dstDC, oldDst);

    DWORD stride = static_cast<DWORD>((sw * 3 + 3) & ~3);
    DWORD imgBytes = stride * static_cast<DWORD>(sh);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + imgBytes);
    if (hMem) {
        if (BYTE* ptr = static_cast<BYTE*>(GlobalLock(hMem))) {
            auto* bih = reinterpret_cast<BITMAPINFOHEADER*>(ptr);
            ZeroMemory(bih, sizeof(BITMAPINFOHEADER));
            bih->biSize = sizeof(BITMAPINFOHEADER);
            bih->biWidth = sw;
            bih->biHeight = sh;
            bih->biPlanes = 1;
            bih->biBitCount = 24;
            bih->biCompression = BI_RGB;
            bih->biSizeImage = imgBytes;

            BITMAPINFO bi{};
            bi.bmiHeader = *bih;
            GetDIBits(dstDC, hCrop, 0, static_cast<UINT>(sh), ptr + sizeof(BITMAPINFOHEADER), &bi, DIB_RGB_COLORS);
            GlobalUnlock(hMem);

            if (OpenClipboard(g_shell.hwndBar)) {
                g_shell.ignoreNextClipboard = true;
                EmptyClipboard();
                SetClipboardData(CF_DIB, hMem);
                CloseClipboard();
                hMem = nullptr;
            }
        }
        if (hMem) GlobalFree(hMem);
    }

    DeleteObject(hCrop);
    DeleteDC(dstDC);
    DeleteDC(srcDC);
    ReleaseDC(nullptr, screenDC);
}

LRESULT CALLBACK SnipOverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, g_snip.vw, g_snip.vh);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);

            HDC src = CreateCompatibleDC(hdc);
            HGDIOBJ oldSrc = SelectObject(src, g_snip.hDimBmp);
            BitBlt(mem, 0, 0, g_snip.vw, g_snip.vh, src, 0, 0, SRCCOPY);

            if (g_snip.dragging) {
                RECT sel{
                    std::min<LONG>(g_snip.startPt.x, g_snip.curPt.x),
                    std::min<LONG>(g_snip.startPt.y, g_snip.curPt.y),
                    std::max<LONG>(g_snip.startPt.x, g_snip.curPt.x),
                    std::max<LONG>(g_snip.startPt.y, g_snip.curPt.y)
                };
                int sw = sel.right - sel.left, sh = sel.bottom - sel.top;
                if (sw > 0 && sh > 0) {
                    SelectObject(src, g_snip.hFullBmp);
                    BitBlt(mem, sel.left, sel.top, sw, sh, src, sel.left, sel.top, SRCCOPY);

                    HPEN pen = CreatePen(PS_SOLID, 2, ShellAccentColor());
                    HGDIOBJ op = SelectObject(mem, pen);
                    HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
                    Rectangle(mem, sel.left, sel.top, sel.right, sel.bottom);
                    SelectObject(mem, ob); SelectObject(mem, op);
                    DeleteObject(pen);

                    wchar_t dimBuf[48]{};
                    swprintf_s(dimBuf, L"%d x %d", sw, sh);
                    RECT tagRc{sel.left, std::max<LONG>(4L, sel.top - 24L), sel.left + 84L, std::max<LONG>(26L, sel.top - 2L)};
                    if (g_shell.hPopupBg) FillRect(mem, &tagRc, g_shell.hPopupBg);
                    SetBkMode(mem, TRANSPARENT);
                    SelectObject(mem, g_shell.hSmallFont);
                    SetTextColor(mem, ShellAccentColor());
                    DrawTextW(mem, dimBuf, -1, &tagRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }
            } else {
                RECT hintRc{(g_snip.vw - 290) / 2, 18, (g_snip.vw + 290) / 2, 46};
                HBRUSH hb = CreateSolidBrush(ShellPopupBgColor());
                HPEN hp = CreatePen(PS_SOLID, 1, ShellAccentColor());
                HGDIOBJ ob = SelectObject(mem, hb), op = SelectObject(mem, hp);
                RoundRect(mem, hintRc.left, hintRc.top, hintRc.right, hintRc.bottom, 10, 10);
                SelectObject(mem, ob); SelectObject(mem, op);
                DeleteObject(hb); DeleteObject(hp);
                SetBkMode(mem, TRANSPARENT);
                SelectObject(mem, g_shell.hSmallFont);
                SetTextColor(mem, RGB(236, 242, 248));
                DrawTextW(mem, L"Drag to snip to clipboard  |  Esc / Right-click to cancel", -1, &hintRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }

            SelectObject(src, oldSrc);
            DeleteDC(src);
            BitBlt(hdc, 0, 0, g_snip.vw, g_snip.vh, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
            g_snip.dragging = true;
            g_snip.startPt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            g_snip.curPt = g_snip.startPt;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEMOVE:
            if (g_snip.dragging) {
                g_snip.curPt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_snip.dragging) {
                ReleaseCapture();
                g_snip.dragging = false;
                LONG endX = static_cast<LONG>(GET_X_LPARAM(lp));
                LONG endY = static_cast<LONG>(GET_Y_LPARAM(lp));
                RECT sel{
                    std::min<LONG>(g_snip.startPt.x, endX),
                    std::min<LONG>(g_snip.startPt.y, endY),
                    std::max<LONG>(g_snip.startPt.x, endX),
                    std::max<LONG>(g_snip.startPt.y, endY)
                };
                ShowWindow(hwnd, SW_HIDE);
                CopySnipRectToClipboard(sel);
                CleanupSnipOverlay();
            }
            return 0;
        case WM_RBUTTONUP:
            if (g_snip.dragging) ReleaseCapture();
            CleanupSnipOverlay();
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                if (g_snip.dragging) ReleaseCapture();
                CleanupSnipOverlay();
                return 0;
            }
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void StartRegionSnipper() {
    if (g_snip.hwnd && IsWindow(g_snip.hwnd)) { CleanupSnipOverlay(); return; }
    CloseAllPopups();

    g_snip.vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_snip.vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    g_snip.vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    g_snip.vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (g_snip.vw <= 0 || g_snip.vh <= 0) return;

    HDC screenDC = GetDC(nullptr);
    HDC fullDC = CreateCompatibleDC(screenDC);
    HDC dimDC = CreateCompatibleDC(screenDC);
    g_snip.hFullBmp = CreateCompatibleBitmap(screenDC, g_snip.vw, g_snip.vh);
    g_snip.hDimBmp = CreateCompatibleBitmap(screenDC, g_snip.vw, g_snip.vh);
    HGDIOBJ o1 = SelectObject(fullDC, g_snip.hFullBmp);
    HGDIOBJ o2 = SelectObject(dimDC, g_snip.hDimBmp);

    BitBlt(fullDC, 0, 0, g_snip.vw, g_snip.vh, screenDC, g_snip.vx, g_snip.vy, SRCCOPY);
    BitBlt(dimDC, 0, 0, g_snip.vw, g_snip.vh, fullDC, 0, 0, SRCCOPY);
    {
        Gdiplus::Graphics g(dimDC);
        Gdiplus::SolidBrush shade(Gdiplus::Color(115, 8, 12, 20));
        g.FillRectangle(&shade, 0, 0, g_snip.vw, g_snip.vh);
    }

    SelectObject(fullDC, o1);
    SelectObject(dimDC, o2);
    DeleteDC(fullDC);
    DeleteDC(dimDC);
    ReleaseDC(nullptr, screenDC);

    static bool regSnip = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regSnip) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = SnipOverlayProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        wc.lpszClassName = L"ShellBaiSnipOverlay";
        RegisterClassExW(&wc);
        regSnip = true;
    }

    g_snip.dragging = false;
    g_snip.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiSnipOverlay", L"",
        WS_POPUP | WS_VISIBLE, g_snip.vx, g_snip.vy, g_snip.vw, g_snip.vh, nullptr, nullptr, hInst, nullptr);
    if (g_snip.hwnd) {
        SetForegroundWindow(g_snip.hwnd);
        SetFocus(g_snip.hwnd);
    }
}

bool GetPngEncoderClsid(CLSID& outClsid) {
    UINT num = 0, size = 0;
    if (Gdiplus::GetImageEncodersSize(&num, &size) != Gdiplus::Ok || size == 0) return false;
    std::vector<BYTE> buf(size);
    auto* codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    if (Gdiplus::GetImageEncoders(num, size, codecs) != Gdiplus::Ok) return false;
    for (UINT i = 0; i < num; ++i) {
        if (codecs[i].MimeType && wcscmp(codecs[i].MimeType, L"image/png") == 0) {
            outClsid = codecs[i].Clsid;
            return true;
        }
    }
    return false;
}

LRESULT CALLBACK ToastWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        if (g_shell.hPopupBg) FillRect(hdc, &rc, g_shell.hPopupBg);
        HGDIOBJ op = g_shell.hAccentPen ? SelectObject(hdc, g_shell.hAccentPen) : nullptr;
        HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 0, 0, rc.right, rc.bottom);
        SelectObject(hdc, ob);
        if (op) SelectObject(hdc, op);

        SetBkMode(hdc, TRANSPARENT);
        if (!g_shell.toastTitle.empty()) {
            SelectObject(hdc, g_shell.hBoldFont);
            SetTextColor(hdc, ShellAccentColor());
            RECT tRc{12, 8, rc.right - 12, 26};
            DrawTextW(hdc, g_shell.toastTitle.c_str(), -1, &tRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(hdc, g_shell.hSmallFont);
            SetTextColor(hdc, RGB(230, 238, 248));
            RECT bRc{12, 26, rc.right - 12, rc.bottom - 8};
            DrawTextW(hdc, g_shell.toastText.c_str(), -1, &bRc, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
        } else {
            SelectObject(hdc, g_shell.hSmallFont);
            SetTextColor(hdc, RGB(236, 242, 248));
            RECT cRc{10, 0, rc.right - 10, rc.bottom};
            DrawTextW(hdc, g_shell.toastText.c_str(), -1, &cRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowBriefToast(const std::wstring& message, const std::wstring& title) {
    if (!g_shell.hwndBar || message.empty()) return;
    g_shell.toastTitle = title;
    g_shell.toastText = message;
    if (!g_shell.hwndToast) {
        static bool regToast = false;
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        if (!regToast) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ToastWndProc; wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ShellBaiToastWnd";
            RegisterClassExW(&wc);
            regToast = true;
        }
        g_shell.hwndToast = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
            L"ShellBaiToastWnd", L"", WS_POPUP, 0, 0, 280, 36, g_shell.hwndBar, nullptr, hInst, nullptr);
        if (g_shell.hwndToast) {
            DWORD corner = 2; DwmSetWindowAttribute(g_shell.hwndToast, 33, &corner, sizeof(corner));
        }
    }
    if (g_shell.hwndToast) {
        bool rich = !title.empty();
        int tw = rich ? 310 : 280;
        int th = rich ? 62 : 36;
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        int ty = g_shell.taskbarOnTop ? (g_shell.taskbarHeight + 12) : (sh - g_shell.taskbarHeight - th - 12);
        SetWindowPos(g_shell.hwndToast, HWND_TOPMOST, sw - tw - 14, ty, tw, th, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(g_shell.hwndToast, nullptr, FALSE);
        SetTimer(g_shell.hwndBar, TIMER_TOAST_HIDE_ID, rich ? 3600 : 1600, nullptr);
    }
}

void CaptureFullScreenScreenshot() {
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) return;

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP hBmp = CreateCompatibleBitmap(screenDC, vw, vh);
    HGDIOBJ oldBmp = SelectObject(memDC, hBmp);
    BitBlt(memDC, 0, 0, vw, vh, screenDC, vx, vy, SRCCOPY);
    SelectObject(memDC, oldBmp);

    // 1. Copy 24-bit CF_DIB to clipboard for instant Ctrl+V pasting
    DWORD stride = static_cast<DWORD>((vw * 3 + 3) & ~3);
    DWORD imgBytes = stride * static_cast<DWORD>(vh);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + imgBytes);
    if (hMem) {
        if (BYTE* ptr = static_cast<BYTE*>(GlobalLock(hMem))) {
            auto* bih = reinterpret_cast<BITMAPINFOHEADER*>(ptr);
            ZeroMemory(bih, sizeof(BITMAPINFOHEADER));
            bih->biSize = sizeof(BITMAPINFOHEADER);
            bih->biWidth = vw;
            bih->biHeight = vh;
            bih->biPlanes = 1;
            bih->biBitCount = 24;
            bih->biCompression = BI_RGB;
            bih->biSizeImage = imgBytes;

            BITMAPINFO bi{}; bi.bmiHeader = *bih;
            GetDIBits(memDC, hBmp, 0, static_cast<UINT>(vh), ptr + sizeof(BITMAPINFOHEADER), &bi, DIB_RGB_COLORS);
            GlobalUnlock(hMem);

            if (OpenClipboard(g_shell.hwndBar)) {
                g_shell.ignoreNextClipboard = true;
                EmptyClipboard();
                SetClipboardData(CF_DIB, hMem);
                CloseClipboard();
                hMem = nullptr;
            }
        }
        if (hMem) GlobalFree(hMem);
    }

    // 2. Save lossless PNG to Pictures\Screenshots\Screenshot (N).png
    fs::path shotDir;
    PWSTR picDir = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &picDir)) && picDir) {
        shotDir = fs::path(picDir) / L"Screenshots";
        CoTaskMemFree(picDir);
    } else {
        shotDir = fs::path(GetUserProfileDir()) / L"Pictures" / L"Screenshots";
    }
    std::error_code ec;
    fs::create_directories(shotDir, ec);

    std::wstring fileName = L"Screenshot (1).png";
    fs::path outPath = shotDir / fileName;
    for (int idx = 1; idx < 10000; ++idx) {
        fileName = L"Screenshot (" + std::to_wstring(idx) + L").png";
        outPath = shotDir / fileName;
        if (!fs::exists(outPath)) break;
    }

    bool savedPng = false;
    CLSID pngClsid{};
    if (GetPngEncoderClsid(pngClsid)) {
        std::unique_ptr<Gdiplus::Bitmap> gdipBmp(Gdiplus::Bitmap::FromHBITMAP(hBmp, nullptr));
        if (gdipBmp && gdipBmp->Save(outPath.c_str(), &pngClsid, nullptr) == Gdiplus::Ok) {
            savedPng = true;
        }
    }

    DeleteObject(hBmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
    TrimProcessWorkingSet();

    ShowBriefToast(savedPng ? (L"Saved: " + fileName) : L"Screenshot copied to clipboard");
}

void InvalidateDesktopItem(HWND hwnd, int idx) {
    if (!hwnd || idx < 0 || static_cast<size_t>(idx) >= g_shell.desktopItems.size()) return;
    RECT r = g_shell.desktopItems[static_cast<size_t>(idx)].rc;
    InflateRect(&r, 3, 3);
    InvalidateRect(hwnd, &r, FALSE);
}

void PaintDesktopHost(HWND hwnd, HDC hdc, const RECT& dirty) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    int dx = std::max<int>(0, static_cast<int>(dirty.left));
    int dy = std::max<int>(0, static_cast<int>(dirty.top));
    int dr = std::min<int>(w, static_cast<int>(dirty.right));
    int db = std::min<int>(h, static_cast<int>(dirty.bottom));
    int dw = dr - dx;
    int dh = db - dy;
    if (dw <= 0 || dh <= 0) return;

    BuildDesktopWallpaperCache(w, h, false);

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, dw, dh);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    if (g_shell.deskWallDC) {
        BitBlt(mem, 0, 0, dw, dh, g_shell.deskWallDC, dx, dy, SRCCOPY);
    } else {
        RECT localRc{0, 0, dw, dh};
        COLORREF sysDesk = GetSysColor(COLOR_BACKGROUND);
        HBRUSH bg = CreateSolidBrush(sysDesk ? sysDesk : RGB(14, 24, 42));
        FillRect(mem, &localRc, bg);
        DeleteObject(bg);
    }

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_shell.hSmallFont);

    RECT dirtyNorm{dx, dy, dr, db};
    Gdiplus::Graphics g(mem);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

    for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
        const auto& d = g_shell.desktopItems[i];
        RECT dummyInter{};
        if (!IntersectRect(&dummyInter, &d.rc, &dirtyNorm)) continue;

        int lx = d.rc.left - dx;
        int ly = d.rc.top - dy;
        int lw = d.rc.right - d.rc.left;
        int lh = d.rc.bottom - d.rc.top;

        bool sel = (static_cast<int>(i) == g_shell.selectedDeskIdx) || (g_shell.deskSelectedSet.find(static_cast<int>(i)) != g_shell.deskSelectedSet.end());
        bool hov = (static_cast<int>(i) == g_shell.hoverDeskIdx);
        bool isCut = (!d.isRecycleBin && !g_shell.deskCutPaths.empty() && g_shell.deskCutPaths.find(ToLower(d.path)) != g_shell.deskCutPaths.end());
        if (sel || hov) {
            Gdiplus::GraphicsPath path;
            float r = 8.0f, diam = r * 2.0f;
            float fx = static_cast<float>(lx), fy = static_cast<float>(ly);
            float fw = static_cast<float>(lw), fh = static_cast<float>(lh);
            path.AddArc(fx, fy, diam, diam, 180.0f, 90.0f);
            path.AddArc(fx + fw - diam, fy, diam, diam, 270.0f, 90.0f);
            path.AddArc(fx + fw - diam, fy + fh - diam, diam, diam, 0.0f, 90.0f);
            path.AddArc(fx, fy + fh - diam, diam, diam, 90.0f, 90.0f);
            path.CloseFigure();

            Gdiplus::SolidBrush fill(sel ? GdipAccent(82) : Gdiplus::Color(46, 255, 255, 255));
            Gdiplus::Pen border(sel ? GdipAccent(210) : Gdiplus::Color(108, 255, 255, 255), 1.0f);
            g.FillPath(&fill, &path);
            g.DrawPath(&border, &path);
        }

        int icPx = std::clamp<int>(g_shell.deskIconPx, 20, 64);
        int icX = lx + (lw - icPx) / 2;
        int icY = ly + 7;
        if (d.hIcon) {
            if (Gdiplus::Bitmap* crisp = GetCachedDeskCrispIcon(d.hIcon, icPx)) {
                g.DrawImage(crisp, icX, icY, icPx, icPx);
            } else {
                DrawIconEx(mem, icX, icY, d.hIcon, icPx, icPx, 0, nullptr, DI_NORMAL);
            }
            if (isCut) {
                Gdiplus::SolidBrush dimBr(Gdiplus::Color(115, 16, 20, 28));
                g.FillRectangle(&dimBr, icX, icY, icPx, icPx);
            }
        }

        int txtTop = icY + icPx + 5;
        RECT shadowRc{lx + 3, txtTop + 1, lx + lw - 1, ly + lh - 1};
        SetTextColor(mem, RGB(0, 0, 0));
        DrawTextW(mem, d.name.c_str(), -1, &shadowRc, DT_CENTER | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT txtRc{lx + 2, txtTop, lx + lw - 2, ly + lh - 2};
        SetTextColor(mem, isCut ? RGB(158, 170, 188) : RGB(248, 250, 255));
        DrawTextW(mem, d.name.c_str(), -1, &txtRc, DT_CENTER | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    if (g_shell.deskDragging && g_shell.deskDragIdx >= 0 && static_cast<size_t>(g_shell.deskDragIdx) < g_shell.desktopItems.size()) {
        int moveX = static_cast<int>(g_shell.deskDragCur.x - g_shell.deskDragStart.x);
        int moveY = static_cast<int>(g_shell.deskDragCur.y - g_shell.deskDragStart.y);
        int icPx = std::clamp<int>(g_shell.deskIconPx, 20, 64);
        RECT memBounds{0, 0, dw, dh};

        std::vector<int> dragIndices;
        if (g_shell.deskSelectedSet.size() > 1 && g_shell.deskSelectedSet.count(g_shell.deskDragIdx)) {
            for (int idx : g_shell.deskSelectedSet) dragIndices.push_back(idx);
        } else {
            dragIndices.push_back(g_shell.deskDragIdx);
        }

        Gdiplus::SolidBrush gFill(GdipAccent(84));
        Gdiplus::Pen gBorder(GdipAccent(215), 1.4f);
        for (int idx : dragIndices) {
            if (idx < 0 || static_cast<size_t>(idx) >= g_shell.desktopItems.size()) continue;
            const auto& d = g_shell.desktopItems[static_cast<size_t>(idx)];
            int lw = d.rc.right - d.rc.left;
            int lh = d.rc.bottom - d.rc.top;
            int gx = static_cast<int>(d.rc.left) + moveX - dx;
            int gy = static_cast<int>(d.rc.top) + moveY - dy;
            RECT ghostLocal{gx, gy, gx + lw, gy + lh};
            RECT inter{};
            if (!IntersectRect(&inter, &ghostLocal, &memBounds)) continue;

            Gdiplus::GraphicsPath gp;
            float diam = 14.0f;
            float fx = static_cast<float>(gx), fy = static_cast<float>(gy);
            float fw = static_cast<float>(lw), fh = static_cast<float>(lh);
            gp.AddArc(fx, fy, diam, diam, 180.0f, 90.0f);
            gp.AddArc(fx + fw - diam, fy, diam, diam, 270.0f, 90.0f);
            gp.AddArc(fx + fw - diam, fy + fh - diam, diam, diam, 0.0f, 90.0f);
            gp.AddArc(fx, fy + fh - diam, diam, diam, 90.0f, 90.0f);
            gp.CloseFigure();
            g.FillPath(&gFill, &gp);
            g.DrawPath(&gBorder, &gp);

            if (d.hIcon) {
                if (Gdiplus::Bitmap* crisp = GetCachedDeskCrispIcon(d.hIcon, icPx)) {
                    g.DrawImage(crisp, gx + (lw - icPx) / 2, gy + 7, icPx, icPx);
                } else {
                    DrawIconEx(mem, gx + (lw - icPx) / 2, gy + 7, d.hIcon, icPx, icPx, 0, nullptr, DI_NORMAL);
                }
            }
        }
    }

    if (g_shell.deskMarqueeActive) {
        int mx0 = std::min<int>(static_cast<int>(g_shell.deskMarqueeStart.x), static_cast<int>(g_shell.deskMarqueeCur.x)) - dx;
        int my0 = std::min<int>(static_cast<int>(g_shell.deskMarqueeStart.y), static_cast<int>(g_shell.deskMarqueeCur.y)) - dy;
        int mx1 = std::max<int>(static_cast<int>(g_shell.deskMarqueeStart.x), static_cast<int>(g_shell.deskMarqueeCur.x)) - dx;
        int my1 = std::max<int>(static_cast<int>(g_shell.deskMarqueeStart.y), static_cast<int>(g_shell.deskMarqueeCur.y)) - dy;
        int mw = mx1 - mx0, mh = my1 - my0;
        if (mw > 1 && mh > 1) {
            Gdiplus::SolidBrush mFill(GdipAccent(60));
            Gdiplus::Pen mPen(GdipAccent(210), 1.0f);
            g.FillRectangle(&mFill, mx0, my0, mw, mh);
            g.DrawRectangle(&mPen, mx0, my0, mw, mh);
        }
    }

    BitBlt(hdc, dx, dy, dw, dh, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

std::vector<std::wstring> GetSelectedDesktopPaths() {
    std::vector<std::wstring> out;
    auto addIdx = [&](int idx) {
        if (idx < 0 || static_cast<size_t>(idx) >= g_shell.desktopItems.size()) return;
        const auto& d = g_shell.desktopItems[static_cast<size_t>(idx)];
        if (d.isRecycleBin || d.path.empty()) return;
        for (const auto& ex : out) if (_wcsicmp(ex.c_str(), d.path.c_str()) == 0) return;
        out.push_back(d.path);
    };
    for (int idx : g_shell.deskSelectedSet) addIdx(idx);
    if (out.empty()) addIdx(g_shell.selectedDeskIdx);
    return out;
}

void CopyOrCutDesktopSelected(HWND hwnd, bool isCut) {
    auto paths = GetSelectedDesktopPaths();
    if (paths.empty()) return;
    std::wstring doubleNull;
    for (const auto& p : paths) { doubleNull += p; doubleNull.push_back(L'\0'); }
    doubleNull.push_back(L'\0');

    size_t dropBytes = sizeof(DROPFILES) + doubleNull.size() * sizeof(wchar_t);
    HGLOBAL hDrop = GlobalAlloc(GHND | GMEM_SHARE, dropBytes);
    if (!hDrop) return;
    if (auto* df = static_cast<DROPFILES*>(GlobalLock(hDrop))) {
        df->pFiles = sizeof(DROPFILES); df->fWide = TRUE;
        memcpy(reinterpret_cast<BYTE*>(df) + sizeof(DROPFILES), doubleNull.data(), doubleNull.size() * sizeof(wchar_t));
        GlobalUnlock(hDrop);
    }
    UINT cfEffect = RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
    HGLOBAL hEffect = GlobalAlloc(GHND | GMEM_SHARE, sizeof(DWORD));
    if (hEffect) {
        if (auto* eff = static_cast<DWORD*>(GlobalLock(hEffect))) { *eff = isCut ? DROPEFFECT_MOVE : DROPEFFECT_COPY; GlobalUnlock(hEffect); }
    }
    if (OpenClipboard(hwnd)) {
        EmptyClipboard(); SetClipboardData(CF_HDROP, hDrop);
        if (hEffect) SetClipboardData(cfEffect, hEffect);
        CloseClipboard();
        g_shell.deskCutPaths.clear();
        if (isCut) { for (const auto& p : paths) g_shell.deskCutPaths.insert(ToLower(p)); }
        InvalidateRect(hwnd, nullptr, FALSE);
    } else { GlobalFree(hDrop); if (hEffect) GlobalFree(hEffect); }
}

void PasteIntoDesktopFolder(HWND hwnd) {
    PWSTR desk = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desk)) || !desk) return;
    std::wstring dst = desk;
    CoTaskMemFree(desk);
    if (!OpenClipboard(hwnd)) return;
    HANDLE hDrop = GetClipboardData(CF_HDROP);
    if (!hDrop) { CloseClipboard(); return; }
    UINT cfEffect = RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
    DWORD dropEffect = DROPEFFECT_COPY;
    if (HANDLE hEffect = GetClipboardData(cfEffect)) {
        if (auto* eff = static_cast<const DWORD*>(GlobalLock(hEffect))) { dropEffect = *eff; GlobalUnlock(hEffect); }
    }
    UINT count = DragQueryFileW(static_cast<HDROP>(hDrop), 0xFFFFFFFF, nullptr, 0);
    std::wstring srcList;
    for (UINT i = 0; i < count; ++i) {
        UINT len = DragQueryFileW(static_cast<HDROP>(hDrop), i, nullptr, 0);
        std::wstring f(len, L'\0');
        DragQueryFileW(static_cast<HDROP>(hDrop), i, f.data(), len + 1);
        if (!f.empty()) { srcList += f; srcList.push_back(L'\0'); }
    }
    CloseClipboard();
    if (srcList.empty()) return;
    srcList.push_back(L'\0');
    dst.push_back(L'\0'); dst.push_back(L'\0');
    bool isMove = (dropEffect & DROPEFFECT_MOVE) != 0;
    SHFILEOPSTRUCTW op{}; op.hwnd = hwnd; op.wFunc = isMove ? FO_MOVE : FO_COPY;
    op.pFrom = srcList.c_str(); op.pTo = dst.c_str(); op.fFlags = FOF_ALLOWUNDO;
    if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) {
        if (isMove) g_shell.deskCutPaths.clear();
        LoadWallpaperAndDesktopIcons();
    }
}

void DeleteSelectedDesktopItems(HWND hwnd, bool permanent) {
    auto paths = GetSelectedDesktopPaths();
    if (paths.empty()) return;
    std::wstring doubleNull;
    for (const auto& p : paths) { doubleNull += p; doubleNull.push_back(L'\0'); }
    doubleNull.push_back(L'\0');
    SHFILEOPSTRUCTW op{}; op.hwnd = hwnd; op.wFunc = FO_DELETE; op.pFrom = doubleNull.c_str();
    op.fFlags = permanent ? 0 : FOF_ALLOWUNDO;
    if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) { LoadWallpaperAndDesktopIcons(); RefreshRecycleBinIconOnly(); }
}

void RenameSelectedDesktopItem(HWND hwnd) {
    if (g_shell.selectedDeskIdx < 0 || static_cast<size_t>(g_shell.selectedDeskIdx) >= g_shell.desktopItems.size()) return;
    const auto& d = g_shell.desktopItems[static_cast<size_t>(g_shell.selectedDeskIdx)];
    if (d.isRecycleBin) return;

    fs::path oldP(d.path);
    std::wstring curName = oldP.filename().wstring();
    struct DeskRenData { std::wstring text; bool ok = false; HWND hEdit = nullptr; } rd{curName, false, nullptr};

    const wchar_t* cls = L"ShellBaiDeskRenameDlg";
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = g_shell.hPopupBg; wc.lpszClassName = cls;
    wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        auto* p = reinterpret_cast<DeskRenData*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_CREATE) { ApplyDarkPopupStyle(h); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams)); return 0; }
        if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORBTN) return HandleDarkCtlColor(m, w);
        if (m == WM_COMMAND && p) {
            if (LOWORD(w) == IDOK) {
                int len = GetWindowTextLengthW(p->hEdit);
                p->text.resize(static_cast<size_t>(len));
                if (len > 0) GetWindowTextW(p->hEdit, p->text.data(), len + 1);
                p->ok = true; DestroyWindow(h); return 0;
            }
            if (LOWORD(w) == IDCANCEL) { DestroyWindow(h); return 0; }
        }
        if (m == WM_CLOSE) { DestroyWindow(h); return 0; }
        return DefWindowProcW(h, m, w, l);
    };
    RegisterClassExW(&wc);

    int sx = (GetSystemMetrics(SM_CXSCREEN) - 360) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - 138) / 2;
    HWND dlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, cls, L"Rename Desktop Item",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, sx, sy, 360, 138, hwnd, nullptr, wc.hInstance, &rd);
    if (!dlg) return;

    HWND hLbl = CreateWindowExW(0, L"STATIC", L"New name:", WS_CHILD | WS_VISIBLE, 14, 12, 320, 18, dlg, nullptr, wc.hInstance, nullptr);
    rd.hEdit = CreateWindowExW(0, L"EDIT", curName.c_str(), WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 14, 34, 316, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND hOk = CreateWindowExW(0, L"BUTTON", L"Rename", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 172, 68, 76, 26, dlg, ToMenuId(IDOK), wc.hInstance, nullptr);
    HWND hCan = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 254, 68, 76, 26, dlg, ToMenuId(IDCANCEL), wc.hInstance, nullptr);
    for (HWND c : {hLbl, rd.hEdit, hOk, hCan}) { SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE); SetWindowTheme(c, L"DarkMode_Explorer", nullptr); }

    ForceWindowToForeground(dlg);
    SetFocus(rd.hEdit);
    int selEnd = -1;
    if (!d.isDir) { size_t dot = curName.find_last_of(L'.'); if (dot != std::wstring::npos && dot > 0) selEnd = static_cast<int>(dot); }
    SendMessageW(rd.hEdit, EM_SETSEL, 0, selEnd);

    MSG m{};
    while (IsWindow(dlg) && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN) { SendMessageW(dlg, WM_COMMAND, IDOK, 0); continue; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0); continue; }
        TranslateMessage(&m); DispatchMessageW(&m);
    }
    if (rd.ok && !rd.text.empty() && rd.text != curName) {
        fs::path newP = oldP.parent_path() / rd.text;
        if (MoveFileW(oldP.c_str(), newP.c_str())) LoadWallpaperAndDesktopIcons();
    }
}


void SaveDesktopPositionsToIni() {
    WritePrivateProfileStringW(L"DesktopPositions", nullptr, nullptr, g_shell.iniPath.c_str());
    for (const auto& d : g_shell.desktopItems) {
        std::wstring key = d.isRecycleBin ? std::wstring(L"__RecycleBin__") : fs::path(d.path).filename().wstring();
        std::wstring val = std::to_wstring(d.gridCol) + L"," + std::to_wstring(d.gridRow);
        WritePrivateProfileStringW(L"DesktopPositions", key.c_str(), val.c_str(), g_shell.iniPath.c_str());
    }
}

LRESULT CALLBACK DesktopHostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            PIDLIST_ABSOLUTE pidlRb = nullptr;
            if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &pidlRb)) && pidlRb) {
                SHChangeNotifyEntry entries[1] = {{pidlRb, TRUE}};
                g_shell.shChangeNotifyId = SHChangeNotifyRegister(
                    hwnd,
                    SHCNRF_ShellLevel | SHCNRF_InterruptLevel | SHCNRF_NewDelivery,
                    SHCNE_DELETE | SHCNE_RMDIR | SHCNE_CREATE | SHCNE_MKDIR | SHCNE_UPDATEITEM | SHCNE_UPDATEDIR | SHCNE_RENAMEITEM | SHCNE_RENAMEFOLDER,
                    WM_SHELLBAI_SHCHANGE,
                    1,
                    entries);
                ILFree(pidlRb);
            }
            return 0;
        }
        case WM_SHELLBAI_SHCHANGE:
            RefreshRecycleBinIconOnly();
            return 0;
        case WM_CLOSE:
            OpenBuiltInPowerDialog();
            return 0;
        case WM_DESTROY:
            if (g_shell.shChangeNotifyId) {
                SHChangeNotifyDeregister(g_shell.shChangeNotifyId);
                g_shell.shChangeNotifyId = 0;
            }
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
            PaintDesktopHost(hwnd, hdc, ps.rcPaint);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_WINDOWPOSCHANGING: {
            auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
            pos->hwndInsertAfter = HWND_BOTTOM;
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g_shell.deskMarqueeActive) {
                if (g_shell.deskHasMarqueePrev) InvalidateRect(hwnd, &g_shell.deskMarqueePrevRc, FALSE);
                g_shell.deskMarqueeCur = pt;
                RECT mRc{
                    std::min<LONG>(g_shell.deskMarqueeStart.x, pt.x),
                    std::min<LONG>(g_shell.deskMarqueeStart.y, pt.y),
                    std::max<LONG>(g_shell.deskMarqueeStart.x, pt.x),
                    std::max<LONG>(g_shell.deskMarqueeStart.y, pt.y)
                };
                g_shell.deskMarqueePrevRc = mRc;
                InflateRect(&g_shell.deskMarqueePrevRc, 3, 3);
                g_shell.deskHasMarqueePrev = true;
                InvalidateRect(hwnd, &g_shell.deskMarqueePrevRc, FALSE);

                std::unordered_set<int> nextSel;
                for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
                    RECT inter{};
                    if (IntersectRect(&inter, &g_shell.desktopItems[i].rc, &mRc)) nextSel.insert(static_cast<int>(i));
                }
                if (nextSel != g_shell.deskSelectedSet) {
                    for (int oldI : g_shell.deskSelectedSet) InvalidateDesktopItem(hwnd, oldI);
                    g_shell.deskSelectedSet = std::move(nextSel);
                    g_shell.selectedDeskIdx = g_shell.deskSelectedSet.empty() ? -1 : *g_shell.deskSelectedSet.begin();
                    for (int newI : g_shell.deskSelectedSet) InvalidateDesktopItem(hwnd, newI);
                }
                return 0;
            }
            if (g_shell.deskMouseDown && g_shell.deskDragIdx >= 0 && static_cast<size_t>(g_shell.deskDragIdx) < g_shell.desktopItems.size()) {
                if (!g_shell.deskDragging && (std::abs(pt.x - g_shell.deskDragStart.x) >= 6 || std::abs(pt.y - g_shell.deskDragStart.y) >= 6)) {
                    g_shell.deskDragging = true;
                }
                if (g_shell.deskDragging) {
                    g_shell.deskPendingSingleSelect = false;
                    if (g_shell.deskHasGhostPrev) InvalidateRect(hwnd, &g_shell.deskGhostPrevRc, FALSE);
                    g_shell.deskDragCur = pt;
                    int moveX = static_cast<int>(pt.x - g_shell.deskDragStart.x);
                    int moveY = static_cast<int>(pt.y - g_shell.deskDragStart.y);
                    RECT bounds{100000, 100000, -100000, -100000};
                    auto addBound = [&](int idx) {
                        if (idx < 0 || static_cast<size_t>(idx) >= g_shell.desktopItems.size()) return;
                        const auto& d = g_shell.desktopItems[static_cast<size_t>(idx)];
                        bounds.left = std::min<LONG>(bounds.left, d.rc.left + moveX - 3);
                        bounds.top = std::min<LONG>(bounds.top, d.rc.top + moveY - 3);
                        bounds.right = std::max<LONG>(bounds.right, d.rc.right + moveX + 3);
                        bounds.bottom = std::max<LONG>(bounds.bottom, d.rc.bottom + moveY + 3);
                    };
                    if (g_shell.deskSelectedSet.size() > 1 && g_shell.deskSelectedSet.count(g_shell.deskDragIdx)) {
                        for (int idx : g_shell.deskSelectedSet) addBound(idx);
                    } else {
                        addBound(g_shell.deskDragIdx);
                    }
                    g_shell.deskGhostPrevRc = bounds;
                    g_shell.deskHasGhostPrev = true;
                    InvalidateRect(hwnd, &g_shell.deskGhostPrevRc, FALSE);
                    return 0;
                }
            }
            int found = -1;
            if (g_shell.showDesktopIcons) for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) if (PtInRect(&g_shell.desktopItems[i].rc, pt)) { found = static_cast<int>(i); break; }
            if (found != g_shell.hoverDeskIdx) {
                int prev = g_shell.hoverDeskIdx;
                g_shell.hoverDeskIdx = found;
                InvalidateDesktopItem(hwnd, prev);
                InvalidateDesktopItem(hwnd, found);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_shell.hoverDeskIdx != -1) {
                int prev = g_shell.hoverDeskIdx;
                g_shell.hoverDeskIdx = -1;
                InvalidateDesktopItem(hwnd, prev);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            int found = -1;
            if (g_shell.showDesktopIcons) for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) if (PtInRect(&g_shell.desktopItems[i].rc, pt)) { found = static_cast<int>(i); break; }

            if (found >= 0) {
                if (ctrl) {
                    if (g_shell.deskSelectedSet.count(found)) g_shell.deskSelectedSet.erase(found);
                    else g_shell.deskSelectedSet.insert(found);
                    g_shell.selectedDeskIdx = found;
                    InvalidateDesktopItem(hwnd, found);
                } else if (g_shell.deskSelectedSet.size() > 1 && g_shell.deskSelectedSet.count(found)) {
                    g_shell.selectedDeskIdx = found;
                    g_shell.deskPendingSingleSelect = true;
                } else {
                    g_shell.deskPendingSingleSelect = false;
                    for (int oldI : g_shell.deskSelectedSet) InvalidateDesktopItem(hwnd, oldI);
                    InvalidateDesktopItem(hwnd, g_shell.selectedDeskIdx);
                    g_shell.deskSelectedSet.clear();
                    g_shell.deskSelectedSet.insert(found);
                    g_shell.selectedDeskIdx = found;
                    InvalidateDesktopItem(hwnd, found);
                }
                g_shell.deskMouseDown = true;
                g_shell.deskDragging = false;
                g_shell.deskDragIdx = found;
                g_shell.deskDragStart = pt;
                g_shell.deskDragCur = pt;
                g_shell.deskDragOffset = {pt.x - g_shell.desktopItems[static_cast<size_t>(found)].rc.left,
                                          pt.y - g_shell.desktopItems[static_cast<size_t>(found)].rc.top};
                g_shell.deskHasGhostPrev = false;
                SetCapture(hwnd);
            } else {
                for (int oldI : g_shell.deskSelectedSet) InvalidateDesktopItem(hwnd, oldI);
                InvalidateDesktopItem(hwnd, g_shell.selectedDeskIdx);
                g_shell.deskSelectedSet.clear();
                g_shell.selectedDeskIdx = -1;
                g_shell.deskMarqueeActive = true;
                g_shell.deskMarqueeStart = pt;
                g_shell.deskMarqueeCur = pt;
                g_shell.deskHasMarqueePrev = false;
                SetCapture(hwnd);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (g_shell.deskMarqueeActive) {
                g_shell.deskMarqueeActive = false;
                ReleaseCapture();
                if (g_shell.deskHasMarqueePrev) {
                    InvalidateRect(hwnd, &g_shell.deskMarqueePrevRc, FALSE);
                    g_shell.deskHasMarqueePrev = false;
                }
                return 0;
            }
            if (g_shell.deskMouseDown) {
                bool wasDragging = g_shell.deskDragging;
                int dragIdx = g_shell.deskDragIdx;
                POINT dragOff = g_shell.deskDragOffset;
                g_shell.deskMouseDown = false;
                g_shell.deskDragging = false;
                g_shell.deskDragIdx = -1;
                ReleaseCapture();
                if (g_shell.deskHasGhostPrev) {
                    InvalidateRect(hwnd, &g_shell.deskGhostPrevRc, FALSE);
                    g_shell.deskHasGhostPrev = false;
                }
                if (!wasDragging && g_shell.deskPendingSingleSelect && dragIdx >= 0) {
                    g_shell.deskPendingSingleSelect = false;
                    for (int oldI : g_shell.deskSelectedSet) InvalidateDesktopItem(hwnd, oldI);
                    g_shell.deskSelectedSet.clear();
                    g_shell.deskSelectedSet.insert(dragIdx);
                    g_shell.selectedDeskIdx = dragIdx;
                    InvalidateDesktopItem(hwnd, dragIdx);
                }
                g_shell.deskPendingSingleSelect = false;

                if (wasDragging && dragIdx >= 0 && static_cast<size_t>(dragIdx) < g_shell.desktopItems.size()) {
                    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                    int cellW = 88, cellH = 88, dummyIc = 32;
                    GetDesktopCellMetrics(cellW, cellH, dummyIc);
                    int tileW = std::max<int>(56, cellW - g_shell.deskGapX);
                    int tileH = std::max<int>(56, cellH - g_shell.deskGapY);
                    int screenW = GetSystemMetrics(SM_CXSCREEN) - 24;
                    int screenH = GetSystemMetrics(SM_CYSCREEN) - g_shell.taskbarHeight - 16;
                    int maxCols = std::max<int>(1, screenW / cellW);
                    int maxRows = std::max<int>(1, screenH / cellH);

                    int iconCenterX = (pt.x - dragOff.x) + (cellW - 6) / 2;
                    int iconCenterY = (pt.y - dragOff.y) + (cellH - 6) / 2;
                    int dropCol = std::clamp<int>((iconCenterX - 14) / cellW, 0, maxCols - 1);
                    int dropRow = std::clamp<int>((iconCenterY - 14) / cellH, 0, maxRows - 1);

                    std::vector<int> moving;
                    if (g_shell.deskSelectedSet.size() > 1 && g_shell.deskSelectedSet.count(dragIdx)) {
                        for (int idx : g_shell.deskSelectedSet) {
                            if (idx >= 0 && static_cast<size_t>(idx) < g_shell.desktopItems.size()) moving.push_back(idx);
                        }
                    } else {
                        moving.push_back(dragIdx);
                    }

                    const auto& anchor = g_shell.desktopItems[static_cast<size_t>(dragIdx)];
                    int dCol = dropCol - anchor.gridCol;
                    int dRow = dropRow - anchor.gridRow;

                    int minC = 10000, maxC = -10000, minR = 10000, maxR = -10000;
                    for (int idx : moving) {
                        const auto& d = g_shell.desktopItems[static_cast<size_t>(idx)];
                        minC = std::min<int>(minC, d.gridCol); maxC = std::max<int>(maxC, d.gridCol);
                        minR = std::min<int>(minR, d.gridRow); maxR = std::max<int>(maxR, d.gridRow);
                    }
                    dCol = std::clamp<int>(dCol, -minC, (maxCols - 1) - maxC);
                    dRow = std::clamp<int>(dRow, -minR, (maxRows - 1) - maxR);

                    if (dCol != 0 || dRow != 0) {
                        std::unordered_set<int> movingSet(moving.begin(), moving.end());
                        std::vector<std::pair<int, int>> freedSlots;
                        std::vector<bool> occupied(static_cast<size_t>(maxCols) * static_cast<size_t>(maxRows), false);
                        auto markCell = [&](int c, int r, bool val) {
                            occupied[static_cast<size_t>(c) * static_cast<size_t>(maxRows) + static_cast<size_t>(r)] = val;
                        };
                        auto isUsed = [&](int c, int r) {
                            return occupied[static_cast<size_t>(c) * static_cast<size_t>(maxRows) + static_cast<size_t>(r)];
                        };

                        for (int idx : moving) {
                            auto& d = g_shell.desktopItems[static_cast<size_t>(idx)];
                            freedSlots.emplace_back(d.gridCol, d.gridRow);
                            InvalidateDesktopItem(hwnd, idx);
                            d.gridCol += dCol;
                            d.gridRow += dRow;
                            int nx = 14 + d.gridCol * cellW, ny = 14 + d.gridRow * cellH;
                            d.rc = {nx, ny, nx + tileW, ny + tileH};
                            markCell(d.gridCol, d.gridRow, true);
                            InvalidateDesktopItem(hwnd, idx);
                        }

                        std::vector<int> displaced;
                        for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
                            if (movingSet.count(static_cast<int>(i))) continue;
                            const auto& d = g_shell.desktopItems[i];
                            if (isUsed(d.gridCol, d.gridRow)) displaced.push_back(static_cast<int>(i));
                            else markCell(d.gridCol, d.gridRow, true);
                        }

                        for (int idx : displaced) {
                            auto& d = g_shell.desktopItems[static_cast<size_t>(idx)];
                            InvalidateDesktopItem(hwnd, idx);
                            bool placed = false;
                            for (const auto& [fc, fr] : freedSlots) {
                                if (!isUsed(fc, fr)) {
                                    d.gridCol = fc; d.gridRow = fr;
                                    markCell(fc, fr, true);
                                    placed = true;
                                    break;
                                }
                            }
                            if (!placed) {
                                for (int c = 0; c < maxCols && !placed; ++c) {
                                    for (int r = 0; r < maxRows && !placed; ++r) {
                                        if (!isUsed(c, r)) {
                                            d.gridCol = c; d.gridRow = r;
                                            markCell(c, r, true);
                                            placed = true;
                                        }
                                    }
                                }
                            }
                            int ox = 14 + d.gridCol * cellW, oy = 14 + d.gridRow * cellH;
                            d.rc = {ox, oy, ox + tileW, oy + tileH};
                            InvalidateDesktopItem(hwnd, idx);
                        }
                        SaveDesktopPositionsToIni();
                    }
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (g_shell.deskMarqueeActive) {
                g_shell.deskMarqueeActive = false;
                if (g_shell.deskHasMarqueePrev) { InvalidateRect(hwnd, &g_shell.deskMarqueePrevRc, FALSE); g_shell.deskHasMarqueePrev = false; }
            }
            if (g_shell.deskMouseDown || g_shell.deskDragging) {
                g_shell.deskMouseDown = false;
                g_shell.deskDragging = false;
                g_shell.deskDragIdx = -1;
                if (g_shell.deskHasGhostPrev) {
                    InvalidateRect(hwnd, &g_shell.deskGhostPrevRc, FALSE);
                    g_shell.deskHasGhostPrev = false;
                }
            }
            return 0;
        case WM_LBUTTONDBLCLK: {
            if (g_shell.selectedDeskIdx >= 0 && static_cast<size_t>(g_shell.selectedDeskIdx) < g_shell.desktopItems.size()) {
                const auto& d = g_shell.desktopItems[static_cast<size_t>(g_shell.selectedDeskIdx)];
                if (d.isRecycleBin) OpenRecycleBinFolder();
                else if (d.isDir) OpenExplorerAtPath(d.path);
                else LaunchPath(d.path);
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int found = -1;
            if (g_shell.showDesktopIcons) for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) if (PtInRect(&g_shell.desktopItems[i].rc, pt)) { found = static_cast<int>(i); break; }
            if (found != g_shell.selectedDeskIdx) {
                int prev = g_shell.selectedDeskIdx;
                g_shell.selectedDeskIdx = found;
                InvalidateDesktopItem(hwnd, prev);
                InvalidateDesktopItem(hwnd, found);
            }

            POINT scr{}; GetCursorPos(&scr);
            std::vector<ShellMenuQuickBtn> q;
            std::vector<ShellMenuItem> rows;
            if (found >= 0 && static_cast<size_t>(found) < g_shell.desktopItems.size()) {
                bool isRb = g_shell.desktopItems[static_cast<size_t>(found)].isRecycleBin;
                if (!isRb) {
                    q = {
                        {IDM_DESK_CUT,    ShellMenuGlyph::Cut,    L"Cut (Ctrl+X)", false, {}},
                        {IDM_DESK_COPY,   ShellMenuGlyph::Copy,   L"Copy (Ctrl+C)", false, {}},
                        {IDM_DESK_RENAME, ShellMenuGlyph::Rename, L"Rename (F2)", false, {}},
                        {IDM_DESK_DELETE, ShellMenuGlyph::Delete, L"Delete (Del)", true,  {}},
                    };
                }
                rows.push_back({IDM_DESK_OPEN, ShellMenuGlyph::Open, L"Open"});
                if (isRb) {
                    rows.push_back({IDM_DESK_EMPTY_RECYCLE, ShellMenuGlyph::Trash, L"Empty Recycle Bin", false, true});
                } else {
                    rows.push_back({IDM_DESK_PROPS, ShellMenuGlyph::Props, L"Properties"});
                }
                rows.push_back({0});
                rows.push_back({IDM_DESK_REFRESH, ShellMenuGlyph::Refresh, L"Refresh"});
            } else {
                q = {
                    {IDM_DESK_PASTE,      ShellMenuGlyph::Paste,     L"Paste (Ctrl+V)", false, {}},
                    {IDM_DESK_NEW_FOLDER, ShellMenuGlyph::Folder,    L"New Folder", false, {}},
                    {IDM_DESK_REFRESH,    ShellMenuGlyph::Refresh,   L"Refresh (F5)", false, {}},
                    {IDM_DESK_TERMINAL,   ShellMenuGlyph::Terminal,  L"Open Terminal", false, {}},
                };
                rows.push_back({IDM_DESK_CUSTOMIZE, ShellMenuGlyph::Hub, L"Customize Icons & Shell..."});
                rows.push_back({IDM_DESK_TOGGLE_ICONS, ShellMenuGlyph::Check, L"Show Desktop Icons", g_shell.showDesktopIcons});
                rows.push_back({IDM_DESK_TOGGLE_RECYCLE, ShellMenuGlyph::Check, L"Show Recycle Bin", g_shell.showRecycleBin});
                rows.push_back({IDM_DESK_RESET_LAYOUT, ShellMenuGlyph::Refresh, L"Reset Icon Layout"});
                rows.push_back({0});
                rows.push_back({IDM_DESK_DISPLAY, ShellMenuGlyph::Display, L"Display Settings"});
                rows.push_back({IDM_DESK_PERSONALIZE, ShellMenuGlyph::Wallpaper, L"Wallpaper"});
                rows.push_back({IDM_DESK_HUB, ShellMenuGlyph::Hub, L"ShellBai Hub"});
            }
            ShowShellDarkMenu(hwnd, scr, std::move(rows), std::move(q), 192);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDM_DESK_OPEN:
                    if (g_shell.selectedDeskIdx >= 0 && static_cast<size_t>(g_shell.selectedDeskIdx) < g_shell.desktopItems.size()) {
                        const auto& d = g_shell.desktopItems[static_cast<size_t>(g_shell.selectedDeskIdx)];
                        if (d.isRecycleBin) OpenRecycleBinFolder();
                        else if (d.isDir) OpenExplorerAtPath(d.path);
                        else LaunchPath(d.path);
                    }
                    return 0;
                case IDM_DESK_PROPS:
                    if (g_shell.selectedDeskIdx >= 0 && static_cast<size_t>(g_shell.selectedDeskIdx) < g_shell.desktopItems.size()) {
                        SHELLEXECUTEINFOW sei{sizeof(sei)}; sei.fMask = SEE_MASK_INVOKEIDLIST; sei.hwnd = hwnd;
                        sei.lpVerb = L"properties"; sei.lpFile = g_shell.desktopItems[static_cast<size_t>(g_shell.selectedDeskIdx)].path.c_str();
                        sei.nShow = SW_SHOW; ShellExecuteExW(&sei);
                    }
                    return 0;
                case IDM_DESK_NEW_FOLDER: {
                    PWSTR desk = nullptr;
                    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desk)) && desk) {
                        fs::path base = fs::path(desk);
                        CoTaskMemFree(desk);
                        fs::path cand = base / L"New folder";
                        for (int n = 2; fs::exists(cand) && n < 100; ++n) {
                            cand = base / (L"New folder (" + std::to_wstring(n) + L")");
                        }
                        if (CreateDirectoryW(cand.c_str(), nullptr)) {
                            LoadWallpaperAndDesktopIcons();
                        }
                    }
                    return 0;
                }
                case IDM_DESK_DISPLAY: OpenNativeDisplaySettingsDialog(g_shell.hwndBar); return 0;
                case IDM_DESK_PERSONALIZE: OpenNativeWallpaperPicker(g_shell.hwndBar); return 0;
                case IDM_DESK_CUSTOMIZE: OpenCustomizeWindowInternal(); return 0;
                case IDM_DESK_SIZE_SMALL:
                case IDM_DESK_SIZE_MEDIUM:
                case IDM_DESK_SIZE_LARGE: {
                    g_shell.deskIconSizeMode = (LOWORD(wp) == IDM_DESK_SIZE_SMALL) ? 0 : ((LOWORD(wp) == IDM_DESK_SIZE_LARGE) ? 2 : 1);
                    g_shell.deskIconPx = (g_shell.deskIconSizeMode == 0) ? 24 : ((g_shell.deskIconSizeMode == 2) ? 48 : 32);
                    SaveShellCustomizationsToIni();
                    LoadWallpaperAndDesktopIcons();
                    return 0;
                }
                case IDM_DESK_EMPTY_RECYCLE:
                    if (SUCCEEDED(SHEmptyRecycleBinW(hwnd, nullptr, 0))) {
                        PIDLIST_ABSOLUTE pidlRb = nullptr;
                        if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &pidlRb)) && pidlRb) {
                            SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, pidlRb, nullptr);
                            ILFree(pidlRb);
                        }
                        RefreshRecycleBinIconOnly();
                    }
                    return 0;
                case IDM_DESK_TOGGLE_ICONS:
                    g_shell.showDesktopIcons = !g_shell.showDesktopIcons;
                    SaveShellCustomizationsToIni();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                case IDM_DESK_TOGGLE_RECYCLE:
                    g_shell.showRecycleBin = !g_shell.showRecycleBin;
                    WritePrivateProfileStringW(L"Desktop", L"ShowRecycleBin", g_shell.showRecycleBin ? L"1" : L"0", g_shell.iniPath.c_str());
                    LoadWallpaperAndDesktopIcons();
                    return 0;
                case IDM_DESK_CUT: CopyOrCutDesktopSelected(hwnd, true); return 0;
                case IDM_DESK_COPY: CopyOrCutDesktopSelected(hwnd, false); return 0;
                case IDM_DESK_PASTE: PasteIntoDesktopFolder(hwnd); return 0;
                case IDM_DESK_RENAME: RenameSelectedDesktopItem(hwnd); return 0;
                case IDM_DESK_DELETE: DeleteSelectedDesktopItems(hwnd, false); return 0;
                case IDM_DESK_RESET_LAYOUT:
                    WritePrivateProfileStringW(L"DesktopPositions", nullptr, nullptr, g_shell.iniPath.c_str());
                    LoadWallpaperAndDesktopIcons();
                    return 0;
                case IDM_DESK_REFRESH: LoadWallpaperAndDesktopIcons(); return 0;
                case IDM_DESK_TERMINAL: LaunchTerminalAtProfile(); return 0;
                case IDM_DESK_HUB: OpenHubWindow(false); return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                int nextPx = std::clamp<int>(g_shell.deskIconPx + (delta > 0 ? 4 : -4), 20, 64);
                if (nextPx != g_shell.deskIconPx) {
                    g_shell.deskIconPx = nextPx;
                    SaveShellCustomizationsToIni();
                    LoadWallpaperAndDesktopIcons();
                }
                return 0;
            }
            break;
        case WM_KEYDOWN: {
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (wp == VK_F5) { LoadWallpaperAndDesktopIcons(); return 0; }
            if (wp == VK_F2) { RenameSelectedDesktopItem(hwnd); return 0; }
            if (ctrl && wp == 'A') {
                g_shell.deskSelectedSet.clear();
                for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) g_shell.deskSelectedSet.insert(static_cast<int>(i));
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (ctrl && wp == 'C') { CopyOrCutDesktopSelected(hwnd, false); return 0; }
            if (ctrl && wp == 'X') { CopyOrCutDesktopSelected(hwnd, true); return 0; }
            if (ctrl && wp == 'V') { PasteIntoDesktopFolder(hwnd); return 0; }
            if (wp == VK_RETURN && g_shell.selectedDeskIdx >= 0 && static_cast<size_t>(g_shell.selectedDeskIdx) < g_shell.desktopItems.size()) {
                const auto& d = g_shell.desktopItems[static_cast<size_t>(g_shell.selectedDeskIdx)];
                if (d.isRecycleBin) OpenRecycleBinFolder();
                else if (d.isDir) OpenExplorerAtPath(d.path);
                else LaunchPath(d.path);
                return 0;
            }
            if (wp == VK_DELETE) { DeleteSelectedDesktopItems(hwnd, shift); return 0; }
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


} // namespace shellbai
