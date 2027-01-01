#include "app_common.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shlwapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int EXP_TAB_H = 30;
constexpr int EXP_BAR_Y = EXP_TAB_H + 4;
constexpr int EXP_BAR_H = 28;
constexpr int EXP_CONTENT_Y = EXP_BAR_Y + EXP_BAR_H + 6;
constexpr int EXP_STATUS_H = 24;
constexpr UINT WM_EXP_REFRESH_AFTER_OP = WM_APP + 77;
constexpr UINT WM_EXP_SYNC_SCROLL = WM_APP + 78;

constexpr COLORREF COL_BG = RGB(18, 21, 28);
constexpr COLORREF COL_SURFACE = RGB(25, 30, 40);
constexpr COLORREF COL_SURFACE_HOVER = RGB(38, 46, 62);
constexpr COLORREF COL_BORDER = RGB(45, 54, 70);
constexpr COLORREF COL_TEXT = RGB(236, 242, 248);
constexpr COLORREF COL_MUTED = RGB(150, 162, 180);
constexpr COLORREF COL_ACCENT = RGB(0, 184, 230);

enum ControlId : int {
    ID_EDIT_ADDRESS = 1005,
    ID_EDIT_SEARCH,
    ID_TREE_NAV,
    ID_LIST_FILES,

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
    IDM_FILE_OPEN_POWERSHELL,
    IDM_FILE_FOLDER_SIZE,
    IDM_FILE_PROPERTIES,
    IDM_FILE_COPY_PATH,
    IDM_FILE_EXIT,
    IDM_VIEW_REFRESH,
    IDM_VIEW_HIDDEN,
    IDM_ARC_EXTRACT_HERE = 2101,
    IDM_ARC_EXTRACT_FOLDER,
    IDM_ARC_OPEN_WINRAR,
    IDM_ARC_ADD_ZIP,
    IDM_ARC_ADD_RAR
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
    std::wstring label;
    std::vector<std::wstring> history;
    int historyIndex = -1;
    RECT rc{};
    RECT closeRc{};
};

enum class NavBtnId { Back, Forward, Up, Refresh, NewFolder, Terminal, Hidden, Preview, NewTab };

struct NavBtn {
    NavBtnId id;
    const wchar_t* label;
    RECT rc{};
    bool enabled = true;
};

struct ExplorerState {
    HWND hwndMain = nullptr;
    HWND hwndAddress = nullptr;
    HWND hwndSearch = nullptr;
    HWND hwndTreeHost = nullptr;
    HWND hwndTree = nullptr;
    HWND hwndTreeScroll = nullptr;
    HWND hwndListHost = nullptr;
    HWND hwndList = nullptr;
    HWND hwndListScroll = nullptr;

    HFONT hFont = nullptr;
    HFONT hSmallFont = nullptr;
    HBRUSH hBgBrush = nullptr;
    HBRUSH hEditBrush = nullptr;
    HIMAGELIST hSysImageList = nullptr;

    std::vector<ExplorerTab> tabs;
    std::vector<NavBtn> navBtns;
    int activeTab = 0;
    int hoverTab = -1;
    int hoverNav = -1;

    std::wstring currentPath;
    std::wstring searchFilter;
    std::wstring statusLeft;
    std::wstring statusMid;
    std::wstring statusRight;

    std::vector<std::wstring> history;
    int historyIndex = -1;

    std::vector<FileEntry> allEntries;
    std::vector<size_t> visibleIndices;
    std::unordered_map<std::wstring, CachedIconType> extCache;

    int sortColumn = 0;
    bool sortAscending = true;
    bool showHidden = false;
    bool showPreview = true;
    int splitterX = 220;
    int previewW = 260;
    bool draggingSplitter = false;
    ULONG_PTR gdiplusToken = 0;
    HBITMAP hPreviewBmp = nullptr;
    int previewImgW = 0;
    int previewImgH = 0;
    int previewSrcW = 0;
    int previewSrcH = 0;
    std::wstring previewPath;
    std::wstring previewName;
    std::wstring previewMeta;

    WNDPROC origAddressProc = nullptr;
    WNDPROC origSearchProc = nullptr;
    WNDPROC origListProc = nullptr;
    WNDPROC origTreeProc = nullptr;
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

void LayoutControls(int width, int height);
void SyncThinScrollbars();

void SyncCurrentTabState() {
    if (g_exp.activeTab >= 0 && static_cast<size_t>(g_exp.activeTab) < g_exp.tabs.size()) {
        auto& t = g_exp.tabs[static_cast<size_t>(g_exp.activeTab)];
        t.currentPath = g_exp.currentPath;
        t.label = TabLabelForPath(g_exp.currentPath);
        t.history = g_exp.history;
        t.historyIndex = g_exp.historyIndex;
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
    if (SHGetFileInfoW(dummyName.c_str(), attrs, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_TYPENAME | SHGFI_SMALLICON) && sfi.iIcon >= 0) {
        entry.iconIndex = sfi.iIcon; entry.typeStr = sfi.szTypeName;
        g_exp.extCache.emplace(cacheKey, CachedIconType{sfi.iIcon, sfi.szTypeName});
    } else {
        std::wstring full = g_exp.currentPath;
        if (!full.empty() && full.back() != L'\\') full += L'\\';
        full += entry.name;
        if (SHGetFileInfoW(full.c_str(), entry.attributes, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_TYPENAME | SHGFI_SMALLICON)) {
            entry.iconIndex = sfi.iIcon; entry.typeStr = sfi.szTypeName;
        } else {
            entry.iconIndex = 0; entry.typeStr = entry.isDir ? L"File folder" : L"File";
        }
    }
}

bool IsPreviewableImageExt(const std::wstring& extLower) {
    return extLower == L".png" || extLower == L".jpg" || extLower == L".jpeg" ||
           extLower == L".bmp" || extLower == L".gif" || extLower == L".ico" ||
           extLower == L".tif" || extLower == L".tiff";
}

void ClearImagePreview() {
    if (g_exp.hPreviewBmp) { DeleteObject(g_exp.hPreviewBmp); g_exp.hPreviewBmp = nullptr; }
    g_exp.previewImgW = g_exp.previewImgH = 0;
    g_exp.previewSrcW = g_exp.previewSrcH = 0;
    g_exp.previewPath.clear();
    g_exp.previewName.clear();
    g_exp.previewMeta.clear();
}

void UpdateImagePreviewForSelection() {
    if (!g_exp.showPreview || !g_exp.hwndList) {
        if (g_exp.hPreviewBmp || !g_exp.previewPath.empty()) ClearImagePreview();
        return;
    }

    int idx = ListView_GetNextItem(g_exp.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_exp.visibleIndices.size()) {
        if (g_exp.hPreviewBmp || !g_exp.previewPath.empty()) ClearImagePreview();
        return;
    }

    const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += e.name;

    if (full == g_exp.previewPath) return; // Already loaded
    ClearImagePreview();
    g_exp.previewPath = full;
    g_exp.previewName = e.name;

    if (e.isDir || !IsPreviewableImageExt(e.extLower)) {
        g_exp.previewMeta = e.isDir ? L"Folder" : (e.sizeStr.empty() ? L"File" : e.sizeStr);
        return;
    }

    // Load via GDI+, render downscaled copy (max 512px) into HBITMAP, then immediately close the file handle!
    Gdiplus::Image img(full.c_str());
    if (img.GetLastStatus() != Gdiplus::Ok) {
        g_exp.previewMeta = L"Preview unavailable";
        return;
    }
    int srcW = static_cast<int>(img.GetWidth());
    int srcH = static_cast<int>(img.GetHeight());
    if (srcW <= 0 || srcH <= 0) return;

    const int maxDim = 512;
    double scale = 1.0;
    if (srcW > maxDim || srcH > maxDim) {
        scale = static_cast<double>(maxDim) / static_cast<double>(std::max<int>(srcW, srcH));
    }
    int dstW = std::max<int>(1, static_cast<int>(srcW * scale));
    int dstH = std::max<int>(1, static_cast<int>(srcH * scale));

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP hBmp = CreateCompatibleBitmap(screenDC, dstW, dstH);
    HGDIOBJ oldBmp = SelectObject(memDC, hBmp);

    HBRUSH bg = CreateSolidBrush(COL_BG);
    RECT fillRc{0, 0, dstW, dstH};
    FillRect(memDC, &fillRc, bg);
    DeleteObject(bg);

    {
        Gdiplus::Graphics g(memDC);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.DrawImage(&img, 0, 0, dstW, dstH);
    }

    SelectObject(memDC, oldBmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);

    g_exp.hPreviewBmp = hBmp;
    g_exp.previewImgW = dstW;
    g_exp.previewImgH = dstH;
    g_exp.previewSrcW = srcW;
    g_exp.previewSrcH = srcH;
    g_exp.previewMeta = std::to_wstring(srcW) + L" x " + std::to_wstring(srcH) + L" px  |  " + e.sizeStr;
}

void UpdateStatusBar() {
    int total = static_cast<int>(g_exp.visibleIndices.size());
    int selectedCount = g_exp.hwndList ? ListView_GetSelectedCount(g_exp.hwndList) : 0;

    g_exp.statusLeft = std::to_wstring(total) + (total == 1 ? L" item" : L" items");
    g_exp.statusMid.clear();
    g_exp.statusRight.clear();

    if (selectedCount > 0) {
        g_exp.statusMid = std::to_wstring(selectedCount) + (selectedCount == 1 ? L" selected" : L" selected");
        uint64_t totalSelBytes = 0; bool hasFile = false;
        int idx = -1;
        while ((idx = ListView_GetNextItem(g_exp.hwndList, idx, LVNI_SELECTED)) != -1) {
            if (idx >= 0 && static_cast<size_t>(idx) < g_exp.visibleIndices.size()) {
                const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
                if (!e.isDir) { totalSelBytes += e.sizeBytes; hasFile = true; }
            }
        }
        if (hasFile) g_exp.statusRight = FormatSize(totalSelBytes);
    }
    UpdateImagePreviewForSelection();
    if (g_exp.hwndMain) InvalidateRect(g_exp.hwndMain, nullptr, FALSE);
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
    SyncThinScrollbars();
    if (g_exp.hwndMain) PostMessageW(g_exp.hwndMain, WM_EXP_SYNC_SCROLL, 0, 0);
    UpdateStatusBar();
}

void UpdateNavStates() {
    fs::path p(g_exp.currentPath);
    for (auto& b : g_exp.navBtns) {
        if (b.id == NavBtnId::Back) b.enabled = (g_exp.historyIndex > 0);
        else if (b.id == NavBtnId::Forward) b.enabled = (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size());
        else if (b.id == NavBtnId::Up) b.enabled = (p.has_parent_path() && p.parent_path() != p);
    }
    if (g_exp.hwndMain) InvalidateRect(g_exp.hwndMain, nullptr, FALSE);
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

    ClearImagePreview();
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
    UpdateNavStates();
    TrimProcessWorkingSet();
    return true;
}

void AddNewTab(const std::wstring& initialPath) {
    SyncCurrentTabState();
    ExplorerTab t;
    t.currentPath = initialPath;
    t.label = TabLabelForPath(initialPath);
    t.history.push_back(initialPath);
    t.historyIndex = 0;
    g_exp.tabs.push_back(t);

    g_exp.activeTab = static_cast<int>(g_exp.tabs.size()) - 1;
    g_exp.history = t.history;
    g_exp.historyIndex = t.historyIndex;

    RECT rc{}; GetClientRect(g_exp.hwndMain, &rc);
    LayoutControls(rc.right, rc.bottom);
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

void CloseTabAt(int removeIdx) {
    if (g_exp.tabs.size() <= 1 || removeIdx < 0 || static_cast<size_t>(removeIdx) >= g_exp.tabs.size()) return;
    g_exp.tabs.erase(g_exp.tabs.begin() + removeIdx);
    int nextIdx = std::min(removeIdx, static_cast<int>(g_exp.tabs.size()) - 1);
    g_exp.activeTab = -1;
    RECT rc{}; GetClientRect(g_exp.hwndMain, &rc);
    LayoutControls(rc.right, rc.bottom);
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
        EmptyClipboard(); SetClipboardData(CF_HDROP, hDrop);
        if (hEffect) SetClipboardData(cfEffect, hEffect);
        CloseClipboard();
    } else { GlobalFree(hDrop); if (hEffect) GlobalFree(hEffect); }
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

    SHFILEOPSTRUCTW op{}; op.hwnd = g_exp.hwndMain; op.wFunc = isMove ? FO_MOVE : FO_COPY;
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
    } else if (fs::is_regular_file(target, ec)) { totalBytes = fs::file_size(target, ec); fileCount = 1; }
    std::wstring info = L"Path: " + target.wstring() + L"\nFiles: " + std::to_wstring(fileCount) + L"\nTotal Size: " + FormatSize(totalBytes);
    MessageBoxW(g_exp.hwndMain, info.c_str(), L"Folder Size - ExplorerBai", MB_ICONINFORMATION | MB_OK);
}

bool PromptDarkInput(HWND parent, const wchar_t* title, const wchar_t* label, std::wstring& value) {
    struct PromptData { std::wstring text; bool accepted = false; HWND hEdit = nullptr; } data{value, false, nullptr};
    const wchar_t* clsName = L"ExplorerBaiDarkPromptDlg";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<PromptData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_CREATE) {
            ApplyDarkModeToWindow(hwnd);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
            return 0;
        }
        if (msg == WM_CTLCOLOREDIT) {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_SURFACE);
            return reinterpret_cast<LRESULT>(g_exp.hEditBrush);
        }
        if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN) {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_BG);
            return reinterpret_cast<LRESULT>(g_exp.hBgBrush);
        }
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
    wc.hbrBackground = g_exp.hBgBrush;
    wc.lpszClassName = clsName;
    RegisterClassExW(&wc);

    RECT pr{}; GetWindowRect(parent, &pr);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, clsName, title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        pr.left + (pr.right - pr.left - 380) / 2, pr.top + (pr.bottom - pr.top - 145) / 2, 380, 145, parent, nullptr, wc.hInstance, &data);
    if (!dlg) return false;

    HWND hLbl = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE, 14, 14, 340, 20, dlg, nullptr, wc.hInstance, nullptr);
    data.hEdit = CreateWindowExW(0, L"EDIT", value.c_str(), WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 14, 38, 336, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND hOk = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 184, 74, 80, 26, dlg, ToMenuId(IDOK), wc.hInstance, nullptr);
    HWND hCancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 270, 74, 80, 26, dlg, ToMenuId(IDCANCEL), wc.hInstance, nullptr);
    for (HWND c : {hLbl, data.hEdit, hOk, hCancel}) {
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_exp.hFont), TRUE);
        SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
    }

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

