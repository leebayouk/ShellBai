#include "app_common.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <commoncontrols.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <wininet.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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

constexpr int TASKBAR_HEIGHT = 44;
constexpr BYTE TASKBAR_ALPHA = 232;
constexpr UINT TIMER_REFRESH_ID = 1;
constexpr UINT TIMER_CLIP_DEFER_ID = 2;
constexpr UINT TIMER_TOAST_HIDE_ID = 3;
constexpr UINT TIMER_VOL_OSD_ANIM_ID = 4;
constexpr UINT TIMER_HOVER_CARD_HIDE_ID = 5;
constexpr UINT HOTKEY_SEARCH_ID = 101;
constexpr UINT HOTKEY_START_ID = 103;
constexpr UINT HOTKEY_CLIP_ID = 104;
constexpr UINT HOTKEY_VOL_MUTE_ID = 105;
constexpr UINT HOTKEY_VOL_DOWN_ID = 106;
constexpr UINT HOTKEY_VOL_UP_ID = 107;
constexpr UINT WM_SHELLBAI_WINE = WM_APP + 99;
constexpr UINT WM_SHELLBAI_TOGGLE_START = WM_APP + 100;
constexpr UINT WM_SHELLBAI_TASKMGR = WM_APP + 101;
constexpr UINT WM_SHELLBAI_SHORTCUTS_READY = WM_APP + 102;
constexpr UINT WM_SHELLBAI_SNIP = WM_APP + 103;
constexpr UINT WM_SHELLBAI_PRINTSCREEN = WM_APP + 104;
constexpr UINT WM_SHELLBAI_VOLUME_KEY = WM_APP + 105;
constexpr UINT WM_SHELLBAI_ALTTAB_STEP = WM_APP + 106;
constexpr UINT WM_SHELLBAI_ALTTAB_COMMIT = WM_APP + 107;
constexpr UINT WM_SHELLBAI_ALTTAB_CANCEL = WM_APP + 108;
constexpr UINT WM_SHELLBAI_FG_CHANGED = WM_APP + 109;
constexpr UINT WM_SHELLBAI_RUN_DLG = WM_APP + 110;
constexpr UINT WM_SHELLBAI_WIND = WM_APP + 111;
constexpr UINT WM_SHELLBAI_SNAP = WM_APP + 112;
constexpr UINT WM_SHELLBAI_SHCHANGE = WM_APP + 113;
constexpr PROPERTYKEY kPkeyAppUserModelId = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5};

enum ShellControlId : int {
    ID_START_SEARCH = 3001,

    ID_SEARCH_INPUT = 4001,
    ID_SEARCH_LIST,

    ID_CLIP_LIST = 4501,
    ID_CLIP_COPY,
    ID_CLIP_PIN,
    ID_CLIP_CLEAR,

    ID_VOL_SLIDER = 5001,
    ID_VOL_MUTE,
    ID_NET_ADAPTERS = 5101,
    ID_RUN_COMBO = 5201,
    ID_RUN_ADMIN,
    ID_RUN_OK,
    ID_RUN_BROWSE,
    ID_RUN_CANCEL,

    IDM_BAR_TASKMGR = 6001,
    IDM_BAR_HUB,
    IDM_BAR_EXPLORER,
    IDM_BAR_REG,
    IDM_BAR_REFRESH,
    IDM_BAR_EXIT,

    IDM_SLOT_PIN = 6101,
    IDM_SLOT_UNPIN,
    IDM_SLOT_CLOSE_WIN,
    IDM_SLOT_OPEN,
    IDM_SLOT_NEW_INST,
    IDM_SLOT_RUN_ADMIN,
    IDM_SLOT_OPEN_LOC,
    IDM_SLOT_PROPS,
    IDM_SLOT_MIN_RESTORE,
    IDM_SLOT_END_TASK,
    IDM_TOGGLE_BTN_SEARCH,
    IDM_TOGGLE_BTN_FILES,
    IDM_TOGGLE_BTN_CLIP,
    IDM_START_RUN = 6150,
    IDM_START_CMD = 6151,
    IDM_START_CMD_ADMIN,
    IDM_START_PS,
    IDM_START_PS_ADMIN,
    IDM_START_LOCK,
    IDM_START_RESTART,
    IDM_START_SHUTDOWN,
    IDM_START_ITEM_RUN_ADMIN = 6171,
    IDM_START_ITEM_PIN,
    IDM_START_ITEM_OPEN_DIR,

    IDM_DESK_OPEN = 6201,
    IDM_DESK_REFRESH,
    IDM_DESK_TERMINAL,
    IDM_DESK_NEW_FOLDER,
    IDM_DESK_SIZE_SMALL,
    IDM_DESK_SIZE_MEDIUM,
    IDM_DESK_SIZE_LARGE,
    IDM_DESK_RESET_LAYOUT,
    IDM_DESK_TOGGLE_RECYCLE,
    IDM_DESK_EMPTY_RECYCLE,
    IDM_DESK_RENAME,
    IDM_DESK_CUT,
    IDM_DESK_COPY,
    IDM_DESK_PASTE,
    IDM_DESK_DELETE,
    IDM_DESK_DISPLAY,
    IDM_DESK_PERSONALIZE,
    IDM_DESK_HUB,
    IDM_DESK_PROPS,

    IDM_NET_NCPA = 6301,
    IDM_NET_SETTINGS,
    IDM_VOL_MUTE_TOGGLE,
    IDM_VOL_MIXER,
    IDM_VOL_SOUNDS,
    IDM_CLK_ADJUST,
    IDM_CLK_COPY,
    IDM_CLK_TASKMGR
};

#pragma pack(push, 1)
struct ShellNotifyIconData32W {
    DWORD cbSize;
    DWORD hWnd;
    UINT uID;
    UINT uFlags;
    UINT uCallbackMessage;
    DWORD hIcon;
    WCHAR szTip[128];
    DWORD dwState;
    DWORD dwStateMask;
    WCHAR szInfo[256];
    union { UINT uTimeout; UINT uVersion; };
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};

struct ShellTrayData {
    DWORD dwSignature; // 0x34753423
    DWORD dwMessage;
    ShellNotifyIconData32W nid;
};
#pragma pack(pop)

struct TrayAppIcon {
    HWND ownerHwnd = nullptr;
    DWORD ownerPid = 0;
    std::wstring ownerExeLower;
    UINT uID = 0;
    UINT callbackMsg = 0;
    UINT uVersion = 0;
    GUID guidItem{};
    bool hasGuid = false;
    HICON hIcon = nullptr;
    std::wstring tip;
    RECT rc{};
    bool hidden = false;
};

enum class BarSlotKind {
    Start,
    Search,
    Files,
    Clip,
    AppIcon,
    TrayApp,
    TrayNet,
    TrayVol,
    TrayClock,
    ShowDesktop
};

struct BarSlot {
    BarSlotKind kind = BarSlotKind::Start;
    RECT rc{};
    std::wstring label;
    std::wstring path;
    HWND targetHwnd = nullptr;
    HICON hIcon = nullptr;
    bool isPinned = false;
    bool isRunning = false;
    bool isActive = false;
    int trayIdx = -1;
};

struct PinnedItem {
    std::wstring name;
    std::wstring nameLower;
    std::wstring exeLower;
    std::wstring targetExeLower;
    std::wstring aumidLower;
    std::wstring path;
    HICON hIcon = nullptr;
};

struct AppShortcut {
    std::wstring name;
    std::wstring nameLower;
    std::wstring path;
    std::wstring folderName;
    HICON hIcon = nullptr;
    bool isFolder = false;
};

enum class StartRowKind { Header, Folder, App };

struct StartDisplayRow {
    StartRowKind kind = StartRowKind::App;
    int shortcutIdx = -1;
    std::wstring label;
    bool expanded = false;
    bool indented = false;
};

struct DesktopEntry {
    std::wstring name;
    std::wstring path;
    bool isDir = false;
    HICON hIcon = nullptr;
    RECT rc{};
    int gridCol = 0;
    int gridRow = 0;
    bool isRecycleBin = false;
};

struct AudioOutputDevice {
    std::wstring id;
    std::wstring name;
    bool isDefault = false;
};

// Standard Windows PolicyConfig COM interface for switching default audio output device
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, void*, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, void*, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR wszDeviceId, ERole eRole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};

struct ClipEntry {
    std::wstring fullText;
    std::wstring preview;
    bool pinned = false;
};

struct StartRailBtn {
    int id;
    const wchar_t* glyph;
    const wchar_t* tip;
    RECT rc{};
};

struct AppAudioSession {
    DWORD pid = 0;
    std::wstring name;
    HICON hIcon = nullptr;
    bool ownsIcon = false;
    int percent = 100;
    bool muted = false;
    ISimpleAudioVolume* pVol = nullptr;
};

struct ShellState {
    IAudioEndpointVolume* cachedAudioVol = nullptr;
    HWND hwndDesktop = nullptr;
    HWND hwndTrayHost = nullptr; // Shell_TrayWnd host when explorer.exe is not running
    HWND hwndBar = nullptr;
    HWND hwndTooltip = nullptr;
    HWND hwndStartTooltip = nullptr;
    HWND hwndCalTooltip = nullptr;
    HWND hwndToast = nullptr;
    HWND hwndVolOsd = nullptr;
    HWND hwndHoverCard = nullptr;
    HWND hwndAltTab = nullptr;
    HWND hwndStartPopup = nullptr;
    HWND hwndSearchPopup = nullptr;
    HWND hwndClipPopup = nullptr;
    HWND hwndVolPopup = nullptr;
    HWND hwndCalPopup = nullptr;
    HWND hwndRunDlg = nullptr;
    HWND runCombo = nullptr;
    HWND runAdminChk = nullptr;

    HWND startSearchEdit = nullptr;
    HWND searchEdit = nullptr;
    HWND searchList = nullptr;
    HWND clipList = nullptr;
    bool volDragging = false;
    int volDragRow = -1;       // 0 = master, 1..N = app session (row-1)
    int volHoverSliderRow = -1;
    int volHoverMuteRow = -1;
    std::vector<AppAudioSession> audioSessions;
    std::vector<AudioOutputDevice> audioDevices;
    bool volHoverDevice = false;
    HWND hoverCardTarget = nullptr;
    HICON hoverCardIcon = nullptr;
    std::wstring hoverCardTitle;
    bool hoverCardCloseHot = false;
    float volOsdDisplayPct = 50.0f;
    int volOsdAlpha = 0;
    ULONGLONG volOsdLastTrigger = 0;
    bool volOsdAnimActive = false;
    HDC volOsdBufDC = nullptr;
    HBITMAP volOsdBufBmp = nullptr;
    HGDIOBJ volOsdBufOld = nullptr;
    int volOsdBufW = 0;
    int volOsdBufH = 0;

    HFONT hFont = nullptr;
    HFONT hBoldFont = nullptr;
    HFONT hSmallFont = nullptr;
    HBRUSH hPopupBg = nullptr;
    HBRUSH hPopupInput = nullptr;
    HHOOK hKbHook = nullptr;
    HWINEVENTHOOK hFgHook = nullptr;
    HMODULE hHidDll = nullptr;
    bool volHotkeysReg = false;

    HDC deskWallDC = nullptr;
    HBITMAP deskWallBmp = nullptr;
    HGDIOBJ deskWallOld = nullptr;
    int deskWallW = 0;
    int deskWallH = 0;
    std::wstring cachedWallpaperPath;
    std::vector<DesktopEntry> desktopItems;
    int selectedDeskIdx = -1;
    int hoverDeskIdx = -1;
    int deskIconSizeMode = 1; // 0=Small(24), 1=Medium(32), 2=Large(48)
    bool deskMouseDown = false;
    bool deskDragging = false;
    int deskDragIdx = -1;
    POINT deskDragStart{};
    POINT deskDragCur{};
    POINT deskDragOffset{};
    RECT deskGhostPrevRc{};
    bool deskHasGhostPrev = false;
    bool showRecycleBin = true;
    std::unordered_set<int> deskSelectedSet;
    std::unordered_set<std::wstring> deskCutPaths;
    bool deskMarqueeActive = false;
    POINT deskMarqueeStart{};
    POINT deskMarqueeCur{};
    RECT deskMarqueePrevRc{};
    bool deskHasMarqueePrev = false;
    bool deskPendingSingleSelect = false;
    bool recycleBinWasFull = false;
    int rbPollTick = 0;
    std::unordered_map<HICON, std::unique_ptr<Gdiplus::Bitmap>> deskCrispIconCache;

    bool appBarRegistered = false;
    bool hidStockTaskbar = false;
    bool clipListenerActive = false;
    bool ignoreNextClipboard = false;
    bool winKeyDown = false;
    bool winComboUsed = false;
    bool altKeyDown = false;
    bool altTabActive = false;
    int altTabIdx = 0;
    std::vector<std::pair<HWND, std::wstring>> altTabItems;
    HDC altTabBufDC = nullptr;
    HBITMAP altTabBufBmp = nullptr;
    HGDIOBJ altTabBufOld = nullptr;
    int altTabBufW = 0;
    int altTabBufH = 0;
    bool hiddenForFullscreen = false;
    std::vector<HWND> minimizedByShowDesktop;

    int hoverIndex = -1;
    int contextSlotIdx = -1;
    std::wstring contextSlotPath;
    HWND contextSlotHwnd = nullptr;
    bool barMouseDown = false;
    bool barDragging = false;
    int barDragSlotIdx = -1;
    int barDragStartX = 0;
    int barDragCurX = 0;
    HWND prevForegroundHwnd = nullptr;

    // Start menu state
    int startScroll = 0;
    int startSelectedIdx = 0;
    int startHoverApp = -1;
    RECT savedWorkArea{};
    bool hasSavedWorkArea = false;
    MINIMIZEDMETRICS savedMinMetrics{};
    bool hasSavedMinMetrics = false;
    bool shortcutsLoading = false;
    bool shortcutsLoaded = false;
    HDC barBufDC = nullptr;
    HBITMAP barBufBmp = nullptr;
    HGDIOBJ barBufOld = nullptr;
    int barBufW = 0;
    int barBufH = 0;
    int trayPollTick = 0;
    std::wstring toastText;
    int startHoverRail = -1;
    bool startScrollHover = false;
    bool startScrollDrag = false;
    int startScrollDragOff = 0;
    int startThumbTop = 0;
    int startThumbH = 0;
    int startCtxShortcutIdx = -1;
    HDC startBufDC = nullptr;
    HBITMAP startBufBmp = nullptr;
    HGDIOBJ startBufOld = nullptr;
    int startBufW = 0;
    int startBufH = 0;
    std::vector<std::wstring> expandedFolders;
    std::vector<StartDisplayRow> startRows;
    std::vector<StartRailBtn> startRail;
    UINT msgShellHook = 0;
    HWND lastPopupHiddenHwnd = nullptr;
    ULONGLONG lastPopupHiddenTick = 0;
    ULONGLONG lastVolTick = 0;
    int lastVolSource = 0;

    std::wstring iniPath;
    bool enableStartMenu = true;
    bool enableQuickSearch = true;
    bool enableTrayFlyouts = true;
    bool enableClipBai = true;
    bool showSearchBtn = true;
    bool showFilesBtn = true;
    bool showClipBtn = true;
    bool taskmanRegistered = false;
    int calYear = 2027;
    int calMonth = 1;
    int calHoverCell = -1;
    int calHoverNav = -1;

    std::wstring clockText = L"00:00";
    std::wstring dateText = L"01/01";
    int volPercent = 50;
    bool volMuted = false;
    bool netOnline = true;
    std::wstring lastStateKey;

    std::vector<PinnedItem> pinnedApps;
    std::vector<TrayAppIcon> trayIcons;
    std::vector<BarSlot> slots;
    std::vector<AppShortcut> shortcuts;
    std::vector<size_t> searchResults;
    std::vector<ClipEntry> clips;
    std::unordered_map<HWND, HICON> windowIconCache;
    std::unordered_map<HWND, std::pair<std::wstring, std::wstring>> windowExeCache;
    std::unordered_map<HWND, std::wstring> windowAumidCache;
    ULONG shChangeNotifyId = 0;
    std::unordered_map<HWND, bool> windowIconOwned;
    std::unordered_map<HWND, ULONGLONG> windowIconFallbackTick;
    std::unordered_map<HICON, std::unique_ptr<Gdiplus::Bitmap>> crispIconCache;
    std::vector<HWND> runningWinOrder;
};

ShellState g_shell;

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
        SetBkColor(hdc, RGB(32, 38, 50));
        return reinterpret_cast<LRESULT>(g_shell.hPopupInput);
    }
    SetBkColor(hdc, RGB(22, 26, 34));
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

LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        bool ownsShell = (g_shell.hwndTrayHost != nullptr) || (FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr);

        if ((wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) && ownsShell && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
            if (kb->vkCode == VK_VOLUME_MUTE || kb->vkCode == VK_VOLUME_DOWN || kb->vkCode == VK_VOLUME_UP) {
                PostMessageW(g_shell.hwndBar, WM_SHELLBAI_VOLUME_KEY, static_cast<WPARAM>(kb->vkCode), 1);
                return 1;
            }
        }

        if (kb->flags & LLKHF_INJECTED) {
            return CallNextHookEx(g_shell.hKbHook, nCode, wp, lp);
        }
        bool isWinKey = (kb->vkCode == VK_LWIN || kb->vkCode == VK_RWIN);
        bool isAltKey = (kb->vkCode == VK_LMENU || kb->vkCode == VK_RMENU);

        if (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN) {
            if (isAltKey) g_shell.altKeyDown = true;

            if (ownsShell && g_shell.hwndBar && IsWindow(g_shell.hwndBar) && kb->vkCode == VK_TAB) {
                bool altHeld = g_shell.altKeyDown || ((kb->flags & LLKHF_ALTDOWN) != 0);
                bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                if (altHeld && !ctrlHeld && !g_shell.winKeyDown) {
                    bool shiftHeld = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_ALTTAB_STEP, shiftHeld ? 1 : 0, 0);
                    return 1;
                }
            }

            if (kb->vkCode == VK_ESCAPE) {
                if (g_shell.altTabActive && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_ALTTAB_CANCEL, 0, 0);
                    return 1;
                }
                bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
                bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
                bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
                if (ctrlDown && shiftDown && !altDown && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_TASKMGR, 0, 0);
                    return 1;
                }
            }

            if (isWinKey) {
                if (!g_shell.winKeyDown) { g_shell.winKeyDown = true; g_shell.winComboUsed = false; }
            } else if (g_shell.winKeyDown) {
                g_shell.winComboUsed = true;
                if (kb->vkCode == 'E' && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_WINE, 0, 0);
                    return 1;
                }
                if (kb->vkCode == 'R' && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_RUN_DLG, 0, 0);
                    return 1;
                }
                if (kb->vkCode == 'D' && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_WIND, 0, 0);
                    return 1;
                }
                if ((kb->vkCode == VK_LEFT || kb->vkCode == VK_RIGHT || kb->vkCode == VK_UP || kb->vkCode == VK_DOWN) &&
                    g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_SNAP, static_cast<WPARAM>(kb->vkCode), 0);
                    return 1;
                }
                if (kb->vkCode == 'S' && ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_SNIP, 0, 0);
                    return 1;
                }
                if (kb->vkCode == VK_SNAPSHOT && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_PRINTSCREEN, 0, 0);
                    return 1;
                }
            }
        } else if (wp == WM_KEYUP || wp == WM_SYSKEYUP) {
            if (isAltKey) {
                g_shell.altKeyDown = false;
                if (g_shell.altTabActive && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_ALTTAB_COMMIT, 0, 0);
                }
            }
            if (isWinKey) {
                bool shouldToggleStart = (g_shell.winKeyDown && !g_shell.winComboUsed);
                g_shell.winKeyDown = false;
                g_shell.winComboUsed = false;
                if (shouldToggleStart && g_shell.enableStartMenu && g_shell.hwndBar && IsWindow(g_shell.hwndBar)) {
                    INPUT dummy{}; dummy.type = INPUT_KEYBOARD; dummy.ki.wVk = 0xFF; dummy.ki.dwFlags = KEYEVENTF_KEYUP;
                    SendInput(1, &dummy, sizeof(dummy));
                    PostMessageW(g_shell.hwndBar, WM_SHELLBAI_TOGGLE_START, 0, 0);
                }
            }
        }
    }
    return CallNextHookEx(g_shell.hKbHook, nCode, wp, lp);
}

void ClearAppAudioSessions();

