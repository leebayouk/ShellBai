#include "shell_internal.hpp"

namespace shellbai {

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
        : (checked ? GdipAccent(255)
                   : (hovered ? GdipAccent(255) : Gdiplus::Color(255, 196, 210, 228)));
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

            HBRUSH bg = CreateSolidBrush(ShellPopupBgColor());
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
                        Gdiplus::SolidBrush hb(q.danger ? Gdiplus::Color(255, 76, 30, 38) : GdipColor(ShellHoverColor(), 255));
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
                        Gdiplus::SolidBrush hb(it.danger ? Gdiplus::Color(255, 76, 30, 38) : GdipColor(ShellHoverColor(), 255));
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

            HPEN bd = CreatePen(PS_SOLID, 1, ShellBorderColor());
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

void ShowShellDarkMenu(HWND targetWnd, POINT screenPt, std::vector<ShellMenuItem> items, std::vector<ShellMenuQuickBtn> quickBtns, int menuW) {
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


void StartPopupSlideFadeAnim(HWND popup, int x, int targetY, int w, int h) {
    if (!popup || !g_shell.hwndBar) return;
    if (g_shell.ultraLiteMode) {
        g_shell.animActive = false;
        g_shell.animPopupHwnd = nullptr;
        KillTimer(g_shell.hwndBar, TIMER_POPUP_ANIM_ID);
        LONG_PTR ex = GetWindowLongPtrW(popup, GWL_EXSTYLE);
        if (ex & WS_EX_LAYERED) SetLayeredWindowAttributes(popup, 0, 255, LWA_ALPHA);
        SetWindowPos(popup, HWND_TOPMOST, std::max<int>(0, x), std::max<int>(0, targetY), w, h, SWP_SHOWWINDOW);
        InvalidateRect(popup, nullptr, FALSE);
        UpdateWindow(popup);
        return;
    }
    LONG_PTR ex = GetWindowLongPtrW(popup, GWL_EXSTYLE);
    if ((ex & WS_EX_LAYERED) == 0) {
        SetWindowLongPtrW(popup, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    }
    g_shell.animPopupHwnd = popup;
    g_shell.animX = std::max<int>(0, x);
    g_shell.animTargetY = std::max<int>(0, targetY);
    g_shell.animStartY = g_shell.taskbarOnTop ? std::max<int>(0, g_shell.animTargetY - 6) : (g_shell.animTargetY + 6);
    g_shell.animW = w;
    g_shell.animH = h;
    QueryPerformanceFrequency(&g_shell.animFreqQpc);
    QueryPerformanceCounter(&g_shell.animStartQpc);
    g_shell.animActive = true;
    SetLayeredWindowAttributes(popup, 0, 160, LWA_ALPHA);
    SetWindowPos(popup, HWND_TOPMOST, g_shell.animX, g_shell.animStartY, w, h, SWP_SHOWWINDOW);
    InvalidateRect(popup, nullptr, FALSE);
    UpdateWindow(popup);
    SetTimer(g_shell.hwndBar, TIMER_POPUP_ANIM_ID, 16, nullptr);
}

void StepPopupSlideFadeAnim() {
    if (!g_shell.animActive || !g_shell.animPopupHwnd || !IsWindow(g_shell.animPopupHwnd) || !IsWindowVisible(g_shell.animPopupHwnd)) {
        g_shell.animActive = false;
        g_shell.animPopupHwnd = nullptr;
        if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_POPUP_ANIM_ID);
        return;
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    double elapsedMs = (g_shell.animFreqQpc.QuadPart > 0)
        ? (static_cast<double>(now.QuadPart - g_shell.animStartQpc.QuadPart) * 1000.0 / static_cast<double>(g_shell.animFreqQpc.QuadPart))
        : 75.0;
    double t = std::clamp<double>(elapsedMs / 75.0, 0.0, 1.0);
    double ease = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);

    int curY = g_shell.animStartY + static_cast<int>((g_shell.animTargetY - g_shell.animStartY) * ease + 0.5);
    BYTE alpha = static_cast<BYTE>(160 + static_cast<int>((255 - 160) * ease + 0.5));
    SetLayeredWindowAttributes(g_shell.animPopupHwnd, 0, alpha, LWA_ALPHA);
    SetWindowPos(g_shell.animPopupHwnd, HWND_TOPMOST, g_shell.animX, curY, g_shell.animW, g_shell.animH, SWP_NOACTIVATE);

    if (t >= 1.0) {
        SetLayeredWindowAttributes(g_shell.animPopupHwnd, 0, 255, LWA_ALPHA);
        g_shell.animActive = false;
        g_shell.animPopupHwnd = nullptr;
        if (g_shell.hwndBar) KillTimer(g_shell.hwndBar, TIMER_POPUP_ANIM_ID);
    }
}

void TogglePopup(HWND popup, int x, int y, int w, int h) {
    if (!popup) return;
    bool wasVisible = IsWindowVisible(popup) != FALSE;
    bool justClosed = (!wasVisible && g_shell.lastPopupHiddenHwnd == popup && (GetTickCount64() - g_shell.lastPopupHiddenTick) < 160);
    g_shell.lastPopupHiddenHwnd = nullptr;
    CloseAllPopups();
    if (!wasVisible && !justClosed) {
        HWND fg = GetForegroundWindow();
        DWORD curTid = GetCurrentThreadId();
        DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        AllowSetForegroundWindow(ASFW_ANY);
        bool attached = (fg && fgTid && fgTid != curTid && !IsHungAppWindow(fg)) ? (AttachThreadInput(curTid, fgTid, TRUE) != FALSE) : false;
        StartPopupSlideFadeAnim(popup, x, y, w, h);
        SetForegroundWindow(popup);
        SetActiveWindow(popup);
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

void FilterStartApps(bool preserveScroll) {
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

    if (g_shell.hPopupBg) FillRect(mem, &rc, g_shell.hPopupBg);
    RECT railRc{0, 0, 48, h};
    if (g_shell.hRailBgBrush) FillRect(mem, &railRc, g_shell.hRailBgBrush);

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
            Gdiplus::Color col = hov ? GdipAccent(255) : Gdiplus::Color(255, 212, 224, 238);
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
                SetTextColor(mem, ShellAccentColor());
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
                Gdiplus::SolidBrush hb(isSel ? GdipColor(ShellHoverColor(), 255) : GdipColor(ShellSurfaceColor(), 255));
                g.FillPath(&hb, &rp);
                if (isSel) {
                    Gdiplus::SolidBrush ac(GdipAccent(255));
                    g.FillRectangle(&ac, static_cast<float>(rowRc.left), static_cast<float>(rowRc.top + 5), 3.0f, static_cast<float>(rowRc.bottom - rowRc.top - 10));
                }
            }

            int indent = row.indented ? 18 : 0;
            HICON ic = (row.shortcutIdx >= 0 && static_cast<size_t>(row.shortcutIdx) < g_shell.shortcuts.size())
                       ? EnsureShortcutIcon(g_shell.shortcuts[static_cast<size_t>(row.shortcutIdx)]) : nullptr;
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
            Gdiplus::Color sbCol = g_shell.startScrollDrag ? GdipAccent(255)
                                 : (g_shell.startScrollHover ? Gdiplus::Color(255, 118, 136, 162) : Gdiplus::Color(255, 66, 78, 98));
            Gdiplus::SolidBrush sbBr(sbCol);
            Gdiplus::GraphicsPath sp;
            AddRoundedRectPath(sp, barX, static_cast<float>(thumbY), barW, static_cast<float>(thumbH), barW * 0.5f);
            g.FillPath(&sbBr, &sp);
        } else {
            g_shell.startThumbH = 0;
        }
    }

    HGDIOBJ op = g_shell.hBorderPen ? SelectObject(mem, g_shell.hBorderPen) : nullptr;
    HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); if (op) SelectObject(mem, op);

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
                        std::vector<ShellMenuItem> rows;
                        if (row.kind == StartRowKind::App) {
                            rows.push_back({IDM_START_ITEM_RUN_ADMIN, ShellMenuGlyph::Admin, L"Run as Administrator"});
                            rows.push_back({IDM_START_ITEM_PIN, ShellMenuGlyph::Pin, L"Pin to Taskbar"});
                        }
                        rows.push_back({IDM_START_ITEM_OPEN_DIR, ShellMenuGlyph::Folder, L"Open File Location"});
                        ShowShellDarkMenu(hwnd, scr, std::move(rows), {}, 196);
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
                FreeStartMenuBackBuffer();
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
        case WM_ERASEBKGND: {
            RECT rc{}; GetClientRect(hwnd, &rc);
            if (g_shell.hPopupBg) FillRect(reinterpret_cast<HDC>(wp), &rc, g_shell.hPopupBg);
            return 1;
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
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) { g_shell.lastPopupHiddenHwnd = hwnd; g_shell.lastPopupHiddenTick = GetTickCount64(); ShowWindow(hwnd, SW_HIDE); FreeCalPopupBackBuffer(); } return 0;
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
        case WM_ERASEBKGND: {
            RECT rc{}; GetClientRect(hwnd, &rc);
            if (g_shell.hPopupBg) FillRect(reinterpret_cast<HDC>(wp), &rc, g_shell.hPopupBg);
            return 1;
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
        int newH = ComputeVolumeFlyoutHeight();
        SetWindowPos(volHwnd, HWND_TOPMOST, vr.left, vr.bottom - newH, vr.right - vr.left, newH, SWP_NOACTIVATE);
        InvalidateRect(volHwnd, nullptr, FALSE);
    }
}

