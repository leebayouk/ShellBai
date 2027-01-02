#include "shell_internal.hpp"

namespace shellbai {

namespace {

constexpr int CUST_W = 472;
constexpr int CUST_H = 592;

enum class CustHitKind {
    None, ThemePreset, AccentSwatch, CustomAccent, CustomBg, ResetBg,
    StepMinus, StepPlus, ToggleCentered, ToggleStats, ToggleUltraLite,
    ToggleBarTop, ToggleClock12h, ToggleClockSec, CycleIndicator, ToggleDeskIcons, ResetAll, CloseBtn
};

enum class CustStepperId {
    TbIconSize, TbIconGap, TrayIconSize, TrayIconGap, TbHeight, TbAlpha, FontSize,
    DeskIconPx, DeskGapX, DeskGapY
};

struct CustHitItem {
    CustHitKind kind = CustHitKind::None;
    int index = 0;
    CustStepperId stepId = CustStepperId::TbIconSize;
    RECT rc{};
};

struct CustStepperRow {
    CustStepperId id;
    const wchar_t* label;
    int col; // 0 = left half, 1 = right half
    int y;
};

struct CustomizeUiState {
    HDC bufDC = nullptr;
    HBITMAP bufBmp = nullptr;
    HGDIOBJ bufOld = nullptr;
    int bufW = 0;
    int bufH = 0;
    HFONT hTitleFont = nullptr;
    HFONT hBoldFont = nullptr;
    HFONT hSmallFont = nullptr;
    std::vector<CustHitItem> hits;
    int hoverHit = -1;
};

CustomizeUiState g_cust;

const wchar_t* kThemeNames[5] = {L"Slate", L"OLED", L"Midnight", L"Graphite", L"Nord"};
const COLORREF kAccentSwatches[6] = {
    RGB(0, 198, 248),   // Cyan
    RGB(59, 130, 246),  // Electric Blue
    RGB(16, 185, 129),  // Emerald
    RGB(139, 92, 246),  // Violet
    RGB(245, 158, 11),  // Amber
    RGB(244, 63, 94),   // Rose
};

void FreeCustomizeResources() {
    if (g_cust.bufDC) {
        if (g_cust.bufOld) SelectObject(g_cust.bufDC, g_cust.bufOld);
        DeleteDC(g_cust.bufDC);
        g_cust.bufDC = nullptr;
        g_cust.bufOld = nullptr;
    }
    if (g_cust.bufBmp) { DeleteObject(g_cust.bufBmp); g_cust.bufBmp = nullptr; }
    g_cust.bufW = g_cust.bufH = 0;
    if (g_cust.hTitleFont) { DeleteObject(g_cust.hTitleFont); g_cust.hTitleFont = nullptr; }
    if (g_cust.hBoldFont) { DeleteObject(g_cust.hBoldFont); g_cust.hBoldFont = nullptr; }
    if (g_cust.hSmallFont) { DeleteObject(g_cust.hSmallFont); g_cust.hSmallFont = nullptr; }
    g_cust.hits.clear();
    g_cust.hoverHit = -1;
}

void EnsureCustomizeFonts() {
    if (g_cust.hBoldFont) return;
    NONCLIENTMETRICSW ncm{sizeof(ncm)};
    LOGFONTW lf{};
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        lf = ncm.lfMessageFont;
    } else {
        wcscpy_s(lf.lfFaceName, L"Segoe UI");
        lf.lfHeight = -12;
    }
    LOGFONTW lfT = lf; lfT.lfHeight = -16; lfT.lfWeight = FW_SEMIBOLD;
    g_cust.hTitleFont = CreateFontIndirectW(&lfT);
    LOGFONTW lfB = lf; lfB.lfHeight = -12; lfB.lfWeight = FW_SEMIBOLD;
    g_cust.hBoldFont = CreateFontIndirectW(&lfB);
    LOGFONTW lfS = lf; lfS.lfHeight = -11; lfS.lfWeight = FW_NORMAL;
    g_cust.hSmallFont = CreateFontIndirectW(&lfS);
}

std::wstring FormatStepperValue(CustStepperId id) {
    switch (id) {
        case CustStepperId::TbIconSize:   return std::to_wstring(g_shell.taskbarIconSize) + L"px";
        case CustStepperId::TbIconGap:    return std::to_wstring(g_shell.taskbarIconGap) + L"px";
        case CustStepperId::TrayIconSize: return std::to_wstring(g_shell.trayIconSize) + L"px";
        case CustStepperId::TrayIconGap:  return std::to_wstring(g_shell.trayIconGap) + L"px";
        case CustStepperId::TbHeight:     return std::to_wstring(g_shell.taskbarHeightCustom) + L"px";
        case CustStepperId::TbAlpha:      return std::to_wstring((g_shell.taskbarAlpha * 100) / 255) + L"%";
        case CustStepperId::FontSize:     return std::to_wstring(g_shell.fontSizePx) + L"px";
        case CustStepperId::DeskIconPx:   return std::to_wstring(g_shell.deskIconPx) + L"px";
        case CustStepperId::DeskGapX:     return std::to_wstring(g_shell.deskGapX) + L"px";
        case CustStepperId::DeskGapY:     return std::to_wstring(g_shell.deskGapY) + L"px";
    }
    return L"";
}

bool AdjustStepperValue(CustStepperId id, int dir) {
    bool deskChanged = false;
    switch (id) {
        case CustStepperId::TbIconSize:   g_shell.taskbarIconSize = std::clamp<int>(g_shell.taskbarIconSize + dir * 2, 18, 34); break;
        case CustStepperId::TbIconGap:    g_shell.taskbarIconGap = std::clamp<int>(g_shell.taskbarIconGap + dir, 0, 12); break;
        case CustStepperId::TrayIconSize: g_shell.trayIconSize = std::clamp<int>(g_shell.trayIconSize + dir * 2, 14, 22); break;
        case CustStepperId::TrayIconGap:  g_shell.trayIconGap = std::clamp<int>(g_shell.trayIconGap + dir, 0, 12); break;
        case CustStepperId::TbHeight:     g_shell.taskbarHeightCustom = std::clamp<int>(g_shell.taskbarHeightCustom + dir * 2, 36, 56); deskChanged = true; break;
        case CustStepperId::TbAlpha:      g_shell.taskbarAlpha = std::clamp<int>(g_shell.taskbarAlpha + dir * 13, 165, 255); break;
        case CustStepperId::FontSize:     g_shell.fontSizePx = std::clamp<int>(g_shell.fontSizePx + dir, 10, 16); deskChanged = true; break;
        case CustStepperId::DeskIconPx:   g_shell.deskIconPx = std::clamp<int>(g_shell.deskIconPx + dir * 4, 20, 64); deskChanged = true; break;
        case CustStepperId::DeskGapX:     g_shell.deskGapX = std::clamp<int>(g_shell.deskGapX + dir * 4, 4, 40); deskChanged = true; break;
        case CustStepperId::DeskGapY:     g_shell.deskGapY = std::clamp<int>(g_shell.deskGapY + dir * 4, 4, 40); deskChanged = true; break;
    }
    return deskChanged;
}

const CustStepperRow kStepperRows[] = {
    // Taskbar & Fonts card (y = 194..314)
    {CustStepperId::TbIconSize,   L"Icon Size",     0, 194},
    {CustStepperId::TbIconGap,    L"Icon Gap",      1, 194},
    {CustStepperId::TrayIconSize, L"Tray Size",     0, 224},
    {CustStepperId::TrayIconGap,  L"Tray Gap",      1, 224},
    {CustStepperId::TbHeight,     L"Bar Height",    0, 254},
    {CustStepperId::TbAlpha,      L"Opacity",       1, 254},
    {CustStepperId::FontSize,     L"Font Size",     0, 284},
    // Desktop card (y = 434..486)
    {CustStepperId::DeskIconPx,   L"Icon Size",     0, 434},
    {CustStepperId::DeskGapX,     L"Gap X (Horiz)", 1, 434},
    {CustStepperId::DeskGapY,     L"Gap Y (Vert)",  0, 464},
};

void RebuildCustomizeHits() {
    g_cust.hits.clear();

    // 5 Theme Preset pills (y = 74..100)
    int pw = (CUST_W - 36 - 4 * 6) / 5;
    for (int i = 0; i < 5; ++i) {
        int px = 18 + i * (pw + 6);
        g_cust.hits.push_back({CustHitKind::ThemePreset, i, CustStepperId::TbIconSize, {px, 74, px + pw, 100}});
    }

    // 6 Accent Swatches + Custom Accent + BG Pick/Reset (y = 114..138)
    for (int i = 0; i < 6; ++i) {
        int sx = 18 + i * 28;
        g_cust.hits.push_back({CustHitKind::AccentSwatch, i, CustStepperId::TbIconSize, {sx, 115, sx + 22, 137}});
    }
    g_cust.hits.push_back({CustHitKind::CustomAccent, 0, CustStepperId::TbIconSize, {194, 114, 272, 138}});
    g_cust.hits.push_back({CustHitKind::CustomBg,     0, CustStepperId::TbIconSize, {280, 114, 366, 138}});
    g_cust.hits.push_back({CustHitKind::ResetBg,      0, CustStepperId::TbIconSize, {372, 114, 454, 138}});

    for (const auto& r : kStepperRows) {
        int bx = (r.col == 0) ? 18 : 244;
        g_cust.hits.push_back({CustHitKind::StepMinus, 0, r.id, {bx + 108, r.y, bx + 132, r.y + 22}});
        g_cust.hits.push_back({CustHitKind::StepPlus,  0, r.id, {bx + 186, r.y, bx + 210, r.y + 22}});
    }

    // Indicator style pill on right side of Font Size row (y = 284..306)
    g_cust.hits.push_back({CustHitKind::CycleIndicator,  0, CustStepperId::TbIconSize, {244, 284, 454, 306}});

    // Taskbar quick toggles row 1 (y = 318..342)
    g_cust.hits.push_back({CustHitKind::ToggleCentered,  0, CustStepperId::TbIconSize, {18,  318, 158, 342}});
    g_cust.hits.push_back({CustHitKind::ToggleStats,     0, CustStepperId::TbIconSize, {166, 318, 306, 342}});
    g_cust.hits.push_back({CustHitKind::ToggleUltraLite, 0, CustStepperId::TbIconSize, {314, 318, 454, 342}});

    // Taskbar quick toggles row 2 (y = 350..374)
    g_cust.hits.push_back({CustHitKind::ToggleBarTop,    0, CustStepperId::TbIconSize, {18,  350, 158, 374}});
    g_cust.hits.push_back({CustHitKind::ToggleClock12h,  0, CustStepperId::TbIconSize, {166, 350, 306, 374}});
    g_cust.hits.push_back({CustHitKind::ToggleClockSec,  0, CustStepperId::TbIconSize, {314, 350, 454, 374}});

    // Desktop icons visibility pill on right side of Gap Y row (y = 464..486)
    g_cust.hits.push_back({CustHitKind::ToggleDeskIcons, 0, CustStepperId::TbIconSize, {244, 464, 454, 486}});

    // Footer buttons (y = 538..570)
    g_cust.hits.push_back({CustHitKind::ResetAll, 0, CustStepperId::TbIconSize, {18,  538, 152, 570}});
    g_cust.hits.push_back({CustHitKind::CloseBtn, 0, CustStepperId::TbIconSize, {348, 538, 454, 570}});
}

void PaintCustomizeWindow(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    EnsureCustomizeFonts();
    if (!g_cust.bufDC || g_cust.bufW != w || g_cust.bufH != h) {
        if (g_cust.bufDC) {
            if (g_cust.bufOld) SelectObject(g_cust.bufDC, g_cust.bufOld);
            DeleteDC(g_cust.bufDC);
        }
        if (g_cust.bufBmp) DeleteObject(g_cust.bufBmp);
        g_cust.bufDC = CreateCompatibleDC(hdc);
        g_cust.bufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_cust.bufOld = SelectObject(g_cust.bufDC, g_cust.bufBmp);
        g_cust.bufW = w;
        g_cust.bufH = h;
    }
    HDC mem = g_cust.bufDC;

    if (!g_shell.hPopupBg) RebuildShellThemeBrushes();
    if (g_shell.hPopupBg) FillRect(mem, &rc, g_shell.hPopupBg);

    SetBkMode(mem, TRANSPARENT);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        auto drawCard = [&](int x, int y, int cw, int ch) {
            Gdiplus::GraphicsPath p;
            AddRoundedRectPath(p, static_cast<float>(x), static_cast<float>(y), static_cast<float>(cw), static_cast<float>(ch), 10.0f);
            Gdiplus::SolidBrush fill(GdipColor(ShellRailBgColor(), 255));
            Gdiplus::Pen bd(GdipColor(ShellBorderColor(), 255), 1.0f);
            g.FillPath(&fill, &p);
            g.DrawPath(&bd, &p);
        };

        auto drawPillBtn = [&](const RECT& r, const wchar_t* text, bool active, bool hovered, bool accentFill = false) {
            Gdiplus::GraphicsPath p;
            AddRoundedRectPath(p, static_cast<float>(r.left), static_cast<float>(r.top),
                static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top), 6.0f);
            Gdiplus::SolidBrush fill(accentFill ? GdipAccent(hovered ? 235 : 255)
                : (active ? GdipAccent(56) : (hovered ? GdipColor(ShellHoverColor(), 255) : GdipColor(ShellSurfaceColor(), 255))));
            Gdiplus::Pen bd((active || hovered || accentFill) ? GdipAccent(230) : GdipColor(ShellBorderColor(), 255), 1.0f);
            g.FillPath(&fill, &p);
            g.DrawPath(&bd, &p);
            SelectObject(mem, g_cust.hSmallFont);
            SetTextColor(mem, accentFill ? RGB(10, 14, 20) : RGB(236, 242, 248));
            RECT tr = r;
            DrawTextW(mem, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        };

        SelectObject(mem, g_cust.hTitleFont);
        SetTextColor(mem, RGB(240, 245, 252));
        RECT hdrRc{18, 12, w - 18, 36};
        DrawTextW(mem, L"Customize ShellBai", -1, &hdrRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(mem, g_cust.hSmallFont);
        SetTextColor(mem, RGB(150, 164, 184));
        RECT subRc{18, 34, w - 18, 50};
        DrawTextW(mem, L"Applies live to Taskbar, Desktop & Start Menu with zero extra idle RAM.", -1, &subRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        drawCard(10, 54,  w - 20, 96);  // Themes & Colors (54..150)
        drawCard(10, 160, w - 20, 230); // Taskbar, Clock & Font (160..390)
        drawCard(10, 400, w - 20, 120); // Desktop Grid & Icons (400..520)

        auto drawSecHdr = [&](int y, const wchar_t* title) {
            SelectObject(mem, g_cust.hBoldFont);
            SetTextColor(mem, ShellAccentColor());
            RECT sr{18, y, w - 18, y + 18};
            DrawTextW(mem, title, -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        };
        drawSecHdr(56,  L"THEMES & COLORS");
        drawSecHdr(168, L"TASKBAR, CLOCK & FONT");
        drawSecHdr(408, L"DESKTOP GRID & ICONS");

        for (size_t i = 0; i < g_cust.hits.size(); ++i) {
            const auto& hit = g_cust.hits[i];
            bool hov = (static_cast<int>(i) == g_cust.hoverHit);
            switch (hit.kind) {
                case CustHitKind::ThemePreset:
                    drawPillBtn(hit.rc, kThemeNames[hit.index], (!g_shell.customBgEnabled && g_shell.themePreset == hit.index), hov);
                    break;
                case CustHitKind::AccentSwatch: {
                    COLORREF sw = kAccentSwatches[hit.index];
                    bool sel = (g_shell.accentColor == sw);
                    Gdiplus::SolidBrush sb(GdipColor(sw, 255));
                    g.FillEllipse(&sb, static_cast<float>(hit.rc.left + 2), static_cast<float>(hit.rc.top + 2), 18.0f, 18.0f);
                    if (sel || hov) {
                        Gdiplus::Pen rp(sel ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(180, 220, 232, 248), sel ? 2.0f : 1.2f);
                        g.DrawEllipse(&rp, static_cast<float>(hit.rc.left), static_cast<float>(hit.rc.top), 22.0f, 22.0f);
                    }
                    break;
                }
                case CustHitKind::CustomAccent:
                    drawPillBtn(hit.rc, L"Accent...", false, hov);
                    break;
                case CustHitKind::CustomBg:
                    drawPillBtn(hit.rc, L"Custom BG...", g_shell.customBgEnabled, hov);
                    break;
                case CustHitKind::ResetBg:
                    drawPillBtn(hit.rc, L"Theme BG", !g_shell.customBgEnabled, hov);
                    break;
                case CustHitKind::StepMinus:
                    drawPillBtn(hit.rc, L"-", false, hov);
                    break;
                case CustHitKind::StepPlus:
                    drawPillBtn(hit.rc, L"+", false, hov);
                    break;
                case CustHitKind::ToggleCentered:
                    drawPillBtn(hit.rc, g_shell.centeredTaskbar ? L"Centered: ON" : L"Centered: OFF", g_shell.centeredTaskbar, hov);
                    break;
                case CustHitKind::ToggleStats:
                    drawPillBtn(hit.rc, g_shell.showStatsPill ? L"Stats Pill: ON" : L"Stats Pill: OFF", g_shell.showStatsPill, hov);
                    break;
                case CustHitKind::ToggleUltraLite:
                    drawPillBtn(hit.rc, g_shell.ultraLiteMode ? L"Ultra-Lite: ON" : L"Ultra-Lite: OFF", g_shell.ultraLiteMode, hov);
                    break;
                case CustHitKind::ToggleBarTop:
                    drawPillBtn(hit.rc, g_shell.taskbarOnTop ? L"Position: Top" : L"Position: Bottom", g_shell.taskbarOnTop, hov);
                    break;
                case CustHitKind::ToggleClock12h:
                    drawPillBtn(hit.rc, g_shell.clock12Hour ? L"Clock: 12-Hour" : L"Clock: 24-Hour", g_shell.clock12Hour, hov);
                    break;
                case CustHitKind::ToggleClockSec:
                    drawPillBtn(hit.rc, g_shell.clockShowSeconds ? L"Seconds: ON" : L"Seconds: OFF", g_shell.clockShowSeconds, hov);
                    break;
                case CustHitKind::CycleIndicator: {
                    const wchar_t* indLbl = (g_shell.indicatorStyle == 1) ? L"Indicator: Dot" : ((g_shell.indicatorStyle == 2) ? L"Indicator: Full" : L"Indicator: Bar");
                    drawPillBtn(hit.rc, indLbl, g_shell.indicatorStyle != 0, hov);
                    break;
                }
                case CustHitKind::ToggleDeskIcons:
                    drawPillBtn(hit.rc, g_shell.showDesktopIcons ? L"Desktop Icons: ON" : L"Desktop Icons: OFF", g_shell.showDesktopIcons, hov);
                    break;
                case CustHitKind::ResetAll:
                    drawPillBtn(hit.rc, L"Reset Defaults", false, hov);
                    break;
                case CustHitKind::CloseBtn:
                    drawPillBtn(hit.rc, L"Done", false, hov, true);
                    break;
                default: break;
            }
        }

        for (const auto& r : kStepperRows) {
            int bx = (r.col == 0) ? 18 : 244;
            SelectObject(mem, g_cust.hSmallFont);
            SetTextColor(mem, RGB(214, 224, 238));
            RECT lr{bx, r.y, bx + 104, r.y + 22};
            DrawTextW(mem, r.label, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SelectObject(mem, g_cust.hBoldFont);
            SetTextColor(mem, RGB(240, 246, 252));
            std::wstring val = FormatStepperValue(r.id);
            RECT vr{bx + 134, r.y, bx + 184, r.y + 22};
            DrawTextW(mem, val.c_str(), -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

bool PickWin32Color(HWND owner, COLORREF initial, COLORREF& outCol) {
    static COLORREF custPalette[16] = {
        RGB(0, 198, 248), RGB(59, 130, 246), RGB(16, 185, 129), RGB(139, 92, 246),
        RGB(245, 158, 11), RGB(244, 63, 94), RGB(16, 20, 28), RGB(6, 7, 10),
        RGB(11, 18, 34), RGB(22, 22, 25), RGB(28, 34, 46), RGB(42, 52, 68),
        RGB(236, 242, 248), RGB(148, 162, 182), RGB(255, 120, 70), RGB(80, 220, 190)
    };
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.rgbResult = initial;
    cc.lpCustColors = custPalette;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR;
    if (ChooseColorW(&cc)) {
        outCol = cc.rgbResult;
        return true;
    }
    return false;
}

LRESULT CALLBACK CustomizeWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE:
            ApplyDarkPopupStyle(hwnd);
            RebuildCustomizeHits();
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
            PaintCustomizeWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int nh = -1;
            for (size_t i = 0; i < g_cust.hits.size(); ++i) {
                if (PtInRect(&g_cust.hits[i].rc, pt)) { nh = static_cast<int>(i); break; }
            }
            if (nh != g_cust.hoverHit) {
                int prev = g_cust.hoverHit;
                g_cust.hoverHit = nh;
                if (prev >= 0 && static_cast<size_t>(prev) < g_cust.hits.size()) InvalidateRect(hwnd, &g_cust.hits[static_cast<size_t>(prev)].rc, FALSE);
                if (nh >= 0 && static_cast<size_t>(nh) < g_cust.hits.size()) InvalidateRect(hwnd, &g_cust.hits[static_cast<size_t>(nh)].rc, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_cust.hoverHit != -1) { int prev = g_cust.hoverHit; g_cust.hoverHit = -1; if (static_cast<size_t>(prev) < g_cust.hits.size()) InvalidateRect(hwnd, &g_cust.hits[static_cast<size_t>(prev)].rc, FALSE); }
            return 0;
        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& hit : g_cust.hits) {
                if (!PtInRect(&hit.rc, pt)) continue;
                bool changed = false;
                bool refreshDesk = false;
                switch (hit.kind) {
                    case CustHitKind::ThemePreset:
                        g_shell.themePreset = hit.index;
                        g_shell.customBgEnabled = false;
                        changed = true;
                        break;
                    case CustHitKind::AccentSwatch:
                        g_shell.accentColor = kAccentSwatches[hit.index];
                        changed = true;
                        refreshDesk = true;
                        break;
                    case CustHitKind::CustomAccent: {
                        COLORREF picked = g_shell.accentColor;
                        if (PickWin32Color(hwnd, g_shell.accentColor, picked)) {
                            g_shell.accentColor = picked;
                            changed = true;
                            refreshDesk = true;
                        }
                        break;
                    }
                    case CustHitKind::CustomBg: {
                        COLORREF picked = g_shell.customBgEnabled ? g_shell.customBgColor : ShellBarBgColor();
                        if (PickWin32Color(hwnd, picked, picked)) {
                            g_shell.customBgEnabled = true;
                            g_shell.customBgColor = picked;
                            changed = true;
                        }
                        break;
                    }
                    case CustHitKind::ResetBg:
                        g_shell.customBgEnabled = false;
                        changed = true;
                        break;
                    case CustHitKind::StepMinus:
                        refreshDesk = AdjustStepperValue(hit.stepId, -1);
                        changed = true;
                        break;
                    case CustHitKind::StepPlus:
                        refreshDesk = AdjustStepperValue(hit.stepId, 1);
                        changed = true;
                        break;
                    case CustHitKind::ToggleCentered:
                        g_shell.centeredTaskbar = !g_shell.centeredTaskbar;
                        changed = true;
                        break;
                    case CustHitKind::ToggleStats:
                        g_shell.showStatsPill = !g_shell.showStatsPill;
                        changed = true;
                        break;
                    case CustHitKind::ToggleUltraLite:
                        g_shell.ultraLiteMode = !g_shell.ultraLiteMode;
                        if (g_shell.ultraLiteMode) g_shell.showStatsPill = false;
                        changed = true;
                        break;
                    case CustHitKind::ToggleBarTop:
                        g_shell.taskbarOnTop = !g_shell.taskbarOnTop;
                        changed = true;
                        refreshDesk = true;
                        break;
                    case CustHitKind::ToggleClock12h:
                        g_shell.clock12Hour = !g_shell.clock12Hour;
                        changed = true;
                        break;
                    case CustHitKind::ToggleClockSec:
                        g_shell.clockShowSeconds = !g_shell.clockShowSeconds;
                        changed = true;
                        break;
                    case CustHitKind::CycleIndicator:
                        g_shell.indicatorStyle = (g_shell.indicatorStyle + 1) % 3;
                        changed = true;
                        break;
                    case CustHitKind::ToggleDeskIcons:
                        g_shell.showDesktopIcons = !g_shell.showDesktopIcons;
                        changed = true;
                        refreshDesk = true;
                        break;
                    case CustHitKind::ResetAll:
                        ResetShellCustomizationsToDefaults();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    case CustHitKind::CloseBtn:
                        DestroyWindow(hwnd);
                        return 0;
                    default: break;
                }
                if (changed) {
                    SaveShellCustomizationsToIni();
                    ApplyShellAppearanceLive(refreshDesk);
                    if (HWND bar = FindWindowW(L"ShellBaiTaskbar", nullptr); bar && bar != g_shell.hwndBar) {
                        PostMessageW(bar, WM_SHELLBAI_IPC, IPC_RELOAD_CONFIG, 0);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                break;
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            FreeCustomizeResources();
            g_shell.hwndCustomize = nullptr;
            if (!IsShellTaskbarOpen()) { FreeShellFonts(); FreeShellThemeBrushes(); }
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void CloseCustomizeWindowInternal() {
    if (g_shell.hwndCustomize && IsWindow(g_shell.hwndCustomize)) {
        DestroyWindow(g_shell.hwndCustomize);
        g_shell.hwndCustomize = nullptr;
    }
}

void OpenCustomizeWindowInternal() {
    if (g_shell.iniPath.empty()) ReloadShellConfig();
    if (g_shell.hwndCustomize && IsWindow(g_shell.hwndCustomize)) {
        ForceWindowToForeground(g_shell.hwndCustomize);
        return;
    }

    static bool regCust = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regCust) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = CustomizeWndProc;
        wc.hInstance = hInst;
        wc.hIcon = LoadAppIcon(false);
        wc.hIconSm = LoadAppIcon(true);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"ShellBaiCustomizeWnd";
        RegisterClassExW(&wc);
        regCust = true;
    }

    RECT wr{0, 0, CUST_W, CUST_H};
    AdjustWindowRectEx(&wr, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE, 0);
    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;
    int sx = std::max<int>(0, (GetSystemMetrics(SM_CXSCREEN) - winW) / 2);
    int sy = std::max<int>(0, (GetSystemMetrics(SM_CYSCREEN) - winH) / 2);

    g_shell.hwndCustomize = CreateWindowExW(0, L"ShellBaiCustomizeWnd", L"Customize Shell - ShellBai",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, sx, sy, winW, winH,
        nullptr, nullptr, hInst, nullptr);
    if (g_shell.hwndCustomize) {
        ForceWindowToForeground(g_shell.hwndCustomize);
    }
}

} // namespace shellbai