void CloseAllPopups() {
    for (HWND p : {g_shell.hwndStartPopup, g_shell.hwndSearchPopup, g_shell.hwndClipPopup,
                   g_shell.hwndVolPopup, g_shell.hwndCalPopup}) {
        if (p && IsWindowVisible(p)) ShowWindow(p, SW_HIDE);
    }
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

void LaunchPath(const std::wstring& path, const std::wstring& args = L"", const std::wstring& workDir = L"") {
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
    if (!hIcon) return nullptr;
    auto it = g_shell.crispIconCache.find(hIcon);
    if (it != g_shell.crispIconCache.end()) return it->second.get();
    if (g_shell.crispIconCache.size() > 160) g_shell.crispIconCache.clear();
    auto bmp = CreateCrispScaledBitmapFromIcon(hIcon, targetPx);
    Gdiplus::Bitmap* raw = bmp.get();
    if (bmp) g_shell.crispIconCache.emplace(hIcon, std::move(bmp));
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
    SyncClipListener();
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

void BuildDesktopWallpaperCache(int w, int h, bool forceReload = false) {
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
    HDC screenDC = GetDC(nullptr);
    g_shell.deskWallDC = CreateCompatibleDC(screenDC);
    g_shell.deskWallBmp = CreateCompatibleBitmap(screenDC, w, h);
    g_shell.deskWallOld = SelectObject(g_shell.deskWallDC, g_shell.deskWallBmp);
    g_shell.deskWallW = w;
    g_shell.deskWallH = h;
    g_shell.cachedWallpaperPath = pathStr;

    bool painted = false;
    if (!pathStr.empty()) {
        Gdiplus::Image img(pathStr.c_str());
        if (img.GetLastStatus() == Gdiplus::Ok && img.GetWidth() > 0 && img.GetHeight() > 0) {
            Gdiplus::Graphics g(g_shell.deskWallDC);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            double iw = static_cast<double>(img.GetWidth());
            double ih = static_cast<double>(img.GetHeight());
            double scale = std::max<double>(static_cast<double>(w) / iw, static_cast<double>(h) / ih);
            int dw = static_cast<int>(iw * scale);
            int dh = static_cast<int>(ih * scale);
            g.DrawImage(&img, (w - dw) / 2, (h - dh) / 2, dw, dh);
            painted = true;
        }
    }
    if (!painted) {
        RECT full{0, 0, w, h};
        HBRUSH bg = CreateSolidBrush(RGB(14, 42, 78));
        FillRect(g_shell.deskWallDC, &full, bg);
        DeleteObject(bg);
    }
    ReleaseDC(nullptr, screenDC);
}

bool IsRecycleBinNonEmpty() {
    PIDLIST_ABSOLUTE pidlRb = nullptr;
    if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &pidlRb)) && pidlRb) {
        IShellFolder* pFolder = nullptr;
        bool checked = false;
        bool hasAny = false;
        if (SUCCEEDED(SHBindToObject(nullptr, pidlRb, nullptr, IID_PPV_ARGS(&pFolder))) && pFolder) {
            IEnumIDList* pEnum = nullptr;
            if (SUCCEEDED(pFolder->EnumObjects(nullptr, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS | SHCONTF_INCLUDEHIDDEN, &pEnum)) && pEnum) {
                PITEMID_CHILD item = nullptr;
                ULONG fetched = 0;
                if (pEnum->Next(1, &item, &fetched) == S_OK && fetched > 0) {
                    hasAny = true;
                    ILFree(item);
                }
                pEnum->Release();
                checked = true;
            }
            pFolder->Release();
        }
        ILFree(pidlRb);
        if (checked) return hasAny;
    }

    SHQUERYRBINFO rb{};
    rb.cbSize = sizeof(rb);
    return SUCCEEDED(SHQueryRecycleBinW(nullptr, &rb)) && rb.i64NumItems > 0;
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
    for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) {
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
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = std::max<int>(100, GetSystemMetrics(SM_CYSCREEN) - TASKBAR_HEIGHT);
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
    int screenH = GetSystemMetrics(SM_CYSCREEN) - TASKBAR_HEIGHT - 16;
    int cellW = (g_shell.deskIconSizeMode == 0) ? 74 : ((g_shell.deskIconSizeMode == 2) ? 108 : 88);
    int cellH = (g_shell.deskIconSizeMode == 0) ? 74 : ((g_shell.deskIconSizeMode == 2) ? 106 : 88);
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
                    d.rc = {x, y, x + cellW - 6, y + cellH - 6};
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
        d.rc = {x, y, x + cellW - 6, y + cellH - 6};
        if (++nextRow >= maxRows) { nextRow = 0; ++nextCol; }
    }
    if (g_shell.hwndDesktop) InvalidateRect(g_shell.hwndDesktop, nullptr, FALSE);
}

void RegisterTaskbarAppBar();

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
                    std::min(g_snip.startPt.x, g_snip.curPt.x),
                    std::min(g_snip.startPt.y, g_snip.curPt.y),
                    std::max(g_snip.startPt.x, g_snip.curPt.x),
                    std::max(g_snip.startPt.y, g_snip.curPt.y)
                };
                int sw = sel.right - sel.left, sh = sel.bottom - sel.top;
                if (sw > 0 && sh > 0) {
                    SelectObject(src, g_snip.hFullBmp);
                    BitBlt(mem, sel.left, sel.top, sw, sh, src, sel.left, sel.top, SRCCOPY);

                    HPEN pen = CreatePen(PS_SOLID, 2, RGB(0, 198, 248));
                    HGDIOBJ op = SelectObject(mem, pen);
                    HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
                    Rectangle(mem, sel.left, sel.top, sel.right, sel.bottom);
                    SelectObject(mem, ob); SelectObject(mem, op);
                    DeleteObject(pen);

                    wchar_t dimBuf[48]{};
                    swprintf_s(dimBuf, L"%d x %d", sw, sh);
                    RECT tagRc{sel.left, std::max<LONG>(4L, sel.top - 24L), sel.left + 84L, std::max<LONG>(26L, sel.top - 2L)};
                    HBRUSH tb = CreateSolidBrush(RGB(18, 22, 30));
                    FillRect(mem, &tagRc, tb);
                    DeleteObject(tb);
                    SetBkMode(mem, TRANSPARENT);
                    SelectObject(mem, g_shell.hSmallFont);
                    SetTextColor(mem, RGB(0, 198, 248));
                    DrawTextW(mem, dimBuf, -1, &tagRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }
            } else {
                RECT hintRc{(g_snip.vw - 290) / 2, 18, (g_snip.vw + 290) / 2, 46};
                HBRUSH hb = CreateSolidBrush(RGB(18, 22, 30));
                HPEN hp = CreatePen(PS_SOLID, 1, RGB(0, 198, 248));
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
        HBRUSH bg = CreateSolidBrush(RGB(18, 22, 30));
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(0, 198, 248));
        HGDIOBJ ob = SelectObject(hdc, bg), op = SelectObject(hdc, pen);
        RoundRect(hdc, 0, 0, rc.right, rc.bottom, 10, 10);
        SelectObject(hdc, ob); SelectObject(hdc, op);
        DeleteObject(bg); DeleteObject(pen);
        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, g_shell.hSmallFont);
        SetTextColor(hdc, RGB(236, 242, 248));
        DrawTextW(hdc, g_shell.toastText.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowBriefToast(const std::wstring& message) {
    if (!g_shell.hwndBar) return;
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
        g_shell.hwndToast = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ShellBaiToastWnd", L"",
            WS_POPUP, 0, 0, 280, 34, g_shell.hwndBar, nullptr, hInst, nullptr);
    }
    if (g_shell.hwndToast) {
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(g_shell.hwndToast, HWND_TOPMOST, sw - 296, sh - TASKBAR_HEIGHT - 46, 280, 34, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(g_shell.hwndToast, nullptr, FALSE);
        SetTimer(g_shell.hwndBar, TIMER_TOAST_HIDE_ID, 1500, nullptr);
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
        HBRUSH bg = CreateSolidBrush(RGB(14, 42, 78));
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

            Gdiplus::SolidBrush fill(sel ? Gdiplus::Color(78, 0, 174, 232) : Gdiplus::Color(46, 255, 255, 255));
            Gdiplus::Pen border(sel ? Gdiplus::Color(200, 56, 212, 255) : Gdiplus::Color(108, 255, 255, 255), 1.0f);
            g.FillPath(&fill, &path);
            g.DrawPath(&border, &path);
        }

        int icPx = (g_shell.deskIconSizeMode == 0) ? 24 : ((g_shell.deskIconSizeMode == 2) ? 48 : 32);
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
        int icPx = (g_shell.deskIconSizeMode == 0) ? 24 : ((g_shell.deskIconSizeMode == 2) ? 48 : 32);
        RECT memBounds{0, 0, dw, dh};

        std::vector<int> dragIndices;
        if (g_shell.deskSelectedSet.size() > 1 && g_shell.deskSelectedSet.count(g_shell.deskDragIdx)) {
            for (int idx : g_shell.deskSelectedSet) dragIndices.push_back(idx);
        } else {
            dragIndices.push_back(g_shell.deskDragIdx);
        }

        Gdiplus::SolidBrush gFill(Gdiplus::Color(84, 0, 184, 236));
        Gdiplus::Pen gBorder(Gdiplus::Color(215, 0, 210, 255), 1.4f);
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
            Gdiplus::SolidBrush mFill(Gdiplus::Color(58, 0, 184, 238));
            Gdiplus::Pen mPen(Gdiplus::Color(210, 0, 205, 255), 1.0f);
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

void DeleteSelectedDesktopItems(HWND hwnd, bool permanent = false) {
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

enum class ShellMenuGlyph {
    None, Open, NewWin, Admin, Folder, Pin, Unpin, Props, Minimize, Close, EndTask,
    Cut, Copy, Paste, Rename, Delete, Refresh, Display, Wallpaper, Terminal, PowerShell,
    Hub, TaskMgr, Run, Lock, Restart, Power, Check, Trash, Sound, Clock, Net
};

struct ShellMenuQuickBtn {
    UINT cmdId = 0;
    ShellMenuGlyph glyph = ShellMenuGlyph::Open;
    const wchar_t* tip = L"";
    bool danger = false;
    RECT rc{};
};

struct ShellMenuItem {
    UINT cmdId = 0; // 0 = separator
    ShellMenuGlyph glyph = ShellMenuGlyph::None;
    std::wstring label;
    bool checked = false;
    bool danger = false;
    RECT rc{};
};

struct ShellDarkMenuState {
    HWND hwnd = nullptr;
    HWND hwndTip = nullptr;
    HWND targetWnd = nullptr;
    std::vector<ShellMenuQuickBtn> quickBtns;
    std::vector<ShellMenuItem> items;
    int hoverQuick = -1;
    int hoverRow = -1;
};

ShellDarkMenuState g_shellMenu;

void CloseShellDarkMenu() {
    if (g_shellMenu.hwndTip && IsWindow(g_shellMenu.hwndTip)) { DestroyWindow(g_shellMenu.hwndTip); g_shellMenu.hwndTip = nullptr; }
    if (g_shellMenu.hwnd && IsWindow(g_shellMenu.hwnd)) { DestroyWindow(g_shellMenu.hwnd); g_shellMenu.hwnd = nullptr; }
    g_shellMenu.quickBtns.clear();
    g_shellMenu.items.clear();
    g_shellMenu.hoverQuick = -1;
    g_shellMenu.hoverRow = -1;
    g_shellMenu.targetWnd = nullptr;
}

void DrawShellMenuGlyph(Gdiplus::Graphics& g, ShellMenuGlyph glyph, float cx, float cy, bool hovered, bool danger, bool checked) {
    Gdiplus::Color col = danger
        ? (hovered ? Gdiplus::Color(255, 255, 108, 118) : Gdiplus::Color(255, 226, 118, 126))
        : (checked ? Gdiplus::Color(255, 0, 198, 248)
                   : (hovered ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 196, 210, 228)));
    if (glyph == ShellMenuGlyph::Folder) col = hovered ? Gdiplus::Color(255, 255, 216, 100) : Gdiplus::Color(255, 236, 192, 74);
    else if (glyph == ShellMenuGlyph::PowerShell) col = hovered ? Gdiplus::Color(255, 110, 202, 255) : Gdiplus::Color(255, 82, 166, 244);

    Gdiplus::Pen p(col, 1.45f);
    p.SetStartCap(Gdiplus::LineCapRound); p.SetEndCap(Gdiplus::LineCapRound); p.SetLineJoin(Gdiplus::LineJoinRound);

    switch (glyph) {
        case ShellMenuGlyph::None: break;
        case ShellMenuGlyph::Check: {
            if (checked) {
                Gdiplus::PointF pts[3] = {{cx - 4.0f, cy + 0.2f}, {cx - 1.2f, cy + 3.2f}, {cx + 4.4f, cy - 3.2f}};
                g.DrawLines(&p, pts, 3);
            }
            break;
        }
        case ShellMenuGlyph::Open:
            g.DrawRectangle(&p, cx - 4.8f, cy - 4.0f, 9.6f, 8.0f);
            g.DrawLine(&p, cx - 1.0f, cy + 0.4f, cx + 3.2f, cy - 2.6f);
            break;
        case ShellMenuGlyph::NewWin:
            g.DrawRectangle(&p, cx - 4.8f, cy - 4.2f, 9.6f, 8.4f);
            g.DrawLine(&p, cx - 2.2f, cy, cx + 2.2f, cy);
            g.DrawLine(&p, cx, cy - 2.2f, cx, cy + 2.2f);
            break;
        case ShellMenuGlyph::Admin: {
            Gdiplus::PointF sh[5] = {{cx, cy - 5.2f}, {cx + 4.6f, cy - 3.4f}, {cx + 3.8f, cy + 2.0f}, {cx, cy + 5.2f}, {cx - 3.8f, cy + 2.0f}};
            Gdiplus::PointF sh2[6] = {sh[0], sh[1], sh[2], sh[3], sh[4], {cx - 4.6f, cy - 3.4f}};
            g.DrawPolygon(&p, sh2, 6);
            break;
        }
        case ShellMenuGlyph::Folder:
            g.DrawRectangle(&p, cx - 5.2f, cy - 2.8f, 10.4f, 7.6f);
            g.DrawLine(&p, cx - 5.2f, cy - 2.8f, cx - 4.0f, cy - 4.8f);
            g.DrawLine(&p, cx - 4.0f, cy - 4.8f, cx - 0.5f, cy - 4.8f);
            g.DrawLine(&p, cx - 0.5f, cy - 4.8f, cx + 0.7f, cy - 2.8f);
            break;
        case ShellMenuGlyph::Pin:
        case ShellMenuGlyph::Unpin:
            g.DrawLine(&p, cx - 3.5f, cy - 4.5f, cx + 3.5f, cy - 4.5f);
            g.DrawLine(&p, cx, cy - 4.5f, cx, cy + 4.8f);
            g.DrawLine(&p, cx - 4.2f, cy + 0.5f, cx + 4.2f, cy + 0.5f);
            if (glyph == ShellMenuGlyph::Unpin) g.DrawLine(&p, cx - 4.8f, cy + 4.5f, cx + 4.8f, cy - 4.5f);
            break;
        case ShellMenuGlyph::Props:
            g.DrawEllipse(&p, cx - 4.8f, cy - 4.8f, 9.6f, 9.6f);
            g.DrawLine(&p, cx, cy - 0.4f, cx, cy + 2.8f);
            g.DrawLine(&p, cx, cy - 2.6f, cx, cy - 2.3f);
            break;
        case ShellMenuGlyph::Minimize:
            g.DrawLine(&p, cx - 4.6f, cy + 1.5f, cx + 4.6f, cy + 1.5f);
            break;
        case ShellMenuGlyph::Close:
            g.DrawLine(&p, cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f);
            g.DrawLine(&p, cx + 4.0f, cy - 4.0f, cx - 4.0f, cy + 4.0f);
            break;
        case ShellMenuGlyph::EndTask:
            g.DrawEllipse(&p, cx - 4.8f, cy - 4.8f, 9.6f, 9.6f);
            g.DrawLine(&p, cx - 2.4f, cy - 2.4f, cx + 2.4f, cy + 2.4f);
            g.DrawLine(&p, cx + 2.4f, cy - 2.4f, cx - 2.4f, cy + 2.4f);
            break;
        case ShellMenuGlyph::Cut:
            g.DrawEllipse(&p, cx - 4.8f, cy + 0.8f, 3.4f, 3.4f);
            g.DrawEllipse(&p, cx + 1.4f, cy + 0.8f, 3.4f, 3.4f);
            g.DrawLine(&p, cx - 2.2f, cy + 1.2f, cx + 3.4f, cy - 4.6f);
            g.DrawLine(&p, cx + 2.2f, cy + 1.2f, cx - 3.4f, cy - 4.6f);
            break;
        case ShellMenuGlyph::Copy:
            g.DrawRectangle(&p, cx - 1.6f, cy - 4.6f, 6.2f, 7.6f);
            g.DrawRectangle(&p, cx - 4.6f, cy - 1.8f, 6.2f, 7.4f);
            break;
        case ShellMenuGlyph::Paste:
            g.DrawRectangle(&p, cx - 4.4f, cy - 3.2f, 8.8f, 8.6f);
            g.DrawRectangle(&p, cx - 2.0f, cy - 5.2f, 4.0f, 2.2f);
            break;
        case ShellMenuGlyph::Rename:
            g.DrawLine(&p, cx - 4.4f, cy + 4.4f, cx + 3.4f, cy - 3.4f);
            g.DrawLine(&p, cx + 1.2f, cy - 4.6f, cx + 4.6f, cy - 1.2f);
            break;
        case ShellMenuGlyph::Delete:
        case ShellMenuGlyph::Trash:
            g.DrawLine(&p, cx - 4.8f, cy - 3.4f, cx + 4.8f, cy - 3.4f);
            g.DrawLine(&p, cx - 1.8f, cy - 5.0f, cx + 1.8f, cy - 5.0f);
            g.DrawRectangle(&p, cx - 3.6f, cy - 3.2f, 7.2f, 8.2f);
            break;
        case ShellMenuGlyph::Refresh:
        case ShellMenuGlyph::Restart: {
            g.DrawArc(&p, cx - 4.6f, cy - 4.6f, 9.2f, 9.2f, 35.0f, 280.0f);
            Gdiplus::PointF h2[3] = {{cx + 1.4f, cy - 5.0f}, {cx + 4.4f, cy - 2.2f}, {cx + 1.2f, cy - 1.4f}};
            g.DrawLines(&p, h2, 3);
            break;
        }
        case ShellMenuGlyph::Display:
        case ShellMenuGlyph::Net:
            g.DrawRectangle(&p, cx - 5.2f, cy - 4.4f, 10.4f, 6.8f);
            g.DrawLine(&p, cx, cy + 2.6f, cx, cy + 4.8f);
            g.DrawLine(&p, cx - 3.0f, cy + 4.8f, cx + 3.0f, cy + 4.8f);
            break;
        case ShellMenuGlyph::Wallpaper:
            g.DrawRectangle(&p, cx - 5.2f, cy - 4.2f, 10.4f, 8.4f);
            g.DrawLine(&p, cx - 4.4f, cy + 2.8f, cx - 1.2f, cy - 0.6f);
            g.DrawLine(&p, cx - 1.2f, cy - 0.6f, cx + 1.4f, cy + 1.8f);
            g.DrawLine(&p, cx + 1.4f, cy + 1.8f, cx + 4.2f, cy - 1.2f);
            break;
        case ShellMenuGlyph::Terminal:
        case ShellMenuGlyph::PowerShell:
            g.DrawRectangle(&p, cx - 5.2f, cy - 4.0f, 10.4f, 8.0f);
            g.DrawLine(&p, cx - 3.0f, cy - 1.8f, cx - 0.8f, cy);
            g.DrawLine(&p, cx - 0.8f, cy, cx - 3.0f, cy + 1.8f);
            g.DrawLine(&p, cx + 0.6f, cy + 1.8f, cx + 3.4f, cy + 1.8f);
            break;
        case ShellMenuGlyph::Hub:
            g.DrawLine(&p, cx - 5.0f, cy - 2.4f, cx + 5.0f, cy - 2.4f);
            g.DrawLine(&p, cx - 5.0f, cy + 2.4f, cx + 5.0f, cy + 2.4f);
            g.DrawEllipse(&p, cx - 3.2f, cy - 4.2f, 3.6f, 3.6f);
            g.DrawEllipse(&p, cx - 0.4f, cy + 0.6f, 3.6f, 3.6f);
            break;
        case ShellMenuGlyph::TaskMgr: {
            Gdiplus::PointF pts[5] = {{cx - 5.2f, cy + 0.5f}, {cx - 2.4f, cy + 0.5f}, {cx - 0.6f, cy - 4.2f}, {cx + 1.6f, cy + 4.2f}, {cx + 5.2f, cy + 0.5f}};
            g.DrawLines(&p, pts, 5);
            break;
        }
        case ShellMenuGlyph::Run: {
            Gdiplus::PointF tri[3] = {{cx - 3.2f, cy - 4.2f}, {cx + 4.2f, cy}, {cx - 3.2f, cy + 4.2f}};
            g.DrawPolygon(&p, tri, 3);
            break;
        }
        case ShellMenuGlyph::Lock:
            g.DrawArc(&p, cx - 2.8f, cy - 5.6f, 5.6f, 5.2f, 180.0f, 180.0f);
            g.DrawRectangle(&p, cx - 4.2f, cy - 1.4f, 8.4f, 6.2f);
            break;
        case ShellMenuGlyph::Power:
            g.DrawArc(&p, cx - 4.6f, cy - 3.8f, 9.2f, 9.2f, -55.0f, 290.0f);
            g.DrawLine(&p, cx, cy - 5.6f, cx, cy - 0.2f);
            break;
        case ShellMenuGlyph::Sound:
            g.DrawLine(&p, cx - 4.4f, cy - 2.0f, cx - 2.0f, cy - 2.0f);
            g.DrawLine(&p, cx - 2.0f, cy - 2.0f, cx + 1.2f, cy - 4.6f);
            g.DrawLine(&p, cx + 1.2f, cy - 4.6f, cx + 1.2f, cy + 4.6f);
            g.DrawLine(&p, cx + 1.2f, cy + 4.6f, cx - 2.0f, cy + 2.0f);
            g.DrawLine(&p, cx - 2.0f, cy + 2.0f, cx - 4.4f, cy + 2.0f);
            g.DrawArc(&p, cx + 1.0f, cy - 3.0f, 4.0f, 6.0f, -45.0f, 90.0f);
            break;
        case ShellMenuGlyph::Clock:
            g.DrawEllipse(&p, cx - 4.8f, cy - 4.8f, 9.6f, 9.6f);
            g.DrawLine(&p, cx, cy - 2.8f, cx, cy);
            g.DrawLine(&p, cx, cy, cx + 2.4f, cy + 1.4f);
            break;
    }
}

LRESULT CALLBACK ShellDarkMenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{}; GetClientRect(hwnd, &rc);
            int w = rc.right, h = rc.bottom;
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);

            HBRUSH bg = CreateSolidBrush(RGB(20, 24, 33));
            FillRect(mem, &rc, bg);
            DeleteObject(bg);

            SetBkMode(mem, TRANSPARENT);
            SelectObject(mem, g_shell.hSmallFont);

            {
                Gdiplus::Graphics g(mem);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

                for (size_t i = 0; i < g_shellMenu.quickBtns.size(); ++i) {
                    const auto& q = g_shellMenu.quickBtns[i];
                    bool hov = (static_cast<int>(i) == g_shellMenu.hoverQuick);
                    if (hov) {
                        Gdiplus::GraphicsPath hp;
                        AddRoundedRectPath(hp, static_cast<float>(q.rc.left), static_cast<float>(q.rc.top),
                            static_cast<float>(q.rc.right - q.rc.left), static_cast<float>(q.rc.bottom - q.rc.top), 6.0f);
                        Gdiplus::SolidBrush hb(q.danger ? Gdiplus::Color(255, 76, 30, 38) : Gdiplus::Color(255, 38, 48, 66));
                        g.FillPath(&hb, &hp);
                    }
                    DrawShellMenuGlyph(g, q.glyph, (q.rc.left + q.rc.right) * 0.5f, (q.rc.top + q.rc.bottom) * 0.5f, hov, q.danger, false);
                }

                HPEN sepPen = CreatePen(PS_SOLID, 1, RGB(42, 50, 66));
                HGDIOBJ osp = SelectObject(mem, sepPen);
                if (!g_shellMenu.quickBtns.empty()) {
                    MoveToEx(mem, 8, 37, nullptr); LineTo(mem, w - 8, 37);
                }

                for (size_t i = 0; i < g_shellMenu.items.size(); ++i) {
                    const auto& it = g_shellMenu.items[i];
                    if (it.cmdId == 0) {
                        int my = (it.rc.top + it.rc.bottom) / 2;
                        MoveToEx(mem, 10, my, nullptr); LineTo(mem, w - 10, my);
                        continue;
                    }
                    bool hov = (static_cast<int>(i) == g_shellMenu.hoverRow);
                    if (hov) {
                        Gdiplus::GraphicsPath hp;
                        AddRoundedRectPath(hp, static_cast<float>(it.rc.left), static_cast<float>(it.rc.top),
                            static_cast<float>(it.rc.right - it.rc.left), static_cast<float>(it.rc.bottom - it.rc.top), 5.0f);
                        Gdiplus::SolidBrush hb(it.danger ? Gdiplus::Color(255, 76, 30, 38) : Gdiplus::Color(255, 38, 48, 66));
                        g.FillPath(&hb, &hp);
                    }
                    DrawShellMenuGlyph(g, it.glyph, static_cast<float>(it.rc.left + 14), (it.rc.top + it.rc.bottom) * 0.5f, hov, it.danger, it.checked);
                    SetTextColor(mem, it.danger ? RGB(246, 122, 132) : (hov ? RGB(255, 255, 255) : RGB(226, 234, 246)));
                    RECT lblRc{it.rc.left + 28, it.rc.top, it.rc.right - 8, it.rc.bottom};
                    DrawTextW(mem, it.label.c_str(), -1, &lblRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                }
                SelectObject(mem, osp);
                DeleteObject(sepPen);
            }

            HPEN bd = CreatePen(PS_SOLID, 1, RGB(54, 66, 88));
            HGDIOBJ op = SelectObject(mem, bd), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
            Rectangle(mem, 0, 0, w, h);
            SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(bd);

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
            for (size_t i = 0; i < g_shellMenu.quickBtns.size(); ++i) if (PtInRect(&g_shellMenu.quickBtns[i].rc, pt)) { hq = static_cast<int>(i); break; }
            for (size_t i = 0; i < g_shellMenu.items.size(); ++i) if (g_shellMenu.items[i].cmdId != 0 && PtInRect(&g_shellMenu.items[i].rc, pt)) { hr = static_cast<int>(i); break; }
            if (hq != g_shellMenu.hoverQuick || hr != g_shellMenu.hoverRow) {
                g_shellMenu.hoverQuick = hq; g_shellMenu.hoverRow = hr;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_shellMenu.hoverQuick != -1 || g_shellMenu.hoverRow != -1) {
                g_shellMenu.hoverQuick = -1; g_shellMenu.hoverRow = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            UINT cmd = 0;
            HWND tgt = g_shellMenu.targetWnd;
            for (const auto& q : g_shellMenu.quickBtns) if (PtInRect(&q.rc, pt)) { cmd = q.cmdId; break; }
            if (!cmd) {
                for (const auto& it : g_shellMenu.items) if (it.cmdId != 0 && PtInRect(&it.rc, pt)) { cmd = it.cmdId; break; }
            }
            CloseShellDarkMenu();
            if (cmd && tgt && IsWindow(tgt)) PostMessageW(tgt, WM_COMMAND, static_cast<WPARAM>(cmd), 0);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { CloseShellDarkMenu(); return 0; }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) { CloseShellDarkMenu(); return 0; }
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowShellDarkMenu(HWND targetWnd, POINT screenPt, std::vector<ShellMenuItem> items, std::vector<ShellMenuQuickBtn> quickBtns = {}, int menuW = 196) {
    CloseShellDarkMenu();
    g_shellMenu.targetWnd = targetWnd;
    g_shellMenu.quickBtns = std::move(quickBtns);
    g_shellMenu.items = std::move(items);

    int y = 6;
    if (!g_shellMenu.quickBtns.empty()) {
        int n = static_cast<int>(g_shellMenu.quickBtns.size());
        int bw = (menuW - 12 - (n - 1) * 4) / std::max<int>(1, n);
        int qx = 6;
        for (auto& q : g_shellMenu.quickBtns) {
            q.rc = {qx, 6, qx + bw, 33};
            qx += bw + 4;
        }
        y = 42;
    }
    for (auto& it : g_shellMenu.items) {
        if (it.cmdId == 0) {
            it.rc = {8, y, menuW - 8, y + 5};
            y += 6;
        } else {
            it.rc = {5, y, menuW - 5, y + 23};
            y += 24;
        }
    }
    int menuH = y + 5;

    HMONITOR hMon = MonitorFromPoint(screenPt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    int x = screenPt.x, topY = screenPt.y;
    if (GetMonitorInfoW(hMon, &mi)) {
        if (x + menuW > mi.rcWork.right) x = mi.rcWork.right - menuW - 4;
        if (topY + menuH > mi.rcWork.bottom) topY = screenPt.y - menuH - 4;
        if (topY + menuH > mi.rcWork.bottom) topY = mi.rcWork.bottom - menuH - 4;
        x = std::max<int>(static_cast<int>(mi.rcWork.left) + 4, x);
        topY = std::max<int>(static_cast<int>(mi.rcWork.top) + 4, topY);
    }

    static bool regSM = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regSM) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = ShellDarkMenuProc; wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ShellBaiDarkMenu";
        RegisterClassExW(&wc);
        regSM = true;
    }

    g_shellMenu.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiDarkMenu", L"",
        WS_POPUP | WS_VISIBLE, x, topY, menuW, menuH, targetWnd, nullptr, hInst, nullptr);
    if (g_shellMenu.hwnd) {
        ApplyDarkPopupStyle(g_shellMenu.hwnd);
        if (!g_shellMenu.quickBtns.empty()) {
            g_shellMenu.hwndTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                g_shellMenu.hwnd, nullptr, hInst, nullptr);
            if (g_shellMenu.hwndTip) {
                SetWindowPos(g_shellMenu.hwndTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                for (size_t i = 0; i < g_shellMenu.quickBtns.size(); ++i) {
                    TOOLINFOW ti{sizeof(ti)}; ti.uFlags = TTF_SUBCLASS; ti.hwnd = g_shellMenu.hwnd;
                    ti.uId = static_cast<UINT_PTR>(i + 1); ti.rect = g_shellMenu.quickBtns[i].rc;
                    ti.lpszText = const_cast<wchar_t*>(g_shellMenu.quickBtns[i].tip);
                    SendMessageW(g_shellMenu.hwndTip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
                }
            }
        }
        SetForegroundWindow(g_shellMenu.hwnd);
        SetFocus(g_shellMenu.hwnd);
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
            for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) if (PtInRect(&g_shell.desktopItems[i].rc, pt)) { found = static_cast<int>(i); break; }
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
            for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) if (PtInRect(&g_shell.desktopItems[i].rc, pt)) { found = static_cast<int>(i); break; }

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
                    int cellW = (g_shell.deskIconSizeMode == 0) ? 74 : ((g_shell.deskIconSizeMode == 2) ? 108 : 88);
                    int cellH = (g_shell.deskIconSizeMode == 0) ? 74 : ((g_shell.deskIconSizeMode == 2) ? 106 : 88);
                    int screenW = GetSystemMetrics(SM_CXSCREEN) - 24;
                    int screenH = GetSystemMetrics(SM_CYSCREEN) - TASKBAR_HEIGHT - 16;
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
                            d.rc = {nx, ny, nx + cellW - 6, ny + cellH - 6};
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
                            d.rc = {ox, oy, ox + cellW - 6, oy + cellH - 6};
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
                if (d.isDir) OpenExplorerAtPath(d.path);
                else LaunchPath(d.path);
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int found = -1;
            for (size_t i = 0; i < g_shell.desktopItems.size(); ++i) if (PtInRect(&g_shell.desktopItems[i].rc, pt)) { found = static_cast<int>(i); break; }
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
                int nextSzCmd = (g_shell.deskIconSizeMode == 0) ? IDM_DESK_SIZE_MEDIUM : ((g_shell.deskIconSizeMode == 1) ? IDM_DESK_SIZE_LARGE : IDM_DESK_SIZE_SMALL);
                const wchar_t* szLbl = (g_shell.deskIconSizeMode == 0) ? L"Icon Size: Small" : ((g_shell.deskIconSizeMode == 2) ? L"Icon Size: Large" : L"Icon Size: Medium");
                rows.push_back({static_cast<UINT>(nextSzCmd), ShellMenuGlyph::Display, szLbl});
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
                        if (d.isDir) OpenExplorerAtPath(d.path); else LaunchPath(d.path);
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
                case IDM_DESK_SIZE_SMALL:
                case IDM_DESK_SIZE_MEDIUM:
                case IDM_DESK_SIZE_LARGE: {
                    g_shell.deskIconSizeMode = (LOWORD(wp) == IDM_DESK_SIZE_SMALL) ? 0 : ((LOWORD(wp) == IDM_DESK_SIZE_LARGE) ? 2 : 1);
                    WritePrivateProfileStringW(L"Desktop", L"IconSize", std::to_wstring(g_shell.deskIconSizeMode).c_str(), g_shell.iniPath.c_str());
                    LoadWallpaperAndDesktopIcons();
                    return 0;
                }
                case IDM_DESK_EMPTY_RECYCLE:
                    if (SUCCEEDED(SHEmptyRecycleBinW(hwnd, nullptr, 0))) LoadWallpaperAndDesktopIcons();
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
                int nextMode = std::clamp<int>(g_shell.deskIconSizeMode + (delta > 0 ? 1 : -1), 0, 2);
                if (nextMode != g_shell.deskIconSizeMode) {
                    g_shell.deskIconSizeMode = nextMode;
                    WritePrivateProfileStringW(L"Desktop", L"IconSize", std::to_wstring(nextMode).c_str(), g_shell.iniPath.c_str());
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
                if (d.isDir) OpenExplorerAtPath(d.path); else LaunchPath(d.path);
                return 0;
            }
            if (wp == VK_DELETE) { DeleteSelectedDesktopItems(hwnd, shift); return 0; }
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ==============================================================================
// System Tray (Shell_TrayWnd WM_COPYDATA receiver for Discord, Steam, Spotify, etc.)
// ==============================================================================
void RebuildTaskbarSlots(bool forceRebuild = true);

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
                    if (flags & NIF_MESSAGE) target->callbackMsg = data->nid.uCallbackMessage;
                    if ((flags & NIF_STATE) && cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, dwStateMask) + sizeof(DWORD)) {
                        if (data->nid.dwStateMask & NIS_HIDDEN) {
                            target->hidden = (data->nid.dwState & NIS_HIDDEN) != 0;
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
                            }
                        } else if (data->dwMessage == NIM_MODIFY) {
                            if (target->hIcon) { DestroyIcon(target->hIcon); target->hIcon = nullptr; }
                        }
                    }
                    if ((flags & NIF_TIP) && cds->cbData >= offsetof(ShellTrayData, nid) + offsetof(ShellNotifyIconData32W, szTip) + 128) {
                        target->tip.assign(data->nid.szTip, wcsnlen(data->nid.szTip, 128));
                    }
                    RebuildTaskbarSlots(true);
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

