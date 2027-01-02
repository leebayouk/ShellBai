#include "shell_internal.hpp"

namespace shellbai {

// ==============================================================================
// System Tray (Shell_TrayWnd WM_COPYDATA receiver for Discord, Steam, Spotify, etc.)
// ==============================================================================

LRESULT CALLBACK TrayHostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COPYDATA) {
        const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (!cds || !cds->lpData) return FALSE;

        // dwData == 3: Shell_NotifyIconGetRect query from modern apps (Electron/Discord/Chromium/Qt)
        if (cds->dwData == 3 && cds->cbData >= 16) {
            struct GetRectPacket { DWORD cbSize; DWORD hWnd; UINT uID; GUID guidItem; };
            const auto* pkt = reinterpret_cast<const GetRectPacket*>(cds->lpData);
            HWND qOwner = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(pkt->hWnd));
            POINT pt{}; GetCursorPos(&pt);
            for (const auto& t : g_shell.trayIcons) {
                if (t.ownerHwnd == qOwner && t.uID == pkt->uID) {
                    if (g_shell.hwndBar) {
                        RECT barRc{}; GetWindowRect(g_shell.hwndBar, &barRc);
                        pt.x = barRc.left + (t.rc.left + t.rc.right) / 2;
                        pt.y = barRc.top + (t.rc.top + t.rc.bottom) / 2;
                    }
                    break;
                }
            }
            return MAKELRESULT(static_cast<WORD>(pt.x), static_cast<WORD>(pt.y));
        }

        if (cds->dwData == 1 && cds->cbData >= offsetof(ShellTrayData, nid) + 24) {
            const auto* data = reinterpret_cast<const ShellTrayData*>(cds->lpData);
            if (data->dwSignature == 0x34753423) {
                HWND owner = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(data->nid.hWnd));
                DWORD ownerPid = 0;
                std::wstring ownerExeLower;
                if (owner && IsWindow(owner)) {
                    GetWindowThreadProcessId(owner, &ownerPid);
                    ownerExeLower = ExeBaseNameLower(GetWindowProcessExePath(owner));
                }
                UINT uid = data->nid.uID;
                UINT flags = data->nid.uFlags;
                bool hasGuid = ((flags & NIF_GUID) != 0) && (cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, guidItem) + sizeof(GUID));

                auto it = std::find_if(g_shell.trayIcons.begin(), g_shell.trayIcons.end(),
                    [&](const TrayAppIcon& t) {
                        if (hasGuid && t.hasGuid && memcmp(&t.guidItem, &data->nid.guidItem, sizeof(GUID)) == 0) return true;
                        if (t.ownerHwnd == owner && t.uID == uid) return true;
                        if (data->dwMessage != NIM_DELETE) {
                            // One tray slot per process PID (prevents duplicate tray icons from apps like IDM)
                            if (ownerPid != 0 && t.ownerPid == ownerPid) return true;
                            if (!ownerExeLower.empty() && t.ownerExeLower == ownerExeLower &&
                                ownerExeLower != L"svchost" && ownerExeLower != L"rundll32" && ownerExeLower != L"explorer") {
                                return true;
                            }
                        }
                        return false;
                    });

                if (data->dwMessage == NIM_DELETE) {
                    if (it != g_shell.trayIcons.end()) {
                        if (it->hIcon) DestroyIcon(it->hIcon);
                        g_shell.trayIcons.erase(it);
                        RebuildTaskbarSlots(true);
                    }
                    return TRUE;
                }

                if (data->dwMessage == NIM_SETVERSION) {
                    UINT ver = (cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, uVersion) + sizeof(UINT)) ? data->nid.uVersion : 0;
                    if (it != g_shell.trayIcons.end()) {
                        it->uVersion = ver;
                        if (ownerPid) it->ownerPid = ownerPid;
                        if (!ownerExeLower.empty()) it->ownerExeLower = ownerExeLower;
                    } else {
                        TrayAppIcon ti{owner, ownerPid, ownerExeLower, uid, 0, ver, {}, hasGuid, nullptr, L"", {}, false};
                        if (hasGuid) ti.guidItem = data->nid.guidItem;
                        g_shell.trayIcons.push_back(std::move(ti));
                    }
                    return TRUE;
                }

                if (data->dwMessage == NIM_ADD || data->dwMessage == NIM_MODIFY) {
                    TrayAppIcon* target = nullptr;
                    if (it == g_shell.trayIcons.end()) {
                        TrayAppIcon ti{owner, ownerPid, ownerExeLower, uid, 0, 0, {}, hasGuid, nullptr, L"", {}, false};
                        if (hasGuid) ti.guidItem = data->nid.guidItem;
                        g_shell.trayIcons.push_back(std::move(ti));
                        target = &g_shell.trayIcons.back();
                    } else {
                        target = &(*it);
                        if (owner) target->ownerHwnd = owner;
                        if (ownerPid) target->ownerPid = ownerPid;
                        if (!ownerExeLower.empty()) target->ownerExeLower = ownerExeLower;
                        if (hasGuid) { target->hasGuid = true; target->guidItem = data->nid.guidItem; }
                    }
                    bool visualChanged = (data->dwMessage == NIM_ADD);
                    if (flags & NIF_MESSAGE) target->callbackMsg = data->nid.uCallbackMessage;
                    if ((flags & NIF_STATE) && cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, dwStateMask) + sizeof(DWORD)) {
                        if (data->nid.dwStateMask & NIS_HIDDEN) {
                            bool newHid = (data->nid.dwState & NIS_HIDDEN) != 0;
                            if (newHid != target->hidden) { target->hidden = newHid; visualChanged = true; }
                        }
                    }
                    if (flags & NIF_ICON) {
                        if (data->nid.hIcon) {
                            HICON srcIc = reinterpret_cast<HICON>(static_cast<ULONG_PTR>(data->nid.hIcon));
                            HICON copy = CopyIcon(srcIc);
                            if (!copy && target->ownerHwnd && IsWindow(target->ownerHwnd)) {
                                std::wstring exe = GetWindowProcessExePath(target->ownerHwnd);
                                if (!exe.empty()) {
                                    SHFILEINFOW sfi{};
                                    if (SHGetFileInfoW(exe.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON)) {
                                        copy = sfi.hIcon;
                                    }
                                }
                            }
                            if (copy) {
                                if (target->hIcon) DestroyIcon(target->hIcon);
                                target->hIcon = copy;
                                visualChanged = true;
                            }
                        } else if (data->dwMessage == NIM_MODIFY) {
                            if (target->hIcon) { DestroyIcon(target->hIcon); target->hIcon = nullptr; visualChanged = true; }
                        }
                    }
                    if ((flags & NIF_TIP) && cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, szTip) + 128) {
                        std::wstring nextTip(data->nid.szTip, wcsnlen(data->nid.szTip, 128));
                        if (nextTip != target->tip) { target->tip = std::move(nextTip); visualChanged = true; }
                    }
                    if ((flags & NIF_INFO) && cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, szInfoTitle) + 128) {
                        std::wstring infoBody(data->nid.szInfo, wcsnlen(data->nid.szInfo, 256));
                        std::wstring infoTitle(data->nid.szInfoTitle, wcsnlen(data->nid.szInfoTitle, 64));
                        if (!infoBody.empty() && !g_shell.hiddenForFullscreen) {
                            if (infoTitle.empty()) infoTitle = target->tip.empty() ? L"Notification" : target->tip;
                            ShowBriefToast(infoBody, infoTitle);
                        }
                    }
                    if (visualChanged && !g_shell.hiddenForFullscreen) {
                        RebuildTaskbarSlots(true);
                    }
                    return TRUE;
                }
            }
        }
        return FALSE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CreateTrayReceiverIfStockAbsent(HINSTANCE hInst) {
    if (FindWindowW(L"Shell_TrayWnd", nullptr) != nullptr) return;
    static bool regTray = false;
    if (!regTray) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = TrayHostWndProc; wc.hInstance = hInst;
        wc.lpszClassName = L"Shell_TrayWnd";
        RegisterClassExW(&wc);

        WNDCLASSEXW wc2{}; wc2.cbSize = sizeof(wc2); wc2.lpfnWndProc = DefWindowProcW; wc2.hInstance = hInst;
        wc2.lpszClassName = L"TrayNotifyWnd";
        RegisterClassExW(&wc2);
        regTray = true;
    }
    g_shell.hwndTrayHost = CreateWindowExW(WS_EX_TOOLWINDOW, L"Shell_TrayWnd", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    if (g_shell.hwndTrayHost) {
        AllowIpcMessages(g_shell.hwndTrayHost);
        CreateWindowExW(0, L"TrayNotifyWnd", L"", WS_CHILD, 0, 0, 0, 0, g_shell.hwndTrayHost, nullptr, hInst, nullptr);
        UINT msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        PostMessageW(HWND_BROADCAST, msgTaskbarCreated, 0, 0);
    }
}

// ==============================================================================
// ClipBai, Shortcuts, Audio
// ==============================================================================
std::wstring MakeClipPreview(const std::wstring& raw, bool pinned) {
    std::wstring clean; clean.reserve(std::min<size_t>(raw.size(), 90));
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
    // Never lock or inspect the clipboard when an image or file drop is present (prevents breaking Ctrl+V image paste)
    static const UINT cfPng = RegisterClipboardFormatW(L"PNG");
    if (IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_DIBV5) ||
        IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_HDROP) ||
        (cfPng && IsClipboardFormatAvailable(cfPng))) {
        return;
    }
    if (GetOpenClipboardWindow() != nullptr) return;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(g_shell.hwndBar)) return;
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    std::wstring text;
    if (hData) {
        if (const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hData))) { text.assign(ptr, wcsnlen(ptr, 65536)); GlobalUnlock(hData); }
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

void PasteClipToPreviousWindow(size_t index) {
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
    CloseAllPopups();
    if (g_shell.prevForegroundHwnd && IsWindow(g_shell.prevForegroundHwnd)) {
        SetForegroundWindow(g_shell.prevForegroundHwnd);
        Sleep(35);
        INPUT in[4]{};
        in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_CONTROL;
        in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = 'V';
        in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = 'V'; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
        in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_CONTROL; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(4, in, sizeof(INPUT));
    }
}

HICON EnsureShortcutIcon(AppShortcut& sc) {
    if (sc.hIcon) return sc.hIcon;
    SHFILEINFOW sfi{};
    if (sc.isFolder) {
        if (SHGetFileInfoW(L"folder", FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_ICON | SHGFI_SMALLICON)) {
            sc.hIcon = sfi.hIcon;
        }
    } else if (!sc.path.empty()) {
        if (SHGetFileInfoW(sc.path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON)) {
            sc.hIcon = sfi.hIcon;
        }
    }
    return sc.hIcon;
}

void ReleaseShortcutIconsOnly() {
    for (auto& s : g_shell.shortcuts) {
        if (s.hIcon) { DestroyIcon(s.hIcon); s.hIcon = nullptr; }
    }
}

void ClearShortcuts() {
    ReleaseShortcutIconsOnly();
    g_shell.shortcuts.clear();
}

void ScanFolderShortcuts(const fs::path& root, int maxDepth, const std::wstring& parentFolder, std::vector<AppShortcut>& out) {
    if (maxDepth < 0 || !fs::exists(root)) return;
    std::error_code ec;
    for (auto it = fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const auto& p = it->path();
        if (it->is_directory(ec)) {
            std::wstring fname = p.filename().wstring();
            if (fname.empty() || _wcsicmp(fname.c_str(), L"Startup") == 0) continue;
            if (parentFolder.empty()) {
                out.push_back(AppShortcut{fname, ToLower(fname), p.wstring(), L"", nullptr, true});
                ScanFolderShortcuts(p, maxDepth - 1, fname, out);
            } else {
                ScanFolderShortcuts(p, maxDepth - 1, parentFolder, out);
            }
        } else if (it->is_regular_file(ec)) {
            std::wstring ext = ToLower(p.extension().wstring());
            if (ext == L".lnk" || ext == L".exe" || ext == L".url") {
                std::wstring stem = p.stem().wstring();
                std::wstring stemLow = ToLower(stem);
                if (!stem.empty() && stemLow.find(L"uninstall") == std::wstring::npos) {
                    out.push_back(AppShortcut{stem, stemLow, p.wstring(), parentFolder, nullptr, false});
                }
            }
        }
    }
}

void StartAsyncShortcutPreload() {
    if (g_shell.shortcutsLoading || !g_shell.hwndBar) return;
    g_shell.shortcutsLoading = true;
    HWND targetBar = g_shell.hwndBar;
    std::thread([targetBar]() {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        auto* list = new std::vector<AppShortcut>();
        const KNOWNFOLDERID folders[] = {FOLDERID_CommonPrograms, FOLDERID_Programs, FOLDERID_Desktop};
        for (const auto& fid : folders) {
            PWSTR p = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) {
                ScanFolderShortcuts(p, 2, L"", *list);
                CoTaskMemFree(p);
            }
        }
        std::sort(list->begin(), list->end(), [](const AppShortcut& a, const AppShortcut& b) {
            if (a.isFolder != b.isFolder) return a.isFolder > b.isFolder;
            int cmp = StrCmpLogicalW(a.name.c_str(), b.name.c_str());
            if (cmp != 0) return cmp < 0;
            return StrCmpLogicalW(a.folderName.c_str(), b.folderName.c_str()) < 0;
        });
        std::vector<AppShortcut> dedup;
        dedup.reserve(list->size());
        for (auto& s : *list) {
            bool dup = false;
            for (const auto& ex : dedup) {
                if (ex.isFolder == s.isFolder && ex.nameLower == s.nameLower &&
                    _wcsicmp(ex.folderName.c_str(), s.folderName.c_str()) == 0) {
                    dup = true; break;
                }
            }
            if (dup) {
                if (s.hIcon) DestroyIcon(s.hIcon);
            } else {
                dedup.push_back(std::move(s));
            }
        }
        list->swap(dedup);
        CoUninitialize();

        if (!IsWindow(targetBar) || !PostMessageW(targetBar, WM_SHELLBAI_SHORTCUTS_READY, 0, reinterpret_cast<LPARAM>(list))) {
            for (auto& s : *list) if (s.hIcon) DestroyIcon(s.hIcon);
            delete list;
        }
    }).detach();
}

void ReleaseCachedAudioEndpoint() {
    if (g_shell.cachedAudioVol) {
        g_shell.cachedAudioVol->Release();
        g_shell.cachedAudioVol = nullptr;
    }
}

IAudioEndpointVolume* EnsureCachedAudioEndpoint() {
    if (g_shell.cachedAudioVol) return g_shell.cachedAudioVol;
    IMMDeviceEnumerator* pEnum = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) || !pEnum) return nullptr;
    IMMDevice* pDev = nullptr;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
        pDev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&g_shell.cachedAudioVol));
        pDev->Release();
    }
    pEnum->Release();
    return g_shell.cachedAudioVol;
}

bool GetMasterVolume(int& outPercent, bool& outMuted) {
    outPercent = 50; outMuted = false;
    for (int attempt = 0; attempt < 2; ++attempt) {
        IAudioEndpointVolume* pVol = EnsureCachedAudioEndpoint();
        if (!pVol) return false;
        float scalar = 0.5f; BOOL muted = FALSE;
        if (SUCCEEDED(pVol->GetMasterVolumeLevelScalar(&scalar)) && SUCCEEDED(pVol->GetMute(&muted))) {
            outPercent = std::clamp<int>(static_cast<int>(scalar * 100.0f + 0.5f), 0, 100);
            outMuted = (muted != FALSE);
            return true;
        }
        ReleaseCachedAudioEndpoint();
    }
    return false;
}

void SetMasterVolume(int percent, bool* setMute) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        IAudioEndpointVolume* pVol = EnsureCachedAudioEndpoint();
        if (!pVol) return;
        HRESULT hr = S_OK;
        if (percent >= 0) hr = pVol->SetMasterVolumeLevelScalar(std::clamp<int>(percent, 0, 100) / 100.0f, nullptr);
        if (SUCCEEDED(hr) && setMute) hr = pVol->SetMute(*setMute ? TRUE : FALSE, nullptr);
        if (SUCCEEDED(hr)) return;
        ReleaseCachedAudioEndpoint();
    }
}

void RegisterTaskbarAppBar() {
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);

    if (!g_shell.hasSavedWorkArea) {
        if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &g_shell.savedWorkArea, 0)) {
            g_shell.hasSavedWorkArea = true;
        }
    }

    // Hide legacy floating minimized window titlebars (e.g. BrowseBai mini-bar above taskbar) when explorer.exe is stopped
    if (!g_shell.hasSavedMinMetrics) {
        g_shell.savedMinMetrics.cbSize = sizeof(MINIMIZEDMETRICS);
        if (SystemParametersInfoW(SPI_GETMINIMIZEDMETRICS, sizeof(MINIMIZEDMETRICS), &g_shell.savedMinMetrics, 0)) {
            g_shell.hasSavedMinMetrics = true;
        }
    }
    // Register as Taskman + ShellHook window when explorer.exe is absent so Windows obeys ARW_HIDE for minimized windows
    if (!g_shell.taskmanRegistered && g_shell.hwndBar && (FindWindowW(L"Shell_TrayWnd", nullptr) == g_shell.hwndTrayHost || FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr)) {
        if (HMODULE hUser = GetModuleHandleW(L"user32.dll")) {
            using fnSetTaskman = BOOL(WINAPI*)(HWND);
            if (auto setTaskman = reinterpret_cast<fnSetTaskman>(GetProcAddress(hUser, "SetTaskmanWindow"))) {
                setTaskman(g_shell.hwndBar);
            }
        }
        RegisterShellHookWindow(g_shell.hwndBar);
        g_shell.taskmanRegistered = true;
    }

    MINIMIZEDMETRICS mm = g_shell.hasSavedMinMetrics ? g_shell.savedMinMetrics : MINIMIZEDMETRICS{sizeof(MINIMIZEDMETRICS), 0, 0, 0, 0};
    mm.cbSize = sizeof(MINIMIZEDMETRICS);
    mm.iWidth = 0;
    mm.iArrange = ARW_HIDE | ARW_BOTTOMLEFT;
    SystemParametersInfoW(SPI_SETMINIMIZEDMETRICS, sizeof(MINIMIZEDMETRICS), &mm, SPIF_SENDCHANGE);

    // Reserve taskbar space via SPI_SETWORKAREA for either Top or Bottom taskbar
    RECT workArea = g_shell.taskbarOnTop
        ? RECT{0, g_shell.taskbarHeight, screenW, screenH}
        : RECT{0, 0, screenW, screenH - g_shell.taskbarHeight};
    SystemParametersInfoW(SPI_SETWORKAREA, 0, &workArea, SPIF_SENDCHANGE);

    if (g_shell.hwndDesktop) {
        int deskY = g_shell.taskbarOnTop ? g_shell.taskbarHeight : 0;
        SetWindowPos(g_shell.hwndDesktop, HWND_BOTTOM, 0, deskY, screenW, screenH - g_shell.taskbarHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = g_shell.hwndBar;
    if (!g_shell.appBarRegistered) {
        abd.uCallbackMessage = WM_USER + 10;
        SHAppBarMessage(ABM_NEW, &abd);
        g_shell.appBarRegistered = true;
    }
    if (g_shell.taskbarOnTop) {
        abd.uEdge = ABE_TOP;
        abd.rc = {0, 0, screenW, g_shell.taskbarHeight};
        SHAppBarMessage(ABM_QUERYPOS, &abd);
        abd.rc.bottom = abd.rc.top + g_shell.taskbarHeight;
        SHAppBarMessage(ABM_SETPOS, &abd);
        SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, 0, 0, screenW, g_shell.taskbarHeight, SWP_SHOWWINDOW);
    } else {
        abd.uEdge = ABE_BOTTOM;
        abd.rc = {0, screenH - g_shell.taskbarHeight, screenW, screenH};
        SHAppBarMessage(ABM_QUERYPOS, &abd);
        abd.rc.top = abd.rc.bottom - g_shell.taskbarHeight;
        SHAppBarMessage(ABM_SETPOS, &abd);
        SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, 0, screenH - g_shell.taskbarHeight, screenW, g_shell.taskbarHeight, SWP_SHOWWINDOW);
    }
}

void UpdateSystemStatsPill() {
    if (!g_shell.showStatsPill) return;
    auto ftToU64 = [](const FILETIME& ft) -> ULONGLONG {
        return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    };
    FILETIME ftIdle{}, ftKernel{}, ftUser{};
    if (GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) {
        ULONGLONG idle = ftToU64(ftIdle);
        ULONGLONG kern = ftToU64(ftKernel);
        ULONGLONG user = ftToU64(ftUser);
        if (g_shell.prevKernelTime != 0) {
            ULONGLONG dIdle = idle - g_shell.prevIdleTime;
            ULONGLONG dTotal = (kern - g_shell.prevKernelTime) + (user - g_shell.prevUserTime);
            if (dTotal > 0 && dTotal >= dIdle) {
                g_shell.cpuPercent = std::clamp<int>(static_cast<int>(((dTotal - dIdle) * 100ULL) / dTotal), 0, 100);
            }
        }
        g_shell.prevIdleTime = idle;
        g_shell.prevKernelTime = kern;
        g_shell.prevUserTime = user;
    }
    MEMORYSTATUSEX ms{sizeof(ms)};
    if (GlobalMemoryStatusEx(&ms)) {
        g_shell.ramPercent = std::clamp<int>(static_cast<int>(ms.dwMemoryLoad), 0, 100);
    }
    wchar_t sBuf[48]{};
    swprintf_s(sBuf, L"CPU %d%%  RAM %d%%", g_shell.cpuPercent, g_shell.ramPercent);
    g_shell.statsText = sBuf;
}

