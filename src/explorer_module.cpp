#include "app_common.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commoncontrols.h>
#include <shlwapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int EXP_TAB_H = 30;
constexpr int EXP_BAR_Y = EXP_TAB_H + 4;
constexpr int EXP_BAR_H = 28;
constexpr int EXP_CONTENT_Y = EXP_BAR_Y + EXP_BAR_H + 6;
constexpr int EXP_STATUS_H = 20;
constexpr UINT WM_EXP_REFRESH_AFTER_OP = WM_APP + 77;
constexpr UINT WM_EXP_SYNC_SCROLL = WM_APP + 78;
constexpr UINT WM_EXP_DIR_LOADED = WM_APP + 79;
constexpr UINT WM_EXP_WATCH_NOTIFY = WM_APP + 80;
constexpr UINT TIMER_EXP_WATCH_DEBOUNCE = 41;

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
    IDM_FILE_NEW_TXT,
    IDM_FILE_NEW_BAT,
    IDM_FILE_OPEN,
    IDM_FILE_OPEN_EXTERNAL,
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
    IDM_ARC_ADD_RAR,
    IDM_PC_MANAGE = 2201,
    IDM_PC_DEVMGMT,
    IDM_PC_DISKMGMT,
    IDM_PC_MAP_DRIVE,
    IDM_PC_UNMAP_DRIVE,
    IDM_PC_SYSPROPS,
    IDM_PC_REFRESH_TREE,
    IDM_TREE_OPEN,
    IDM_TREE_NEW_TAB,
    IDM_TREE_TERMINAL,
    IDM_TREE_POWERSHELL,
    IDM_TREE_COPY_PATH,
    IDM_TREE_PROPERTIES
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

enum class NavBtnId { Back, Forward, Up, Refresh, NewFolder, Terminal, PowerShell, Hidden, ViewMode, NewTab };

struct BreadcrumbSeg {
    std::wstring label;
    std::wstring fullPath;
    RECT rc{};
};

struct ThisPcItem {
    std::wstring label;
    std::wstring path;
    std::wstring spaceText;
    uint64_t freeBytes = 0;
    uint64_t totalBytes = 0;
    bool isDrive = false;
    bool hasSpace = false;
    HICON hIcon = nullptr;
    RECT rc{};
};

struct NavBtn {
    NavBtnId id;
    const wchar_t* tip;
    RECT rc{};
    bool enabled = true;
};

struct ExplorerState {
    HWND hwndMain = nullptr;
    HWND hwndAddress = nullptr;
    HWND hwndSearch = nullptr;
    HWND hwndTooltip = nullptr;
    HWND hwndTreeHost = nullptr;
    HWND hwndTree = nullptr;
    HWND hwndTreeScroll = nullptr;
    HWND hwndTreeHScroll = nullptr;
    HWND hwndListHost = nullptr;
    HWND hwndList = nullptr;
    HWND hwndListScroll = nullptr;
    HWND hwndListHScroll = nullptr;
    HWND hwndThisPc = nullptr;
    bool inThisPcView = false;
    std::vector<ThisPcItem> thisPcItems;
    int thisPcHover = -1;
    int thisPcSelected = -1;
    int thisPcScrollY = 0;
    int thisPcContentH = 0;
    HDC thisPcBufDC = nullptr;
    HBITMAP thisPcBufBmp = nullptr;
    HGDIOBJ thisPcBufOld = nullptr;
    int thisPcBufW = 0;
    int thisPcBufH = 0;

    HFONT hFont = nullptr;
    HFONT hSmallFont = nullptr;
    HBRUSH hBgBrush = nullptr;
    HBRUSH hEditBrush = nullptr;
    HBRUSH hHoverBrush = nullptr;
    HBRUSH hAccentBrush = nullptr;
    HBRUSH hToggleBrush = nullptr;
    HPEN hBorderPen = nullptr;
    HPEN hBgPen = nullptr;
    HPEN hHoverPen = nullptr;
    HPEN hAccentPen = nullptr;
    HIMAGELIST hSysImageList = nullptr;
    HIMAGELIST hThumbImageList = nullptr;
    std::unordered_map<std::wstring, int> thumbIndexMap;
    bool thumbView = false;

    std::vector<ExplorerTab> tabs;
    std::vector<NavBtn> navBtns;
    std::unordered_set<std::wstring> cutPaths;
    std::vector<std::vector<std::pair<std::wstring, std::wstring>>> undoStack;
    bool internalDragging = false;
    std::vector<std::wstring> dragPaths;
    int dropHoverListRow = -1;
    HTREEITEM dropHoverTreeItem = nullptr;
    int activeTab = 0;
    int hoverTab = -1;
    int hoverNav = -1;
    std::vector<BreadcrumbSeg> crumbs;
    int hoverCrumb = -1;
    bool editingAddress = false;
    std::wstring ctxTreePath;
    std::atomic<uint64_t> loadGen{0};
    bool dirLoading = false;
    HANDLE hWatchStop = nullptr;
    std::thread watchThread;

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
    int splitterX = 220;
    bool draggingSplitter = false;
    RECT addrFrameRc{};
    RECT searchFrameRc{};
    HDC chromeBufDC = nullptr;
    HBITMAP chromeBufBmp = nullptr;
    HGDIOBJ chromeBufOld = nullptr;
    int chromeBufW = 0;
    int chromeBufH = 0;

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
    if (path == L"::THISPC::") return L"This PC";
    fs::path p(path);
    std::wstring name = p.filename().wstring();
    if (name.empty()) name = path;
    if (name.size() > 18) name = name.substr(0, 16) + L"..";
    return name;
}

void LayoutControls(int width, int height);
void SyncThinScrollbars();
void RebuildBreadcrumbs();
void SetAddressEditMode(bool editing);
void StopDirWatcher();
void StartDirWatcher(const std::wstring& dirPath);
void ResetThumbCache();
void ApplyViewMode(bool thumb);
void ShowTreeContextMenu(POINT screenPt, const std::wstring& nodePath);
void NavigateHistoryBackForward(bool forward);
void AddNewTab(const std::wstring& initialPath);
bool LoadDirectory(const std::wstring& path, bool recordHistory = true);
void ClearThisPcItems();
void FreeThisPcBuffer();
void LayoutThisPcItems(int width);
void RefreshThisPcItems();
void EnterThisPcView(bool recordHistory);
void LeaveThisPcView();

void SyncCurrentTabState() {
    if (g_exp.activeTab >= 0 && static_cast<size_t>(g_exp.activeTab) < g_exp.tabs.size()) {
        auto& t = g_exp.tabs[static_cast<size_t>(g_exp.activeTab)];
        t.currentPath = g_exp.currentPath;
        t.label = TabLabelForPath(g_exp.currentPath);
        t.history = g_exp.history;
        t.historyIndex = g_exp.historyIndex;
    }
}

struct AsyncDirPayload {
    uint64_t gen = 0;
    std::wstring path;
    bool ok = false;
    bool recordHistory = false;
    std::vector<FileEntry> entries;
};

void StopDirWatcher() {
    if (g_exp.hWatchStop) SetEvent(g_exp.hWatchStop);
    if (g_exp.watchThread.joinable()) g_exp.watchThread.join();
    if (g_exp.hWatchStop) { CloseHandle(g_exp.hWatchStop); g_exp.hWatchStop = nullptr; }
}

void StartDirWatcher(const std::wstring& dirPath) {
    StopDirWatcher();
    if (dirPath.empty() || !g_exp.hwndMain || !IsWindow(g_exp.hwndMain)) return;
    g_exp.hWatchStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_exp.hWatchStop) return;

    HWND targetWnd = g_exp.hwndMain;
    HANDLE stopEvt = g_exp.hWatchStop;
    g_exp.watchThread = std::thread([dirPath, targetWnd, stopEvt]() {
        HANDLE hDir = CreateFileW(dirPath.c_str(), FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (hDir == INVALID_HANDLE_VALUE) return;

        HANDLE hIoEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!hIoEvt) { CloseHandle(hDir); return; }

        alignas(DWORD) BYTE notifyBuf[4096]{};
        while (WaitForSingleObject(stopEvt, 0) == WAIT_TIMEOUT) {
            ResetEvent(hIoEvt);
            OVERLAPPED ov{};
            ov.hEvent = hIoEvt;
            DWORD bytesReturned = 0;
            BOOL ok = ReadDirectoryChangesW(hDir, notifyBuf, sizeof(notifyBuf), FALSE,
                FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE,
                &bytesReturned, &ov, nullptr);
            if (!ok) break;

            HANDLE waits[2] = {stopEvt, hIoEvt};
            DWORD wr = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (wr == WAIT_OBJECT_0) {
                CancelIo(hDir);
                break;
            }
            if (wr == WAIT_OBJECT_0 + 1) {
                DWORD transferred = 0;
                if (GetOverlappedResult(hDir, &ov, &transferred, FALSE) && transferred > 0) {
                    if (IsWindow(targetWnd)) PostMessageW(targetWnd, WM_EXP_WATCH_NOTIFY, 0, 0);
                }
            } else {
                break;
            }
        }
        CloseHandle(hIoEvt);
        CloseHandle(hDir);
    });
}

void ResetThumbCache() {
    g_exp.thumbIndexMap.clear();
    if (g_exp.hThumbImageList) {
        ImageList_Destroy(g_exp.hThumbImageList);
        g_exp.hThumbImageList = nullptr;
    }
    if (g_exp.thumbView) {
        g_exp.hThumbImageList = ImageList_Create(96, 96, ILC_COLOR32 | ILC_MASK, 16, 32);
        if (g_exp.hwndList) ListView_SetImageList(g_exp.hwndList, g_exp.hThumbImageList, LVSIL_NORMAL);
    }
}

int EnsureThumbIconForEntry(const FileEntry& e) {
    if (!g_exp.thumbView) return 0;
    if (!g_exp.hThumbImageList) {
        g_exp.hThumbImageList = ImageList_Create(96, 96, ILC_COLOR32 | ILC_MASK, 16, 32);
        if (!g_exp.hThumbImageList) return 0;
        if (g_exp.hwndList) ListView_SetImageList(g_exp.hwndList, g_exp.hThumbImageList, LVSIL_NORMAL);
    }
    std::wstring key = ToLower(e.name);
    auto it = g_exp.thumbIndexMap.find(key);
    if (it != g_exp.thumbIndexMap.end()) return it->second;

    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += e.name;

    bool isImg = (!e.isDir && (e.extLower == L".png" || e.extLower == L".jpg" || e.extLower == L".jpeg" ||
                               e.extLower == L".bmp" || e.extLower == L".gif" || e.extLower == L".ico" ||
                               e.extLower == L".tif" || e.extLower == L".tiff"));

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP hBmp = CreateCompatibleBitmap(screenDC, 96, 96);
    HGDIOBJ oldBmp = SelectObject(memDC, hBmp);

    RECT tileRc{0, 0, 96, 96};
    HBRUSH bgBr = CreateSolidBrush(COL_SURFACE);
    FillRect(memDC, &tileRc, bgBr);
    DeleteObject(bgBr);

    bool drewImg = false;
    if (isImg && g_exp.thumbIndexMap.size() < 64) {
        Gdiplus::Image img(full.c_str());
        if (img.GetLastStatus() == Gdiplus::Ok && img.GetWidth() > 0 && img.GetHeight() > 0) {
            double sw = static_cast<double>(img.GetWidth());
            double sh = static_cast<double>(img.GetHeight());
            double sc = std::min<double>(86.0 / sw, 86.0 / sh);
            int dw = std::max<int>(1, static_cast<int>(sw * sc));
            int dh = std::max<int>(1, static_cast<int>(sh * sc));
            Gdiplus::Graphics g(memDC);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(&img, (96 - dw) / 2, (96 - dh) / 2, dw, dh);
            drewImg = true;
        }
    }
    if (!drewImg) {
        SHFILEINFOW sfi{};
        HICON hIc = nullptr;
        if (SHGetFileInfoW(full.c_str(), e.attributes, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX)) {
            IImageList* pIl = nullptr;
            if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&pIl))) && pIl) {
                pIl->GetIcon(sfi.iIcon, ILD_TRANSPARENT, &hIc);
                pIl->Release();
            }
        }
        if (!hIc && SHGetFileInfoW(full.c_str(), e.attributes, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) hIc = sfi.hIcon;
        if (hIc) {
            DrawIconEx(memDC, 24, 24, hIc, 48, 48, 0, nullptr, DI_NORMAL);
            DestroyIcon(hIc);
        }
    }

    HPEN bdPen = CreatePen(PS_SOLID, 1, COL_BORDER);
    HGDIOBJ op = SelectObject(memDC, bdPen), ob = SelectObject(memDC, GetStockObject(NULL_BRUSH));
    Rectangle(memDC, 0, 0, 96, 96);
    SelectObject(memDC, ob); SelectObject(memDC, op); DeleteObject(bdPen);

    SelectObject(memDC, oldBmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);

    int imgIdx = ImageList_Add(g_exp.hThumbImageList, hBmp, nullptr);
    DeleteObject(hBmp);
    if (imgIdx < 0) imgIdx = 0;
    g_exp.thumbIndexMap.emplace(std::move(key), imgIdx);
    return imgIdx;
}

void ApplyViewMode(bool thumb) {
    g_exp.thumbView = thumb;
    if (!g_exp.hwndList) return;
    if (thumb) {
        ResetThumbCache();
        ListView_SetView(g_exp.hwndList, LV_VIEW_ICON);
        ListView_SetIconSpacing(g_exp.hwndList, 118, 126);
    } else {
        ResetThumbCache();
        ListView_SetView(g_exp.hwndList, LV_VIEW_DETAILS);
    }
    RECT rc{}; GetClientRect(g_exp.hwndMain, &rc);
    LayoutControls(rc.right, rc.bottom);
    InvalidateRect(g_exp.hwndList, nullptr, FALSE);
    InvalidateRect(g_exp.hwndMain, nullptr, FALSE);
}

void SetAddressEditMode(bool editing) {
    g_exp.editingAddress = editing;
    if (g_exp.hwndAddress) {
        if (editing) {
            SetWindowTextW(g_exp.hwndAddress, g_exp.currentPath.c_str());
            ShowWindow(g_exp.hwndAddress, SW_SHOW);
            SetFocus(g_exp.hwndAddress);
            SendMessageW(g_exp.hwndAddress, EM_SETSEL, 0, -1);
        } else {
            ShowWindow(g_exp.hwndAddress, SW_HIDE);
        }
    }
    if (g_exp.hwndMain) {
        RECT r = g_exp.addrFrameRc;
        InvalidateRect(g_exp.hwndMain, &r, FALSE);
    }
}

