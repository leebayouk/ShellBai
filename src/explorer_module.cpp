#include "app_common.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace {

enum ControlId : int {
    ID_TAB_BAR = 1000,
    ID_BTN_NEW_TAB,
    ID_BTN_CLOSE_TAB,
    ID_BTN_BACK,
    ID_BTN_FORWARD,
    ID_BTN_UP,
    ID_BTN_REFRESH,
    ID_EDIT_ADDRESS,
    ID_EDIT_SEARCH,
    ID_TREE_NAV,
    ID_LIST_FILES,
    ID_STATUSBAR,

    IDM_FILE_NEW_TAB = 2001,
    IDM_FILE_CLOSE_TAB,
    IDM_FILE_NEW_FOLDER,
    IDM_FILE_OPEN,
    IDM_FILE_CUT,
    IDM_FILE_COPY,
    IDM_FILE_PASTE,
    IDM_FILE_RENAME,
    IDM_FILE_DELETE,
    IDM_FILE_OPEN_TERMINAL,
    IDM_FILE_FOLDER_SIZE,
    IDM_FILE_PROPERTIES,
    IDM_FILE_COPY_PATH,
    IDM_FILE_EXIT,
    IDM_VIEW_REFRESH,
    IDM_VIEW_HIDDEN,
    IDM_HELP_ABOUT
};

struct FileEntry {
    std::wstring name;
    std::wstring extLower;
    std::wstring dateStr;
    std::wstring typeStr;
    std::wstring sizeStr;
    uint64_t sizeBytes = 0;
    FILETIME modifiedTime{};
    DWORD attributes = 0;
    int iconIndex = -1;
    bool isDir = false;
};

struct CachedIconType {
    int iconIndex = 0;
    std::wstring typeName;
};

struct ExplorerTab {
    std::wstring currentPath;
    std::vector<std::wstring> history;
    int historyIndex = -1;
};

struct ExplorerState {
    HWND hwndMain = nullptr;
    HWND hwndTab = nullptr;
    HWND hwndNewTab = nullptr;
    HWND hwndCloseTab = nullptr;
    HWND hwndBack = nullptr;
    HWND hwndForward = nullptr;
    HWND hwndUp = nullptr;
    HWND hwndRefresh = nullptr;
    HWND hwndAddress = nullptr;
    HWND hwndSearch = nullptr;
    HWND hwndTree = nullptr;
    HWND hwndList = nullptr;
    HWND hwndStatus = nullptr;

    HFONT hFont = nullptr;
    HIMAGELIST hSysImageList = nullptr;

    std::vector<ExplorerTab> tabs;
    int activeTab = 0;

    std::wstring currentPath;
    std::wstring searchFilter;
    std::vector<std::wstring> history;
    int historyIndex = -1;

    std::vector<FileEntry> allEntries;
    std::vector<size_t> visibleIndices;
    std::unordered_map<std::wstring, CachedIconType> extCache;

    int sortColumn = 0;
    bool sortAscending = true;
    bool showHidden = false;
    int splitterX = 220;
    bool draggingSplitter = false;

    WNDPROC origAddressProc = nullptr;
    WNDPROC origSearchProc = nullptr;
};

ExplorerState g_exp;

std::wstring ToLower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(std::towlower(ch));
    return out;
}