void UpdateTrayStrings(bool forceAll) {
    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t tBuf[32]{}, dBuf[32]{};
    if (g_shell.clock12Hour) {
        WORD hr12 = st.wHour % 12;
        if (hr12 == 0) hr12 = 12;
        const wchar_t* ampm = (st.wHour >= 12) ? L"PM" : L"AM";
        if (g_shell.clockShowSeconds) swprintf_s(tBuf, L"%u:%02u:%02u %s", hr12, st.wMinute, st.wSecond, ampm);
        else swprintf_s(tBuf, L"%u:%02u %s", hr12, st.wMinute, ampm);
    } else {
        if (g_shell.clockShowSeconds) swprintf_s(tBuf, L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
        else swprintf_s(tBuf, L"%02u:%02u", st.wHour, st.wMinute);
    }
    swprintf_s(dBuf, L"%02u/%02u", st.wMonth, st.wDay);
    g_shell.clockText = tBuf;
    g_shell.dateText = dBuf;

    if (g_shell.showStatsPill) UpdateSystemStatsPill();

    if (forceAll || (g_shell.trayPollTick++ % 5) == 0) {
        GetMasterVolume(g_shell.volPercent, g_shell.volMuted);
        MIB_IPFORWARDROW route{};
        g_shell.netOnline = (GetBestRoute(0x08080808UL, 0, &route) == NO_ERROR);
    }
}

void SyncTaskbarRefreshTimer() {
    if (!g_shell.hwndBar || !IsWindow(g_shell.hwndBar)) return;
    UINT desired = (g_shell.showStatsPill || g_shell.clockShowSeconds) ? 1000 : 2000;
    if (desired != g_shell.refreshIntervalMs) {
        g_shell.refreshIntervalMs = desired;
        SetTimer(g_shell.hwndBar, TIMER_REFRESH_ID, desired, nullptr);
    }
}

void InvalidateTaskbarSlot(HWND hwnd, int slotIdx) {
    if (!hwnd || slotIdx < 0 || static_cast<size_t>(slotIdx) >= g_shell.slots.size()) return;
    RECT r = g_shell.slots[static_cast<size_t>(slotIdx)].rc;
    InflateRect(&r, 2, 0);
    InvalidateRect(hwnd, &r, FALSE);
}

void UpdateTaskbarTooltips() {
    if (!g_shell.hwndTooltip || !g_shell.hwndBar) return;
    bool changed = (g_shell.lastTooltipState.size() != g_shell.slots.size());
    if (!changed) {
        for (size_t i = 0; i < g_shell.slots.size(); ++i) {
            const auto& pr = g_shell.lastTooltipState[i];
            if (!EqualRect(&pr.first, &g_shell.slots[i].rc) || pr.second != g_shell.slots[i].label) {
                changed = true;
                break;
            }
        }
    }
    if (!changed) return;

    g_shell.lastTooltipState.clear();
    g_shell.lastTooltipState.reserve(g_shell.slots.size());
    int count = static_cast<int>(SendMessageW(g_shell.hwndTooltip, TTM_GETTOOLCOUNT, 0, 0));
    for (int i = count - 1; i >= 0; --i) {
        TOOLINFOW ti{sizeof(ti)}; ti.hwnd = g_shell.hwndBar; ti.uId = static_cast<UINT_PTR>(i + 1);
        SendMessageW(g_shell.hwndTooltip, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
    for (size_t i = 0; i < g_shell.slots.size(); ++i) {
        g_shell.lastTooltipState.emplace_back(g_shell.slots[i].rc, g_shell.slots[i].label);
        if (g_shell.slots[i].label.empty()) continue;
        TOOLINFOW ti{sizeof(ti)};
        ti.uFlags = TTF_SUBCLASS; ti.hwnd = g_shell.hwndBar; ti.uId = static_cast<UINT_PTR>(i + 1);
        ti.rect = g_shell.slots[i].rc; ti.lpszText = const_cast<wchar_t*>(g_shell.slots[i].label.c_str());
        SendMessageW(g_shell.hwndTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
}

void RebuildTaskbarSlots(bool forceRebuild) {
    g_shell.shellDirty = false;
    RECT rc{}; GetClientRect(g_shell.hwndBar, &rc);
    int w = rc.right;
    if (w <= 0) return;

    // Prune dead tray icon owners
    for (auto it = g_shell.trayIcons.begin(); it != g_shell.trayIcons.end(); ) {
        if (it->ownerHwnd && !IsWindow(it->ownerHwnd)) {
            if (it->hIcon) DestroyIcon(it->hIcon);
            it = g_shell.trayIcons.erase(it);
        } else ++it;
    }

    HWND fg = GetForegroundWindow();
    struct LiveWin { HWND hwnd; DWORD pid; std::wstring title; std::wstring titleLower; std::wstring exeLower; std::wstring aumidLower; };
    std::vector<LiveWin> liveWindows;
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(hwnd)) return TRUE;
        if (hwnd == g_shell.hwndBar || hwnd == g_shell.hwndDesktop || hwnd == g_shell.hwndTrayHost ||
            hwnd == g_shell.hwndToast || hwnd == g_shell.hwndVolOsd || hwnd == g_shell.hwndHoverCard || hwnd == g_shell.hwndAltTab ||
            hwnd == g_shell.hwndStartPopup || hwnd == g_shell.hwndSearchPopup ||
            hwnd == g_shell.hwndClipPopup || hwnd == g_shell.hwndVolPopup ||
            hwnd == g_shell.hwndCalPopup || hwnd == g_shell.hwndRunDlg || hwnd == g_shell.hwndPowerDlg || hwnd == g_shell.hwndCustomize || hwnd == g_shellMenu.hwnd) return TRUE;
        LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (ex & WS_EX_TOOLWINDOW) return TRUE;
        if (GetWindow(hwnd, GW_OWNER) != nullptr && !(ex & WS_EX_APPWINDOW)) return TRUE;
        DWORD cloaked = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return TRUE;
        wchar_t title[128]{};
        if (InternalGetWindowText(hwnd, title, 128) <= 0) return TRUE;
        if (IsIconic(hwnd)) {
            RECT wr{};
            if (GetWindowRect(hwnd, &wr) && wr.left > -10000 && wr.top > -10000) {
                SetWindowPos(hwnd, nullptr, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            }
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        std::wstring tStr = title;
        reinterpret_cast<std::vector<LiveWin>*>(lp)->push_back(
            LiveWin{hwnd, pid, tStr, ToLower(tStr), GetCachedWindowExeInfo(hwnd).second, GetCachedWindowAumidLower(hwnd)});
        return TRUE;
    }, reinterpret_cast<LPARAM>(&liveWindows));

    std::wstring stateKey = std::to_wstring(w) + L"|" + std::to_wstring(g_shell.taskbarHeight) + L"|" + g_shell.clockText +
        L"|" + std::to_wstring(g_shell.volPercent) + L"|" + std::to_wstring(g_shell.volMuted) +
        L"|" + std::to_wstring(g_shell.netOnline) + L"|" + (g_shell.showStatsPill ? g_shell.statsText : L"") +
        L"|" + std::to_wstring(g_shell.centeredTaskbar) + L"|" + std::to_wstring(g_shell.themePreset) +
        L"|" + std::to_wstring(g_shell.taskbarIconSize) + L"|" + std::to_wstring(g_shell.taskbarIconGap) +
        L"|" + std::to_wstring(g_shell.trayIconSize) + L"|" + std::to_wstring(g_shell.trayIconGap) +
        L"|" + std::to_wstring(g_shell.fontSizePx) + L"|" + std::to_wstring(g_shell.accentColor) +
        L"|" + std::to_wstring(g_shell.customBgEnabled ? g_shell.customBgColor : 0) +
        L"|" + std::to_wstring(g_shell.taskbarOnTop) + L"|" + std::to_wstring(g_shell.indicatorStyle) +
        L"|" + std::to_wstring(reinterpret_cast<uintptr_t>(fg)) + L"|" + std::to_wstring(g_shell.pinnedApps.size()) +
        L"|" + std::to_wstring(g_shell.trayIcons.size());
    for (const auto& lw : liveWindows) stateKey += L";" + std::to_wstring(reinterpret_cast<uintptr_t>(lw.hwnd));
    if (!forceRebuild && stateKey == g_shell.lastStateKey) return;
    g_shell.lastStateKey = stateKey;

    for (auto it = g_shell.windowExeCache.begin(); it != g_shell.windowExeCache.end(); ) {
        if (!IsWindow(it->first)) it = g_shell.windowExeCache.erase(it);
        else ++it;
    }
    for (auto it = g_shell.windowAumidCache.begin(); it != g_shell.windowAumidCache.end(); ) {
        if (!IsWindow(it->first)) it = g_shell.windowAumidCache.erase(it);
        else ++it;
    }
    for (auto it = g_shell.windowIconCache.begin(); it != g_shell.windowIconCache.end(); ) {
        if (!IsWindow(it->first)) {
            g_shell.crispIconCache.erase(it->second);
            if (g_shell.windowIconOwned[it->first] && it->second) DestroyIcon(it->second);
            g_shell.windowIconOwned.erase(it->first);
            g_shell.windowIconFallbackTick.erase(it->first);
            it = g_shell.windowIconCache.erase(it);
        } else ++it;
    }
    g_shell.runningWinOrder.erase(
        std::remove_if(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), [](HWND h) { return !IsWindow(h); }),
        g_shell.runningWinOrder.end());

    g_shell.slots.clear();
    int x = 4;
    const int icPx = std::clamp<int>(g_shell.taskbarIconSize, 18, 34);
    const int icGap = std::clamp<int>(g_shell.taskbarIconGap, 0, 12);
    const int iconBtnW = std::max<int>(30, icPx + 12);
    const int trayIcPx = std::clamp<int>(g_shell.trayIconSize, 14, 22);
    const int trayStep = std::max<int>(18, trayIcPx + std::clamp<int>(g_shell.trayIconGap, 0, 12));

    if (g_shell.enableStartMenu) { g_shell.slots.push_back(BarSlot{BarSlotKind::Start, {x, 0, x + iconBtnW, g_shell.taskbarHeight}, L"Start (Win)"}); x += iconBtnW + icGap; }
    if (g_shell.enableQuickSearch && g_shell.showSearchBtn) { g_shell.slots.push_back(BarSlot{BarSlotKind::Search, {x, 0, x + iconBtnW, g_shell.taskbarHeight}, L"Quick Search (Ctrl+Space)"}); x += iconBtnW + icGap; }
    if (g_shell.showFilesBtn) { g_shell.slots.push_back(BarSlot{BarSlotKind::Files, {x, 0, x + iconBtnW, g_shell.taskbarHeight}, L"ExplorerBai (Win+E)"}); x += iconBtnW + icGap; }
    if (g_shell.enableClipBai && g_shell.showClipBtn) { g_shell.slots.push_back(BarSlot{BarSlotKind::Clip, {x, 0, x + iconBtnW, g_shell.taskbarHeight}, L"ClipBai (Ctrl+Shift+B)"}); x += iconBtnW + icGap + 1; }
    x += 2;

    std::vector<int> visibleTrayIndices;
    std::unordered_set<std::wstring> seenTrayKeys;
    for (int i = static_cast<int>(g_shell.trayIcons.size()) - 1; i >= 0; --i) {
        auto& ti = g_shell.trayIcons[static_cast<size_t>(i)];
        ti.rc = {};
        if (ti.hidden || !ti.hIcon) continue;
        DWORD pid = ti.ownerPid;
        if (pid == 0 && ti.ownerHwnd && IsWindow(ti.ownerHwnd)) GetWindowThreadProcessId(ti.ownerHwnd, &pid);
        std::wstring exeKey = ti.ownerExeLower;
        if (exeKey.empty() && ti.ownerHwnd && IsWindow(ti.ownerHwnd)) {
            exeKey = ExeBaseNameLower(GetWindowProcessExePath(ti.ownerHwnd));
            ti.ownerExeLower = exeKey;
        }
        std::wstring dedupKey;
        if (!exeKey.empty() && exeKey != L"svchost" && exeKey != L"rundll32" && exeKey != L"explorer") {
            dedupKey = L"exe:" + exeKey;
        } else if (pid != 0) {
            dedupKey = L"pid:" + std::to_wstring(pid);
        } else {
            dedupKey = L"hw:" + std::to_wstring(reinterpret_cast<uintptr_t>(ti.ownerHwnd)) + L"|" + std::to_wstring(ti.uID);
        }
        if (!seenTrayKeys.insert(dedupKey).second) continue;
        visibleTrayIndices.push_back(i);
    }
    int clockW = (g_shell.clock12Hour && g_shell.clockShowSeconds) ? 104
               : ((g_shell.clock12Hour || g_shell.clockShowSeconds) ? 88 : 74);
    int trayRightX = w - 12;
    if (g_shell.enableTrayFlyouts) trayRightX -= (clockW + 52);
    int trayAppsW = static_cast<int>(visibleTrayIndices.size()) * trayStep + 6;
    int statsW = g_shell.showStatsPill ? 114 : 0;
    int rightLimit = trayRightX - trayAppsW - statsW;

    auto matchesPinned = [](const PinnedItem& pin, const LiveWin& lw) -> bool {
        // 1. Exact AppUserModelID match (stock Windows taskbar grouping)
        if (!pin.aumidLower.empty() && !lw.aumidLower.empty() && pin.aumidLower == lw.aumidLower) return true;
        // 2. Resolved .lnk target executable or pinned executable match (for non-generic apps)
        if (!pin.targetExeLower.empty() && !IsGenericRuntimeExe(pin.targetExeLower) && lw.exeLower == pin.targetExeLower) return true;
        if (!pin.exeLower.empty() && !IsGenericRuntimeExe(pin.exeLower) && lw.exeLower == pin.exeLower) return true;
        // 3. Title / shortcut name match (merges PySide6/Python/Electron/Batch launchers like GamesBai Launcher!)
        if (pin.nameLower.size() >= 4 && !lw.titleLower.empty()) {
            if (lw.titleLower.find(pin.nameLower) != std::wstring::npos) return true;
            if (lw.titleLower.size() >= 4 && pin.nameLower.find(lw.titleLower) != std::wstring::npos) return true;
            // Match primary token (e.g. "gamesbai" from "gamesbai launcher") when target is a generic runtime or .lnk
            size_t sp = pin.nameLower.find(L' ');
            if (sp != std::wstring::npos && sp >= 5) {
                std::wstring firstTok = pin.nameLower.substr(0, sp);
                if (lw.titleLower.find(firstTok) != std::wstring::npos &&
                    (IsGenericRuntimeExe(lw.exeLower) || IsGenericRuntimeExe(pin.targetExeLower) || lw.exeLower.find(firstTok) != std::wstring::npos)) {
                    return true;
                }
            }
        }
        return false;
    };

    std::vector<bool> winMatched(liveWindows.size(), false);
    for (const auto& pin : g_shell.pinnedApps) {
        if (x + iconBtnW > rightLimit) break;
        HWND matchedHwnd = nullptr;
        std::wstring lbl = pin.name;
        bool anyActive = false;
        std::vector<HWND> grp;
        for (size_t wi = 0; wi < liveWindows.size(); ++wi) {
            if (!winMatched[wi] && matchesPinned(pin, liveWindows[wi])) {
                winMatched[wi] = true;
                grp.push_back(liveWindows[wi].hwnd);
                bool isFg = (liveWindows[wi].hwnd == fg);
                if (!matchedHwnd || isFg) {
                    matchedHwnd = liveWindows[wi].hwnd;
                    lbl = liveWindows[wi].title;
                }
                if (isFg) anyActive = true;
            }
        }
        BarSlot slot{BarSlotKind::AppIcon, {x, 0, x + iconBtnW, g_shell.taskbarHeight},
            lbl, pin.path, matchedHwnd, pin.hIcon, true, matchedHwnd != nullptr, anyActive, -1, std::move(grp)};
        g_shell.slots.push_back(std::move(slot));
        x += iconBtnW + icGap;
    }

    struct UnpinnedGroup { size_t repWi = 0; bool anyActive = false; std::vector<HWND> hwnds; };
    std::unordered_map<std::wstring, UnpinnedGroup> groups;
    for (size_t wi = 0; wi < liveWindows.size(); ++wi) {
        if (winMatched[wi]) continue;
        const auto& lw = liveWindows[wi];
        std::wstring groupKey;
        if (!lw.aumidLower.empty()) groupKey = L"a:" + lw.aumidLower;
        else if (!lw.exeLower.empty() && !IsGenericRuntimeExe(lw.exeLower)) groupKey = L"e:" + lw.exeLower;
        else if (lw.pid != 0) groupKey = L"p:" + std::to_wstring(lw.pid);
        else groupKey = L"h:" + std::to_wstring(reinterpret_cast<uintptr_t>(lw.hwnd));

        auto git = groups.find(groupKey);
        if (git != groups.end()) {
            git->second.hwnds.push_back(lw.hwnd);
            if (lw.hwnd == fg) { git->second.repWi = wi; git->second.anyActive = true; }
            continue;
        }
        groups.emplace(groupKey, UnpinnedGroup{wi, lw.hwnd == fg, {lw.hwnd}});
    }

    std::vector<UnpinnedGroup> orderedGroups;
    orderedGroups.reserve(groups.size());
    for (auto& [k, grp] : groups) {
        HWND repH = liveWindows[grp.repWi].hwnd;
        if (std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), repH) == g_shell.runningWinOrder.end()) {
            g_shell.runningWinOrder.push_back(repH);
        }
        orderedGroups.push_back(std::move(grp));
    }
    std::sort(orderedGroups.begin(), orderedGroups.end(), [&](const UnpinnedGroup& a, const UnpinnedGroup& b) {
        auto ia = std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), liveWindows[a.repWi].hwnd);
        auto ib = std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), liveWindows[b.repWi].hwnd);
        return ia < ib;
    });

    for (auto& grp : orderedGroups) {
        if (x + iconBtnW > rightLimit) break;
        const auto& lw = liveWindows[grp.repWi];
        BarSlot slot{BarSlotKind::AppIcon, {x, 0, x + iconBtnW, g_shell.taskbarHeight},
            lw.title, GetCachedWindowExeInfo(lw.hwnd).first, lw.hwnd, ExtractIconForWindow(lw.hwnd), false, true, grp.anyActive, -1, std::move(grp.hwnds)};
        g_shell.slots.push_back(std::move(slot));
        x += iconBtnW + icGap;
    }

    // Center left/app slots cleanly when CenteredTaskbar is enabled (never colliding with right tray/stats!)
    if (g_shell.centeredTaskbar && !g_shell.slots.empty()) {
        int leftStart = static_cast<int>(g_shell.slots.front().rc.left);
        int leftEnd = static_cast<int>(g_shell.slots.back().rc.right);
        int blockW = leftEnd - leftStart;
        int desiredX = (w - blockW) / 2;
        int maxAllowedX = std::max<int>(4, rightLimit - blockW - 6);
        int shiftX = std::clamp<int>(desiredX, 4, maxAllowedX) - leftStart;
        if (shiftX > 0) {
            for (auto& s : g_shell.slots) {
                s.rc.left += shiftX;
                s.rc.right += shiftX;
            }
            x = leftEnd + shiftX;
        }
    }

    int tx = trayRightX - trayStep;
    for (int i : visibleTrayIndices) {
        auto& ti = g_shell.trayIcons[static_cast<size_t>(i)];
        if (tx < x + 6) break;
        ti.rc = {tx, 0, tx + trayStep, g_shell.taskbarHeight};
        std::wstring tip = ti.tip.empty() ? L"Tray App" : ti.tip;
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayApp, {tx, 0, tx + trayStep, g_shell.taskbarHeight}, tip, L"", nullptr, ti.hIcon, false, false, false, i});
        tx -= trayStep;
    }

    if (g_shell.showStatsPill && tx - 108 >= x + 4) {
        int pillR = tx + trayStep - 4;
        int pillL = pillR - 108;
        g_shell.slots.push_back(BarSlot{BarSlotKind::StatsPill, {pillL, 0, pillR, g_shell.taskbarHeight}, L"Click to open Task Manager"});
    }

    g_shell.slots.push_back(BarSlot{BarSlotKind::ShowDesktop, {w - 10, 0, w, g_shell.taskbarHeight}, L"Show Desktop"});

    if (g_shell.enableTrayFlyouts) {
        int clkL = w - 12 - clockW;
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayClock, {clkL, 0, w - 12, g_shell.taskbarHeight}, g_shell.clockText + L" " + g_shell.dateText});
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayVol, {clkL - 24, 0, clkL, g_shell.taskbarHeight}, g_shell.volMuted ? L"Muted" : (L"Volume: " + std::to_wstring(g_shell.volPercent) + L"%")});
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayNet, {clkL - 48, 0, clkL - 24, g_shell.taskbarHeight}, g_shell.netOnline ? L"Open Network Connections" : L"Network: Offline (Click for Connections)"});
    }

    UpdateTaskbarTooltips();
    InvalidateRect(g_shell.hwndBar, nullptr, FALSE);
}