void ClearShortcuts() {
    for (auto& s : g_shell.shortcuts) if (s.hIcon) DestroyIcon(s.hIcon);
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
                SHFILEINFOW sfi{}; HICON ic = nullptr;
                if (SHGetFileInfoW(p.c_str(), FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON)) ic = sfi.hIcon;
                out.push_back(AppShortcut{fname, ToLower(fname), p.wstring(), L"", ic, true});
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
                    SHFILEINFOW sfi{}; HICON ic = nullptr;
                    if (SHGetFileInfoW(p.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON)) ic = sfi.hIcon;
                    out.push_back(AppShortcut{stem, stemLow, p.wstring(), parentFolder, ic, false});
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

void SetMasterVolume(int percent, bool* setMute = nullptr) {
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

    // Reserve taskbar space via SPI_SETWORKAREA so maximized browsers & apps stop above the taskbar even without explorer.exe
    RECT workArea{0, 0, screenW, screenH - TASKBAR_HEIGHT};
    SystemParametersInfoW(SPI_SETWORKAREA, 0, &workArea, SPIF_SENDCHANGE);

    if (g_shell.hwndDesktop) {
        SetWindowPos(g_shell.hwndDesktop, HWND_BOTTOM, 0, 0, screenW, screenH - TASKBAR_HEIGHT, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = g_shell.hwndBar;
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

void UpdateTrayStrings(bool forceAll = true) {
    SYSTEMTIME st{}; GetLocalTime(&st);
    wchar_t tBuf[32]{}, dBuf[32]{};
    swprintf_s(tBuf, L"%02u:%02u", st.wHour, st.wMinute);
    swprintf_s(dBuf, L"%02u/%02u", st.wMonth, st.wDay);
    g_shell.clockText = tBuf;
    g_shell.dateText = dBuf;

    if (forceAll || (g_shell.trayPollTick++ % 5) == 0) {
        GetMasterVolume(g_shell.volPercent, g_shell.volMuted);
        DWORD flags = 0;
        g_shell.netOnline = (InternetGetConnectedState(&flags, 0) != FALSE);
    }
}

void UpdateTaskbarTooltips() {
    if (!g_shell.hwndTooltip || !g_shell.hwndBar) return;
    int count = static_cast<int>(SendMessageW(g_shell.hwndTooltip, TTM_GETTOOLCOUNT, 0, 0));
    for (int i = count - 1; i >= 0; --i) {
        TOOLINFOW ti{sizeof(ti)}; ti.hwnd = g_shell.hwndBar; ti.uId = static_cast<UINT_PTR>(i + 1);
        SendMessageW(g_shell.hwndTooltip, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
    for (size_t i = 0; i < g_shell.slots.size(); ++i) {
        if (g_shell.slots[i].label.empty()) continue;
        TOOLINFOW ti{sizeof(ti)};
        ti.uFlags = TTF_SUBCLASS; ti.hwnd = g_shell.hwndBar; ti.uId = static_cast<UINT_PTR>(i + 1);
        ti.rect = g_shell.slots[i].rc; ti.lpszText = const_cast<wchar_t*>(g_shell.slots[i].label.c_str());
        SendMessageW(g_shell.hwndTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }
}

void RebuildTaskbarSlots(bool forceRebuild) {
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
            hwnd == g_shell.hwndCalPopup || hwnd == g_shell.hwndRunDlg || hwnd == g_shellMenu.hwnd) return TRUE;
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

    std::wstring stateKey = std::to_wstring(w) + L"|" + g_shell.clockText + L"|" + std::to_wstring(g_shell.volPercent) +
        L"|" + std::to_wstring(g_shell.volMuted) + L"|" + std::to_wstring(g_shell.netOnline) +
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
    const int iconBtnW = 38;

    if (g_shell.enableStartMenu) { g_shell.slots.push_back(BarSlot{BarSlotKind::Start, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"Start (Win)"}); x += iconBtnW + 1; }
    if (g_shell.enableQuickSearch && g_shell.showSearchBtn) { g_shell.slots.push_back(BarSlot{BarSlotKind::Search, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"Quick Search (Ctrl+Space)"}); x += iconBtnW + 1; }
    if (g_shell.showFilesBtn) { g_shell.slots.push_back(BarSlot{BarSlotKind::Files, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"ExplorerBai (Win+E)"}); x += iconBtnW + 1; }
    if (g_shell.enableClipBai && g_shell.showClipBtn) { g_shell.slots.push_back(BarSlot{BarSlotKind::Clip, {x, 0, x + iconBtnW, TASKBAR_HEIGHT}, L"ClipBai (Ctrl+Shift+B)"}); x += iconBtnW + 2; }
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
    int trayRightX = w - 12;
    if (g_shell.enableTrayFlyouts) trayRightX -= 126;
    int trayAppsW = static_cast<int>(visibleTrayIndices.size()) * 20 + 6;
    int rightLimit = trayRightX - trayAppsW;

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
        for (size_t wi = 0; wi < liveWindows.size(); ++wi) {
            if (!winMatched[wi] && matchesPinned(pin, liveWindows[wi])) {
                winMatched[wi] = true;
                bool isFg = (liveWindows[wi].hwnd == fg);
                if (!matchedHwnd || isFg) {
                    matchedHwnd = liveWindows[wi].hwnd;
                    lbl = liveWindows[wi].title;
                }
                if (isFg) anyActive = true;
            }
        }
        g_shell.slots.push_back(BarSlot{BarSlotKind::AppIcon, {x, 0, x + iconBtnW, TASKBAR_HEIGHT},
            lbl, pin.path, matchedHwnd, pin.hIcon, true, matchedHwnd != nullptr, anyActive, -1});
        x += iconBtnW + 1;
    }

    // Group remaining unpinned running windows by app (AUMID / non-generic exe / PID) so one app = one icon
    std::vector<size_t> unpinnedIndices;
    std::unordered_map<std::wstring, size_t> groupRepIdx;
    for (size_t wi = 0; wi < liveWindows.size(); ++wi) {
        if (winMatched[wi]) continue;
        const auto& lw = liveWindows[wi];
        std::wstring groupKey;
        if (!lw.aumidLower.empty()) groupKey = L"a:" + lw.aumidLower;
        else if (!lw.exeLower.empty() && !IsGenericRuntimeExe(lw.exeLower)) groupKey = L"e:" + lw.exeLower;
        else if (lw.pid != 0) groupKey = L"p:" + std::to_wstring(lw.pid);
        else groupKey = L"h:" + std::to_wstring(reinterpret_cast<uintptr_t>(lw.hwnd));

        auto git = groupRepIdx.find(groupKey);
        if (git != groupRepIdx.end()) {
            // Merge into existing representative slot (prefer active/foreground window)
            if (lw.hwnd == fg) git->second = wi;
            continue;
        }
        groupRepIdx[groupKey] = wi;
    }
    for (const auto& [k, repWi] : groupRepIdx) {
        if (std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), liveWindows[repWi].hwnd) == g_shell.runningWinOrder.end()) {
            g_shell.runningWinOrder.push_back(liveWindows[repWi].hwnd);
        }
        unpinnedIndices.push_back(repWi);
    }
    std::sort(unpinnedIndices.begin(), unpinnedIndices.end(), [&](size_t a, size_t b) {
        auto ia = std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), liveWindows[a].hwnd);
        auto ib = std::find(g_shell.runningWinOrder.begin(), g_shell.runningWinOrder.end(), liveWindows[b].hwnd);
        return ia < ib;
    });

    for (size_t wi : unpinnedIndices) {
        if (x + iconBtnW > rightLimit) break;
        const auto& lw = liveWindows[wi];
        g_shell.slots.push_back(BarSlot{BarSlotKind::AppIcon, {x, 0, x + iconBtnW, TASKBAR_HEIGHT},
            lw.title, GetCachedWindowExeInfo(lw.hwnd).first, lw.hwnd, ExtractIconForWindow(lw.hwnd), false, true, lw.hwnd == fg, -1});
        x += iconBtnW + 1;
    }

    int tx = trayRightX - 20;
    for (int i : visibleTrayIndices) {
        auto& ti = g_shell.trayIcons[static_cast<size_t>(i)];
        if (tx < x + 6) break;
        ti.rc = {tx, 0, tx + 20, TASKBAR_HEIGHT};
        std::wstring tip = ti.tip.empty() ? L"Tray App" : ti.tip;
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayApp, {tx, 0, tx + 20, TASKBAR_HEIGHT}, tip, L"", nullptr, ti.hIcon, false, false, false, i});
        tx -= 20;
    }

    g_shell.slots.push_back(BarSlot{BarSlotKind::ShowDesktop, {w - 10, 0, w, TASKBAR_HEIGHT}, L"Show Desktop"});

    if (g_shell.enableTrayFlyouts) {
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayClock, {w - 86, 0, w - 12, TASKBAR_HEIGHT}, g_shell.clockText + L" " + g_shell.dateText});
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayVol, {w - 110, 0, w - 86, TASKBAR_HEIGHT}, g_shell.volMuted ? L"Muted" : (L"Volume: " + std::to_wstring(g_shell.volPercent) + L"%")});
        g_shell.slots.push_back(BarSlot{BarSlotKind::TrayNet, {w - 134, 0, w - 110, TASKBAR_HEIGHT}, g_shell.netOnline ? L"Open Network Connections" : L"Network: Offline (Click for Connections)"});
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

    HBRUSH bgBr = CreateSolidBrush(RGB(16, 20, 28));
    FillRect(memDC, &rc, bgBr);
    DeleteObject(bgBr);

    HPEN topPen = CreatePen(PS_SOLID, 1, RGB(40, 48, 62));
    HGDIOBJ oldPen = SelectObject(memDC, topPen);
    MoveToEx(memDC, 0, 0, nullptr); LineTo(memDC, w, 0);
    SelectObject(memDC, oldPen); DeleteObject(topPen);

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
                Gdiplus::SolidBrush fill(hovered ? Gdiplus::Color(255, 42, 52, 68) : Gdiplus::Color(255, 30, 38, 52));
                Gdiplus::Pen border(hovered ? Gdiplus::Color(255, 64, 78, 100) : Gdiplus::Color(255, 40, 50, 68), 1.0f);
                g.FillPath(&fill, &hp);
                g.DrawPath(&border, &hp);
            }

            float cx = (s.rc.left + s.rc.right) * 0.5f;
            float cy = h * 0.5f;

            if (s.kind == BarSlotKind::Start) {
                Gdiplus::SolidBrush wBr(hovered ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 232, 240, 248));
                float sz = 7.2f, gap = 1.8f;
                const float ox[4] = {-sz - gap * 0.5f, gap * 0.5f, -sz - gap * 0.5f, gap * 0.5f};
                const float oy[4] = {-sz - gap * 0.5f, -sz - gap * 0.5f, gap * 0.5f, gap * 0.5f};
                for (int q = 0; q < 4; ++q) {
                    Gdiplus::GraphicsPath qp;
                    AddRoundedRectPath(qp, cx + ox[q], cy + oy[q], sz, sz, 1.5f);
                    g.FillPath(&wBr, &qp);
                }
            } else if (s.kind == BarSlotKind::Search) {
                Gdiplus::Pen p(hovered ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 220, 232, 244), 1.95f);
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
                Gdiplus::Pen p(hovered ? Gdiplus::Color(255, 64, 218, 255) : Gdiplus::Color(255, 0, 195, 245), 1.75f);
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
                    Gdiplus::Pen dPen(Gdiplus::Color(220, 0, 198, 248), 1.5f);
                    g.DrawPath(&dPen, &dp);
                }
                if (Gdiplus::Bitmap* crisp = GetCachedCrispIcon(s.hIcon, 32)) {
                    g.DrawImage(crisp, static_cast<int>(cx) - 13, static_cast<int>(cy) - 13, 26, 26);
                } else {
                    DrawIconEx(memDC, static_cast<int>(cx) - 13, static_cast<int>(cy) - 13, s.hIcon, 26, 26, 0, nullptr, DI_NORMAL);
                }
                if (s.isRunning) {
                    Gdiplus::SolidBrush ind(s.isActive ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 138, 152, 174));
                    float iw = s.isActive ? 22.0f : 11.0f;
                    Gdiplus::GraphicsPath ip;
                    AddRoundedRectPath(ip, cx - iw * 0.5f, static_cast<float>(h - 4), iw, 2.8f, 1.4f);
                    g.FillPath(&ind, &ip);
                }
            } else if (s.kind == BarSlotKind::TrayApp && s.hIcon) {
                DrawIconEx(memDC, static_cast<int>(cx) - 8, static_cast<int>(cy) - 8, s.hIcon, 16, 16, 0, nullptr, DI_NORMAL);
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
                Gdiplus::Pen p(Gdiplus::Color(255, 0, 195, 245), 1.4f);
                Gdiplus::GraphicsPath cp;
                AddRoundedRectPath(cp, ix, cy - 5.6f, 11.6f, 11.2f, 1.8f);
                g.DrawPath(&p, &cp);
                g.DrawLine(&p, ix, cy - 2.0f, ix + 11.6f, cy - 2.0f);

                SelectObject(memDC, g_shell.hSmallFont);
                SetTextColor(memDC, RGB(236, 242, 248));
                RECT tRc{s.rc.left + 19, 5, s.rc.right - 2, 22};
                RECT dRc{s.rc.left + 19, 22, s.rc.right - 2, 39};
                DrawTextW(memDC, g_shell.clockText.c_str(), -1, &tRc, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
                SetTextColor(memDC, RGB(155, 168, 185));
                DrawTextW(memDC, g_shell.dateText.c_str(), -1, &dRc, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
            } else if (s.kind == BarSlotKind::ShowDesktop) {
                Gdiplus::Pen p(hovered ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 62, 74, 94), 1.6f);
                g.DrawLine(&p, static_cast<float>(s.rc.left), 7.0f, static_cast<float>(s.rc.left), static_cast<float>(h - 7));
            }
        }
    }

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
}