void RebuildBreadcrumbs() {
    g_exp.crumbs.clear();
    g_exp.hoverCrumb = -1;
    if (g_exp.currentPath.empty()) return;

    std::vector<std::pair<std::wstring, std::wstring>> parts;
    std::wstring p = g_exp.currentPath;
    size_t pos = 0;
    if (p == L"::THISPC::") {
        parts.emplace_back(L"This PC", L"::THISPC::");
        pos = p.size();
    } else
    if (p.size() >= 2 && p[1] == L':') {
        std::wstring drv = p.substr(0, 2);
        parts.emplace_back(drv, drv + L"\\");
        pos = (p.size() >= 3 && p[2] == L'\\') ? 3 : 2;
    } else if (p.size() >= 2 && p[0] == L'\\' && p[1] == L'\\') {
        size_t s1 = p.find(L'\\', 2);
        size_t s2 = (s1 != std::wstring::npos) ? p.find(L'\\', s1 + 1) : std::wstring::npos;
        std::wstring root = (s2 != std::wstring::npos) ? p.substr(0, s2) : p;
        parts.emplace_back(root, root);
        pos = (s2 != std::wstring::npos) ? s2 + 1 : p.size();
    }

    std::wstring accum = parts.empty() ? L"" : parts.back().second;
    while (pos < p.size()) {
        size_t next = p.find(L'\\', pos);
        std::wstring seg = (next == std::wstring::npos) ? p.substr(pos) : p.substr(pos, next - pos);
        if (!seg.empty()) {
            if (!accum.empty() && accum.back() != L'\\') accum += L'\\';
            accum += seg;
            parts.emplace_back(seg, accum);
        }
        if (next == std::wstring::npos) break;
        pos = next + 1;
    }

    HWND dcWnd = g_exp.hwndMain;
    HDC hdc = GetDC(dcWnd);
    HGDIOBJ oldF = SelectObject(hdc, g_exp.hSmallFont ? g_exp.hSmallFont : g_exp.hFont);
    int maxW = std::max<int>(40, (g_exp.addrFrameRc.right - g_exp.addrFrameRc.left) - 14);

    std::vector<int> widths;
    widths.reserve(parts.size());
    for (const auto& [lbl, _] : parts) {
        SIZE sz{}; GetTextExtentPoint32W(hdc, lbl.c_str(), static_cast<int>(lbl.size()), &sz);
        widths.push_back(std::clamp<int>(static_cast<int>(sz.cx) + 12, 24, 150));
    }
    SelectObject(hdc, oldF);
    ReleaseDC(dcWnd, hdc);

    size_t startIdx = 0;
    auto totalWidth = [&](size_t from) {
        int tw = 0;
        for (size_t i = from; i < widths.size(); ++i) tw += widths[i] + ((i + 1 < widths.size()) ? 12 : 0);
        return tw;
    };
    while (startIdx + 1 < widths.size() && totalWidth(startIdx) > maxW) ++startIdx;

    int cx = g_exp.addrFrameRc.left + 6;
    int top = g_exp.addrFrameRc.top + 3;
    int bot = g_exp.addrFrameRc.bottom - 3;
    for (size_t i = startIdx; i < parts.size(); ++i) {
        int segW = std::min<int>(widths[i], std::max<int>(24, g_exp.addrFrameRc.right - 6 - cx));
        if (segW < 18) break;
        g_exp.crumbs.push_back(BreadcrumbSeg{parts[i].first, parts[i].second, {cx, top, cx + segW, bot}});
        cx += segW + 12;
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
    if (g_exp.extCache.size() > 256) g_exp.extCache.clear();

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

struct ViewerBtn {
    int id;
    const wchar_t* tip;
    RECT rc{};
};

struct ImageViewerState {
    HWND hwnd = nullptr;
    HWND hwndTip = nullptr;
    std::vector<std::wstring> folderImages;
    int curIdx = -1;
    std::unique_ptr<Gdiplus::Bitmap> bmp;
    int srcW = 0;
    int srcH = 0;
    double zoom = 1.0;
    bool fitMode = true;
    int panX = 0;
    int panY = 0;
    bool panning = false;
    POINT panStart{};
    int panOrigX = 0;
    int panOrigY = 0;
    std::vector<ViewerBtn> btns;
    int hoverBtn = -1;
    HDC bufDC = nullptr;
    HBITMAP bufBmp = nullptr;
    HGDIOBJ bufOld = nullptr;
    int bufW = 0;
    int bufH = 0;
};

ImageViewerState g_viewer;

void FreeImageViewerBackBuffer() {
    if (g_viewer.bufDC) {
        if (g_viewer.bufOld) SelectObject(g_viewer.bufDC, g_viewer.bufOld);
        DeleteDC(g_viewer.bufDC);
        g_viewer.bufDC = nullptr;
        g_viewer.bufOld = nullptr;
    }
    if (g_viewer.bufBmp) { DeleteObject(g_viewer.bufBmp); g_viewer.bufBmp = nullptr; }
    g_viewer.bufW = g_viewer.bufH = 0;
}

void CloseImageViewer() {
    FreeImageViewerBackBuffer();
    if (g_viewer.hwndTip && IsWindow(g_viewer.hwndTip)) { DestroyWindow(g_viewer.hwndTip); g_viewer.hwndTip = nullptr; }
    if (g_viewer.hwnd && IsWindow(g_viewer.hwnd)) { DestroyWindow(g_viewer.hwnd); g_viewer.hwnd = nullptr; }
    g_viewer.bmp.reset();
    g_viewer.folderImages.clear();
    g_viewer.folderImages.shrink_to_fit();
    g_viewer.btns.clear();
    g_viewer.curIdx = -1;
    g_viewer.panning = false;
    TrimProcessWorkingSet();
}

void LoadViewerImageAt(int idx) {
    if (idx < 0 || static_cast<size_t>(idx) >= g_viewer.folderImages.size()) return;
    g_viewer.curIdx = idx;
    g_viewer.bmp.reset();
    g_viewer.srcW = g_viewer.srcH = 0;
    g_viewer.zoom = 1.0;
    g_viewer.fitMode = true;
    g_viewer.panX = g_viewer.panY = 0;

    const std::wstring& path = g_viewer.folderImages[static_cast<size_t>(idx)];
    {
        Gdiplus::Image img(path.c_str());
        if (img.GetLastStatus() == Gdiplus::Ok) {
            int sw = static_cast<int>(img.GetWidth());
            int sh = static_cast<int>(img.GetHeight());
            if (sw > 0 && sh > 0) {
                g_viewer.srcW = sw;
                g_viewer.srcH = sh;
                const int maxDim = 2560;
                double sc = (sw > maxDim || sh > maxDim) ? (static_cast<double>(maxDim) / static_cast<double>(std::max<int>(sw, sh))) : 1.0;
                int dw = std::max<int>(1, static_cast<int>(sw * sc));
                int dh = std::max<int>(1, static_cast<int>(sh * sc));
                auto copy = std::make_unique<Gdiplus::Bitmap>(dw, dh, PixelFormat32bppARGB);
                {
                    Gdiplus::Graphics g(copy.get());
                    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                    g.DrawImage(&img, 0, 0, dw, dh);
                }
                g_viewer.bmp = std::move(copy);
            }
        }
    }

    if (g_viewer.hwnd) {
        std::wstring title = fs::path(path).filename().wstring();
        if (g_viewer.srcW > 0) {
            title += L"  (" + std::to_wstring(g_viewer.srcW) + L" x " + std::to_wstring(g_viewer.srcH) + L")";
        }
        SetWindowTextW(g_viewer.hwnd, title.c_str());
        InvalidateRect(g_viewer.hwnd, nullptr, FALSE);
    }
}

void LayoutViewerButtons(int w) {
    g_viewer.btns.clear();
    const struct { int id; const wchar_t* tip; } defs[7] = {
        {1, L"Previous Image (Left)"},
        {2, L"Next Image (Right)"},
        {3, L"Zoom Out (-)"},
        {4, L"Fit to Window (0)"},
        {5, L"Zoom In (+)"},
        {6, L"Rotate Right (R)"},
        {7, L"Open Externally"},
    };
    const int bw = 34, bh = 28, gap = 6;
    int totalW = 7 * bw + 6 * gap;
    int sx = std::max<int>(8, (w - totalW) / 2);
    for (int i = 0; i < 7; ++i) {
        g_viewer.btns.push_back(ViewerBtn{defs[i].id, defs[i].tip, {sx + i * (bw + gap), 7, sx + i * (bw + gap) + bw, 7 + bh}});
    }
    if (g_viewer.hwndTip && g_viewer.hwnd) {
        int cnt = static_cast<int>(SendMessageW(g_viewer.hwndTip, TTM_GETTOOLCOUNT, 0, 0));
        for (int i = cnt - 1; i >= 0; --i) {
            TOOLINFOW ti{sizeof(ti)}; ti.hwnd = g_viewer.hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
            SendMessageW(g_viewer.hwndTip, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        }
        for (size_t i = 0; i < g_viewer.btns.size(); ++i) {
            TOOLINFOW ti{sizeof(ti)};
            ti.uFlags = TTF_SUBCLASS; ti.hwnd = g_viewer.hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
            ti.rect = g_viewer.btns[i].rc; ti.lpszText = const_cast<wchar_t*>(g_viewer.btns[i].tip);
            SendMessageW(g_viewer.hwndTip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }
}

void PaintImageViewer(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_viewer.bufDC || g_viewer.bufW != w || g_viewer.bufH != h) {
        FreeImageViewerBackBuffer();
        g_viewer.bufDC = CreateCompatibleDC(hdc);
        g_viewer.bufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_viewer.bufOld = SelectObject(g_viewer.bufDC, g_viewer.bufBmp);
        g_viewer.bufW = w;
        g_viewer.bufH = h;
    }
    HDC mem = g_viewer.bufDC;

    if (g_exp.hBgBrush) FillRect(mem, &rc, g_exp.hBgBrush);

    const int barH = 42;
    RECT topRc{0, 0, w, barH};
    if (g_exp.hEditBrush) FillRect(mem, &topRc, g_exp.hEditBrush);

    if (g_exp.hBorderPen) {
        HGDIOBJ oldP = SelectObject(mem, g_exp.hBorderPen);
        MoveToEx(mem, 0, barH, nullptr); LineTo(mem, w, barH);
        SelectObject(mem, oldP);
    }

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        int viewTop = barH + 8;
        int viewW = std::max<int>(16, w - 16);
        int viewH = std::max<int>(16, h - viewTop - 8);
        if (g_viewer.bmp) {
            int bw = static_cast<int>(g_viewer.bmp->GetWidth());
            int bh = static_cast<int>(g_viewer.bmp->GetHeight());
            double fitScale = std::min<double>(static_cast<double>(viewW) / static_cast<double>(bw),
                                               static_cast<double>(viewH) / static_cast<double>(bh));
            double sc = g_viewer.fitMode ? std::min<double>(fitScale, 1.0) : (fitScale * g_viewer.zoom);
            if (g_viewer.fitMode && fitScale > 1.0) sc = std::min<double>(fitScale, 2.0);
            int dw = std::max<int>(1, static_cast<int>(bw * sc));
            int dh = std::max<int>(1, static_cast<int>(bh * sc));
            int dx = 8 + (viewW - dw) / 2 + g_viewer.panX;
            int dy = viewTop + (viewH - dh) / 2 + g_viewer.panY;

            g.SetClip(Gdiplus::Rect(0, barH + 1, w, h - barH - 1));
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(g_viewer.bmp.get(), dx, dy, dw, dh);
            g.ResetClip();
        } else {
            SetBkMode(mem, TRANSPARENT);
            SelectObject(mem, g_exp.hFont);
            SetTextColor(mem, COL_MUTED);
            RECT msgRc{0, barH, w, h};
            DrawTextW(mem, L"Unable to display image.", -1, &msgRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        for (size_t i = 0; i < g_viewer.btns.size(); ++i) {
            const auto& b = g_viewer.btns[i];
            bool hov = (static_cast<int>(i) == g_viewer.hoverBtn);
            HBRUSH br = hov ? g_exp.hHoverBrush : g_exp.hBgBrush;
            HPEN pn = hov ? g_exp.hAccentPen : g_exp.hBorderPen;
            if (br && pn) {
                HGDIOBJ ob = SelectObject(mem, br), op = SelectObject(mem, pn);
                RoundRect(mem, b.rc.left, b.rc.top, b.rc.right, b.rc.bottom, 6, 6);
                SelectObject(mem, ob); SelectObject(mem, op);
            }

            float cx = (b.rc.left + b.rc.right) * 0.5f;
            float cy = (b.rc.top + b.rc.bottom) * 0.5f;
            Gdiplus::Pen gp(hov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 224, 236, 248), 1.7f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);

            switch (b.id) {
                case 1: { Gdiplus::PointF p[3] = {{cx + 2.5f, cy - 4.5f}, {cx - 2.5f, cy}, {cx + 2.5f, cy + 4.5f}}; g.DrawLines(&gp, p, 3); break; }
                case 2: { Gdiplus::PointF p[3] = {{cx - 2.5f, cy - 4.5f}, {cx + 2.5f, cy}, {cx - 2.5f, cy + 4.5f}}; g.DrawLines(&gp, p, 3); break; }
                case 3: g.DrawLine(&gp, cx - 5.0f, cy, cx + 5.0f, cy); break;
                case 4:
                    g.DrawRectangle(&gp, cx - 5.5f, cy - 4.5f, 11.0f, 9.0f);
                    g.DrawLine(&gp, cx - 2.5f, cy, cx + 2.5f, cy);
                    break;
                case 5:
                    g.DrawLine(&gp, cx - 5.0f, cy, cx + 5.0f, cy);
                    g.DrawLine(&gp, cx, cy - 5.0f, cx, cy + 5.0f);
                    break;
                case 6: {
                    g.DrawArc(&gp, cx - 5.0f, cy - 5.0f, 10.0f, 10.0f, 35.0f, 285.0f);
                    Gdiplus::PointF h2[3] = {{cx + 1.5f, cy - 5.4f}, {cx + 4.8f, cy - 2.5f}, {cx + 1.4f, cy - 1.5f}};
                    g.DrawLines(&gp, h2, 3);
                    break;
                }
                case 7:
                    g.DrawRectangle(&gp, cx - 5.2f, cy - 3.6f, 8.8f, 8.2f);
                    g.DrawLine(&gp, cx - 0.5f, cy + 0.5f, cx + 5.2f, cy - 5.2f);
                    g.DrawLine(&gp, cx + 1.8f, cy - 5.2f, cx + 5.2f, cy - 5.2f);
                    g.DrawLine(&gp, cx + 5.2f, cy - 5.2f, cx + 5.2f, cy - 1.8f);
                    break;
            }
        }
    }

    if (!g_viewer.folderImages.empty() && g_viewer.curIdx >= 0) {
        SetBkMode(mem, TRANSPARENT);
        SelectObject(mem, g_exp.hSmallFont);
        SetTextColor(mem, COL_MUTED);
        std::wstring cnt = std::to_wstring(g_viewer.curIdx + 1) + L" / " + std::to_wstring(g_viewer.folderImages.size());
        RECT cRc{12, 0, 120, barH};
        DrawTextW(mem, cnt.c_str(), -1, &cRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK ImageViewerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyDarkModeToWindow(hwnd);
            g_viewer.hwndTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (g_viewer.hwndTip) SetWindowPos(g_viewer.hwndTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            RECT rc{}; GetClientRect(hwnd, &rc);
            LayoutViewerButtons(rc.right);
            return 0;
        }
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) { FreeImageViewerBackBuffer(); TrimProcessWorkingSet(); return 0; }
            LayoutViewerButtons(LOWORD(lp));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintImageViewer(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_viewer.fitMode = false;
            g_viewer.zoom = std::clamp<double>(g_viewer.zoom * (delta > 0 ? 1.18 : (1.0 / 1.18)), 0.2, 8.0);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (pt.y > 42) {
                g_viewer.panning = true;
                g_viewer.panStart = pt;
                g_viewer.panOrigX = g_viewer.panX;
                g_viewer.panOrigY = g_viewer.panY;
                SetCapture(hwnd);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g_viewer.panning) {
                g_viewer.panX = g_viewer.panOrigX + (pt.x - g_viewer.panStart.x);
                g_viewer.panY = g_viewer.panOrigY + (pt.y - g_viewer.panStart.y);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int hb = -1;
            for (size_t i = 0; i < g_viewer.btns.size(); ++i) if (PtInRect(&g_viewer.btns[i].rc, pt)) { hb = static_cast<int>(i); break; }
            if (hb != g_viewer.hoverBtn) { g_viewer.hoverBtn = hb; InvalidateRect(hwnd, nullptr, FALSE); }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_viewer.hoverBtn != -1) { g_viewer.hoverBtn = -1; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        case WM_LBUTTONUP: {
            if (g_viewer.panning) { g_viewer.panning = false; ReleaseCapture(); return 0; }
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& b : g_viewer.btns) {
                if (!PtInRect(&b.rc, pt)) continue;
                int n = static_cast<int>(g_viewer.folderImages.size());
                if (b.id == 1 && n > 1) LoadViewerImageAt((g_viewer.curIdx - 1 + n) % n);
                else if (b.id == 2 && n > 1) LoadViewerImageAt((g_viewer.curIdx + 1) % n);
                else if (b.id == 3) { g_viewer.fitMode = false; g_viewer.zoom = std::max<double>(0.2, g_viewer.zoom / 1.25); InvalidateRect(hwnd, nullptr, FALSE); }
                else if (b.id == 4) { g_viewer.fitMode = true; g_viewer.zoom = 1.0; g_viewer.panX = g_viewer.panY = 0; InvalidateRect(hwnd, nullptr, FALSE); }
                else if (b.id == 5) { g_viewer.fitMode = false; g_viewer.zoom = std::min<double>(8.0, g_viewer.zoom * 1.25); InvalidateRect(hwnd, nullptr, FALSE); }
                else if (b.id == 6 && g_viewer.bmp) { g_viewer.bmp->RotateFlip(Gdiplus::Rotate90FlipNone); InvalidateRect(hwnd, nullptr, FALSE); }
                else if (b.id == 7 && g_viewer.curIdx >= 0 && static_cast<size_t>(g_viewer.curIdx) < g_viewer.folderImages.size()) {
                    std::wstring p = g_viewer.folderImages[static_cast<size_t>(g_viewer.curIdx)];
                    ShellExecuteW(hwnd, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                return 0;
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            g_viewer.panning = false;
            return 0;
        case WM_KEYDOWN: {
            int n = static_cast<int>(g_viewer.folderImages.size());
            if (wp == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
            if (wp == VK_LEFT && n > 1) { LoadViewerImageAt((g_viewer.curIdx - 1 + n) % n); return 0; }
            if (wp == VK_RIGHT && n > 1) { LoadViewerImageAt((g_viewer.curIdx + 1) % n); return 0; }
            if (wp == '0') { g_viewer.fitMode = true; g_viewer.zoom = 1.0; g_viewer.panX = g_viewer.panY = 0; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
            if (wp == VK_OEM_PLUS || wp == VK_ADD) { g_viewer.fitMode = false; g_viewer.zoom = std::min<double>(8.0, g_viewer.zoom * 1.25); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
            if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) { g_viewer.fitMode = false; g_viewer.zoom = std::max<double>(0.2, g_viewer.zoom / 1.25); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
            if (wp == 'R' && g_viewer.bmp) { g_viewer.bmp->RotateFlip(Gdiplus::Rotate90FlipNone); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
            break;
        }
        case WM_DESTROY:
            if (g_viewer.hwndTip && IsWindow(g_viewer.hwndTip)) { DestroyWindow(g_viewer.hwndTip); g_viewer.hwndTip = nullptr; }
            g_viewer.hwnd = nullptr;
            g_viewer.bmp.reset();
            g_viewer.folderImages.clear();
            g_viewer.folderImages.shrink_to_fit();
            g_viewer.btns.clear();
            g_viewer.curIdx = -1;
            TrimProcessWorkingSet();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void OpenImageInBuiltInViewer(const std::wstring& targetPath) {
    g_viewer.folderImages.clear();
    int startIdx = 0;
    for (size_t vi : g_exp.visibleIndices) {
        const auto& e = g_exp.allEntries[vi];
        if (!e.isDir && IsPreviewableImageExt(e.extLower)) {
            std::wstring full = g_exp.currentPath;
            if (!full.empty() && full.back() != L'\\') full += L'\\';
            full += e.name;
            if (_wcsicmp(full.c_str(), targetPath.c_str()) == 0) startIdx = static_cast<int>(g_viewer.folderImages.size());
            g_viewer.folderImages.push_back(std::move(full));
        }
    }
    if (g_viewer.folderImages.empty()) g_viewer.folderImages.push_back(targetPath);

    if (!g_viewer.hwnd || !IsWindow(g_viewer.hwnd)) {
        static bool regViewer = false;
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        if (!regViewer) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ImageViewerProc; wc.hInstance = hInst;
            wc.hIcon = LoadExplorerIcon(false); wc.hIconSm = LoadExplorerIcon(true);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ExplorerBaiImageViewer";
            RegisterClassExW(&wc);
            regViewer = true;
        }
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        int vw = std::clamp<int>(sw * 3 / 4, 680, 1280);
        int vh = std::clamp<int>(sh * 3 / 4, 480, 860);
        g_viewer.hwnd = CreateWindowExW(0, L"ExplorerBaiImageViewer", L"Image Viewer - ShellBai",
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, (sw - vw) / 2, (sh - vh) / 2, vw, vh, g_exp.hwndMain, nullptr, hInst, nullptr);
    }
    if (g_viewer.hwnd) {
        LoadViewerImageAt(startIdx);
        ForceWindowToForeground(g_viewer.hwnd);
    }
}

void UpdateStatusBar() {
    if (g_exp.inThisPcView) {
        int driveCount = 0;
        uint64_t sumFree = 0, sumTotal = 0;
        for (const auto& it : g_exp.thisPcItems) {
            if (it.isDrive) {
                ++driveCount;
                if (it.hasSpace) { sumFree += it.freeBytes; sumTotal += it.totalBytes; }
            }
        }
        g_exp.statusLeft = std::to_wstring(driveCount) + (driveCount == 1 ? L" drive" : L" drives");
        g_exp.statusMid.clear();
        g_exp.statusRight.clear();
        if (g_exp.thisPcSelected >= 0 && static_cast<size_t>(g_exp.thisPcSelected) < g_exp.thisPcItems.size()) {
            const auto& sel = g_exp.thisPcItems[static_cast<size_t>(g_exp.thisPcSelected)];
            g_exp.statusMid = sel.label;
            if (sel.hasSpace) g_exp.statusRight = sel.spaceText;
        } else if (sumTotal > 0) {
            g_exp.statusRight = FormatSize(sumFree) + L" free of " + FormatSize(sumTotal);
        }
        if (g_exp.hwndMain) InvalidateRect(g_exp.hwndMain, nullptr, FALSE);
        return;
    }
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
        else if (b.id == NavBtnId::Up) b.enabled = (!g_exp.inThisPcView && p.has_parent_path() && p.parent_path() != p);
        else if (b.id == NavBtnId::NewFolder) b.enabled = !g_exp.inThisPcView;
    }
    if (g_exp.hwndMain) InvalidateRect(g_exp.hwndMain, nullptr, FALSE);
}

void FreeThisPcBuffer() {
    if (g_exp.thisPcBufDC) {
        if (g_exp.thisPcBufOld) SelectObject(g_exp.thisPcBufDC, g_exp.thisPcBufOld);
        DeleteDC(g_exp.thisPcBufDC);
        g_exp.thisPcBufDC = nullptr;
        g_exp.thisPcBufOld = nullptr;
    }
    if (g_exp.thisPcBufBmp) { DeleteObject(g_exp.thisPcBufBmp); g_exp.thisPcBufBmp = nullptr; }
    g_exp.thisPcBufW = g_exp.thisPcBufH = 0;
}

void ClearThisPcItems() {
    for (auto& it : g_exp.thisPcItems) {
        if (it.hIcon) { DestroyIcon(it.hIcon); it.hIcon = nullptr; }
    }
    g_exp.thisPcItems.clear();
    g_exp.thisPcHover = -1;
    g_exp.thisPcSelected = -1;
}

static HICON ExtractThisPcItemIcon(const std::wstring& path, DWORD attrs) {
    SHFILEINFOW sfi{};
    HICON ic = nullptr;
    if (SHGetFileInfoW(path.c_str(), attrs, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX)) {
        IImageList* pIl = nullptr;
        if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&pIl))) && pIl) {
            pIl->GetIcon(sfi.iIcon, ILD_TRANSPARENT, &ic);
            pIl->Release();
        }
    }
    if (!ic && SHGetFileInfoW(path.c_str(), attrs, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON)) {
        ic = sfi.hIcon;
    }
    return ic;
}

void LayoutThisPcItems(int width) {
    int availW = std::max<int>(260, width - 32);
    int y = 44;

    // 1. Folders section (compact 192x46 tiles)
    const int fW = 192, fH = 46, gap = 10;
    int fCols = std::max<int>(1, (availW + gap) / (fW + gap));
    int fIdx = 0;
    for (auto& it : g_exp.thisPcItems) {
        if (it.isDrive) continue;
        int col = fIdx % fCols;
        int row = fIdx / fCols;
        int x = 16 + col * (fW + gap);
        int top = y + row * (fH + gap);
        it.rc = {x, top, x + fW, top + fH};
        ++fIdx;
    }
    if (fIdx > 0) {
        int fRows = (fIdx + fCols - 1) / fCols;
        y += fRows * (fH + gap) + 38;
    }

    // 2. Devices and drives section (stock-style 264x70 cards with storage bar)
    const int dW = 264, dH = 70;
    int dCols = std::max<int>(1, (availW + gap) / (dW + gap));
    int dIdx = 0;
    for (auto& it : g_exp.thisPcItems) {
        if (!it.isDrive) continue;
        int col = dIdx % dCols;
        int row = dIdx / dCols;
        int x = 16 + col * (dW + gap);
        int top = y + row * (dH + gap);
        it.rc = {x, top, x + dW, top + dH};
        ++dIdx;
    }
    if (dIdx > 0) {
        int dRows = (dIdx + dCols - 1) / dCols;
        y += dRows * (dH + gap) + 18;
    }
    g_exp.thisPcContentH = y;
}

void RefreshThisPcItems() {
    ClearThisPcItems();

    // Standard user folders
    const std::pair<const wchar_t*, KNOWNFOLDERID> kFolders[] = {
        {L"Desktop", FOLDERID_Desktop}, {L"Downloads", FOLDERID_Downloads},
        {L"Documents", FOLDERID_Documents}, {L"Pictures", FOLDERID_Pictures},
        {L"Music", FOLDERID_Music}, {L"Videos", FOLDERID_Videos},
    };
    for (const auto& [lbl, fid] : kFolders) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) {
            std::wstring pathStr(p);
            CoTaskMemFree(p);
            ThisPcItem item{};
            item.label = lbl;
            item.path = pathStr;
            item.isDrive = false;
            item.hIcon = ExtractThisPcItemIcon(pathStr, FILE_ATTRIBUTE_DIRECTORY);
            g_exp.thisPcItems.push_back(std::move(item));
        }
    }

    // Logical drives with live storage space
    wchar_t drives[512]{};
    DWORD len = GetLogicalDriveStringsW(511, drives);
    for (wchar_t* drv = drives; drv < drives + len && *drv; drv += wcslen(drv) + 1) {
        std::wstring drvStr(drv);
        std::wstring cleanDrive = drvStr.substr(0, 2);
        UINT dt = GetDriveTypeW(drv);

        wchar_t volName[MAX_PATH]{};
        GetVolumeInformationW(drv, volName, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
        std::wstring defaultName = (dt == DRIVE_REMOVABLE) ? L"Removable Disk"
                                 : (dt == DRIVE_REMOTE) ? L"Network Drive"
                                 : (dt == DRIVE_CDROM) ? L"CD/DVD Drive" : L"Local Disk";
        std::wstring label = volName[0] ? (std::wstring(volName) + L" (" + cleanDrive + L")")
                                        : (defaultName + L" (" + cleanDrive + L")");

        ThisPcItem item{};
        item.label = std::move(label);
        item.path = drvStr;
        item.isDrive = true;
        item.hIcon = ExtractThisPcItemIcon(drvStr, FILE_ATTRIBUTE_DIRECTORY);

        ULARGE_INTEGER availBytes{}, totalBytes{}, freeBytes{};
        if (GetDiskFreeSpaceExW(drv, &availBytes, &totalBytes, &freeBytes) && totalBytes.QuadPart > 0) {
            item.freeBytes = freeBytes.QuadPart;
            item.totalBytes = totalBytes.QuadPart;
            item.hasSpace = true;
            item.spaceText = FormatSize(item.freeBytes) + L" free of " + FormatSize(item.totalBytes);
        } else {
            item.spaceText = (dt == DRIVE_CDROM) ? L"No disc inserted" : L"Not ready";
        }
        g_exp.thisPcItems.push_back(std::move(item));
    }

    g_exp.thisPcScrollY = 0;
    if (g_exp.hwndThisPc) {
        RECT rc{}; GetClientRect(g_exp.hwndThisPc, &rc);
        LayoutThisPcItems(rc.right);
        InvalidateRect(g_exp.hwndThisPc, nullptr, FALSE);
    }
}

void PaintThisPcView(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_exp.thisPcBufDC || g_exp.thisPcBufW != w || g_exp.thisPcBufH != h) {
        FreeThisPcBuffer();
        g_exp.thisPcBufDC = CreateCompatibleDC(hdc);
        g_exp.thisPcBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_exp.thisPcBufOld = SelectObject(g_exp.thisPcBufDC, g_exp.thisPcBufBmp);
        g_exp.thisPcBufW = w;
        g_exp.thisPcBufH = h;
    }
    HDC mem = g_exp.thisPcBufDC;

    if (g_exp.hBgBrush) FillRect(mem, &rc, g_exp.hBgBrush);

    int maxScroll = std::max<int>(0, g_exp.thisPcContentH - h);
    g_exp.thisPcScrollY = std::clamp<int>(g_exp.thisPcScrollY, 0, maxScroll);
    int sy = g_exp.thisPcScrollY;

    SetBkMode(mem, TRANSPARENT);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        auto addRounded = [&](Gdiplus::GraphicsPath& path, float x, float y, float rw, float rh, float r) {
            float d = r * 2.0f;
            path.AddArc(x, y, d, d, 180.0f, 90.0f);
            path.AddArc(x + rw - d, y, d, d, 270.0f, 90.0f);
            path.AddArc(x + rw - d, y + rh - d, d, d, 0.0f, 90.0f);
            path.AddArc(x, y + rh - d, d, d, 90.0f, 90.0f);
            path.CloseFigure();
        };

        int folderCount = 0, driveCount = 0;
        int drivesHdrY = 14;
        for (const auto& it : g_exp.thisPcItems) {
            if (it.isDrive) {
                if (driveCount == 0) drivesHdrY = it.rc.top - 28;
                ++driveCount;
            } else {
                ++folderCount;
            }
        }

        auto drawSectionHeader = [&](int topY, const std::wstring& title) {
            int dy = topY - sy;
            if (dy < -24 || dy > h) return;
            SelectObject(mem, g_exp.hFont);
            SetTextColor(mem, COL_ACCENT);
            RECT hr{16, dy, w - 16, dy + 22};
            DrawTextW(mem, title.c_str(), -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            Gdiplus::Pen sep(Gdiplus::Color(255, 42, 52, 70), 1.0f);
            g.DrawLine(&sep, 16.0f, static_cast<float>(dy + 23), static_cast<float>(w - 16), static_cast<float>(dy + 23));
        };

        if (folderCount > 0) {
            drawSectionHeader(14, L"Folders (" + std::to_wstring(folderCount) + L")");
        }
        drawSectionHeader(drivesHdrY, L"Devices and drives (" + std::to_wstring(driveCount) + L")");

        for (size_t i = 0; i < g_exp.thisPcItems.size(); ++i) {
            const auto& it = g_exp.thisPcItems[i];
            RECT r = it.rc;
            OffsetRect(&r, 0, -sy);
            if (r.bottom < 0 || r.top > h) continue;

            bool hov = (static_cast<int>(i) == g_exp.thisPcHover);
            bool sel = (static_cast<int>(i) == g_exp.thisPcSelected);

            Gdiplus::GraphicsPath cp;
            addRounded(cp, static_cast<float>(r.left), static_cast<float>(r.top),
                       static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top), 8.0f);
            Gdiplus::SolidBrush fill(sel ? Gdiplus::Color(255, 34, 48, 68)
                                         : (hov ? Gdiplus::Color(255, 30, 38, 52) : Gdiplus::Color(255, 22, 27, 37)));
            Gdiplus::Pen border(sel ? Gdiplus::Color(255, 0, 198, 248)
                                    : (hov ? Gdiplus::Color(255, 62, 78, 102) : Gdiplus::Color(255, 38, 46, 62)), 1.0f);
            g.FillPath(&fill, &cp);
            g.DrawPath(&border, &cp);

            if (!it.isDrive) {
                if (it.hIcon) DrawIconEx(mem, r.left + 10, r.top + (r.bottom - r.top - 24) / 2, it.hIcon, 24, 24, 0, nullptr, DI_NORMAL);
                SelectObject(mem, g_exp.hFont);
                SetTextColor(mem, COL_TEXT);
                RECT tr{r.left + 42, r.top, r.right - 8, r.bottom};
                DrawTextW(mem, it.label.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            } else {
                if (it.hIcon) DrawIconEx(mem, r.left + 12, r.top + 16, it.hIcon, 36, 36, 0, nullptr, DI_NORMAL);
                int tx = r.left + 58;
                int trRight = r.right - 12;

                SelectObject(mem, g_exp.hFont);
                SetTextColor(mem, COL_TEXT);
                RECT titleRc{tx, r.top + 7, trRight, r.top + 25};
                DrawTextW(mem, it.label.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                // Stock-Windows-style storage usage bar (turns red at >= 90% full)
                float barX = static_cast<float>(tx);
                float barY = static_cast<float>(r.top + 30);
                float barW = static_cast<float>(std::max<int>(40, trRight - tx));
                float barH = 11.0f;
                Gdiplus::GraphicsPath bgP;
                addRounded(bgP, barX, barY, barW, barH, 4.0f);
                Gdiplus::SolidBrush barBg(Gdiplus::Color(255, 38, 46, 62));
                g.FillPath(&barBg, &bgP);

                if (it.hasSpace && it.totalBytes > 0) {
                    uint64_t used = (it.totalBytes > it.freeBytes) ? (it.totalBytes - it.freeBytes) : 0;
                    double ratio = std::clamp<double>(static_cast<double>(used) / static_cast<double>(it.totalBytes), 0.0, 1.0);
                    float fillW = static_cast<float>(barW * ratio);
                    if (fillW >= 3.0f) {
                        bool lowSpace = (ratio >= 0.90);
                        Gdiplus::GraphicsPath fillP;
                        addRounded(fillP, barX, barY, fillW, barH, 4.0f);
                        Gdiplus::SolidBrush barFill(lowSpace ? Gdiplus::Color(255, 224, 68, 78) : Gdiplus::Color(255, 0, 184, 230));
                        g.FillPath(&barFill, &fillP);
                    }
                }

                SelectObject(mem, g_exp.hSmallFont);
                SetTextColor(mem, COL_MUTED);
                RECT spRc{tx, r.top + 45, trRight, r.bottom - 5};
                DrawTextW(mem, it.spaceText.c_str(), -1, &spRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }
        }
    }

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK ThisPcViewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto hitTest = [](POINT pt) -> int {
        pt.y += g_exp.thisPcScrollY;
        for (size_t i = 0; i < g_exp.thisPcItems.size(); ++i) {
            if (PtInRect(&g_exp.thisPcItems[i].rc, pt)) return static_cast<int>(i);
        }
        return -1;
    };

    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_SIZE:
            LayoutThisPcItems(LOWORD(lp));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
            PaintThisPcView(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int nh = hitTest(pt);
            if (nh != g_exp.thisPcHover) {
                g_exp.thisPcHover = nh;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_exp.thisPcHover != -1) { g_exp.thisPcHover = -1; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        case WM_MOUSEWHEEL: {
            RECT rc{}; GetClientRect(hwnd, &rc);
            int maxScroll = std::max<int>(0, g_exp.thisPcContentH - rc.bottom);
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int nextY = std::clamp<int>(g_exp.thisPcScrollY - (delta > 0 ? 48 : -48), 0, maxScroll);
            if (nextY != g_exp.thisPcScrollY) {
                g_exp.thisPcScrollY = nextY;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hit = hitTest(pt);
            if (hit != g_exp.thisPcSelected) {
                g_exp.thisPcSelected = hit;
                InvalidateRect(hwnd, nullptr, FALSE);
                UpdateStatusBar();
            }
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hit = hitTest(pt);
            if (hit >= 0 && static_cast<size_t>(hit) < g_exp.thisPcItems.size()) {
                std::wstring target = g_exp.thisPcItems[static_cast<size_t>(hit)].path;
                LoadDirectory(target, true);
            }
            return 0;
        }
        case WM_MBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hit = hitTest(pt);
            if (hit >= 0 && static_cast<size_t>(hit) < g_exp.thisPcItems.size()) {
                AddNewTab(g_exp.thisPcItems[static_cast<size_t>(hit)].path);
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hit = hitTest(pt);
            if (hit != g_exp.thisPcSelected) {
                g_exp.thisPcSelected = hit;
                InvalidateRect(hwnd, nullptr, FALSE);
                UpdateStatusBar();
            }
            POINT scr{}; GetCursorPos(&scr);
            if (hit >= 0 && static_cast<size_t>(hit) < g_exp.thisPcItems.size()) {
                ShowTreeContextMenu(scr, g_exp.thisPcItems[static_cast<size_t>(hit)].path);
            } else {
                ShowTreeContextMenu(scr, L"::THISPC::");
            }
            return 0;
        }
        case WM_XBUTTONUP: {
            WORD btn = GET_XBUTTON_WPARAM(wp);
            if (btn == XBUTTON1) { NavigateHistoryBackForward(false); return TRUE; }
            if (btn == XBUTTON2) { NavigateHistoryBackForward(true); return TRUE; }
            break;
        }
        case WM_KEYDOWN:
            if (wp == VK_RETURN && g_exp.thisPcSelected >= 0 && static_cast<size_t>(g_exp.thisPcSelected) < g_exp.thisPcItems.size()) {
                std::wstring target = g_exp.thisPcItems[static_cast<size_t>(g_exp.thisPcSelected)].path;
                LoadDirectory(target, true);
                return 0;
            }
            if (wp == VK_F5) { RefreshThisPcItems(); UpdateStatusBar(); return 0; }
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void LeaveThisPcView() {
    if (!g_exp.inThisPcView) return;
    g_exp.inThisPcView = false;
    if (g_exp.hwndThisPc) ShowWindow(g_exp.hwndThisPc, SW_HIDE);
    FreeThisPcBuffer();
    ClearThisPcItems();
    if (g_exp.hwndListHost) ShowWindow(g_exp.hwndListHost, SW_SHOW);
    if (g_exp.hwndListScroll) ShowWindow(g_exp.hwndListScroll, SW_SHOW);
    if (g_exp.hwndListHScroll) ShowWindow(g_exp.hwndListHScroll, SW_SHOW);
}

void EnterThisPcView(bool recordHistory) {
    ++g_exp.loadGen;
    g_exp.dirLoading = false;
    StopDirWatcher();

    if (!g_exp.hwndThisPc && g_exp.hwndMain) {
        static bool regThisPc = false;
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        if (!regThisPc) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.style = CS_DBLCLKS; wc.lpfnWndProc = ThisPcViewProc;
            wc.hInstance = hInst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ExplorerBaiThisPcView";
            RegisterClassExW(&wc);
            regThisPc = true;
        }
        g_exp.hwndThisPc = CreateWindowExW(0, L"ExplorerBaiThisPcView", L"", WS_CHILD | WS_CLIPCHILDREN,
            0, 0, 0, 0, g_exp.hwndMain, nullptr, hInst, nullptr);
    }

    g_exp.inThisPcView = true;
    g_exp.currentPath = L"::THISPC::";
    g_exp.searchFilter.clear();
    if (g_exp.hwndSearch) SetWindowTextW(g_exp.hwndSearch, L"");
    if (g_exp.hwndAddress) SetWindowTextW(g_exp.hwndAddress, L"This PC");
    SetAddressEditMode(false);
    RebuildBreadcrumbs();
    SetWindowTextW(g_exp.hwndMain, L"This PC - ExplorerBai");

    if (recordHistory) {
        if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) {
            g_exp.history.resize(static_cast<size_t>(g_exp.historyIndex + 1));
        }
        if (g_exp.history.empty() || g_exp.history.back() != L"::THISPC::") {
            g_exp.history.push_back(L"::THISPC::");
            g_exp.historyIndex = static_cast<int>(g_exp.history.size()) - 1;
        }
    }

    if (g_exp.hwndListHost) ShowWindow(g_exp.hwndListHost, SW_HIDE);
    if (g_exp.hwndListScroll) ShowWindow(g_exp.hwndListScroll, SW_HIDE);
    if (g_exp.hwndListHScroll) ShowWindow(g_exp.hwndListHScroll, SW_HIDE);

    SyncCurrentTabState();
    RECT rc{}; GetClientRect(g_exp.hwndMain, &rc);
    LayoutControls(rc.right, rc.bottom);
    RefreshThisPcItems();
    if (g_exp.hwndThisPc) {
        ShowWindow(g_exp.hwndThisPc, SW_SHOW);
        InvalidateRect(g_exp.hwndThisPc, nullptr, FALSE);
    }
    UpdateStatusBar();
    UpdateNavStates();
    if (g_exp.hwndMain) {
        RECT topBar{}; GetClientRect(g_exp.hwndMain, &topBar); topBar.bottom = EXP_CONTENT_Y;
        InvalidateRect(g_exp.hwndMain, &topBar, FALSE);
    }
}

void CompleteAsyncDirectoryLoad(AsyncDirPayload* payload) {
    if (!payload) return;
    if (payload->gen != g_exp.loadGen.load()) { delete payload; return; }
    g_exp.dirLoading = false;

    if (!payload->ok) {
        MessageBoxW(g_exp.hwndMain, (L"Cannot open folder:\n" + payload->path).c_str(), L"ExplorerBai", MB_ICONWARNING | MB_OK);
        delete payload;
        return;
    }

    bool sameDir = (_wcsicmp(g_exp.currentPath.c_str(), payload->path.c_str()) == 0);
    g_exp.allEntries.swap(payload->entries);
    g_exp.currentPath = payload->path;
    if (!sameDir) {
        g_exp.searchFilter.clear();
        SetWindowTextW(g_exp.hwndSearch, L"");
        if (g_exp.thumbView) ResetThumbCache();
    }
    SetWindowTextW(g_exp.hwndAddress, g_exp.currentPath.c_str());
    RebuildBreadcrumbs();

    fs::path p(g_exp.currentPath);
    std::wstring title = p.filename().wstring();
    if (title.empty()) title = g_exp.currentPath;
    SetWindowTextW(g_exp.hwndMain, (title + L" - ExplorerBai").c_str());

    if (payload->recordHistory) {
        if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) {
            g_exp.history.resize(static_cast<size_t>(g_exp.historyIndex + 1));
        }
        if (g_exp.history.empty() || g_exp.history.back() != g_exp.currentPath) {
            g_exp.history.push_back(g_exp.currentPath);
            g_exp.historyIndex = static_cast<int>(g_exp.history.size()) - 1;
        }
    }

    SyncCurrentTabState();
    if (!sameDir) ListView_SetItemState(g_exp.hwndList, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ApplyFilterAndSort();
    UpdateNavStates();
    if (!sameDir) StartDirWatcher(g_exp.currentPath);
    if (g_exp.hwndMain) {
        RECT topBar{}; GetClientRect(g_exp.hwndMain, &topBar); topBar.bottom = EXP_CONTENT_Y;
        InvalidateRect(g_exp.hwndMain, &topBar, FALSE);
    }
    delete payload;
}

bool LoadDirectory(const std::wstring& path, bool recordHistory) {
    if (path.empty()) return false;
    if (path == L"::THISPC::" || _wcsicmp(path.c_str(), L"This PC") == 0) {
        EnterThisPcView(recordHistory);
        return true;
    }
    if (path.rfind(L"::", 0) == 0) return false;
    LeaveThisPcView();
    std::wstring cleanPath = path;
    while (cleanPath.size() > 3 && cleanPath.back() == L'\\') cleanPath.pop_back();
    if (cleanPath.size() == 2 && cleanPath[1] == L':') cleanPath += L'\\';

    uint64_t myGen = ++g_exp.loadGen;
    g_exp.dirLoading = true;
    bool showHid = g_exp.showHidden;
    HWND targetWnd = g_exp.hwndMain;

    std::thread([myGen, cleanPath, recordHistory, showHid, targetWnd]() {
        auto* payload = new AsyncDirPayload{};
        payload->gen = myGen;
        payload->path = cleanPath;
        payload->recordHistory = recordHistory;

        std::wstring searchPattern = cleanPath;
        if (!searchPattern.empty() && searchPattern.back() != L'\\') searchPattern += L'\\';
        searchPattern += L'*';

        WIN32_FIND_DATAW fd{};
        HANDLE hFind = FindFirstFileExW(searchPattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (hFind == INVALID_HANDLE_VALUE && GetLastError() != ERROR_FILE_NOT_FOUND) {
            payload->ok = false;
        } else {
            payload->ok = true;
            if (hFind != INVALID_HANDLE_VALUE) {
                payload->entries.reserve(128);
                do {
                    if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                    if (!showHid && (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) continue;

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
                    payload->entries.push_back(std::move(e));
                } while (FindNextFileW(hFind, &fd));
                FindClose(hFind);
            }
        }

        if (!IsWindow(targetWnd) || !PostMessageW(targetWnd, WM_EXP_DIR_LOADED, 0, reinterpret_cast<LPARAM>(payload))) {
            delete payload;
        }
    }).detach();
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

void PushUndoMoveBatch(std::vector<std::pair<std::wstring, std::wstring>>&& moves) {
    if (moves.empty()) return;
    g_exp.undoStack.push_back(std::move(moves));
    if (g_exp.undoStack.size() > 20) g_exp.undoStack.erase(g_exp.undoStack.begin());
}

void UndoLastExplorerAction() {
    if (g_exp.undoStack.empty()) return;
    auto batch = std::move(g_exp.undoStack.back());
    g_exp.undoStack.pop_back();
    bool anyDone = false;
    for (auto it = batch.rbegin(); it != batch.rend(); ++it) {
        if (fs::exists(it->second) && !fs::exists(it->first)) {
            if (MoveFileW(it->second.c_str(), it->first.c_str())) anyDone = true;
        }
    }
    if (anyDone) LoadDirectory(g_exp.currentPath, false);
}

bool IsEntryCut(const FileEntry& e) {
    if (g_exp.cutPaths.empty()) return false;
    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += e.name;
    return g_exp.cutPaths.find(ToLower(full)) != g_exp.cutPaths.end();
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
        g_exp.cutPaths.clear();
        if (isCut) {
            for (const auto& p : paths) g_exp.cutPaths.insert(ToLower(p));
        }
        if (g_exp.hwndList) InvalidateRect(g_exp.hwndList, nullptr, FALSE);
    } else { GlobalFree(hDrop); if (hEffect) GlobalFree(hEffect); }
}

void TransferPathsToFolder(const std::vector<std::wstring>& paths, const std::wstring& destDir, bool isMove) {
    if (paths.empty() || destDir.empty()) return;
    std::wstring srcList;
    std::vector<std::pair<std::wstring, std::wstring>> undoMoves;
    for (const auto& p : paths) {
        if (_wcsicmp(p.c_str(), destDir.c_str()) == 0) continue;
        if (isMove && _wcsicmp(fs::path(p).parent_path().c_str(), destDir.c_str()) == 0) continue;
        srcList += p; srcList.push_back(L'\0');
        if (isMove) {
            fs::path target = fs::path(destDir) / fs::path(p).filename();
            undoMoves.emplace_back(p, target.wstring());
        }
    }
    if (srcList.empty()) return;
    srcList.push_back(L'\0');

    std::wstring dst = destDir;
    dst.push_back(L'\0'); dst.push_back(L'\0');

    SHFILEOPSTRUCTW op{}; op.hwnd = g_exp.hwndMain; op.wFunc = isMove ? FO_MOVE : FO_COPY;
    op.pFrom = srcList.c_str(); op.pTo = dst.c_str(); op.fFlags = FOF_ALLOWUNDO;
    if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) {
        if (isMove) {
            g_exp.cutPaths.clear();
            PushUndoMoveBatch(std::move(undoMoves));
        }
        LoadDirectory(g_exp.currentPath, false);
    }
}

void ExecuteDropIntoCurrentFolder(HDROP hDrop, bool isMove) {
    UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
    std::vector<std::wstring> files;
    files.reserve(count);
    for (UINT i = 0; i < count; ++i) {
        UINT len = DragQueryFileW(hDrop, i, nullptr, 0);
        std::wstring file(len, L'\0');
        DragQueryFileW(hDrop, i, file.data(), len + 1);
        if (!file.empty()) files.push_back(std::move(file));
    }
    TransferPathsToFolder(files, g_exp.currentPath, isMove);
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
    bool isMove = (dropEffect & DROPEFFECT_MOVE) != 0;
    ExecuteDropIntoCurrentFolder(static_cast<HDROP>(hDrop), isMove);
    CloseClipboard();
    if (isMove) { g_exp.cutPaths.clear(); if (g_exp.hwndList) InvalidateRect(g_exp.hwndList, nullptr, FALSE); }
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

bool PromptDarkInput(HWND parent, const wchar_t* title, const wchar_t* label, std::wstring& value, bool selectBaseNameOnly = false) {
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

    EnableWindow(parent, FALSE); SetFocus(data.hEdit);
    int selEnd = -1;
    if (selectBaseNameOnly) {
        size_t dot = value.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) selEnd = static_cast<int>(dot);
    }
    SendMessageW(data.hEdit, EM_SETSEL, 0, selEnd);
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
    else if (IsPreviewableImageExt(e.extLower)) OpenImageInBuiltInViewer(full);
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

void CreateNewEmptyFile(const wchar_t* defaultName, const wchar_t* title) {
    std::wstring name = defaultName;
    if (!PromptDarkInput(g_exp.hwndMain, title, L"File name:", name, true) || name.empty()) return;
    std::wstring full = g_exp.currentPath;
    if (!full.empty() && full.back() != L'\\') full += L'\\';
    full += name;
    HANDLE hFile = CreateFileW(full.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_exp.hwndMain, L"Failed to create file (it may already exist).", L"ExplorerBai", MB_ICONERROR | MB_OK);
        return;
    }
    CloseHandle(hFile);
    LoadDirectory(g_exp.currentPath, false);
}

void RenameSelectedItem() {
    int idx = ListView_GetNextItem(g_exp.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_exp.visibleIndices.size()) return;
    const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(idx)]];
    std::wstring newName = e.name;
    if (!PromptDarkInput(g_exp.hwndMain, L"Rename", L"New name:", newName, !e.isDir) || newName.empty() || newName == e.name) return;
    std::wstring base = g_exp.currentPath;
    if (!base.empty() && base.back() != L'\\') base += L'\\';
    std::wstring srcPath = base + e.name;
    std::wstring dstPath = base + newName;
    if (!MoveFileW(srcPath.c_str(), dstPath.c_str())) { MessageBoxW(g_exp.hwndMain, L"Failed to rename item.", L"ExplorerBai", MB_ICONERROR | MB_OK); return; }
    PushUndoMoveBatch({{srcPath, dstPath}});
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
    if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) {
        LoadDirectory(g_exp.currentPath, false);
        if (!permanent) NotifyShellRecycleBinChanged();
    }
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
    HTREEITEM quickAccess = InsertTreeNode(TVI_ROOT, L"Quick access", L"::QUICKACCESS::", false, GetStockSysIconIndex(SIID_STUFFEDFOLDER));
    const std::pair<const wchar_t*, KNOWNFOLDERID> knownFolders[] = {
        {L"Desktop", FOLDERID_Desktop}, {L"Downloads", FOLDERID_Downloads}, {L"Documents", FOLDERID_Documents},
        {L"Pictures", FOLDERID_Pictures}, {L"Music", FOLDERID_Music}, {L"Videos", FOLDERID_Videos},
    };
    for (const auto& [label, fid] : knownFolders) {
        PWSTR p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(fid, 0, nullptr, &p)) && p) { InsertTreeNode(quickAccess, label, p, true); CoTaskMemFree(p); }
    }
    TreeView_Expand(g_exp.hwndTree, quickAccess, TVE_EXPAND);

    HTREEITEM thisPc = InsertTreeNode(TVI_ROOT, L"This PC", L"::THISPC::", false, GetStockSysIconIndex(SIID_DESKTOPPC));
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
    bool isHorizontal = false;
    bool hovered = false;
    bool dragging = false;
    int dragOffset = 0;
    int thumbStart = 0;
    int thumbLen = 0;
};

ThinScrollData g_listScrollData;
ThinScrollData g_listHScrollData;
ThinScrollData g_treeScrollData;
ThinScrollData g_treeHScrollData;

void SyncThinScrollbars() {
    int sbW = GetSystemMetrics(SM_CXVSCROLL);
    int sbH = GetSystemMetrics(SM_CYHSCROLL);
    auto syncPane = [&](HWND host, HWND ctrl, HWND vScroll, HWND hScroll) {
        if (!host || !ctrl) return;
        RECT hr{}; GetClientRect(host, &hr);
        SCROLLINFO siv{sizeof(siv), SIF_ALL}, sih{sizeof(sih), SIF_ALL};
        bool siV = GetScrollInfo(ctrl, SB_VERT, &siv) && siv.nMax > siv.nMin && static_cast<int>(siv.nPage) <= (siv.nMax - siv.nMin);
        bool siH = GetScrollInfo(ctrl, SB_HORZ, &sih) && sih.nMax > sih.nMin && static_cast<int>(sih.nPage) <= (sih.nMax - sih.nMin);
        LONG_PTR st = GetWindowLongPtrW(ctrl, GWL_STYLE);
        bool hasV = ((st & WS_VSCROLL) != 0) || siV;
        bool hasH = ((st & WS_HSCROLL) != 0) || siH;
        MoveWindow(ctrl, 0, 0, hr.right + (hasV ? sbW : 0), hr.bottom + (hasH ? sbH : 0), TRUE);
        if (vScroll) InvalidateRect(vScroll, nullptr, FALSE);
        if (hScroll) InvalidateRect(hScroll, nullptr, FALSE);
    };
    syncPane(g_exp.hwndListHost, g_exp.hwndList, g_exp.hwndListScroll, g_exp.hwndListHScroll);
    syncPane(g_exp.hwndTreeHost, g_exp.hwndTree, g_exp.hwndTreeScroll, g_exp.hwndTreeHScroll);
}

void ScrollTargetToPos(ThinScrollData* d, int newPos) {
    if (!d || !d->target) return;
    int bar = d->isHorizontal ? SB_HORZ : SB_VERT;
    SCROLLINFO si{sizeof(si), SIF_ALL};
    if (!GetScrollInfo(d->target, bar, &si)) return;
    int maxPos = std::max<int>(si.nMin, si.nMax - static_cast<int>(si.nPage) + 1);
    newPos = std::clamp<int>(newPos, si.nMin, maxPos);

    if (d->isList) {
        if (d->isHorizontal) {
            int dx = newPos - si.nPos;
            if (dx != 0) ListView_Scroll(d->target, dx, 0);
        } else {
            int curTop = ListView_GetTopIndex(d->target);
            if (newPos != curTop) {
                RECT itemRc{};
                int rowH = 20;
                if (ListView_GetItemRect(d->target, curTop, &itemRc, LVIR_BOUNDS) && (itemRc.bottom - itemRc.top) > 0) {
                    rowH = itemRc.bottom - itemRc.top;
                }
                ListView_Scroll(d->target, 0, (newPos - curTop) * rowH);
            }
        }
    } else {
        UINT msg = d->isHorizontal ? WM_HSCROLL : WM_VSCROLL;
        SendMessageW(d->target, msg, MAKEWPARAM(SB_THUMBPOSITION, static_cast<WORD>(std::min<int>(newPos, 65535))), 0);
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

            int trackLen = (d && d->isHorizontal) ? w : h;
            if (d && d->target && trackLen > 12) {
                SCROLLINFO si{sizeof(si), SIF_ALL};
                int bar = d->isHorizontal ? SB_HORZ : SB_VERT;
                if (GetScrollInfo(d->target, bar, &si) && si.nMax > si.nMin && static_cast<int>(si.nPage) <= (si.nMax - si.nMin)) {
                    int range = (si.nMax - si.nMin) + 1;
                    int maxTop = std::max<int>(1, range - static_cast<int>(si.nPage));
                    int maxThumb = std::max<int>(28, std::min<int>(112, (trackLen - 4) / 2));
                    int thumbLen = std::clamp<int>((static_cast<int>(si.nPage) * (trackLen - 4)) / std::max<int>(1, range), 28, maxThumb);
                    int trackSpan = std::max<int>(1, (trackLen - 4) - thumbLen);
                    int pos = std::clamp<int>(si.nPos - si.nMin, 0, maxTop);
                    int thumbPos = 2 + (pos * trackSpan) / maxTop;
                    d->thumbStart = thumbPos;
                    d->thumbLen = thumbLen;

                    int thick = (d->hovered || d->dragging) ? 6 : 4;
                    float x = d->isHorizontal ? static_cast<float>(thumbPos) : static_cast<float>((w - thick) / 2);
                    float y = d->isHorizontal ? static_cast<float>((h - thick) / 2) : static_cast<float>(thumbPos);
                    float bw = d->isHorizontal ? static_cast<float>(thumbLen) : static_cast<float>(thick);
                    float bh = d->isHorizontal ? static_cast<float>(thick) : static_cast<float>(thumbLen);
                    float r = thick * 0.5f;

                    Gdiplus::Graphics g(hdc);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    Gdiplus::Color col = d->dragging ? Gdiplus::Color(255, 0, 198, 248)
                                       : (d->hovered ? Gdiplus::Color(255, 118, 136, 162) : Gdiplus::Color(255, 68, 80, 100));
                    Gdiplus::SolidBrush br(col);
                    Gdiplus::GraphicsPath gp;
                    gp.AddArc(x, y, r * 2.0f, r * 2.0f, 180.0f, 90.0f);
                    gp.AddArc(x + bw - r * 2.0f, y, r * 2.0f, r * 2.0f, 270.0f, 90.0f);
                    gp.AddArc(x + bw - r * 2.0f, y + bh - r * 2.0f, r * 2.0f, r * 2.0f, 0.0f, 90.0f);
                    gp.AddArc(x, y + bh - r * 2.0f, r * 2.0f, r * 2.0f, 90.0f, 90.0f);
                    gp.CloseFigure();
                    g.FillPath(&br, &gp);
                } else {
                    d->thumbLen = 0;
                }
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (d) {
                if (d->dragging && d->target && d->thumbLen > 0) {
                    RECT rc{}; GetClientRect(hwnd, &rc);
                    int bar = d->isHorizontal ? SB_HORZ : SB_VERT;
                    SCROLLINFO si{sizeof(si), SIF_ALL};
                    if (GetScrollInfo(d->target, bar, &si)) {
                        int trackLen = d->isHorizontal ? rc.right : rc.bottom;
                        int range = (si.nMax - si.nMin) + 1;
                        int maxTop = std::max<int>(1, range - static_cast<int>(si.nPage));
                        int trackSpan = std::max<int>(1, (trackLen - 4) - d->thumbLen);
                        int cur = (d->isHorizontal ? GET_X_LPARAM(lp) : GET_Y_LPARAM(lp)) - d->dragOffset - 2;
                        int newPos = si.nMin + (std::clamp<int>(cur, 0, trackSpan) * maxTop) / trackSpan;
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
            if (d && d->target && d->thumbLen > 0) {
                int pos = d->isHorizontal ? GET_X_LPARAM(lp) : GET_Y_LPARAM(lp);
                if (pos >= d->thumbStart && pos <= d->thumbStart + d->thumbLen) {
                    d->dragging = true;
                    d->dragOffset = pos - d->thumbStart;
                    SetCapture(hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else {
                    RECT rc{}; GetClientRect(hwnd, &rc);
                    int bar = d->isHorizontal ? SB_HORZ : SB_VERT;
                    SCROLLINFO si{sizeof(si), SIF_ALL};
                    if (GetScrollInfo(d->target, bar, &si)) {
                        int trackLen = d->isHorizontal ? rc.right : rc.bottom;
                        int range = (si.nMax - si.nMin) + 1;
                        int maxTop = std::max<int>(1, range - static_cast<int>(si.nPage));
                        int trackSpan = std::max<int>(1, (trackLen - 4) - d->thumbLen);
                        int targetP = std::clamp<int>(pos - d->thumbLen / 2 - 2, 0, trackSpan);
                        ScrollTargetToPos(d, si.nMin + (targetP * maxTop) / trackSpan);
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
                if (d->isHorizontal) {
                    int delta = GET_WHEEL_DELTA_WPARAM(wp);
                    SCROLLINFO si{sizeof(si), SIF_ALL};
                    if (GetScrollInfo(d->target, SB_HORZ, &si)) {
                        ScrollTargetToPos(d, si.nPos + (delta > 0 ? -48 : 48));
                    }
                } else {
                    SendMessageW(d->target, WM_MOUSEWHEEL, wp, lp);
                }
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

void ClearInternalDragHighlights() {
    if (g_exp.dropHoverListRow >= 0 && g_exp.hwndList) {
        ListView_SetItemState(g_exp.hwndList, g_exp.dropHoverListRow, 0, LVIS_DROPHILITED);
        g_exp.dropHoverListRow = -1;
    }
    if (g_exp.dropHoverTreeItem && g_exp.hwndTree) {
        TreeView_SelectDropTarget(g_exp.hwndTree, nullptr);
        g_exp.dropHoverTreeItem = nullptr;
    }
}

void NavigateHistoryBackForward(bool forward) {
    if (!forward) {
        if (g_exp.historyIndex > 0) {
            --g_exp.historyIndex;
            LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false);
        }
    } else {
        if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) {
            ++g_exp.historyIndex;
            LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false);
        }
    }
}

LRESULT CALLBACK ListScrollSyncProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_XBUTTONUP) {
        WORD btn = GET_XBUTTON_WPARAM(wp);
        if (btn == XBUTTON1) { NavigateHistoryBackForward(false); return TRUE; }
        if (btn == XBUTTON2) { NavigateHistoryBackForward(true); return TRUE; }
    }
    if (msg == WM_MBUTTONUP) {
        LVHITTESTINFO ht{};
        ht.pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int row = ListView_HitTest(hwnd, &ht);
        if (row >= 0 && static_cast<size_t>(row) < g_exp.visibleIndices.size()) {
            const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(row)]];
            if (e.isDir) {
                std::wstring full = g_exp.currentPath;
                if (!full.empty() && full.back() != L'\\') full += L'\\';
                full += e.name;
                AddNewTab(full);
                return 0;
            }
        }
    }
    if (msg == WM_MOUSEMOVE && g_exp.internalDragging) {
        POINT scr{}; GetCursorPos(&scr);
        POINT lpPt = scr; ScreenToClient(g_exp.hwndList, &lpPt);
        POINT tpPt = scr; ScreenToClient(g_exp.hwndTree, &tpPt);
        RECT lr{}, tr{};
        GetClientRect(g_exp.hwndList, &lr);
        GetClientRect(g_exp.hwndTree, &tr);

        int newListRow = -1;
        HTREEITEM newTreeItem = nullptr;
        if (PtInRect(&lr, lpPt)) {
            LVHITTESTINFO ht{}; ht.pt = lpPt;
            int r = ListView_HitTest(g_exp.hwndList, &ht);
            if (r >= 0 && static_cast<size_t>(r) < g_exp.visibleIndices.size() &&
                g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(r)]].isDir) {
                newListRow = r;
            }
        } else if (PtInRect(&tr, tpPt)) {
            TVHITTESTINFO tvht{}; tvht.pt = tpPt;
            HTREEITEM hti = TreeView_HitTest(g_exp.hwndTree, &tvht);
            if (hti) {
                TVITEMW tvi{}; tvi.mask = TVIF_PARAM; tvi.hItem = hti;
                if (TreeView_GetItem(g_exp.hwndTree, &tvi) && tvi.lParam != 0) {
                    auto* p = reinterpret_cast<std::wstring*>(tvi.lParam);
                    if (p && !p->empty()) newTreeItem = hti;
                }
            }
        }

        if (newListRow != g_exp.dropHoverListRow) {
            if (g_exp.dropHoverListRow >= 0) ListView_SetItemState(g_exp.hwndList, g_exp.dropHoverListRow, 0, LVIS_DROPHILITED);
            g_exp.dropHoverListRow = newListRow;
            if (newListRow >= 0) ListView_SetItemState(g_exp.hwndList, newListRow, LVIS_DROPHILITED, LVIS_DROPHILITED);
        }
        if (newTreeItem != g_exp.dropHoverTreeItem) {
            g_exp.dropHoverTreeItem = newTreeItem;
            TreeView_SelectDropTarget(g_exp.hwndTree, newTreeItem);
        }
        SetCursor(LoadCursorW(nullptr, (newListRow >= 0 || newTreeItem) ? IDC_HAND : IDC_NO));
        return 0;
    }
    if (msg == WM_LBUTTONUP && g_exp.internalDragging) {
        int targetRow = g_exp.dropHoverListRow;
        HTREEITEM targetTree = g_exp.dropHoverTreeItem;
        auto paths = std::move(g_exp.dragPaths);
        g_exp.internalDragging = false;
        ClearInternalDragHighlights();
        ReleaseCapture();

        std::wstring destDir;
        if (targetRow >= 0 && static_cast<size_t>(targetRow) < g_exp.visibleIndices.size()) {
            const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(targetRow)]];
            if (e.isDir) {
                destDir = g_exp.currentPath;
                if (!destDir.empty() && destDir.back() != L'\\') destDir += L'\\';
                destDir += e.name;
            }
        } else if (targetTree) {
            TVITEMW tvi{}; tvi.mask = TVIF_PARAM; tvi.hItem = targetTree;
            if (TreeView_GetItem(g_exp.hwndTree, &tvi) && tvi.lParam != 0) {
                auto* p = reinterpret_cast<std::wstring*>(tvi.lParam);
                if (p && !p->empty()) destDir = *p;
            }
        }
        if (!destDir.empty() && !paths.empty()) {
            bool isCopy = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            TransferPathsToFolder(paths, destDir, !isCopy);
        }
        return 0;
    }
    if (msg == WM_CAPTURECHANGED && g_exp.internalDragging) {
        g_exp.internalDragging = false;
        g_exp.dragPaths.clear();
        ClearInternalDragHighlights();
        return 0;
    }

    LRESULT res = CallWindowProcW(g_exp.origListProc, hwnd, msg, wp, lp);
    if (msg == WM_VSCROLL || msg == WM_HSCROLL || msg == WM_MOUSEWHEEL || msg == WM_KEYDOWN || msg == WM_SIZE || msg == LVM_SCROLL || msg == LVM_SETITEMCOUNT || msg == LVM_SETCOLUMNWIDTH) {
        if (g_exp.hwndListScroll) InvalidateRect(g_exp.hwndListScroll, nullptr, FALSE);
        if (g_exp.hwndListHScroll) InvalidateRect(g_exp.hwndListHScroll, nullptr, FALSE);
    }
    if (msg == WM_NOTIFY && lp) {
        const auto* hdr = reinterpret_cast<const NMHDR*>(lp);
        if (hdr->code == HDN_ITEMCHANGEDW || hdr->code == HDN_ENDTRACKW) {
            if (g_exp.hwndMain) PostMessageW(g_exp.hwndMain, WM_EXP_SYNC_SCROLL, 0, 0);
        }
    }
    return res;
}

LRESULT CALLBACK TreeScrollSyncProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_XBUTTONUP) {
        WORD btn = GET_XBUTTON_WPARAM(wp);
        if (btn == XBUTTON1) { NavigateHistoryBackForward(false); return TRUE; }
        if (btn == XBUTTON2) { NavigateHistoryBackForward(true); return TRUE; }
    }
    if (msg == WM_MBUTTONUP) {
        TVHITTESTINFO ht{};
        ht.pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        HTREEITEM hti = TreeView_HitTest(hwnd, &ht);
        if (hti) {
            TVITEMW tvi{}; tvi.mask = TVIF_PARAM; tvi.hItem = hti;
            if (TreeView_GetItem(hwnd, &tvi) && tvi.lParam != 0) {
                auto* p = reinterpret_cast<std::wstring*>(tvi.lParam);
                if (p && !p->empty()) { AddNewTab(*p); return 0; }
            }
        }
    }
    LRESULT res = CallWindowProcW(g_exp.origTreeProc, hwnd, msg, wp, lp);
    if (msg == WM_VSCROLL || msg == WM_HSCROLL || msg == WM_MOUSEWHEEL || msg == WM_KEYDOWN || msg == WM_SIZE) {
        if (g_exp.hwndTreeScroll) InvalidateRect(g_exp.hwndTreeScroll, nullptr, FALSE);
        if (g_exp.hwndTreeHScroll) InvalidateRect(g_exp.hwndTreeHScroll, nullptr, FALSE);
    }
    return res;
}

void UpdateExplorerTooltips() {
    if (!g_exp.hwndTooltip || !g_exp.hwndMain) return;
    int cnt = static_cast<int>(SendMessageW(g_exp.hwndTooltip, TTM_GETTOOLCOUNT, 0, 0));
    for (int i = cnt - 1; i >= 0; --i) {
        TOOLINFOW ti{sizeof(ti)}; ti.hwnd = g_exp.hwndMain; ti.uId = static_cast<UINT_PTR>(i + 1);
        SendMessageW(g_exp.hwndTooltip, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
    for (size_t i = 0; i < g_exp.navBtns.size(); ++i) {
        if (!g_exp.navBtns[i].tip || !g_exp.navBtns[i].tip[0]) continue;
        TOOLINFOW ti{sizeof(ti)};
        ti.uFlags = TTF_SUBCLASS; ti.hwnd = g_exp.hwndMain; ti.uId = static_cast<UINT_PTR>(i + 1);
        ti.rect = g_exp.navBtns[i].rc; ti.lpszText = const_cast<wchar_t*>(g_exp.navBtns[i].tip);
        SendMessageW(g_exp.hwndTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
}

void LayoutControls(int width, int height) {
    if (width <= 0 || height <= 0) return;

    int tx = 6;
    int tabW = std::clamp<int>((width - 56) / std::max<int>(1, static_cast<int>(g_exp.tabs.size())), 96, 184);
    for (auto& t : g_exp.tabs) {
        t.rc = {tx, 3, tx + tabW, EXP_TAB_H};
        t.closeRc = {t.rc.right - 22, 6, t.rc.right - 4, EXP_TAB_H - 4};
        tx += tabW + 4;
    }

    g_exp.navBtns.clear();
    g_exp.navBtns.push_back(NavBtn{NavBtnId::NewTab, L"New Tab (Ctrl+T)", {tx, 4, tx + 26, EXP_TAB_H - 2}, true});

    int x = 6;
    auto addNav = [&](NavBtnId id, const wchar_t* tip, int bw) {
        g_exp.navBtns.push_back(NavBtn{id, tip, {x, EXP_BAR_Y, x + bw, EXP_BAR_Y + EXP_BAR_H}, true});
        x += bw + 4;
    };
    addNav(NavBtnId::Back, L"Back (Alt+Left)", 30);
    addNav(NavBtnId::Forward, L"Forward (Alt+Right)", 30);
    addNav(NavBtnId::Up, L"Up One Level (Alt+Up)", 30);
    addNav(NavBtnId::Refresh, L"Refresh (F5)", 30);
    x += 4;

    const int iconBtnW = 30;
    int rightTotalW = 5 * iconBtnW + 4 * 4;
    int rx = std::max<int>(x + 180, width - rightTotalW - 6);
    auto addRight = [&](NavBtnId id, const wchar_t* tip) {
        g_exp.navBtns.push_back(NavBtn{id, tip, {rx, EXP_BAR_Y, rx + iconBtnW, EXP_BAR_Y + EXP_BAR_H}, true});
        rx += iconBtnW + 4;
    };
    addRight(NavBtnId::NewFolder, L"New Folder (Ctrl+Shift+N)");
    addRight(NavBtnId::Terminal, L"Open Command Prompt");
    addRight(NavBtnId::PowerShell, L"Open PowerShell (Ctrl+Shift+P)");
    addRight(NavBtnId::Hidden, g_exp.showHidden ? L"Hide Hidden Files (Ctrl+H)" : L"Show Hidden Files (Ctrl+H)");
    addRight(NavBtnId::ViewMode, g_exp.thumbView ? L"Switch to Details View" : L"Switch to Thumbnail View");

    int avail = std::max<int>(160, (width - rightTotalW - 14) - x);
    int searchW = std::clamp<int>(avail / 4, 110, 195);
    int addressW = std::max<int>(110, avail - searchW - 8);

    g_exp.addrFrameRc = {x, EXP_BAR_Y, x + addressW, EXP_BAR_Y + EXP_BAR_H};
    g_exp.searchFrameRc = {x + addressW + 8, EXP_BAR_Y, x + addressW + 8 + searchW, EXP_BAR_Y + EXP_BAR_H};

    MoveWindow(g_exp.hwndAddress, g_exp.addrFrameRc.left + 3, g_exp.addrFrameRc.top + 6, std::max<int>(20, addressW - 6), EXP_BAR_H - 11, TRUE);
    ShowWindow(g_exp.hwndAddress, g_exp.editingAddress ? SW_SHOW : SW_HIDE);
    RebuildBreadcrumbs();
    MoveWindow(g_exp.hwndSearch, g_exp.searchFrameRc.left + 3, g_exp.searchFrameRc.top + 6, std::max<int>(20, searchW - 6), EXP_BAR_H - 11, TRUE);

    int contentH = std::max<int>(50, height - EXP_CONTENT_Y - EXP_STATUS_H - 4);
    int splitX = std::clamp<int>(g_exp.splitterX, 140, std::max<int>(140, width - 220));
    g_exp.splitterX = splitX;

    const int thinV = 10;
    const int thinH = 10;
    int treeInnerW = std::max<int>(40, splitX - 5);
    int listInnerW = std::max<int>(80, width - splitX - 10);

    int treeHostW = std::max<int>(20, treeInnerW - thinV);
    int listHostW = std::max<int>(40, listInnerW - thinV);
    int paneHostH = std::max<int>(24, contentH - thinH);

    MoveWindow(g_exp.hwndTreeHost, 5, EXP_CONTENT_Y, treeHostW, paneHostH, TRUE);
    MoveWindow(g_exp.hwndTreeScroll, 5 + treeHostW, EXP_CONTENT_Y, thinV, paneHostH, TRUE);
    MoveWindow(g_exp.hwndTreeHScroll, 5, EXP_CONTENT_Y + paneHostH, treeHostW, thinH, TRUE);

    MoveWindow(g_exp.hwndListHost, splitX + 5, EXP_CONTENT_Y, listHostW, paneHostH, TRUE);
    MoveWindow(g_exp.hwndListScroll, splitX + 5 + listHostW, EXP_CONTENT_Y, thinV, paneHostH, TRUE);
    MoveWindow(g_exp.hwndListHScroll, splitX + 5, EXP_CONTENT_Y + paneHostH, listHostW, thinH, TRUE);
    if (g_exp.hwndThisPc) {
        MoveWindow(g_exp.hwndThisPc, splitX + 5, EXP_CONTENT_Y, listInnerW, contentH, TRUE);
    }

    if (g_exp.hwndList) {
        int c1 = ListView_GetColumnWidth(g_exp.hwndList, 1);
        int c2 = ListView_GetColumnWidth(g_exp.hwndList, 2);
        int c3 = ListView_GetColumnWidth(g_exp.hwndList, 3);
        int nameW = std::max<int>(150, listHostW - c1 - c2 - c3 - 4);
        ListView_SetColumnWidth(g_exp.hwndList, 0, nameW);
    }

    SyncThinScrollbars();
    UpdateNavStates();
    UpdateExplorerTooltips();
}

void FreeExplorerChromeBuffer() {
    if (g_exp.chromeBufDC) {
        if (g_exp.chromeBufOld) SelectObject(g_exp.chromeBufDC, g_exp.chromeBufOld);
        DeleteDC(g_exp.chromeBufDC);
        g_exp.chromeBufDC = nullptr;
        g_exp.chromeBufOld = nullptr;
    }
    if (g_exp.chromeBufBmp) { DeleteObject(g_exp.chromeBufBmp); g_exp.chromeBufBmp = nullptr; }
    g_exp.chromeBufW = g_exp.chromeBufH = 0;
}

void PaintExplorerChrome(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_exp.chromeBufDC || g_exp.chromeBufW != w || g_exp.chromeBufH != h) {
        FreeExplorerChromeBuffer();
        g_exp.chromeBufDC = CreateCompatibleDC(hdc);
        g_exp.chromeBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_exp.chromeBufOld = SelectObject(g_exp.chromeBufDC, g_exp.chromeBufBmp);
        g_exp.chromeBufW = w;
        g_exp.chromeBufH = h;
    }
    HDC mem = g_exp.chromeBufDC;

    if (g_exp.hBgBrush) FillRect(mem, &rc, g_exp.hBgBrush);

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_exp.hSmallFont);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_exp.tabs.size(); ++i) {
            const auto& t = g_exp.tabs[i];
            bool active = (static_cast<int>(i) == g_exp.activeTab);
            bool hov = (static_cast<int>(i) == g_exp.hoverTab);
            HBRUSH tb = active ? g_exp.hEditBrush : (hov ? g_exp.hHoverBrush : g_exp.hBgBrush);
            HPEN tp = active ? g_exp.hBorderPen : g_exp.hBgPen;
            if (tb && tp) {
                HGDIOBJ ob = SelectObject(mem, tb), op = SelectObject(mem, tp);
                RoundRect(mem, t.rc.left, t.rc.top, t.rc.right, t.rc.bottom, 6, 6);
                SelectObject(mem, ob); SelectObject(mem, op);
            }

            if (active && g_exp.hAccentBrush) {
                RECT line{t.rc.left + 8, t.rc.bottom - 2, t.rc.right - 8, t.rc.bottom};
                FillRect(mem, &line, g_exp.hAccentBrush);
            }

            SetTextColor(mem, active ? COL_TEXT : COL_MUTED);
            RECT txtRc{t.rc.left + 8, t.rc.top, t.closeRc.left - 2, t.rc.bottom};
            DrawTextW(mem, t.label.c_str(), -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            if (g_exp.tabs.size() > 1) {
                float xcx = (t.closeRc.left + t.closeRc.right) * 0.5f;
                float xcy = (t.closeRc.top + t.closeRc.bottom) * 0.5f;
                Gdiplus::Pen xp(active ? Gdiplus::Color(255, 196, 210, 226) : Gdiplus::Color(255, 132, 146, 166), 1.4f);
                xp.SetStartCap(Gdiplus::LineCapRound); xp.SetEndCap(Gdiplus::LineCapRound);
                g.DrawLine(&xp, xcx - 3.0f, xcy - 3.0f, xcx + 3.0f, xcy + 3.0f);
                g.DrawLine(&xp, xcx + 3.0f, xcy - 3.0f, xcx - 3.0f, xcy + 3.0f);
            }
        }

        for (size_t i = 0; i < g_exp.navBtns.size(); ++i) {
            const auto& b = g_exp.navBtns[i];
            bool hov = (static_cast<int>(i) == g_exp.hoverNav) && b.enabled;
            bool activeToggle = (b.id == NavBtnId::Hidden && g_exp.showHidden) || (b.id == NavBtnId::ViewMode && g_exp.thumbView);
            HBRUSH br = hov ? g_exp.hHoverBrush : (activeToggle ? g_exp.hToggleBrush : g_exp.hEditBrush);
            HPEN pen = activeToggle ? g_exp.hAccentPen : (hov ? g_exp.hHoverPen : g_exp.hBorderPen);
            if (br && pen) {
                HGDIOBJ ob = SelectObject(mem, br), op = SelectObject(mem, pen);
                RoundRect(mem, b.rc.left, b.rc.top, b.rc.right, b.rc.bottom, 6, 6);
                SelectObject(mem, ob); SelectObject(mem, op);
            }

            float cx = (b.rc.left + b.rc.right) * 0.5f;
            float cy = (b.rc.top + b.rc.bottom) * 0.5f;
            Gdiplus::Color col = b.enabled ? (hov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 224, 236, 248))
                                           : Gdiplus::Color(255, 92, 102, 118);
            Gdiplus::Pen gp(col, 1.65f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);

            switch (b.id) {
                case NavBtnId::NewTab:
                    g.DrawLine(&gp, cx - 4.2f, cy, cx + 4.2f, cy);
                    g.DrawLine(&gp, cx, cy - 4.2f, cx, cy + 4.2f);
                    break;
                case NavBtnId::Back: {
                    Gdiplus::PointF pts[3] = {{cx + 2.5f, cy - 4.5f}, {cx - 2.5f, cy}, {cx + 2.5f, cy + 4.5f}};
                    g.DrawLines(&gp, pts, 3);
                    break;
                }
                case NavBtnId::Forward: {
                    Gdiplus::PointF pts[3] = {{cx - 2.5f, cy - 4.5f}, {cx + 2.5f, cy}, {cx - 2.5f, cy + 4.5f}};
                    g.DrawLines(&gp, pts, 3);
                    break;
                }
                case NavBtnId::Up: {
                    Gdiplus::PointF pts[3] = {{cx - 4.5f, cy + 1.2f}, {cx, cy - 3.6f}, {cx + 4.5f, cy + 1.2f}};
                    g.DrawLines(&gp, pts, 3);
                    g.DrawLine(&gp, cx, cy - 3.0f, cx, cy + 4.8f);
                    break;
                }
                case NavBtnId::Refresh: {
                    g.DrawArc(&gp, cx - 5.0f, cy - 5.0f, 10.0f, 10.0f, 35.0f, 285.0f);
                    Gdiplus::PointF head[3] = {{cx + 1.5f, cy - 5.4f}, {cx + 4.8f, cy - 2.5f}, {cx + 1.3f, cy - 1.5f}};
                    g.DrawLines(&gp, head, 3);
                    break;
                }
                case NavBtnId::NewFolder: {
                    Gdiplus::Pen fp(hov ? Gdiplus::Color(255, 255, 218, 102) : Gdiplus::Color(255, 238, 194, 72), 1.55f);
                    fp.SetStartCap(Gdiplus::LineCapRound); fp.SetEndCap(Gdiplus::LineCapRound); fp.SetLineJoin(Gdiplus::LineJoinRound);
                    g.DrawRectangle(&fp, cx - 6.2f, cy - 3.0f, 12.4f, 8.6f);
                    g.DrawLine(&fp, cx - 6.2f, cy - 3.0f, cx - 4.8f, cy - 5.4f);
                    g.DrawLine(&fp, cx - 4.8f, cy - 5.4f, cx - 0.6f, cy - 5.4f);
                    g.DrawLine(&fp, cx - 0.6f, cy - 5.4f, cx + 0.8f, cy - 3.0f);
                    g.DrawLine(&fp, cx - 2.4f, cy + 1.3f, cx + 2.4f, cy + 1.3f);
                    g.DrawLine(&fp, cx, cy - 1.1f, cx, cy + 3.7f);
                    break;
                }
                case NavBtnId::Terminal: {
                    g.DrawRectangle(&gp, cx - 6.4f, cy - 4.8f, 12.8f, 9.6f);
                    Gdiplus::PointF ch[3] = {{cx - 3.8f, cy - 2.2f}, {cx - 1.2f, cy}, {cx - 3.8f, cy + 2.2f}};
                    g.DrawLines(&gp, ch, 3);
                    g.DrawLine(&gp, cx + 0.6f, cy + 2.2f, cx + 4.0f, cy + 2.2f);
                    break;
                }
                case NavBtnId::PowerShell: {
                    Gdiplus::Pen psPen(hov ? Gdiplus::Color(255, 102, 198, 255) : Gdiplus::Color(255, 76, 162, 245), 1.65f);
                    psPen.SetStartCap(Gdiplus::LineCapRound); psPen.SetEndCap(Gdiplus::LineCapRound); psPen.SetLineJoin(Gdiplus::LineJoinRound);
                    g.DrawRectangle(&psPen, cx - 6.4f, cy - 4.8f, 12.8f, 9.6f);
                    Gdiplus::PointF ch[3] = {{cx - 3.6f, cy - 2.2f}, {cx - 0.8f, cy}, {cx - 3.6f, cy + 2.2f}};
                    g.DrawLines(&psPen, ch, 3);
                    g.DrawLine(&psPen, cx + 0.8f, cy + 2.2f, cx + 4.2f, cy + 2.2f);
                    break;
                }
                case NavBtnId::Hidden: {
                    Gdiplus::Color ec = g_exp.showHidden ? Gdiplus::Color(255, 0, 198, 248) : col;
                    Gdiplus::Pen ep(ec, 1.55f);
                    ep.SetStartCap(Gdiplus::LineCapRound); ep.SetEndCap(Gdiplus::LineCapRound);
                    g.DrawArc(&ep, cx - 6.6f, cy - 4.6f, 13.2f, 9.2f, 195.0f, 150.0f);
                    g.DrawArc(&ep, cx - 6.6f, cy - 4.6f, 13.2f, 9.2f, 15.0f, 150.0f);
                    g.DrawEllipse(&ep, cx - 2.0f, cy - 2.0f, 4.0f, 4.0f);
                    if (!g_exp.showHidden) {
                        g.DrawLine(&ep, cx - 5.2f, cy + 4.6f, cx + 5.2f, cy - 4.6f);
                    }
                    break;
                }
                case NavBtnId::ViewMode: {
                    Gdiplus::Pen vp(g_exp.thumbView ? Gdiplus::Color(255, 0, 198, 248) : col, 1.5f);
                    vp.SetStartCap(Gdiplus::LineCapRound); vp.SetEndCap(Gdiplus::LineCapRound);
                    if (g_exp.thumbView) {
                        g.DrawLine(&vp, cx - 5.4f, cy - 3.6f, cx + 5.4f, cy - 3.6f);
                        g.DrawLine(&vp, cx - 5.4f, cy, cx + 5.4f, cy);
                        g.DrawLine(&vp, cx - 5.4f, cy + 3.6f, cx + 5.4f, cy + 3.6f);
                    } else {
                        g.DrawRectangle(&vp, cx - 5.2f, cy - 5.2f, 4.2f, 4.2f);
                        g.DrawRectangle(&vp, cx + 1.0f, cy - 5.2f, 4.2f, 4.2f);
                        g.DrawRectangle(&vp, cx - 5.2f, cy + 1.0f, 4.2f, 4.2f);
                        g.DrawRectangle(&vp, cx + 1.0f, cy + 1.0f, 4.2f, 4.2f);
                    }
                    break;
                }
            }
        }
    }

    HGDIOBJ ob2 = g_exp.hEditBrush ? SelectObject(mem, g_exp.hEditBrush) : nullptr;
    HGDIOBJ op2 = g_exp.hBorderPen ? SelectObject(mem, g_exp.hBorderPen) : nullptr;
    if (g_exp.addrFrameRc.right > g_exp.addrFrameRc.left) {
        RoundRect(mem, g_exp.addrFrameRc.left, g_exp.addrFrameRc.top, g_exp.addrFrameRc.right, g_exp.addrFrameRc.bottom, 6, 6);
        if (!g_exp.editingAddress && !g_exp.crumbs.empty()) {
            Gdiplus::Graphics gb(mem);
            gb.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            for (size_t ci = 0; ci < g_exp.crumbs.size(); ++ci) {
                const auto& c = g_exp.crumbs[ci];
                bool cHov = (static_cast<int>(ci) == g_exp.hoverCrumb);
                if (cHov) {
                    Gdiplus::SolidBrush cBr(Gdiplus::Color(255, 42, 52, 70));
                    gb.FillRectangle(&cBr, static_cast<INT>(c.rc.left), static_cast<INT>(c.rc.top),
                                     static_cast<INT>(c.rc.right - c.rc.left), static_cast<INT>(c.rc.bottom - c.rc.top));
                }
                SetTextColor(mem, (ci + 1 == g_exp.crumbs.size() || cHov) ? COL_TEXT : COL_MUTED);
                RECT tr = c.rc;
                DrawTextW(mem, c.label.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                if (ci + 1 < g_exp.crumbs.size()) {
                    float sx = static_cast<float>(c.rc.right + 6);
                    float sy = (c.rc.top + c.rc.bottom) * 0.5f;
                    Gdiplus::Pen sp(Gdiplus::Color(255, 112, 126, 148), 1.3f);
                    sp.SetStartCap(Gdiplus::LineCapRound); sp.SetEndCap(Gdiplus::LineCapRound);
                    Gdiplus::PointF chev[3] = {{sx - 1.8f, sy - 3.0f}, {sx + 1.4f, sy}, {sx - 1.8f, sy + 3.0f}};
                    gb.DrawLines(&sp, chev, 3);
                }
            }
        }
    }
    if (g_exp.searchFrameRc.right > g_exp.searchFrameRc.left) {
        RoundRect(mem, g_exp.searchFrameRc.left, g_exp.searchFrameRc.top, g_exp.searchFrameRc.right, g_exp.searchFrameRc.bottom, 6, 6);
    }
    SelectObject(mem, GetStockObject(NULL_BRUSH));

    int contentH = std::max<int>(50, h - EXP_CONTENT_Y - EXP_STATUS_H - 4);
    int paneBottom = EXP_CONTENT_Y + contentH;

    RECT treeCorner{g_exp.splitterX - 10, paneBottom - 10, g_exp.splitterX, paneBottom};
    if (g_exp.hEditBrush) FillRect(mem, &treeCorner, g_exp.hEditBrush);

    RECT listCorner{w - 15, paneBottom - 10, w - 5, paneBottom};
    if (g_exp.hBgBrush) FillRect(mem, &listCorner, g_exp.hBgBrush);

    Rectangle(mem, 4, EXP_CONTENT_Y - 1, g_exp.splitterX + 1, paneBottom + 1);
    Rectangle(mem, g_exp.splitterX + 4, EXP_CONTENT_Y - 1, w - 4, paneBottom + 1);

    RECT stRc{0, h - EXP_STATUS_H, w, h};
    if (g_exp.hEditBrush) FillRect(mem, &stRc, g_exp.hEditBrush);
    MoveToEx(mem, 0, h - EXP_STATUS_H, nullptr);
    LineTo(mem, w, h - EXP_STATUS_H);

    SetTextColor(mem, COL_MUTED);
    int s0End = std::min<int>(160, w / 3);
    int s1End = std::min<int>(360, (w * 2) / 3);
    RECT s0{10, h - EXP_STATUS_H + 1, s0End, h};
    RECT s1{s0End + 10, h - EXP_STATUS_H + 1, s1End, h};
    RECT s2{s1End + 10, h - EXP_STATUS_H + 1, w - 10, h};
    DrawTextW(mem, g_exp.statusLeft.c_str(), -1, &s0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    DrawTextW(mem, g_exp.statusMid.c_str(), -1, &s1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    DrawTextW(mem, g_exp.statusRight.c_str(), -1, &s2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    if (ob2) SelectObject(mem, ob2);
    if (op2) SelectObject(mem, op2);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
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
        SetAddressEditMode(false);
        SetFocus(g_exp.hwndList);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetAddressEditMode(false); SetFocus(g_exp.hwndList); return 0; }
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

                HPEN sepPen = CreatePen(PS_SOLID, 1, COL_BORDER);
                HGDIOBJ osp = SelectObject(mem, sepPen);
                if (!g_expCtx.quickBtns.empty()) { MoveToEx(mem, 8, 40, nullptr); LineTo(mem, w - 8, 40); }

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
                        Gdiplus::SolidBrush hb(Gdiplus::Color(255, 38, 48, 66));
                        Gdiplus::GraphicsPath hp;
                        float rx = static_cast<float>(r.rc.left), ry = static_cast<float>(r.rc.top);
                        float rw = static_cast<float>(r.rc.right - r.rc.left), rh = static_cast<float>(r.rc.bottom - r.rc.top);
                        hp.AddArc(rx, ry, 10.0f, 10.0f, 180.0f, 90.0f);
                        hp.AddArc(rx + rw - 10.0f, ry, 10.0f, 10.0f, 270.0f, 90.0f);
                        hp.AddArc(rx + rw - 10.0f, ry + rh - 10.0f, 10.0f, 10.0f, 0.0f, 90.0f);
                        hp.AddArc(rx, ry + rh - 10.0f, 10.0f, 10.0f, 90.0f, 90.0f);
                        hp.CloseFigure();
                        g.FillPath(&hb, &hp);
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

void ShowTreeContextMenu(POINT screenPt, const std::wstring& nodePath) {
    CloseExplorerContextMenu();
    g_exp.ctxTreePath = nodePath;

    const int menuW = 208;
    int y = 6;
    auto addRow = [&](int id, CtxIconKind ic, const std::wstring& lbl) {
        g_expCtx.rows.push_back(CtxRow{id, ic, lbl, L"", {6, y, menuW - 6, y + 23}});
        y += 24;
    };
    auto addSep = [&]() {
        g_expCtx.rows.push_back(CtxRow{0, CtxIconKind::Open, L"", L"", {8, y, menuW - 8, y + 5}});
        y += 6;
    };

    if (nodePath == L"::THISPC::") {
        addRow(IDM_PC_MANAGE,       CtxIconKind::Properties, L"Manage");
        addRow(IDM_PC_DEVMGMT,      CtxIconKind::FolderSize, L"Device Manager");
        addRow(IDM_PC_DISKMGMT,     CtxIconKind::Archive,    L"Disk Management");
        addSep();
        addRow(IDM_PC_MAP_DRIVE,    CtxIconKind::NewFolder,  L"Map Network Drive...");
        addRow(IDM_PC_UNMAP_DRIVE,  CtxIconKind::Delete,     L"Disconnect Network Drive...");
        addSep();
        addRow(IDM_PC_REFRESH_TREE, CtxIconKind::Open,       L"Refresh Drives");
        addRow(IDM_PC_SYSPROPS,     CtxIconKind::Properties, L"Properties (System)");
    } else if (!nodePath.empty() && nodePath.rfind(L"::", 0) != 0) {
        addRow(IDM_TREE_OPEN,       CtxIconKind::Open,       L"Open");
        addRow(IDM_TREE_NEW_TAB,    CtxIconKind::NewFolder,  L"Open in New Tab");
        addSep();
        addRow(IDM_TREE_TERMINAL,   CtxIconKind::Terminal,   L"Open in Terminal");
        addRow(IDM_TREE_POWERSHELL, CtxIconKind::PowerShell, L"Open in PowerShell");
        addSep();
        addRow(IDM_TREE_COPY_PATH,  CtxIconKind::CopyPath,   L"Copy Path");
        addRow(IDM_TREE_PROPERTIES, CtxIconKind::Properties, L"Properties");
    } else {
        addRow(IDM_PC_REFRESH_TREE, CtxIconKind::Open,       L"Refresh Sidebar");
    }

    int menuH = y + 6;
    HMONITOR hMon = MonitorFromPoint(screenPt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    int x = screenPt.x, topY = screenPt.y;
    if (GetMonitorInfoW(hMon, &mi)) {
        if (x + menuW > mi.rcWork.right) x = mi.rcWork.right - menuW;
        if (topY + menuH > mi.rcWork.bottom) topY = mi.rcWork.bottom - menuH;
        x = std::max<int>(static_cast<int>(mi.rcWork.left), x);
        topY = std::max<int>(static_cast<int>(mi.rcWork.top), topY);
    }

    static bool regTreeCtx = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regTreeCtx) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ExplorerCtxMenuProc; wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ExplorerBaiCtxMenu";
        RegisterClassExW(&wc);
        regTreeCtx = true;
    }

    g_expCtx.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ExplorerBaiCtxMenu", L"",
        WS_POPUP | WS_VISIBLE, x, topY, menuW, menuH, g_exp.hwndMain, nullptr, hInst, nullptr);
    if (g_expCtx.hwnd) {
        ApplyDarkModeToWindow(g_expCtx.hwnd);
        DWORD corner = 2; DwmSetWindowAttribute(g_expCtx.hwnd, 33, &corner, sizeof(corner));
        SetForegroundWindow(g_expCtx.hwnd);
        SetFocus(g_expCtx.hwnd);
    }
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

    const int menuW = 208;
    const int btnW = (menuW - 16 - 16) / 5;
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

    int y = 43;
    auto addRow = [&](int id, CtxIconKind ic, const std::wstring& lbl, const std::wstring& sc = L"") {
        g_expCtx.rows.push_back(CtxRow{id, ic, lbl, sc, {6, y, menuW - 6, y + 23}});
        y += 24;
    };
    auto addSep = [&]() {
        g_expCtx.rows.push_back(CtxRow{0, CtxIconKind::Open, L"", L"", {8, y, menuW - 8, y + 5}});
        y += 6;
    };

    if (!selPaths.empty()) {
        bool isSingleImg = (selPaths.size() == 1 && fs::is_regular_file(selPaths.front()) &&
                            IsPreviewableImageExt(ToLower(fs::path(selPaths.front()).extension().wstring())));
        addRow(IDM_FILE_OPEN, CtxIconKind::Open, isSingleImg ? L"View Image" : L"Open", L"Enter");
        if (isSingleImg) addRow(IDM_FILE_OPEN_EXTERNAL, CtxIconKind::Open, L"Open Externally");
    }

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
    addRow(IDM_FILE_NEW_TXT, CtxIconKind::Rename, L"New Text (.txt)");
    addRow(IDM_FILE_NEW_BAT, CtxIconKind::Terminal, L"New Batch (.bat)");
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
                g_exp.splitterX = std::clamp<int>(GetPrivateProfileIntW(L"ExplorerBai", L"SplitterX", 220, ini.c_str()), 140, 480);
            }
            ApplyDarkModeToWindow(hwnd);
            g_exp.hBgBrush = CreateSolidBrush(COL_BG);
            g_exp.hEditBrush = CreateSolidBrush(COL_SURFACE);
            g_exp.hHoverBrush = CreateSolidBrush(COL_SURFACE_HOVER);
            g_exp.hAccentBrush = CreateSolidBrush(COL_ACCENT);
            g_exp.hToggleBrush = CreateSolidBrush(RGB(26, 48, 66));
            g_exp.hBorderPen = CreatePen(PS_SOLID, 1, COL_BORDER);
            g_exp.hBgPen = CreatePen(PS_SOLID, 1, COL_BG);
            g_exp.hHoverPen = CreatePen(PS_SOLID, 1, RGB(68, 84, 108));
            g_exp.hAccentPen = CreatePen(PS_SOLID, 1, COL_ACCENT);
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

            g_exp.hwndAddress = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, ToMenuId(ID_EDIT_ADDRESS), hInst, nullptr);
            SendMessageW(g_exp.hwndAddress, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(6, 6));
            SHAutoComplete(g_exp.hwndAddress, SHACF_FILESYS_DIRS);
            g_exp.hwndSearch = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd, ToMenuId(ID_EDIT_SEARCH), hInst, nullptr);
            SendMessageW(g_exp.hwndSearch, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(6, 6));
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

            g_exp.hwndTooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, hInst, nullptr);
            if (g_exp.hwndTooltip) SetWindowPos(g_exp.hwndTooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

            g_treeScrollData = ThinScrollData{g_exp.hwndTree, false, false, false, false, 0, 0, 0};
            g_exp.hwndTreeScroll = CreateWindowExW(0, L"ExplorerBaiThinScroll", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, hInst, &g_treeScrollData);
            g_treeHScrollData = ThinScrollData{g_exp.hwndTree, false, true, false, false, 0, 0, 0};
            g_exp.hwndTreeHScroll = CreateWindowExW(0, L"ExplorerBaiThinScroll", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, hInst, &g_treeHScrollData);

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

            g_listScrollData = ThinScrollData{g_exp.hwndList, true, false, false, false, 0, 0, 0};
            g_exp.hwndListScroll = CreateWindowExW(0, L"ExplorerBaiThinScroll", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, hInst, &g_listScrollData);
            g_listHScrollData = ThinScrollData{g_exp.hwndList, true, true, false, false, 0, 0, 0};
            g_exp.hwndListHScroll = CreateWindowExW(0, L"ExplorerBaiThinScroll", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd, nullptr, hInst, &g_listHScrollData);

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
                startDir = L"::THISPC::";
            }
            g_exp.tabs.clear();
            g_exp.cutPaths.clear();
            g_exp.undoStack.clear();
            g_exp.dragPaths.clear();
            g_exp.internalDragging = false; g_exp.activeTab = 0;
            AddNewTab(startDir);
            return 0;
        }

        case WM_EXP_REFRESH_AFTER_OP: LoadDirectory(g_exp.currentPath, false); return 0;
        case WM_EXP_SYNC_SCROLL: SyncThinScrollbars(); return 0;
        case WM_EXP_DIR_LOADED: CompleteAsyncDirectoryLoad(reinterpret_cast<AsyncDirPayload*>(lp)); return 0;
        case WM_EXP_WATCH_NOTIFY: SetTimer(hwnd, TIMER_EXP_WATCH_DEBOUNCE, 260, nullptr); return 0;
        case WM_TIMER:
            if (wp == TIMER_EXP_WATCH_DEBOUNCE) {
                KillTimer(hwnd, TIMER_EXP_WATCH_DEBOUNCE);
                if (!g_exp.dirLoading && !g_exp.currentPath.empty()) LoadDirectory(g_exp.currentPath, false);
                return 0;
            }
            break;
        case WM_DPICHANGED: {
            const auto* sug = reinterpret_cast<const RECT*>(lp);
            if (sug) SetWindowPos(hwnd, nullptr, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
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
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) {
                FreeExplorerChromeBuffer();
                FreeThisPcBuffer();
                if (g_exp.hThumbImageList) { ImageList_Destroy(g_exp.hThumbImageList); g_exp.hThumbImageList = nullptr; g_exp.thumbIndexMap.clear(); }
                TrimProcessWorkingSet();
                return 0;
            }
            LayoutControls(LOWORD(lp), HIWORD(lp)); InvalidateRect(hwnd, nullptr, FALSE); return 0;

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
            int nt = -1, nn = -1, nc = -1;
            for (size_t i = 0; i < g_exp.tabs.size(); ++i) if (PtInRect(&g_exp.tabs[i].rc, pt)) { nt = static_cast<int>(i); break; }
            for (size_t i = 0; i < g_exp.navBtns.size(); ++i) if (PtInRect(&g_exp.navBtns[i].rc, pt)) { nn = static_cast<int>(i); break; }
            if (!g_exp.editingAddress) {
                for (size_t i = 0; i < g_exp.crumbs.size(); ++i) if (PtInRect(&g_exp.crumbs[i].rc, pt)) { nc = static_cast<int>(i); break; }
            }
            if (nt != g_exp.hoverTab || nn != g_exp.hoverNav || nc != g_exp.hoverCrumb) {
                g_exp.hoverTab = nt; g_exp.hoverNav = nn; g_exp.hoverCrumb = nc;
                RECT topBar{}; GetClientRect(hwnd, &topBar); topBar.bottom = EXP_CONTENT_Y;
                InvalidateRect(hwnd, &topBar, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (g_exp.hoverTab != -1 || g_exp.hoverNav != -1 || g_exp.hoverCrumb != -1) {
                g_exp.hoverTab = -1; g_exp.hoverNav = -1; g_exp.hoverCrumb = -1;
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
                        case NavBtnId::NewTab: AddNewTab(g_exp.currentPath.empty() ? L"::THISPC::" : g_exp.currentPath); break;
                        case NavBtnId::Back: if (g_exp.historyIndex > 0) { --g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } break;
                        case NavBtnId::Forward: if (g_exp.historyIndex >= 0 && static_cast<size_t>(g_exp.historyIndex + 1) < g_exp.history.size()) { ++g_exp.historyIndex; LoadDirectory(g_exp.history[static_cast<size_t>(g_exp.historyIndex)], false); } break;
                        case NavBtnId::Up: { fs::path p(g_exp.currentPath); if (p.has_parent_path() && p.parent_path() != p) LoadDirectory(p.parent_path().wstring(), true); } break;
                        case NavBtnId::Refresh: LoadDirectory(g_exp.currentPath, false); break;
                        case NavBtnId::NewFolder: if (!g_exp.inThisPcView) CreateNewFolder(); break;
                        case NavBtnId::Terminal: {
                            std::wstring dir = g_exp.inThisPcView ? L"C:\\" : g_exp.currentPath;
                            if (g_exp.inThisPcView) {
                                PWSTR prof = nullptr;
                                if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &prof)) && prof) { dir = prof; CoTaskMemFree(prof); }
                            }
                            LaunchExplorerAsync(L"cmd.exe", L"", dir);
                            break;
                        }
                        case NavBtnId::PowerShell: {
                            std::wstring dir = g_exp.inThisPcView ? L"C:\\" : g_exp.currentPath;
                            if (g_exp.inThisPcView) {
                                PWSTR prof = nullptr;
                                if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &prof)) && prof) { dir = prof; CoTaskMemFree(prof); }
                            }
                            std::wstring args = L"-NoExit -Command \"Set-Location -LiteralPath '" + dir + L"'\"";
                            LaunchExplorerAsync(L"powershell.exe", args, dir);
                            break;
                        }
                        case NavBtnId::Hidden: {
                            g_exp.showHidden = !g_exp.showHidden;
                            RECT rc{}; GetClientRect(hwnd, &rc); LayoutControls(rc.right, rc.bottom);
                            LoadDirectory(g_exp.currentPath, false);
                            break;
                        }
                        case NavBtnId::ViewMode:
                            ApplyViewMode(!g_exp.thumbView);
                            break;
                    }
                    return 0;
                }
            }
            if (!g_exp.editingAddress && PtInRect(&g_exp.addrFrameRc, pt)) {
                for (const auto& c : g_exp.crumbs) {
                    if (PtInRect(&c.rc, pt)) { LoadDirectory(c.fullPath, true); return 0; }
                }
                SetAddressEditMode(true);
                return 0;
            }
            break;
        }

        case WM_LBUTTONUP:
            if (g_exp.draggingSplitter) { g_exp.draggingSplitter = false; ReleaseCapture(); return 0; }
            break;
        case WM_MBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g_exp.tabs.size() > 1) {
                for (size_t i = 0; i < g_exp.tabs.size(); ++i) {
                    if (PtInRect(&g_exp.tabs[i].rc, pt)) { CloseTabAt(static_cast<int>(i)); return 0; }
                }
            }
            return 0;
        }
        case WM_XBUTTONUP: {
            WORD btn = GET_XBUTTON_WPARAM(wp);
            if (btn == XBUTTON1) { NavigateHistoryBackForward(false); return TRUE; }
            if (btn == XBUTTON2) { NavigateHistoryBackForward(true); return TRUE; }
            break;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_EDIT_ADDRESS && HIWORD(wp) == EN_KILLFOCUS) {
                SetAddressEditMode(false);
                return 0;
            }
            if (id == ID_EDIT_SEARCH && HIWORD(wp) == EN_CHANGE) {
                int len = GetWindowTextLengthW(g_exp.hwndSearch);
                g_exp.searchFilter.resize(static_cast<size_t>(len));
                if (len > 0) GetWindowTextW(g_exp.hwndSearch, g_exp.searchFilter.data(), len + 1);
                ApplyFilterAndSort();
                return 0;
            }
            switch (id) {
                case IDM_FILE_NEW_TAB: AddNewTab(g_exp.currentPath.empty() ? L"::THISPC::" : g_exp.currentPath); return 0;
                case IDM_FILE_CLOSE_TAB: CloseTabAt(g_exp.activeTab); return 0;
                case IDM_VIEW_REFRESH: LoadDirectory(g_exp.currentPath, false); return 0;
                case IDM_FILE_NEW_FOLDER: CreateNewFolder(); return 0;
                case IDM_FILE_NEW_TXT: CreateNewEmptyFile(L"New Text Document.txt", L"New Text File"); return 0;
                case IDM_FILE_NEW_BAT: CreateNewEmptyFile(L"script.bat", L"New Batch File"); return 0;
                case IDM_FILE_OPEN: OpenSelectedItem(); return 0;
                case IDM_FILE_OPEN_EXTERNAL: {
                    auto sel = GetSelectedPaths();
                    if (!sel.empty()) LaunchExplorerAsync(sel.front(), L"", g_exp.currentPath);
                    return 0;
                }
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
                case IDM_PC_MANAGE: LaunchExplorerAsync(L"compmgmt.msc"); return 0;
                case IDM_PC_DEVMGMT: LaunchExplorerAsync(L"devmgmt.msc"); return 0;
                case IDM_PC_DISKMGMT: LaunchExplorerAsync(L"diskmgmt.msc"); return 0;
                case IDM_PC_MAP_DRIVE: LaunchExplorerAsync(L"rundll32.exe", L"shell32.dll,SHHelpShortcuts_RunDLL Connect"); return 0;
                case IDM_PC_UNMAP_DRIVE: LaunchExplorerAsync(L"rundll32.exe", L"shell32.dll,SHHelpShortcuts_RunDLL Disconnect"); return 0;
                case IDM_PC_SYSPROPS: LaunchExplorerAsync(L"control.exe", L"sysdm.cpl"); return 0;
                case IDM_PC_REFRESH_TREE: PopulateNavigationTree(); return 0;
                case IDM_TREE_OPEN: if (!g_exp.ctxTreePath.empty()) LoadDirectory(g_exp.ctxTreePath, true); return 0;
                case IDM_TREE_NEW_TAB: if (!g_exp.ctxTreePath.empty()) AddNewTab(g_exp.ctxTreePath); return 0;
                case IDM_TREE_TERMINAL: if (!g_exp.ctxTreePath.empty()) LaunchExplorerAsync(L"cmd.exe", L"", g_exp.ctxTreePath); return 0;
                case IDM_TREE_POWERSHELL:
                    if (!g_exp.ctxTreePath.empty()) {
                        std::wstring args = L"-NoExit -Command \"Set-Location -LiteralPath '" + g_exp.ctxTreePath + L"'\"";
                        LaunchExplorerAsync(L"powershell.exe", args, g_exp.ctxTreePath);
                    }
                    return 0;
                case IDM_TREE_COPY_PATH:
                    if (!g_exp.ctxTreePath.empty() && OpenClipboard(hwnd)) {
                        EmptyClipboard();
                        size_t bytes = (g_exp.ctxTreePath.size() + 1) * sizeof(wchar_t);
                        if (HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
                            if (void* ptr = GlobalLock(hMem)) { memcpy(ptr, g_exp.ctxTreePath.c_str(), bytes); GlobalUnlock(hMem); SetClipboardData(CF_UNICODETEXT, hMem); }
                        }
                        CloseClipboard();
                    }
                    return 0;
                case IDM_TREE_PROPERTIES:
                    if (!g_exp.ctxTreePath.empty()) {
                        SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_INVOKEIDLIST; sei.hwnd = hwnd;
                        sei.lpVerb = L"properties"; sei.lpFile = g_exp.ctxTreePath.c_str(); sei.nShow = SW_SHOW;
                        ShellExecuteExW(&sei);
                    }
                    return 0;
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
                        if (disp->item.mask & LVIF_IMAGE) disp->item.iImage = g_exp.thumbView ? EnsureThumbIconForEntry(e) : e.iconIndex;
                        if (disp->item.mask & LVIF_STATE) {
                            disp->item.stateMask = LVIS_CUT;
                            disp->item.state = IsEntryCut(e) ? LVIS_CUT : 0;
                        }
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
                    case NM_CUSTOMDRAW: {
                        auto* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(lp);
                        if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                        if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                            int row = static_cast<int>(cd->nmcd.dwItemSpec);
                            if (row >= 0 && static_cast<size_t>(row) < g_exp.visibleIndices.size()) {
                                const auto& e = g_exp.allEntries[g_exp.visibleIndices[static_cast<size_t>(row)]];
                                if (IsEntryCut(e)) {
                                    cd->clrText = RGB(122, 134, 152);
                                    return CDRF_NEWFONT;
                                }
                            }
                        }
                        return CDRF_DODEFAULT;
                    }
                    case LVN_BEGINDRAG: {
                        auto paths = GetSelectedPaths();
                        if (!paths.empty()) {
                            g_exp.dragPaths = std::move(paths);
                            g_exp.internalDragging = true;
                            g_exp.dropHoverListRow = -1;
                            g_exp.dropHoverTreeItem = nullptr;
                            SetCapture(g_exp.hwndList);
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
                    case NM_RCLICK: {
                        POINT scr{}; GetCursorPos(&scr);
                        POINT cli = scr; ScreenToClient(g_exp.hwndTree, &cli);
                        TVHITTESTINFO ht{}; ht.pt = cli;
                        HTREEITEM hti = TreeView_HitTest(g_exp.hwndTree, &ht);
                        if (hti) {
                            TreeView_SelectItem(g_exp.hwndTree, hti);
                            TVITEMW tvi{}; tvi.mask = TVIF_PARAM; tvi.hItem = hti;
                            std::wstring nodePath;
                            if (TreeView_GetItem(g_exp.hwndTree, &tvi) && tvi.lParam != 0) {
                                nodePath = *reinterpret_cast<std::wstring*>(tvi.lParam);
                            }
                            ShowTreeContextMenu(scr, nodePath);
                        }
                        return 1;
                    }
                    case TVN_SELCHANGEDW: {
                        auto* pathPtr = reinterpret_cast<std::wstring*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemNew.lParam);
                        if (pathPtr && !pathPtr->empty()) {
                            if (*pathPtr == L"::THISPC::" || pathPtr->rfind(L"::", 0) != 0) LoadDirectory(*pathPtr, true);
                        }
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
            WritePrivateProfileStringW(L"ExplorerBai", L"SplitterX", std::to_wstring(g_exp.splitterX).c_str(), ini.c_str());
            RECT wr{};
            if (!IsIconic(hwnd) && GetWindowRect(hwnd, &wr)) {
                WritePrivateProfileStringW(L"ExplorerBai", L"Width", std::to_wstring(wr.right - wr.left).c_str(), ini.c_str());
                WritePrivateProfileStringW(L"ExplorerBai", L"Height", std::to_wstring(wr.bottom - wr.top).c_str(), ini.c_str());
            }
            if (g_exp.hFont) { DeleteObject(g_exp.hFont); g_exp.hFont = nullptr; }
            if (g_exp.hSmallFont && g_exp.hSmallFont != g_exp.hFont) { DeleteObject(g_exp.hSmallFont); g_exp.hSmallFont = nullptr; }
            auto freeExpGdi = [](auto& obj) { if (obj) { DeleteObject(obj); obj = nullptr; } };
            freeExpGdi(g_exp.hBgBrush); freeExpGdi(g_exp.hEditBrush); freeExpGdi(g_exp.hHoverBrush);
            freeExpGdi(g_exp.hAccentBrush); freeExpGdi(g_exp.hToggleBrush);
            freeExpGdi(g_exp.hBorderPen); freeExpGdi(g_exp.hBgPen); freeExpGdi(g_exp.hHoverPen); freeExpGdi(g_exp.hAccentPen);
            KillTimer(hwnd, TIMER_EXP_WATCH_DEBOUNCE);
            StopDirWatcher();
            ResetThumbCache();
            FreeExplorerChromeBuffer();
            FreeThisPcBuffer();
            ClearThisPcItems();
            g_exp.hwndThisPc = nullptr;
            g_exp.inThisPcView = false;
            CloseExplorerContextMenu();
            CloseImageViewer();
            if (g_exp.hwndTooltip && IsWindow(g_exp.hwndTooltip)) { DestroyWindow(g_exp.hwndTooltip); g_exp.hwndTooltip = nullptr; }
            g_exp.allEntries.clear(); g_exp.allEntries.shrink_to_fit();
            g_exp.visibleIndices.clear(); g_exp.visibleIndices.shrink_to_fit();
            g_exp.tabs.clear();
            g_listScrollData.target = g_listHScrollData.target = nullptr;
            g_treeScrollData.target = g_treeHScrollData.target = nullptr;
            g_exp.hwndTreeHost = g_exp.hwndTree = g_exp.hwndTreeScroll = g_exp.hwndTreeHScroll = nullptr;
            g_exp.hwndListHost = g_exp.hwndList = g_exp.hwndListScroll = g_exp.hwndListHScroll = nullptr;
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
        if (!path.empty()) LoadDirectory(path, true);
        ForceWindowToForeground(g_exp.hwndMain);
        SetFocus((g_exp.inThisPcView && g_exp.hwndThisPc) ? g_exp.hwndThisPc : g_exp.hwndList);
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ExplorerWndProc; wc.hInstance = hInst;
        wc.hIcon = LoadExplorerIcon(false); wc.hIconSm = LoadExplorerIcon(true);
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
    if (hwnd) {
        ForceWindowToForeground(hwnd);
        UpdateWindow(hwnd);
        if (g_exp.inThisPcView && g_exp.hwndThisPc) SetFocus(g_exp.hwndThisPc);
        else if (g_exp.hwndList) SetFocus(g_exp.hwndList);
    }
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

    if (ctrl && !shift && !alt && msg.wParam == 'T') { AddNewTab(g_exp.currentPath.empty() ? L"::THISPC::" : g_exp.currentPath); return true; }
    if (ctrl && !shift && !alt && msg.wParam == 'W') { CloseTabAt(g_exp.activeTab); return true; }
    if (ctrl && !alt && msg.wParam == VK_TAB && g_exp.tabs.size() > 1) {
        int n = static_cast<int>(g_exp.tabs.size());
        int next = shift ? ((g_exp.activeTab - 1 + n) % n) : ((g_exp.activeTab + 1) % n);
        SwitchToTab(next);
        return true;
    }
    if ((ctrl && !shift && msg.wParam == 'L') || (alt && msg.wParam == 'D') || (!ctrl && !alt && msg.wParam == VK_F4)) {
        SetAddressEditMode(true); return true;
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

    if (!inEdit) {
        if (ctrl && !shift && !alt && msg.wParam == 'A') { SelectAllItems(); return true; }
        if (ctrl && shift && !alt && msg.wParam == 'C') { CopySelectedPathToClipboard(); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'C') { CopyOrCutSelectedToClipboard(false); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'X') { CopyOrCutSelectedToClipboard(true); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'V') { PasteFromClipboard(); return true; }
        if (ctrl && !shift && !alt && msg.wParam == 'Z') { UndoLastExplorerAction(); return true; }
        if (ctrl && shift && !alt && msg.wParam == 'N') { CreateNewFolder(); return true; }
        if (ctrl && shift && !alt && msg.wParam == 'P') {
            std::wstring args = L"-NoExit -Command \"Set-Location -LiteralPath '" + g_exp.currentPath + L"'\"";
            LaunchExplorerAsync(L"powershell.exe", args, g_exp.currentPath);
            return true;
        }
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