void RefreshTaskbarVolumeOnly() {
    if (!g_shell.hwndBar || !IsWindow(g_shell.hwndBar)) return;
    std::wstring lbl = g_shell.volMuted ? L"Muted" : (L"Volume: " + std::to_wstring(g_shell.volPercent) + L"%");
    for (auto& s : g_shell.slots) {
        if (s.kind == BarSlotKind::TrayVol) {
            s.label = lbl;
            break;
        }
    }
    if (IsWindowVisible(g_shell.hwndBar)) {
        InvalidateRect(g_shell.hwndBar, nullptr, FALSE);
    }
}

void FreeTaskbarBackBuffer() {
    if (g_shell.barBufDC) {
        if (g_shell.barBufOld) SelectObject(g_shell.barBufDC, g_shell.barBufOld);
        DeleteDC(g_shell.barBufDC);
        g_shell.barBufDC = nullptr;
        g_shell.barBufOld = nullptr;
    }
    if (g_shell.barBufBmp) { DeleteObject(g_shell.barBufBmp); g_shell.barBufBmp = nullptr; }
    g_shell.barBufW = g_shell.barBufH = 0;
}

void PaintTaskbar(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.barBufDC || g_shell.barBufW != w || g_shell.barBufH != h) {
        FreeTaskbarBackBuffer();
        g_shell.barBufDC = CreateCompatibleDC(hdc);
        g_shell.barBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.barBufOld = SelectObject(g_shell.barBufDC, g_shell.barBufBmp);
        g_shell.barBufW = w;
        g_shell.barBufH = h;
    }
    HDC memDC = g_shell.barBufDC;

    if (!g_shell.hBarBgBrush) RebuildShellThemeBrushes();
    if (g_shell.hBarBgBrush) FillRect(memDC, &rc, g_shell.hBarBgBrush);
    HGDIOBJ oldPen = g_shell.hBorderPen ? SelectObject(memDC, g_shell.hBorderPen) : nullptr;
    int edgeY = g_shell.taskbarOnTop ? (h - 1) : 0;
    MoveToEx(memDC, 0, edgeY, nullptr); LineTo(memDC, w, edgeY);
    if (oldPen) SelectObject(memDC, oldPen);

    SetBkMode(memDC, TRANSPARENT);

    {
        Gdiplus::Graphics g(memDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_shell.slots.size(); ++i) {
            const auto& s = g_shell.slots[i];
            bool hovered = (static_cast<int>(i) == g_shell.hoverIndex);

            if (hovered || s.isActive) {
                Gdiplus::GraphicsPath hp;
                AddRoundedRectPath(hp, static_cast<float>(s.rc.left + 1), 4.0f,
                    static_cast<float>(s.rc.right - s.rc.left - 2), static_cast<float>(h - 8), 6.0f);
                Gdiplus::SolidBrush fill(hovered ? GdipColor(ShellHoverColor(), 255) : GdipColor(ShellSurfaceColor(), 255));
                Gdiplus::Pen border(hovered ? GdipAccent(140) : GdipColor(ShellBorderColor(), 255), 1.0f);
                g.FillPath(&fill, &hp);
                g.DrawPath(&border, &hp);
            }

            float cx = (s.rc.left + s.rc.right) * 0.5f;
            float cy = h * 0.5f;

            if (s.kind == BarSlotKind::Start) {
                Gdiplus::SolidBrush wBr(hovered ? GdipAccent(255) : Gdiplus::Color(255, 232, 240, 248));
                float sz = 7.2f, gap = 1.8f;
                const float ox[4] = {-sz - gap * 0.5f, gap * 0.5f, -sz - gap * 0.5f, gap * 0.5f};
                const float oy[4] = {-sz - gap * 0.5f, -sz - gap * 0.5f, gap * 0.5f, gap * 0.5f};
                for (int q = 0; q < 4; ++q) {
                    Gdiplus::GraphicsPath qp;
                    AddRoundedRectPath(qp, cx + ox[q], cy + oy[q], sz, sz, 1.5f);
                    g.FillPath(&wBr, &qp);
                }
            } else if (s.kind == BarSlotKind::Search) {
                Gdiplus::Pen p(hovered ? GdipAccent(255) : Gdiplus::Color(255, 220, 232, 244), 1.95f);
                p.SetStartCap(Gdiplus::LineCapRound); p.SetEndCap(Gdiplus::LineCapRound);
                g.DrawEllipse(&p, cx - 7.4f, cy - 7.4f, 11.6f, 11.6f);
                g.DrawLine(&p, cx + 2.6f, cy + 2.6f, cx + 7.8f, cy + 7.8f);
            } else if (s.kind == BarSlotKind::Files) {
                Gdiplus::SolidBrush fTab(Gdiplus::Color(255, 224, 174, 52));
                Gdiplus::SolidBrush fBody(Gdiplus::Color(255, 246, 202, 78));
                Gdiplus::GraphicsPath tp, bp;
                AddRoundedRectPath(tp, cx - 9.4f, cy - 7.2f, 8.2f, 4.8f, 1.6f);
                AddRoundedRectPath(bp, cx - 9.4f, cy - 4.4f, 18.8f, 11.6f, 2.2f);
                g.FillPath(&fTab, &tp);
                g.FillPath(&fBody, &bp);
            } else if (s.kind == BarSlotKind::Clip) {
                Gdiplus::Pen p(hovered ? Gdiplus::Color(255, 64, 218, 255) : GdipAccent(255), 1.75f);
                p.SetLineJoin(Gdiplus::LineJoinRound);
                Gdiplus::GraphicsPath bp, cp;
                AddRoundedRectPath(bp, cx - 6.3f, cy - 5.6f, 12.6f, 13.2f, 2.2f);
                AddRoundedRectPath(cp, cx - 3.0f, cy - 8.2f, 6.0f, 3.6f, 1.3f);
                g.DrawPath(&p, &bp);
                g.DrawPath(&p, &cp);
            } else if (s.kind == BarSlotKind::AppIcon && s.hIcon) {
                bool isBeingDragged = (g_shell.barDragging && static_cast<int>(i) == g_shell.barDragSlotIdx);
                if (isBeingDragged) {
                    Gdiplus::GraphicsPath dp;
                    AddRoundedRectPath(dp, static_cast<float>(s.rc.left + 2), 4.0f,
                        static_cast<float>(s.rc.right - s.rc.left - 4), static_cast<float>(h - 8), 7.0f);
                    Gdiplus::Pen dPen(GdipAccent(220), 1.5f);
                    g.DrawPath(&dPen, &dp);
                }
                int appIc = std::clamp<int>(g_shell.taskbarIconSize, 18, std::min<int>(34, h - 10));
                int halfIc = appIc / 2;
                if (Gdiplus::Bitmap* crisp = GetCachedCrispIcon(s.hIcon, appIc)) {
                    g.DrawImage(crisp, static_cast<int>(cx) - halfIc, static_cast<int>(cy) - halfIc, appIc, appIc);
                } else {
                    DrawIconEx(memDC, static_cast<int>(cx) - halfIc, static_cast<int>(cy) - halfIc, s.hIcon, appIc, appIc, 0, nullptr, DI_NORMAL);
                }
                if (s.isRunning) {
                    Gdiplus::SolidBrush ind(s.isActive ? GdipAccent(255) : Gdiplus::Color(255, 138, 152, 174));
                    float iy = g_shell.taskbarOnTop ? 1.2f : static_cast<float>(h - 4);
                    if (g_shell.indicatorStyle == 1) {
                        float r = s.isActive ? 2.4f : 1.7f;
                        float dy = g_shell.taskbarOnTop ? 3.5f : static_cast<float>(h - 3.5f);
                        g.FillEllipse(&ind, cx - r, dy - r, r * 2.0f, r * 2.0f);
                    } else if (g_shell.indicatorStyle == 2) {
                        float iw = static_cast<float>(s.rc.right - s.rc.left - 8);
                        Gdiplus::GraphicsPath ip;
                        AddRoundedRectPath(ip, cx - iw * 0.5f, iy, iw, s.isActive ? 2.8f : 2.0f, 1.2f);
                        g.FillPath(&ind, &ip);
                    } else {
                        float iw = s.isActive ? 22.0f : 11.0f;
                        Gdiplus::GraphicsPath ip;
                        AddRoundedRectPath(ip, cx - iw * 0.5f, iy, iw, 2.8f, 1.4f);
                        g.FillPath(&ind, &ip);
                    }
                }
            } else if (s.kind == BarSlotKind::TrayApp && s.hIcon) {
                int tIc = std::clamp<int>(g_shell.trayIconSize, 14, std::min<int>(22, h - 12));
                DrawIconEx(memDC, static_cast<int>(cx) - tIc / 2, static_cast<int>(cy) - tIc / 2, s.hIcon, tIc, tIc, 0, nullptr, DI_NORMAL);
            } else if (s.kind == BarSlotKind::StatsPill) {
                Gdiplus::GraphicsPath sp;
                AddRoundedRectPath(sp, static_cast<float>(s.rc.left + 2), 6.0f,
                    static_cast<float>(s.rc.right - s.rc.left - 4), static_cast<float>(h - 12), 6.0f);
                Gdiplus::SolidBrush sBg(hovered ? Gdiplus::Color(255, 36, 46, 62) : (g_shell.oledTheme ? Gdiplus::Color(255, 14, 17, 23) : Gdiplus::Color(255, 24, 30, 42)));
                Gdiplus::Pen sBd(hovered ? GdipAccent(255) : Gdiplus::Color(255, 42, 52, 70), 1.0f);
                g.FillPath(&sBg, &sp);
                g.DrawPath(&sBd, &sp);
                SelectObject(memDC, g_shell.hSmallFont);
                SetTextColor(memDC, RGB(188, 212, 234));
                RECT stRc{s.rc.left + 4, 0, s.rc.right - 4, h};
                DrawTextW(memDC, g_shell.statsText.c_str(), -1, &stRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            } else if (s.kind == BarSlotKind::TrayNet) {
                Gdiplus::Color col = g_shell.netOnline ? Gdiplus::Color(255, 224, 236, 248) : Gdiplus::Color(255, 235, 92, 102);
                Gdiplus::Pen p(col, 1.5f);
                p.SetStartCap(Gdiplus::LineCapRound); p.SetEndCap(Gdiplus::LineCapRound);
                Gdiplus::GraphicsPath mp;
                AddRoundedRectPath(mp, cx - 6.2f, cy - 5.4f, 12.4f, 8.2f, 1.6f);
                g.DrawPath(&p, &mp);
                g.DrawLine(&p, cx, cy + 3.0f, cx, cy + 5.4f);
                g.DrawLine(&p, cx - 3.6f, cy + 5.4f, cx + 3.6f, cy + 5.4f);
                if (!g_shell.netOnline) g.DrawLine(&p, cx - 5.2f, cy - 5.0f, cx + 5.2f, cy + 5.0f);
            } else if (s.kind == BarSlotKind::TrayVol) {
                Gdiplus::Color col = g_shell.volMuted ? Gdiplus::Color(255, 235, 95, 105) : Gdiplus::Color(255, 224, 236, 248);
                Gdiplus::SolidBrush sb(col);
                Gdiplus::PointF spk[6] = {
                    {cx - 6.8f, cy - 2.4f}, {cx - 3.6f, cy - 2.4f}, {cx + 0.8f, cy - 5.8f},
                    {cx + 0.8f, cy + 5.8f}, {cx - 3.6f, cy + 2.4f}, {cx - 6.8f, cy + 2.4f}
                };
                g.FillPolygon(&sb, spk, 6);
                Gdiplus::Pen p(col, 1.45f);
                p.SetStartCap(Gdiplus::LineCapRound); p.SetEndCap(Gdiplus::LineCapRound);
                if (g_shell.volMuted) {
                    g.DrawLine(&p, cx + 3.0f, cy - 2.5f, cx + 7.4f, cy + 2.5f);
                    g.DrawLine(&p, cx + 7.4f, cy - 2.5f, cx + 3.0f, cy + 2.5f);
                } else {
                    if (g_shell.volPercent > 0) g.DrawArc(&p, cx - 0.3f, cy - 3.2f, 5.2f, 6.4f, -48.0f, 96.0f);
                    if (g_shell.volPercent > 45) g.DrawArc(&p, cx + 0.4f, cy - 5.6f, 7.2f, 11.2f, -52.0f, 104.0f);
                }
            } else if (s.kind == BarSlotKind::TrayClock) {
                float ix = static_cast<float>(s.rc.left + 4);
                Gdiplus::Pen p(GdipAccent(255), 1.4f);
                Gdiplus::GraphicsPath cp;
                AddRoundedRectPath(cp, ix, cy - 5.6f, 11.6f, 11.2f, 1.8f);
                g.DrawPath(&p, &cp);
                g.DrawLine(&p, ix, cy - 2.0f, ix + 11.6f, cy - 2.0f);

                SelectObject(memDC, g_shell.hSmallFont);
                int midY = h / 2;
                SetTextColor(memDC, RGB(236, 242, 248));
                RECT tRc{s.rc.left + 18, 2, s.rc.right - 2, midY};
                RECT dRc{s.rc.left + 18, midY, s.rc.right - 2, h - 2};
                DrawTextW(memDC, g_shell.clockText.c_str(), -1, &tRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SetTextColor(memDC, RGB(155, 168, 185));
                DrawTextW(memDC, g_shell.dateText.c_str(), -1, &dRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            } else if (s.kind == BarSlotKind::ShowDesktop) {
                Gdiplus::Pen p(hovered ? GdipAccent(255) : Gdiplus::Color(255, 62, 74, 94), 1.6f);
                g.DrawLine(&p, static_cast<float>(s.rc.left), 7.0f, static_cast<float>(s.rc.left), static_cast<float>(h - 7));
            }
        }
    }

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
}


void OpenOrToggleStartMenu() {
    if (!g_shell.hwndBar || !g_shell.hwndStartPopup) return;
    g_shell.idleTrimTicks = 0;
    g_shell.idleTrimmed = false;
    ShowTaskbarImmediately();
    if (!g_shell.shortcutsLoaded && !g_shell.shortcutsLoading) StartAsyncShortcutPreload();
    RECT barRc{}; GetWindowRect(g_shell.hwndBar, &barRc);
    int startX = 4;
    for (const auto& sl : g_shell.slots) {
        if (sl.kind == BarSlotKind::Start) {
            startX = std::max<int>(4, static_cast<int>(barRc.left) + static_cast<int>(sl.rc.left));
            break;
        }
    }
    int maxLeft = std::max<int>(4, static_cast<int>(barRc.right) - 344);
    startX = std::clamp<int>(startX, 4, maxLeft);
    SetWindowTextW(g_shell.startSearchEdit, L"");
    FilterStartApps(false);
    TogglePopup(g_shell.hwndStartPopup, startX, ComputePopupYForTaskbar(barRc, 460, 4), 340, 460);
    if (IsWindowVisible(g_shell.hwndStartPopup)) {
        SetFocus(g_shell.startSearchEdit);
    }
}

void TriggerSlotAction(const BarSlot& s, bool isRightClick) {
    g_shell.idleTrimTicks = 0;
    g_shell.idleTrimmed = false;
    RECT barRc{}; GetWindowRect(g_shell.hwndBar, &barRc);
    switch (s.kind) {
        case BarSlotKind::Start:
            OpenOrToggleStartMenu();
            break;
        case BarSlotKind::Search:
            if (!g_shell.shortcutsLoaded && !g_shell.shortcutsLoading) StartAsyncShortcutPreload();
            SetWindowTextW(g_shell.searchEdit, L"");
            FilterQuickSearch();
            TogglePopup(g_shell.hwndSearchPopup, 48, ComputePopupYForTaskbar(barRc, 344, 4), 384, 344);
            SetFocus(g_shell.searchEdit);
            break;
        case BarSlotKind::Files:
            OpenExplorerWindow();
            break;
        case BarSlotKind::Clip: {
            HWND fg = GetForegroundWindow();
            if (fg && fg != g_shell.hwndBar && fg != g_shell.hwndClipPopup) g_shell.prevForegroundHwnd = fg;
            RefreshClipListUI();
            TogglePopup(g_shell.hwndClipPopup, 140, ComputePopupYForTaskbar(barRc, 316, 4), 362, 316);
            SetFocus(g_shell.clipList);
            break;
        }
        case BarSlotKind::AppIcon:
            if (s.isRunning && IsWindow(s.targetHwnd)) {
                if (!IsIconic(s.targetHwnd) && GetForegroundWindow() == s.targetHwnd) {
                    ShowWindowAsync(s.targetHwnd, SW_MINIMIZE);
                } else {
                    ActivateWindowCleanly(s.targetHwnd);
                }
            } else if (!s.path.empty()) {
                LaunchPath(s.path);
            }
            break;
        case BarSlotKind::TrayApp:
            if (s.trayIdx >= 0 && static_cast<size_t>(s.trayIdx) < g_shell.trayIcons.size()) {
                const auto& ti = g_shell.trayIcons[static_cast<size_t>(s.trayIdx)];
                if (ti.ownerHwnd && IsWindow(ti.ownerHwnd) && ti.callbackMsg) {
                    POINT pt{}; GetCursorPos(&pt);
                    DWORD ownerPid = 0;
                    GetWindowThreadProcessId(ti.ownerHwnd, &ownerPid);
                    if (ownerPid) AllowSetForegroundWindow(ownerPid);
                    SetForegroundWindow(ti.ownerHwnd);

                    if (ti.uVersion >= NOTIFYICON_VERSION_4) {
                        WPARAM anchor = MAKEWPARAM(static_cast<WORD>(pt.x), static_cast<WORD>(pt.y));
                        WORD idWord = static_cast<WORD>(ti.uID & 0xFFFF);
                        PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_MOUSEMOVE, idWord));
                        if (isRightClick) {
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_RBUTTONDOWN, idWord));
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_RBUTTONUP, idWord));
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_CONTEXTMENU, idWord));
                        } else {
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_LBUTTONDOWN, idWord));
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_LBUTTONUP, idWord));
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(NIN_SELECT, idWord));
                        }
                    } else {
                        PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_MOUSEMOVE);
                        if (isRightClick) {
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_RBUTTONDOWN);
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_RBUTTONUP);
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_CONTEXTMENU);
                        } else {
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_LBUTTONDOWN);
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_LBUTTONUP);
                        }
                    }
                }
            }
            break;
        case BarSlotKind::StatsPill:
            LaunchPath(L"taskmgr.exe");
            break;
        case BarSlotKind::ShowDesktop: {
            CloseAllPopups();
            std::vector<HWND> toMinimize;
            EnumWindows([](HWND h, LPARAM lp) -> BOOL {
                if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
                if (h == g_shell.hwndBar || h == g_shell.hwndDesktop || h == g_shell.hwndTrayHost) return TRUE;
                LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
                if (ex & WS_EX_TOOLWINDOW) return TRUE;
                wchar_t t[32]{};
                if (InternalGetWindowText(h, t, 32) <= 0) return TRUE;
                reinterpret_cast<std::vector<HWND>*>(lp)->push_back(h);
                return TRUE;
            }, reinterpret_cast<LPARAM>(&toMinimize));

            if (!toMinimize.empty()) {
                g_shell.minimizedByShowDesktop = toMinimize;
                for (HWND h : toMinimize) ShowWindow(h, SW_MINIMIZE);
            } else if (!g_shell.minimizedByShowDesktop.empty()) {
                for (HWND h : g_shell.minimizedByShowDesktop) if (IsWindow(h)) ShowWindow(h, SW_RESTORE);
                g_shell.minimizedByShowDesktop.clear();
            }
            break;
        }
        case BarSlotKind::TrayVol: {
            if (isRightClick) {
                POINT scr{}; GetCursorPos(&scr);
                ShowShellDarkMenu(g_shell.hwndBar, scr, {
                    {IDM_VOL_MUTE_TOGGLE, ShellMenuGlyph::Sound, g_shell.volMuted ? L"Unmute Audio" : L"Mute Audio"},
                    {IDM_VOL_MIXER,       ShellMenuGlyph::Hub,   L"Volume Mixer"},
                    {IDM_VOL_SOUNDS,      ShellMenuGlyph::Props, L"Sound Settings"},
                }, {}, 176);
            } else {
                GetMasterVolume(g_shell.volPercent, g_shell.volMuted);
                RefreshAudioOutputDevices();
                RefreshAppAudioSessions();
                const int fw = 268;
                int fh = ComputeVolumeFlyoutHeight();
                // Anchor directly beside/above the Sound icon (leaving Clock completely clear!)
                int anchorRight = static_cast<int>(barRc.left) + static_cast<int>(s.rc.right) + 8;
                int popupX = std::clamp<int>(anchorRight - fw, 8, std::max<int>(8, static_cast<int>(barRc.right) - fw - 8));
                int popupY = ComputePopupYForTaskbar(barRc, fh, 6);
                TogglePopup(g_shell.hwndVolPopup, popupX, popupY, fw, fh);
                if (IsWindowVisible(g_shell.hwndVolPopup)) {
                    InvalidateRect(g_shell.hwndVolPopup, nullptr, FALSE);
                } else {
                    ClearAppAudioSessions();
                }
            }
            break;
        }
        case BarSlotKind::TrayClock:
            if (isRightClick) {
                POINT scr{}; GetCursorPos(&scr);
                ShowShellDarkMenu(g_shell.hwndBar, scr, {
                    {IDM_CLK_ADJUST,  ShellMenuGlyph::Clock,   L"Date & Time Settings"},
                    {IDM_CLK_COPY,    ShellMenuGlyph::Copy,    L"Copy Date & Time"},
                    {0},
                    {IDM_CLK_TASKMGR, ShellMenuGlyph::TaskMgr, L"Task Manager"},
                }, {}, 184);
            } else {
                SYSTEMTIME st{}; GetLocalTime(&st);
                g_shell.calYear = st.wYear; g_shell.calMonth = st.wMonth;
                TogglePopup(g_shell.hwndCalPopup, barRc.right - 270, ComputePopupYForTaskbar(barRc, 248, 4), 265, 248);
                InvalidateRect(g_shell.hwndCalPopup, nullptr, FALSE);
            }
            break;
        case BarSlotKind::TrayNet:
            if (isRightClick) {
                POINT scr{}; GetCursorPos(&scr);
                ShowShellDarkMenu(g_shell.hwndBar, scr, {
                    {IDM_NET_NCPA, ShellMenuGlyph::Net, L"Network Connections"},
                }, {}, 184);
            } else {
                CloseAllPopups();
                LaunchControlApplet(L"ncpa.cpl");
            }
            break;
    }
}