void TogglePopup(HWND popup, int x, int y, int w, int h) {
    if (!popup) return;
    bool wasVisible = IsWindowVisible(popup) != FALSE;
    bool justClosed = (!wasVisible && g_shell.lastPopupHiddenHwnd == popup && (GetTickCount64() - g_shell.lastPopupHiddenTick) < 220);
    g_shell.lastPopupHiddenHwnd = nullptr;
    CloseAllPopups();
    if (!wasVisible && !justClosed) {
        HWND fg = GetForegroundWindow();
        DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD curTid = GetCurrentThreadId();
        AllowSetForegroundWindow(GetCurrentProcessId());
        bool attached = (fgTid && fgTid != curTid) ? (AttachThreadInput(curTid, fgTid, TRUE) != FALSE) : false;
        SetWindowPos(popup, HWND_TOPMOST, std::max<int>(0, x), std::max<int>(0, y), w, h, SWP_SHOWWINDOW);
        SetForegroundWindow(popup);
        if (attached) AttachThreadInput(curTid, fgTid, FALSE);
    }
}

void FreeStartMenuBackBuffer() {
    if (g_shell.startBufDC) {
        if (g_shell.startBufOld) SelectObject(g_shell.startBufDC, g_shell.startBufOld);
        DeleteDC(g_shell.startBufDC);
        g_shell.startBufDC = nullptr;
        g_shell.startBufOld = nullptr;
    }
    if (g_shell.startBufBmp) { DeleteObject(g_shell.startBufBmp); g_shell.startBufBmp = nullptr; }
    g_shell.startBufW = g_shell.startBufH = 0;
}

bool IsStartFolderExpanded(const std::wstring& folderName) {
    for (const auto& f : g_shell.expandedFolders) {
        if (_wcsicmp(f.c_str(), folderName.c_str()) == 0) return true;
    }
    return false;
}

void ToggleStartFolderExpanded(const std::wstring& folderName) {
    for (auto it = g_shell.expandedFolders.begin(); it != g_shell.expandedFolders.end(); ++it) {
        if (_wcsicmp(it->c_str(), folderName.c_str()) == 0) {
            g_shell.expandedFolders.erase(it);
            return;
        }
    }
    g_shell.expandedFolders.push_back(folderName);
}

void FilterStartApps(bool preserveScroll = false) {
    std::wstring q;
    if (g_shell.startSearchEdit) {
        int len = GetWindowTextLengthW(g_shell.startSearchEdit);
        q.resize(static_cast<size_t>(len));
        if (len > 0) GetWindowTextW(g_shell.startSearchEdit, q.data(), len + 1);
    }
    std::wstring qLow = ToLower(q);
    g_shell.startRows.clear();

    if (!qLow.empty()) {
        std::vector<int> startsWith, contains;
        for (size_t i = 0; i < g_shell.shortcuts.size(); ++i) {
            const auto& s = g_shell.shortcuts[i];
            if (s.isFolder) continue;
            size_t pos = s.nameLower.find(qLow);
            if (pos == 0) startsWith.push_back(static_cast<int>(i));
            else if (pos != std::wstring::npos) contains.push_back(static_cast<int>(i));
        }
        g_shell.startRows.push_back(StartDisplayRow{StartRowKind::Header, -1, L"SEARCH RESULTS", false, false});
        for (int idx : startsWith) g_shell.startRows.push_back(StartDisplayRow{StartRowKind::App, idx, g_shell.shortcuts[static_cast<size_t>(idx)].name, false, false});
        for (int idx : contains) g_shell.startRows.push_back(StartDisplayRow{StartRowKind::App, idx, g_shell.shortcuts[static_cast<size_t>(idx)].name, false, false});
    } else {
        wchar_t lastLetter = 0;
        bool addedAppsHdr = false;
        for (size_t i = 0; i < g_shell.shortcuts.size(); ++i) {
            const auto& s = g_shell.shortcuts[i];
            if (s.isFolder || !s.folderName.empty()) continue;
            if (!addedAppsHdr) {
                g_shell.startRows.push_back(StartDisplayRow{StartRowKind::Header, -1, L"APPS", false, false});
                addedAppsHdr = true;
            }
            wchar_t ch = s.name.empty() ? L'#' : static_cast<wchar_t>(std::towupper(s.name[0]));
            if (ch < L'A' || ch > L'Z') ch = L'#';
            if (ch != lastLetter) {
                lastLetter = ch;
                g_shell.startRows.push_back(StartDisplayRow{StartRowKind::Header, -1, std::wstring(1, ch), false, false});
            }
            g_shell.startRows.push_back(StartDisplayRow{StartRowKind::App, static_cast<int>(i), s.name, false, false});
        }

        bool addedFoldersHdr = false;
        for (size_t i = 0; i < g_shell.shortcuts.size(); ++i) {
            const auto& f = g_shell.shortcuts[i];
            if (!f.isFolder) continue;

            std::vector<int> children;
            for (size_t j = 0; j < g_shell.shortcuts.size(); ++j) {
                const auto& c = g_shell.shortcuts[j];
                if (!c.isFolder && !c.folderName.empty() && _wcsicmp(c.folderName.c_str(), f.name.c_str()) == 0) {
                    children.push_back(static_cast<int>(j));
                }
            }
            if (children.empty()) continue;

            if (!addedFoldersHdr) {
                g_shell.startRows.push_back(StartDisplayRow{StartRowKind::Header, -1, L"FOLDERS", false, false});
                addedFoldersHdr = true;
            }
            bool exp = IsStartFolderExpanded(f.name);
            g_shell.startRows.push_back(StartDisplayRow{StartRowKind::Folder, static_cast<int>(i), f.name, exp, false});
            if (exp) {
                for (int cIdx : children) {
                    g_shell.startRows.push_back(StartDisplayRow{StartRowKind::App, cIdx, g_shell.shortcuts[static_cast<size_t>(cIdx)].name, false, true});
                }
            }
        }
    }

    const int maxVisible = 13;
    int maxScroll = std::max<int>(0, static_cast<int>(g_shell.startRows.size()) - maxVisible);
    if (!preserveScroll) {
        g_shell.startScroll = 0;
        g_shell.startSelectedIdx = -1;
        for (size_t i = 0; i < g_shell.startRows.size(); ++i) {
            if (g_shell.startRows[i].kind != StartRowKind::Header) { g_shell.startSelectedIdx = static_cast<int>(i); break; }
        }
    } else {
        g_shell.startScroll = std::clamp<int>(g_shell.startScroll, 0, maxScroll);
        if (g_shell.startSelectedIdx >= static_cast<int>(g_shell.startRows.size())) {
            g_shell.startSelectedIdx = std::max<int>(0, static_cast<int>(g_shell.startRows.size()) - 1);
        }
    }
    if (g_shell.hwndStartPopup) InvalidateRect(g_shell.hwndStartPopup, nullptr, FALSE);
}

void ActivateStartRow(int rowIdx) {
    if (rowIdx < 0 || static_cast<size_t>(rowIdx) >= g_shell.startRows.size()) return;
    const auto& row = g_shell.startRows[static_cast<size_t>(rowIdx)];
    if (row.kind == StartRowKind::Header || row.shortcutIdx < 0 || static_cast<size_t>(row.shortcutIdx) >= g_shell.shortcuts.size()) return;
    const auto& sc = g_shell.shortcuts[static_cast<size_t>(row.shortcutIdx)];
    if (row.kind == StartRowKind::Folder) {
        ToggleStartFolderExpanded(sc.name);
        FilterStartApps(true);
    } else {
        std::wstring target = sc.path;
        CloseAllPopups();
        LaunchPath(target);
    }
}