std::wstring FormatFileTime(const FILETIME& ft) {
    FILETIME localFt{}; SYSTEMTIME st{};
    if (!FileTimeToLocalFileTime(&ft, &localFt) || !FileTimeToSystemTime(&localFt, &st)) return L"";
    wchar_t buf[64]{};
    swprintf_s(buf, L"%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return buf;
}

std::wstring FormatSize(uint64_t bytes) {
    wchar_t buf[64]{};
    if (bytes > 0xFFFFFFFFULL) {
        double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
        swprintf_s(buf, L"%.2f GB", gb);
        return buf;
    }
    if (StrFormatByteSizeW(static_cast<DWORD>(bytes), buf, 64)) return buf;
    return L"";
}

std::wstring TabLabelForPath(const std::wstring& path) {
    fs::path p(path);
    std::wstring name = p.filename().wstring();
    if (name.empty()) name = path;
    if (name.size() > 18) name = name.substr(0, 16) + L"..";
    return name;
}

void SyncCurrentTabState() {
    if (g_exp.activeTab >= 0 && static_cast<size_t>(g_exp.activeTab) < g_exp.tabs.size()) {
        auto& t = g_exp.tabs[static_cast<size_t>(g_exp.activeTab)];
        t.currentPath = g_exp.currentPath;
        t.history = g_exp.history;
        t.historyIndex = g_exp.historyIndex;

        std::wstring lbl = TabLabelForPath(g_exp.currentPath);
        TCITEMW item{}; item.mask = TCIF_TEXT; item.pszText = const_cast<wchar_t*>(lbl.c_str());
        TabCtrl_SetItem(g_exp.hwndTab, g_exp.activeTab, &item);
    }
}

void EnsureEntryShellInfo(FileEntry& entry) {
    if (entry.iconIndex != -1) return;
    bool perFileIcon = (!entry.isDir && (entry.extLower == L".exe" || entry.extLower == L".ico" || entry.extLower == L".lnk"));
    if (perFileIcon) {
        std::wstring full = g_exp.currentPath;
        if (!full.empty() && full.back() != L'\\') full += L'\\';
        full += entry.name;
        SHFILEINFOW sfi{};
        if (SHGetFileInfoW(full.c_str(), entry.attributes, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_TYPENAME | SHGFI_SMALLICON)) {
            entry.iconIndex = sfi.iIcon; entry.typeStr = sfi.szTypeName; return;
        }
    }

    std::wstring cacheKey = entry.isDir ? L"<DIR>" : (entry.extLower.empty() ? L"<NONE>" : entry.extLower);
    auto it = g_exp.extCache.find(cacheKey);
    if (it != g_exp.extCache.end()) { entry.iconIndex = it->second.iconIndex; entry.typeStr = it->second.typeName; return; }
    if (g_exp.extCache.size() > 512) g_exp.extCache.clear();

    SHFILEINFOW sfi{};
    DWORD attrs = entry.isDir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    std::wstring dummyName = entry.isDir ? L"folder" : (L"file" + entry.extLower);
    if (SHGetFileInfoW(dummyName.c_str(), attrs, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_TYPENAME | SHGFI_SMALLICON)) {
        entry.iconIndex = sfi.iIcon; entry.typeStr = sfi.szTypeName;
        g_exp.extCache.emplace(cacheKey, CachedIconType{sfi.iIcon, sfi.szTypeName});
    } else {
        entry.iconIndex = 0; entry.typeStr = entry.isDir ? L"File folder" : L"File";
    }
}

void UpdateStatusBar() {
    if (!g_exp.hwndStatus) return;
    int total = static_cast<int>(g_exp.visibleIndices.size());
    int selectedCount = ListView_GetSelectedCount(g_exp.hwndList);

    std::wstring part0 = std::to_wstring(total) + (total == 1 ? L" item" : L" items");
    std::wstring part1, part2;
    if (selectedCount > 0) {
        part1 = std::to_wstring(selectedCount) + (selectedCount == 1 ? L" item selected" : L" items selected");
        uint64_t totalSelBytes = 0; bool hasFile = false;
        int idx = -1;
        while ((idx = ListView_GetNextItem(g_exp.hwndList, idx, LVNI_SELECTED)) != -1) {
            if (idx >= 0 && static_cast<size_t>(idx) < g_exp.visibleIndices.size()) {
                const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
                if (!e.isDir) { totalSelBytes += e.sizeBytes; hasFile = true; }
            }
        }
        if (hasFile) part2 = FormatSize(totalSelBytes);
    }

    SendMessageW(g_exp.hwndStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(part0.c_str()));
    SendMessageW(g_exp.hwndStatus, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(part1.c_str()));
    SendMessageW(g_exp.hwndStatus, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(part2.c_str()));
}

void ApplyFilterAndSort() {
    g_exp.visibleIndices.clear();
    g_exp.visibleIndices.reserve(g_exp.allEntries.size());
    std::wstring filterLower = ToLower(g_exp.searchFilter);

    for (size_t i = 0; i < g_exp.allEntries.size(); ++i) {
        if (!filterLower.empty() && ToLower(g_exp.allEntries[i].name).find(filterLower) == std::wstring::npos) continue;
        g_exp.visibleIndices.push_back(i);
    }

    std::sort(g_exp.visibleIndices.begin(), g_exp.visibleIndices.end(), [](size_t aIdx, size_t bIdx) {
        const auto& a = g_exp.allEntries[aIdx];
        const auto& b = g_exp.allEntries[bIdx];
        if (a.isDir != b.isDir) return a.isDir > b.isDir;
        int cmp = 0;
        switch (g_exp.sortColumn) {
            case 0: cmp = StrCmpLogicalW(a.name.c_str(), b.name.c_str()); break;
            case 1: cmp = CompareFileTime(&a.modifiedTime, &b.modifiedTime); break;
            case 2: cmp = StrCmpLogicalW(a.extLower.c_str(), b.extLower.c_str()); break;
            case 3: cmp = (a.sizeBytes < b.sizeBytes) ? -1 : ((a.sizeBytes > b.sizeBytes) ? 1 : 0); break;
        }
        if (cmp == 0) cmp = StrCmpLogicalW(a.name.c_str(), b.name.c_str());
        return g_exp.sortAscending ? (cmp < 0) : (cmp > 0);
    });

    ListView_SetItemCountEx(g_exp.hwndList, static_cast<int>(g_exp.visibleIndices.size()), LVSICF_NOSCROLL);
    InvalidateRect(g_exp.hwndList, nullptr, FALSE);
    UpdateStatusBar();
}

void UpdateNavButtons() {
    EnableWindow(g_exp.hwndBack, g_exp.historyIndex > 0);
    EnableWindow(g_exp.hwndForward, g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size());
    fs::path p(g_exp.currentPath);
    EnableWindow(g_exp.hwndUp, p.has_parent_path() && p.parent_path() != p);
}

bool LoadDirectory(const std::wstring& path, bool recordHistory = true) {
    std::wstring cleanPath = path;
    while (cleanPath.size() > 3 && cleanPath.back() == L'\\') cleanPath.pop_back();
    if (cleanPath.size() == 2 && cleanPath[1] == L':') cleanPath += L'\\';

    std::wstring searchPattern = cleanPath;
    if (!searchPattern.empty() && searchPattern.back() != L'\\') searchPattern += L'\\';
    searchPattern += L'*';

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(searchPattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hFind == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_NOT_FOUND) {
        MessageBoxW(g_exp.hwndMain, (L"Cannot open folder:\n" + cleanPath).c_str(), L"ExplorerBai", MB_ICONWARNING | MB_OK);
        return false;
    }

    std::vector<FileEntry> entries;
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            if (!g_exp.showHidden && (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) continue;

            FileEntry e;
            e.name = fd.cFileName;
            e.attributes = fd.dwFileAttributes;
            e.isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            e.modifiedTime = fd.ftLastWriteTime;
            e.dateStr = FormatFileTime(fd.ftLastWriteTime);
            if (!e.isDir) {
                e.sizeBytes = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
                e.sizeStr = FormatSize(e.sizeBytes);
                size_t dot = e.name.rfind(L'.');
                if (dot != std::wstring::npos && dot > 0) e.extLower = ToLower(e.name.substr(dot));
            }
            entries.push_back(std::move(e));
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }

    g_exp.allEntries.swap(entries);
    entries.clear(); entries.shrink_to_fit();

    g_exp.currentPath = cleanPath;
    g_exp.searchFilter.clear();
    SetWindowTextW(g_exp.hwndSearch, L"");
    SetWindowTextW(g_exp.hwndAddress, cleanPath.c_str());

    fs::path p(cleanPath);
    std::wstring title = p.filename().wstring();
    if (title.empty()) title = cleanPath;
    SetWindowTextW(g_exp.hwndMain, (title + L" - ExplorerBai").c_str());

    if (recordHistory) {
        if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) {
            g_exp.history.resize(static_cast<size_t>(g_exp.historyIndex + 1));
        }
        if (g_exp.history.empty() || g_exp.history.back() != cleanPath) {
            g_exp.history.push_back(cleanPath);
            g_exp.historyIndex = static_cast<int>(g_exp.history.size()) - 1;
        }
    }

    SyncCurrentTabState();
    ListView_SetItemState(g_exp.hwndList, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ApplyFilterAndSort();
    UpdateNavButtons();
    TrimProcessWorkingSet();
    return true;
}

void AddNewTab(const std::wstring& initialPath) {
    SyncCurrentTabState();
    ExplorerTab t; t.currentPath = initialPath; t.history.push_back(initialPath); t.historyIndex = 0;
    g_exp.tabs.push_back(t);

    std::wstring lbl = TabLabelForPath(initialPath);
    TCITEMW item{}; item.mask = TCIF_TEXT; item.pszText = const_cast<wchar_t*>(lbl.c_str());
    int idx = static_cast<int>(g_exp.tabs.size()) - 1;
    TabCtrl_InsertItem(g_exp.hwndTab, idx, &item);
    TabCtrl_SetCurSel(g_exp.hwndTab, idx);

    g_exp.activeTab = idx;
    g_exp.history = t.history;
    g_exp.historyIndex = t.historyIndex;
    LoadDirectory(initialPath, false);
}

void SwitchToTab(int idx) {
    if (idx < 0 || static_cast<size_t>(idx) >= g_exp.tabs.size() || idx == g_exp.activeTab) return;
    SyncCurrentTabState();
    g_exp.activeTab = idx;
    const auto& t = g_exp.tabs[static_cast<size_t>(idx)];
    g_exp.history = t.history;
    g_exp.historyIndex = t.historyIndex;
    LoadDirectory(t.currentPath, false);
}

void CloseCurrentTab() {
    if (g_exp.tabs.size() <= 1) return;
    int removeIdx = g_exp.activeTab;
    g_exp.tabs.erase(g_exp.tabs.begin() + removeIdx);
    TabCtrl_DeleteItem(g_exp.hwndTab, removeIdx);
    int nextIdx = std::min(removeIdx, static_cast<int>(g_exp.tabs.size()) - 1);
    g_exp.activeTab = -1;
    TabCtrl_SetCurSel(g_exp.hwndTab, nextIdx);
    SwitchToTab(nextIdx);
}

std::vector<std::wstring> GetSelectedPaths() {
    std::vector<std::wstring> out;
    int idx = -1;
    while ((idx = ListView_GetNextItem(g_exp.hwndList, idx, LVNI_SELECTED)) != -1) {
        if (idx >= 0 && static_cast<size_t>(idx) < g_exp.visibleIndices.size()) {
            std::wstring full = g_exp.currentPath;
            if (!full.empty() && full.back() != L'\\') full += L'\\';
            full += g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]].name;
            out.push_back(std::move(full));
        }
    }
    return out;
}