void ShowTaskbarImmediately() {
    if (!g_shell.hwndBar || !IsWindow(g_shell.hwndBar)) return;
    if (g_shell.hiddenForFullscreen || !IsWindowVisible(g_shell.hwndBar)) {
        g_shell.hiddenForFullscreen = false;
        ShowWindow(g_shell.hwndBar, SW_SHOWNOACTIVATE);
        SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        UpdateWindow(g_shell.hwndBar);
    }
}

void CALLBACK ForegroundEventProc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    if (g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
        PostMessageW(g_shell.hwndBar, WM_SHELLBAI_FG_CHANGED, 0, 0);
    }
}

bool IsWindowFullscreenOnPrimary(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return false;
    if (hwnd == g_shell.hwndBar || hwnd == g_shell.hwndDesktop || hwnd == g_shell.hwndTrayHost ||
        hwnd == g_shell.hwndVolOsd || hwnd == g_shell.hwndHoverCard || hwnd == g_shell.hwndToast || hwnd == g_shell.hwndAltTab ||
        hwnd == g_shell.hwndStartPopup || hwnd == g_shell.hwndSearchPopup || hwnd == g_shell.hwndClipPopup ||
        hwnd == g_shell.hwndVolPopup || hwnd == g_shell.hwndCalPopup || hwnd == g_shell.hwndRunDlg ||
        hwnd == g_shell.hwndPowerDlg || hwnd == g_shell.hwndCustomize || hwnd == g_shellMenu.hwnd) return false;

    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    if (_wcsicmp(cls, L"Progman") == 0 || _wcsicmp(cls, L"WorkerW") == 0 ||
        _wcsicmp(cls, L"ShellBaiDesktopHost") == 0 || _wcsicmp(cls, L"Shell_TrayWnd") == 0) return false;

    HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(hMon, &mi) || !(mi.dwFlags & MONITORINFOF_PRIMARY)) return false;

    RECT wr{};
    bool gotRect = SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr)));
    if (!gotRect) gotRect = (GetWindowRect(hwnd, &wr) != FALSE);
    if (!gotRect) return false;

    // Must cover the full physical primary monitor (including the taskbar area beyond rcWork)
    bool coversMonitor = (wr.left <= mi.rcMonitor.left + 2 && wr.top <= mi.rcMonitor.top + 2 &&
                          wr.right >= mi.rcMonitor.right - 2 && wr.bottom >= mi.rcMonitor.bottom - 2);
    if (!coversMonitor) return false;

    // Normal maximized windows stop at rcWork.bottom (above the taskbar).
    // Browsers (Chromium/WebView2/BrowseBai/Edge/Firefox) often keep WS_MAXIMIZE when entering YouTube fullscreen,
    // so only reject maximized windows if work area was not reserved AND client area does not cover the monitor.
    if (IsZoomed(hwnd)) {
        bool hasWorkMargin = (mi.rcWork.bottom < mi.rcMonitor.bottom - 8) || (mi.rcWork.top > mi.rcMonitor.top + 8);
        if (!hasWorkMargin) {
            RECT cr{};
            if (GetClientRect(hwnd, &cr)) {
                POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
                ClientToScreen(hwnd, &tl);
                ClientToScreen(hwnd, &br);
                bool clientCovers = (tl.x <= mi.rcMonitor.left + 2 && tl.y <= mi.rcMonitor.top + 2 &&
                                     br.x >= mi.rcMonitor.right - 2 && br.y >= mi.rcMonitor.bottom - 2);
                if (!clientCovers) return false;
            }
        }
    }
    return true;
}

void UpdateFullscreenAutoHide() {
    if (!g_shell.hwndBar || !IsWindow(g_shell.hwndBar)) return;
    HWND fg = GetForegroundWindow();
    bool anyPopupOpen = (g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) ||
                        (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) ||
                        (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) ||
                        (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) ||
                        (g_shell.hwndCalPopup && IsWindowVisible(g_shell.hwndCalPopup)) ||
                        (g_shell.hwndRunDlg && IsWindowVisible(g_shell.hwndRunDlg)) ||
                        (g_shell.hwndPowerDlg && IsWindowVisible(g_shell.hwndPowerDlg)) ||
                        g_shell.altTabActive;

    bool isFullscreen = (!anyPopupOpen && IsWindowFullscreenOnPrimary(fg));

    if (isFullscreen && !g_shell.hiddenForFullscreen) {
        g_shell.hiddenForFullscreen = true;
        CloseAllPopups();
        HideTaskbarHoverCard();
        ShowWindow(g_shell.hwndBar, SW_HIDE);
        FreeDesktopWallpaperCache();
        g_shell.deskCrispIconCache.clear();
        SetShellEcoMode(true);
        TrimProcessWorkingSet();
    } else if (!isFullscreen && g_shell.hiddenForFullscreen) {
        g_shell.hiddenForFullscreen = false;
        SetShellEcoMode(false);
        ShowWindow(g_shell.hwndBar, SW_SHOWNOACTIVATE);
        SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void ActivateWindowCleanly(HWND target) {
    if (!target || !IsWindow(target)) return;

    // Resolve active owned modal/popup child so apps with open dialogs stay responsive
    HWND focusTarget = target;
    HWND lastPopup = GetLastActivePopup(target);
    if (lastPopup && lastPopup != target && IsWindow(lastPopup) && IsWindowVisible(lastPopup) && IsWindowEnabled(lastPopup)) {
        focusTarget = lastPopup;
    }

    // Un-minimize reliably before requesting foreground focus (preserves maximized & fullscreen state)
    if (IsIconic(target)) {
        WINDOWPLACEMENT wp{sizeof(wp)};
        bool wasMax = false;
        if (GetWindowPlacement(target, &wp)) {
            wasMax = (wp.flags & WPF_RESTORETOMAXIMIZED) != 0;
            RECT& nr = wp.rcNormalPosition;
            if (nr.right < -5000 || nr.bottom < -5000) {
                int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN) - g_shell.taskbarHeight;
                nr = {80, 60, std::max<LONG>(600L, sw - 80L), std::max<LONG>(420L, sh - 60L)};
                SetWindowPlacement(target, &wp);
            }
        }
        ShowWindowAsync(target, wasMax ? SW_SHOWMAXIMIZED : SW_RESTORE);
        if (IsIconic(target) && !IsHungAppWindow(target)) {
            DWORD_PTR res = 0;
            SendMessageTimeoutW(target, WM_SYSCOMMAND, SC_RESTORE, 0, SMTO_ABORTIFHUNG | SMTO_NORMAL, 120, &res);
        }
    } else if (!IsWindowVisible(target)) {
        ShowWindowAsync(target, IsZoomed(target) ? SW_SHOWMAXIMIZED : SW_SHOW);
    }

    DWORD targetPid = 0;
    DWORD targetTid = GetWindowThreadProcessId(focusTarget, &targetPid);
    DWORD curTid = GetCurrentThreadId();
    if (targetPid) AllowSetForegroundWindow(targetPid);
    AllowSetForegroundWindow(ASFW_ANY);

    // Stage 1: Direct kernel foreground handoff (succeeds immediately when ShellBai owns foreground)
    SetWindowPos(focusTarget, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_ASYNCWINDOWPOS);
    SetForegroundWindow(focusTarget);

    // Stage 2: Hung-safe AttachThreadInput fallback if foreground lock resisted
    HWND curFg = GetForegroundWindow();
    if (curFg != focusTarget && curFg != target) {
        DWORD fgTid = curFg ? GetWindowThreadProcessId(curFg, nullptr) : 0;
        bool fgSafe = (curFg && fgTid && fgTid != curTid && !IsHungAppWindow(curFg));
        bool tgtSafe = (targetTid && targetTid != curTid && !IsHungAppWindow(focusTarget));
        bool attFg = fgSafe ? (AttachThreadInput(curTid, fgTid, TRUE) != FALSE) : false;
        bool attTgt = tgtSafe ? (AttachThreadInput(curTid, targetTid, TRUE) != FALSE) : false;

        BringWindowToTop(focusTarget);
        SetForegroundWindow(focusTarget);

        if (attTgt) AttachThreadInput(curTid, targetTid, FALSE);
        if (attFg) AttachThreadInput(curTid, fgTid, FALSE);
    }

    // Stage 3: Last-resort Z-order raise (e.g. switching out of an elevated window where AttachThreadInput is blocked by UIPI)
    curFg = GetForegroundWindow();
    if (curFg != focusTarget && curFg != target) {
        bool wasTopmost = (GetWindowLongPtrW(focusTarget, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        if (!wasTopmost) {
            SetWindowPos(focusTarget, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
            SetWindowPos(focusTarget, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE);
        }
        BringWindowToTop(focusTarget);
        SetForegroundWindow(focusTarget);

        // Only use SwitchToThisWindow when NOT maximized/fullscreen so maximized apps never shrink to 50%
        if (GetForegroundWindow() != focusTarget && GetForegroundWindow() != target &&
            !IsZoomed(target) && !IsWindowFullscreenOnPrimary(target)) {
            SwitchToThisWindow(focusTarget, TRUE);
        }
    }

    UpdateFullscreenAutoHide();
    g_shell.shellDirty = true;
    if (g_shell.hwndBar && !g_shell.hiddenForFullscreen && !g_shell.barMouseDown) {
        SetTimer(g_shell.hwndBar, TIMER_SHELL_DEBOUNCE_ID, 60, nullptr);
    }
}

void FreeAltTabBackBuffer() {
    if (g_shell.altTabBufDC) {
        if (g_shell.altTabBufOld) SelectObject(g_shell.altTabBufDC, g_shell.altTabBufOld);
        DeleteDC(g_shell.altTabBufDC);
        g_shell.altTabBufDC = nullptr;
        g_shell.altTabBufOld = nullptr;
    }
    if (g_shell.altTabBufBmp) { DeleteObject(g_shell.altTabBufBmp); g_shell.altTabBufBmp = nullptr; }
    g_shell.altTabBufW = g_shell.altTabBufH = 0;
}

HICON GetFastIconForWindow(HWND hwnd) {
    auto it = g_shell.windowIconCache.find(hwnd);
    if (it != g_shell.windowIconCache.end() && it->second) return it->second;
    for (const auto& s : g_shell.slots) {
        if (s.kind == BarSlotKind::AppIcon && s.targetHwnd == hwnd && s.hIcon) return s.hIcon;
    }
    HICON ic = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICON));
    if (!ic) ic = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICONSM));
    return ic ? ic : LoadIconW(nullptr, IDI_APPLICATION);
}



void PaintAltTabOverlay(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.altTabBufDC || g_shell.altTabBufW != w || g_shell.altTabBufH != h) {
        FreeAltTabBackBuffer();
        g_shell.altTabBufDC = CreateCompatibleDC(hdc);
        g_shell.altTabBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.altTabBufOld = SelectObject(g_shell.altTabBufDC, g_shell.altTabBufBmp);
        g_shell.altTabBufW = w;
        g_shell.altTabBufH = h;
    }
    HDC mem = g_shell.altTabBufDC;

    if (g_shell.hPopupBg) FillRect(mem, &rc, g_shell.hPopupBg);

    SetBkMode(mem, TRANSPARENT);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        const int itemW = 68, itemH = 68, gap = 8;
        int count = static_cast<int>(g_shell.altTabItems.size());
        int totalW = count * itemW + std::max<int>(0, count - 1) * gap;
        int startX = (w - totalW) / 2;

        g_shell.altTabTileRects.clear();
        g_shell.altTabTileRects.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) {
            int ix = startX + i * (itemW + gap);
            int iy = 16;
            g_shell.altTabTileRects.push_back(RECT{ix, iy, ix + itemW, iy + itemH});
            bool sel = (i == g_shell.altTabIdx);
            Gdiplus::GraphicsPath gp;
            AddRoundedRectPath(gp, static_cast<float>(ix), static_cast<float>(iy), static_cast<float>(itemW), static_cast<float>(itemH), 10.0f);
            Gdiplus::SolidBrush fill(sel ? GdipColor(ShellHoverColor(), 255) : GdipColor(ShellSurfaceColor(), 255));
            Gdiplus::Pen border(sel ? GdipAccent(255) : GdipColor(ShellBorderColor(), 255), sel ? 2.0f : 1.0f);
            g.FillPath(&fill, &gp);
            g.DrawPath(&border, &gp);

            HICON ic = GetFastIconForWindow(g_shell.altTabItems[static_cast<size_t>(i)].first);
            if (Gdiplus::Bitmap* crisp = GetCachedCrispIcon(ic, 32)) {
                g.DrawImage(crisp, ix + (itemW - 32) / 2, iy + (itemH - 32) / 2, 32, 32);
            } else if (ic) {
                DrawIconEx(mem, ix + (itemW - 32) / 2, iy + (itemH - 32) / 2, ic, 32, 32, 0, nullptr, DI_NORMAL);
            }
            if (sel) {
                Gdiplus::GraphicsPath ap;
                AddRoundedRectPath(ap, static_cast<float>(ix + 20), static_cast<float>(iy + itemH - 5), 28.0f, 3.0f, 1.5f);
                Gdiplus::SolidBrush ab(GdipAccent(255));
                g.FillPath(&ab, &ap);
            }
        }
    }

    if (g_shell.altTabIdx >= 0 && static_cast<size_t>(g_shell.altTabIdx) < g_shell.altTabItems.size()) {
        SelectObject(mem, g_shell.hBoldFont);
        SetTextColor(mem, RGB(236, 242, 248));
        RECT tr{16, 92, w - 16, h - 10};
        DrawTextW(mem, g_shell.altTabItems[static_cast<size_t>(g_shell.altTabIdx)].second.c_str(), -1, &tr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    HGDIOBJ op = g_shell.hBorderPen ? SelectObject(mem, g_shell.hBorderPen) : nullptr;
    HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); if (op) SelectObject(mem, op);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

bool IsAltTabEligibleWindow(HWND h) {
    if (!h || !IsWindow(h) || !IsWindowVisible(h)) return false;
    if (h == g_shell.hwndBar || h == g_shell.hwndDesktop || h == g_shell.hwndTrayHost ||
        h == g_shell.hwndAltTab || h == g_shell.hwndToast || h == g_shell.hwndVolOsd || h == g_shell.hwndHoverCard ||
        h == g_shell.hwndStartPopup || h == g_shell.hwndSearchPopup ||
        h == g_shell.hwndClipPopup || h == g_shell.hwndVolPopup || h == g_shell.hwndCalPopup ||
        h == g_shell.hwndRunDlg || h == g_shell.hwndPowerDlg || h == g_shell.hwndCustomize || h == g_shellMenu.hwnd) return false;

    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return false;
    if ((ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW)) return false;
    if (GetWindow(h, GW_OWNER) != nullptr && !(ex & WS_EX_APPWINDOW)) return false;

    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return false;

    // Reject invisible 0x0 or 1x1 helper windows (Electron/Chromium/Steam/Riot hidden host windows)
    if (!IsIconic(h)) {
        RECT wr{};
        if (!GetWindowRect(h, &wr) || (wr.right - wr.left) <= 1 || (wr.bottom - wr.top) <= 1) return false;
    }

    wchar_t cls[64]{};
    if (GetClassNameW(h, cls, 64) > 0) {
        if (_wcsicmp(cls, L"Progman") == 0 || _wcsicmp(cls, L"WorkerW") == 0 ||
            _wcsicmp(cls, L"Shell_TrayWnd") == 0 || _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
            return false;
        }
    }

    wchar_t title[128]{};
    return InternalGetWindowText(h, title, 128) > 0;
}

LRESULT CALLBACK AltTabOverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
        PaintAltTabOverlay(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_LBUTTONUP && g_shell.altTabActive) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        for (size_t i = 0; i < g_shell.altTabTileRects.size(); ++i) {
            if (PtInRect(&g_shell.altTabTileRects[i], pt)) {
                g_shell.altTabIdx = static_cast<int>(i);
                HandleAltTabCommit(false);
                return 0;
            }
        }
        return 0;
    }
    if (msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE && g_shell.altTabActive) {
        // If another window stole focus while switcher was open, close overlay cleanly without getting stuck
        g_shell.altTabActive = false;
        g_shell.altTabPending.store(false);
        if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_ALTTAB_WATCHDOG_ID);
        ShowWindow(hwnd, SW_HIDE);
        g_shell.altTabItems.clear();
        g_shell.altTabTileRects.clear();
        FreeAltTabBackBuffer();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void HandleAltTabStep(bool backwards) {
    if (!g_shell.altTabActive) {
        HWND prevFg = GetForegroundWindow();
        if (prevFg && prevFg != g_shell.hwndAltTab) {
            HWND rootFg = GetAncestor(prevFg, GA_ROOTOWNER);
            g_shell.altTabPrevFg = (rootFg && IsWindow(rootFg)) ? rootFg : prevFg;
        } else {
            g_shell.altTabPrevFg = nullptr;
        }

        g_shell.altTabItems.clear();
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            if (!IsAltTabEligibleWindow(h)) return TRUE;
            wchar_t title[128]{};
            if (InternalGetWindowText(h, title, 128) <= 0) return TRUE;
            reinterpret_cast<std::vector<std::pair<HWND, std::wstring>>*>(lp)->emplace_back(h, title);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&g_shell.altTabItems));

        // Pin actual current foreground window to index 0 so topmost overlays never hijack Alt+Tab index 1!
        if (g_shell.altTabPrevFg) {
            auto itFg = std::find_if(g_shell.altTabItems.begin(), g_shell.altTabItems.end(),
                [&](const auto& item) { return item.first == g_shell.altTabPrevFg; });
            if (itFg != g_shell.altTabItems.end() && itFg != g_shell.altTabItems.begin()) {
                auto moved = std::move(*itFg);
                g_shell.altTabItems.erase(itFg);
                g_shell.altTabItems.insert(g_shell.altTabItems.begin(), std::move(moved));
            }
        }

        if (g_shell.altTabItems.size() > 10) g_shell.altTabItems.resize(10);
        if (g_shell.altTabItems.empty()) {
            g_shell.altTabPending.store(false);
            return;
        }

        g_shell.altTabActive = true;
        g_shell.altTabIdx = (g_shell.altTabItems.size() > 1) ? (backwards ? static_cast<int>(g_shell.altTabItems.size()) - 1 : 1) : 0;

        // Fast-tap guard: if user already released Alt before STEP arrived, switch immediately without flashing overlay!
        bool altStillDown = g_shell.altKeyDown || ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0);
        if (!altStillDown || !g_shell.altTabPending.load()) {
            HandleAltTabCommit(false);
            return;
        }

        if (!g_shell.hwndAltTab) {
            static bool regAT = false;
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            if (!regAT) {
                WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = AltTabOverlayProc; wc.hInstance = hInst;
                wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ShellBaiAltTabOverlay";
                RegisterClassExW(&wc);
                regAT = true;
            }
            // No WS_EX_NOACTIVATE: owning foreground legally lets ShellBai hand focus cleanly to ANY target app/game!
            g_shell.hwndAltTab = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiAltTabOverlay", L"",
                WS_POPUP, 0, 0, 320, 124, g_shell.hwndBar, nullptr, hInst, nullptr);
            if (g_shell.hwndAltTab) ApplyDarkPopupStyle(g_shell.hwndAltTab);
        }

        int count = static_cast<int>(g_shell.altTabItems.size());
        int ow = std::clamp<int>(count * 76 + 36, 240, GetSystemMetrics(SM_CXSCREEN) - 80);
        int oh = 124;
        int ox = (GetSystemMetrics(SM_CXSCREEN) - ow) / 2;
        int oy = (GetSystemMetrics(SM_CYSCREEN) - oh) / 2;
        if (g_shell.hwndAltTab) {
            HWND fg = GetForegroundWindow();
            DWORD curTid = GetCurrentThreadId();
            DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
            AllowSetForegroundWindow(ASFW_ANY);
            bool att = (fg && fgTid && fgTid != curTid && !IsHungAppWindow(fg)) ? (AttachThreadInput(curTid, fgTid, TRUE) != FALSE) : false;
            SetWindowPos(g_shell.hwndAltTab, HWND_TOPMOST, ox, oy, ow, oh, SWP_SHOWWINDOW);
            SetForegroundWindow(g_shell.hwndAltTab);
            if (att) AttachThreadInput(curTid, fgTid, FALSE);
            InvalidateRect(g_shell.hwndAltTab, nullptr, FALSE);
            UpdateWindow(g_shell.hwndAltTab);
        }
        if (g_shell.hwndBar) SetTimer(g_shell.hwndBar, TIMER_ALTTAB_WATCHDOG_ID, 80, nullptr);
    } else if (!g_shell.altTabItems.empty()) {
        int n = static_cast<int>(g_shell.altTabItems.size());
        g_shell.altTabIdx = backwards ? ((g_shell.altTabIdx - 1 + n) % n) : ((g_shell.altTabIdx + 1) % n);
        if (g_shell.hwndAltTab) InvalidateRect(g_shell.hwndAltTab, nullptr, FALSE);
    }
}