void PaintStartMenu(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.startBufDC || g_shell.startBufW != w || g_shell.startBufH != h) {
        FreeStartMenuBackBuffer();
        g_shell.startBufDC = CreateCompatibleDC(hdc);
        g_shell.startBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.startBufOld = SelectObject(g_shell.startBufDC, g_shell.startBufBmp);
        g_shell.startBufW = w;
        g_shell.startBufH = h;
    }
    HDC mem = g_shell.startBufDC;

    HBRUSH bg = CreateSolidBrush(RGB(18, 22, 30));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    RECT railRc{0, 0, 48, h};
    HBRUSH railBr = CreateSolidBrush(RGB(13, 16, 22));
    FillRect(mem, &railRc, railBr);
    DeleteObject(railBr);

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_shell.hSmallFont);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_shell.startRail.size(); ++i) {
            const auto& rb = g_shell.startRail[i];
            bool hov = (static_cast<int>(i) == g_shell.startHoverRail);
            if (hov) {
                HBRUSH hb = CreateSolidBrush(RGB(34, 44, 60));
                HPEN hp = CreatePen(PS_SOLID, 1, RGB(52, 66, 88));
                HGDIOBJ ob = SelectObject(mem, hb), op = SelectObject(mem, hp);
                RoundRect(mem, rb.rc.left + 3, rb.rc.top + 2, rb.rc.right - 3, rb.rc.bottom - 2, 10, 10);
                SelectObject(mem, ob); SelectObject(mem, op);
                DeleteObject(hb); DeleteObject(hp);
            }
            float cx = (rb.rc.left + rb.rc.right) * 0.5f;
            float cy = (rb.rc.top + rb.rc.bottom) * 0.5f;
            Gdiplus::Color col = hov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 212, 224, 238);
            if (rb.id == 8) col = hov ? Gdiplus::Color(255, 248, 96, 108) : Gdiplus::Color(255, 224, 134, 140);

            Gdiplus::Pen pen(col, 1.75f);
            pen.SetStartCap(Gdiplus::LineCapRound);
            pen.SetEndCap(Gdiplus::LineCapRound);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            Gdiplus::SolidBrush fillBr(col);

            switch (rb.id) {
                case 1: {
                    Gdiplus::Color fCol = hov ? Gdiplus::Color(255, 255, 214, 96) : Gdiplus::Color(255, 238, 194, 76);
                    Gdiplus::SolidBrush fb(fCol);
                    g.FillRectangle(&fb, cx - 7.5f, cy - 5.5f, 6.0f, 3.0f);
                    g.FillRectangle(&fb, cx - 7.5f, cy - 3.0f, 15.0f, 9.0f);
                    break;
                }
                case 2:
                    g.DrawRectangle(&pen, cx - 6.5f, cy - 6.5f, 5.0f, 5.0f);
                    g.DrawRectangle(&pen, cx + 1.5f, cy - 6.5f, 5.0f, 5.0f);
                    g.DrawRectangle(&pen, cx - 6.5f, cy + 1.5f, 5.0f, 5.0f);
                    g.DrawRectangle(&pen, cx + 1.5f, cy + 1.5f, 5.0f, 5.0f);
                    break;
                case 3:
                    g.DrawLine(&pen, cx - 7.0f, cy - 3.5f, cx + 7.0f, cy - 3.5f);
                    g.DrawLine(&pen, cx - 7.0f, cy + 3.5f, cx + 7.0f, cy + 3.5f);
                    g.FillEllipse(&fillBr, cx - 4.0f, cy - 6.2f, 5.4f, 5.4f);
                    g.FillEllipse(&fillBr, cx - 1.2f, cy + 0.8f, 5.4f, 5.4f);
                    break;
                case 4: {
                    Gdiplus::PointF pts[6] = {
                        {cx - 7.5f, cy + 0.5f}, {cx - 3.8f, cy + 0.5f}, {cx - 1.2f, cy - 5.5f},
                        {cx + 1.8f, cy + 5.5f}, {cx + 4.4f, cy + 0.5f}, {cx + 7.5f, cy + 0.5f}
                    };
                    g.DrawLines(&pen, pts, 6);
                    break;
                }
                case 5: {
                    g.DrawRectangle(&pen, cx - 7.5f, cy - 5.5f, 15.0f, 11.0f);
                    Gdiplus::PointF chev[3] = {{cx - 4.5f, cy - 2.5f}, {cx - 1.5f, cy + 0.0f}, {cx - 4.5f, cy + 2.5f}};
                    g.DrawLines(&pen, chev, 3);
                    g.DrawLine(&pen, cx + 0.5f, cy + 2.5f, cx + 4.5f, cy + 2.5f);
                    break;
                }
                case 6:
                    g.DrawArc(&pen, cx - 3.5f, cy - 7.5f, 7.0f, 7.0f, 180.0f, 180.0f);
                    g.DrawRectangle(&pen, cx - 5.5f, cy - 2.0f, 11.0f, 8.0f);
                    break;
                case 7: {
                    g.DrawArc(&pen, cx - 6.0f, cy - 6.0f, 12.0f, 12.0f, 35.0f, 290.0f);
                    Gdiplus::PointF head[3] = {{cx + 2.2f, cy - 6.2f}, {cx + 5.8f, cy - 3.0f}, {cx + 1.8f, cy - 2.0f}};
                    g.DrawLines(&pen, head, 3);
                    break;
                }
                case 8:
                    g.DrawArc(&pen, cx - 6.0f, cy - 5.0f, 12.0f, 12.0f, -55.0f, 290.0f);
                    g.DrawLine(&pen, cx, cy - 7.5f, cx, cy - 0.5f);
                    break;
            }
        }

        const int rowH = 30;
        const int listTop = 46;
        const int listRight = w - 16;
        const int maxVisible = (h - listTop - 8) / rowH;

        for (int i = 0; i < maxVisible; ++i) {
            int idx = g_shell.startScroll + i;
            if (idx < 0 || static_cast<size_t>(idx) >= g_shell.startRows.size()) break;
            const auto& row = g_shell.startRows[static_cast<size_t>(idx)];
            RECT rowRc{56, listTop + i * rowH, listRight, listTop + (i + 1) * rowH - 2};

            if (row.kind == StartRowKind::Header) {
                SelectObject(mem, g_shell.hBoldFont);
                SetTextColor(mem, RGB(0, 184, 230));
                RECT hdrRc{rowRc.left + 6, rowRc.top + 4, rowRc.right, rowRc.bottom};
                DrawTextW(mem, row.label.c_str(), -1, &hdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                continue;
            }

            bool isSel = (idx == g_shell.startSelectedIdx);
            bool isHov = (i == g_shell.startHoverApp);
            if (isSel || isHov) {
                Gdiplus::GraphicsPath rp;
                AddRoundedRectPath(rp, static_cast<float>(rowRc.left), static_cast<float>(rowRc.top),
                    static_cast<float>(rowRc.right - rowRc.left), static_cast<float>(rowRc.bottom - rowRc.top), 6.0f);
                Gdiplus::SolidBrush hb(isSel ? Gdiplus::Color(255, 38, 50, 68) : Gdiplus::Color(255, 29, 37, 50));
                g.FillPath(&hb, &rp);
                if (isSel) {
                    Gdiplus::SolidBrush ac(Gdiplus::Color(255, 0, 198, 248));
                    g.FillRectangle(&ac, static_cast<float>(rowRc.left), static_cast<float>(rowRc.top + 5), 3.0f, static_cast<float>(rowRc.bottom - rowRc.top - 10));
                }
            }

            int indent = row.indented ? 18 : 0;
            HICON ic = (row.shortcutIdx >= 0 && static_cast<size_t>(row.shortcutIdx) < g_shell.shortcuts.size())
                       ? g_shell.shortcuts[static_cast<size_t>(row.shortcutIdx)].hIcon : nullptr;
            if (ic) DrawIconEx(mem, rowRc.left + 8 + indent, rowRc.top + 6, ic, 16, 16, 0, nullptr, DI_NORMAL);

            SelectObject(mem, g_shell.hFont);
            SetTextColor(mem, row.kind == StartRowKind::Folder ? RGB(242, 208, 114) : RGB(236, 242, 248));
            RECT tr{rowRc.left + 30 + indent, rowRc.top, rowRc.right - (row.kind == StartRowKind::Folder ? 24 : 6), rowRc.bottom};
            DrawTextW(mem, row.label.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

            if (row.kind == StartRowKind::Folder) {
                Gdiplus::Pen chevPen(Gdiplus::Color(255, 148, 164, 186), 1.6f);
                chevPen.SetStartCap(Gdiplus::LineCapRound); chevPen.SetEndCap(Gdiplus::LineCapRound);
                float cx = static_cast<float>(rowRc.right - 12);
                float cy = (rowRc.top + rowRc.bottom) * 0.5f;
                if (row.expanded) {
                    Gdiplus::PointF pts[3] = {{cx - 3.5f, cy - 1.5f}, {cx, cy + 2.5f}, {cx + 3.5f, cy - 1.5f}};
                    g.DrawLines(&chevPen, pts, 3);
                } else {
                    Gdiplus::PointF pts[3] = {{cx - 1.5f, cy - 3.5f}, {cx + 2.5f, cy}, {cx - 1.5f, cy + 3.5f}};
                    g.DrawLines(&chevPen, pts, 3);
                }
            }
        }

        int totalRows = static_cast<int>(g_shell.startRows.size());
        int trackTop = listTop, trackH = h - listTop - 10;
        if (totalRows > maxVisible && trackH > 30) {
            int maxScroll = totalRows - maxVisible;
            int thumbH = std::clamp<int>((maxVisible * trackH) / totalRows, 28, std::min<int>(96, trackH / 2));
            int span = std::max<int>(1, trackH - thumbH);
            int thumbY = trackTop + (std::clamp<int>(g_shell.startScroll, 0, maxScroll) * span) / std::max<int>(1, maxScroll);
            g_shell.startThumbTop = thumbY;
            g_shell.startThumbH = thumbH;

            float barW = (g_shell.startScrollHover || g_shell.startScrollDrag) ? 6.0f : 4.0f;
            float barX = static_cast<float>(w - 8) - barW * 0.5f;
            Gdiplus::Color sbCol = g_shell.startScrollDrag ? Gdiplus::Color(255, 0, 198, 248)
                                 : (g_shell.startScrollHover ? Gdiplus::Color(255, 118, 136, 162) : Gdiplus::Color(255, 66, 78, 98));
            Gdiplus::SolidBrush sbBr(sbCol);
            Gdiplus::GraphicsPath sp;
            AddRoundedRectPath(sp, barX, static_cast<float>(thumbY), barW, static_cast<float>(thumbH), barW * 0.5f);
            g.FillPath(&sbBr, &sp);
        } else {
            g_shell.startThumbH = 0;
        }
    }

    HPEN border = CreatePen(PS_SOLID, 1, RGB(52, 64, 82));
    HGDIOBJ op = SelectObject(mem, border), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(border);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK StartPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyDarkPopupStyle(hwnd);
            g_shell.startSearchEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                58, 10, 270, 26, hwnd, ToMenuId(ID_START_SEARCH), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(g_shell.startSearchEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(g_shell.startSearchEdit, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Type to search apps..."));

            g_shell.startRail = {
                {1, L"EXP", L"ExplorerBai", {2, 12, 46, 52}},
                {2, L"REG", L"RegBai",      {2, 56, 46, 96}},
                {3, L"HUB", L"ShellBai Hub",{2, 100, 46, 140}},
                {4, L"TSK", L"Task Manager",{2, 144, 46, 184}},
                {5, L"CMD", L"Terminal",    {2, 188, 46, 228}},
                {6, L"LCK", L"Lock PC",     {2, 326, 46, 366}},
                {7, L"RST", L"Restart",     {2, 370, 46, 410}},
                {8, L"PWR", L"Shut Down",   {2, 414, 46, 454}},
            };
            g_shell.hwndStartTooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (g_shell.hwndStartTooltip) {
                SetWindowPos(g_shell.hwndStartTooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                for (size_t i = 0; i < g_shell.startRail.size(); ++i) {
                    TOOLINFOW ti{sizeof(ti)};
                    ti.uFlags = TTF_SUBCLASS; ti.hwnd = hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
                    ti.rect = g_shell.startRail[i].rc; ti.lpszText = const_cast<wchar_t*>(g_shell.startRail[i].tip);
                    SendMessageW(g_shell.hwndStartTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
                }
            }
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintStartMenu(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }
        case WM_CTLCOLOREDIT: return HandleDarkCtlColor(msg, wp);
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_START_SEARCH && HIWORD(wp) == EN_CHANGE) { FilterStartApps(false); return 0; }
            if (g_shell.startCtxShortcutIdx >= 0 && static_cast<size_t>(g_shell.startCtxShortcutIdx) < g_shell.shortcuts.size()) {
                const auto& sc = g_shell.shortcuts[static_cast<size_t>(g_shell.startCtxShortcutIdx)];
                if (id == IDM_START_ITEM_RUN_ADMIN) {
                    std::wstring target = sc.path;
                    CloseAllPopups();
                    ShellExecuteW(g_shell.hwndBar, L"runas", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                if (id == IDM_START_ITEM_PIN) {
                    AddPinnedItemFromPath(sc.path);
                    SavePinnedAppsToIni();
                    RebuildTaskbarSlots(true);
                    return 0;
                }
                if (id == IDM_START_ITEM_OPEN_DIR) {
                    std::wstring target = sc.isFolder ? sc.path : fs::path(sc.path).parent_path().wstring();
                    CloseAllPopups();
                    OpenExplorerAtPath(target);
                    return 0;
                }
            }
            break;
        }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int maxScroll = std::max<int>(0, static_cast<int>(g_shell.startRows.size()) - 13);
            g_shell.startScroll = std::clamp<int>(g_shell.startScroll - (delta > 0 ? 3 : -3), 0, maxScroll);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT rc{}; GetClientRect(hwnd, &rc);
            if (pt.x >= rc.right - 14 && pt.y >= 46 && g_shell.startThumbH > 0) {
                int maxScroll = std::max<int>(1, static_cast<int>(g_shell.startRows.size()) - 13);
                int trackH = rc.bottom - 56;
                int span = std::max<int>(1, trackH - g_shell.startThumbH);
                if (pt.y >= g_shell.startThumbTop && pt.y <= g_shell.startThumbTop + g_shell.startThumbH) {
                    g_shell.startScrollDrag = true;
                    g_shell.startScrollDragOff = pt.y - g_shell.startThumbTop;
                    SetCapture(hwnd);
                } else {
                    int targetY = std::clamp<int>(pt.y - 46 - g_shell.startThumbH / 2, 0, span);
                    g_shell.startScroll = (targetY * maxScroll) / span;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT rc{}; GetClientRect(hwnd, &rc);
            if (g_shell.startScrollDrag && g_shell.startThumbH > 0) {
                int maxScroll = std::max<int>(1, static_cast<int>(g_shell.startRows.size()) - 13);
                int trackH = rc.bottom - 56;
                int span = std::max<int>(1, trackH - g_shell.startThumbH);
                int y = std::clamp<int>(pt.y - g_shell.startScrollDragOff - 46, 0, span);
                g_shell.startScroll = (y * maxScroll) / span;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int hr = -1, ha = -1;
            bool sbHov = (pt.x >= rc.right - 14 && pt.y >= 46 && g_shell.startThumbH > 0);
            for (size_t i = 0; i < g_shell.startRail.size(); ++i) if (PtInRect(&g_shell.startRail[i].rc, pt)) { hr = static_cast<int>(i); break; }
            if (pt.x >= 56 && pt.x < rc.right - 14 && pt.y >= 46) ha = (pt.y - 46) / 30;
            if (hr != g_shell.startHoverRail || ha != g_shell.startHoverApp || sbHov != g_shell.startScrollHover) {
                g_shell.startHoverRail = hr; g_shell.startHoverApp = ha; g_shell.startScrollHover = sbHov;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (!g_shell.startScrollDrag && (g_shell.startHoverRail != -1 || g_shell.startHoverApp != -1 || g_shell.startScrollHover)) {
                g_shell.startHoverRail = -1; g_shell.startHoverApp = -1; g_shell.startScrollHover = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP: {
            if (g_shell.startScrollDrag) {
                g_shell.startScrollDrag = false;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT rc{}; GetClientRect(hwnd, &rc);
            for (const auto& rb : g_shell.startRail) {
                if (PtInRect(&rb.rc, pt)) {
                    CloseAllPopups();
                    switch (rb.id) {
                        case 1: OpenExplorerWindow(); break;
                        case 2: OpenRegWindow(); break;
                        case 3: OpenHubWindow(false); break;
                        case 4: LaunchPath(L"taskmgr.exe"); break;
                        case 5: LaunchTerminalAtProfile(); break;
                        case 6: LockWorkStation(); break;
                        case 7: LaunchPath(L"shutdown.exe", L"/r /t 0"); break;
                        case 8: LaunchPath(L"shutdown.exe", L"/s /t 0"); break;
                    }
                    return 0;
                }
            }
            if (pt.x >= 56 && pt.x < rc.right - 14 && pt.y >= 46) {
                int idx = g_shell.startScroll + (pt.y - 46) / 30;
                ActivateStartRow(idx);
                return 0;
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT rc{}; GetClientRect(hwnd, &rc);
            if (pt.x >= 56 && pt.x < rc.right - 14 && pt.y >= 46) {
                int idx = g_shell.startScroll + (pt.y - 46) / 30;
                if (idx >= 0 && static_cast<size_t>(idx) < g_shell.startRows.size()) {
                    const auto& row = g_shell.startRows[static_cast<size_t>(idx)];
                    if (row.kind != StartRowKind::Header && row.shortcutIdx >= 0) {
                        g_shell.startCtxShortcutIdx = row.shortcutIdx;
                        POINT scr{}; GetCursorPos(&scr);
                        HMENU m = CreatePopupMenu();
                        if (row.kind == StartRowKind::App) {
                            AppendMenuW(m, MF_STRING, IDM_START_ITEM_RUN_ADMIN, L"Run as Administrator");
                            AppendMenuW(m, MF_STRING, IDM_START_ITEM_PIN, L"Pin to Taskbar");
                        }
                        AppendMenuW(m, MF_STRING, IDM_START_ITEM_OPEN_DIR, L"Open Folder in ExplorerBai");
                        UINT chosen = TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, scr.x, scr.y, 0, hwnd, nullptr);
                        DestroyMenu(m);
                        if (chosen) SendMessageW(hwnd, WM_COMMAND, static_cast<WPARAM>(chosen), 0);
                        return 0;
                    }
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (g_shell.startScrollDrag) { g_shell.startScrollDrag = false; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                g_shell.lastPopupHiddenHwnd = hwnd;
                g_shell.lastPopupHiddenTick = GetTickCount64();
                ShowWindow(hwnd, SW_HIDE);
            }
            return 0;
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
            ApplyDarkPopupStyle(hwnd);
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            g_shell.searchEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 10, 10, 360, 26, hwnd, ToMenuId(ID_SEARCH_INPUT), hInst, nullptr);
            SendMessageW(g_shell.searchEdit, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"Type to search apps & shortcuts..."));
            g_shell.searchList = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOTIFY, 10, 44, 360, 286, hwnd, ToMenuId(ID_SEARCH_LIST), hInst, nullptr);
            SendMessageW(g_shell.searchEdit, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SendMessageW(g_shell.searchList, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
            SetWindowTheme(g_shell.searchList, L"DarkMode_Explorer", nullptr);
            return 0;
        }
        case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: return HandleDarkCtlColor(msg, wp);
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
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) { g_shell.lastPopupHiddenHwnd = hwnd; g_shell.lastPopupHiddenTick = GetTickCount64(); ShowWindow(hwnd, SW_HIDE); } return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK ClipPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyDarkPopupStyle(hwnd);
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"ClipBai History (Click / Enter to Auto-Paste)", WS_CHILD | WS_VISIBLE, 10, 8, 340, 18, hwnd, nullptr, hInst, nullptr);
            g_shell.clipList = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOTIFY, 10, 30, 340, 240, hwnd, ToMenuId(ID_CLIP_LIST), hInst, nullptr);
            HWND bCopy = CreateWindowExW(0, L"BUTTON", L"Paste Selected", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 10, 278, 110, 26, hwnd, ToMenuId(ID_CLIP_COPY), hInst, nullptr);
            HWND bPin = CreateWindowExW(0, L"BUTTON", L"Pin / Unpin", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 128, 278, 100, 26, hwnd, ToMenuId(ID_CLIP_PIN), hInst, nullptr);
            HWND bClr = CreateWindowExW(0, L"BUTTON", L"Clear Unpinned", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 236, 278, 114, 26, hwnd, ToMenuId(ID_CLIP_CLEAR), hInst, nullptr);
            for (HWND c : {lbl, g_shell.clipList, bCopy, bPin, bClr}) { SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE); SetWindowTheme(c, L"DarkMode_Explorer", nullptr); }
            return 0;
        }
        case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: return HandleDarkCtlColor(msg, wp);
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if ((id == ID_CLIP_LIST && HIWORD(wp) == LBN_DBLCLK) || id == ID_CLIP_COPY) {
                int sel = static_cast<int>(SendMessageW(g_shell.clipList, LB_GETCURSEL, 0, 0));
                if (sel >= 0 && static_cast<size_t>(sel) < g_shell.clips.size()) PasteClipToPreviousWindow(static_cast<size_t>(sel));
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
                RefreshClipListUI(); return 0;
            }
            break;
        }
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) { g_shell.lastPopupHiddenHwnd = hwnd; g_shell.lastPopupHiddenTick = GetTickCount64(); ShowWindow(hwnd, SW_HIDE); } return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ClearAppAudioSessions() {
    for (auto& s : g_shell.audioSessions) {
        if (s.pVol) { s.pVol->Release(); s.pVol = nullptr; }
        if (s.ownsIcon && s.hIcon) { DestroyIcon(s.hIcon); s.hIcon = nullptr; }
    }
    g_shell.audioSessions.clear();
}

void RefreshAppAudioSessions() {
    ClearAppAudioSessions();
    IMMDeviceEnumerator* pEnum = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) || !pEnum) return;
    IMMDevice* pDev = nullptr;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDev)) && pDev) {
        IAudioSessionManager2* pMgr = nullptr;
        if (SUCCEEDED(pDev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pMgr))) && pMgr) {
            IAudioSessionEnumerator* pSessEnum = nullptr;
            if (SUCCEEDED(pMgr->GetSessionEnumerator(&pSessEnum)) && pSessEnum) {
                int count = 0;
                pSessEnum->GetCount(&count);
                for (int i = 0; i < count && g_shell.audioSessions.size() < 5; ++i) {
                    IAudioSessionControl* pCtrl = nullptr;
                    if (FAILED(pSessEnum->GetSession(i, &pCtrl)) || !pCtrl) continue;
                    AudioSessionState st = AudioSessionStateInactive;
                    pCtrl->GetState(&st);
                    if (st != AudioSessionStateExpired) {
                        IAudioSessionControl2* pCtrl2 = nullptr;
                        if (SUCCEEDED(pCtrl->QueryInterface(__uuidof(IAudioSessionControl2), reinterpret_cast<void**>(&pCtrl2))) && pCtrl2) {
                            DWORD pid = 0;
                            if (pCtrl2->IsSystemSoundsSession() != S_OK && SUCCEEDED(pCtrl2->GetProcessId(&pid)) && pid != 0) {
                                bool dup = false;
                                for (const auto& ex : g_shell.audioSessions) {
                                    if (ex.pid == pid) { dup = true; break; }
                                }
                                if (!dup) {
                                    ISimpleAudioVolume* pSimple = nullptr;
                                    if (SUCCEEDED(pCtrl->QueryInterface(__uuidof(ISimpleAudioVolume), reinterpret_cast<void**>(&pSimple))) && pSimple) {
                                        float scalar = 1.0f; BOOL muted = FALSE;
                                        pSimple->GetMasterVolume(&scalar);
                                        pSimple->GetMute(&muted);

                                        std::wstring exePath;
                                        if (HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                                            wchar_t buf[MAX_PATH]{};
                                            DWORD sz = MAX_PATH;
                                            if (QueryFullProcessImageNameW(hProc, 0, buf, &sz)) exePath = buf;
                                            CloseHandle(hProc);
                                        }

                                        std::wstring dispName;
                                        if (!exePath.empty()) dispName = fs::path(exePath).stem().wstring();
                                        if (dispName.empty()) {
                                            LPWSTR rawName = nullptr;
                                            if (SUCCEEDED(pCtrl->GetDisplayName(&rawName)) && rawName) {
                                                if (rawName[0] && rawName[0] != L'@') dispName = rawName;
                                                CoTaskMemFree(rawName);
                                            }
                                        }
                                        if (dispName.empty()) dispName = L"App #" + std::to_wstring(pid);

                                        HICON ic = nullptr;
                                        bool owns = false;
                                        if (!exePath.empty()) {
                                            SHFILEINFOW sfi{};
                                            if (SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON)) {
                                                ic = sfi.hIcon;
                                                owns = (ic != nullptr);
                                            }
                                        }

                                        AppAudioSession entry{};
                                        entry.pid = pid;
                                        entry.name = std::move(dispName);
                                        entry.hIcon = ic;
                                        entry.ownsIcon = owns;
                                        entry.percent = std::clamp<int>(static_cast<int>(scalar * 100.0f + 0.5f), 0, 100);
                                        entry.muted = (muted != FALSE);
                                        entry.pVol = pSimple;
                                        g_shell.audioSessions.push_back(std::move(entry));
                                    }
                                }
                            }
                            pCtrl2->Release();
                        }
                    }
                    pCtrl->Release();
                }
                pSessEnum->Release();
            }
            pMgr->Release();
        }
        pDev->Release();
    }
    pEnum->Release();
}

void RefreshAudioOutputDevices() {
    g_shell.audioDevices.clear();
    IMMDeviceEnumerator* pEnum = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&pEnum))) || !pEnum) return;

    std::wstring defId;
    IMMDevice* pDef = nullptr;
    if (SUCCEEDED(pEnum->GetDefaultAudioEndpoint(eRender, eConsole, &pDef)) && pDef) {
        LPWSTR idStr = nullptr;
        if (SUCCEEDED(pDef->GetId(&idStr)) && idStr) { defId = idStr; CoTaskMemFree(idStr); }
        pDef->Release();
    }

    IMMDeviceCollection* pCol = nullptr;
    if (SUCCEEDED(pEnum->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &pCol)) && pCol) {
        UINT cnt = 0;
        pCol->GetCount(&cnt);
        for (UINT i = 0; i < cnt && i < 12; ++i) {
            IMMDevice* pDev = nullptr;
            if (SUCCEEDED(pCol->Item(i, &pDev)) && pDev) {
                LPWSTR idStr = nullptr;
                if (SUCCEEDED(pDev->GetId(&idStr)) && idStr) {
                    std::wstring devId = idStr;
                    CoTaskMemFree(idStr);
                    std::wstring friendly = L"Audio Output";
                    IPropertyStore* pProps = nullptr;
                    if (SUCCEEDED(pDev->OpenPropertyStore(STGM_READ, &pProps)) && pProps) {
                        PROPVARIANT pv{};
                        PropVariantInit(&pv);
                        if (SUCCEEDED(pProps->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
                            friendly = pv.pwszVal;
                        }
                        PropVariantClear(&pv);
                        pProps->Release();
                    }
                    g_shell.audioDevices.push_back(AudioOutputDevice{devId, friendly, _wcsicmp(devId.c_str(), defId.c_str()) == 0});
                }
                pDev->Release();
            }
        }
        pCol->Release();
    }
    pEnum->Release();
}

void CycleAudioOutputDevice(HWND volHwnd) {
    if (g_shell.audioDevices.size() < 2) return;
    size_t cur = 0;
    for (size_t i = 0; i < g_shell.audioDevices.size(); ++i) {
        if (g_shell.audioDevices[i].isDefault) { cur = i; break; }
    }
    size_t next = (cur + 1) % g_shell.audioDevices.size();
    const std::wstring& nextId = g_shell.audioDevices[next].id;

    CLSID clsidPolicy{};
    if (SUCCEEDED(CLSIDFromString(L"{870af99c-171d-4f9e-af0d-e63df40c2bc9}", &clsidPolicy))) {
        IPolicyConfig* pPolicy = nullptr;
        if (SUCCEEDED(CoCreateInstance(clsidPolicy, nullptr, CLSCTX_ALL, __uuidof(IPolicyConfig), reinterpret_cast<void**>(&pPolicy))) && pPolicy) {
            pPolicy->SetDefaultEndpoint(nextId.c_str(), eConsole);
            pPolicy->SetDefaultEndpoint(nextId.c_str(), eMultimedia);
            pPolicy->SetDefaultEndpoint(nextId.c_str(), eCommunications);
            pPolicy->Release();
        }
    }

    ReleaseCachedAudioEndpoint();
    GetMasterVolume(g_shell.volPercent, g_shell.volMuted);
    RefreshAudioOutputDevices();
    RefreshAppAudioSessions();
    RefreshTaskbarVolumeOnly();
    if (volHwnd && IsWindow(volHwnd)) {
        RECT vr{}; GetWindowRect(volHwnd, &vr);
        int newH = 78 + (g_shell.audioDevices.size() > 0 ? 30 : 0) + (g_shell.audioSessions.empty() ? 0 : (20 + static_cast<int>(g_shell.audioSessions.size()) * 48 + 8));
        SetWindowPos(volHwnd, HWND_TOPMOST, vr.left, vr.bottom - newH, vr.right - vr.left, newH, SWP_NOACTIVATE);
        InvalidateRect(volHwnd, nullptr, FALSE);
    }
}