void LaunchExplorerAsync(const std::wstring& file, const std::wstring& args = L"", const std::wstring& dir = L"") {
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_ASYNCOK | SEE_MASK_FLAG_NO_UI;
    sei.hwnd = g_exp.hwndMain;
    sei.lpVerb = L"open";
    sei.lpFile = file.c_str();
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.lpDirectory = dir.empty() ? nullptr : dir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&sei);
}

std::wstring FindWinRarExe() {
    auto readAppPath = [](HKEY root) -> std::wstring {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\WinRAR.exe", 0, KEY_READ, &hKey) != ERROR_SUCCESS) return L"";
        wchar_t buf[MAX_PATH]{};
        DWORD sz = sizeof(buf) - sizeof(wchar_t), type = 0;
        std::wstring out;
        if (RegQueryValueExW(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
            out = buf;
        }
        RegCloseKey(hKey);
        return out;
    };

    for (const std::wstring& cand : {
        readAppPath(HKEY_LOCAL_MACHINE),
        readAppPath(HKEY_CURRENT_USER),
        std::wstring(L"C:\\Program Files\\WinRAR\\WinRAR.exe"),
        std::wstring(L"C:\\Program Files (x86)\\WinRAR\\WinRAR.exe")
    }) {
        if (!cand.empty() && fs::exists(cand)) return cand;
    }
    return L"";
}

bool IsArchiveExt(const std::wstring& extLower) {
    return extLower == L".zip" || extLower == L".rar" || extLower == L".7z" ||
           extLower == L".tar" || extLower == L".gz" || extLower == L".bz2" ||
           extLower == L".xz" || extLower == L".cab" || extLower == L".iso" || extLower == L".jar";
}

void RunArchiveCmdAsync(std::wstring cmdLine, std::wstring workDir, bool hideWindow) {
    HWND targetWnd = g_exp.hwndMain;
    std::thread([cmd = std::move(cmdLine), dir = std::move(workDir), hideWindow, targetWnd]() mutable {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        if (hideWindow) { si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; }
        PROCESS_INFORMATION pi{};
        DWORD flags = hideWindow ? CREATE_NO_WINDOW : 0;
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, flags, nullptr,
                           dir.empty() ? nullptr : dir.c_str(), &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 180000);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            if (targetWnd && IsWindow(targetWnd)) {
                PostMessageW(targetWnd, WM_EXP_REFRESH_AFTER_OP, 0, 0);
            }
        }
    }).detach();
}

void ExtractSelectedArchive(bool intoSubfolder) {
    auto paths = GetSelectedPaths();
    if (paths.empty()) return;
    fs::path arcPath(paths.front());
    if (!fs::is_regular_file(arcPath)) return;

    std::wstring destDir = g_exp.currentPath;
    if (intoSubfolder) {
        fs::path sub = fs::path(g_exp.currentPath) / arcPath.stem();
        std::error_code ec;
        fs::create_directories(sub, ec);
        destDir = sub.wstring();
    }

    std::wstring winrar = FindWinRarExe();
    if (!winrar.empty()) {
        // Setting lpCurrentDirectory = destDir avoids trailing-backslash quote escaping issues
        std::wstring cmd = L"\"" + winrar + L"\" x \"" + arcPath.wstring() + L"\"";
        RunArchiveCmdAsync(std::move(cmd), destDir, false);
    } else {
        std::wstring cmd = L"tar.exe -xf \"" + arcPath.wstring() + L"\"";
        RunArchiveCmdAsync(std::move(cmd), destDir, true);
    }
}

void OpenSelectedInWinRar() {
    auto paths = GetSelectedPaths();
    if (paths.empty()) return;
    std::wstring winrar = FindWinRarExe();
    if (!winrar.empty()) {
        LaunchExplorerAsync(winrar, L"\"" + paths.front() + L"\"", g_exp.currentPath);
    }
}

void CompressSelectedItems(bool asRar) {
    auto paths = GetSelectedPaths();
    if (paths.empty()) return;

    fs::path first(paths.front());
    std::wstring baseName = (paths.size() == 1) ? first.stem().wstring() : fs::path(g_exp.currentPath).filename().wstring();
    if (baseName.empty()) baseName = L"Archive";
    std::wstring ext = asRar ? L".rar" : L".zip";

    std::wstring outName = baseName + ext;
    for (int n = 2; fs::exists(fs::path(g_exp.currentPath) / outName) && n < 100; ++n) {
        outName = baseName + L" (" + std::to_wstring(n) + L")" + ext;
    }

    std::wstring relArgs;
    for (const auto& p : paths) {
        relArgs += L" \"" + fs::path(p).filename().wstring() + L"\"";
    }

    std::wstring winrar = FindWinRarExe();
    if (!winrar.empty()) {
        std::wstring cmd = L"\"" + winrar + L"\" a " + (asRar ? L"-r \"" : L"-afzip -r \"") + outName + L"\"" + relArgs;
        RunArchiveCmdAsync(std::move(cmd), g_exp.currentPath, false);
    } else if (!asRar) {
        std::wstring cmd = L"tar.exe -a -cf \"" + outName + L"\"" + relArgs;
        RunArchiveCmdAsync(std::move(cmd), g_exp.currentPath, true);
    }
}

void OpenSelectedItem() {
    int idx = ListView_GetNextItem(g_exp.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_exp.visibleIndices.size()) return;
    const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += e.name;
    if (e.isDir) LoadDirectory(full, true);
    else LaunchExplorerAsync(full, L"", g_exp.currentPath);
}

void CreateNewFolder() {
    std::wstring name = L"New folder";
    if (!PromptDarkInput(g_exp.hwndMain, L"New Folder", L"Folder name:", name) || name.empty()) return;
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
    if (!PromptDarkInput(g_exp.hwndMain, L"Rename", L"New name:", newName) || newName.empty() || newName == e.name) return;
    std::wstring base = g_exp.currentPath;
    if (!base.empty() && base.back() != L'\\') base += L'\\';
    if (!MoveFileW((base + e.name).c_str(), (base + newName).c_str())) { MessageBoxW(g_exp.hwndMain, L"Failed to rename item.", L"ExplorerBai", MB_ICONERROR | MB_OK); return; }
    LoadDirectory(g_exp.currentPath, false);
}

void SelectAllItems() {
    if (!g_exp.hwndList || g_exp.visibleIndices.empty()) return;
    ListView_SetItemState(g_exp.hwndList, -1, LVIS_SELECTED, LVIS_SELECTED);
    SetFocus(g_exp.hwndList);
    UpdateStatusBar();
}

void DeleteSelectedItems(bool permanent = false) {
    auto paths = GetSelectedPaths();
    if (paths.empty()) return;
    std::wstring doubleNull;
    for (const auto& p : paths) { doubleNull += p; doubleNull.push_back(L'\0'); }
    doubleNull.push_back(L'\0');
    SHFILEOPSTRUCTW op{}; op.hwnd = g_exp.hwndMain; op.wFunc = FO_DELETE; op.pFrom = doubleNull.c_str();
    op.fFlags = permanent ? 0 : FOF_ALLOWUNDO;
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

int GetStockSysIconIndex(SHSTOCKICONID siid) {
    SHSTOCKICONINFO sii{};
    sii.cbSize = sizeof(sii);
    if (SUCCEEDED(SHGetStockIconInfo(siid, SHGSI_SYSICONINDEX | SHGSI_SMALLICON, &sii))) {
        return sii.iSysImageIndex;
    }
    return 0;
}

HTREEITEM InsertTreeNode(HTREEITEM parent, const std::wstring& label, const std::wstring& path, bool hasDummyChild, int explicitIcon = -1) {
    SHFILEINFOW sfi{}; int icon = explicitIcon;
    if (icon < 0) {
        if (!path.empty() && SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_SMALLICON)) icon = sfi.iIcon;
        else icon = GetStockSysIconIndex(SIID_FOLDER);
    }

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
    SendMessageW(g_exp.hwndTree, WM_SETREDRAW, FALSE, 0);
    HTREEITEM child = TreeView_GetChild(g_exp.hwndTree, hItem);
    while (child) { HTREEITEM next = TreeView_GetNextSibling(g_exp.hwndTree, child); TreeView_DeleteItem(g_exp.hwndTree, child); child = next; }

    std::wstring pattern = folderPath;
    if (!pattern.empty() && pattern.back() != L'\\') pattern += L'\\';
    pattern += L'*';

    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchLimitToDirectories, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hFind != INVALID_HANDLE_VALUE) {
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
    SendMessageW(g_exp.hwndTree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_exp.hwndTree, nullptr, FALSE);
    SyncThinScrollbars();
}