void HandleAltTabCommit(bool cancel) {
    g_shell.altTabPending.store(false);
    if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_ALTTAB_WATCHDOG_ID);
    if (!g_shell.altTabActive) return;
    g_shell.altTabActive = false;

    HWND target = nullptr;
    if (cancel) {
        target = g_shell.altTabPrevFg;
    } else if (g_shell.altTabIdx >= 0 && static_cast<size_t>(g_shell.altTabIdx) < g_shell.altTabItems.size()) {
        target = g_shell.altTabItems[static_cast<size_t>(g_shell.altTabIdx)].first;
    }
    g_shell.altTabPrevFg = nullptr;
    g_shell.altTabItems.clear();
    g_shell.altTabTileRects.clear();

    // Activate target BEFORE hiding hwndAltTab so ShellBai still owns foreground during SetForegroundWindow!
    if (target && IsWindow(target)) {
        ActivateWindowCleanly(target);
    }
    if (g_shell.hwndAltTab && IsWindowVisible(g_shell.hwndAltTab)) {
        ShowWindow(g_shell.hwndAltTab, SW_HIDE);
    }
    FreeAltTabBackBuffer();
}

void FreeVolOsdBackBuffer() {
    if (g_shell.volOsdBufDC) {
        if (g_shell.volOsdBufOld) SelectObject(g_shell.volOsdBufDC, g_shell.volOsdBufOld);
        DeleteDC(g_shell.volOsdBufDC);
        g_shell.volOsdBufDC = nullptr;
        g_shell.volOsdBufOld = nullptr;
    }
    if (g_shell.volOsdBufBmp) { DeleteObject(g_shell.volOsdBufBmp); g_shell.volOsdBufBmp = nullptr; }
    g_shell.volOsdBufW = g_shell.volOsdBufH = 0;
}

void PaintVolOsd(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.volOsdBufDC || g_shell.volOsdBufW != w || g_shell.volOsdBufH != h) {
        FreeVolOsdBackBuffer();
        g_shell.volOsdBufDC = CreateCompatibleDC(hdc);
        g_shell.volOsdBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.volOsdBufOld = SelectObject(g_shell.volOsdBufDC, g_shell.volOsdBufBmp);
        g_shell.volOsdBufW = w;
        g_shell.volOsdBufH = h;
    }
    HDC mem = g_shell.volOsdBufDC;

    if (g_shell.hPopupBg) FillRect(mem, &rc, g_shell.hPopupBg);

    if (g_shell.volOsdMediaMode) {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush ac(GdipAccent(255));
        float cx = 26.0f, cy = h * 0.5f;
        Gdiplus::PointF tri[3] = {{cx - 5.0f, cy - 6.0f}, {cx + 6.0f, cy}, {cx - 5.0f, cy + 6.0f}};
        g.FillPolygon(&ac, tri, 3);
        SetBkMode(mem, TRANSPARENT);
        SelectObject(mem, g_shell.hBoldFont);
        SetTextColor(mem, RGB(236, 242, 248));
        RECT tr{46, 0, w - 14, h};
        DrawTextW(mem, g_shell.volOsdMediaLabel.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        HGDIOBJ op = g_shell.hBorderPen ? SelectObject(mem, g_shell.hBorderPen) : nullptr;
        HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
        Rectangle(mem, 0, 0, w, h);
        SelectObject(mem, ob); if (op) SelectObject(mem, op);
        BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
        return;
    }

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        float cy = h * 0.5f;

        // Speaker icon on left (cx = 26)
        float cx = 25.0f;
        Gdiplus::Color spkCol = g_shell.volMuted ? Gdiplus::Color(255, 240, 102, 112) : Gdiplus::Color(255, 230, 238, 248);
        Gdiplus::SolidBrush sb(spkCol);
        Gdiplus::PointF spk[6] = {
            {cx - 7.5f, cy - 2.6f}, {cx - 4.0f, cy - 2.6f}, {cx + 0.8f, cy - 6.4f},
            {cx + 0.8f, cy + 6.4f}, {cx - 4.0f, cy + 2.6f}, {cx - 7.5f, cy + 2.6f}
        };
        g.FillPolygon(&sb, spk, 6);
        Gdiplus::Pen spPen(spkCol, 1.6f);
        spPen.SetStartCap(Gdiplus::LineCapRound); spPen.SetEndCap(Gdiplus::LineCapRound);
        if (g_shell.volMuted) {
            g.DrawLine(&spPen, cx + 3.4f, cy - 2.8f, cx + 8.2f, cy + 2.8f);
            g.DrawLine(&spPen, cx + 8.2f, cy - 2.8f, cx + 3.4f, cy + 2.8f);
        } else {
            if (g_shell.volOsdDisplayPct > 1.0f) g.DrawArc(&spPen, cx - 0.2f, cy - 3.6f, 5.6f, 7.2f, -48.0f, 96.0f);
            if (g_shell.volOsdDisplayPct > 45.0f) g.DrawArc(&spPen, cx + 0.6f, cy - 6.2f, 7.8f, 12.4f, -52.0f, 104.0f);
        }

        // Smooth rounded track & eased cyan fill bar (x = 46 .. w - 52)
        float trackL = 46.0f, trackR = static_cast<float>(w - 50);
        float trackW = std::max<float>(20.0f, trackR - trackL);
        float trackH = 6.0f;
        float trackY = cy - trackH * 0.5f;

        Gdiplus::GraphicsPath trkBg;
        AddRoundedRectPath(trkBg, trackL, trackY, trackW, trackH, 3.0f);
        Gdiplus::SolidBrush trkBr(Gdiplus::Color(255, 40, 48, 64));
        g.FillPath(&trkBr, &trkBg);

        float ratio = g_shell.volMuted ? 0.0f : std::clamp<float>(g_shell.volOsdDisplayPct / 100.0f, 0.0f, 1.0f);
        float fillW = trackW * ratio;
        if (fillW >= 3.0f) {
            Gdiplus::GraphicsPath trkFill;
            AddRoundedRectPath(trkFill, trackL, trackY, fillW, trackH, 3.0f);
            Gdiplus::SolidBrush fillBr(GdipAccent(255));
            g.FillPath(&fillBr, &trkFill);
        }
    }

    // Crisp percentage readout on right
    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_shell.hBoldFont);
    SetTextColor(mem, g_shell.volMuted ? RGB(240, 102, 112) : RGB(236, 242, 248));
    std::wstring lbl = g_shell.volMuted ? L"Mute" : std::to_wstring(g_shell.volPercent);
    RECT numRc{w - 46, 0, w - 10, h};
    DrawTextW(mem, lbl.c_str(), -1, &numRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    HGDIOBJ op = g_shell.hBorderPen ? SelectObject(mem, g_shell.hBorderPen) : nullptr;
    HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); if (op) SelectObject(mem, op);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK VolOsdWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
        PaintVolOsd(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowSmoothVolumeOsd() {
    if (!g_shell.hwndBar) return;
    const int osdW = 248, osdH = 52;
    if (!g_shell.hwndVolOsd) {
        static bool regOsd = false;
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        if (!regOsd) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = VolOsdWndProc; wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ShellBaiVolOsd";
            RegisterClassExW(&wc);
            regOsd = true;
        }
        g_shell.hwndVolOsd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED,
            L"ShellBaiVolOsd", L"", WS_POPUP, 0, 0, osdW, osdH, g_shell.hwndBar, nullptr, hInst, nullptr);
        if (g_shell.hwndVolOsd) {
            DWORD corner = 2;
            DwmSetWindowAttribute(g_shell.hwndVolOsd, 33, &corner, sizeof(corner));
            g_shell.volOsdDisplayPct = static_cast<float>(g_shell.volPercent);
            g_shell.volOsdAlpha = 0;
        }
    }
    if (!g_shell.hwndVolOsd) return;

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    int bottomPad = g_shell.hiddenForFullscreen ? 34 : (g_shell.taskbarHeight + 18);
    int ox = (sw - osdW) / 2;
    int oy = sh - bottomPad - osdH;

    g_shell.volOsdLastTrigger = GetTickCount64();
    if (!IsWindowVisible(g_shell.hwndVolOsd)) {
        g_shell.volOsdDisplayPct = static_cast<float>(g_shell.volPercent);
        g_shell.volOsdAlpha = 32;
        SetLayeredWindowAttributes(g_shell.hwndVolOsd, 0, static_cast<BYTE>(g_shell.volOsdAlpha), LWA_ALPHA);
        SetWindowPos(g_shell.hwndVolOsd, HWND_TOPMOST, ox, oy, osdW, osdH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        SetWindowPos(g_shell.hwndVolOsd, HWND_TOPMOST, ox, oy, osdW, osdH, SWP_NOACTIVATE);
    }
    InvalidateRect(g_shell.hwndVolOsd, nullptr, FALSE);
    if (!g_shell.volOsdAnimActive) {
        g_shell.volOsdAnimActive = true;
        SetTimer(g_shell.hwndBar, TIMER_VOL_OSD_ANIM_ID, 16, nullptr);
    }
}

void StepSmoothVolumeOsd() {
    if (!g_shell.hwndVolOsd || !IsWindow(g_shell.hwndVolOsd)) {
        g_shell.volOsdAnimActive = false;
        if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_VOL_OSD_ANIM_ID);
        return;
    }

    ULONGLONG elapsed = GetTickCount64() - g_shell.volOsdLastTrigger;
    float targetVol = g_shell.volMuted ? 0.0f : static_cast<float>(g_shell.volPercent);
    float diff = targetVol - g_shell.volOsdDisplayPct;
    bool needPaint = false;

    if (diff > 0.25f || diff < -0.25f) {
        g_shell.volOsdDisplayPct += diff * 0.35f;
        needPaint = true;
    } else if (g_shell.volOsdDisplayPct != targetVol) {
        g_shell.volOsdDisplayPct = targetVol;
        needPaint = true;
    }

    int targetAlpha = (elapsed < 1200) ? 238 : 0;
    if (g_shell.volOsdAlpha != targetAlpha) {
        if (g_shell.volOsdAlpha < targetAlpha) g_shell.volOsdAlpha = std::min<int>(targetAlpha, g_shell.volOsdAlpha + 36);
        else g_shell.volOsdAlpha = std::max<int>(0, g_shell.volOsdAlpha - 24);
        SetLayeredWindowAttributes(g_shell.hwndVolOsd, 0, static_cast<BYTE>(g_shell.volOsdAlpha), LWA_ALPHA);
    }

    if (needPaint) InvalidateRect(g_shell.hwndVolOsd, nullptr, FALSE);

    if (targetAlpha == 0 && g_shell.volOsdAlpha == 0) {
        ShowWindow(g_shell.hwndVolOsd, SW_HIDE);
        g_shell.volOsdAnimActive = false;
        FreeVolOsdBackBuffer();
        if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_VOL_OSD_ANIM_ID);
    }
}

void HandleVolumeKeyAction(WPARAM vk, int sourceId) {
    ULONGLONG now = GetTickCount64();
    if (sourceId != 0 && g_shell.lastVolSource != 0 && sourceId != g_shell.lastVolSource && (now - g_shell.lastVolTick) < 120) {
        return;
    }
    g_shell.lastVolTick = now;
    g_shell.lastVolSource = sourceId;

    GetMasterVolume(g_shell.volPercent, g_shell.volMuted);
    if (vk == VK_VOLUME_MUTE) {
        bool nextMute = !g_shell.volMuted;
        SetMasterVolume(-1, &nextMute);
        g_shell.volMuted = nextMute;
    } else if (vk == VK_VOLUME_DOWN) {
        int nv = std::max<int>(0, g_shell.volPercent - 2);
        bool unmute = false;
        SetMasterVolume(nv, &unmute);
        g_shell.volPercent = nv;
        g_shell.volMuted = false;
    } else if (vk == VK_VOLUME_UP) {
        int nv = std::min<int>(100, g_shell.volPercent + 2);
        bool unmute = false;
        SetMasterVolume(nv, &unmute);
        g_shell.volPercent = nv;
        g_shell.volMuted = false;
    }
    RefreshTaskbarVolumeOnly();
    if (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) {
        InvalidateRect(g_shell.hwndVolPopup, nullptr, FALSE);
    }
    g_shell.volOsdMediaMode = false;
    ShowSmoothVolumeOsd();
}

void HandleMediaKeyAction(WPARAM vk) {
    if (vk == VK_MEDIA_PLAY_PAUSE) g_shell.volOsdMediaLabel = L"Media: Play / Pause";
    else if (vk == VK_MEDIA_NEXT_TRACK) g_shell.volOsdMediaLabel = L"Media: Next Track";
    else if (vk == VK_MEDIA_PREV_TRACK) g_shell.volOsdMediaLabel = L"Media: Previous Track";
    else if (vk == VK_MEDIA_STOP) g_shell.volOsdMediaLabel = L"Media: Stop";
    else return;
    g_shell.volOsdMediaMode = true;
    ShowSmoothVolumeOsd();
}

void HandleRawConsumerInput(HRAWINPUT hRaw) {
    bool ownsShell = (g_shell.hwndTrayHost != nullptr) || (FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr);
    if (!ownsShell) return;
    UINT size = 0;
    if (GetRawInputData(hRaw, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || size == 0 || size > 512) return;
    std::vector<BYTE> buf(size);
    if (GetRawInputData(hRaw, RID_INPUT, buf.data(), &size, sizeof(RAWINPUTHEADER)) != size) return;
    const auto* ri = reinterpret_cast<const RAWINPUT*>(buf.data());
    if (ri->header.dwType != RIM_TYPEHID || ri->data.hid.dwSizeHid == 0 || ri->data.hid.dwCount == 0) return;

    // 1. Official HID parser via hid.dll HidP_GetUsages (decodes BOTH bitfield and array HID Consumer reports!)
    if (!g_shell.hHidDll) {
        g_shell.hHidDll = LoadLibraryExW(L"hid.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (g_shell.hHidDll && ri->header.hDevice) {
        using fnHidP_GetUsages = LONG(WINAPI*)(int, USHORT, USHORT, USHORT*, ULONG*, void*, char*, ULONG);
        static auto pGetUsages = reinterpret_cast<fnHidP_GetUsages>(GetProcAddress(g_shell.hHidDll, "HidP_GetUsages"));
        if (pGetUsages) {
            UINT ppSize = 0;
            if (GetRawInputDeviceInfoW(ri->header.hDevice, RIDI_PREPARSEDDATA, nullptr, &ppSize) == 0 && ppSize > 0 && ppSize <= 32768) {
                std::vector<BYTE> ppData(ppSize);
                if (GetRawInputDeviceInfoW(ri->header.hDevice, RIDI_PREPARSEDDATA, ppData.data(), &ppSize) == ppSize) {
                    const BYTE* reportPtr = ri->data.hid.bRawData;
                    DWORD repLen = ri->data.hid.dwSizeHid;
                    for (DWORD rIdx = 0; rIdx < ri->data.hid.dwCount; ++rIdx) {
                        USHORT usages[16]{};
                        ULONG usageCount = 16;
                        LONG status = pGetUsages(0, 0x0C, 0, usages, &usageCount, ppData.data(),
                                                 const_cast<char*>(reinterpret_cast<const char*>(reportPtr + rIdx * repLen)), repLen);
                        if (status >= 0 && usageCount > 0) {
                            for (ULONG u = 0; u < usageCount; ++u) {
                                if (usages[u] == 0x00E2) { HandleVolumeKeyAction(VK_VOLUME_MUTE, 3); return; }
                                if (usages[u] == 0x00E9) { HandleVolumeKeyAction(VK_VOLUME_UP, 3); return; }
                                if (usages[u] == 0x00EA) { HandleVolumeKeyAction(VK_VOLUME_DOWN, 3); return; }
                            }
                            return;
                        }
                    }
                }
            }
        }
    }

    // 2. Raw byte fallback for non-standard array reports
    const BYTE* raw = ri->data.hid.bRawData;
    DWORD len = ri->data.hid.dwSizeHid;
    for (DWORD offset = 0; offset + 1 < len && offset < 4; ++offset) {
        uint16_t usage = static_cast<uint16_t>(raw[offset]) | (static_cast<uint16_t>(raw[offset + 1]) << 8);
        if (usage == 0x00E2) { HandleVolumeKeyAction(VK_VOLUME_MUTE, 3); return; }
        if (usage == 0x00E9) { HandleVolumeKeyAction(VK_VOLUME_UP, 3); return; }
        if (usage == 0x00EA) { HandleVolumeKeyAction(VK_VOLUME_DOWN, 3); return; }
    }
}

void SnapForegroundWindow(WPARAM vkDir) {
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindow(fg)) return;
    if (fg == g_shell.hwndBar || fg == g_shell.hwndDesktop || fg == g_shell.hwndTrayHost ||
        fg == g_shell.hwndStartPopup || fg == g_shell.hwndSearchPopup || fg == g_shell.hwndClipPopup ||
        fg == g_shell.hwndVolPopup || fg == g_shell.hwndCalPopup || fg == g_shell.hwndRunDlg || fg == g_shell.hwndPowerDlg) return;

    HMONITOR hMon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(hMon, &mi)) return;
    RECT wa = mi.rcWork;
    int w = static_cast<int>(wa.right - wa.left);
    int h = static_cast<int>(wa.bottom - wa.top);

    if (vkDir == VK_UP) {
        ShowWindow(fg, SW_MAXIMIZE);
    } else if (vkDir == VK_DOWN) {
        if (IsZoomed(fg)) ShowWindow(fg, SW_RESTORE);
        else ShowWindow(fg, SW_MINIMIZE);
    } else if (vkDir == VK_LEFT) {
        if (IsZoomed(fg)) ShowWindow(fg, SW_RESTORE);
        SetWindowPos(fg, nullptr, wa.left, wa.top, w / 2, h, SWP_NOZORDER | SWP_SHOWWINDOW);
    } else if (vkDir == VK_RIGHT) {
        if (IsZoomed(fg)) ShowWindow(fg, SW_RESTORE);
        SetWindowPos(fg, nullptr, wa.left + w / 2, wa.top, w - (w / 2), h, SWP_NOZORDER | SWP_SHOWWINDOW);
    }
}

void UnregisterHoverThumbnails() {
    for (auto& item : g_shell.hoverThumbs) {
        if (item.hThumb) {
            DwmUnregisterThumbnail(item.hThumb);
            item.hThumb = nullptr;
        }
    }
    g_shell.hoverThumbs.clear();
    g_shell.hoverCardIdx = -1;
    g_shell.hoverCloseIdx = -1;
}

void FreeHoverCardBackBuffer() {
    if (g_shell.hoverBufDC) {
        if (g_shell.hoverBufOld) SelectObject(g_shell.hoverBufDC, g_shell.hoverBufOld);
        DeleteDC(g_shell.hoverBufDC);
        g_shell.hoverBufDC = nullptr;
        g_shell.hoverBufOld = nullptr;
    }
    if (g_shell.hoverBufBmp) { DeleteObject(g_shell.hoverBufBmp); g_shell.hoverBufBmp = nullptr; }
    g_shell.hoverBufW = g_shell.hoverBufH = 0;
}

void HideTaskbarHoverCard() {
    if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID);
    UnregisterHoverThumbnails();
    if (g_shell.hwndHoverCard && IsWindowVisible(g_shell.hwndHoverCard)) {
        ShowWindow(g_shell.hwndHoverCard, SW_HIDE);
    }
    FreeHoverCardBackBuffer();
}