void CopyOrCutSelectedToClipboard(bool isCut) {
    auto paths = GetSelectedPaths();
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

    if (OpenClipboard(g_exp.hwndMain)) {
        EmptyClipboard();
        SetClipboardData(CF_HDROP, hDrop);
        if (hEffect) SetClipboardData(cfEffect, hEffect);
        CloseClipboard();
    } else {
        GlobalFree(hDrop);
        if (hEffect) GlobalFree(hEffect);
    }
}

void ExecuteDropIntoCurrentFolder(HDROP hDrop, bool isMove) {
    UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
    std::wstring srcList;
    for (UINT i = 0; i < count; ++i) {
        UINT len = DragQueryFileW(hDrop, i, nullptr, 0);
        std::wstring file(len, L'\0');
        DragQueryFileW(hDrop, i, file.data(), len + 1);
        srcList += file; srcList.push_back(L'\0');
    }
    if (srcList.empty()) return;
    srcList.push_back(L'\0');

    std::wstring dst = g_exp.currentPath;
    dst.push_back(L'\0'); dst.push_back(L'\0');

    SHFILEOPSTRUCTW op{};
    op.hwnd = g_exp.hwndMain; op.wFunc = isMove ? FO_MOVE : FO_COPY;
    op.pFrom = srcList.c_str(); op.pTo = dst.c_str(); op.fFlags = FOF_ALLOWUNDO;
    if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) LoadDirectory(g_exp.currentPath, false);
}

void PasteFromClipboard() {
    if (!OpenClipboard(g_exp.hwndMain)) return;
    HANDLE hDrop = GetClipboardData(CF_HDROP);
    if (!hDrop) { CloseClipboard(); return; }
    UINT cfEffect = RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT);
    DWORD dropEffect = DROPEFFECT_COPY;
    if (HANDLE hEffect = GetClipboardData(cfEffect)) {
        if (auto* eff = static_cast<const DWORD*>(GlobalLock(hEffect))) { dropEffect = *eff; GlobalUnlock(hEffect); }
    }
    ExecuteDropIntoCurrentFolder(static_cast<HDROP>(hDrop), (dropEffect & DROPEFFECT_MOVE) != 0);
    CloseClipboard();
}

void CalculateFolderSizeOnDemand() {
    auto paths = GetSelectedPaths();
    fs::path target = paths.empty() ? fs::path(g_exp.currentPath) : fs::path(paths.front());
    uint64_t totalBytes = 0, fileCount = 0;
    std::error_code ec;
    if (fs::is_directory(target, ec)) {
        for (auto it = fs::recursive_directory_iterator(target, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_regular_file(ec)) { totalBytes += it->file_size(ec); ++fileCount; }
        }
    } else if (fs::is_regular_file(target, ec)) {
        totalBytes = fs::file_size(target, ec); fileCount = 1;
    }
    std::wstring info = L"Path: " + target.wstring() + L"\nFiles: " + std::to_wstring(fileCount) + L"\nTotal Size: " + FormatSize(totalBytes);
    MessageBoxW(g_exp.hwndMain, info.c_str(), L"Folder Size - ExplorerBai", MB_ICONINFORMATION | MB_OK);
}