void PopulateNavigationTree() {
    TreeView_DeleteAllItems(g_exp.hwndTree);
    HTREEITEM quickAccess = InsertTreeNode(TVI_ROOT, L"Quick access", L"", false, GetStockSysIconIndex(SIID_STUFFEDFOLDER));
    const std::pair<const wchar_t*, KNOWNFOLDERID> knownFolders[] = {
        {L"Desktop", FOLDERID_Desktop}, {L"Downloads", FOLDERID_Downloads}, {L"Documents", FOLDERID_Documents},
        {L"Pictures", FOLDERID_Pictures}, {L"Music", FOLDERID_Music}, {L"Videos", FOLDERID_Videos},
    };
    for (const auto& [label, fid] : knownFolders) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) { InsertTreeNode(quickAccess, label, p, true); CoTaskMemFree(p); }
    }
    TreeView_Expand(g_exp.hwndTree, quickAccess, TVE_EXPAND);

    HTREEITEM thisPc = InsertTreeNode(TVI_ROOT, L"This PC", L"", false, GetStockSysIconIndex(SIID_DESKTOPPC));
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

struct ThinScrollData {
    HWND target = nullptr;
    bool isList = false;
    bool hovered = false;
    bool dragging = false;
    int dragOffsetY = 0;
    int thumbTop = 0;
    int thumbH = 0;
};

ThinScrollData g_listScrollData;
ThinScrollData g_treeScrollData;

void SyncThinScrollbars() {
    int sbW = GetSystemMetrics(SM_CXVSCROLL);
    int sbH = GetSystemMetrics(SM_CYHSCROLL);
    if (g_exp.hwndListHost && g_exp.hwndList) {
        RECT hr{}; GetClientRect(g_exp.hwndListHost, &hr);
        SCROLLINFO si{sizeof(si), SIF_ALL};
        bool siNeedsV = GetScrollInfo(g_exp.hwndList, SB_VERT, &si) && si.nMax > si.nMin && static_cast<int>(si.nPage) <= (si.nMax - si.nMin);
        bool hasV = ((GetWindowLongPtrW(g_exp.hwndList, GWL_STYLE) & WS_VSCROLL) != 0) || siNeedsV;
        bool hasH = (GetWindowLongPtrW(g_exp.hwndList, GWL_STYLE) & WS_HSCROLL) != 0;
        MoveWindow(g_exp.hwndList, 0, 0, hr.right + (hasV ? sbW : 0), hr.bottom + (hasH ? sbH : 0), TRUE);
        if (g_exp.hwndListScroll) InvalidateRect(g_exp.hwndListScroll, nullptr, FALSE);
    }
    if (g_exp.hwndTreeHost && g_exp.hwndTree) {
        RECT hr{}; GetClientRect(g_exp.hwndTreeHost, &hr);
        SCROLLINFO si{sizeof(si), SIF_ALL};
        bool siNeedsV = GetScrollInfo(g_exp.hwndTree, SB_VERT, &si) && si.nMax > si.nMin && static_cast<int>(si.nPage) <= (si.nMax - si.nMin);
        bool hasV = ((GetWindowLongPtrW(g_exp.hwndTree, GWL_STYLE) & WS_VSCROLL) != 0) || siNeedsV;
        bool hasH = (GetWindowLongPtrW(g_exp.hwndTree, GWL_STYLE) & WS_HSCROLL) != 0;
        MoveWindow(g_exp.hwndTree, 0, 0, hr.right + (hasV ? sbW : 0), hr.bottom + (hasH ? sbH : 0), TRUE);
        if (g_exp.hwndTreeScroll) InvalidateRect(g_exp.hwndTreeScroll, nullptr, FALSE);
    }
}

void ScrollTargetToPos(ThinScrollData* d, int newPos) {
    if (!d || !d->target) return;
    SCROLLINFO si{sizeof(si), SIF_ALL};
    if (!GetScrollInfo(d->target, SB_VERT, &si)) return;
    int maxPos = std::max<int>(si.nMin, si.nMax - static_cast<int>(si.nPage) + 1);
    newPos = std::clamp<int>(newPos, si.nMin, maxPos);

    if (d->isList) {
        int curTop = ListView_GetTopIndex(d->target);
        if (newPos != curTop) {
            RECT itemRc{};
            int rowH = 20;
            if (ListView_GetItemRect(d->target, curTop, &itemRc, LVIR_BOUNDS) && (itemRc.bottom - itemRc.top) > 0) {
                rowH = itemRc.bottom - itemRc.top;
            }
            ListView_Scroll(d->target, 0, (newPos - curTop) * rowH);
        }
    } else {
        SendMessageW(d->target, WM_VSCROLL, MAKEWPARAM(SB_THUMBPOSITION, static_cast<WORD>(std::min<int>(newPos, 65535))), 0);
    }
}