void PaintTaskbarHoverCard(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.hoverBufDC || g_shell.hoverBufW != w || g_shell.hoverBufH != h) {
        FreeHoverCardBackBuffer();
        g_shell.hoverBufDC = CreateCompatibleDC(hdc);
        g_shell.hoverBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.hoverBufOld = SelectObject(g_shell.hoverBufDC, g_shell.hoverBufBmp);
        g_shell.hoverBufW = w;
        g_shell.hoverBufH = h;
    }
    HDC mem = g_shell.hoverBufDC;

    if (g_shell.hPopupBg) FillRect(mem, &rc, g_shell.hPopupBg);

    SetBkMode(mem, TRANSPARENT);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_shell.hoverThumbs.size(); ++i) {
            const auto& item = g_shell.hoverThumbs[i];
            bool cHov = (static_cast<int>(i) == g_shell.hoverCardIdx);
            bool xHov = (static_cast<int>(i) == g_shell.hoverCloseIdx);

            // Subtle hover tint only when multi-window or hovered (no heavy nested card boxes)
            if (cHov) {
                Gdiplus::GraphicsPath cp;
                AddRoundedRectPath(cp, static_cast<float>(item.cardRc.left), static_cast<float>(item.cardRc.top),
                    static_cast<float>(item.cardRc.right - item.cardRc.left), static_cast<float>(item.cardRc.bottom - item.cardRc.top), 7.0f);
                Gdiplus::SolidBrush cBg(GdipColor(ShellHoverColor(), 110));
                g.FillPath(&cBg, &cp);
            }

            if (item.hIcon) {
                DrawIconEx(mem, item.cardRc.left + 6, item.cardRc.top + 4, item.hIcon, 16, 16, 0, nullptr, DI_NORMAL);
            }

            SelectObject(mem, g_shell.hSmallFont);
            SetTextColor(mem, RGB(236, 242, 248));
            RECT tr{item.cardRc.left + (item.hIcon ? 26 : 6), item.cardRc.top, item.closeRc.left - 4, item.cardRc.top + 24};
            DrawTextW(mem, item.title.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            if (xHov) {
                Gdiplus::GraphicsPath xp;
                AddRoundedRectPath(xp, static_cast<float>(item.closeRc.left), static_cast<float>(item.closeRc.top),
                    static_cast<float>(item.closeRc.right - item.closeRc.left), static_cast<float>(item.closeRc.bottom - item.closeRc.top), 5.0f);
                Gdiplus::SolidBrush xb(Gdiplus::Color(255, 210, 56, 68));
                g.FillPath(&xb, &xp);
            }
            float xcx = (item.closeRc.left + item.closeRc.right) * 0.5f;
            float xcy = (item.closeRc.top + item.closeRc.bottom) * 0.5f;
            Gdiplus::Pen xPen(xHov ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(255, 168, 184, 206), 1.4f);
            xPen.SetStartCap(Gdiplus::LineCapRound); xPen.SetEndCap(Gdiplus::LineCapRound);
            g.DrawLine(&xPen, xcx - 3.0f, xcy - 3.0f, xcx + 3.0f, xcy + 3.0f);
            g.DrawLine(&xPen, xcx + 3.0f, xcy - 3.0f, xcx - 3.0f, xcy + 3.0f);

            if (!item.hThumb && item.hIcon && (item.thumbRc.bottom - item.thumbRc.top) >= 40) {
                int tx = (item.thumbRc.left + item.thumbRc.right) / 2 - 16;
                int ty = (item.thumbRc.top + item.thumbRc.bottom) / 2 - 16;
                if (Gdiplus::Bitmap* crisp = GetCachedCrispIcon(item.hIcon, 32)) {
                    g.DrawImage(crisp, tx, ty, 32, 32);
                } else {
                    DrawIconEx(mem, tx, ty, item.hIcon, 32, 32, 0, nullptr, DI_NORMAL);
                }
            }
            if (i + 1 < g_shell.hoverThumbs.size()) {
                Gdiplus::Pen div(GdipColor(ShellBorderColor(), 180), 1.0f);
                float dx = static_cast<float>(item.cardRc.right + 3);
                g.DrawLine(&div, dx, 8.0f, dx, static_cast<float>(h - 8));
            }
        }

        // Single clean rounded outer border
        Gdiplus::GraphicsPath outer;
        AddRoundedRectPath(outer, 0.5f, 0.5f, static_cast<float>(w - 1), static_cast<float>(h - 1), 8.0f);
        Gdiplus::Pen obd(GdipColor(ShellBorderColor(), 255), 1.0f);
        g.DrawPath(&obd, &outer);
    }

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK HoverCardWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintTaskbarHoverCard(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }
        case WM_MOUSEMOVE: {
            if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID);
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hc = -1, hx = -1;
            for (size_t i = 0; i < g_shell.hoverThumbs.size(); ++i) {
                if (PtInRect(&g_shell.hoverThumbs[i].closeRc, pt)) { hc = static_cast<int>(i); hx = static_cast<int>(i); break; }
                if (PtInRect(&g_shell.hoverThumbs[i].cardRc, pt)) { hc = static_cast<int>(i); break; }
            }
            if (hc != g_shell.hoverCardIdx || hx != g_shell.hoverCloseIdx) {
                g_shell.hoverCardIdx = hc; g_shell.hoverCloseIdx = hx;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_shell.hoverCardIdx != -1 || g_shell.hoverCloseIdx != -1) {
                g_shell.hoverCardIdx = g_shell.hoverCloseIdx = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (g_shell.hwndBar) SetTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID, 240, nullptr);
            return 0;
        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            HWND target = nullptr;
            bool closeClick = false;
            for (const auto& item : g_shell.hoverThumbs) {
                if (PtInRect(&item.closeRc, pt)) { target = item.targetHwnd; closeClick = true; break; }
                if (PtInRect(&item.cardRc, pt)) { target = item.targetHwnd; break; }
            }
            HideTaskbarHoverCard();
            if (target && IsWindow(target)) {
                if (closeClick) PostMessageW(target, WM_CLOSE, 0, 0);
                else ActivateWindowCleanly(target);
            }
            return 0;
        }
        case WM_DESTROY:
            UnregisterHoverThumbnails();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowTaskbarHoverCardForSlot(const BarSlot& s) {
    if (!g_shell.hwndBar || s.kind != BarSlotKind::AppIcon || !s.isRunning) {
        if (g_shell.hwndHoverCard && IsWindowVisible(g_shell.hwndHoverCard)) {
            SetTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID, 240, nullptr);
        }
        return;
    }
    std::vector<HWND> validWins;
    for (HWND h : s.groupHwnds) {
        if (h && IsWindow(h) && validWins.size() < 4) validWins.push_back(h);
    }
    if (validWins.empty() && s.targetHwnd && IsWindow(s.targetHwnd)) validWins.push_back(s.targetHwnd);
    if (validWins.empty()) return;

    KillTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID);
    UnregisterHoverThumbnails();

    const bool lite = g_shell.ultraLiteMode;
    const int cardW = 184, cardH = lite ? 28 : 124, gap = 6, pad = 6;
    int count = static_cast<int>(validWins.size());
    int totalW = pad * 2 + count * cardW + (count - 1) * gap;
    int totalH = pad * 2 + cardH;

    if (!g_shell.hwndHoverCard) {
        static bool regHC = false;
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        if (!regHC) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = HoverCardWndProc; wc.hInstance = hInst;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ShellBaiHoverCard";
            RegisterClassExW(&wc);
            regHC = true;
        }
        g_shell.hwndHoverCard = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ShellBaiHoverCard", L"",
            WS_POPUP, 0, 0, totalW, totalH, g_shell.hwndBar, nullptr, hInst, nullptr);
        if (g_shell.hwndHoverCard) {
            DWORD corner = 2; DwmSetWindowAttribute(g_shell.hwndHoverCard, 33, &corner, sizeof(corner));
        }
    }
    if (!g_shell.hwndHoverCard) return;

    // Position and show the DWM destination window FIRST (and never call SetWindowRgn on a DWM thumbnail host!)
    RECT barRc{}; GetWindowRect(g_shell.hwndBar, &barRc);
    int anchorX = static_cast<int>(barRc.left) + (static_cast<int>(s.rc.left) + static_cast<int>(s.rc.right)) / 2;
    int x = std::clamp<int>(anchorX - totalW / 2, 6, std::max<int>(6, static_cast<int>(barRc.right) - totalW - 6));
    int y = ComputePopupYForTaskbar(barRc, totalH, 6);
    SetWindowPos(g_shell.hwndHoverCard, HWND_TOPMOST, x, y, totalW, totalH, SWP_NOACTIVATE | SWP_SHOWWINDOW);

    BOOL dwmEnabled = FALSE;
    DwmIsCompositionEnabled(&dwmEnabled);

    for (int i = 0; i < count; ++i) {
        HWND target = validWins[static_cast<size_t>(i)];
        int cx = pad + i * (cardW + gap);
        HoverThumbItem item{};
        item.targetHwnd = target;
        wchar_t tBuf[128]{};
        if (InternalGetWindowText(target, tBuf, 128) > 0) item.title = tBuf;
        else item.title = s.label;
        item.hIcon = s.hIcon ? s.hIcon : GetFastIconForWindow(target);
        item.cardRc = {cx, pad, cx + cardW, pad + cardH};
        item.closeRc = {cx + cardW - 22, pad + 2, cx + cardW - 2, pad + 22};
        item.thumbRc = lite ? RECT{0, 0, 0, 0} : RECT{cx + 4, pad + 26, cx + cardW - 4, pad + cardH - 4};

        if (!lite && dwmEnabled && !IsIconic(target)) {
            HTHUMBNAIL ht = nullptr;
            if (SUCCEEDED(DwmRegisterThumbnail(g_shell.hwndHoverCard, target, &ht)) && ht) {
                SIZE srcSz{};
                RECT dstRc = item.thumbRc;
                if (SUCCEEDED(DwmQueryThumbnailSourceSize(ht, &srcSz)) && srcSz.cx > 0 && srcSz.cy > 0) {
                    int boxW = dstRc.right - dstRc.left;
                    int boxH = dstRc.bottom - dstRc.top;
                    double sc = std::min<double>(static_cast<double>(boxW) / static_cast<double>(srcSz.cx),
                                                 static_cast<double>(boxH) / static_cast<double>(srcSz.cy));
                    int dw = std::max<int>(1, static_cast<int>(srcSz.cx * sc));
                    int dh = std::max<int>(1, static_cast<int>(srcSz.cy * sc));
                    dstRc.left = item.thumbRc.left + (boxW - dw) / 2;
                    dstRc.top = item.thumbRc.top + (boxH - dh) / 2;
                    dstRc.right = dstRc.left + dw;
                    dstRc.bottom = dstRc.top + dh;
                }
                DWM_THUMBNAIL_PROPERTIES props{};
                props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY;
                props.rcDestination = dstRc;
                props.fVisible = TRUE;
                props.opacity = 255;
                props.fSourceClientAreaOnly = FALSE;
                if (SUCCEEDED(DwmUpdateThumbnailProperties(ht, &props))) {
                    item.hThumb = ht;
                } else {
                    DwmUnregisterThumbnail(ht);
                }
            }
        }
        g_shell.hoverThumbs.push_back(std::move(item));
    }

    InvalidateRect(g_shell.hwndHoverCard, nullptr, FALSE);
    UpdateWindow(g_shell.hwndHoverCard);
}