bool PromptInputDialog(HWND parent, const wchar_t* title, const wchar_t* label, std::wstring& value) {
    struct PromptData { std::wstring text; bool accepted = false; HWND hEdit = nullptr; } data{value, false, nullptr};
    const wchar_t* clsName = L"ExplorerBaiPromptDlg";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<PromptData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_CREATE) { SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams)); return 0; }
        if (msg == WM_COMMAND) {
            if (LOWORD(wp) == IDOK && d) {
                int len = GetWindowTextLengthW(d->hEdit);
                d->text.resize(static_cast<size_t>(len));
                if (len > 0) GetWindowTextW(d->hEdit, d->text.data(), len + 1);
                d->accepted = true; DestroyWindow(hwnd); return 0;
            }
            if (LOWORD(wp) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        }
        if (msg == WM_CLOSE) { DestroyWindow(hwnd); return 0; }
        return DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = clsName;
    RegisterClassExW(&wc);

    RECT pr{}; GetWindowRect(parent, &pr);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, clsName, title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        pr.left + (pr.right - pr.left - 380) / 2, pr.top + (pr.bottom - pr.top - 145) / 2, 380, 145, parent, nullptr, wc.hInstance, &data);
    if (!dlg) return false;

    HWND hLbl = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE, 14, 14, 340, 20, dlg, nullptr, wc.hInstance, nullptr);
    data.hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", value.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 14, 38, 336, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND hOk = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 184, 74, 80, 26, dlg, ToMenuId(IDOK), wc.hInstance, nullptr);
    HWND hCancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 270, 74, 80, 26, dlg, ToMenuId(IDCANCEL), wc.hInstance, nullptr);
    for (HWND c : {hLbl, data.hEdit, hOk, hCancel}) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_exp.hFont), TRUE);

    EnableWindow(parent, FALSE); SetFocus(data.hEdit); SendMessageW(data.hEdit, EM_SETSEL, 0, -1);
    MSG m{};
    while (IsWindow(dlg) && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN) { SendMessageW(dlg, WM_COMMAND, IDOK, 0); continue; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0); continue; }
        TranslateMessage(&m); DispatchMessageW(&m);
    }
    EnableWindow(parent, TRUE); SetForegroundWindow(parent);
    if (data.accepted) { value = data.text; return true; }
    return false;
}

void OpenSelectedItem() {
    int idx = ListView_GetNextItem(g_exp.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_exp.visibleIndices.size()) return;
    const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += e.name;
    if (e.isDir) LoadDirectory(full, true);
    else ShellExecuteW(g_exp.hwndMain, L"open", full.c_str(), nullptr, g_exp.currentPath.c_str(), SW_SHOWNORMAL);
}

void CreateNewFolder() {
    std::wstring name = L"New folder";
    if (!PromptInputDialog(g_exp.hwndMain, L"New Folder", L"Folder name:", name) || name.empty()) return;
    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += name;
    if (!CreateDirectoryW(full.c_str(), nullptr)) { MessageBoxW(g_exp.hwndMain, L"Failed to create folder.", L"ExplorerBai", MB_ICONERROR | MB_OK); return; }
    LoadDirectory(g_exp.currentPath, false);
}

void RenameSelectedItem() {
    int idx = ListView_GetNextItem(g_exp.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_exp.visibleIndices.size()) return;
    const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
    std::wstring newName = e.name;
    if (!PromptInputDialog(g_exp.hwndMain, L"Rename", L"New name:", newName) || newName.empty() || newName == e.name) return;
    std::wstring base = g_exp.currentPath;
    if (!base.empty() && base.back() != L'\\') base += L'\\';
    if (!MoveFileW((base + e.name).c_str(), (base + newName).c_str())) { MessageBoxW(g_exp.hwndMain, L"Failed to rename item.", L"ExplorerBai", MB_ICONERROR | MB_OK); return; }
    LoadDirectory(g_exp.currentPath, false);
}

void DeleteSelectedItems() {
    auto paths = GetSelectedPaths();
    if (paths.empty()) return;
    std::wstring doubleNull;
    for (const auto& p : paths) { doubleNull += p; doubleNull.push_back(L'\0'); }
    doubleNull.push_back(L'\0');
    SHFILEOPSTRUCTW op{}; op.hwnd = g_exp.hwndMain; op.wFunc = FO_DELETE; op.pFrom = doubleNull.c_str(); op.fFlags = FOF_ALLOWUNDO;
    if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) LoadDirectory(g_exp.currentPath, false);
}

void ShowSelectedProperties() {
    auto paths = GetSelectedPaths();
    std::wstring full = paths.empty() ? g_exp.currentPath : paths.front();
    SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_INVOKEIDLIST; sei.hwnd = g_exp.hwndMain;
    sei.lpVerb = L"properties"; sei.lpFile = full.c_str(); sei.nShow = SW_SHOW;
    ShellExecuteExW(&sei);
}

void CopySelectedPathToClipboard() {
    auto paths = GetSelectedPaths();
    std::wstring full = paths.empty() ? g_exp.currentPath : paths.front();
    if (OpenClipboard(g_exp.hwndMain)) {
        EmptyClipboard();
        size_t bytes = (full.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* ptr = GlobalLock(hMem)) { memcpy(ptr, full.c_str(), bytes); GlobalUnlock(hMem); SetClipboardData(CF_UNICODETEXT, hMem); }
        }
        CloseClipboard();
    }
}

HTREEITEM InsertTreeNode(HTREEITEM parent, const std::wstring& label, const std::wstring& path, bool hasDummyChild) {
    SHFILEINFOW sfi{}; int icon = 0;
    if (!path.empty() && SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_SMALLICON)) icon = sfi.iIcon;

    auto* storedPath = new std::wstring(path);
    TVINSERTSTRUCTW tvis{}; tvis.hParent = parent; tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_PARAM;
    tvis.item.pszText = const_cast<wchar_t*>(label.c_str());
    tvis.item.iImage = icon; tvis.item.iSelectedImage = icon; tvis.item.lParam = reinterpret_cast<LPARAM>(storedPath);

    HTREEITEM item = TreeView_InsertItem(g_exp.hwndTree, &tvis);
    if (item && hasDummyChild) {
        TVINSERTSTRUCTW dummy{}; dummy.hParent = item; dummy.hInsertAfter = TVI_LAST;
        dummy.item.mask = TVIF_TEXT | TVIF_PARAM; dummy.item.pszText = const_cast<wchar_t*>(L""); dummy.item.lParam = 0;
        TreeView_InsertItem(g_exp.hwndTree, &dummy);
    }
    return item;
}