LRESULT CALLBACK ThinScrollWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<ThinScrollData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{}; GetClientRect(hwnd, &rc);
            int w = rc.right, h = rc.bottom;
            HBRUSH bg = CreateSolidBrush((d && !d->isList) ? COL_SURFACE : COL_BG);
            FillRect(hdc, &rc, bg);
            DeleteObject(bg);

            if (d && d->target && h > 8) {
                SCROLLINFO si{sizeof(si), SIF_ALL};
                if (GetScrollInfo(d->target, SB_VERT, &si) && si.nMax > si.nMin && static_cast<int>(si.nPage) <= (si.nMax - si.nMin)) {
                    int range = (si.nMax - si.nMin) + 1;
                    int maxTop = std::max<int>(1, range - static_cast<int>(si.nPage));
                    int maxThumb = std::max<int>(28, std::min<int>(108, (h - 4) / 2));
                    int thumbH = std::clamp<int>((static_cast<int>(si.nPage) * (h - 4)) / std::max<int>(1, range), 28, maxThumb);
                    int trackSpan = std::max<int>(1, (h - 4) - thumbH);
                    int pos = std::clamp<int>(si.nPos - si.nMin, 0, maxTop);
                    int thumbY = 2 + (pos * trackSpan) / maxTop;
                    d->thumbTop = thumbY;
                    d->thumbH = thumbH;

                    int barW = (d->hovered || d->dragging) ? 6 : 4;
                    int barX = (w - barW) / 2;
                    Gdiplus::Graphics g(hdc);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    Gdiplus::Color col = d->dragging ? Gdiplus::Color(255, 0, 198, 248)
                                       : (d->hovered ? Gdiplus::Color(255, 118, 136, 162) : Gdiplus::Color(255, 68, 80, 100));
                    Gdiplus::SolidBrush br(col);
                    float r = barW * 0.5f;
                    Gdiplus::GraphicsPath gp;
                    gp.AddArc(static_cast<float>(barX), static_cast<float>(thumbY), r * 2.0f, r * 2.0f, 180.0f, 90.0f);
                    gp.AddArc(static_cast<float>(barX + barW) - r * 2.0f, static_cast<float>(thumbY), r * 2.0f, r * 2.0f, 270.0f, 90.0f);
                    gp.AddArc(static_cast<float>(barX + barW) - r * 2.0f, static_cast<float>(thumbY + thumbH) - r * 2.0f, r * 2.0f, r * 2.0f, 0.0f, 90.0f);
                    gp.AddArc(static_cast<float>(barX), static_cast<float>(thumbY + thumbH) - r * 2.0f, r * 2.0f, r * 2.0f, 90.0f, 90.0f);
                    gp.CloseFigure();
                    g.FillPath(&br, &gp);
                } else {
                    d->thumbH = 0;
                }
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (d) {
                if (d->dragging && d->target && d->thumbH > 0) {
                    RECT rc{}; GetClientRect(hwnd, &rc);
                    SCROLLINFO si{sizeof(si), SIF_ALL};
                    if (GetScrollInfo(d->target, SB_VERT, &si)) {
                        int range = (si.nMax - si.nMin) + 1;
                        int maxTop = std::max<int>(1, range - static_cast<int>(si.nPage));
                        int trackSpan = std::max<int>(1, (rc.bottom - 4) - d->thumbH);
                        int y = GET_Y_LPARAM(lp) - d->dragOffsetY - 2;
                        int newPos = si.nMin + (std::clamp<int>(y, 0, trackSpan) * maxTop) / trackSpan;
                        ScrollTargetToPos(d, newPos);
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    return 0;
                }
                if (!d->hovered) { d->hovered = true; InvalidateRect(hwnd, nullptr, FALSE); }
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            }
            return 0;
        case WM_MOUSELEAVE:
            if (d && d->hovered && !d->dragging) { d->hovered = false; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        case WM_LBUTTONDOWN:
            if (d && d->target && d->thumbH > 0) {
                int y = GET_Y_LPARAM(lp);
                if (y >= d->thumbTop && y <= d->thumbTop + d->thumbH) {
                    d->dragging = true;
                    d->dragOffsetY = y - d->thumbTop;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    RECT rc{}; GetClientRect(hwnd, &rc);
                    SCROLLINFO si{sizeof(si), SIF_ALL};
                    if (GetScrollInfo(d->target, SB_VERT, &si)) {
                        int range = (si.nMax - si.nMin) + 1;
                        int maxTop = std::max<int>(1, range - static_cast<int>(si.nPage));
                        int trackSpan = std::max<int>(1, (rc.bottom - 4) - d->thumbH);
                        int targetY = std::clamp<int>(y - d->thumbH / 2 - 2, 0, trackSpan);
                        ScrollTargetToPos(d, si.nMin + (targetY * maxTop) / trackSpan);
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
            }
            return 0;
        case WM_LBUTTONUP:
            if (d && d->dragging) {
                d->dragging = false;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (d && d->dragging) { d->dragging = false; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        case WM_MOUSEWHEEL:
            if (d && d->target) {
                SendMessageW(d->target, WM_MOUSEWHEEL, wp, lp);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ClipHostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NOTIFY || msg == WM_COMMAND) {
        if (g_exp.hwndMain) return SendMessageW(g_exp.hwndMain, msg, wp, lp);
    }
    if (msg == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ListScrollSyncProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT res = CallWindowProcW(g_exp.origListProc, hwnd, msg, wp, lp);
    if (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL || msg == WM_KEYDOWN || msg == WM_SIZE || msg == LVM_SCROLL || msg == LVM_SETITEMCOUNT) {
        if (g_exp.hwndListScroll) InvalidateRect(g_exp.hwndListScroll, nullptr, FALSE);
    }
    return res;
}

LRESULT CALLBACK TreeScrollSyncProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LRESULT res = CallWindowProcW(g_exp.origTreeProc, hwnd, msg, wp, lp);
    if (msg == WM_VSCROLL || msg == WM_MOUSEWHEEL || msg == WM_KEYDOWN || msg == WM_SIZE) {
        if (g_exp.hwndTreeScroll) InvalidateRect(g_exp.hwndTreeScroll, nullptr, FALSE);
    }
    return res;
}

void LayoutControls(int width, int height) {
    if (width <= 0 || height <= 0) return;

    // Layout custom dark tabs
    int tx = 6;
    int tabW = std::clamp<int>((width - 56) / std::max<int>(1, static_cast<int>(g_exp.tabs.size())), 96, 184);
    for (auto& t : g_exp.tabs) {
        t.rc = {tx, 3, tx + tabW, EXP_TAB_H};
        t.closeRc = {t.rc.right - 22, 6, t.rc.right - 4, EXP_TAB_H - 4};
        tx += tabW + 4;
    }

    // Custom dark nav/command buttons
    g_exp.navBtns.clear();
    g_exp.navBtns.push_back(NavBtn{NavBtnId::NewTab, L"+", {tx, 4, tx + 26, EXP_TAB_H - 2}, true});

    int x = 6;
    auto addNav = [&](NavBtnId id, const wchar_t* lbl, int bw) {
        g_exp.navBtns.push_back(NavBtn{id, lbl, {x, EXP_BAR_Y, x + bw, EXP_BAR_Y + EXP_BAR_H}, true});
        x += bw + 4;
    };
    addNav(NavBtnId::Back, L"", 30);
    addNav(NavBtnId::Forward, L"", 30);
    addNav(NavBtnId::Up, L"", 30);
    addNav(NavBtnId::Refresh, L"", 30);
    x += 4;

    // Right-aligned action pills (+ Folder, Terminal, Hidden, Preview)
    const int wNewDir = 68, wTerm = 66, wHid = 66, wPrev = 74;
    int rightTotalW = wNewDir + wTerm + wHid + wPrev + 16;
    int rx = std::max<int>(x + 220, width - rightTotalW - 6);
    auto addRight = [&](NavBtnId id, const wchar_t* lbl, int bw) {
        g_exp.navBtns.push_back(NavBtn{id, lbl, {rx, EXP_BAR_Y, rx + bw, EXP_BAR_Y + EXP_BAR_H}, true});
        rx += bw + 4;
    };
    addRight(NavBtnId::NewFolder, L"+ Folder", wNewDir);
    addRight(NavBtnId::Terminal, L"Terminal", wTerm);
    addRight(NavBtnId::Hidden, g_exp.showHidden ? L"Hidden:On" : L"Hidden", wHid);
    addRight(NavBtnId::Preview, g_exp.showPreview ? L"Preview:On" : L"Preview", wPrev);

    int avail = std::max<int>(180, (width - rightTotalW - 14) - x);
    int searchW = std::clamp<int>(avail / 4, 110, 190);
    int addressW = std::max<int>(110, avail - searchW - 8);

    MoveWindow(g_exp.hwndAddress, x, EXP_BAR_Y + 2, addressW, EXP_BAR_H - 4, TRUE);
    MoveWindow(g_exp.hwndSearch, x + addressW + 8, EXP_BAR_Y + 2, searchW, EXP_BAR_H - 4, TRUE);

    int contentH = std::max<int>(50, height - EXP_CONTENT_Y - EXP_STATUS_H);
    bool showPane = g_exp.showPreview && (width >= 680);
    int paneW = showPane ? std::clamp<int>(width / 4, 220, 320) : 0;
    g_exp.previewW = paneW;

    int splitX = std::clamp<int>(g_exp.splitterX, 140, std::max<int>(140, width - paneW - 220));
    g_exp.splitterX = splitX;

    int treeTotalW = std::max<int>(40, splitX - 4);
    int listTotalW = std::max<int>(80, width - splitX - paneW - (showPane ? 14 : 9));
    const int thinW = 10;

    int treeHostW = std::max<int>(20, treeTotalW - thinW);
    int listHostW = std::max<int>(40, listTotalW - thinW);

    MoveWindow(g_exp.hwndTreeHost, 4, EXP_CONTENT_Y, treeHostW, contentH, TRUE);
    MoveWindow(g_exp.hwndTreeScroll, 4 + treeHostW, EXP_CONTENT_Y, thinW, contentH, TRUE);

    MoveWindow(g_exp.hwndListHost, splitX + 5, EXP_CONTENT_Y, listHostW, contentH, TRUE);
    MoveWindow(g_exp.hwndListScroll, splitX + 5 + listHostW, EXP_CONTENT_Y, thinW, contentH, TRUE);

    if (g_exp.hwndList) {
        int c1 = ListView_GetColumnWidth(g_exp.hwndList, 1);
        int c2 = ListView_GetColumnWidth(g_exp.hwndList, 2);
        int c3 = ListView_GetColumnWidth(g_exp.hwndList, 3);
        int nameW = std::max<int>(150, listHostW - c1 - c2 - c3 - 4);
        ListView_SetColumnWidth(g_exp.hwndList, 0, nameW);
    }

    SyncThinScrollbars();
    UpdateNavStates();
}

void PaintExplorerChrome(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    HBRUSH bg = CreateSolidBrush(COL_BG);
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_exp.hSmallFont);

    // Draw custom dark tabs
    for (size_t i = 0; i < g_exp.tabs.size(); ++i) {
        const auto& t = g_exp.tabs[i];
        bool active = (static_cast<int>(i) == g_exp.activeTab);
        bool hov = (static_cast<int>(i) == g_exp.hoverTab);
        HBRUSH tb = CreateSolidBrush(active ? COL_SURFACE : (hov ? COL_SURFACE_HOVER : COL_BG));
        HPEN tp = CreatePen(PS_SOLID, 1, active ? COL_BORDER : COL_BG);
        HGDIOBJ ob = SelectObject(mem, tb), op = SelectObject(mem, tp);
        RoundRect(mem, t.rc.left, t.rc.top, t.rc.right, t.rc.bottom, 6, 6);
        SelectObject(mem, ob); SelectObject(mem, op);
        DeleteObject(tb); DeleteObject(tp);

        if (active) {
            HBRUSH ac = CreateSolidBrush(COL_ACCENT);
            RECT line{t.rc.left + 8, t.rc.bottom - 2, t.rc.right - 8, t.rc.bottom};
            FillRect(mem, &line, ac);
            DeleteObject(ac);
        }

        SetTextColor(mem, active ? COL_TEXT : COL_MUTED);
        RECT txtRc{t.rc.left + 8, t.rc.top, t.closeRc.left - 2, t.rc.bottom};
        DrawTextW(mem, t.label.c_str(), -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (g_exp.tabs.size() > 1) {
            RECT xRc = t.closeRc;
            DrawTextW(mem, L"x", -1, &xRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    // Draw custom dark nav & toolbar buttons with smooth GDI+ vector glyphs
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_exp.navBtns.size(); ++i) {
            const auto& b = g_exp.navBtns[i];
            bool hov = (static_cast<int>(i) == g_exp.hoverNav) && b.enabled;
            bool activeToggle = (b.id == NavBtnId::Hidden && g_exp.showHidden) || (b.id == NavBtnId::Preview && g_exp.showPreview);
            HBRUSH br = CreateSolidBrush(hov ? COL_SURFACE_HOVER : (activeToggle ? RGB(26, 48, 66) : COL_SURFACE));
            HPEN pen = CreatePen(PS_SOLID, 1, activeToggle ? COL_ACCENT : COL_BORDER);
            HGDIOBJ ob = SelectObject(mem, br), op = SelectObject(mem, pen);
            RoundRect(mem, b.rc.left, b.rc.top, b.rc.right, b.rc.bottom, 6, 6);
            SelectObject(mem, ob); SelectObject(mem, op);
            DeleteObject(br); DeleteObject(pen);

            float cx = (b.rc.left + b.rc.right) * 0.5f;
            float cy = (b.rc.top + b.rc.bottom) * 0.5f;
            Gdiplus::Color col = b.enabled ? Gdiplus::Color(255, 224, 236, 248) : Gdiplus::Color(255, 92, 102, 118);
            Gdiplus::Pen gp(col, 1.7f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);

            if (b.id == NavBtnId::Back) {
                Gdiplus::PointF pts[3] = {{cx + 2.5f, cy - 4.5f}, {cx - 2.5f, cy}, {cx + 2.5f, cy + 4.5f}};
                g.DrawLines(&gp, pts, 3);
            } else if (b.id == NavBtnId::Forward) {
                Gdiplus::PointF pts[3] = {{cx - 2.5f, cy - 4.5f}, {cx + 2.5f, cy}, {cx - 2.5f, cy + 4.5f}};
                g.DrawLines(&gp, pts, 3);
            } else if (b.id == NavBtnId::Up) {
                Gdiplus::PointF pts[3] = {{cx - 4.5f, cy + 1.5f}, {cx, cy - 3.5f}, {cx + 4.5f, cy + 1.5f}};
                g.DrawLines(&gp, pts, 3);
                g.DrawLine(&gp, cx, cy - 3.0f, cx, cy + 5.0f);
            } else if (b.id == NavBtnId::Refresh) {
                g.DrawArc(&gp, cx - 5.2f, cy - 5.2f, 10.4f, 10.4f, 35.0f, 285.0f);
                Gdiplus::PointF head[3] = {{cx + 1.6f, cy - 5.6f}, {cx + 5.0f, cy - 2.6f}, {cx + 1.4f, cy - 1.6f}};
                g.DrawLines(&gp, head, 3);
            } else {
                SetTextColor(mem, b.enabled ? (activeToggle ? COL_ACCENT : COL_TEXT) : RGB(90, 100, 115));
                RECT tr = b.rc;
                DrawTextW(mem, b.label, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
    }

    // Borders around TreeView, ListView, and optional Image Preview Pane
    HPEN borderPen = CreatePen(PS_SOLID, 1, COL_BORDER);
    HGDIOBJ op2 = SelectObject(mem, borderPen);
    HGDIOBJ ob2 = SelectObject(mem, GetStockObject(NULL_BRUSH));
    int contentH = std::max<int>(50, h - EXP_CONTENT_Y - EXP_STATUS_H);
    bool showPane = g_exp.showPreview && g_exp.previewW > 0;
    int listRight = showPane ? (w - g_exp.previewW - 9) : (w - 3);

    Rectangle(mem, 3, EXP_CONTENT_Y - 1, g_exp.splitterX + 1, EXP_CONTENT_Y + contentH + 1);
    Rectangle(mem, g_exp.splitterX + 4, EXP_CONTENT_Y - 1, listRight, EXP_CONTENT_Y + contentH + 1);

    // Draw dark Image Preview Pane on the right
    if (showPane) {
        RECT pRc{listRight + 5, EXP_CONTENT_Y - 1, w - 3, EXP_CONTENT_Y + contentH + 1};
        HBRUSH pBg = CreateSolidBrush(COL_SURFACE);
        FillRect(mem, &pRc, pBg);
        DeleteObject(pBg);
        Rectangle(mem, pRc.left, pRc.top, pRc.right, pRc.bottom);

        RECT hdrRc{pRc.left + 10, pRc.top + 8, pRc.right - 10, pRc.top + 26};
        SetTextColor(mem, COL_ACCENT);
        DrawTextW(mem, L"PREVIEW", -1, &hdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        int pad = 12;
        RECT imgArea{pRc.left + pad, pRc.top + 32, pRc.right - pad, pRc.bottom - 58};
        int areaW = std::max<int>(10, imgArea.right - imgArea.left);
        int areaH = std::max<int>(10, imgArea.bottom - imgArea.top);

        if (g_exp.hPreviewBmp && g_exp.previewImgW > 0 && g_exp.previewImgH > 0) {
            double sx = static_cast<double>(areaW) / static_cast<double>(g_exp.previewImgW);
            double sy = static_cast<double>(areaH) / static_cast<double>(g_exp.previewImgH);
            double sc = std::min<double>(1.0, std::min<double>(sx, sy));
            if (sc > 0.0) {
                // Allow upscaling small icons gently up to fit neatly, capped at 2x
                double fit = std::min<double>(sx, sy);
                sc = std::min<double>(fit, 2.0);
            }
            int dw = std::max<int>(1, static_cast<int>(g_exp.previewImgW * sc));
            int dh = std::max<int>(1, static_cast<int>(g_exp.previewImgH * sc));
            int dx = imgArea.left + (areaW - dw) / 2;
            int dy = imgArea.top + (areaH - dh) / 2;

            HDC srcDC = CreateCompatibleDC(mem);
            HGDIOBJ oldSrc = SelectObject(srcDC, g_exp.hPreviewBmp);
            SetStretchBltMode(mem, HALFTONE);
            SetBrushOrgEx(mem, 0, 0, nullptr);
            StretchBlt(mem, dx, dy, dw, dh, srcDC, 0, 0, g_exp.previewImgW, g_exp.previewImgH, SRCCOPY);
            SelectObject(srcDC, oldSrc);
            DeleteDC(srcDC);
            Rectangle(mem, dx - 1, dy - 1, dx + dw + 1, dy + dh + 1);
        } else {
            SetTextColor(mem, COL_MUTED);
            DrawTextW(mem, g_exp.previewName.empty() ? L"Select an image to preview\n(Alt+P to toggle)" : L"No image preview\nfor this item",
                      -1, &imgArea, DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX);
        }

        if (!g_exp.previewName.empty()) {
            RECT nameRc{pRc.left + 10, pRc.bottom - 48, pRc.right - 10, pRc.bottom - 28};
            RECT metaRc{pRc.left + 10, pRc.bottom - 26, pRc.right - 10, pRc.bottom - 8};
            SetTextColor(mem, COL_TEXT);
            DrawTextW(mem, g_exp.previewName.c_str(), -1, &nameRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SetTextColor(mem, COL_MUTED);
            DrawTextW(mem, g_exp.previewMeta.c_str(), -1, &metaRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    // Custom dark status bar strip
    RECT stRc{0, h - EXP_STATUS_H, w, h};
    HBRUSH stBr = CreateSolidBrush(COL_SURFACE);
    FillRect(mem, &stRc, stBr);
    DeleteObject(stBr);
    MoveToEx(mem, 0, h - EXP_STATUS_H, nullptr);
    LineTo(mem, w, h - EXP_STATUS_H);

    SetTextColor(mem, COL_MUTED);
    RECT s0{10, h - EXP_STATUS_H, 160, h};
    RECT s1{165, h - EXP_STATUS_H, 340, h};
    RECT s2{345, h - EXP_STATUS_H, w - 12, h};
    DrawTextW(mem, g_exp.statusLeft.c_str(), -1, &s0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(mem, g_exp.statusMid.c_str(), -1, &s1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(mem, g_exp.statusRight.c_str(), -1, &s2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(mem, ob2);
    SelectObject(mem, op2);
    DeleteObject(borderPen);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

LRESULT CALLBACK AddressEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        SendMessageW(hwnd, EM_SETSEL, 0, -1);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        int len = GetWindowTextLengthW(hwnd);
        std::wstring text(static_cast<size_t>(len), L'\0');
        if (len > 0) { GetWindowTextW(hwnd, text.data(), len + 1); LoadDirectory(text, true); }
        SetFocus(g_exp.hwndList);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetWindowTextW(hwnd, g_exp.currentPath.c_str()); SetFocus(g_exp.hwndList); return 0; }
    return CallWindowProcW(g_exp.origAddressProc, hwnd, msg, wp, lp);
}

LRESULT CALLBACK SearchEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        SendMessageW(hwnd, EM_SETSEL, 0, -1);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetWindowTextW(hwnd, L""); SetFocus(g_exp.hwndList); return 0; }
    return CallWindowProcW(g_exp.origSearchProc, hwnd, msg, wp, lp);
}

enum class CtxIconKind {
    Cut, Copy, Paste, Rename, Delete,
    Open, Extract, Archive, NewFolder, Terminal, PowerShell, FolderSize, CopyPath, Properties
};

struct CtxQuickBtn {
    int cmdId;
    CtxIconKind icon;
    const wchar_t* tip;
    RECT rc{};
};

struct CtxRow {
    int cmdId = 0; // 0 = separator
    CtxIconKind icon = CtxIconKind::Open;
    std::wstring label;
    std::wstring shortcut;
    RECT rc{};
};

struct ExpCtxMenuState {
    HWND hwnd = nullptr;
    HWND hwndTip = nullptr;
    std::vector<CtxQuickBtn> quickBtns;
    std::vector<CtxRow> rows;
    int hoverQuick = -1;
    int hoverRow = -1;
};

ExpCtxMenuState g_expCtx;

void DrawCtxIcon(Gdiplus::Graphics& g, CtxIconKind kind, float cx, float cy, bool hovered) {
    Gdiplus::Color col = hovered ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 214, 224, 238);
    if (kind == CtxIconKind::Delete) col = hovered ? Gdiplus::Color(255, 248, 96, 108) : Gdiplus::Color(255, 220, 120, 128);
    else if (kind == CtxIconKind::NewFolder) col = hovered ? Gdiplus::Color(255, 255, 216, 100) : Gdiplus::Color(255, 236, 192, 72);
    else if (kind == CtxIconKind::Extract || kind == CtxIconKind::Archive) col = hovered ? Gdiplus::Color(255, 198, 132, 255) : Gdiplus::Color(255, 174, 126, 236);

    Gdiplus::Pen pen(col, 1.55f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);

    switch (kind) {
        case CtxIconKind::Cut:
            g.DrawEllipse(&pen, cx - 5.5f, cy + 1.0f, 3.8f, 3.8f);
            g.DrawEllipse(&pen, cx + 1.7f, cy + 1.0f, 3.8f, 3.8f);
            g.DrawLine(&pen, cx - 2.6f, cy + 1.4f, cx + 3.8f, cy - 5.2f);
            g.DrawLine(&pen, cx + 2.6f, cy + 1.4f, cx - 3.8f, cy - 5.2f);
            break;
        case CtxIconKind::Copy:
            g.DrawRectangle(&pen, cx - 2.0f, cy - 5.2f, 7.2f, 8.6f);
            g.DrawRectangle(&pen, cx - 5.2f, cy - 2.2f, 7.2f, 8.4f);
            break;
        case CtxIconKind::Paste:
            g.DrawRectangle(&pen, cx - 4.8f, cy - 3.6f, 9.6f, 9.6f);
            g.DrawRectangle(&pen, cx - 2.4f, cy - 5.8f, 4.8f, 2.6f);
            break;
        case CtxIconKind::Rename:
            g.DrawLine(&pen, cx - 4.8f, cy + 4.8f, cx + 3.8f, cy - 3.8f);
            g.DrawLine(&pen, cx + 1.4f, cy - 5.2f, cx + 5.2f, cy - 1.4f);
            g.DrawLine(&pen, cx - 5.2f, cy + 5.2f, cx - 2.0f, cy + 4.8f);
            break;
        case CtxIconKind::Delete:
            g.DrawLine(&pen, cx - 5.5f, cy - 3.8f, cx + 5.5f, cy - 3.8f);
            g.DrawLine(&pen, cx - 2.0f, cy - 5.6f, cx + 2.0f, cy - 5.6f);
            g.DrawRectangle(&pen, cx - 4.0f, cy - 3.6f, 8.0f, 9.2f);
            g.DrawLine(&pen, cx - 1.4f, cy - 1.4f, cx - 1.4f, cy + 3.6f);
            g.DrawLine(&pen, cx + 1.4f, cy - 1.4f, cx + 1.4f, cy + 3.6f);
            break;
        case CtxIconKind::Open:
            g.DrawRectangle(&pen, cx - 5.2f, cy - 4.4f, 10.4f, 8.8f);
            g.DrawLine(&pen, cx - 1.0f, cy, cx + 3.4f, cy - 3.0f);
            g.DrawLine(&pen, cx + 0.8f, cy - 3.0f, cx + 3.4f, cy - 3.0f);
            g.DrawLine(&pen, cx + 3.4f, cy - 3.0f, cx + 3.4f, cy - 0.4f);
            break;
        case CtxIconKind::Extract:
            g.DrawRectangle(&pen, cx - 5.2f, cy - 1.4f, 10.4f, 6.8f);
            g.DrawLine(&pen, cx, cy + 1.6f, cx, cy - 5.8f);
            g.DrawLine(&pen, cx - 2.8f, cy - 3.2f, cx, cy - 5.8f);
            g.DrawLine(&pen, cx + 2.8f, cy - 3.2f, cx, cy - 5.8f);
            break;
        case CtxIconKind::Archive:
            g.DrawRectangle(&pen, cx - 5.2f, cy - 5.2f, 10.4f, 10.4f);
            g.DrawLine(&pen, cx, cy - 5.0f, cx, cy + 5.0f);
            g.DrawLine(&pen, cx - 2.2f, cy - 1.6f, cx + 2.2f, cy - 1.6f);
            g.DrawLine(&pen, cx - 2.2f, cy + 1.8f, cx + 2.2f, cy + 1.8f);
            break;
        case CtxIconKind::NewFolder:
            g.DrawRectangle(&pen, cx - 5.6f, cy - 3.2f, 11.2f, 8.2f);
            g.DrawLine(&pen, cx - 5.6f, cy - 3.2f, cx - 4.4f, cy - 5.2f);
            g.DrawLine(&pen, cx - 4.4f, cy - 5.2f, cx - 0.6f, cy - 5.2f);
            g.DrawLine(&pen, cx - 0.6f, cy - 5.2f, cx + 0.6f, cy - 3.2f);
            break;
        case CtxIconKind::Terminal:
            g.DrawRectangle(&pen, cx - 5.6f, cy - 4.4f, 11.2f, 8.8f);
            g.DrawLine(&pen, cx - 3.4f, cy - 2.0f, cx - 1.0f, cy);
            g.DrawLine(&pen, cx - 1.0f, cy, cx - 3.4f, cy + 2.0f);
            g.DrawLine(&pen, cx + 0.6f, cy + 2.0f, cx + 3.6f, cy + 2.0f);
            break;
        case CtxIconKind::PowerShell: {
            Gdiplus::Pen psPen(hovered ? Gdiplus::Color(255, 86, 186, 255) : Gdiplus::Color(255, 76, 156, 238), 1.6f);
            psPen.SetStartCap(Gdiplus::LineCapRound); psPen.SetEndCap(Gdiplus::LineCapRound);
            g.DrawRectangle(&psPen, cx - 5.6f, cy - 4.4f, 11.2f, 8.8f);
            g.DrawLine(&psPen, cx - 3.2f, cy - 2.2f, cx - 0.6f, cy);
            g.DrawLine(&psPen, cx - 0.6f, cy, cx - 3.2f, cy + 2.2f);
            g.DrawLine(&psPen, cx + 0.8f, cy + 2.0f, cx + 3.8f, cy + 2.0f);
            break;
        }
        case CtxIconKind::FolderSize:
            g.DrawEllipse(&pen, cx - 5.2f, cy - 5.2f, 10.4f, 10.4f);
            g.DrawLine(&pen, cx, cy, cx, cy - 4.8f);
            g.DrawLine(&pen, cx, cy, cx + 4.4f, cy + 1.4f);
            break;
        case CtxIconKind::CopyPath:
            g.DrawRectangle(&pen, cx - 5.4f, cy - 2.2f, 5.6f, 4.4f);
            g.DrawRectangle(&pen, cx - 0.2f, cy - 2.2f, 5.6f, 4.4f);
            break;
        case CtxIconKind::Properties:
            g.DrawEllipse(&pen, cx - 5.2f, cy - 5.2f, 10.4f, 10.4f);
            g.DrawLine(&pen, cx, cy - 0.6f, cx, cy + 3.0f);
            g.DrawLine(&pen, cx, cy - 2.8f, cx, cy - 2.4f);
            break;
    }
}

void CloseExplorerContextMenu() {
    if (g_expCtx.hwndTip && IsWindow(g_expCtx.hwndTip)) { DestroyWindow(g_expCtx.hwndTip); g_expCtx.hwndTip = nullptr; }
    if (g_expCtx.hwnd && IsWindow(g_expCtx.hwnd)) { DestroyWindow(g_expCtx.hwnd); g_expCtx.hwnd = nullptr; }
    g_expCtx.quickBtns.clear();
    g_expCtx.rows.clear();
    g_expCtx.hoverQuick = -1;
    g_expCtx.hoverRow = -1;
}

LRESULT CALLBACK ExplorerCtxMenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{}; GetClientRect(hwnd, &rc);
            int w = rc.right, h = rc.bottom;
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);

            HBRUSH bg = CreateSolidBrush(RGB(22, 26, 35));
            FillRect(mem, &rc, bg);
            DeleteObject(bg);

            SetBkMode(mem, TRANSPARENT);
            SelectObject(mem, g_exp.hSmallFont);

            {
                Gdiplus::Graphics g(mem);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

                // Top Quick-Action Icon Strip (Cut, Copy, Paste, Rename, Delete)
                for (size_t i = 0; i < g_expCtx.quickBtns.size(); ++i) {
                    const auto& q = g_expCtx.quickBtns[i];
                    bool hov = (static_cast<int>(i) == g_expCtx.hoverQuick);
                    if (hov) {
                        HBRUSH hb = CreateSolidBrush(COL_SURFACE_HOVER);
                        HPEN hp = CreatePen(PS_SOLID, 1, COL_BORDER);
                        HGDIOBJ ob = SelectObject(mem, hb), op = SelectObject(mem, hp);
                        RoundRect(mem, q.rc.left, q.rc.top, q.rc.right, q.rc.bottom, 6, 6);
                        SelectObject(mem, ob); SelectObject(mem, op);
                        DeleteObject(hb); DeleteObject(hp);
                    }
                    DrawCtxIcon(g, q.icon, (q.rc.left + q.rc.right) * 0.5f, (q.rc.top + q.rc.bottom) * 0.5f, hov);
                }

                // Divider below quick strip
                HPEN sepPen = CreatePen(PS_SOLID, 1, COL_BORDER);
                HGDIOBJ osp = SelectObject(mem, sepPen);
                MoveToEx(mem, 8, 40, nullptr); LineTo(mem, w - 8, 40);

                // Compact Icon Rows
                for (size_t i = 0; i < g_expCtx.rows.size(); ++i) {
                    const auto& r = g_expCtx.rows[i];
                    if (r.cmdId == 0) {
                        int my = (r.rc.top + r.rc.bottom) / 2;
                        MoveToEx(mem, 10, my, nullptr); LineTo(mem, w - 10, my);
                        continue;
                    }
                    bool hov = (static_cast<int>(i) == g_expCtx.hoverRow);
                    if (hov) {
                        HBRUSH hb = CreateSolidBrush(COL_SURFACE_HOVER);
                        HPEN hp = CreatePen(PS_SOLID, 1, COL_BORDER);
                        HGDIOBJ ob = SelectObject(mem, hb), op = SelectObject(mem, hp);
                        RoundRect(mem, r.rc.left, r.rc.top, r.rc.right, r.rc.bottom, 6, 6);
                        SelectObject(mem, ob); SelectObject(mem, op);
                        DeleteObject(hb); DeleteObject(hp);
                    }
                    DrawCtxIcon(g, r.icon, static_cast<float>(r.rc.left + 15), (r.rc.top + r.rc.bottom) * 0.5f, hov);
                    SetTextColor(mem, hov ? RGB(255, 255, 255) : COL_TEXT);
                    RECT lblRc{r.rc.left + 30, r.rc.top, r.rc.right - (r.shortcut.empty() ? 8 : 66), r.rc.bottom};
                    DrawTextW(mem, r.label.c_str(), -1, &lblRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                    if (!r.shortcut.empty()) {
                        SetTextColor(mem, COL_MUTED);
                        RECT scRc{r.rc.right - 64, r.rc.top, r.rc.right - 8, r.rc.bottom};
                        DrawTextW(mem, r.shortcut.c_str(), -1, &scRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    }
                }
                SelectObject(mem, osp);
                DeleteObject(sepPen);
            }

            HPEN border = CreatePen(PS_SOLID, 1, RGB(58, 70, 92));
            HGDIOBJ op = SelectObject(mem, border), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
            Rectangle(mem, 0, 0, w, h);
            SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(border);

            BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hq = -1, hr = -1;
            for (size_t i = 0; i < g_expCtx.quickBtns.size(); ++i) if (PtInRect(&g_expCtx.quickBtns[i].rc, pt)) { hq = static_cast<int>(i); break; }
            for (size_t i = 0; i < g_expCtx.rows.size(); ++i) if (g_expCtx.rows[i].cmdId != 0 && PtInRect(&g_expCtx.rows[i].rc, pt)) { hr = static_cast<int>(i); break; }
            if (hq != g_expCtx.hoverQuick || hr != g_expCtx.hoverRow) {
                g_expCtx.hoverQuick = hq; g_expCtx.hoverRow = hr;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_expCtx.hoverQuick != -1 || g_expCtx.hoverRow != -1) {
                g_expCtx.hoverQuick = -1; g_expCtx.hoverRow = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int chosenCmd = 0;
            for (const auto& q : g_expCtx.quickBtns) if (PtInRect(&q.rc, pt)) { chosenCmd = q.cmdId; break; }
            if (!chosenCmd) {
                for (const auto& r : g_expCtx.rows) if (r.cmdId != 0 && PtInRect(&r.rc, pt)) { chosenCmd = r.cmdId; break; }
            }
            CloseExplorerContextMenu();
            if (chosenCmd && g_exp.hwndMain) PostMessageW(g_exp.hwndMain, WM_COMMAND, static_cast<WPARAM>(chosenCmd), 0);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { CloseExplorerContextMenu(); return 0; }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) { CloseExplorerContextMenu(); return 0; }
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowContextMenu(POINT screenPt) {
    CloseExplorerContextMenu();

    auto selPaths = GetSelectedPaths();
    bool hasWinRar = !FindWinRarExe().empty();
    bool isSingleArchive = false;
    std::wstring archiveStem;
    if (selPaths.size() == 1) {
        fs::path p(selPaths.front());
        if (fs::is_regular_file(p) && IsArchiveExt(ToLower(p.extension().wstring()))) {
            isSingleArchive = true;
            archiveStem = p.stem().wstring();
        }
    }

    const int menuW = 224;
    const int btnW = (menuW - 16 - 16) / 5; // 5 quick-action icon buttons across top
    int qx = 8;
    const struct { int id; CtxIconKind ic; const wchar_t* tip; } qdefs[5] = {
        {IDM_FILE_CUT,    CtxIconKind::Cut,    L"Cut (Ctrl+X)"},
        {IDM_FILE_COPY,   CtxIconKind::Copy,   L"Copy (Ctrl+C)"},
        {IDM_FILE_PASTE,  CtxIconKind::Paste,  L"Paste (Ctrl+V)"},
        {IDM_FILE_RENAME, CtxIconKind::Rename, L"Rename (F2)"},
        {IDM_FILE_DELETE, CtxIconKind::Delete, L"Delete (Del)"},
    };
    for (const auto& q : qdefs) {
        g_expCtx.quickBtns.push_back(CtxQuickBtn{q.id, q.ic, q.tip, {qx, 6, qx + btnW, 35}});
        qx += btnW + 4;
    }

    int y = 45;
    auto addRow = [&](int id, CtxIconKind ic, const std::wstring& lbl, const std::wstring& sc = L"") {
        g_expCtx.rows.push_back(CtxRow{id, ic, lbl, sc, {6, y, menuW - 6, y + 25}});
        y += 26;
    };
    auto addSep = [&]() {
        g_expCtx.rows.push_back(CtxRow{0, CtxIconKind::Open, L"", L"", {6, y, menuW - 6, y + 7}});
        y += 8;
    };

    if (!selPaths.empty()) addRow(IDM_FILE_OPEN, CtxIconKind::Open, L"Open", L"Enter");

    if (isSingleArchive) {
        addSep();
        addRow(IDM_ARC_EXTRACT_HERE, CtxIconKind::Extract, hasWinRar ? L"Extract Here (WinRAR)" : L"Extract Here");
        addRow(IDM_ARC_EXTRACT_FOLDER, CtxIconKind::Extract, L"Extract to \"" + archiveStem + L"\\\"");
        if (hasWinRar) addRow(IDM_ARC_OPEN_WINRAR, CtxIconKind::Archive, L"Open in WinRAR");
    } else if (!selPaths.empty()) {
        addSep();
        addRow(IDM_ARC_ADD_ZIP, CtxIconKind::Archive, L"Compress to ZIP");
        if (hasWinRar) addRow(IDM_ARC_ADD_RAR, CtxIconKind::Archive, L"Compress to RAR");
    }

    addSep();
    addRow(IDM_FILE_NEW_FOLDER, CtxIconKind::NewFolder, L"New Folder", L"Ctrl+Shift+N");
    addRow(IDM_FILE_OPEN_TERMINAL, CtxIconKind::Terminal, L"Open in Terminal");
    addRow(IDM_FILE_OPEN_POWERSHELL, CtxIconKind::PowerShell, L"Open in PowerShell");
    addRow(IDM_FILE_FOLDER_SIZE, CtxIconKind::FolderSize, L"Folder Size");
    addSep();
    addRow(IDM_FILE_COPY_PATH, CtxIconKind::CopyPath, L"Copy Path");
    addRow(IDM_FILE_PROPERTIES, CtxIconKind::Properties, L"Properties", L"Alt+Enter");

    int menuH = y + 6;

    // Clamp to current monitor bounds so menu never goes off-screen
    HMONITOR hMon = MonitorFromPoint(screenPt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    int x = screenPt.x, topY = screenPt.y;
    if (GetMonitorInfoW(hMon, &mi)) {
        if (x + menuW > mi.rcWork.right) x = mi.rcWork.right - menuW;
        if (topY + menuH > mi.rcWork.bottom) topY = mi.rcWork.bottom - menuH;
        x = std::max<int>(static_cast<int>(mi.rcWork.left), x);
        topY = std::max<int>(static_cast<int>(mi.rcWork.top), topY);
    }

    static bool regCtx = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regCtx) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ExplorerCtxMenuProc; wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ExplorerBaiCtxMenu";
        RegisterClassExW(&wc);
        regCtx = true;
    }

    g_expCtx.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ExplorerBaiCtxMenu", L"",
        WS_POPUP | WS_VISIBLE, x, topY, menuW, menuH, g_exp.hwndMain, nullptr, hInst, nullptr);
    if (g_expCtx.hwnd) {
        ApplyDarkModeToWindow(g_expCtx.hwnd);
        DWORD corner = 2; DwmSetWindowAttribute(g_expCtx.hwnd, 33, &corner, sizeof(corner));

        g_expCtx.hwndTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
            WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
            g_expCtx.hwnd, nullptr, hInst, nullptr);
        if (g_expCtx.hwndTip) {
            SetWindowPos(g_expCtx.hwndTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            for (size_t i = 0; i < g_expCtx.quickBtns.size(); ++i) {
                TOOLINFOW ti{sizeof(ti)};
                ti.uFlags = TTF_SUBCLASS; ti.hwnd = g_expCtx.hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
                ti.rect = g_expCtx.quickBtns[i].rc; ti.lpszText = const_cast<wchar_t*>(g_expCtx.quickBtns[i].tip);
                SendMessageW(g_expCtx.hwndTip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
            }
        }
        SetForegroundWindow(g_expCtx.hwnd);
        SetFocus(g_expCtx.hwnd);
    }
}

LRESULT CALLBACK ExplorerWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_exp.hwndMain = hwnd;
            {
                std::wstring ini = GetConfigIniPath();
                g_exp.showHidden = GetPrivateProfileIntW(L"ExplorerBai", L"ShowHidden", 0, ini.c_str()) != 0;
                g_exp.showPreview = GetPrivateProfileIntW(L"ExplorerBai", L"ShowPreview", 1, ini.c_str()) != 0;
                g_exp.splitterX = std::clamp<int>(GetPrivateProfileIntW(L"ExplorerBai", L"SplitterX", 220, ini.c_str()), 140, 480);
            }
            if (!g_exp.gdiplusToken) { Gdiplus::GdiplusStartupInput gsi; Gdiplus::GdiplusStartup(&g_exp.gdiplusToken, &gsi, nullptr); }
            ApplyDarkModeToWindow(hwnd);
            g_exp.hBgBrush = CreateSolidBrush(COL_BG);
            g_exp.hEditBrush = CreateSolidBrush(COL_SURFACE);
            HINSTANCE hInst = GetModuleHandleW(nullptr);

            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_exp.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lfs = ncm.lfMessageFont; lfs.lfHeight = -12;
                g_exp.hSmallFont = CreateFontIndirectW(&lfs);
            } else {
                g_exp.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_exp.hSmallFont = g_exp.hFont;
            }

            InitShellFileIcons();
            SHFILEINFOW sfi{};
            g_exp.hSysImageList = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(L"C:\\", FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof(sfi), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON));

            g_exp.hwndAddress = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, ToMenuId(ID_EDIT_ADDRESS), hInst, nullptr);
            SHAutoComplete(g_exp.hwndAddress, SHACF_FILESYS_DIRS);
            g_exp.hwndSearch = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, ToMenuId(ID_EDIT_SEARCH), hInst, nullptr);
            SendMessageW(g_exp.hwndSearch, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Search folder..."));

            g_exp.origAddressProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_exp.hwndAddress, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(AddressEditProc)));
            g_exp.origSearchProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_exp.hwndSearch, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(SearchEditProc)));

            static bool regScrollAux = false;
            if (!regScrollAux) {
                WNDCLASSEXW wh{}; wh.cbSize = sizeof(wh); wh.lpfnWndProc = ClipHostWndProc; wh.hInstance = hInst;
                wh.hCursor = LoadCursorW(nullptr, IDC_ARROW); wh.lpszClassName = L"ExplorerBaiClipHost";
                RegisterClassExW(&wh);

                WNDCLASSEXW ws{}; ws.cbSize = sizeof(ws); ws.lpfnWndProc = ThinScrollWndProc; ws.hInstance = hInst;
                ws.hCursor = LoadCursorW(nullptr, IDC_ARROW); ws.lpszClassName = L"ExplorerBaiThinScroll";
                RegisterClassExW(&ws);
                regScrollAux = true;
            }

            g_exp.hwndTreeHost = CreateWindowExW(0, L"ExplorerBaiClipHost", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
            g_exp.hwndTree = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT, 0, 0, 0, 0, g_exp.hwndTreeHost, ToMenuId(ID_TREE_NAV), hInst, nullptr);
            SetWindowTheme(g_exp.hwndTree, L"DarkMode_Explorer", nullptr);
            ApplyDarkModeToWindow(g_exp.hwndTree);
            TreeView_SetBkColor(g_exp.hwndTree, COL_SURFACE);
            TreeView_SetTextColor(g_exp.hwndTree, COL_TEXT);
            TreeView_SetImageList(g_exp.hwndTree, g_exp.hSysImageList, TVSIL_NORMAL);
            g_exp.origTreeProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_exp.hwndTree, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(TreeScrollSyncProc)));

            g_treeScrollData = ThinScrollData{g_exp.hwndTree, false, false, false, 0, 0, 0};
            g_exp.hwndTreeScroll = CreateWindowExW(0, L"ExplorerBaiThinScroll", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, hInst, &g_treeScrollData);

            g_exp.hwndListHost = CreateWindowExW(0, L"ExplorerBaiClipHost", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, hwnd, nullptr, hInst, nullptr);
            g_exp.hwndList = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS, 0, 0, 0, 0, g_exp.hwndListHost, ToMenuId(ID_LIST_FILES), hInst, nullptr);
            SetWindowTheme(g_exp.hwndList, L"DarkMode_ItemsView", nullptr);
            ApplyDarkModeToWindow(g_exp.hwndList);
            ListView_SetBkColor(g_exp.hwndList, COL_BG);
            ListView_SetTextColor(g_exp.hwndList, COL_TEXT);
            ListView_SetTextBkColor(g_exp.hwndList, COL_BG);
            ListView_SetExtendedListViewStyle(g_exp.hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP);
            ListView_SetImageList(g_exp.hwndList, g_exp.hSysImageList, LVSIL_SMALL);
            g_exp.origListProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_exp.hwndList, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(ListScrollSyncProc)));

            g_listScrollData = ThinScrollData{g_exp.hwndList, true, false, false, 0, 0, 0};
            g_exp.hwndListScroll = CreateWindowExW(0, L"ExplorerBaiThinScroll", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, hInst, &g_listScrollData);

            if (HWND hHeader = ListView_GetHeader(g_exp.hwndList)) {
                SetWindowTheme(hHeader, L"DarkMode_ItemsView", nullptr);
                ApplyDarkModeToWindow(hHeader);
            }

            const struct { const wchar_t* text; int width; int fmt; } cols[] = {
                {L"Name", 340, LVCFMT_LEFT}, {L"Date modified", 140, LVCFMT_LEFT}, {L"Type", 150, LVCFMT_LEFT}, {L"Size", 100, LVCFMT_RIGHT},
            };
            for (int i = 0; i < 4; ++i) {
                LVCOLUMNW col{}; col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
                col.pszText = const_cast<wchar_t*>(cols[i].text); col.cx = cols[i].width; col.fmt = cols[i].fmt;
                ListView_InsertColumn(g_exp.hwndList, i, &col);
            }

            for (HWND t : {g_exp.hwndAddress, g_exp.hwndSearch, g_exp.hwndTree, g_exp.hwndList}) {
                SendMessageW(t, WM_SETFONT, reinterpret_cast<WPARAM>(g_exp.hFont), TRUE);
            }

            DragAcceptFiles(hwnd, TRUE);
            PopulateNavigationTree();

            std::wstring startDir = L"C:\\";
            if (auto* initial = reinterpret_cast<std::wstring*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams); initial && !initial->empty()) {
                startDir = *initial;
            } else {
                PWSTR desktop = nullptr;
                if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) && desktop) { startDir = desktop; CoTaskMemFree(desktop); }
            }
            g_exp.tabs.clear(); g_exp.activeTab = 0;
            AddNewTab(startDir);
            return 0;
        }

        case WM_EXP_REFRESH_AFTER_OP: LoadDirectory(g_exp.currentPath, false); return 0;
        case WM_EXP_SYNC_SCROLL: SyncThinScrollbars(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintExplorerChrome(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CTLCOLOREDIT: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_SURFACE);
            return reinterpret_cast<LRESULT>(g_exp.hEditBrush);
        }

        case WM_DROPFILES: { HDROP hDrop = reinterpret_cast<HDROP>(wp); ExecuteDropIntoCurrentFolder(hDrop, false); DragFinish(hDrop); return 0; }
        case WM_SIZE: LayoutControls(LOWORD(lp), HIWORD(lp)); InvalidateRect(hwnd, nullptr, FALSE); return 0;

        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT pt{}; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
                if (pt.y > EXP_CONTENT_Y && pt.x >= g_exp.splitterX - 2 && pt.x <= g_exp.splitterX + 6) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE)); return TRUE;
                }
            }
            break;

        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g_exp.draggingSplitter) {
                RECT rc{}; GetClientRect(hwnd, &rc);
                g_exp.splitterX = pt.x;
                LayoutControls(rc.right, rc.bottom);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int nt = -1, nn = -1;
            for (size_t i = 0; i < g_exp.tabs.size(); ++i) if (PtInRect(&g_exp.tabs[i].rc, pt)) { nt = static_cast<int>(i); break; }
            for (size_t i = 0; i < g_exp.navBtns.size(); ++i) if (PtInRect(&g_exp.navBtns[i].rc, pt)) { nn = static_cast<int>(i); break; }
            if (nt != g_exp.hoverTab || nn != g_exp.hoverNav) {
                g_exp.hoverTab = nt; g_exp.hoverNav = nn;
                RECT topBar{}; GetClientRect(hwnd, &topBar); topBar.bottom = EXP_CONTENT_Y;
                InvalidateRect(hwnd, &topBar, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (g_exp.hoverTab != -1 || g_exp.hoverNav != -1) {
                g_exp.hoverTab = -1; g_exp.hoverNav = -1;
                RECT topBar{}; GetClientRect(hwnd, &topBar); topBar.bottom = EXP_CONTENT_Y;
                InvalidateRect(hwnd, &topBar, FALSE);
            }
            return 0;

        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (pt.y > EXP_CONTENT_Y && pt.x >= g_exp.splitterX - 2 && pt.x <= g_exp.splitterX + 6) {
                g_exp.draggingSplitter = true; SetCapture(hwnd); return 0;
            }
            for (size_t i = 0; i < g_exp.tabs.size(); ++i) {
                if (g_exp.tabs.size() > 1 && PtInRect(&g_exp.tabs[i].closeRc, pt)) { CloseTabAt(static_cast<int>(i)); return 0; }
                if (PtInRect(&g_exp.tabs[i].rc, pt)) { SwitchToTab(static_cast<int>(i)); return 0; }
            }
            for (const auto& b : g_exp.navBtns) {
                if (b.enabled && PtInRect(&b.rc, pt)) {
                    switch (b.id) {
                        case NavBtnId::NewTab: AddNewTab(g_exp.currentPath.empty() ? L"C:\\" : g_exp.currentPath); break;
                        case NavBtnId::Back: if (g_exp.historyIndex > 0) { --g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } break;
                        case NavBtnId::Forward: if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) { ++g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } break;
                        case NavBtnId::Up: { fs::path p(g_exp.currentPath); if (p.has_parent_path() && p.parent_path() != p) LoadDirectory(p.parent_path().wstring(), true); } break;
                        case NavBtnId::Refresh: LoadDirectory(g_exp.currentPath, false); break;
                        case NavBtnId::NewFolder: CreateNewFolder(); break;
                        case NavBtnId::Terminal: LaunchExplorerAsync(L"cmd.exe", L"", g_exp.currentPath); break;
                        case NavBtnId::Hidden: {
                            g_exp.showHidden = !g_exp.showHidden;
                            RECT rc{}; GetClientRect(hwnd, &rc); LayoutControls(rc.right, rc.bottom);
                            LoadDirectory(g_exp.currentPath, false);
                            break;
                        }
                        case NavBtnId::Preview: {
                            g_exp.showPreview = !g_exp.showPreview;
                            if (!g_exp.showPreview) ClearImagePreview();
                            else UpdateImagePreviewForSelection();
                            RECT rc{}; GetClientRect(hwnd, &rc); LayoutControls(rc.right, rc.bottom);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        }
                    }
                    return 0;
                }
            }
            break;
        }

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
                case IDM_FILE_NEW_TAB: AddNewTab(g_exp.currentPath.empty() ? L"C:\\" : g_exp.currentPath); return 0;
                case IDM_FILE_CLOSE_TAB: CloseTabAt(g_exp.activeTab); return 0;
                case IDM_VIEW_REFRESH: LoadDirectory(g_exp.currentPath, false); return 0;
                case IDM_FILE_NEW_FOLDER: CreateNewFolder(); return 0;
                case IDM_FILE_OPEN: OpenSelectedItem(); return 0;
                case IDM_FILE_OPEN_TERMINAL: {
                    auto sel = GetSelectedPaths();
                    std::wstring dir = (sel.size() == 1 && fs::is_directory(sel.front())) ? sel.front() : g_exp.currentPath;
                    LaunchExplorerAsync(L"cmd.exe", L"", dir);
                    return 0;
                }
                case IDM_FILE_OPEN_POWERSHELL: {
                    auto sel = GetSelectedPaths();
                    std::wstring dir = (sel.size() == 1 && fs::is_directory(sel.front())) ? sel.front() : g_exp.currentPath;
                    std::wstring args = L"-NoExit -Command \"Set-Location -LiteralPath '" + dir + L"'\"";
                    LaunchExplorerAsync(L"powershell.exe", args, dir);
                    return 0;
                }
                case IDM_FILE_FOLDER_SIZE: CalculateFolderSizeOnDemand(); return 0;
                case IDM_FILE_CUT: CopyOrCutSelectedToClipboard(true); return 0;
                case IDM_FILE_COPY: CopyOrCutSelectedToClipboard(false); return 0;
                case IDM_FILE_PASTE: PasteFromClipboard(); return 0;
                case IDM_FILE_RENAME: RenameSelectedItem(); return 0;
                case IDM_FILE_DELETE: DeleteSelectedItems(); return 0;
                case IDM_FILE_COPY_PATH: CopySelectedPathToClipboard(); return 0;
                case IDM_FILE_PROPERTIES: ShowSelectedProperties(); return 0;
                case IDM_ARC_EXTRACT_HERE: ExtractSelectedArchive(false); return 0;
                case IDM_ARC_EXTRACT_FOLDER: ExtractSelectedArchive(true); return 0;
                case IDM_ARC_OPEN_WINRAR: OpenSelectedInWinRar(); return 0;
                case IDM_ARC_ADD_ZIP: CompressSelectedItems(false); return 0;
                case IDM_ARC_ADD_RAR: CompressSelectedItems(true); return 0;
                case IDM_FILE_EXIT: DestroyWindow(hwnd); return 0;
            }
            break;
        }

        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lp);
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
                        if (kd->wVKey == VK_RETURN && !(GetKeyState(VK_MENU) & 0x8000)) OpenSelectedItem();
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
                    case TVN_ITEMEXPANDEDW:
                        SyncThinScrollbars();
                        return 0;
                    case TVN_DELETEITEMW:
                        delete reinterpret_cast<std::wstring*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemOld.lParam);
                        return 0;
                }
            }
            break;
        }

        case WM_DESTROY: {
            std::wstring ini = GetConfigIniPath();
            WritePrivateProfileStringW(L"ExplorerBai", L"ShowHidden", g_exp.showHidden ? L"1" : L"0", ini.c_str());
            WritePrivateProfileStringW(L"ExplorerBai", L"ShowPreview", g_exp.showPreview ? L"1" : L"0", ini.c_str());
            WritePrivateProfileStringW(L"ExplorerBai", L"SplitterX", std::to_wstring(g_exp.splitterX).c_str(), ini.c_str());
            RECT wr{};
            if (!IsIconic(hwnd) && GetWindowRect(hwnd, &wr)) {
                WritePrivateProfileStringW(L"ExplorerBai", L"Width", std::to_wstring(wr.right - wr.left).c_str(), ini.c_str());
                WritePrivateProfileStringW(L"ExplorerBai", L"Height", std::to_wstring(wr.bottom - wr.top).c_str(), ini.c_str());
            }
            if (g_exp.hFont) { DeleteObject(g_exp.hFont); g_exp.hFont = nullptr; }
            if (g_exp.hSmallFont && g_exp.hSmallFont != g_exp.hFont) { DeleteObject(g_exp.hSmallFont); g_exp.hSmallFont = nullptr; }
            if (g_exp.hBgBrush) { DeleteObject(g_exp.hBgBrush); g_exp.hBgBrush = nullptr; }
            if (g_exp.hEditBrush) { DeleteObject(g_exp.hEditBrush); g_exp.hEditBrush = nullptr; }
            CloseExplorerContextMenu();
            ClearImagePreview();
            if (g_exp.gdiplusToken) { Gdiplus::GdiplusShutdown(g_exp.gdiplusToken); g_exp.gdiplusToken = 0; }
            g_exp.allEntries.clear(); g_exp.allEntries.shrink_to_fit();
            g_exp.visibleIndices.clear(); g_exp.visibleIndices.shrink_to_fit();
            g_exp.tabs.clear();
            g_listScrollData.target = nullptr;
            g_treeScrollData.target = nullptr;
            g_exp.hwndTreeHost = g_exp.hwndTree = g_exp.hwndTreeScroll = nullptr;
            g_exp.hwndListHost = g_exp.hwndList = g_exp.hwndListScroll = nullptr;
            g_exp.hwndMain = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool IsExplorerWindowOpen() {
    return g_exp.hwndMain != nullptr && IsWindow(g_exp.hwndMain);
}

void OpenExplorerAtPath(const std::wstring& path) {
    if (IsExplorerWindowOpen()) {
        ShowWindow(g_exp.hwndMain, SW_RESTORE);
        SetForegroundWindow(g_exp.hwndMain);
        if (!path.empty()) LoadDirectory(path, true);
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ExplorerWndProc; wc.hInstance = hInst;
        wc.hIcon = LoadAppIcon(false); wc.hIconSm = LoadAppIcon(true);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ExplorerBaiMainWindow";
        RegisterClassExW(&wc);
        registered = true;
    }

    std::wstring initPath = path;
    std::wstring ini = GetConfigIniPath();
    int ew = std::clamp<int>(GetPrivateProfileIntW(L"ExplorerBai", L"Width", 1080, ini.c_str()), 680, 2400);
    int eh = std::clamp<int>(GetPrivateProfileIntW(L"ExplorerBai", L"Height", 680, ini.c_str()), 420, 1600);
    HWND hwnd = CreateWindowExW(0, L"ExplorerBaiMainWindow", L"ExplorerBai", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, ew, eh, nullptr, nullptr, hInst, &initPath);
    if (hwnd) { ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd); }
}