LRESULT CALLBACK TaskbarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_shell.msgShellHook != 0 && msg == g_shell.msgShellHook) {
        if (wp == HSHELL_APPCOMMAND) {
            UINT cmd = GET_APPCOMMAND_LPARAM(lp);
            if (cmd == APPCOMMAND_VOLUME_MUTE) { HandleVolumeKeyAction(VK_VOLUME_MUTE, 2); return TRUE; }
            if (cmd == APPCOMMAND_VOLUME_DOWN) { HandleVolumeKeyAction(VK_VOLUME_DOWN, 2); return TRUE; }
            if (cmd == APPCOMMAND_VOLUME_UP) { HandleVolumeKeyAction(VK_VOLUME_UP, 2); return TRUE; }
            if (cmd == APPCOMMAND_MEDIA_PLAY_PAUSE) { HandleMediaKeyAction(VK_MEDIA_PLAY_PAUSE); return FALSE; }
            if (cmd == APPCOMMAND_MEDIA_NEXTTRACK) { HandleMediaKeyAction(VK_MEDIA_NEXT_TRACK); return FALSE; }
            if (cmd == APPCOMMAND_MEDIA_PREVIOUSTRACK) { HandleMediaKeyAction(VK_MEDIA_PREV_TRACK); return FALSE; }
            if (cmd == APPCOMMAND_MEDIA_STOP) { HandleMediaKeyAction(VK_MEDIA_STOP); return FALSE; }
        } else if (wp == HSHELL_WINDOWCREATED || wp == HSHELL_WINDOWDESTROYED ||
                   wp == HSHELL_WINDOWACTIVATED || wp == HSHELL_RUDEAPPACTIVATED || wp == HSHELL_REDRAW) {
            g_shell.shellDirty = true;
            if (!g_shell.barMouseDown) {
                SetTimer(hwnd, TIMER_SHELL_DEBOUNCE_ID, 90, nullptr);
            }
        }
        return 0;
    }
    switch (msg) {
        case WM_CREATE: {
            g_shell.hwndBar = hwnd;
            AllowIpcMessages(hwnd);
            SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(std::clamp<int>(g_shell.taskbarAlpha, 165, 255)), LWA_ALPHA);

            RebuildShellThemeBrushes();
            RebuildShellFonts();

            g_shell.hwndTooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            SetWindowPos(g_shell.hwndTooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

            SetStockTaskbarVisible(false);
            CreateTrayReceiverIfStockAbsent(GetModuleHandleW(nullptr));
            LoadPinnedAppsOnceOrFromIni();
            LoadWallpaperAndDesktopIcons();
            StartAsyncShortcutPreload();

            RegisterHotKey(hwnd, HOTKEY_SEARCH_ID, MOD_CONTROL, VK_SPACE);
            RegisterHotKey(hwnd, HOTKEY_START_ID, MOD_CONTROL | MOD_SHIFT, VK_SPACE);
            RegisterHotKey(hwnd, HOTKEY_CLIP_ID, MOD_CONTROL | MOD_SHIFT, 'B');
            if (g_shell.hwndTrayHost != nullptr || FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr) {
                RegisterHotKey(hwnd, HOTKEY_VOL_MUTE_ID, 0, VK_VOLUME_MUTE);
                RegisterHotKey(hwnd, HOTKEY_VOL_DOWN_ID, 0, VK_VOLUME_DOWN);
                RegisterHotKey(hwnd, HOTKEY_VOL_UP_ID, 0, VK_VOLUME_UP);
                g_shell.volHotkeysReg = true;
            }
            SyncClipListener();

            g_shell.hKbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
            g_shell.hFgHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, ForegroundEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);

            g_shell.msgShellHook = RegisterWindowMessageW(L"SHELLHOOK");
            RAWINPUTDEVICE rid{};
            rid.usUsagePage = 0x0C;
            rid.usUsage = 0x01;
            rid.dwFlags = RIDEV_INPUTSINK;
            rid.hwndTarget = hwnd;
            RegisterRawInputDevices(&rid, 1, sizeof(rid));

            // Remove 200s foreground lock timeout in-memory while ShellBai acts as shell
            SystemParametersInfoW(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, nullptr, 0);
            RegisterTaskbarAppBar();
            g_shell.refreshIntervalMs = 0;
            SyncTaskbarRefreshTimer();
            UpdateTrayStrings();
            RebuildTaskbarSlots(true);
            return 0;
        }

        case WM_SHELLBAI_WINE: {
            HWND fg = GetForegroundWindow();
            if (fg && fg != g_shell.hwndBar && fg != g_shell.hwndDesktop && IsWindowFullscreenOnPrimary(fg)) {
                ShowWindowAsync(fg, SW_MINIMIZE);
            }
            ShowTaskbarImmediately();
            OpenExplorerWindow();
            RebuildTaskbarSlots(true);
            return 0;
        }
        case WM_SHELLBAI_RUN_DLG:
            ShowTaskbarImmediately();
            OpenBuiltInRunDialog();
            return 0;
        case WM_SHELLBAI_POWER_DLG:
            ShowTaskbarImmediately();
            OpenBuiltInPowerDialog();
            return 0;
        case WM_SHELLBAI_WIND: {
            BarSlot tmp{BarSlotKind::ShowDesktop};
            TriggerSlotAction(tmp, false);
            return 0;
        }
        case WM_SHELLBAI_SNAP:
            SnapForegroundWindow(wp);
            return 0;
        case WM_SHELLBAI_TOGGLE_START:
            OpenOrToggleStartMenu();
            return 0;
        case WM_SHELLBAI_ACTIVATE_HWND: {
            HWND target = reinterpret_cast<HWND>(lp);
            if (target && IsWindow(target)) ActivateWindowCleanly(target);
            return 0;
        }
        case WM_SHELLBAI_FG_CHANGED:
            UpdateFullscreenAutoHide();
            if (!g_shell.hiddenForFullscreen) {
                RebuildTaskbarSlots(false);
                RefreshRecycleBinIconOnly();
            }
            return 0;
        case WM_SHELLBAI_TASKMGR:
            LaunchPath(L"taskmgr.exe");
            return 0;
        case WM_SHELLBAI_SNIP:
            StartRegionSnipper();
            return 0;
        case WM_SHELLBAI_PRINTSCREEN:
            CaptureFullScreenScreenshot();
            return 0;
        case WM_SHELLBAI_VOLUME_KEY:
            HandleVolumeKeyAction(wp, static_cast<int>(lp));
            return 0;
        case WM_SHELLBAI_MEDIA_KEY:
            HandleMediaKeyAction(wp);
            return 0;
        case WM_INPUT:
            HandleRawConsumerInput(reinterpret_cast<HRAWINPUT>(lp));
            return 0;
        case WM_SHELLBAI_ALTTAB_STEP:
            HandleAltTabStep(wp != 0);
            return 0;
        case WM_SHELLBAI_ALTTAB_COMMIT:
            HandleAltTabCommit(false);
            return 0;
        case WM_SHELLBAI_ALTTAB_CANCEL:
            HandleAltTabCommit(true);
            return 0;
        case WM_APPCOMMAND: {
            UINT cmd = GET_APPCOMMAND_LPARAM(lp);
            if (cmd == APPCOMMAND_VOLUME_MUTE) { HandleVolumeKeyAction(VK_VOLUME_MUTE, 2); return TRUE; }
            if (cmd == APPCOMMAND_VOLUME_DOWN) { HandleVolumeKeyAction(VK_VOLUME_DOWN, 2); return TRUE; }
            if (cmd == APPCOMMAND_VOLUME_UP) { HandleVolumeKeyAction(VK_VOLUME_UP, 2); return TRUE; }
            break;
        }
        case WM_SHELLBAI_SHORTCUTS_READY: {
            auto* list = reinterpret_cast<std::vector<AppShortcut>*>(lp);
            g_shell.shortcutsLoading = false;
            g_shell.shortcutsLoaded = true;
            if (list) {
                ClearShortcuts();
                g_shell.shortcuts.swap(*list);
                delete list;
                if (g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) FilterStartApps(false);
                if (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) FilterQuickSearch();
            }
            TrimProcessWorkingSet();
            return 0;
        }

        case WM_SHELLBAI_IPC:
            if (wp == IPC_OPEN_HUB) OpenHubWindow(false);
            else if (wp == IPC_OPEN_EXPLORER) OpenExplorerWindow();
            else if (wp == IPC_OPEN_REG) OpenRegWindow();
            else if (wp == IPC_RELOAD_CONFIG) { ReloadShellConfig(); ApplyShellAppearanceLive(true); }
            else if (wp == IPC_SHUTDOWN_SHELL) DestroyWindow(hwnd);
            return 0;

        case WM_CLIPBOARDUPDATE: SetTimer(hwnd, TIMER_CLIP_DEFER_ID, 150, nullptr); return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                ReleaseCachedAudioEndpoint();
                UpdateTrayStrings(true);
                RegisterTaskbarAppBar();
                RebuildTaskbarSlots(true);
            }
            return TRUE;
        case WM_ENDSESSION:
            if (wp) {
                if (g_shell.hKbHook) { UnhookWindowsHookEx(g_shell.hKbHook); g_shell.hKbHook = nullptr; }
                if (g_shell.hFgHook) { UnhookWinEvent(g_shell.hFgHook); g_shell.hFgHook = nullptr; }
                SetShellEcoMode(false);
            }
            return 0;
        case WM_DPICHANGED:
        case WM_DISPLAYCHANGE:
            RebuildShellFonts();
            g_shell.taskbarHeight = ComputeTaskbarHeight();
            RegisterTaskbarAppBar(); LoadWallpaperAndDesktopIcons(); RebuildTaskbarSlots(true); return 0;
        case WM_SIZE: RebuildTaskbarSlots(true); return 0;
        case WM_ERASEBKGND: return 1;

        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintTaskbar(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }

        case WM_LBUTTONDOWN: {
            HideTaskbarHoverCard();
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            g_shell.barMouseDown = false;
            g_shell.barDragging = false;
            g_shell.barDragSlotIdx = -1;
            for (size_t i = 0; i < g_shell.slots.size(); ++i) {
                if (!PtInRect(&g_shell.slots[i].rc, pt)) continue;
                if (g_shell.slots[i].kind == BarSlotKind::AppIcon) {
                    g_shell.barMouseDown = true;
                    g_shell.barDragSlotIdx = static_cast<int>(i);
                    g_shell.barDragStartX = pt.x;
                    g_shell.barDragCurX = pt.x;
                    SetCapture(hwnd);
                } else {
                    TriggerSlotAction(g_shell.slots[i], false);
                }
                break;
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g_shell.barMouseDown && g_shell.barDragSlotIdx >= 0 && static_cast<size_t>(g_shell.barDragSlotIdx) < g_shell.slots.size()) {
                if (!g_shell.barDragging && std::abs(pt.x - g_shell.barDragStartX) >= 6) {
                    g_shell.barDragging = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                if (g_shell.barDragging) {
                    g_shell.barDragCurX = pt.x;
                    int targetIdx = -1;
                    for (size_t i = 0; i < g_shell.slots.size(); ++i) {
                        if (g_shell.slots[i].kind == BarSlotKind::AppIcon &&
                            pt.x >= g_shell.slots[i].rc.left && pt.x <= g_shell.slots[i].rc.right) {
                            targetIdx = static_cast<int>(i);
                            break;
                        }
                    }
                    if (targetIdx >= 0 && targetIdx != g_shell.barDragSlotIdx) {
                        const auto& srcSlot = g_shell.slots[static_cast<size_t>(g_shell.barDragSlotIdx)];
                        const auto& dstSlot = g_shell.slots[static_cast<size_t>(targetIdx)];
                        if (srcSlot.isPinned && dstSlot.isPinned) {
                            auto findPinIdx = [&](const std::wstring& p) -> int {
                                for (size_t k = 0; k < g_shell.pinnedApps.size(); ++k) {
                                    if (_wcsicmp(g_shell.pinnedApps[k].path.c_str(), p.c_str()) == 0) return static_cast<int>(k);
                                }
                                return -1;
                            };
                            int piA = findPinIdx(srcSlot.path);
                            int piB = findPinIdx(dstSlot.path);
                            if (piA >= 0 && piB >= 0 && piA != piB) {
                                PinnedItem moved = std::move(g_shell.pinnedApps[static_cast<size_t>(piA)]);
                                g_shell.pinnedApps.erase(g_shell.pinnedApps.begin() + piA);
                                g_shell.pinnedApps.insert(g_shell.pinnedApps.begin() + piB, std::move(moved));
                                SavePinnedAppsToIni();
                                g_shell.barDragSlotIdx = targetIdx;
                                g_shell.hoverIndex = targetIdx;
                                RebuildTaskbarSlots(true);
                            }
                        } else if (!srcSlot.isPinned && !dstSlot.isPinned && srcSlot.targetHwnd && dstSlot.targetHwnd) {
                            auto ia = std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), srcSlot.targetHwnd);
                            auto ib = std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), dstSlot.targetHwnd);
                            if (ia != g_shell.runningWinOrder.end() && ib != g_shell.runningWinOrder.end() && ia != ib) {
                                HWND movedH = *ia;
                                size_t posB = static_cast<size_t>(ib - g_shell.runningWinOrder.begin());
                                g_shell.runningWinOrder.erase(ia);
                                if (posB > g_shell.runningWinOrder.size()) posB = g_shell.runningWinOrder.size();
                                g_shell.runningWinOrder.insert(g_shell.runningWinOrder.begin() + static_cast<ptrdiff_t>(posB), movedH);
                                g_shell.barDragSlotIdx = targetIdx;
                                g_shell.hoverIndex = targetIdx;
                                RebuildTaskbarSlots(true);
                            }
                        }
                    }
                    return 0;
                }
            }
            int found = -1;
            for (size_t i = 0; i < g_shell.slots.size(); ++i) if (PtInRect(&g_shell.slots[i].rc, pt)) { found = static_cast<int>(i); break; }
            if (found != g_shell.hoverIndex) {
                int prevHover = g_shell.hoverIndex;
                g_shell.hoverIndex = found;
                InvalidateTaskbarSlot(hwnd, prevHover);
                InvalidateTaskbarSlot(hwnd, found);
                if (found >= 0 && static_cast<size_t>(found) < g_shell.slots.size() &&
                    g_shell.slots[static_cast<size_t>(found)].kind == BarSlotKind::AppIcon &&
                    g_shell.slots[static_cast<size_t>(found)].isRunning) {
                    ShowTaskbarHoverCardForSlot(g_shell.slots[static_cast<size_t>(found)]);
                } else if (g_shell.hwndHoverCard && IsWindowVisible(g_shell.hwndHoverCard)) {
                    SetTimer(hwnd, TIMER_HOVER_CARD_HIDE_ID, 240, nullptr);
                }
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (!g_shell.barDragging && g_shell.hoverIndex != -1) { int prev = g_shell.hoverIndex; g_shell.hoverIndex = -1; InvalidateTaskbarSlot(hwnd, prev); }
            if (g_shell.hwndHoverCard && IsWindowVisible(g_shell.hwndHoverCard)) {
                SetTimer(hwnd, TIMER_HOVER_CARD_HIDE_ID, 240, nullptr);
            }
            return 0;

        case WM_MBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& s : g_shell.slots) {
                if (s.kind == BarSlotKind::AppIcon && PtInRect(&s.rc, pt) && !s.path.empty()) {
                    HideTaskbarHoverCard();
                    LaunchPath(s.path);
                    break;
                }
            }
            return 0;
        }

        case WM_CAPTURECHANGED:
            if (g_shell.barMouseDown || g_shell.barDragging) {
                g_shell.barMouseDown = false;
                g_shell.barDragging = false;
                g_shell.barDragSlotIdx = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP: {
            bool wasDragging = g_shell.barDragging;
            if (g_shell.barMouseDown) {
                ReleaseCapture();
                g_shell.barMouseDown = false;
                g_shell.barDragging = false;
                g_shell.barDragSlotIdx = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (wasDragging) return 0;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& s : g_shell.slots) if (s.kind == BarSlotKind::AppIcon && PtInRect(&s.rc, pt)) { TriggerSlotAction(s, false); break; }
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            HideTaskbarHoverCard();
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& s : g_shell.slots) {
                if (!PtInRect(&s.rc, pt)) continue;
                if (s.kind == BarSlotKind::TrayApp &&
                    s.trayIdx >= 0 && static_cast<size_t>(s.trayIdx) < g_shell.trayIcons.size()) {
                    const auto& ti = g_shell.trayIcons[static_cast<size_t>(s.trayIdx)];
                    if (ti.ownerHwnd && IsWindow(ti.ownerHwnd) && ti.callbackMsg) {
                        DWORD ownerPid = 0;
                        GetWindowThreadProcessId(ti.ownerHwnd, &ownerPid);
                        if (ownerPid) AllowSetForegroundWindow(ownerPid);
                        SetForegroundWindow(ti.ownerHwnd);
                        if (ti.uVersion >= NOTIFYICON_VERSION_4) {
                            POINT scr{}; GetCursorPos(&scr);
                            WPARAM anchor = MAKEWPARAM(static_cast<WORD>(scr.x), static_cast<WORD>(scr.y));
                            WORD idWord = static_cast<WORD>(ti.uID & 0xFFFF);
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, anchor, MAKELPARAM(WM_LBUTTONDBLCLK, idWord));
                        } else {
                            PostMessageW(ti.ownerHwnd, ti.callbackMsg, ti.uID, WM_LBUTTONDBLCLK);
                        }
                    }
                } else {
                    // Never drop rapid clicks on Start, AppIcon, Volume, Clock, Search, Files, Clip, or ShowDesktop!
                    TriggerSlotAction(s, false);
                }
                break;
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            POINT scr{}; GetCursorPos(&scr);

            for (size_t i = 0; i < g_shell.slots.size(); ++i) {
                const auto& s = g_shell.slots[i];
                if (!PtInRect(&s.rc, pt)) continue;

                if (s.kind == BarSlotKind::Start) {
                    ShowShellDarkMenu(hwnd, scr, {
                        {IDM_START_RUN,       ShellMenuGlyph::Run,        L"Run (Win+R)"},
                        {0},
                        {IDM_START_CMD,       ShellMenuGlyph::Terminal,   L"Command Prompt"},
                        {IDM_START_CMD_ADMIN, ShellMenuGlyph::Admin,      L"CMD (Admin)"},
                        {IDM_START_PS,        ShellMenuGlyph::PowerShell, L"PowerShell"},
                        {IDM_START_PS_ADMIN,  ShellMenuGlyph::Admin,      L"PowerShell (Admin)"},
                        {0},
                        {IDM_BAR_TASKMGR,     ShellMenuGlyph::TaskMgr,    L"Task Manager"},
                        {IDM_BAR_EXPLORER,    ShellMenuGlyph::Folder,     L"ExplorerBai"},
                        {IDM_BAR_REG,         ShellMenuGlyph::Props,      L"RegBai"},
                        {IDM_BAR_HUB,         ShellMenuGlyph::Hub,        L"ShellBai Hub"},
                    }, {
                        {IDM_START_LOCK,     ShellMenuGlyph::Lock,    L"Lock PC", false, {}},
                        {IDM_START_RESTART,  ShellMenuGlyph::Restart, L"Restart", false, {}},
                        {IDM_START_SHUTDOWN, ShellMenuGlyph::Power,   L"Shut down", true, {}},
                    }, 188);
                    return 0;
                }
                if (s.kind == BarSlotKind::TrayApp || s.kind == BarSlotKind::TrayNet || s.kind == BarSlotKind::TrayVol || s.kind == BarSlotKind::TrayClock) {
                    TriggerSlotAction(s, true);
                    return 0;
                }
                if (s.kind == BarSlotKind::Search || s.kind == BarSlotKind::Files || s.kind == BarSlotKind::Clip) {
                    UINT cid = (s.kind == BarSlotKind::Search) ? IDM_TOGGLE_BTN_SEARCH : ((s.kind == BarSlotKind::Files) ? IDM_TOGGLE_BTN_FILES : IDM_TOGGLE_BTN_CLIP);
                    const wchar_t* lbl = (s.kind == BarSlotKind::Search) ? L"Unpin Search" : ((s.kind == BarSlotKind::Files) ? L"Unpin ExplorerBai" : L"Unpin Clipboard");
                    ShowShellDarkMenu(hwnd, scr, {{cid, ShellMenuGlyph::Unpin, lbl}}, {}, 172);
                    return 0;
                }
                if (s.kind == BarSlotKind::AppIcon) {
                    HideTaskbarHoverCard();
                    g_shell.contextSlotIdx = static_cast<int>(i);
                    g_shell.contextSlotPath = s.path;
                    g_shell.contextSlotHwnd = s.targetHwnd;
                    bool hasPath = !s.path.empty() && fs::exists(s.path);
                    bool running = s.isRunning && s.targetHwnd && IsWindow(s.targetHwnd);

                    std::vector<ShellMenuQuickBtn> q;
                    if (running) q.push_back({IDM_SLOT_OPEN, ShellMenuGlyph::Open, L"Switch to Window", false, {}});
                    else if (hasPath) q.push_back({IDM_SLOT_OPEN, ShellMenuGlyph::Open, L"Open", false, {}});
                    if (hasPath) q.push_back({IDM_SLOT_NEW_INST, ShellMenuGlyph::NewWin, L"New Window", false, {}});
                    if (hasPath) q.push_back({IDM_SLOT_RUN_ADMIN, ShellMenuGlyph::Admin, L"Run as Admin", false, {}});
                    if (hasPath) q.push_back({IDM_SLOT_OPEN_LOC, ShellMenuGlyph::Folder, L"Open File Location", false, {}});
                    if (running) q.push_back({IDM_SLOT_CLOSE_WIN, ShellMenuGlyph::Close, L"Close Window", true, {}});

                    std::vector<ShellMenuItem> rows;
                    if (s.isPinned) rows.push_back({IDM_SLOT_UNPIN, ShellMenuGlyph::Unpin, L"Unpin from Taskbar"});
                    else if (hasPath) rows.push_back({IDM_SLOT_PIN, ShellMenuGlyph::Pin, L"Pin to Taskbar"});
                    if (hasPath) rows.push_back({IDM_SLOT_OPEN_LOC, ShellMenuGlyph::Folder, L"Open File Location"});
                    if (hasPath) rows.push_back({IDM_SLOT_PROPS, ShellMenuGlyph::Props, L"Properties"});
                    if (running) {
                        rows.push_back({0});
                        rows.push_back({IDM_SLOT_MIN_RESTORE, ShellMenuGlyph::Minimize, IsIconic(s.targetHwnd) ? L"Restore" : L"Minimize"});
                        rows.push_back({IDM_SLOT_END_TASK, ShellMenuGlyph::EndTask, L"End Task", false, true});
                    }
                    ShowShellDarkMenu(hwnd, scr, std::move(rows), std::move(q), 192);
                    return 0;
                }
            }

            ShowShellDarkMenu(hwnd, scr, {
                {IDM_BAR_TASKMGR,       ShellMenuGlyph::TaskMgr, L"Task Manager"},
                {IDM_BAR_CUSTOMIZE,     ShellMenuGlyph::Hub,     L"Customize Shell..."},
                {IDM_BAR_HUB,           ShellMenuGlyph::Hub,     L"ShellBai Hub"},
                {0},
                {IDM_TOGGLE_BTN_SEARCH, ShellMenuGlyph::Check,   L"Show Search Icon", g_shell.showSearchBtn},
                {IDM_TOGGLE_BTN_FILES,  ShellMenuGlyph::Check,   L"Show Explorer Icon", g_shell.showFilesBtn},
                {IDM_TOGGLE_BTN_CLIP,   ShellMenuGlyph::Check,   L"Show Clipboard Icon", g_shell.showClipBtn},
                {0},
                {IDM_TOGGLE_CENTERED,   ShellMenuGlyph::Check,   L"Centered Icons", g_shell.centeredTaskbar},
                {IDM_TOGGLE_OLED,       ShellMenuGlyph::Check,   L"True OLED Stealth", g_shell.oledTheme},
                {IDM_TOGGLE_COMPACT,    ShellMenuGlyph::Check,   L"Compact Bar (38px)", g_shell.compactTaskbar},
                {IDM_TOGGLE_STATS,      ShellMenuGlyph::Check,   L"CPU / RAM Pill", g_shell.showStatsPill},
                {IDM_TOGGLE_ULTRALITE,  ShellMenuGlyph::Check,   L"Ultra-Lite Mode", g_shell.ultraLiteMode},
                {0},
                {IDM_BAR_EXPLORER,      ShellMenuGlyph::Folder,  L"ExplorerBai"},
                {IDM_BAR_REFRESH,       ShellMenuGlyph::Refresh, L"Refresh Shell"},
                {IDM_BAR_EXIT,          ShellMenuGlyph::Close,   L"Exit & Restore Stock", false, true},
            }, {}, 192);
            return 0;
        }

        case WM_TIMER:
            if (wp == TIMER_CLIP_DEFER_ID) { KillTimer(hwnd, TIMER_CLIP_DEFER_ID); CaptureClipboardText(); }
            else if (wp == TIMER_TOAST_HIDE_ID) { KillTimer(hwnd, TIMER_TOAST_HIDE_ID); if (g_shell.hwndToast) ShowWindow(g_shell.hwndToast, SW_HIDE); }
            else if (wp == TIMER_VOL_OSD_ANIM_ID) { StepSmoothVolumeOsd(); }
            else if (wp == TIMER_HOVER_CARD_HIDE_ID) { HideTaskbarHoverCard(); }
            else if (wp == TIMER_POPUP_ANIM_ID) { StepPopupSlideFadeAnim(); }
            else if (wp == TIMER_SHELL_DEBOUNCE_ID) {
                KillTimer(hwnd, TIMER_SHELL_DEBOUNCE_ID);
                UpdateFullscreenAutoHide();
                if (!g_shell.hiddenForFullscreen && !g_shell.barMouseDown) RebuildTaskbarSlots(false);
            }
            else if (wp == TIMER_ALTTAB_WATCHDOG_ID) {
                if (!g_shell.altTabActive) {
                    KillTimer(hwnd, TIMER_ALTTAB_WATCHDOG_ID);
                } else if ((GetAsyncKeyState(VK_MENU) & 0x8000) == 0) {
                    g_shell.altKeyDown = false;
                    HandleAltTabCommit(false);
                }
            }
            else if (wp == TIMER_REFRESH_ID) {
                UpdateFullscreenAutoHide();
                // Strict Game Mode pause: zero background polling while a fullscreen game is active
                if (!g_shell.hiddenForFullscreen) {
                    std::wstring prevClock = g_shell.clockText;
                    std::wstring prevStats = g_shell.statsText;
                    int prevVol = g_shell.volPercent;
                    bool prevMute = g_shell.volMuted;
                    bool prevNet = g_shell.netOnline;

                    UpdateTrayStrings(false);
                    bool trayChanged = (prevClock != g_shell.clockText) || (prevVol != g_shell.volPercent) ||
                                       (prevMute != g_shell.volMuted) || (prevNet != g_shell.netOnline) ||
                                       (g_shell.showStatsPill && prevStats != g_shell.statsText);
                    bool periodicFallback = ((++g_shell.shellPollTick % 3) == 0);
                    if (!g_shell.barMouseDown && (g_shell.shellDirty || trayChanged || periodicFallback)) {
                        RebuildTaskbarSlots(false);
                    }

                    int stepSec = std::max<int>(1, static_cast<int>(g_shell.refreshIntervalMs / 1000));
                    g_shell.rbPollTick += stepSec;
                    if (g_shell.rbPollTick >= 10) {
                        g_shell.rbPollTick = 0;
                        RefreshRecycleBinIconOnly();
                    }

                    bool anyOpen = (g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) ||
                                   (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) ||
                                   (g_shell.hwndCalPopup && IsWindowVisible(g_shell.hwndCalPopup)) ||
                                   (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) ||
                                   (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) ||
                                   g_shell.altTabActive;
                    if (anyOpen) {
                        g_shell.idleTrimTicks = 0;
                        g_shell.idleTrimmed = false;
                    } else if (!g_shell.idleTrimmed) {
                        g_shell.idleTrimTicks += stepSec;
                        if (g_shell.idleTrimTicks >= 45) {
                            g_shell.idleTrimmed = true;
                            ReleaseShortcutIconsOnly();
                            TrimProcessWorkingSet();
                        }
                    }
                }
            }
            return 0;

        case WM_HOTKEY:
            if (wp == HOTKEY_VOL_MUTE_ID) { HandleVolumeKeyAction(VK_VOLUME_MUTE, 4); return 0; }
            if (wp == HOTKEY_VOL_DOWN_ID) { HandleVolumeKeyAction(VK_VOLUME_DOWN, 4); return 0; }
            if (wp == HOTKEY_VOL_UP_ID) { HandleVolumeKeyAction(VK_VOLUME_UP, 4); return 0; }
            if (wp == HOTKEY_SEARCH_ID && g_shell.enableQuickSearch) {
                ShowTaskbarImmediately();
                BarSlot tmp{BarSlotKind::Search}; TriggerSlotAction(tmp);
            } else if (wp == HOTKEY_START_ID && g_shell.enableStartMenu) {
                ShowTaskbarImmediately();
                BarSlot tmp{BarSlotKind::Start}; TriggerSlotAction(tmp);
            } else if (wp == HOTKEY_CLIP_ID && g_shell.enableClipBai) {
                ShowTaskbarImmediately();
                BarSlot tmp{BarSlotKind::Clip}; TriggerSlotAction(tmp);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDM_START_RUN: OpenBuiltInRunDialog(); return 0;
                case IDM_START_CMD: LaunchTerminalAtProfile(); return 0;
                case IDM_START_CMD_ADMIN: {
                    std::wstring prof = GetUserProfileDir();
                    std::wstring args = L"/k cd /d \"" + prof + L"\"";
                    ShellExecuteW(hwnd, L"runas", L"cmd.exe", args.c_str(), prof.c_str(), SW_SHOWNORMAL);
                    return 0;
                }
                case IDM_START_PS: LaunchPath(L"powershell.exe", L"", GetUserProfileDir()); return 0;
                case IDM_START_PS_ADMIN: {
                    std::wstring prof = GetUserProfileDir();
                    std::wstring args = L"-NoExit -Command \"Set-Location '" + prof + L"'\"";
                    ShellExecuteW(hwnd, L"runas", L"powershell.exe", args.c_str(), prof.c_str(), SW_SHOWNORMAL);
                    return 0;
                }
                case IDM_START_LOCK: LockWorkStation(); return 0;
                case IDM_START_RESTART: LaunchPath(L"shutdown.exe", L"/r /t 0"); return 0;
                case IDM_START_SHUTDOWN: LaunchPath(L"shutdown.exe", L"/s /t 0"); return 0;
                case IDM_BAR_TASKMGR: LaunchPath(L"taskmgr.exe"); return 0;
                case IDM_BAR_HUB: OpenHubWindow(false); return 0;
                case IDM_BAR_EXPLORER: OpenExplorerWindow(); return 0;
                case IDM_BAR_REG: OpenRegWindow(); return 0;
                case IDM_BAR_REFRESH: LoadWallpaperAndDesktopIcons(); StartAsyncShortcutPreload(); UpdateTrayStrings(); RebuildTaskbarSlots(true); return 0;
                case IDM_BAR_EXIT: DestroyWindow(hwnd); return 0;
                case IDM_SLOT_OPEN:
                    if (g_shell.contextSlotHwnd && IsWindow(g_shell.contextSlotHwnd)) {
                        ActivateWindowCleanly(g_shell.contextSlotHwnd);
                    } else if (!g_shell.contextSlotPath.empty()) {
                        LaunchPath(g_shell.contextSlotPath);
                    }
                    return 0;
                case IDM_SLOT_NEW_INST:
                    if (!g_shell.contextSlotPath.empty()) LaunchPath(g_shell.contextSlotPath);
                    return 0;
                case IDM_SLOT_RUN_ADMIN:
                    if (!g_shell.contextSlotPath.empty()) {
                        std::wstring dir = fs::path(g_shell.contextSlotPath).parent_path().wstring();
                        ShellExecuteW(hwnd, L"runas", g_shell.contextSlotPath.c_str(), nullptr, dir.empty() ? nullptr : dir.c_str(), SW_SHOWNORMAL);
                    }
                    return 0;
                case IDM_SLOT_OPEN_LOC:
                    if (!g_shell.contextSlotPath.empty()) {
                        std::wstring parent = fs::path(g_shell.contextSlotPath).parent_path().wstring();
                        if (!parent.empty()) OpenExplorerAtPath(parent);
                    }
                    return 0;
                case IDM_SLOT_PROPS:
                    if (!g_shell.contextSlotPath.empty()) {
                        SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_INVOKEIDLIST;
                        sei.hwnd = hwnd; sei.lpVerb = L"properties"; sei.lpFile = g_shell.contextSlotPath.c_str();
                        sei.nShow = SW_SHOW; ShellExecuteExW(&sei);
                    }
                    return 0;
                case IDM_SLOT_MIN_RESTORE:
                    if (g_shell.contextSlotHwnd && IsWindow(g_shell.contextSlotHwnd)) {
                        if (IsIconic(g_shell.contextSlotHwnd)) ActivateWindowCleanly(g_shell.contextSlotHwnd);
                        else ShowWindowAsync(g_shell.contextSlotHwnd, SW_MINIMIZE);
                    }
                    return 0;
                case IDM_SLOT_PIN:
                    if (!g_shell.contextSlotPath.empty()) {
                        AddPinnedItemFromPath(g_shell.contextSlotPath);
                        SavePinnedAppsToIni();
                        RebuildTaskbarSlots(true);
                    }
                    return 0;
                case IDM_SLOT_UNPIN:
                    if (!g_shell.contextSlotPath.empty()) {
                        auto it = std::find_if(g_shell.pinnedApps.begin(), g_shell.pinnedApps.end(),
                            [&](const PinnedItem& p) { return _wcsicmp(p.path.c_str(), g_shell.contextSlotPath.c_str()) == 0; });
                        if (it != g_shell.pinnedApps.end()) {
                            if (it->hIcon) { g_shell.crispIconCache.erase(it->hIcon); DestroyIcon(it->hIcon); }
                            g_shell.pinnedApps.erase(it);
                            SavePinnedAppsToIni();
                            RebuildTaskbarSlots(true);
                        }
                    }
                    return 0;
                case IDM_SLOT_CLOSE_WIN:
                    if (g_shell.contextSlotHwnd && IsWindow(g_shell.contextSlotHwnd)) {
                        PostMessageW(g_shell.contextSlotHwnd, WM_CLOSE, 0, 0);
                    }
                    return 0;
                case IDM_SLOT_END_TASK:
                    if (g_shell.contextSlotHwnd && IsWindow(g_shell.contextSlotHwnd)) {
                        DWORD pid = 0;
                        GetWindowThreadProcessId(g_shell.contextSlotHwnd, &pid);
                        if (pid && pid != GetCurrentProcessId()) {
                            if (HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid)) {
                                TerminateProcess(hProc, 1);
                                CloseHandle(hProc);
                                RebuildTaskbarSlots(true);
                            }
                        }
                    }
                    return 0;
                case IDM_TOGGLE_BTN_SEARCH:
                    g_shell.showSearchBtn = !g_shell.showSearchBtn;
                    WritePrivateProfileStringW(L"Taskbar", L"ShowSearchBtn", g_shell.showSearchBtn ? L"1" : L"0", g_shell.iniPath.c_str());
                    RebuildTaskbarSlots(true);
                    return 0;
                case IDM_TOGGLE_BTN_FILES:
                    g_shell.showFilesBtn = !g_shell.showFilesBtn;
                    WritePrivateProfileStringW(L"Taskbar", L"ShowFilesBtn", g_shell.showFilesBtn ? L"1" : L"0", g_shell.iniPath.c_str());
                    RebuildTaskbarSlots(true);
                    return 0;
                case IDM_TOGGLE_BTN_CLIP:
                    g_shell.showClipBtn = !g_shell.showClipBtn;
                    WritePrivateProfileStringW(L"Taskbar", L"ShowClipBtn", g_shell.showClipBtn ? L"1" : L"0", g_shell.iniPath.c_str());
                    RebuildTaskbarSlots(true);
                    return 0;
                case IDM_BAR_CUSTOMIZE:
                    OpenCustomizeWindowInternal();
                    return 0;
                case IDM_TOGGLE_CENTERED:
                    g_shell.centeredTaskbar = !g_shell.centeredTaskbar;
                    SaveShellCustomizationsToIni();
                    ApplyShellAppearanceLive(false);
                    return 0;
                case IDM_TOGGLE_OLED:
                    g_shell.themePreset = (g_shell.themePreset == 1) ? 0 : 1;
                    g_shell.customBgEnabled = false;
                    SaveShellCustomizationsToIni();
                    ApplyShellAppearanceLive(false);
                    return 0;
                case IDM_TOGGLE_COMPACT:
                    g_shell.compactTaskbar = !g_shell.compactTaskbar;
                    g_shell.taskbarHeightCustom = g_shell.compactTaskbar ? TASKBAR_HEIGHT_COMPACT : TASKBAR_HEIGHT_STD;
                    SaveShellCustomizationsToIni();
                    ApplyShellAppearanceLive(true);
                    return 0;
                case IDM_TOGGLE_STATS:
                    g_shell.showStatsPill = !g_shell.showStatsPill;
                    SaveShellCustomizationsToIni();
                    ApplyShellAppearanceLive(false);
                    return 0;
                case IDM_TOGGLE_ULTRALITE:
                    g_shell.ultraLiteMode = !g_shell.ultraLiteMode;
                    if (g_shell.ultraLiteMode) g_shell.showStatsPill = false;
                    SaveShellCustomizationsToIni();
                    ApplyShellAppearanceLive(false);
                    return 0;
                case IDM_NET_NCPA: LaunchControlApplet(L"ncpa.cpl"); return 0;
                case IDM_NET_SETTINGS: LaunchControlApplet(L"inetcpl.cpl"); return 0;
                case IDM_VOL_MUTE_TOGGLE: {
                    bool nextMute = !g_shell.volMuted;
                    SetMasterVolume(-1, &nextMute);
                    UpdateTrayStrings();
                    RebuildTaskbarSlots(true);
                    return 0;
                }
                case IDM_VOL_MIXER:
                    for (const auto& s : g_shell.slots) if (s.kind == BarSlotKind::TrayVol) { TriggerSlotAction(s, false); break; }
                    return 0;
                case IDM_VOL_SOUNDS: LaunchControlApplet(L"mmsys.cpl"); return 0;
                case IDM_CLK_ADJUST: LaunchControlApplet(L"timedate.cpl"); return 0;
                case IDM_CLK_COPY: {
                    std::wstring stamp = g_shell.dateText + L" " + g_shell.clockText;
                    if (OpenClipboard(hwnd)) {
                        EmptyClipboard();
                        size_t bytes = (stamp.size() + 1) * sizeof(wchar_t);
                        if (HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
                            if (void* ptr = GlobalLock(hMem)) { memcpy(ptr, stamp.c_str(), bytes); GlobalUnlock(hMem); SetClipboardData(CF_UNICODETEXT, hMem); }
                        }
                        CloseClipboard();
                    }
                    return 0;
                }
                case IDM_CLK_TASKMGR: LaunchPath(L"taskmgr.exe"); return 0;
            }
            break;

        case WM_DESTROY: {
            KillTimer(hwnd, TIMER_REFRESH_ID);
            KillTimer(hwnd, TIMER_CLIP_DEFER_ID);
            KillTimer(hwnd, TIMER_TOAST_HIDE_ID);
            KillTimer(hwnd, TIMER_VOL_OSD_ANIM_ID);
            KillTimer(hwnd, TIMER_HOVER_CARD_HIDE_ID);
            KillTimer(hwnd, TIMER_POPUP_ANIM_ID);
            KillTimer(hwnd, TIMER_SHELL_DEBOUNCE_ID);
            KillTimer(hwnd, TIMER_ALTTAB_WATCHDOG_ID);
            g_shell.animActive = false;
            UnregisterHoverThumbnails();
            g_shell.volOsdAnimActive = false;
            FreeTaskbarBackBuffer();
            FreeStartMenuBackBuffer();
            FreeVolPopupBackBuffer();
            FreeCalPopupBackBuffer();
            FreeHoverCardBackBuffer();
            FreeVolOsdBackBuffer();
            FreeAltTabBackBuffer();
            CloseShellDarkMenu();
            CloseCustomizeWindowInternal();
            if (g_shell.hKbHook) { UnhookWindowsHookEx(g_shell.hKbHook); g_shell.hKbHook = nullptr; }
            if (g_shell.hFgHook) { UnhookWinEvent(g_shell.hFgHook); g_shell.hFgHook = nullptr; }
            if (g_shell.clipListenerActive) { RemoveClipboardFormatListener(hwnd); g_shell.clipListenerActive = false; }
            UnregisterHotKey(hwnd, HOTKEY_SEARCH_ID);
            UnregisterHotKey(hwnd, HOTKEY_START_ID);
            UnregisterHotKey(hwnd, HOTKEY_CLIP_ID);
            if (g_shell.volHotkeysReg) {
                UnregisterHotKey(hwnd, HOTKEY_VOL_MUTE_ID);
                UnregisterHotKey(hwnd, HOTKEY_VOL_DOWN_ID);
                UnregisterHotKey(hwnd, HOTKEY_VOL_UP_ID);
                g_shell.volHotkeysReg = false;
            }
            if (g_shell.hHidDll) { FreeLibrary(g_shell.hHidDll); g_shell.hHidDll = nullptr; }
            if (g_shell.appBarRegistered) {
                APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = hwnd;
                SHAppBarMessage(ABM_REMOVE, &abd);
                g_shell.appBarRegistered = false;
            }
            if (g_shell.hasSavedWorkArea) {
                SystemParametersInfoW(SPI_SETWORKAREA, 0, &g_shell.savedWorkArea, SPIF_SENDCHANGE);
                g_shell.hasSavedWorkArea = false;
            }
            if (g_shell.taskmanRegistered) {
                DeregisterShellHookWindow(hwnd);
                if (HMODULE hUser = GetModuleHandleW(L"user32.dll")) {
                    using fnSetTaskman = BOOL(WINAPI*)(HWND);
                    if (auto setTaskman = reinterpret_cast<fnSetTaskman>(GetProcAddress(hUser, "SetTaskmanWindow"))) setTaskman(nullptr);
                }
                g_shell.taskmanRegistered = false;
            }
            if (g_shell.hasSavedMinMetrics) {
                SystemParametersInfoW(SPI_SETMINIMIZEDMETRICS, sizeof(MINIMIZEDMETRICS), &g_shell.savedMinMetrics, SPIF_SENDCHANGE);
                g_shell.hasSavedMinMetrics = false;
            }
            CleanupSnipOverlay();
            ClearAppAudioSessions();
            for (HWND p : {g_shell.hwndDesktop, g_shell.hwndTrayHost, g_shell.hwndTooltip, g_shell.hwndStartTooltip, g_shell.hwndCalTooltip, g_shell.hwndToast, g_shell.hwndVolOsd, g_shell.hwndHoverCard, g_shell.hwndAltTab, g_shell.hwndRunDlg, g_shell.hwndPowerDlg, g_shell.hwndStartPopup,
                           g_shell.hwndSearchPopup, g_shell.hwndClipPopup, g_shell.hwndVolPopup, g_shell.hwndCalPopup}) {
                if (p && IsWindow(p)) DestroyWindow(p);
            }
            g_shell.hwndDesktop = g_shell.hwndTrayHost = g_shell.hwndTooltip = g_shell.hwndStartTooltip = g_shell.hwndCalTooltip = g_shell.hwndToast = g_shell.hwndVolOsd = g_shell.hwndHoverCard = g_shell.hwndAltTab = nullptr;
            g_shell.hwndStartPopup = g_shell.hwndSearchPopup = g_shell.hwndClipPopup = nullptr;
            g_shell.hwndVolPopup = g_shell.hwndCalPopup = g_shell.hwndRunDlg = g_shell.hwndPowerDlg = nullptr;

            if (g_shell.hidStockTaskbar) SetStockTaskbarVisible(true);

            for (auto& t : g_shell.trayIcons) if (t.hIcon) DestroyIcon(t.hIcon);
            g_shell.trayIcons.clear();
            ClearPinnedApps();
            ClearDesktopItems();
            ClearShortcuts();
            g_shell.shortcutsLoaded = false;
            g_shell.shortcutsLoading = false;
            FreeDesktopWallpaperCache();
            g_shell.cachedWallpaperPath.clear();
            g_shell.slots.clear();
            g_shell.crispIconCache.clear();
            for (const auto& [h, ic] : g_shell.windowIconCache) {
                if (g_shell.windowIconOwned[h] && ic) DestroyIcon(ic);
            }
            g_shell.windowIconCache.clear();
            g_shell.windowIconOwned.clear();
            g_shell.windowIconFallbackTick.clear();
            g_shell.windowExeCache.clear();
            g_shell.windowAumidCache.clear();
            g_shell.runningWinOrder.clear();
            g_shell.lastStateKey.clear();
            g_shell.lastTooltipState.clear();

            FreeShellFonts();
            FreeShellThemeBrushes();
            ReleaseCachedAudioEndpoint();
            SetShellEcoMode(false);
            g_shell.hwndBar = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


} // namespace shellbai