void PopulateTreeSubfolders(HTREEITEM hItem, const std::wstring& folderPath) {
    HTREEITEM child = TreeView_GetChild(g_exp.hwndTree, hItem);
    while (child) { HTREEITEM next = TreeView_GetNextSibling(g_exp.hwndTree, child); TreeView_DeleteItem(g_exp.hwndTree, child); child = next; }

    std::wstring pattern = folderPath;
    if (!pattern.empty() && pattern.back() != L'\\') pattern += L'\\';
    pattern += L'*';

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchLimitToDirectories, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hFind == INVALID_HANDLE_VALUE) return;

    std::vector<std::wstring> subdirs;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (!g_exp.showHidden && (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) continue;
        subdirs.emplace_back(fd.cFileName);
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);

    std::sort(subdirs.begin(), subdirs.end(), [](const std::wstring& a, const std::wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    for (const auto& name : subdirs) {
        std::wstring full = folderPath;
        if (!full.empty() && full.back() != L'\\') full += L'\\';
        full += name;
        InsertTreeNode(hItem, name, full, true);
    }
}

void PopulateNavigationTree() {
    TreeView_DeleteAllItems(g_exp.hwndTree);
    HTREEITEM quickAccess = InsertTreeNode(TVI_ROOT, L"Quick access", L"", false);
    const std::pair<const wchar_t*, KNOWNFOLDERID> knownFolders[] = {
        {L"Desktop", FOLDERID_Desktop}, {L"Downloads", FOLDERID_Downloads}, {L"Documents", FOLDERID_Documents},
        {L"Pictures", FOLDERID_Pictures}, {L"Music", FOLDERID_Music}, {L"Videos", FOLDERID_Videos},
    };
    for (const auto& [label, fid] : knownFolders) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) { InsertTreeNode(quickAccess, label, p, true); CoTaskMemFree(p); }
    }
    TreeView_Expand(g_exp.hwndTree, quickAccess, TVE_EXPAND);

    HTREEITEM thisPc = InsertTreeNode(TVI_ROOT, L"This PC", L"", false);
    wchar_t drives[512]{};
    DWORD len = GetLogicalDriveStringsW(511, drives);
    for (wchar_t* drv = drives; drv < drives + len && *drv; drv += wcslen(drv) + 1) {
        wchar_t volName[MAX_PATH]{};
        GetVolumeInformationW(drv, volName, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
        std::wstring drvStr(drv); std::wstring cleanDrive = drvStr.substr(0, 2);
        std::wstring label = volName[0] ? (std::wstring(volName) + L" (" + cleanDrive + L")") : (L"Local Disk (" + cleanDrive + L")");
        InsertTreeNode(thisPc, label, drvStr, true);
    }
    TreeView_Expand(g_exp.hwndTree, thisPc, TVE_EXPAND);
}

void LayoutControls(int width, int height) {
    if (width <= 0 || height <= 0) return;
    const int tabH = 26, barY = tabH + 6, barH = 26, btnW = 28, gap = 4, statusH = 24, splitterW = 5;

    MoveWindow(g_exp.hwndTab, 4, 2, std::max(100, width - 68), tabH, TRUE);
    MoveWindow(g_exp.hwndNewTab, width - 60, 2, 26, tabH - 2, TRUE);
    MoveWindow(g_exp.hwndCloseTab, width - 30, 2, 26, tabH - 2, TRUE);

    int x = 6;
    MoveWindow(g_exp.hwndBack, x, barY, btnW, barH, TRUE); x += btnW + gap;
    MoveWindow(g_exp.hwndForward, x, barY, btnW, barH, TRUE); x += btnW + gap;
    MoveWindow(g_exp.hwndUp, x, barY, btnW, barH, TRUE); x += btnW + gap;
    MoveWindow(g_exp.hwndRefresh, x, barY, btnW, barH, TRUE); x += btnW + gap + 2;

    int searchW = std::min(220, std::max(120, width / 4));
    int addressW = std::max(100, width - x - searchW - 14);
    MoveWindow(g_exp.hwndAddress, x, barY, addressW, barH, TRUE);
    MoveWindow(g_exp.hwndSearch, x + addressW + 8, barY, searchW, barH, TRUE);

    int contentY = barY + barH + 6;
    int contentH = std::max(50, height - contentY - statusH);
    int splitX = std::clamp(g_exp.splitterX, 130, std::max(130, width - 200));
    g_exp.splitterX = splitX;

    MoveWindow(g_exp.hwndTree, 0, contentY, splitX, contentH, TRUE);
    MoveWindow(g_exp.hwndList, splitX + splitterW, contentY, std::max(50, width - splitX - splitterW), contentH, TRUE);

    MoveWindow(g_exp.hwndStatus, 0, height - statusH, width, statusH, TRUE);
    int parts[3] = {120, 270, -1};
    SendMessageW(g_exp.hwndStatus, SB_SETPARTS, 3, reinterpret_cast<LPARAM>(parts));
}

LRESULT CALLBACK AddressEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        int len = GetWindowTextLengthW(hwnd);
        std::wstring text(static_cast<size_t>(len), L'\0');
        if (len > 0) { GetWindowTextW(hwnd, text.data(), len + 1); LoadDirectory(text, true); }
        SetFocus(g_exp.hwndList);
        return 0;
    }
    return CallWindowProcW(g_exp.origAddressProc, hwnd, msg, wp, lp);
}

LRESULT CALLBACK SearchEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetWindowTextW(hwnd, L""); SetFocus(g_exp.hwndList); return 0; }
    return CallWindowProcW(g_exp.origSearchProc, hwnd, msg, wp, lp);
}

HMENU BuildMainMenu() {
    HMENU bar = CreateMenu();
    HMENU fileMenu = CreatePopupMenu();
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_NEW_TAB, L"New &Tab\tCtrl+T");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_CLOSE_TAB, L"&Close Tab\tCtrl+W");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_NEW_FOLDER, L"&New Folder\tCtrl+Shift+N");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_OPEN, L"&Open\tEnter");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_OPEN_TERMINAL, L"Open &Terminal Here");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_FOLDER_SIZE, L"Calculate Folder &Size");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_CUT, L"Cu&t\tCtrl+X");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_PASTE, L"&Paste\tCtrl+V");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_RENAME, L"&Rename\tF2");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_DELETE, L"&Delete\tDel");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_COPY_PATH, L"Copy &Path");
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_PROPERTIES, L"P&roperties\tAlt+Enter");
    AppendMenuW(fileMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileMenu, MF_STRING, IDM_FILE_EXIT, L"E&xit");

    HMENU viewMenu = CreatePopupMenu();
    AppendMenuW(viewMenu, MF_STRING, IDM_VIEW_REFRESH, L"&Refresh\tF5");
    AppendMenuW(viewMenu, MF_STRING, IDM_VIEW_HIDDEN, L"Show &Hidden Items");

    HMENU helpMenu = CreatePopupMenu();
    AppendMenuW(helpMenu, MF_STRING, IDM_HELP_ABOUT, L"&About ExplorerBai");

    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(fileMenu), L"&File");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(viewMenu), L"&View");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(helpMenu), L"&Help");
    return bar;
}