void SendMediaVirtualKey(WORD vk) {
    INPUT in[2]{};
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = vk;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = vk; in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

int ComputeVolumeFlyoutHeight() {
    int devH = g_shell.audioDevices.empty() ? 0 : 30;
    int mediaH = 32;
    int appH = g_shell.audioSessions.empty() ? 0 : (20 + static_cast<int>(g_shell.audioSessions.size()) * 48 + 8);
    return 78 + devH + mediaH + appH;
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

void FreeVolPopupBackBuffer() {
    if (g_shell.volBufDC) {
        if (g_shell.volBufOld) SelectObject(g_shell.volBufDC, g_shell.volBufOld);
        DeleteDC(g_shell.volBufDC);
        g_shell.volBufDC = nullptr;
        g_shell.volBufOld = nullptr;
    }
    if (g_shell.volBufBmp) { DeleteObject(g_shell.volBufBmp); g_shell.volBufBmp = nullptr; }
    g_shell.volBufW = g_shell.volBufH = 0;
}

void PaintVolumeFlyout(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.volBufDC || g_shell.volBufW != w || g_shell.volBufH != h) {
        FreeVolPopupBackBuffer();
        g_shell.volBufDC = CreateCompatibleDC(hdc);
        g_shell.volBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.volBufOld = SelectObject(g_shell.volBufDC, g_shell.volBufBmp);
        g_shell.volBufW = w;
        g_shell.volBufH = h;
    }
    HDC mem = g_shell.volBufDC;

    HBRUSH bg = CreateSolidBrush(ShellPopupBgColor());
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
            Gdiplus::Pen dBd((canSwitch && g_shell.volHoverDevice) ? GdipAccent(255) : Gdiplus::Color(255, 44, 54, 72), 1.0f);
            g.FillPath(&dBg, &dp);
            g.DrawPath(&dBd, &dp);

            SelectObject(mem, g_shell.hSmallFont);
            SetTextColor(mem, RGB(224, 234, 246));
            RECT devRc{20, 8, w - (canSwitch ? 34 : 20), 32};
            DrawTextW(mem, devName.c_str(), -1, &devRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            if (canSwitch) {
                Gdiplus::Pen swP(g_shell.volHoverDevice ? GdipAccent(255) : Gdiplus::Color(255, 140, 156, 178), 1.4f);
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
                Gdiplus::SolidBrush fillBr(GdipAccent(255));
                g.FillPath(&fillBr, &trkFill);
            }
            float thumbX = trackL + fillW;
            float thumbR = activeThumb ? 7.5f : 6.2f;
            Gdiplus::SolidBrush outerBr(Gdiplus::Color(255, 242, 248, 255));
            Gdiplus::SolidBrush innerBr(muted ? Gdiplus::Color(255, 140, 150, 166) : GdipAccent(255));
            g.FillEllipse(&outerBr, thumbX - thumbR, cy - thumbR, thumbR * 2.0f, thumbR * 2.0f);
            float inR = thumbR * 0.52f;
            g.FillEllipse(&innerBr, thumbX - inR, cy - inR, inR * 2.0f, inR * 2.0f);
        };

        bool mHov = (g_shell.volHoverMuteRow == 0);
        Gdiplus::GraphicsPath mp;
        AddRoundedRectPath(mp, 12.0f, static_cast<float>(devOff + 34), 32.0f, 32.0f, 8.0f);
        Gdiplus::SolidBrush mBg(mHov ? Gdiplus::Color(255, 42, 52, 70) : Gdiplus::Color(255, 28, 34, 46));
        Gdiplus::Pen mBd(g_shell.volMuted ? Gdiplus::Color(255, 232, 92, 102) : (mHov ? GdipAccent(255) : Gdiplus::Color(255, 46, 56, 74)), 1.0f);
        g.FillPath(&mBg, &mp);
        g.DrawPath(&mBd, &mp);
        DrawSpeakerGlyph(g, 28.0f, static_cast<float>(devOff + 50), 1.0f, g_shell.volPercent, g_shell.volMuted);
        drawSlider(58.0f, static_cast<float>(w - 18), static_cast<float>(devOff + 50), 6.0f, g_shell.volPercent, g_shell.volMuted,
                   (g_shell.volDragging && g_shell.volDragRow == 0) || g_shell.volHoverSliderRow == 0);

        // Compact 3-button Media Transport bar (Prev | Play/Pause | Next) at y = devOff + 74
        {
            int my = devOff + 74;
            int mbw = (w - 24 - 12) / 3;
            for (int m = 0; m < 3; ++m) {
                int mx = 12 + m * (mbw + 6);
                bool mH = (g_shell.volHoverMediaBtn == m);
                Gdiplus::GraphicsPath mbp;
                AddRoundedRectPath(mbp, static_cast<float>(mx), static_cast<float>(my), static_cast<float>(mbw), 24.0f, 6.0f);
                Gdiplus::SolidBrush mediaBg(mH ? Gdiplus::Color(255, 42, 52, 70) : Gdiplus::Color(255, 26, 32, 44));
                Gdiplus::Pen mediaBd(mH ? GdipAccent(255) : Gdiplus::Color(255, 44, 54, 72), 1.0f);
                g.FillPath(&mediaBg, &mbp);
                g.DrawPath(&mediaBd, &mbp);

                float bx = mx + mbw * 0.5f, by = my + 12.0f;
                Gdiplus::Color ic = mH ? GdipAccent(255) : Gdiplus::Color(255, 224, 234, 246);
                Gdiplus::SolidBrush ib(ic);
                Gdiplus::Pen ip(ic, 1.5f);
                if (m == 0) { // Previous
                    g.DrawLine(&ip, bx - 5.0f, by - 4.0f, bx - 5.0f, by + 4.0f);
                    Gdiplus::PointF tri[3] = {{bx + 4.5f, by - 4.2f}, {bx - 3.2f, by}, {bx + 4.5f, by + 4.2f}};
                    g.FillPolygon(&ib, tri, 3);
                } else if (m == 1) { // Play/Pause
                    Gdiplus::PointF tri[3] = {{bx - 5.5f, by - 4.2f}, {bx + 0.5f, by}, {bx - 5.5f, by + 4.2f}};
                    g.FillPolygon(&ib, tri, 3);
                    g.DrawLine(&ip, bx + 2.8f, by - 4.0f, bx + 2.8f, by + 4.0f);
                    g.DrawLine(&ip, bx + 5.8f, by - 4.0f, bx + 5.8f, by + 4.0f);
                } else { // Next
                    Gdiplus::PointF tri[3] = {{bx - 4.5f, by - 4.2f}, {bx + 3.2f, by}, {bx - 4.5f, by + 4.2f}};
                    g.FillPolygon(&ib, tri, 3);
                    g.DrawLine(&ip, bx + 5.0f, by - 4.0f, bx + 5.0f, by + 4.0f);
                }
            }
        }

        const int appBaseY = devOff + 108;
        if (!g_shell.audioSessions.empty()) {
            HPEN sep = CreatePen(PS_SOLID, 1, RGB(38, 46, 62));
            HGDIOBJ osp = SelectObject(mem, sep);
            MoveToEx(mem, 12, appBaseY - 2, nullptr); LineTo(mem, w - 12, appBaseY - 2);
            SelectObject(mem, osp); DeleteObject(sep);

            SelectObject(mem, g_shell.hSmallFont);
            SetTextColor(mem, ShellAccentColor());
            RECT mixHdr{14, appBaseY + 2, w - 14, appBaseY + 18};
            DrawTextW(mem, L"APP MIXER", -1, &mixHdr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            for (size_t i = 0; i < g_shell.audioSessions.size(); ++i) {
                const auto& app = g_shell.audioSessions[i];
                int row = static_cast<int>(i) + 1;
                int y = appBaseY + 20 + static_cast<int>(i) * 48;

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
                Gdiplus::Pen amBd(app.muted ? Gdiplus::Color(255, 232, 92, 102) : (aHov ? GdipAccent(255) : Gdiplus::Color(255, 46, 56, 74)), 1.0f);
                g.FillPath(&amBg, &amp);
                g.DrawPath(&amBd, &amp);
                DrawSpeakerGlyph(g, 24.0f, static_cast<float>(y + 32), 0.78f, app.percent, app.muted);

                drawSlider(46.0f, static_cast<float>(w - 18), static_cast<float>(y + 32), 5.0f, app.percent, app.muted,
                           (g_shell.volDragging && g_shell.volDragRow == row) || g_shell.volHoverSliderRow == row);
            }
        }
    }

    HPEN bd = CreatePen(PS_SOLID, 1, ShellBorderColor());
    HGDIOBJ op = SelectObject(mem, bd), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(bd);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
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
            if (pt.y >= devOff + 128 && !g_shell.audioSessions.empty()) {
                int idx = (pt.y - (devOff + 128)) / 48;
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
            if (pt.y >= devOff + 74 && pt.y <= devOff + 98) {
                int mbw = (vr.right - 24 - 12) / 3;
                for (int m = 0; m < 3; ++m) {
                    int mx = 12 + m * (mbw + 6);
                    if (pt.x >= mx && pt.x <= mx + mbw) {
                        const WORD vks[3] = {VK_MEDIA_PREV_TRACK, VK_MEDIA_PLAY_PAUSE, VK_MEDIA_NEXT_TRACK};
                        SendMediaVirtualKey(vks[m]);
                        return 0;
                    }
                }
            }
            for (size_t i = 0; i < g_shell.audioSessions.size(); ++i) {
                int y = devOff + 128 + static_cast<int>(i) * 48;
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
            int hm = -1, hs = -1, hMedia = -1;
            RECT muteRc{12, devOff + 34, 44, devOff + 66};
            if (PtInRect(&muteRc, pt)) hm = 0;
            else if (pt.x >= 50 && pt.y >= devOff + 32 && pt.y <= devOff + 68) hs = 0;
            else if (pt.y >= devOff + 74 && pt.y <= devOff + 98) {
                int mbw = (vr.right - 24 - 12) / 3;
                for (int m = 0; m < 3; ++m) {
                    int mx = 12 + m * (mbw + 6);
                    if (pt.x >= mx && pt.x <= mx + mbw) { hMedia = m; break; }
                }
            } else {
                for (size_t i = 0; i < g_shell.audioSessions.size(); ++i) {
                    int y = devOff + 128 + static_cast<int>(i) * 48;
                    RECT aMute{12, y + 21, 36, y + 43};
                    if (PtInRect(&aMute, pt)) { hm = static_cast<int>(i) + 1; break; }
                    if (pt.x >= 40 && pt.y >= y + 20 && pt.y <= y + 44) { hs = static_cast<int>(i) + 1; break; }
                }
            }
            if (hd != g_shell.volHoverDevice || hm != g_shell.volHoverMuteRow || hs != g_shell.volHoverSliderRow || hMedia != g_shell.volHoverMediaBtn) {
                g_shell.volHoverDevice = hd;
                g_shell.volHoverMuteRow = hm;
                g_shell.volHoverSliderRow = hs;
                g_shell.volHoverMediaBtn = hMedia;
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
                FreeVolPopupBackBuffer();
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

void SubmitRunDialog(HWND hwnd, bool forceAdmin) {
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
            if (g_shell.hRunDlgBg) DeleteObject(g_shell.hRunDlgBg);
            if (g_shell.hRunDlgInput) DeleteObject(g_shell.hRunDlgInput);
            g_shell.hRunDlgBg = CreateSolidBrush(RGB(26, 31, 42));
            g_shell.hRunDlgInput = CreateSolidBrush(RGB(38, 46, 62));

            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND lbl = CreateWindowExW(0, L"STATIC", L"Type a program, folder, or command (Ctrl+Shift+Enter = Admin):",
                WS_CHILD | WS_VISIBLE, 14, 12, 392, 18, hwnd, nullptr, hInst, nullptr);
            g_shell.runCombo = CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL | WS_TABSTOP,
                14, 36, 392, 220, hwnd, ToMenuId(ID_RUN_COMBO), hInst, nullptr);
            // Separate 16x16 checkbox + clickable bright STATIC label (immune to Win32 dark-mode black checkbox text bug)
            g_shell.runAdminChk = CreateWindowExW(0, L"BUTTON", L"",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP,
                14, 71, 16, 18, hwnd, ToMenuId(ID_RUN_ADMIN), hInst, nullptr);
            HWND chkLbl = CreateWindowExW(0, L"STATIC", L"Run as Administrator",
                WS_CHILD | WS_VISIBLE | SS_NOTIFY,
                36, 71, 165, 18, hwnd, ToMenuId(ID_RUN_ADMIN_LBL), hInst, nullptr);
            HWND bOk = CreateWindowExW(0, L"BUTTON", L"Run", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
                160, 102, 78, 28, hwnd, ToMenuId(ID_RUN_OK), hInst, nullptr);
            HWND bBrowse = CreateWindowExW(0, L"BUTTON", L"Browse...", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                244, 102, 80, 28, hwnd, ToMenuId(ID_RUN_BROWSE), hInst, nullptr);
            HWND bCancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                330, 102, 76, 28, hwnd, ToMenuId(ID_RUN_CANCEL), hInst, nullptr);

            for (HWND c : {lbl, g_shell.runCombo, g_shell.runAdminChk, chkLbl, bOk, bBrowse, bCancel}) {
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
                SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
            }
            SetWindowTheme(g_shell.runAdminChk, L"", L"");

            auto hist = LoadRunHistory();
            for (const auto& item : hist) {
                SendMessageW(g_shell.runCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
            }
            if (!hist.empty()) SendMessageW(g_shell.runCombo, CB_SETCURSEL, 0, 0);
            return 0;
        }
        case WM_ERASEBKGND: {
            RECT rc{}; GetClientRect(hwnd, &rc);
            FillRect(reinterpret_cast<HDC>(wp), &rc, g_shell.hRunDlgBg ? g_shell.hRunDlgBg : g_shell.hPopupBg);
            return 1;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(244, 248, 255));
            SetBkColor(hdc, RGB(38, 46, 62));
            return reinterpret_cast<LRESULT>(g_shell.hRunDlgInput ? g_shell.hRunDlgInput : g_shell.hPopupInput);
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(240, 246, 252));
            SetBkColor(hdc, RGB(26, 31, 42));
            return reinterpret_cast<LRESULT>(g_shell.hRunDlgBg ? g_shell.hRunDlgBg : g_shell.hPopupBg);
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_RUN_ADMIN_LBL && HIWORD(wp) == STN_CLICKED && g_shell.runAdminChk) {
                LRESULT cur = SendMessageW(g_shell.runAdminChk, BM_GETCHECK, 0, 0);
                SendMessageW(g_shell.runAdminChk, BM_SETCHECK, (cur == BST_CHECKED) ? BST_UNCHECKED : BST_CHECKED, 0);
                return 0;
            }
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
            if (g_shell.hRunDlgBg) { DeleteObject(g_shell.hRunDlgBg); g_shell.hRunDlgBg = nullptr; }
            if (g_shell.hRunDlgInput) { DeleteObject(g_shell.hRunDlgInput); g_shell.hRunDlgInput = nullptr; }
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
    int runY = g_shell.taskbarOnTop ? (g_shell.taskbarHeight + 18) : std::max<int>(20, sh - g_shell.taskbarHeight - h - 18);
    g_shell.hwndRunDlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"ShellBaiRunDialog", L"Run - ShellBai",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, 18, runY,
        w, h, nullptr, nullptr, hInst, nullptr);
    if (g_shell.hwndRunDlg) {
        ForceWindowToForeground(g_shell.hwndRunDlg);
        if (g_shell.runCombo) { SetFocus(g_shell.runCombo); SendMessageW(g_shell.runCombo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1)); }
    }
}