using namespace shellbai;


bool IsShellTaskbarOpen() {
    return g_shell.hwndBar != nullptr && IsWindow(g_shell.hwndBar);
}

void CloseShellTaskbar() {
    if (IsShellTaskbarOpen()) DestroyWindow(g_shell.hwndBar);
}

void NotifyShellRecycleBinChanged() {
    RefreshRecycleBinIconOnly();
}

void OpenShellCustomizeDialog() {
    OpenCustomizeWindowInternal();
}

void OpenShellTaskbar() {
    if (IsShellTaskbarOpen()) { ShowWindow(g_shell.hwndBar, SW_SHOW); return; }
    // Never create a second overlapping ShellBaiTaskbar (e.g. from an elevated Hub instance)
    if (HWND existingBar = FindWindowW(L"ShellBaiTaskbar", nullptr); existingBar && IsWindow(existingBar)) {
        PostMessageW(existingBar, WM_SHELLBAI_IPC, IPC_RELOAD_CONFIG, 0);
        ShowWindow(existingBar, SW_SHOWNOACTIVATE);
        return;
    }
    InitShellFileIcons();
    ReloadShellConfig();


    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        auto regClass = [&](const wchar_t* name, WNDPROC proc, UINT style = 0) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.style = style; wc.lpfnWndProc = proc; wc.hInstance = hInst;
            wc.hIcon = LoadAppIcon(false); wc.hIconSm = LoadAppIcon(true);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = nullptr; wc.lpszClassName = name;
            RegisterClassExW(&wc);
        };
        regClass(L"ShellBaiDesktopHost", DesktopHostProc, CS_DBLCLKS);
        regClass(L"ShellBaiTaskbar", TaskbarWndProc, CS_DBLCLKS);
        regClass(L"ShellBaiStartPopup", StartPopupProc);
        regClass(L"ShellBaiSearchPopup", SearchPopupProc);
        regClass(L"ShellBaiClipPopup", ClipPopupProc);
        regClass(L"ShellBaiVolPopup", VolPopupProc);
        regClass(L"ShellBaiCalPopup", CalPopupProc);
        registered = true;
    }

    // Create Desktop wallpaper + icons host only when explorer.exe and another DesktopHost are absent
    if ((FindWindowW(L"Progman", nullptr) == nullptr || FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr) &&
        FindWindowW(L"ShellBaiDesktopHost", nullptr) == nullptr) {
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        int deskY = g_shell.taskbarOnTop ? g_shell.taskbarHeight : 0;
        g_shell.hwndDesktop = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ShellBaiDesktopHost", L"",
            WS_POPUP | WS_VISIBLE, 0, deskY, sw, sh - g_shell.taskbarHeight, nullptr, nullptr, hInst, nullptr);
    }

    g_shell.hwndBar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"ShellBaiTaskbar", L"ShellBai",
        WS_POPUP | WS_CLIPCHILDREN, 0, 0, 800, g_shell.taskbarHeight, nullptr, nullptr, hInst, nullptr);
    g_shell.hwndStartPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiStartPopup", L"", WS_POPUP, 0, 0, 340, 460, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndSearchPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiSearchPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 384, 344, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndClipPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiClipPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 362, 316, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndVolPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiVolPopup", L"", WS_POPUP, 0, 0, 276, 78, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndCalPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiCalPopup", L"", WS_POPUP, 0, 0, 265, 248, g_shell.hwndBar, nullptr, hInst, nullptr);
    TrimProcessWorkingSet();
}

bool HandleShellAccelerator(const MSG& msg) {
    if (g_shell.hwndPowerDlg && IsWindow(g_shell.hwndPowerDlg) && GetAncestor(msg.hwnd, GA_ROOT) == g_shell.hwndPowerDlg) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) { DestroyWindow(g_shell.hwndPowerDlg); return true; }
            if (msg.wParam == VK_RETURN) { SubmitPowerDialog(g_shell.hwndPowerDlg); return true; }
        }
        return false;
    }
    if (g_shell.hwndRunDlg && IsWindow(g_shell.hwndRunDlg) && GetAncestor(msg.hwnd, GA_ROOT) == g_shell.hwndRunDlg) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) {
                DestroyWindow(g_shell.hwndRunDlg);
                return true;
            }
            if (msg.wParam == VK_RETURN) {
                bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                SubmitRunDialog(g_shell.hwndRunDlg, ctrl && shift);
                return true;
            }
        }
        return false;
    }
    if (!IsShellTaskbarOpen()) return false;
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
        if ((g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) ||
            (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) ||
            (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) ||
            (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) ||
            (g_shell.hwndCalPopup && IsWindowVisible(g_shell.hwndCalPopup))) {
            CloseAllPopups();
            return true;
        }
    }
    if (msg.message == WM_KEYDOWN && g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup) && !g_shell.startRows.empty()) {
        int total = static_cast<int>(g_shell.startRows.size());
        const int maxVisible = 13;
        auto stepSelectable = [&](int from, int dir) -> int {
            int cur = from + dir;
            while (cur >= 0 && cur < total && g_shell.startRows[static_cast<size_t>(cur)].kind == StartRowKind::Header) cur += dir;
            return (cur >= 0 && cur < total) ? cur : from;
        };
        if (msg.wParam == VK_DOWN || msg.wParam == VK_UP || msg.wParam == VK_NEXT || msg.wParam == VK_PRIOR) {
            if (msg.wParam == VK_DOWN) g_shell.startSelectedIdx = stepSelectable(g_shell.startSelectedIdx, 1);
            else if (msg.wParam == VK_UP) g_shell.startSelectedIdx = stepSelectable(g_shell.startSelectedIdx, -1);
            else if (msg.wParam == VK_NEXT) {
                int t = std::min<int>(total - 1, std::max<int>(0, g_shell.startSelectedIdx) + maxVisible);
                g_shell.startSelectedIdx = (g_shell.startRows[static_cast<size_t>(t)].kind == StartRowKind::Header) ? stepSelectable(t, 1) : t;
            } else if (msg.wParam == VK_PRIOR) {
                int t = std::max<int>(0, g_shell.startSelectedIdx - maxVisible);
                g_shell.startSelectedIdx = (g_shell.startRows[static_cast<size_t>(t)].kind == StartRowKind::Header) ? stepSelectable(t, 1) : t;
            }
            if (g_shell.startSelectedIdx < g_shell.startScroll) g_shell.startScroll = g_shell.startSelectedIdx;
            if (g_shell.startSelectedIdx >= g_shell.startScroll + maxVisible) g_shell.startScroll = g_shell.startSelectedIdx - maxVisible + 1;
            InvalidateRect(g_shell.hwndStartPopup, nullptr, FALSE);
            return true;
        }
        if (msg.wParam == VK_RIGHT || msg.wParam == VK_LEFT) {
            if (g_shell.startSelectedIdx >= 0 && static_cast<size_t>(g_shell.startSelectedIdx) < g_shell.startRows.size()) {
                const auto& row = g_shell.startRows[static_cast<size_t>(g_shell.startSelectedIdx)];
                if (row.kind == StartRowKind::Folder && ((msg.wParam == VK_RIGHT && !row.expanded) || (msg.wParam == VK_LEFT && row.expanded))) {
                    ActivateStartRow(g_shell.startSelectedIdx);
                    return true;
                }
            }
        }
    }
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
        if (g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup) && !g_shell.startRows.empty()) {
            int sel = std::clamp<int>(g_shell.startSelectedIdx, 0, static_cast<int>(g_shell.startRows.size()) - 1);
            ActivateStartRow(sel);
            return true;
        }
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
                PasteClipToPreviousWindow(static_cast<size_t>(sel));
                return true;
            }
        }
    }
    return false;
}