void OpenExplorerWindow() {
    OpenExplorerAtPath(L"");
}

bool HandleExplorerAccelerator(const MSG& msg) {
    if (!IsExplorerWindowOpen()) return false;
    if (GetAncestor(msg.hwnd, GA_ROOT) != g_exp.hwndMain) return false;
    if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) return false;

    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    HWND focus = GetFocus();
    bool inEdit = (focus == g_exp.hwndAddress || focus == g_exp.hwndSearch);

    if (ctrl && !shift && !alt && msg.wParam == 'T') { AddNewTab(g_exp.currentPath.empty() ? L"C:\\" : g_exp.currentPath); return true; }
    if (ctrl && !shift && !alt && msg.wParam == 'W') { CloseTabAt(g_exp.activeTab); return true; }
    if (ctrl && !alt && msg.wParam == VK_TAB && g_exp.tabs.size() > 1) {
        int n = static_cast<int>(g_exp.tabs.size());
        int next = shift ? ((g_exp.activeTab - 1 + n) % n) : ((g_exp.activeTab + 1) % n);
        SwitchToTab(next);
        return true;
    }
    if ((ctrl && !shift && msg.wParam == 'L') || (alt && msg.wParam == 'D') || (!ctrl && !alt && msg.wParam == VK_F4)) {
        SetFocus(g_exp.hwndAddress); SendMessageW(g_exp.hwndAddress, EM_SETSEL, 0, -1); return true;
    }
    if ((ctrl && !shift && msg.wParam == 'F') || (!ctrl && !alt && msg.wParam == VK_F3)) {
        SetFocus(g_exp.hwndSearch); SendMessageW(g_exp.hwndSearch, EM_SETSEL, 0, -1); return true;
    }
    if ((!ctrl && !alt && msg.wParam == VK_F5) || (ctrl && !shift && !alt && msg.wParam == 'R')) {
        LoadDirectory(g_exp.currentPath, false); return true;
    }
    if (ctrl && !shift && !alt && msg.wParam == 'H') {
        g_exp.showHidden = !g_exp.showHidden;
        RECT rc{}; GetClientRect(g_exp.hwndMain, &rc); LayoutControls(rc.right, rc.bottom);
        LoadDirectory(g_exp.currentPath, false);
        return true;
    }
    if (alt && msg.wParam == VK_LEFT) { if (g_exp.historyIndex > 0) { --g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } return true; }
    if (alt && msg.wParam == VK_RIGHT) { if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) { ++g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } return true; }
    if (alt && msg.wParam == VK_UP) { fs::path p(g_exp.currentPath); if (p.has_parent_path() && p.parent_path() != p) LoadDirectory(p.parent_path().wstring(), true); return true; }
    if (alt && msg.wParam == 'P') {
        g_exp.showPreview = !g_exp.showPreview;
        if (!g_exp.showPreview) ClearImagePreview();
        else UpdateImagePreviewForSelection();
        RECT rc{}; GetClientRect(g_exp.hwndMain, &rc); LayoutControls(rc.right, rc.bottom);
        InvalidateRect(g_exp.hwndMain, nullptr, FALSE);
        return true;
    }

    if (!inEdit) {
        if (ctrl && !shift && !alt && msg.wParam == 'A') { SelectAllItems(); return true; }
        if (ctrl && shift && !alt && msg.wParam == 'C') { CopySelectedPathToClipboard(); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'C') { CopyOrCutSelectedToClipboard(false); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'X') { CopyOrCutSelectedToClipboard(true); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'V') { PasteFromClipboard(); return true; }
        if (ctrl && shift && !alt && msg.wParam == 'N') { CreateNewFolder(); return true; }
        if (!ctrl && !alt && msg.wParam == VK_F2) { RenameSelectedItem(); return true; }
        if (!ctrl && !alt && msg.wParam == VK_DELETE) { DeleteSelectedItems(shift); return true; }
        if (!ctrl && !alt && msg.wParam == VK_BACK) {
            fs::path p(g_exp.currentPath);
            if (p.has_parent_path() && p.parent_path() != p) LoadDirectory(p.parent_path().wstring(), true);
            return true;
        }
        if (alt && msg.wParam == VK_RETURN) { ShowSelectedProperties(); return true; }
    }
    return false;
}