void ShowContextMenu(POINT screenPt) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_FILE_OPEN, L"Open");
    AppendMenuW(menu, MF_STRING, IDM_FILE_OPEN_TERMINAL, L"Open Terminal Here");
    AppendMenuW(menu, MF_STRING, IDM_FILE_FOLDER_SIZE, L"Calculate Folder Size");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_FILE_CUT, L"Cut");
    AppendMenuW(menu, MF_STRING, IDM_FILE_COPY, L"Copy");
    AppendMenuW(menu, MF_STRING, IDM_FILE_PASTE, L"Paste");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_FILE_NEW_FOLDER, L"New Folder");
    AppendMenuW(menu, MF_STRING, IDM_FILE_RENAME, L"Rename");
    AppendMenuW(menu, MF_STRING, IDM_FILE_DELETE, L"Delete");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_FILE_COPY_PATH, L"Copy path");
    AppendMenuW(menu, MF_STRING, IDM_FILE_PROPERTIES, L"Properties");
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, g_exp.hwndMain, nullptr);
    DestroyMenu(menu);
}

LRESULT CALLBACK ExplorerWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_exp.hwndMain = hwnd;
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            g_exp.hFont = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)
                ? CreateFontIndirectW(&ncm.lfMessageFont) : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

            SHFILEINFOW sfi{};
            g_exp.hSysImageList = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(L"C:\\", 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_SMALLICON));

            g_exp.hwndTab = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | TCS_FIXEDWIDTH, 0, 0, 0, 0, hwnd, ToMenuId(ID_TAB_BAR), hInst, nullptr);
            g_exp.hwndNewTab = CreateWindowExW(0, L"BUTTON", L"+", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0, hwnd, ToMenuId(ID_BTN_NEW_TAB), hInst, nullptr);
            g_exp.hwndCloseTab = CreateWindowExW(0, L"BUTTON", L"x", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0, hwnd, ToMenuId(ID_BTN_CLOSE_TAB), hInst, nullptr);

            g_exp.hwndBack = CreateWindowExW(0, L"BUTTON", L"<", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0, hwnd, ToMenuId(ID_BTN_BACK), hInst, nullptr);
            g_exp.hwndForward = CreateWindowExW(0, L"BUTTON", L">", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0, hwnd, ToMenuId(ID_BTN_FORWARD), hInst, nullptr);
            g_exp.hwndUp = CreateWindowExW(0, L"BUTTON", L"^", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0, hwnd, ToMenuId(ID_BTN_UP), hInst, nullptr);
            g_exp.hwndRefresh = CreateWindowExW(0, L"BUTTON", L"R", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 0, 0, hwnd, ToMenuId(ID_BTN_REFRESH), hInst, nullptr);
            g_exp.hwndAddress = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, ToMenuId(ID_EDIT_ADDRESS), hInst, nullptr);
            SHAutoComplete(g_exp.hwndAddress, SHACF_FILESYS_DIRS);

            g_exp.hwndSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, ToMenuId(ID_EDIT_SEARCH), hInst, nullptr);
            SendMessageW(g_exp.hwndSearch, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Search folder..."));

            g_exp.origAddressProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_exp.hwndAddress, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(AddressEditProc)));
            g_exp.origSearchProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_exp.hwndSearch, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(SearchEditProc)));

            g_exp.hwndTree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT, 0, 0, 0, 0, hwnd, ToMenuId(ID_TREE_NAV), hInst, nullptr);
            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
            SetWindowTheme(g_exp.hwndTree, L"DarkMode_Explorer", nullptr);
            TreeView_SetBkColor(g_exp.hwndTree, RGB(24, 24, 24));
            TreeView_SetTextColor(g_exp.hwndTree, RGB(235, 235, 235));
            TreeView_SetImageList(g_exp.hwndTree, g_exp.hSysImageList, TVSIL_NORMAL);

            g_exp.hwndList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS, 0, 0, 0, 0, hwnd, ToMenuId(ID_LIST_FILES), hInst, nullptr);
            SetWindowTheme(g_exp.hwndList, L"DarkMode_Explorer", nullptr);
            ListView_SetBkColor(g_exp.hwndList, RGB(20, 20, 20));
            ListView_SetTextColor(g_exp.hwndList, RGB(235, 235, 235));
            ListView_SetTextBkColor(g_exp.hwndList, RGB(20, 20, 20));
            ListView_SetExtendedListViewStyle(g_exp.hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP);
            ListView_SetImageList(g_exp.hwndList, g_exp.hSysImageList, LVSIL_SMALL);

            const struct { const wchar_t* text; int width; int fmt; } cols[] = {
                {L"Name", 340, LVCFMT_LEFT}, {L"Date modified", 140, LVCFMT_LEFT}, {L"Type", 150, LVCFMT_LEFT}, {L"Size", 100, LVCFMT_RIGHT},
            };
            for (int i = 0; i < 4; ++i) {
                LVCOLUMNW col{}; col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
                col.pszText = const_cast<wchar_t*>(cols[i].text); col.cx = cols[i].width; col.fmt = cols[i].fmt;
                ListView_InsertColumn(g_exp.hwndList, i, &col);
            }

            g_exp.hwndStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, hwnd, ToMenuId(ID_STATUSBAR), hInst, nullptr);
            for (HWND t : {g_exp.hwndTab, g_exp.hwndNewTab, g_exp.hwndCloseTab, g_exp.hwndBack, g_exp.hwndForward, g_exp.hwndUp, g_exp.hwndRefresh, g_exp.hwndAddress, g_exp.hwndSearch, g_exp.hwndTree, g_exp.hwndList, g_exp.hwndStatus}) {
                SendMessageW(t, WM_SETFONT, reinterpret_cast<WPARAM>(g_exp.hFont), TRUE);
            }

            DragAcceptFiles(hwnd, TRUE);
            PopulateNavigationTree();

            std::wstring startDir = L"C:\\";
            PWSTR desktop = nullptr;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) && desktop) { startDir = desktop; CoTaskMemFree(desktop); }
            g_exp.tabs.clear(); g_exp.activeTab = 0;
            AddNewTab(startDir);
            return 0;
        }

        case WM_DROPFILES: { HDROP hDrop = reinterpret_cast<HDROP>(wp); ExecuteDropIntoCurrentFolder(hDrop, false); DragFinish(hDrop); return 0; }
        case WM_SIZE: LayoutControls(LOWORD(lp), HIWORD(lp)); return 0;

        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT pt{}; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
                if (pt.y > 64 && pt.x >= g_exp.splitterX - 2 && pt.x <= g_exp.splitterX + 7) { SetCursor(LoadCursorW(nullptr, IDC_SIZEWE)); return TRUE; }
            }
            break;

        case WM_LBUTTONDOWN:
            if (GET_Y_LPARAM(lp) > 64 && GET_X_LPARAM(lp) >= g_exp.splitterX - 2 && GET_X_LPARAM(lp) <= g_exp.splitterX + 7) {
                g_exp.draggingSplitter = true; SetCapture(hwnd); return 0;
            }
            break;

        case WM_MOUSEMOVE:
            if (g_exp.draggingSplitter) { RECT rc{}; GetClientRect(hwnd, &rc); g_exp.splitterX = GET_X_LPARAM(lp); LayoutControls(rc.right, rc.bottom); return 0; }
            break;

        case WM_LBUTTONUP:
            if (g_exp.draggingSplitter) { g_exp.draggingSplitter = false; ReleaseCapture(); return 0; }
            break;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_EDIT_SEARCH && HIWORD(wp) == EN_CHANGE) {
                int len = GetWindowTextLengthW(g_exp.hwndSearch);
                g_exp.searchFilter.resize(static_cast<size_t>(len));
                if (len > 0) GetWindowTextW(g_exp.hwndSearch, g_exp.searchFilter.data(), len + 1);
                ApplyFilterAndSort();
                return 0;
            }
            switch (id) {
                case ID_BTN_NEW_TAB: case IDM_FILE_NEW_TAB: AddNewTab(g_exp.currentPath.empty() ? L"C:\\" : g_exp.currentPath); return 0;
                case ID_BTN_CLOSE_TAB: case IDM_FILE_CLOSE_TAB: CloseCurrentTab(); return 0;
                case ID_BTN_BACK: if (g_exp.historyIndex > 0) { --g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } return 0;
                case ID_BTN_FORWARD: if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) { ++g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } return 0;
                case ID_BTN_UP: { fs::path p(g_exp.currentPath); if (p.has_parent_path() && p.parent_path() != p) LoadDirectory(p.parent_path().wstring(), true); return 0; }
                case ID_BTN_REFRESH: case IDM_VIEW_REFRESH: LoadDirectory(g_exp.currentPath, false); return 0;
                case IDM_VIEW_HIDDEN: g_exp.showHidden = !g_exp.showHidden; CheckMenuItem(GetMenu(hwnd), IDM_VIEW_HIDDEN, MF_BYCOMMAND | (g_exp.showHidden ? MF_CHECKED : MF_UNCHECKED)); LoadDirectory(g_exp.currentPath, false); return 0;
                case IDM_FILE_NEW_FOLDER: CreateNewFolder(); return 0;
                case IDM_FILE_OPEN: OpenSelectedItem(); return 0;
                case IDM_FILE_OPEN_TERMINAL: ShellExecuteW(hwnd, L"open", L"cmd.exe", nullptr, g_exp.currentPath.c_str(), SW_SHOWNORMAL); return 0;
                case IDM_FILE_FOLDER_SIZE: CalculateFolderSizeOnDemand(); return 0;
                case IDM_FILE_CUT: CopyOrCutSelectedToClipboard(true); return 0;
                case IDM_FILE_COPY: CopyOrCutSelectedToClipboard(false); return 0;
                case IDM_FILE_PASTE: PasteFromClipboard(); return 0;
                case IDM_FILE_RENAME: RenameSelectedItem(); return 0;
                case IDM_FILE_DELETE: DeleteSelectedItems(); return 0;
                case IDM_FILE_COPY_PATH: CopySelectedPathToClipboard(); return 0;
                case IDM_FILE_PROPERTIES: ShowSelectedProperties(); return 0;
                case IDM_FILE_EXIT: DestroyWindow(hwnd); return 0;
                case IDM_HELP_ABOUT: MessageBoxW(hwnd, L"ExplorerBai (ShellBai v" SHELLBAI_VERSION_W L")\nLightweight Win32 Windows 10 File Explorer.", L"About ExplorerBai", MB_ICONINFORMATION | MB_OK); return 0;
            }
            break;
        }

        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lp);
            if (hdr->idFrom == ID_TAB_BAR && hdr->code == TCN_SELCHANGE) { SwitchToTab(TabCtrl_GetCurSel(g_exp.hwndTab)); return 0; }
            if (hdr->idFrom == ID_LIST_FILES) {
                switch (hdr->code) {
                    case LVN_GETDISPINFOW: {
                        auto* disp = reinterpret_cast<NMLVDISPINFOW*>(lp);
                        int row = disp->item.iItem;
                        if (row < 0 || static_cast<size_t>(row) >= g_exp.visibleIndices.size()) return 0;
                        auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(row)]];
                        EnsureEntryShellInfo(e);
                        if (disp->item.mask & LVIF_IMAGE) disp->item.iImage = e.iconIndex;
                        if ((disp->item.mask & LVIF_TEXT) && disp->item.pszText && disp->item.cchTextMax > 0) {
                            size_t maxLen = static_cast<size_t>(disp->item.cchTextMax);
                            switch (disp->item.iSubItem) {
                                case 0: wcsncpy_s(disp->item.pszText, maxLen, e.name.c_str(), _TRUNCATE); break;
                                case 1: wcsncpy_s(disp->item.pszText, maxLen, e.dateStr.c_str(), _TRUNCATE); break;
                                case 2: wcsncpy_s(disp->item.pszText, maxLen, e.typeStr.c_str(), _TRUNCATE); break;
                                case 3: wcsncpy_s(disp->item.pszText, maxLen, e.sizeStr.c_str(), _TRUNCATE); break;
                            }
                        }
                        return 0;
                    }
                    case LVN_COLUMNCLICK: {
                        auto* nmlv = reinterpret_cast<NMLISTVIEW*>(lp);
                        if (g_exp.sortColumn == nmlv->iSubItem) g_exp.sortAscending = !g_exp.sortAscending;
                        else { g_exp.sortColumn = nmlv->iSubItem; g_exp.sortAscending = true; }
                        ApplyFilterAndSort();
                        return 0;
                    }
                    case LVN_ITEMCHANGED: case LVN_ODSTATECHANGED: UpdateStatusBar(); return 0;
                    case NM_DBLCLK: OpenSelectedItem(); return 0;
                    case NM_RCLICK: { POINT pt{}; GetCursorPos(&pt); ShowContextMenu(pt); return 0; }
                    case LVN_KEYDOWN: {
                        auto* kd = reinterpret_cast<NMLVKEYDOWN*>(lp);
                        if (kd->wVKey == VK_RETURN) { if (GetKeyState(VK_MENU) & 0x8000) ShowSelectedProperties(); else OpenSelectedItem(); }
                        else if (kd->wVKey == VK_BACK) SendMessageW(hwnd, WM_COMMAND, ID_BTN_UP, 0);
                        else if (kd->wVKey == VK_F2) RenameSelectedItem();
                        else if (kd->wVKey == VK_F5) LoadDirectory(g_exp.currentPath, false);
                        else if (kd->wVKey == VK_DELETE) DeleteSelectedItems();
                        return 0;
                    }
                }
            } else if (hdr->idFrom == ID_TREE_NAV) {
                switch (hdr->code) {
                    case TVN_SELCHANGEDW: {
                        auto* pathPtr = reinterpret_cast<std::wstring*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemNew.lParam);
                        if (pathPtr && !pathPtr->empty()) LoadDirectory(*pathPtr, true);
                        return 0;
                    }
                    case TVN_ITEMEXPANDINGW: {
                        auto* nmtv = reinterpret_cast<NMTREEVIEWW*>(lp);
                        if (nmtv->action == TVE_EXPAND) {
                            auto* pathPtr = reinterpret_cast<std::wstring*>(nmtv->itemNew.lParam);
                            if (pathPtr && !pathPtr->empty()) {
                                HTREEITEM firstChild = TreeView_GetChild(g_exp.hwndTree, nmtv->itemNew.hItem);
                                if (firstChild) {
                                    TVITEMW tvi{}; tvi.mask = TVIF_PARAM; tvi.hItem = firstChild;
                                    TreeView_GetItem(g_exp.hwndTree, &tvi);
                                    if (tvi.lParam == 0) PopulateTreeSubfolders(nmtv->itemNew.hItem, *pathPtr);
                                }
                            }
                        }
                        return 0;
                    }
                    case TVN_DELETEITEMW:
                        delete reinterpret_cast<std::wstring*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemOld.lParam);
                        return 0;
                }
            }
            break;
        }

        case WM_DESTROY:
            if (g_exp.hFont) { DeleteObject(g_exp.hFont); g_exp.hFont = nullptr; }
            g_exp.allEntries.clear(); g_exp.allEntries.shrink_to_fit();
            g_exp.visibleIndices.clear(); g_exp.visibleIndices.shrink_to_fit();
            g_exp.tabs.clear();
            g_exp.hwndMain = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool IsExplorerWindowOpen() {
    return g_exp.hwndMain != nullptr && IsWindow(g_exp.hwndMain);
}