int ComputeVolumeFlyoutHeight() {
    int devH = g_shell.audioDevices.empty() ? 0 : 30;
    int appH = g_shell.audioSessions.empty() ? 0 : (20 + static_cast<int>(g_shell.audioSessions.size()) * 48 + 8);
    return 78 + devH + appH;
}

void DrawSpeakerGlyph(Gdiplus::Graphics& g, float cx, float cy, float scale, int pct, bool muted) {
    Gdiplus::Color col = muted ? Gdiplus::Color(255, 238, 100, 110) : Gdiplus::Color(255, 226, 236, 248);
    Gdiplus::SolidBrush sb(col);
    Gdiplus::PointF spk[6] = {
        {cx - 7.5f * scale, cy - 2.6f * scale}, {cx - 4.0f * scale, cy - 2.6f * scale}, {cx + 0.8f * scale, cy - 6.4f * scale},
        {cx + 0.8f * scale, cy + 6.4f * scale}, {cx - 4.0f * scale, cy + 2.6f * scale}, {cx - 7.5f * scale, cy + 2.6f * scale}
    };
    g.FillPolygon(&sb, spk, 6);
    Gdiplus::Pen spPen(col, 1.5f * scale);
    spPen.SetStartCap(Gdiplus::LineCapRound); spPen.SetEndCap(Gdiplus::LineCapRound);
    if (muted) {
        g.DrawLine(&spPen, cx + 3.2f * scale, cy - 2.8f * scale, cx + 8.0f * scale, cy + 2.8f * scale);
        g.DrawLine(&spPen, cx + 8.0f * scale, cy - 2.8f * scale, cx + 3.2f * scale, cy + 2.8f * scale);
    } else {
        if (pct > 0) g.DrawArc(&spPen, cx - 0.2f * scale, cy - 3.6f * scale, 5.6f * scale, 7.2f * scale, -48.0f, 96.0f);
        if (pct > 45) g.DrawArc(&spPen, cx + 0.6f * scale, cy - 6.2f * scale, 7.8f * scale, 12.4f * scale, -52.0f, 104.0f);
    }
}