// ==============================================================================
// Built-In Stock-Style Alt+F4 Shut Down Windows Dialog (Zero Idle RAM)
// ==============================================================================
static const wchar_t* kPowerActionLabels[5] = {
    L"Shut down",
    L"Restart",
    L"Sign out",
    L"Sleep",
    L"Lock",
};

static const wchar_t* kPowerActionDescs[5] = {
    L"Closes all apps and turns off the PC.",
    L"Closes all apps, turns off the PC, and then turns it on again.",
    L"Closes all apps and signs you out of Windows.",
    L"The PC stays on but uses low power. Apps stay open.",
    L"Locks the PC and returns to the sign-in screen.",
};

void SubmitPowerDialog(HWND hwnd) {
    if (!g_shell.powerCombo) return;
    int sel = static_cast<int>(SendMessageW(g_shell.powerCombo, CB_GETCURSEL, 0, 0));
    DestroyWindow(hwnd);
    switch (sel) {
        case 0: LaunchPath(L"shutdown.exe", L"/s /t 0"); break;
        case 1: LaunchPath(L"shutdown.exe", L"/r /t 0"); break;
        case 2: ExitWindowsEx(EWX_LOGOFF, SHTDN_REASON_MAJOR_OTHER); break;
        case 3: LaunchPath(L"rundll32.exe", L"powrprof.dll,SetSuspendState 0,1,0"); break;
        case 4: LockWorkStation(); break;
        default: break;
    }
}