void OpenExplorerWindow() {
    if (IsExplorerWindowOpen()) {
        ShowWindow(g_exp.hwndMain, SW_RESTORE);
        SetForegroundWindow(g_exp.hwndMain);
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ExplorerWndProc; wc.hInstance = hInst;
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1); wc.lpszClassName = L"ExplorerBaiMainWindow";
        RegisterClassExW(&wc);
        registered = true;
    }

    HWND hwnd = CreateWindowExW(0, L"ExplorerBaiMainWindow", L"ExplorerBai", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1080, 680, nullptr, BuildMainMenu(), hInst, nullptr);
    if (hwnd) { ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd); }
}

bool HandleExplorerAccelerator(const MSG& msg) {
    if (!IsExplorerWindowOpen()) return false;
    if (GetAncestor(msg.hwnd, GA_ROOT) != g_exp.hwndMain) return false;
    if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) return false;

    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    bool inList = (GetFocus() == g_exp.hwndList);

    if (ctrl && msg.wParam == 'T') { AddNewTab(g_exp.currentPath.empty() ? L"C:\\" : g_exp.currentPath); return true; }
    if (ctrl && msg.wParam == 'W') { CloseCurrentTab(); return true; }
    if (ctrl && msg.wParam == 'L') { SetFocus(g_exp.hwndAddress); SendMessageW(g_exp.hwndAddress, EM_SETSEL, 0, -1); return true; }
    if (ctrl && msg.wParam == 'F') { SetFocus(g_exp.hwndSearch); SendMessageW(g_exp.hwndSearch, EM_SETSEL, 0, -1); return true; }
    if (ctrl && shift && msg.wParam == 'N') { CreateNewFolder(); return true; }
    if (ctrl && inList && msg.wParam == 'C') { CopyOrCutSelectedToClipboard(false); return true; }
    if (ctrl && inList && msg.wParam == 'X') { CopyOrCutSelectedToClipboard(true); return true; }
    if (ctrl && inList && msg.wParam == 'V') { PasteFromClipboard(); return true; }
    if (alt && msg.wParam == VK_LEFT) { SendMessageW(g_exp.hwndMain, WM_COMMAND, ID_BTN_BACK, 0); return true; }
    if (alt && msg.wParam == VK_RIGHT) { SendMessageW(g_exp.hwndMain, WM_COMMAND, ID_BTN_FORWARD, 0); return true; }
    if (alt && msg.wParam == VK_UP) { SendMessageW(g_exp.hwndMain, WM_COMMAND, ID_BTN_UP, 0); return true; }
    return false;
}