void PaintVolumeFlyout(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(18, 22, 30));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    int devOff = g_shell.audioDevices.empty() ? 0 : 30;
    SetBkMode(mem, TRANSPARENT);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        // One-click Audio Output Device Switcher Pill at top
        if (!g_shell.audioDevices.empty()) {
            std::wstring devName = g_shell.audioDevices.front().name;
            for (const auto& d : g_shell.audioDevices) if (d.isDefault) { devName = d.name; break; }
            bool canSwitch = g_shell.audioDevices.size() > 1;
            Gdiplus::GraphicsPath dp;
            AddRoundedRectPath(dp, 12.0f, 8.0f, static_cast<float>(w - 24), 24.0f, 6.0f);
            Gdiplus::SolidBrush dBg((canSwitch && g_shell.volHoverDevice) ? Gdiplus::Color(255, 40, 50, 68) : Gdiplus::Color(255, 26, 32, 44));
            Gdiplus::Pen dBd((canSwitch && g_shell.volHoverDevice) ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 44, 54, 72), 1.0f);
            g.FillPath(&dBg, &dp);
            g.DrawPath(&dBd, &dp);

            SelectObject(mem, g_shell.hSmallFont);
            SetTextColor(mem, RGB(224, 234, 246));
            RECT devRc{20, 8, w - (canSwitch ? 34 : 20), 32};
            DrawTextW(mem, devName.c_str(), -1, &devRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            if (canSwitch) {
                Gdiplus::Pen swP(g_shell.volHoverDevice ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 140, 156, 178), 1.4f);
                swP.SetStartCap(Gdiplus::LineCapRound); swP.SetEndCap(Gdiplus::LineCapRound);
                float sx = static_cast<float>(w - 24), sy = 20.0f;
                g.DrawLine(&swP, sx - 4.0f, sy - 2.2f, sx + 4.0f, sy - 2.2f);
                g.DrawLine(&swP, sx + 1.8f, sy - 4.4f, sx + 4.0f, sy - 2.2f);
                g.DrawLine(&swP, sx + 4.0f, sy + 2.2f, sx - 4.0f, sy + 2.2f);
                g.DrawLine(&swP, sx - 1.8f, sy + 4.4f, sx - 4.0f, sy + 2.2f);
            }
        }

        SelectObject(mem, g_shell.hSmallFont);
        SetTextColor(mem, RGB(148, 162, 182));
        RECT hdrL{14, devOff + 10, 150, devOff + 26};
        DrawTextW(mem, L"MASTER VOLUME", -1, &hdrL, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(mem, g_shell.hBoldFont);
        SetTextColor(mem, g_shell.volMuted ? RGB(238, 104, 114) : RGB(236, 242, 248));
        std::wstring pctStr = g_shell.volMuted ? L"Muted" : (std::to_wstring(g_shell.volPercent) + L"%");
        RECT hdrR{w - 76, devOff + 8, w - 14, devOff + 28};
        DrawTextW(mem, pctStr.c_str(), -1, &hdrR, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        auto drawSlider = [&](float trackL, float trackR, float cy, float trackH, int pct, bool muted, bool activeThumb) {
            float trackW = std::max<float>(20.0f, trackR - trackL);
            float trackY = cy - trackH * 0.5f;
            Gdiplus::GraphicsPath trkBg;
            AddRoundedRectPath(trkBg, trackL, trackY, trackW, trackH, trackH * 0.5f);
            Gdiplus::SolidBrush trkBr(Gdiplus::Color(255, 42, 50, 66));
            g.FillPath(&trkBr, &trkBg);

            float ratio = muted ? 0.0f : (std::clamp<int>(pct, 0, 100) / 100.0f);
            float fillW = trackW * ratio;
            if (fillW >= 3.0f) {
                Gdiplus::GraphicsPath trkFill;
                AddRoundedRectPath(trkFill, trackL, trackY, fillW, trackH, trackH * 0.5f);
                Gdiplus::SolidBrush fillBr(Gdiplus::Color(255, 0, 195, 245));
                g.FillPath(&fillBr, &trkFill);
            }
            float thumbX = trackL + fillW;
            float thumbR = activeThumb ? 7.5f : 6.2f;
            Gdiplus::SolidBrush outerBr(Gdiplus::Color(255, 242, 248, 255));
            Gdiplus::SolidBrush innerBr(muted ? Gdiplus::Color(255, 140, 150, 166) : Gdiplus::Color(255, 0, 195, 245));
            g.FillEllipse(&outerBr, thumbX - thumbR, cy - thumbR, thumbR * 2.0f, thumbR * 2.0f);
            float inR = thumbR * 0.52f;
            g.FillEllipse(&innerBr, thumbX - inR, cy - inR, inR * 2.0f, inR * 2.0f);
        };

        bool mHov = (g_shell.volHoverMuteRow == 0);
        Gdiplus::GraphicsPath mp;
        AddRoundedRectPath(mp, 12.0f, static_cast<float>(devOff + 34), 32.0f, 32.0f, 8.0f);
        Gdiplus::SolidBrush mBg(mHov ? Gdiplus::Color(255, 42, 52, 70) : Gdiplus::Color(255, 28, 34, 46));
        Gdiplus::Pen mBd(g_shell.volMuted ? Gdiplus::Color(255, 232, 92, 102) : (mHov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 46, 56, 74)), 1.0f);
        g.FillPath(&mBg, &mp);
        g.DrawPath(&mBd, &mp);
        DrawSpeakerGlyph(g, 28.0f, static_cast<float>(devOff + 50), 1.0f, g_shell.volPercent, g_shell.volMuted);
        drawSlider(58.0f, static_cast<float>(w - 18), static_cast<float>(devOff + 50), 6.0f, g_shell.volPercent, g_shell.volMuted,
                   (g_shell.volDragging && g_shell.volDragRow == 0) || g_shell.volHoverSliderRow == 0);

        if (!g_shell.audioSessions.empty()) {
            HPEN sep = CreatePen(PS_SOLID, 1, RGB(38, 46, 62));
            HGDIOBJ osp = SelectObject(mem, sep);
            MoveToEx(mem, 12, devOff + 76, nullptr); LineTo(mem, w - 12, devOff + 76);
            SelectObject(mem, osp); DeleteObject(sep);

            SelectObject(mem, g_shell.hSmallFont);
            SetTextColor(mem, RGB(0, 184, 230));
            RECT mixHdr{14, devOff + 80, w - 14, devOff + 96};
            DrawTextW(mem, L"APP MIXER", -1, &mixHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            for (size_t i = 0; i < g_shell.audioSessions.size(); ++i) {
                const auto& app = g_shell.audioSessions[i];
                int row = static_cast<int>(i) + 1;
                int y = devOff + 98 + static_cast<int>(i) * 48;

                if (app.hIcon) DrawIconEx(mem, 14, y + 2, app.hIcon, 16, 16, 0, nullptr, DI_NORMAL);
                SelectObject(mem, g_shell.hSmallFont);
                SetTextColor(mem, RGB(230, 238, 248));
                RECT nameRc{app.hIcon ? 36 : 14, y, w - 62, y + 19};
                DrawTextW(mem, app.name.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                SetTextColor(mem, app.muted ? RGB(238, 104, 114) : RGB(154, 168, 188));
                std::wstring aPct = app.muted ? L"Muted" : (std::to_wstring(app.percent) + L"%");
                RECT pctRc{w - 58, y, w - 14, y + 19};
                DrawTextW(mem, aPct.c_str(), -1, &pctRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                bool aHov = (g_shell.volHoverMuteRow == row);
                Gdiplus::GraphicsPath amp;
                AddRoundedRectPath(amp, 12.0f, static_cast<float>(y + 21), 24.0f, 22.0f, 6.0f);
                Gdiplus::SolidBrush amBg(aHov ? Gdiplus::Color(255, 42, 52, 70) : Gdiplus::Color(255, 28, 34, 46));
                Gdiplus::Pen amBd(app.muted ? Gdiplus::Color(255, 232, 92, 102) : (aHov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 46, 56, 74)), 1.0f);
                g.FillPath(&amBg, &amp);
                g.DrawPath(&amBd, &amp);
                DrawSpeakerGlyph(g, 24.0f, static_cast<float>(y + 32), 0.78f, app.percent, app.muted);

                drawSlider(46.0f, static_cast<float>(w - 18), static_cast<float>(y + 32), 5.0f, app.percent, app.muted,
                           (g_shell.volDragging && g_shell.volDragRow == row) || g_shell.volHoverSliderRow == row);
            }
        }
    }

    HPEN bd = CreatePen(PS_SOLID, 1, RGB(52, 64, 84));
    HGDIOBJ op = SelectObject(mem, bd), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(bd);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void ApplyVolumeFromFlyoutX(HWND hwnd, int row, int mx) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    if (row == 0) {
        int trackL = 58, trackR = std::max<int>(78, rc.right - 18);
        int pct = ((std::clamp<int>(mx, trackL, trackR) - trackL) * 100) / (trackR - trackL);
        bool unmute = false;
        SetMasterVolume(pct, &unmute);
        g_shell.volPercent = pct;
        g_shell.volMuted = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        RefreshTaskbarVolumeOnly();
    } else if (row >= 1 && static_cast<size_t>(row - 1) < g_shell.audioSessions.size()) {
        auto& app = g_shell.audioSessions[static_cast<size_t>(row - 1)];
        int trackL = 46, trackR = std::max<int>(66, rc.right - 18);
        int pct = ((std::clamp<int>(mx, trackL, trackR) - trackL) * 100) / (trackR - trackL);
        if (app.pVol) {
            app.pVol->SetMasterVolume(pct / 100.0f, nullptr);
            app.pVol->SetMute(FALSE, nullptr);
        }
        app.percent = pct;
        app.muted = false;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

LRESULT CALLBACK VolPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            ApplyDarkPopupStyle(hwnd);
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintVolumeFlyout(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }
        case WM_MOUSEWHEEL: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            int devOff = g_shell.audioDevices.empty() ? 0 : 30;
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int step = (delta > 0) ? 4 : -4;
            if (pt.y >= devOff + 98 && !g_shell.audioSessions.empty()) {
                int idx = (pt.y - (devOff + 98)) / 48;
                if (idx >= 0 && static_cast<size_t>(idx) < g_shell.audioSessions.size()) {
                    auto& app = g_shell.audioSessions[static_cast<size_t>(idx)];
                    app.percent = std::clamp<int>(app.percent + step, 0, 100);
                    app.muted = false;
                    if (app.pVol) {
                        app.pVol->SetMasterVolume(app.percent / 100.0f, nullptr);
                        app.pVol->SetMute(FALSE, nullptr);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
            GetMasterVolume(g_shell.volPercent, g_shell.volMuted);
            int nv = std::clamp<int>(g_shell.volPercent + step, 0, 100);
            bool unmute = false;
            SetMasterVolume(nv, &unmute);
            g_shell.volPercent = nv;
            g_shell.volMuted = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            RefreshTaskbarVolumeOnly();
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT vr{}; GetClientRect(hwnd, &vr);
            int devOff = g_shell.audioDevices.empty() ? 0 : 30;
            if (!g_shell.audioDevices.empty()) {
                RECT devRc{12, 8, vr.right - 12, 32};
                if (PtInRect(&devRc, pt)) {
                    CycleAudioOutputDevice(hwnd);
                    return 0;
                }
            }
            RECT muteRc{12, devOff + 34, 44, devOff + 66};
            if (PtInRect(&muteRc, pt)) {
                bool nextMute = !g_shell.volMuted;
                SetMasterVolume(-1, &nextMute);
                g_shell.volMuted = nextMute;
                InvalidateRect(hwnd, nullptr, FALSE);
                RefreshTaskbarVolumeOnly();
                return 0;
            }
            if (pt.x >= 50 && pt.y >= devOff + 28 && pt.y <= devOff + 72) {
                g_shell.volDragging = true;
                g_shell.volDragRow = 0;
                SetCapture(hwnd);
                ApplyVolumeFromFlyoutX(hwnd, 0, pt.x);
                return 0;
            }
            for (size_t i = 0; i < g_shell.audioSessions.size(); ++i) {
                int y = devOff + 98 + static_cast<int>(i) * 48;
                RECT aMute{12, y + 21, 36, y + 43};
                if (PtInRect(&aMute, pt)) {
                    auto& app = g_shell.audioSessions[i];
                    app.muted = !app.muted;
                    if (app.pVol) app.pVol->SetMute(app.muted ? TRUE : FALSE, nullptr);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (pt.x >= 40 && pt.y >= y + 18 && pt.y <= y + 46) {
                    g_shell.volDragging = true;
                    g_shell.volDragRow = static_cast<int>(i) + 1;
                    SetCapture(hwnd);
                    ApplyVolumeFromFlyoutX(hwnd, g_shell.volDragRow, pt.x);
                    return 0;
                }
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (g_shell.volDragging && g_shell.volDragRow >= 0) {
                ApplyVolumeFromFlyoutX(hwnd, g_shell.volDragRow, pt.x);
                return 0;
            }
            RECT vr{}; GetClientRect(hwnd, &vr);
            int devOff = g_shell.audioDevices.empty() ? 0 : 30;
            bool hd = (!g_shell.audioDevices.empty() && pt.x >= 12 && pt.x <= vr.right - 12 && pt.y >= 8 && pt.y <= 32);
            int hm = -1, hs = -1;
            RECT muteRc{12, devOff + 34, 44, devOff + 66};
            if (PtInRect(&muteRc, pt)) hm = 0;
            else if (pt.x >= 50 && pt.y >= devOff + 32 && pt.y <= devOff + 68) hs = 0;
            else {
                for (size_t i = 0; i < g_shell.audioSessions.size(); ++i) {
                    int y = devOff + 98 + static_cast<int>(i) * 48;
                    RECT aMute{12, y + 21, 36, y + 43};
                    if (PtInRect(&aMute, pt)) { hm = static_cast<int>(i) + 1; break; }
                    if (pt.x >= 40 && pt.y >= y + 20 && pt.y <= y + 44) { hs = static_cast<int>(i) + 1; break; }
                }
            }
            if (hd != g_shell.volHoverDevice || hm != g_shell.volHoverMuteRow || hs != g_shell.volHoverSliderRow) {
                g_shell.volHoverDevice = hd;
                g_shell.volHoverMuteRow = hm;
                g_shell.volHoverSliderRow = hs;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (!g_shell.volDragging && (g_shell.volHoverMuteRow != -1 || g_shell.volHoverSliderRow != -1)) {
                g_shell.volHoverMuteRow = g_shell.volHoverSliderRow = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_shell.volDragging) {
                g_shell.volDragging = false;
                g_shell.volDragRow = -1;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (g_shell.volDragging) { g_shell.volDragging = false; g_shell.volDragRow = -1; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                g_shell.volDragging = false;
                g_shell.volDragRow = -1;
                g_shell.lastPopupHiddenHwnd = hwnd;
                g_shell.lastPopupHiddenTick = GetTickCount64();
                ShowWindow(hwnd, SW_HIDE);
                ClearAppAudioSessions();
            }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ==============================================================================
// Built-In Lightweight Native Dark Run Dialog (Win + R)
// ==============================================================================
std::vector<std::wstring> LoadRunHistory() {
    std::vector<std::wstring> out;
    int cnt = std::clamp<int>(GetPrivateProfileIntW(L"RunHistory", L"Count", 0, g_shell.iniPath.c_str()), 0, 12);
    for (int i = 0; i < cnt; ++i) {
        wchar_t buf[512]{};
        std::wstring key = L"Item" + std::to_wstring(i);
        if (GetPrivateProfileStringW(L"RunHistory", key.c_str(), L"", buf, 512, g_shell.iniPath.c_str()) > 0 && buf[0]) {
            out.emplace_back(buf);
        }
    }
    return out;
}

void SaveRunHistoryEntry(const std::wstring& cmd) {
    if (cmd.empty()) return;
    auto hist = LoadRunHistory();
    hist.erase(std::remove_if(hist.begin(), hist.end(), [&](const std::wstring& s) {
        return _wcsicmp(s.c_str(), cmd.c_str()) == 0;
    }), hist.end());
    hist.insert(hist.begin(), cmd);
    if (hist.size() > 12) hist.resize(12);

    WritePrivateProfileStringW(L"RunHistory", nullptr, nullptr, g_shell.iniPath.c_str());
    WritePrivateProfileStringW(L"RunHistory", L"Count", std::to_wstring(hist.size()).c_str(), g_shell.iniPath.c_str());
    for (size_t i = 0; i < hist.size(); ++i) {
        std::wstring key = L"Item" + std::to_wstring(i);
        WritePrivateProfileStringW(L"RunHistory", key.c_str(), hist[i].c_str(), g_shell.iniPath.c_str());
    }
}

bool ExecuteRunCommand(const std::wstring& rawInput, bool asAdmin) {
    size_t s = rawInput.find_first_not_of(L" \t\r\n");
    if (s == std::wstring::npos) return false;
    size_t e = rawInput.find_last_not_of(L" \t\r\n");
    std::wstring trimmed = rawInput.substr(s, e - s + 1);
    if (trimmed.empty()) return false;

    // Expand environment variables like %appdata%, %temp%, %localappdata%
    wchar_t expBuf[1024]{};
    DWORD expLen = ExpandEnvironmentStringsW(trimmed.c_str(), expBuf, 1024);
    std::wstring expanded = (expLen > 0 && expLen < 1024) ? std::wstring(expBuf) : trimmed;

    std::wstring filePart, argsPart;
    if (expanded.front() == L'"') {
        size_t q = expanded.find(L'"', 1);
        if (q != std::wstring::npos) {
            filePart = expanded.substr(1, q - 1);
            size_t aStart = expanded.find_first_not_of(L" \t", q + 1);
            if (aStart != std::wstring::npos) argsPart = expanded.substr(aStart);
        } else {
            filePart = expanded.substr(1);
        }
    } else if (fs::exists(expanded)) {
        filePart = expanded;
    } else {
        size_t sp = expanded.find(L' ');
        if (sp != std::wstring::npos) {
            filePart = expanded.substr(0, sp);
            size_t aStart = expanded.find_first_not_of(L" \t", sp + 1);
            if (aStart != std::wstring::npos) argsPart = expanded.substr(aStart);
        } else {
            filePart = expanded;
        }
    }

    SaveRunHistoryEntry(trimmed);

    std::error_code ec;
    if (!asAdmin && argsPart.empty() && fs::is_directory(filePart, ec)) {
        OpenExplorerAtPath(filePart);
        return true;
    }

    std::wstring low = ToLower(filePart);
    if (!asAdmin && argsPart.empty() && low.size() > 4 && low.compare(low.size() - 4, 4, L".cpl") == 0) {
        LaunchControlApplet(filePart);
        return true;
    }

    std::wstring prof = GetUserProfileDir();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_ASYNCOK;
    sei.hwnd = g_shell.hwndBar;
    sei.lpVerb = asAdmin ? L"runas" : L"open";
    sei.lpFile = filePart.c_str();
    sei.lpParameters = argsPart.empty() ? nullptr : argsPart.c_str();
    sei.lpDirectory = prof.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

void SubmitRunDialog(HWND hwnd, bool forceAdmin = false) {
    if (!g_shell.runCombo) return;
    int len = GetWindowTextLengthW(g_shell.runCombo);
    std::wstring cmd(static_cast<size_t>(len), L'\0');
    if (len > 0) GetWindowTextW(g_shell.runCombo, cmd.data(), len + 1);
    bool asAdmin = forceAdmin || (g_shell.runAdminChk && SendMessageW(g_shell.runAdminChk, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (ExecuteRunCommand(cmd, asAdmin)) {
        DestroyWindow(hwnd);
    }
}

LRESULT CALLBACK RunDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyDarkPopupStyle(hwnd);
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"Type a program, folder, or command (Ctrl+Shift+Enter = Admin):",
                WS_CHILD | WS_VISIBLE, 14, 12, 392, 18, hwnd, nullptr, hInst, nullptr);
            g_shell.runCombo = CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL | WS_TABSTOP,
                14, 36, 392, 220, hwnd, ToMenuId(ID_RUN_COMBO), hInst, nullptr);
            g_shell.runAdminChk = CreateWindowExW(0, L"BUTTON", L"Run as Administrator",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
                14, 70, 175, 22, hwnd, ToMenuId(ID_RUN_ADMIN), hInst, nullptr);
            HWND bOk = CreateWindowExW(0, L"BUTTON", L"Run", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
                160, 102, 78, 28, hwnd, ToMenuId(ID_RUN_OK), hInst, nullptr);
            HWND bBrowse = CreateWindowExW(0, L"BUTTON", L"Browse...", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                244, 102, 80, 28, hwnd, ToMenuId(ID_RUN_BROWSE), hInst, nullptr);
            HWND bCancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                330, 102, 76, 28, hwnd, ToMenuId(ID_RUN_CANCEL), hInst, nullptr);

            for (HWND c : {lbl, g_shell.runCombo, g_shell.runAdminChk, bOk, bBrowse, bCancel}) {
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
                SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
            }

            auto hist = LoadRunHistory();
            for (const auto& item : hist) {
                SendMessageW(g_shell.runCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
            }
            if (!hist.empty()) SendMessageW(g_shell.runCombo, CB_SETCURSEL, 0, 0);
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN:
            return HandleDarkCtlColor(msg, wp);
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_RUN_OK) { SubmitRunDialog(hwnd, false); return 0; }
            if (id == ID_RUN_CANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == ID_RUN_BROWSE) {
                wchar_t fileBuf[MAX_PATH]{};
                OPENFILENAMEW ofn{};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = hwnd;
                ofn.lpstrFilter = L"Programs (*.exe;*.bat;*.cmd;*.msc;*.cpl)\0*.exe;*.bat;*.cmd;*.msc;*.cpl\0All Files (*.*)\0*.*\0";
                ofn.lpstrFile = fileBuf;
                ofn.nMaxFile = MAX_PATH;
                ofn.lpstrTitle = L"Browse - Run";
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (GetOpenFileNameW(&ofn) && fileBuf[0]) {
                    std::wstring chosen = fileBuf;
                    if (chosen.find(L' ') != std::wstring::npos) chosen = L"\"" + chosen + L"\"";
                    SetWindowTextW(g_shell.runCombo, chosen.c_str());
                    SetFocus(g_shell.runCombo);
                }
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            g_shell.hwndRunDlg = nullptr;
            g_shell.runCombo = nullptr;
            g_shell.runAdminChk = nullptr;
            TrimProcessWorkingSet();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void OpenBuiltInRunDialog() {
    CloseAllPopups();
    if (g_shell.hwndRunDlg && IsWindow(g_shell.hwndRunDlg)) {
        ForceWindowToForeground(g_shell.hwndRunDlg);
        if (g_shell.runCombo) { SetFocus(g_shell.runCombo); SendMessageW(g_shell.runCombo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1)); }
        return;
    }

    static bool regRun = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regRun) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = RunDialogProc; wc.hInstance = hInst;
        wc.hIcon = LoadAppIcon(false); wc.hIconSm = LoadAppIcon(true);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = g_shell.hPopupBg;
        wc.lpszClassName = L"ShellBaiRunDialog";
        RegisterClassExW(&wc);
        regRun = true;
    }

    int sh = GetSystemMetrics(SM_CYSCREEN);
    const int w = 424, h = 172;
    g_shell.hwndRunDlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"ShellBaiRunDialog", L"Run - ShellBai",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 18, std::max<int>(20, sh - TASKBAR_HEIGHT - h - 18),
        w, h, nullptr, nullptr, hInst, nullptr);
    if (g_shell.hwndRunDlg) {
        ForceWindowToForeground(g_shell.hwndRunDlg);
        if (g_shell.runCombo) { SetFocus(g_shell.runCombo); SendMessageW(g_shell.runCombo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1)); }
    }
}

int DaysInMonth(int y, int m) {
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return days[std::clamp<int>(m - 1, 0, 11)];
}

int FirstWeekdayOfMonth(int y, int m) {
    // Sakamoto's algorithm: 0=Sunday..6=Saturday
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) --y;
    return (y + y / 4 - y / 100 + y / 400 + t[std::clamp<int>(m - 1, 0, 11)] + 1) % 7;
}

void PaintDarkCalendar(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(18, 22, 30));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    SetBkMode(mem, TRANSPARENT);

    SYSTEMTIME now{}; GetLocalTime(&now);
    static const wchar_t* months[12] = {
        L"January", L"February", L"March", L"April", L"May", L"June",
        L"July", L"August", L"September", L"October", L"November", L"December"
    };
    std::wstring hdrTitle = std::wstring(months[std::clamp<int>(g_shell.calMonth - 1, 0, 11)]) + L" " + std::to_wstring(g_shell.calYear);

    // Header row: Month Year | Today | < | >
    RECT titleRc{12, 10, 152, 34};
    SelectObject(mem, g_shell.hBoldFont);
    SetTextColor(mem, RGB(236, 242, 248));
    DrawTextW(mem, hdrTitle.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    const RECT navRcs[3] = {{176, 11, 200, 33}, {204, 11, 228, 33}, {232, 11, 256, 33}};
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        for (int i = 0; i < 3; ++i) {
            bool hov = (g_shell.calHoverNav == i);
            HBRUSH nb = CreateSolidBrush(hov ? RGB(42, 52, 70) : RGB(28, 34, 46));
            HPEN np = CreatePen(PS_SOLID, 1, hov ? RGB(0, 195, 245) : RGB(48, 58, 76));
            HGDIOBJ ob = SelectObject(mem, nb), op = SelectObject(mem, np);
            RoundRect(mem, navRcs[i].left, navRcs[i].top, navRcs[i].right, navRcs[i].bottom, 6, 6);
            SelectObject(mem, ob); SelectObject(mem, op);
            DeleteObject(nb); DeleteObject(np);

            float cx = (navRcs[i].left + navRcs[i].right) * 0.5f;
            float cy = (navRcs[i].top + navRcs[i].bottom) * 0.5f;
            Gdiplus::Color c = hov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 220, 230, 242);
            Gdiplus::Pen gp(c, 1.6f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);
            if (i == 0) {
                g.DrawRectangle(&gp, cx - 5.0f, cy - 4.5f, 10.0f, 9.0f);
                g.DrawLine(&gp, cx - 5.0f, cy - 1.5f, cx + 5.0f, cy - 1.5f);
                Gdiplus::SolidBrush dot(Gdiplus::Color(255, 0, 198, 248));
                g.FillEllipse(&dot, cx - 1.8f, cy + 0.2f, 3.6f, 3.6f);
            } else if (i == 1) {
                Gdiplus::PointF pts[3] = {{cx + 2.0f, cy - 4.0f}, {cx - 2.0f, cy}, {cx + 2.0f, cy + 4.0f}};
                g.DrawLines(&gp, pts, 3);
            } else {
                Gdiplus::PointF pts[3] = {{cx - 2.0f, cy - 4.0f}, {cx + 2.0f, cy}, {cx - 2.0f, cy + 4.0f}};
                g.DrawLines(&gp, pts, 3);
            }
        }
    }
    SelectObject(mem, g_shell.hSmallFont);

    // Divider
    HPEN dp = CreatePen(PS_SOLID, 1, RGB(38, 46, 60));
    HGDIOBJ odp = SelectObject(mem, dp);
    MoveToEx(mem, 10, 40, nullptr); LineTo(mem, w - 10, 40);
    SelectObject(mem, odp); DeleteObject(dp);

    // Day-of-week labels
    static const wchar_t* dows[7] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"};
    const int gridX = 10, gridY = 66, cellW = 35, cellH = 29;
    SetTextColor(mem, RGB(0, 184, 230));
    for (int c = 0; c < 7; ++c) {
        RECT dr{gridX + c * cellW, 45, gridX + (c + 1) * cellW, 63};
        DrawTextW(mem, dows[c], -1, &dr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    // 6x7 day grid
    int firstDow = FirstWeekdayOfMonth(g_shell.calYear, g_shell.calMonth);
    int curDays = DaysInMonth(g_shell.calYear, g_shell.calMonth);
    int prevM = (g_shell.calMonth == 1) ? 12 : (g_shell.calMonth - 1);
    int prevY = (g_shell.calMonth == 1) ? (g_shell.calYear - 1) : g_shell.calYear;
    int prevDays = DaysInMonth(prevY, prevM);

    for (int cell = 0; cell < 42; ++cell) {
        int r = cell / 7, c = cell % 7;
        RECT cr{gridX + c * cellW + 2, gridY + r * cellH + 2, gridX + (c + 1) * cellW - 2, gridY + (r + 1) * cellH - 2};
        int dayNum = cell - firstDow + 1;
        bool inMonth = (dayNum >= 1 && dayNum <= curDays);
        int dispDay = dayNum;
        if (dayNum < 1) dispDay = prevDays + dayNum;
        else if (dayNum > curDays) dispDay = dayNum - curDays;

        bool isToday = inMonth && (g_shell.calYear == now.wYear) && (g_shell.calMonth == now.wMonth) && (dayNum == now.wDay);
        bool hov = (cell == g_shell.calHoverCell);

        if (isToday || hov) {
            HBRUSH cb = CreateSolidBrush(isToday ? RGB(0, 168, 224) : RGB(36, 46, 62));
            HPEN cp = CreatePen(PS_SOLID, 1, isToday ? RGB(0, 210, 255) : RGB(58, 72, 94));
            HGDIOBJ ob = SelectObject(mem, cb), op = SelectObject(mem, cp);
            RoundRect(mem, cr.left, cr.top, cr.right, cr.bottom, 7, 7);
            SelectObject(mem, ob); SelectObject(mem, op);
            DeleteObject(cb); DeleteObject(cp);
        }

        SelectObject(mem, isToday ? g_shell.hBoldFont : g_shell.hSmallFont);
        SetTextColor(mem, isToday ? RGB(255, 255, 255) : (inMonth ? RGB(230, 238, 248) : RGB(94, 106, 124)));
        std::wstring dStr = std::to_wstring(dispDay);
        DrawTextW(mem, dStr.c_str(), -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    HPEN border = CreatePen(PS_SOLID, 1, RGB(50, 62, 82));
    HGDIOBJ op = SelectObject(mem, border), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(border);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

LRESULT CALLBACK CalPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyDarkPopupStyle(hwnd);
            SYSTEMTIME st{}; GetLocalTime(&st);
            g_shell.calYear = st.wYear; g_shell.calMonth = st.wMonth;
            g_shell.hwndCalTooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (g_shell.hwndCalTooltip) {
                SetWindowPos(g_shell.hwndCalTooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                const RECT navRcs[3] = {{176, 11, 200, 33}, {204, 11, 228, 33}, {232, 11, 256, 33}};
                const wchar_t* tips[3] = {L"Jump to Today", L"Previous Month", L"Next Month"};
                for (int i = 0; i < 3; ++i) {
                    TOOLINFOW ti{sizeof(ti)};
                    ti.uFlags = TTF_SUBCLASS; ti.hwnd = hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
                    ti.rect = navRcs[i]; ti.lpszText = const_cast<wchar_t*>(tips[i]);
                    SendMessageW(g_shell.hwndCalTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
                }
            }
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintDarkCalendar(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (delta > 0) { if (--g_shell.calMonth < 1) { g_shell.calMonth = 12; --g_shell.calYear; } }
            else { if (++g_shell.calMonth > 12) { g_shell.calMonth = 1; ++g_shell.calYear; } }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            const RECT navRcs[3] = {{176, 11, 200, 33}, {204, 11, 228, 33}, {232, 11, 256, 33}};
            int hn = -1, hc = -1;
            for (int i = 0; i < 3; ++i) if (PtInRect(&navRcs[i], pt)) { hn = i; break; }
            if (pt.x >= 10 && pt.x < 255 && pt.y >= 66 && pt.y < 240) {
                int c = (pt.x - 10) / 35;
                int r = (pt.y - 66) / 29;
                if (c >= 0 && c < 7 && r >= 0 && r < 6) hc = r * 7 + c;
            }
            if (hn != g_shell.calHoverNav || hc != g_shell.calHoverCell) {
                g_shell.calHoverNav = hn; g_shell.calHoverCell = hc;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_shell.calHoverNav != -1 || g_shell.calHoverCell != -1) {
                g_shell.calHoverNav = -1; g_shell.calHoverCell = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            const RECT navRcs[3] = {{176, 11, 200, 33}, {204, 11, 228, 33}, {232, 11, 256, 33}};
            if (PtInRect(&navRcs[0], pt)) { SYSTEMTIME st{}; GetLocalTime(&st); g_shell.calYear = st.wYear; g_shell.calMonth = st.wMonth; InvalidateRect(hwnd, nullptr, FALSE); }
            else if (PtInRect(&navRcs[1], pt)) { if (--g_shell.calMonth < 1) { g_shell.calMonth = 12; --g_shell.calYear; } InvalidateRect(hwnd, nullptr, FALSE); }
            else if (PtInRect(&navRcs[2], pt)) { if (++g_shell.calMonth > 12) { g_shell.calMonth = 1; ++g_shell.calYear; } InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        }
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) { g_shell.lastPopupHiddenHwnd = hwnd; g_shell.lastPopupHiddenTick = GetTickCount64(); ShowWindow(hwnd, SW_HIDE); } return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ActivateWindowCleanly(HWND target);

void TriggerSlotAction(const BarSlot& s, bool isRightClick = false) {
    RECT barRc{}; GetWindowRect(g_shell.hwndBar, &barRc);
    switch (s.kind) {
        case BarSlotKind::Start:
            if (!g_shell.shortcutsLoaded && !g_shell.shortcutsLoading) StartAsyncShortcutPreload();
            SetWindowTextW(g_shell.startSearchEdit, L"");
            FilterStartApps(false);
            TogglePopup(g_shell.hwndStartPopup, 0, barRc.top - 462, 340, 460);
            SetFocus(g_shell.startSearchEdit);
            break;
        case BarSlotKind::Search:
            if (!g_shell.shortcutsLoaded && !g_shell.shortcutsLoading) StartAsyncShortcutPreload();
            SetWindowTextW(g_shell.searchEdit, L"");
            FilterQuickSearch();
            TogglePopup(g_shell.hwndSearchPopup, 48, barRc.top - 344, 384, 344);
            SetFocus(g_shell.searchEdit);
            break;
        case BarSlotKind::Files:
            OpenExplorerWindow();
            break;
        case BarSlotKind::Clip: {
            HWND fg = GetForegroundWindow();
            if (fg && fg != g_shell.hwndBar && fg != g_shell.hwndClipPopup) g_shell.prevForegroundHwnd = fg;
            RefreshClipListUI();
            TogglePopup(g_shell.hwndClipPopup, 140, barRc.top - 318, 362, 316);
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
        case BarSlotKind::ShowDesktop: {
            CloseAllPopups();
            std::vector<HWND> toMinimize;
            EnumWindows([](HWND h, LPARAM lp) -> BOOL {
                if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
                if (h == g_shell.hwndBar || h == g_shell.hwndDesktop || h == g_shell.hwndTrayHost) return TRUE;
                LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
                if (ex & WS_EX_TOOLWINDOW) return TRUE;
                wchar_t t[32]{};
                if (GetWindowTextW(h, t, 32) <= 0) return TRUE;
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
                int popupY = std::max<int>(8, static_cast<int>(barRc.top) - fh - 6);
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
                TogglePopup(g_shell.hwndCalPopup, barRc.right - 270, barRc.top - 252, 265, 248);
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

void UpdateFullscreenAutoHide() {
    if (!g_shell.hwndBar || !IsWindow(g_shell.hwndBar)) return;
    HWND fg = GetForegroundWindow();
    bool isFullscreen = false;
    bool anyPopupOpen = (g_shell.hwndStartPopup && IsWindowVisible(g_shell.hwndStartPopup)) ||
                        (g_shell.hwndSearchPopup && IsWindowVisible(g_shell.hwndSearchPopup)) ||
                        (g_shell.hwndClipPopup && IsWindowVisible(g_shell.hwndClipPopup)) ||
                        (g_shell.hwndVolPopup && IsWindowVisible(g_shell.hwndVolPopup)) ||
                        (g_shell.hwndCalPopup && IsWindowVisible(g_shell.hwndCalPopup)) ||
                        (g_shell.hwndRunDlg && IsWindowVisible(g_shell.hwndRunDlg)) ||
                        g_shell.altTabActive;
    if (!anyPopupOpen && fg && fg != g_shell.hwndBar && fg != g_shell.hwndDesktop && fg != g_shell.hwndTrayHost &&
        fg != g_shell.hwndVolOsd && fg != g_shell.hwndHoverCard && fg != g_shell.hwndToast && fg != g_shell.hwndAltTab &&
        fg != g_shell.hwndStartPopup && fg != g_shell.hwndSearchPopup && fg != g_shell.hwndClipPopup &&
        fg != g_shell.hwndVolPopup && fg != g_shell.hwndCalPopup && fg != g_shell.hwndRunDlg) {
        wchar_t cls[64]{};
        GetClassNameW(fg, cls, 64);
        if (_wcsicmp(cls, L"Progman") != 0 && _wcsicmp(cls, L"WorkerW") != 0 && _wcsicmp(cls, L"ShellBaiDesktopHost") != 0) {
            LONG_PTR style = GetWindowLongPtrW(fg, GWL_STYLE);
            bool hasNormalFrame = ((style & WS_CAPTION) == WS_CAPTION) || ((style & WS_THICKFRAME) != 0);
            // A normal maximized browser/window is never fullscreen
            if (!(IsZoomed(fg) && hasNormalFrame)) {
                HMONITOR hMon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{sizeof(mi)};
                RECT wr{};
                bool gotRect = SUCCEEDED(DwmGetWindowAttribute(fg, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr)));
                if (!gotRect) gotRect = (GetWindowRect(fg, &wr) != FALSE);
                if (gotRect && GetMonitorInfoW(hMon, &mi) && (mi.dwFlags & MONITORINFOF_PRIMARY)) {
                    // Must genuinely cover the full physical monitor including the taskbar area (beyond rcWork)
                    if (wr.left <= mi.rcMonitor.left + 1 && wr.top <= mi.rcMonitor.top + 1 &&
                        wr.right >= mi.rcMonitor.right - 1 && wr.bottom >= mi.rcMonitor.bottom - 1 &&
                        !IsZoomed(fg)) {
                        isFullscreen = true;
                    }
                }
            }
        }
    }
    if (isFullscreen && !g_shell.hiddenForFullscreen) {
        g_shell.hiddenForFullscreen = true;
        CloseAllPopups();
        ShowWindow(g_shell.hwndBar, SW_HIDE);
    } else if (!isFullscreen && g_shell.hiddenForFullscreen) {
        g_shell.hiddenForFullscreen = false;
        ShowWindow(g_shell.hwndBar, SW_SHOWNOACTIVATE);
        SetWindowPos(g_shell.hwndBar, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

bool IsWindowFullscreenOnPrimary(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return false;
    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    if (_wcsicmp(cls, L"Progman") == 0 || _wcsicmp(cls, L"WorkerW") == 0 || _wcsicmp(cls, L"ShellBaiDesktopHost") == 0) return false;
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    bool hasNormalFrame = ((style & WS_CAPTION) == WS_CAPTION) || ((style & WS_THICKFRAME) != 0);
    if (IsZoomed(hwnd) && hasNormalFrame) return false;
    HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    RECT wr{};
    bool gotRect = SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof(wr)));
    if (!gotRect) gotRect = (GetWindowRect(hwnd, &wr) != FALSE);
    if (gotRect && GetMonitorInfoW(hMon, &mi) && (mi.dwFlags & MONITORINFOF_PRIMARY)) {
        return (wr.left <= mi.rcMonitor.left + 1 && wr.top <= mi.rcMonitor.top + 1 &&
                wr.right >= mi.rcMonitor.right - 1 && wr.bottom >= mi.rcMonitor.bottom - 1 && !IsZoomed(hwnd));
    }
    return false;
}

void ActivateWindowCleanly(HWND target) {
    if (!target || !IsWindow(target)) return;

    HWND prevFg = GetForegroundWindow();
    if (prevFg && prevFg != target && prevFg != g_shell.hwndBar && prevFg != g_shell.hwndDesktop && IsWindowFullscreenOnPrimary(prevFg)) {
        ShowWindowAsync(prevFg, SW_MINIMIZE);
    }

    if (IsIconic(target)) {
        WINDOWPLACEMENT wp{sizeof(wp)};
        if (GetWindowPlacement(target, &wp)) {
            RECT& nr = wp.rcNormalPosition;
            if (nr.right < -5000 || nr.bottom < -5000) {
                int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN) - TASKBAR_HEIGHT;
                nr = {80, 60, std::max<LONG>(600L, sw - 80L), std::max<LONG>(420L, sh - 60L)};
                SetWindowPlacement(target, &wp);
            }
        }
        ShowWindowAsync(target, SW_RESTORE);
    } else if (!IsWindowVisible(target)) {
        ShowWindowAsync(target, SW_SHOW);
    }

    // Kernel-asynchronous Alt+Tab activation: NEVER calls AttachThreadInput, so busy games/apps never stall the shell!
    AllowSetForegroundWindow(ASFW_ANY);
    SwitchToThisWindow(target, TRUE);
    SetWindowPos(target, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_ASYNCWINDOWPOS);
    SetForegroundWindow(target);

    UpdateFullscreenAutoHide();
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

    HBRUSH bg = CreateSolidBrush(RGB(16, 20, 28));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    SetBkMode(mem, TRANSPARENT);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        const int itemW = 68, itemH = 68, gap = 8;
        int count = static_cast<int>(g_shell.altTabItems.size());
        int totalW = count * itemW + std::max<int>(0, count - 1) * gap;
        int startX = (w - totalW) / 2;

        for (int i = 0; i < count; ++i) {
            int ix = startX + i * (itemW + gap);
            int iy = 16;
            bool sel = (i == g_shell.altTabIdx);
            Gdiplus::GraphicsPath gp;
            AddRoundedRectPath(gp, static_cast<float>(ix), static_cast<float>(iy), static_cast<float>(itemW), static_cast<float>(itemH), 10.0f);
            Gdiplus::SolidBrush fill(sel ? Gdiplus::Color(255, 32, 48, 68) : Gdiplus::Color(255, 24, 29, 40));
            Gdiplus::Pen border(sel ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 42, 52, 70), sel ? 2.0f : 1.0f);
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
                Gdiplus::SolidBrush ab(Gdiplus::Color(255, 0, 198, 248));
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

    HPEN border = CreatePen(PS_SOLID, 1, RGB(58, 72, 96));
    HGDIOBJ op = SelectObject(mem, border), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(border);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK AltTabOverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
        PaintAltTabOverlay(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void HandleAltTabStep(bool backwards) {
    if (!g_shell.altTabActive) {
        g_shell.altTabItems.clear();
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            if (!IsWindowVisible(h)) return TRUE;
            if (h == g_shell.hwndBar || h == g_shell.hwndDesktop || h == g_shell.hwndTrayHost ||
                h == g_shell.hwndAltTab || h == g_shell.hwndToast || h == g_shell.hwndVolOsd ||
                h == g_shell.hwndStartPopup || h == g_shell.hwndSearchPopup ||
                h == g_shell.hwndClipPopup || h == g_shell.hwndVolPopup || h == g_shell.hwndCalPopup || h == g_shell.hwndRunDlg) return TRUE;
            LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
            if (ex & WS_EX_TOOLWINDOW) return TRUE;
            if (GetWindow(h, GW_OWNER) != nullptr && !(ex & WS_EX_APPWINDOW)) return TRUE;
            DWORD cloaked = 0;
            if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) return TRUE;
            wchar_t title[128]{};
            if (InternalGetWindowText(h, title, 128) <= 0) return TRUE;
            reinterpret_cast<std::vector<std::pair<HWND, std::wstring>>*>(lp)->emplace_back(h, title);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&g_shell.altTabItems));

        if (g_shell.altTabItems.size() > 10) g_shell.altTabItems.resize(10);
        if (g_shell.altTabItems.empty()) return;

        g_shell.altTabActive = true;
        g_shell.altTabIdx = (g_shell.altTabItems.size() > 1) ? (backwards ? static_cast<int>(g_shell.altTabItems.size()) - 1 : 1) : 0;

        if (!g_shell.hwndAltTab) {
            static bool regAT = false;
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            if (!regAT) {
                WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = AltTabOverlayProc; wc.hInstance = hInst;
                wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"ShellBaiAltTabOverlay";
                RegisterClassExW(&wc);
                regAT = true;
            }
            g_shell.hwndAltTab = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ShellBaiAltTabOverlay", L"",
                WS_POPUP, 0, 0, 320, 124, g_shell.hwndBar, nullptr, hInst, nullptr);
            if (g_shell.hwndAltTab) ApplyDarkPopupStyle(g_shell.hwndAltTab);
        }

        int count = static_cast<int>(g_shell.altTabItems.size());
        int ow = std::clamp<int>(count * 76 + 36, 240, GetSystemMetrics(SM_CXSCREEN) - 80);
        int oh = 124;
        int ox = (GetSystemMetrics(SM_CXSCREEN) - ow) / 2;
        int oy = (GetSystemMetrics(SM_CYSCREEN) - oh) / 2;
        if (g_shell.hwndAltTab) {
            SetWindowPos(g_shell.hwndAltTab, HWND_TOPMOST, ox, oy, ow, oh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            InvalidateRect(g_shell.hwndAltTab, nullptr, FALSE);
            UpdateWindow(g_shell.hwndAltTab);
        }
    } else if (!g_shell.altTabItems.empty()) {
        int n = static_cast<int>(g_shell.altTabItems.size());
        g_shell.altTabIdx = backwards ? ((g_shell.altTabIdx - 1 + n) % n) : ((g_shell.altTabIdx + 1) % n);
        if (g_shell.hwndAltTab) InvalidateRect(g_shell.hwndAltTab, nullptr, FALSE);
    }
}

void HandleAltTabCommit(bool cancel) {
    if (!g_shell.altTabActive) return;
    g_shell.altTabActive = false;
    if (g_shell.hwndAltTab) ShowWindow(g_shell.hwndAltTab, SW_HIDE);
    HWND target = nullptr;
    if (!cancel && g_shell.altTabIdx >= 0 && static_cast<size_t>(g_shell.altTabIdx) < g_shell.altTabItems.size()) {
        target = g_shell.altTabItems[static_cast<size_t>(g_shell.altTabIdx)].first;
    }
    g_shell.altTabItems.clear();
    if (target) ActivateWindowCleanly(target);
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

    HBRUSH bg = CreateSolidBrush(RGB(16, 20, 28));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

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
            Gdiplus::SolidBrush fillBr(Gdiplus::Color(255, 0, 198, 248));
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

    HPEN bd = CreatePen(PS_SOLID, 1, RGB(52, 66, 88));
    HGDIOBJ op = SelectObject(mem, bd), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(bd);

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
    int bottomPad = g_shell.hiddenForFullscreen ? 34 : (TASKBAR_HEIGHT + 18);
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
        if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_VOL_OSD_ANIM_ID);
    }
}

void HandleVolumeKeyAction(WPARAM vk, int sourceId = 0) {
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
        fg == g_shell.hwndVolPopup || fg == g_shell.hwndCalPopup || fg == g_shell.hwndRunDlg) return;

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

void HideTaskbarHoverCard() {
    if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID);
    if (g_shell.hwndHoverCard && IsWindowVisible(g_shell.hwndHoverCard)) {
        ShowWindow(g_shell.hwndHoverCard, SW_HIDE);
    }
    g_shell.hoverCardTarget = nullptr;
    g_shell.hoverCardCloseHot = false;
}

void PaintTaskbarHoverCard(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    HBRUSH bg = CreateSolidBrush(RGB(20, 25, 34));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    if (g_shell.hoverCardIcon) {
        DrawIconEx(mem, 8, (h - 16) / 2, g_shell.hoverCardIcon, 16, 16, 0, nullptr, DI_NORMAL);
    }

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_shell.hSmallFont);
    SetTextColor(mem, RGB(236, 242, 248));
    RECT tr{g_shell.hoverCardIcon ? 30 : 10, 0, w - 30, h};
    DrawTextW(mem, g_shell.hoverCardTitle.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        RECT xRc{w - 26, 6, w - 6, h - 6};
        if (g_shell.hoverCardCloseHot) {
            Gdiplus::GraphicsPath xp;
            AddRoundedRectPath(xp, static_cast<float>(xRc.left), static_cast<float>(xRc.top),
                static_cast<float>(xRc.right - xRc.left), static_cast<float>(xRc.bottom - xRc.top), 5.0f);
            Gdiplus::SolidBrush xb(Gdiplus::Color(255, 210, 56, 68));
            g.FillPath(&xb, &xp);
        }
        float cx = (xRc.left + xRc.right) * 0.5f, cy = (xRc.top + xRc.bottom) * 0.5f;
        Gdiplus::Pen xPen(g_shell.hoverCardCloseHot ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(255, 175, 190, 210), 1.5f);
        xPen.SetStartCap(Gdiplus::LineCapRound); xPen.SetEndCap(Gdiplus::LineCapRound);
        g.DrawLine(&xPen, cx - 3.4f, cy - 3.4f, cx + 3.4f, cy + 3.4f);
        g.DrawLine(&xPen, cx + 3.4f, cy - 3.4f, cx - 3.4f, cy + 3.4f);
    }

    HPEN bd = CreatePen(PS_SOLID, 1, RGB(54, 68, 90));
    HGDIOBJ op = SelectObject(mem, bd), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(bd);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

LRESULT CALLBACK HoverCardWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintTaskbarHoverCard(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }
        case WM_MOUSEMOVE: {
            if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID);
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT rc{}; GetClientRect(hwnd, &rc);
            bool hot = (pt.x >= rc.right - 26 && pt.x <= rc.right - 4 && pt.y >= 4 && pt.y <= rc.bottom - 4);
            if (hot != g_shell.hoverCardCloseHot) { g_shell.hoverCardCloseHot = hot; InvalidateRect(hwnd, nullptr, FALSE); }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_shell.hoverCardCloseHot) { g_shell.hoverCardCloseHot = false; InvalidateRect(hwnd, nullptr, FALSE); }
            if (g_shell.hwndBar) SetTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID, 220, nullptr);
            return 0;
        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT rc{}; GetClientRect(hwnd, &rc);
            HWND target = g_shell.hoverCardTarget;
            bool closeClick = (pt.x >= rc.right - 26 && pt.x <= rc.right - 4);
            HideTaskbarHoverCard();
            if (target && IsWindow(target)) {
                if (closeClick) PostMessageW(target, WM_CLOSE, 0, 0);
                else ActivateWindowCleanly(target);
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void ShowTaskbarHoverCardForSlot(const BarSlot& s) {
    if (!g_shell.hwndBar || s.kind != BarSlotKind::AppIcon || !s.isRunning || !s.targetHwnd || !IsWindow(s.targetHwnd)) {
        if (g_shell.hwndHoverCard && IsWindowVisible(g_shell.hwndHoverCard)) {
            SetTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID, 240, nullptr);
        }
        return;
    }
    KillTimer(g_shell.hwndBar, TIMER_HOVER_CARD_HIDE_ID);
    g_shell.hoverCardTarget = s.targetHwnd;
    g_shell.hoverCardIcon = s.hIcon;
    g_shell.hoverCardTitle = s.label;
    g_shell.hoverCardCloseHot = false;

    const int cw = 224, ch = 34;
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
            WS_POPUP, 0, 0, cw, ch, g_shell.hwndBar, nullptr, hInst, nullptr);
        if (g_shell.hwndHoverCard) {
            DWORD corner = 2; DwmSetWindowAttribute(g_shell.hwndHoverCard, 33, &corner, sizeof(corner));
        }
    }
    if (g_shell.hwndHoverCard) {
        RECT barRc{}; GetWindowRect(g_shell.hwndBar, &barRc);
        int cx = static_cast<int>(barRc.left) + (static_cast<int>(s.rc.left) + static_cast<int>(s.rc.right)) / 2;
        int x = std::clamp<int>(cx - cw / 2, 6, std::max<int>(6, static_cast<int>(barRc.right) - cw - 6));
        int y = std::max<int>(6, static_cast<int>(barRc.top) - ch - 4);
        SetWindowPos(g_shell.hwndHoverCard, HWND_TOPMOST, x, y, cw, ch, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(g_shell.hwndHoverCard, nullptr, FALSE);
    }
}

LRESULT CALLBACK TaskbarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_shell.msgShellHook != 0 && msg == g_shell.msgShellHook) {
        if (wp == HSHELL_APPCOMMAND) {
            UINT cmd = GET_APPCOMMAND_LPARAM(lp);
            if (cmd == APPCOMMAND_VOLUME_MUTE) { HandleVolumeKeyAction(VK_VOLUME_MUTE, 2); return TRUE; }
            if (cmd == APPCOMMAND_VOLUME_DOWN) { HandleVolumeKeyAction(VK_VOLUME_DOWN, 2); return TRUE; }
            if (cmd == APPCOMMAND_VOLUME_UP) { HandleVolumeKeyAction(VK_VOLUME_UP, 2); return TRUE; }
        }
        return 0;
    }
    switch (msg) {
        case WM_CREATE: {
            g_shell.hwndBar = hwnd;
            AllowIpcMessages(hwnd);
            SetLayeredWindowAttributes(hwnd, 0, TASKBAR_ALPHA, LWA_ALPHA);

            g_shell.hPopupBg = CreateSolidBrush(RGB(22, 26, 34));
            g_shell.hPopupInput = CreateSolidBrush(RGB(32, 38, 50));

            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_shell.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lfB = ncm.lfMessageFont; lfB.lfWeight = FW_SEMIBOLD;
                g_shell.hBoldFont = CreateFontIndirectW(&lfB);
                LOGFONTW lfS = ncm.lfMessageFont; lfS.lfHeight = -11;
                g_shell.hSmallFont = CreateFontIndirectW(&lfS);
            } else {
                g_shell.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_shell.hBoldFont = g_shell.hSmallFont = g_shell.hFont;
            }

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

            RegisterTaskbarAppBar();
            SetTimer(hwnd, TIMER_REFRESH_ID, 1000, nullptr);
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
        case WM_SHELLBAI_WIND: {
            BarSlot tmp{BarSlotKind::ShowDesktop};
            TriggerSlotAction(tmp, false);
            return 0;
        }
        case WM_SHELLBAI_SNAP:
            SnapForegroundWindow(wp);
            return 0;
        case WM_SHELLBAI_TOGGLE_START:
            ShowTaskbarImmediately();
            for (const auto& s : g_shell.slots) if (s.kind == BarSlotKind::Start) { TriggerSlotAction(s); break; }
            return 0;
        case WM_SHELLBAI_FG_CHANGED:
            UpdateFullscreenAutoHide();
            if (!g_shell.hiddenForFullscreen) RebuildTaskbarSlots(false);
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
            else if (wp == IPC_RELOAD_CONFIG) { ReloadShellConfig(); RebuildTaskbarSlots(true); }
            else if (wp == IPC_SHUTDOWN_SHELL) DestroyWindow(hwnd);
            return 0;

        case WM_CLIPBOARDUPDATE: SetTimer(hwnd, TIMER_CLIP_DEFER_ID, 150, nullptr); return 0;
        case WM_DISPLAYCHANGE: RegisterTaskbarAppBar(); LoadWallpaperAndDesktopIcons(); RebuildTaskbarSlots(true); return 0;
        case WM_SIZE: RebuildTaskbarSlots(true); return 0;
        case WM_ERASEBKGND: return 1;

        case WM_PAINT: { PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps); PaintTaskbar(hwnd, hdc); EndPaint(hwnd, &ps); return 0; }

        case WM_LBUTTONDOWN: {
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
                g_shell.hoverIndex = found;
                InvalidateRect(hwnd, nullptr, FALSE);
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
            if (!g_shell.barDragging && g_shell.hoverIndex != -1) { g_shell.hoverIndex = -1; InvalidateRect(hwnd, nullptr, FALSE); }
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
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& s : g_shell.slots) {
                if (PtInRect(&s.rc, pt) && s.kind == BarSlotKind::TrayApp &&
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
                    break;
                }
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
                {IDM_BAR_HUB,           ShellMenuGlyph::Hub,     L"ShellBai Hub"},
                {0},
                {IDM_TOGGLE_BTN_SEARCH, ShellMenuGlyph::Check,   L"Show Search Icon", g_shell.showSearchBtn},
                {IDM_TOGGLE_BTN_FILES,  ShellMenuGlyph::Check,   L"Show Explorer Icon", g_shell.showFilesBtn},
                {IDM_TOGGLE_BTN_CLIP,   ShellMenuGlyph::Check,   L"Show Clipboard Icon", g_shell.showClipBtn},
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
            else if (wp == TIMER_REFRESH_ID) {
                UpdateFullscreenAutoHide();
                if (!g_shell.hiddenForFullscreen) { UpdateTrayStrings(false); RebuildTaskbarSlots(false); }
                if ((++g_shell.rbPollTick % 2) == 0) RefreshRecycleBinIconOnly();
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
            g_shell.volOsdAnimActive = false;
            FreeTaskbarBackBuffer();
            FreeStartMenuBackBuffer();
            FreeVolOsdBackBuffer();
            FreeAltTabBackBuffer();
            CloseShellDarkMenu();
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
            for (HWND p : {g_shell.hwndDesktop, g_shell.hwndTrayHost, g_shell.hwndTooltip, g_shell.hwndStartTooltip, g_shell.hwndCalTooltip, g_shell.hwndToast, g_shell.hwndVolOsd, g_shell.hwndHoverCard, g_shell.hwndAltTab, g_shell.hwndRunDlg, g_shell.hwndStartPopup,
                           g_shell.hwndSearchPopup, g_shell.hwndClipPopup, g_shell.hwndVolPopup, g_shell.hwndCalPopup}) {
                if (p && IsWindow(p)) DestroyWindow(p);
            }
            g_shell.hwndDesktop = g_shell.hwndTrayHost = g_shell.hwndTooltip = g_shell.hwndStartTooltip = g_shell.hwndCalTooltip = g_shell.hwndToast = g_shell.hwndVolOsd = g_shell.hwndHoverCard = g_shell.hwndAltTab = nullptr;
            g_shell.hwndStartPopup = g_shell.hwndSearchPopup = g_shell.hwndClipPopup = nullptr;
            g_shell.hwndVolPopup = g_shell.hwndCalPopup = g_shell.hwndRunDlg = nullptr;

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

            if (g_shell.hFont) { DeleteObject(g_shell.hFont); g_shell.hFont = nullptr; }
            if (g_shell.hBoldFont && g_shell.hBoldFont != g_shell.hFont) { DeleteObject(g_shell.hBoldFont); g_shell.hBoldFont = nullptr; }
            if (g_shell.hSmallFont && g_shell.hSmallFont != g_shell.hFont) { DeleteObject(g_shell.hSmallFont); g_shell.hSmallFont = nullptr; }
            if (g_shell.hPopupBg) { DeleteObject(g_shell.hPopupBg); g_shell.hPopupBg = nullptr; }
            if (g_shell.hPopupInput) { DeleteObject(g_shell.hPopupInput); g_shell.hPopupInput = nullptr; }
            ReleaseCachedAudioEndpoint();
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

void CloseShellTaskbar() {
    if (IsShellTaskbarOpen()) DestroyWindow(g_shell.hwndBar);
}

void NotifyShellRecycleBinChanged() {
    RefreshRecycleBinIconOnly();
}

void OpenShellTaskbar() {
    if (IsShellTaskbarOpen()) { ShowWindow(g_shell.hwndBar, SW_SHOW); return; }
    InitShellFileIcons();
    ReloadShellConfig();


    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        HBRUSH darkBg = CreateSolidBrush(RGB(22, 26, 34));
        auto regClass = [&](const wchar_t* name, WNDPROC proc, HBRUSH bg, UINT style = 0) {
            WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.style = style; wc.lpfnWndProc = proc; wc.hInstance = hInst;
            wc.hIcon = LoadAppIcon(false); wc.hIconSm = LoadAppIcon(true);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = bg; wc.lpszClassName = name;
            RegisterClassExW(&wc);
        };
        regClass(L"ShellBaiDesktopHost", DesktopHostProc, nullptr, CS_DBLCLKS);
        regClass(L"ShellBaiTaskbar", TaskbarWndProc, nullptr, CS_DBLCLKS);
        regClass(L"ShellBaiStartPopup", StartPopupProc, darkBg);
        regClass(L"ShellBaiSearchPopup", SearchPopupProc, darkBg);
        regClass(L"ShellBaiClipPopup", ClipPopupProc, darkBg);
        regClass(L"ShellBaiVolPopup", VolPopupProc, darkBg);
        regClass(L"ShellBaiCalPopup", CalPopupProc, darkBg);
        registered = true;
    }

    // Create Desktop wallpaper + icons host only when explorer.exe is not running (full shell mode)
    if (FindWindowW(L"Progman", nullptr) == nullptr || FindWindowW(L"Shell_TrayWnd", nullptr) == nullptr) {
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        g_shell.hwndDesktop = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ShellBaiDesktopHost", L"",
            WS_POPUP | WS_VISIBLE, 0, 0, sw, sh - TASKBAR_HEIGHT, nullptr, nullptr, hInst, nullptr);
    }

    g_shell.hwndBar = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"ShellBaiTaskbar", L"ShellBai",
        WS_POPUP | WS_CLIPCHILDREN, 0, 0, 800, TASKBAR_HEIGHT, nullptr, nullptr, hInst, nullptr);
    g_shell.hwndStartPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiStartPopup", L"", WS_POPUP, 0, 0, 340, 460, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndSearchPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiSearchPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 384, 344, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndClipPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiClipPopup", L"", WS_POPUP | WS_BORDER, 0, 0, 362, 316, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndVolPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiVolPopup", L"", WS_POPUP, 0, 0, 276, 78, g_shell.hwndBar, nullptr, hInst, nullptr);
    g_shell.hwndCalPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"ShellBaiCalPopup", L"", WS_POPUP, 0, 0, 265, 248, g_shell.hwndBar, nullptr, hInst, nullptr);
    TrimProcessWorkingSet();
}

bool HandleShellAccelerator(const MSG& msg) {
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