LRESULT CALLBACK PowerDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyDarkPopupStyle(hwnd);
            if (g_shell.hPowerDlgBg) DeleteObject(g_shell.hPowerDlgBg);
            if (g_shell.hPowerDlgInput) DeleteObject(g_shell.hPowerDlgInput);
            g_shell.hPowerDlgBg = CreateSolidBrush(RGB(26, 31, 42));
            g_shell.hPowerDlgInput = CreateSolidBrush(RGB(38, 46, 62));

            HINSTANCE hInst = GetModuleHandleW(nullptr);
            HWND hdr = CreateWindowExW(0, L"STATIC", L"What do you want the computer to do?",
                WS_CHILD | WS_VISIBLE, 16, 14, 328, 20, hwnd, nullptr, hInst, nullptr);
            g_shell.powerCombo = CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                16, 40, 328, 180, hwnd, ToMenuId(ID_POWER_COMBO), hInst, nullptr);
            g_shell.powerDesc = CreateWindowExW(0, L"STATIC", kPowerActionDescs[0],
                WS_CHILD | WS_VISIBLE, 16, 74, 328, 34, hwnd, nullptr, hInst, nullptr);
            HWND bOk = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
                182, 118, 78, 28, hwnd, ToMenuId(ID_POWER_OK), hInst, nullptr);
            HWND bCancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                266, 118, 78, 28, hwnd, ToMenuId(ID_POWER_CANCEL), hInst, nullptr);

            for (HWND c : {hdr, g_shell.powerCombo, g_shell.powerDesc, bOk, bCancel}) {
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hFont), TRUE);
                SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
            }
            SendMessageW(hdr, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hBoldFont), TRUE);
            SendMessageW(g_shell.powerDesc, WM_SETFONT, reinterpret_cast<WPARAM>(g_shell.hSmallFont), TRUE);

            for (const wchar_t* lbl : kPowerActionLabels) {
                SendMessageW(g_shell.powerCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl));
            }
            SendMessageW(g_shell.powerCombo, CB_SETCURSEL, 0, 0);
            return 0;
        }
        case WM_ERASEBKGND: {
            RECT rc{}; GetClientRect(hwnd, &rc);
            FillRect(reinterpret_cast<HDC>(wp), &rc, g_shell.hPowerDlgBg ? g_shell.hPowerDlgBg : g_shell.hPopupBg);
            return 1;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, RGB(244, 248, 255));
            SetBkColor(hdc, RGB(38, 46, 62));
            return reinterpret_cast<LRESULT>(g_shell.hPowerDlgInput ? g_shell.hPowerDlgInput : g_shell.hPopupInput);
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            HWND ctrl = reinterpret_cast<HWND>(lp);
            SetTextColor(hdc, (ctrl == g_shell.powerDesc) ? RGB(172, 186, 206) : RGB(240, 246, 252));
            SetBkColor(hdc, RGB(26, 31, 42));
            return reinterpret_cast<LRESULT>(g_shell.hPowerDlgBg ? g_shell.hPowerDlgBg : g_shell.hPopupBg);
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_POWER_COMBO && HIWORD(wp) == CBN_SELCHANGE && g_shell.powerCombo && g_shell.powerDesc) {
                int sel = std::clamp<int>(static_cast<int>(SendMessageW(g_shell.powerCombo, CB_GETCURSEL, 0, 0)), 0, 4);
                SetWindowTextW(g_shell.powerDesc, kPowerActionDescs[sel]);
                return 0;
            }
            if (id == ID_POWER_OK) { SubmitPowerDialog(hwnd); return 0; }
            if (id == ID_POWER_CANCEL) { DestroyWindow(hwnd); return 0; }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_shell.hPowerDlgBg) { DeleteObject(g_shell.hPowerDlgBg); g_shell.hPowerDlgBg = nullptr; }
            if (g_shell.hPowerDlgInput) { DeleteObject(g_shell.hPowerDlgInput); g_shell.hPowerDlgInput = nullptr; }
            g_shell.hwndPowerDlg = nullptr;
            g_shell.powerCombo = nullptr;
            g_shell.powerDesc = nullptr;
            TrimProcessWorkingSet();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void OpenBuiltInPowerDialog() {
    CloseAllPopups();
    if (g_shell.hwndPowerDlg && IsWindow(g_shell.hwndPowerDlg)) {
        ForceWindowToForeground(g_shell.hwndPowerDlg);
        if (g_shell.powerCombo) SetFocus(g_shell.powerCombo);
        return;
    }

    static bool regPower = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!regPower) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = PowerDialogProc; wc.hInstance = hInst;
        wc.hIcon = LoadAppIcon(false); wc.hIconSm = LoadAppIcon(true);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hbrBackground = g_shell.hPopupBg;
        wc.lpszClassName = L"ShellBaiPowerDialog";
        RegisterClassExW(&wc);
        regPower = true;
    }

    RECT wr{0, 0, 360, 158};
    AdjustWindowRectEx(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_TOPMOST | WS_EX_DLGMODALFRAME);
    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;
    int sx = std::max<int>(0, (GetSystemMetrics(SM_CXSCREEN) - winW) / 2);
    int sy = std::max<int>(0, (GetSystemMetrics(SM_CYSCREEN) - winH) / 2);

    g_shell.hwndPowerDlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"ShellBaiPowerDialog", L"Shut Down Windows - ShellBai",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, sx, sy, winW, winH,
        nullptr, nullptr, hInst, nullptr);
    if (g_shell.hwndPowerDlg) {
        ForceWindowToForeground(g_shell.hwndPowerDlg);
        if (g_shell.powerCombo) SetFocus(g_shell.powerCombo);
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

void FreeCalPopupBackBuffer() {
    if (g_shell.calBufDC) {
        if (g_shell.calBufOld) SelectObject(g_shell.calBufDC, g_shell.calBufOld);
        DeleteDC(g_shell.calBufDC);
        g_shell.calBufDC = nullptr;
        g_shell.calBufOld = nullptr;
    }
    if (g_shell.calBufBmp) { DeleteObject(g_shell.calBufBmp); g_shell.calBufBmp = nullptr; }
    g_shell.calBufW = g_shell.calBufH = 0;
}

void PaintDarkCalendar(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_shell.calBufDC || g_shell.calBufW != w || g_shell.calBufH != h) {
        FreeCalPopupBackBuffer();
        g_shell.calBufDC = CreateCompatibleDC(hdc);
        g_shell.calBufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_shell.calBufOld = SelectObject(g_shell.calBufDC, g_shell.calBufBmp);
        g_shell.calBufW = w;
        g_shell.calBufH = h;
    }
    HDC mem = g_shell.calBufDC;

    HBRUSH bg = CreateSolidBrush(ShellPopupBgColor());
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
            HBRUSH nb = hov ? g_shell.hHoverBrush : g_shell.hPopupInput;
            HPEN np = hov ? g_shell.hAccentPen : g_shell.hBorderPen;
            if (nb && np) {
                HGDIOBJ ob = SelectObject(mem, nb), op = SelectObject(mem, np);
                RoundRect(mem, navRcs[i].left, navRcs[i].top, navRcs[i].right, navRcs[i].bottom, 6, 6);
                SelectObject(mem, ob); SelectObject(mem, op);
            }

            float cx = (navRcs[i].left + navRcs[i].right) * 0.5f;
            float cy = (navRcs[i].top + navRcs[i].bottom) * 0.5f;
            Gdiplus::Color c = hov ? GdipAccent(255) : Gdiplus::Color(255, 220, 230, 242);
            Gdiplus::Pen gp(c, 1.6f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);
            if (i == 0) {
                g.DrawRectangle(&gp, cx - 5.0f, cy - 4.5f, 10.0f, 9.0f);
                g.DrawLine(&gp, cx - 5.0f, cy - 1.5f, cx + 5.0f, cy - 1.5f);
                Gdiplus::SolidBrush dot(GdipAccent(255));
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
    SetTextColor(mem, ShellAccentColor());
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
            HBRUSH cb = isToday ? g_shell.hAccentBrush : g_shell.hHoverBrush;
            HPEN cp = isToday ? g_shell.hAccentPen : g_shell.hBorderPen;
            if (cb && cp) {
                HGDIOBJ ob = SelectObject(mem, cb), op = SelectObject(mem, cp);
                RoundRect(mem, cr.left, cr.top, cr.right, cr.bottom, 7, 7);
                SelectObject(mem, ob); SelectObject(mem, op);
            }
        }

        SelectObject(mem, isToday ? g_shell.hBoldFont : g_shell.hSmallFont);
        SetTextColor(mem, isToday ? RGB(10, 14, 20) : (inMonth ? RGB(230, 238, 248) : RGB(94, 106, 124)));
        std::wstring dStr = std::to_wstring(dispDay);
        DrawTextW(mem, dStr.c_str(), -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    HPEN border = CreatePen(PS_SOLID, 1, ShellBorderColor());
    HGDIOBJ op = SelectObject(mem, border), ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, w, h);
    SelectObject(mem, ob); SelectObject(mem, op); DeleteObject(border);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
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



} // namespace shellbai
