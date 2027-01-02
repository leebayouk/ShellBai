#pragma once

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
#include <iphlpapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <atomic>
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


namespace shellbai {


constexpr int TASKBAR_HEIGHT_STD = 44;
constexpr int TASKBAR_HEIGHT_COMPACT = 38;
constexpr BYTE TASKBAR_ALPHA = 236;
constexpr UINT TIMER_REFRESH_ID = 1;
constexpr UINT TIMER_CLIP_DEFER_ID = 2;
constexpr UINT TIMER_TOAST_HIDE_ID = 3;
constexpr UINT TIMER_VOL_OSD_ANIM_ID = 4;
constexpr UINT TIMER_HOVER_CARD_HIDE_ID = 5;
constexpr UINT TIMER_POPUP_ANIM_ID = 6;
constexpr UINT TIMER_SHELL_DEBOUNCE_ID = 7;
constexpr UINT TIMER_ALTTAB_WATCHDOG_ID = 8;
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
constexpr UINT WM_SHELLBAI_MEDIA_KEY = WM_APP + 114;
constexpr UINT WM_SHELLBAI_ACTIVATE_HWND = WM_APP + 115;
constexpr UINT WM_SHELLBAI_POWER_DLG = WM_APP + 116;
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
    ID_RUN_ADMIN_LBL,
    ID_RUN_OK,
    ID_RUN_BROWSE,
    ID_RUN_CANCEL,
    ID_POWER_COMBO = 5221,
    ID_POWER_OK,
    ID_POWER_CANCEL,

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
    IDM_TOGGLE_CENTERED,
    IDM_TOGGLE_OLED,
    IDM_TOGGLE_COMPACT,
    IDM_TOGGLE_STATS,
    IDM_TOGGLE_ULTRALITE,
    IDM_BAR_CUSTOMIZE,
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
    IDM_DESK_TOGGLE_ICONS,
    IDM_DESK_EMPTY_RECYCLE,
    IDM_DESK_RENAME,
    IDM_DESK_CUT,
    IDM_DESK_COPY,
    IDM_DESK_PASTE,
    IDM_DESK_DELETE,
    IDM_DESK_CUSTOMIZE,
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
    StatsPill,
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
    std::vector<HWND> groupHwnds;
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

struct HoverThumbItem {
    HWND targetHwnd = nullptr;
    std::wstring title;
    HICON hIcon = nullptr;
    HTHUMBNAIL hThumb = nullptr;
    RECT cardRc{};
    RECT closeRc{};
    RECT thumbRc{};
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
    HWND hwndCustomize = nullptr;
    HWND runCombo = nullptr;
    HWND runAdminChk = nullptr;
    HBRUSH hRunDlgBg = nullptr;
    HBRUSH hRunDlgInput = nullptr;
    HWND hwndPowerDlg = nullptr;
    HWND powerCombo = nullptr;
    HWND powerDesc = nullptr;
    HBRUSH hPowerDlgBg = nullptr;
    HBRUSH hPowerDlgInput = nullptr;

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
    std::vector<HoverThumbItem> hoverThumbs;
    int hoverCardIdx = -1;
    int hoverCloseIdx = -1;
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
    HBRUSH hBarBgBrush = nullptr;
    HBRUSH hRailBgBrush = nullptr;
    HBRUSH hHoverBrush = nullptr;
    HBRUSH hAccentBrush = nullptr;
    HPEN hBorderPen = nullptr;
    HPEN hAccentPen = nullptr;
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
    std::thread kbHookThread;
    std::atomic<DWORD> kbHookThreadId{0};
    std::atomic<HWND> hwndBarAtomic{nullptr};
    std::atomic<HWND> hwndDesktopAtomic{nullptr};
    std::atomic<HWND> hwndTrayHostAtomic{nullptr};
    std::atomic<bool> ownsShellAtomic{false};
    std::atomic<bool> enableStartMenuAtomic{true};
    bool winKeyDown = false;
    bool winComboUsed = false;
    std::atomic<bool> altKeyDownAtomic{false};
    bool altTabActive = false;
    std::atomic<bool> altTabActiveAtomic{false};
    std::atomic<bool> altTabPending{false};
    HWND altTabPrevFg = nullptr;
    int altTabIdx = 0;
    std::vector<HWND> mruWindows;
    std::vector<std::pair<HWND, std::wstring>> altTabItems;
    std::vector<RECT> altTabTileRects;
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
    int idleTrimTicks = 0;
    bool idleTrimmed = false;
    bool shellDirty = true;
    int shellPollTick = 0;
    UINT refreshIntervalMs = 2000;
    std::vector<std::pair<RECT, std::wstring>> lastTooltipState;
    std::wstring toastTitle;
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
    HDC volBufDC = nullptr;
    HBITMAP volBufBmp = nullptr;
    HGDIOBJ volBufOld = nullptr;
    int volBufW = 0;
    int volBufH = 0;
    HDC calBufDC = nullptr;
    HBITMAP calBufBmp = nullptr;
    HGDIOBJ calBufOld = nullptr;
    int calBufW = 0;
    int calBufH = 0;
    HDC hoverBufDC = nullptr;
    HBITMAP hoverBufBmp = nullptr;
    HGDIOBJ hoverBufOld = nullptr;
    int hoverBufW = 0;
    int hoverBufH = 0;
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
    bool centeredTaskbar = false;
    bool oledTheme = false;
    bool compactTaskbar = false;
    bool showStatsPill = false;
    bool ultraLiteMode = false;
    bool taskbarOnTop = false;
    bool clock12Hour = false;
    bool clockShowSeconds = false;
    bool showDesktopIcons = true;
    int indicatorStyle = 0; // 0=Bar, 1=Dot, 2=Full
    int taskbarHeight = 44;
    int themePreset = 0;            // 0=Slate, 1=OLED, 2=Midnight, 3=Graphite, 4=Nord
    COLORREF accentColor = RGB(0, 198, 248);
    bool customBgEnabled = false;
    COLORREF customBgColor = RGB(16, 20, 28);
    int taskbarHeightCustom = 44;   // 36..56
    int taskbarIconSize = 26;       // 18..34
    int taskbarIconGap = 1;         // 0..12
    int trayIconSize = 16;          // 14..22
    int trayIconGap = 4;            // 0..12
    int taskbarAlpha = 236;         // 165..255
    int deskIconPx = 32;            // 20..64
    int deskGapX = 12;              // 4..40
    int deskGapY = 12;              // 4..40
    int fontSizePx = 12;            // 10..16
    bool ownsFonts = false;
    int cpuPercent = 0;
    int ramPercent = 0;
    ULONGLONG prevIdleTime = 0;
    ULONGLONG prevKernelTime = 0;
    ULONGLONG prevUserTime = 0;
    std::wstring statsText = L"CPU 0% | RAM 0%";
    bool volOsdMediaMode = false;
    std::wstring volOsdMediaLabel;
    int volHoverMediaBtn = -1;
    HWND animPopupHwnd = nullptr;
    int animStartY = 0;
    int animTargetY = 0;
    int animX = 0;
    int animW = 0;
    int animH = 0;
    LARGE_INTEGER animStartQpc{};
    LARGE_INTEGER animFreqQpc{};
    bool animActive = false;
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


extern ShellState g_shell;
extern ShellDarkMenuState g_shellMenu;

// Cross-module shell declarations
int ComputeTaskbarHeight();
int ComputePopupYForTaskbar(const RECT& barRc, int popupH, int gap = 4);
COLORREF ShellBarBgColor();
COLORREF ShellPopupBgColor();
COLORREF ShellSurfaceColor();
COLORREF ShellBorderColor();
COLORREF ShellRailBgColor();
COLORREF ShellHoverColor();
COLORREF ShellAccentColor();
Gdiplus::Color GdipColor(COLORREF c, BYTE alpha = 255);
Gdiplus::Color GdipAccent(BYTE alpha = 255);
void GetDesktopCellMetrics(int& outCellW, int& outCellH, int& outIconPx);
void FreeShellFonts();
void RebuildShellFonts();
void FreeShellThemeBrushes();
void RebuildShellThemeBrushes();
HICON EnsureShortcutIcon(AppShortcut& sc);
void ReleaseShortcutIconsOnly();
void SyncTaskbarRefreshTimer();
void InvalidateTaskbarSlot(HWND hwnd, int slotIdx);
void SaveShellCustomizationsToIni();
void ResetShellCustomizationsToDefaults();
void ApplyShellAppearanceLive(bool refreshDesktop = true);
void OpenCustomizeWindowInternal();
void CloseCustomizeWindowInternal();
std::wstring ToLower(const std::wstring& s);
std::wstring GetWindowProcessExePath(HWND hwnd);
std::wstring ExeBaseNameLower(const std::wstring& path);
const std::pair<std::wstring, std::wstring>& GetCachedWindowExeInfo(HWND hwnd);
bool IsGenericRuntimeExe(const std::wstring& exeLower);
const std::wstring& GetCachedWindowAumidLower(HWND hwnd);
void ResolveShortcutMeta(const std::wstring& pathStr, std::wstring& outTargetExeLower, std::wstring& outAumidLower);
void AddRoundedRectPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r);
void ApplyDarkPopupStyle(HWND hwnd);
LRESULT HandleDarkCtlColor(UINT msg, WPARAM wp);
void SetStockTaskbarVisible(bool visible);
LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wp, LPARAM lp);
void SyncHookAtomics();
void SendDummyKeyUpCancelMenu();
void StartKeyboardHookThread();
void StopKeyboardHookThread();
void RecordMruForegroundWindow(HWND fg);
void CloseAllPopups();
std::wstring GetUserProfileDir();
void LaunchPath(const std::wstring& path, const std::wstring& args = L"", const std::wstring& workDir = L"");
void LaunchTerminalAtProfile();
void LaunchControlApplet(const std::wstring& cplArgs);
int GetIconPixelWidth(HICON hIcon);
HICON ExtractHighResIconForPath(const std::wstring& pathStr);
std::unique_ptr<Gdiplus::Bitmap> CreateCrispScaledBitmapFromIcon(HICON hIcon, int targetPx);
Gdiplus::Bitmap* GetCachedCrispIcon(HICON hIcon, int targetPx);
std::wstring ResolveRealWindowExePath(HWND hwnd);
HICON ExtractIconForWindow(HWND hwnd);
void ClearPinnedApps();
void SavePinnedAppsToIni();
void AddPinnedItemFromPath(const std::wstring& pathStr);
void LoadPinnedAppsOnceOrFromIni();
void SyncClipListener();
void ReloadShellConfig();
void FreeDesktopWallpaperCache();
void BuildDesktopWallpaperCache(int w, int h, bool forceReload = false);
bool IsRecycleBinNonEmpty();
HICON ExtractStockIconHD(SHSTOCKICONID siid);
Gdiplus::Bitmap* GetCachedDeskCrispIcon(HICON hIcon, int targetPx);
void ClearDesktopItems();
void RefreshRecycleBinIconOnly();
void OpenRecycleBinFolder();
void OpenOrToggleStartMenu();
void LoadWallpaperAndDesktopIcons();
void OpenNativeWallpaperPicker(HWND owner);
void OpenNativeDisplaySettingsDialog(HWND owner);
void CleanupSnipOverlay();
void CopySnipRectToClipboard(const RECT& sel);
LRESULT CALLBACK SnipOverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void StartRegionSnipper();
bool GetPngEncoderClsid(CLSID& outClsid);
LRESULT CALLBACK ToastWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void ShowBriefToast(const std::wstring& message, const std::wstring& title = L"");
void CaptureFullScreenScreenshot();
void InvalidateDesktopItem(HWND hwnd, int idx);
void PaintDesktopHost(HWND hwnd, HDC hdc, const RECT& dirty);
std::vector<std::wstring> GetSelectedDesktopPaths();
void CopyOrCutDesktopSelected(HWND hwnd, bool isCut);
void PasteIntoDesktopFolder(HWND hwnd);
void DeleteSelectedDesktopItems(HWND hwnd, bool permanent = false);
void RenameSelectedDesktopItem(HWND hwnd);
void SaveDesktopPositionsToIni();
LRESULT CALLBACK DesktopHostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void CloseShellDarkMenu();
void DrawShellMenuGlyph(Gdiplus::Graphics& g, ShellMenuGlyph glyph, float cx, float cy, bool hovered, bool danger, bool checked);
LRESULT CALLBACK ShellDarkMenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void ShowShellDarkMenu(HWND targetWnd, POINT screenPt, std::vector<ShellMenuItem> items, std::vector<ShellMenuQuickBtn> quickBtns = {}, int menuW = 196);
void StartPopupSlideFadeAnim(HWND popup, int x, int targetY, int w, int h);
void StepPopupSlideFadeAnim();
void TogglePopup(HWND popup, int x, int y, int w, int h);
void FreeStartMenuBackBuffer();
void FreeVolPopupBackBuffer();
void FreeCalPopupBackBuffer();
void FreeHoverCardBackBuffer();
bool IsStartFolderExpanded(const std::wstring& folderName);
void ToggleStartFolderExpanded(const std::wstring& folderName);
void FilterStartApps(bool preserveScroll = false);
void ActivateStartRow(int rowIdx);
void PaintStartMenu(HWND hwnd, HDC hdc);
LRESULT CALLBACK StartPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void FilterQuickSearch();
LRESULT CALLBACK SearchPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK ClipPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void ClearAppAudioSessions();
void RefreshAppAudioSessions();
void RefreshAudioOutputDevices();
void CycleAudioOutputDevice(HWND volHwnd);
void SendMediaVirtualKey(WORD vk);
int ComputeVolumeFlyoutHeight();
void DrawSpeakerGlyph(Gdiplus::Graphics& g, float cx, float cy, float scale, int pct, bool muted);
void PaintVolumeFlyout(HWND hwnd, HDC hdc);
void ApplyVolumeFromFlyoutX(HWND hwnd, int row, int mx);
LRESULT CALLBACK VolPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
std::vector<std::wstring> LoadRunHistory();
void SaveRunHistoryEntry(const std::wstring& cmd);
bool ExecuteRunCommand(const std::wstring& rawInput, bool asAdmin);
void SubmitRunDialog(HWND hwnd, bool forceAdmin = false);
LRESULT CALLBACK RunDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void OpenBuiltInRunDialog();
void SubmitPowerDialog(HWND hwnd);
void OpenBuiltInPowerDialog();
int DaysInMonth(int y, int m);
int FirstWeekdayOfMonth(int y, int m);
void PaintDarkCalendar(HWND hwnd, HDC hdc);
LRESULT CALLBACK CalPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK TrayHostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void CreateTrayReceiverIfStockAbsent(HINSTANCE hInst);
std::wstring MakeClipPreview(const std::wstring& raw, bool pinned);
void RefreshClipListUI();
void CaptureClipboardText();
void PasteClipToPreviousWindow(size_t index);
void ClearShortcuts();
void ScanFolderShortcuts(const fs::path& root, int maxDepth, const std::wstring& parentFolder, std::vector<AppShortcut>& out);
void StartAsyncShortcutPreload();
void ReleaseCachedAudioEndpoint();
IAudioEndpointVolume* EnsureCachedAudioEndpoint();
bool GetMasterVolume(int& outPercent, bool& outMuted);
void SetMasterVolume(int percent, bool* setMute = nullptr);
void RegisterTaskbarAppBar();
void UpdateSystemStatsPill();
void UpdateTrayStrings(bool forceAll = true);
void UpdateTaskbarTooltips();
void RebuildTaskbarSlots(bool forceRebuild);
void RefreshTaskbarVolumeOnly();
void FreeTaskbarBackBuffer();
void PaintTaskbar(HWND hwnd, HDC hdc);
void TriggerSlotAction(const BarSlot& s, bool isRightClick = false);
void ShowTaskbarImmediately();
void CALLBACK ForegroundEventProc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
void UpdateFullscreenAutoHide();
bool IsWindowFullscreenOnPrimary(HWND hwnd);
void ActivateWindowCleanly(HWND target);
void FreeAltTabBackBuffer();
HICON GetFastIconForWindow(HWND hwnd);
void PaintAltTabOverlay(HWND hwnd, HDC hdc);
LRESULT CALLBACK AltTabOverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void HandleAltTabStep(bool backwards);
bool IsAltTabEligibleWindow(HWND h);
void HandleAltTabCommit(bool cancel);
void FreeVolOsdBackBuffer();
void PaintVolOsd(HWND hwnd, HDC hdc);
LRESULT CALLBACK VolOsdWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void ShowSmoothVolumeOsd();
void StepSmoothVolumeOsd();
void HandleVolumeKeyAction(WPARAM vk, int sourceId = 0);
void HandleMediaKeyAction(WPARAM vk);
void HandleRawConsumerInput(HRAWINPUT hRaw);
void SnapForegroundWindow(WPARAM vkDir);
void UnregisterHoverThumbnails();
void HideTaskbarHoverCard();
void PaintTaskbarHoverCard(HWND hwnd, HDC hdc);
LRESULT CALLBACK HoverCardWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void ShowTaskbarHoverCardForSlot(const BarSlot& s);
LRESULT CALLBACK TaskbarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

} // namespace shellbai
