#include "app_common.hpp"

#include <windowsx.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr int REG_TOOLBAR_H = 30;
constexpr int REG_ADDR_Y = REG_TOOLBAR_H + 6;
constexpr int REG_ADDR_H = 26;
constexpr int REG_BODY_Y = REG_ADDR_Y + REG_ADDR_H + 6;
constexpr int REG_STATUS_H = 24;

constexpr COLORREF COL_BG = RGB(18, 21, 28);
constexpr COLORREF COL_SURFACE = RGB(25, 30, 40);
constexpr COLORREF COL_HOVER = RGB(38, 46, 62);
constexpr COLORREF COL_BORDER = RGB(45, 54, 70);
constexpr COLORREF COL_TEXT = RGB(236, 242, 248);
constexpr COLORREF COL_MUTED = RGB(150, 162, 180);

enum RegControlId : int {
    ID_REG_ADDRESS = 1001,
    ID_REG_TREE,
    ID_REG_LIST,

    IDM_REG_NEW_KEY = 2001,
    IDM_REG_DEL_KEY,
    IDM_REG_NEW_SZ,
    IDM_REG_NEW_DWORD,
    IDM_REG_EDIT_VAL,
    IDM_REG_DEL_VAL,
    IDM_REG_EXPORT,
    IDM_REG_REFRESH
};

struct RegBtn {
    int cmdId;
    const wchar_t* label;
    RECT rc{};
};

struct RegNodeInfo {
    HKEY root = nullptr;
    std::wstring subPath;
};

struct RegValueEntry {
    std::wstring name;
    DWORD type = REG_NONE;
    std::wstring typeStr;
    std::wstring dataStr;
};

struct RegState {
    HWND hwnd = nullptr;
    HWND hwndTooltip = nullptr;
    HDC bufDC = nullptr;
    HBITMAP bufBmp = nullptr;
    HGDIOBJ bufOld = nullptr;
    int bufW = 0;
    int bufH = 0;
    HWND hwndAddr = nullptr;
    HWND hwndTree = nullptr;
    HWND hwndList = nullptr;
    HFONT hFont = nullptr;
    HFONT hSmallFont = nullptr;
    HBRUSH hBgBrush = nullptr;
    HBRUSH hEditBrush = nullptr;
    HBRUSH hHoverBrush = nullptr;
    HPEN hBorderPen = nullptr;
    HPEN hHoverPen = nullptr;

    HKEY currentRoot = nullptr;
    std::wstring currentSubPath;
    std::wstring statusText = L"Ready";
    std::vector<RegValueEntry> values;
    std::vector<RegBtn> buttons;
    int hoverBtn = -1;
};

RegState g_reg;

std::wstring RootToName(HKEY root) {
    if (root == HKEY_CLASSES_ROOT) return L"HKEY_CLASSES_ROOT";
    if (root == HKEY_CURRENT_USER) return L"HKEY_CURRENT_USER";
    if (root == HKEY_LOCAL_MACHINE) return L"HKEY_LOCAL_MACHINE";
    if (root == HKEY_USERS) return L"HKEY_USERS";
    if (root == HKEY_CURRENT_CONFIG) return L"HKEY_CURRENT_CONFIG";
    return L"";
}

std::wstring RegTypeToString(DWORD type) {
    switch (type) {
        case REG_SZ: return L"REG_SZ";
        case REG_EXPAND_SZ: return L"REG_EXPAND_SZ";
        case REG_BINARY: return L"REG_BINARY";
        case REG_DWORD: return L"REG_DWORD";
        case REG_QWORD: return L"REG_QWORD";
        case REG_MULTI_SZ: return L"REG_MULTI_SZ";
        default: return L"REG_UNKNOWN";
    }
}

std::wstring FormatRegData(DWORD type, const std::vector<BYTE>& data) {
    if (type == REG_SZ || type == REG_EXPAND_SZ) {
        if (data.size() < sizeof(wchar_t)) return L"";
        const wchar_t* s = reinterpret_cast<const wchar_t*>(data.data());
        return std::wstring(s, wcsnlen(s, data.size() / sizeof(wchar_t)));
    }
    if (type == REG_DWORD && data.size() >= sizeof(DWORD)) {
        DWORD v = *reinterpret_cast<const DWORD*>(data.data());
        wchar_t buf[64]{}; swprintf_s(buf, L"0x%08x (%u)", v, v); return buf;
    }
    if (type == REG_QWORD && data.size() >= sizeof(uint64_t)) {
        uint64_t v = *reinterpret_cast<const uint64_t*>(data.data());
        wchar_t buf[64]{}; swprintf_s(buf, L"0x%016llx (%llu)", v, v); return buf;
    }
    std::wstring hex;
    size_t count = std::min<size_t>(data.size(), 32);
    wchar_t b[8]{};
    for (size_t i = 0; i < count; ++i) { swprintf_s(b, L"%02x ", data[i]); hex += b; }
    if (data.size() > 32) hex += L"...";
    return hex;
}

void SetRegStatus(const std::wstring& s) {
    g_reg.statusText = s;
    if (g_reg.hwnd) InvalidateRect(g_reg.hwnd, nullptr, FALSE);
}

bool PromptRegInput(HWND parent, const wchar_t* title, const wchar_t* label, std::wstring& value) {
    struct DlgData { std::wstring text; bool ok = false; HWND edit = nullptr; } d{value, false, nullptr};
    const wchar_t* cls = L"RegBaiDarkPromptDlg";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* p = reinterpret_cast<DlgData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_CREATE) { ApplyDarkModeToWindow(hwnd); SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams)); return 0; }
        if (msg == WM_CTLCOLOREDIT) { HDC hdc = reinterpret_cast<HDC>(wp); SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_SURFACE); return reinterpret_cast<LRESULT>(g_reg.hEditBrush); }
        if (msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLORBTN) { HDC hdc = reinterpret_cast<HDC>(wp); SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_BG); return reinterpret_cast<LRESULT>(g_reg.hBgBrush); }
        if (msg == WM_COMMAND) {
            if (LOWORD(wp) == IDOK && p) {
                int len = GetWindowTextLengthW(p->edit);
                p->text.resize(static_cast<size_t>(len));
                if (len > 0) GetWindowTextW(p->edit, p->text.data(), len + 1);
                p->ok = true; DestroyWindow(hwnd); return 0;
            }
            if (LOWORD(wp) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        }
        if (msg == WM_CLOSE) { DestroyWindow(hwnd); return 0; }
        return DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = g_reg.hBgBrush;
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    RECT pr{}; GetWindowRect(parent, &pr);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, cls, title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        pr.left + 120, pr.top + 120, 400, 145, parent, nullptr, wc.hInstance, &d);
    if (!dlg) return false;

    HWND lbl = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE, 14, 14, 360, 20, dlg, nullptr, wc.hInstance, nullptr);
    d.edit = CreateWindowExW(0, L"EDIT", value.c_str(), WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 14, 38, 356, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND okBtn = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 204, 74, 80, 26, dlg, ToMenuId(IDOK), wc.hInstance, nullptr);
    HWND cBtn = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 290, 74, 80, 26, dlg, ToMenuId(IDCANCEL), wc.hInstance, nullptr);
    for (HWND c : {lbl, d.edit, okBtn, cBtn}) {
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_reg.hFont), TRUE);
        SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
    }

    EnableWindow(parent, FALSE); SetFocus(d.edit); SendMessageW(d.edit, EM_SETSEL, 0, -1);
    MSG m{};
    while (IsWindow(dlg) && GetMessageW(&m, nullptr, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN) { SendMessageW(dlg, WM_COMMAND, IDOK, 0); continue; }
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) { SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0); continue; }
        TranslateMessage(&m); DispatchMessageW(&m);
    }
    EnableWindow(parent, TRUE); SetForegroundWindow(parent);
    if (d.ok) { value = d.text; return true; }
    return false;
}

void LoadValuesForKey(HKEY root, const std::wstring& subPath) {
    g_reg.currentRoot = root;
    g_reg.currentSubPath = subPath;
    g_reg.values.clear();

    std::wstring fullPath = RootToName(root);
    if (!subPath.empty()) fullPath += L"\\" + subPath;
    SetWindowTextW(g_reg.hwndAddr, fullPath.c_str());

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subPath.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD valCount = 0, maxNameLen = 0, maxDataLen = 0;
        if (RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                             &valCount, &maxNameLen, &maxDataLen, nullptr, nullptr) == ERROR_SUCCESS) {
            std::vector<wchar_t> nameBuf(static_cast<size_t>(maxNameLen) + 2);
            std::vector<BYTE> dataBuf(static_cast<size_t>(maxDataLen) + 4);
            for (DWORD i = 0; i < valCount; ++i) {
                DWORD nameLen = maxNameLen + 1, dataLen = maxDataLen + 2, type = 0;
                if (RegEnumValueW(hKey, i, nameBuf.data(), &nameLen, nullptr, &type, dataBuf.data(), &dataLen) == ERROR_SUCCESS) {
                    std::vector<BYTE> slice(dataBuf.begin(), dataBuf.begin() + dataLen);
                    RegValueEntry e;
                    e.name = nameLen > 0 ? std::wstring(nameBuf.data(), nameLen) : L"(Default)";
                    e.type = type; e.typeStr = RegTypeToString(type); e.dataStr = FormatRegData(type, slice);
                    g_reg.values.push_back(std::move(e));
                }
            }
        }
        RegCloseKey(hKey);
    }

    ListView_SetItemCountEx(g_reg.hwndList, static_cast<int>(g_reg.values.size()), LVSICF_NOSCROLL);
    InvalidateRect(g_reg.hwndList, nullptr, FALSE);
    SetRegStatus(fullPath + L" (" + std::to_wstring(g_reg.values.size()) + L" values)");
    TrimProcessWorkingSet();
}

HTREEITEM InsertRegTreeNode(HTREEITEM parent, const std::wstring& label, HKEY root, const std::wstring& subPath) {
    auto* info = new RegNodeInfo{root, subPath};
    TVINSERTSTRUCTW tvis{}; tvis.hParent = parent; tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_PARAM; tvis.item.pszText = const_cast<wchar_t*>(label.c_str()); tvis.item.lParam = reinterpret_cast<LPARAM>(info);
    HTREEITEM item = TreeView_InsertItem(g_reg.hwndTree, &tvis);
    if (item) {
        TVINSERTSTRUCTW dummy{}; dummy.hParent = item; dummy.hInsertAfter = TVI_LAST;
        dummy.item.mask = TVIF_TEXT | TVIF_PARAM; dummy.item.pszText = const_cast<wchar_t*>(L""); dummy.item.lParam = 0;
        TreeView_InsertItem(g_reg.hwndTree, &dummy);
    }
    return item;
}

void ExpandRegSubkeys(HTREEITEM hItem, const RegNodeInfo& info) {
    SendMessageW(g_reg.hwndTree, WM_SETREDRAW, FALSE, 0);
    HTREEITEM child = TreeView_GetChild(g_reg.hwndTree, hItem);
    while (child) { HTREEITEM next = TreeView_GetNextSibling(g_reg.hwndTree, child); TreeView_DeleteItem(g_reg.hwndTree, child); child = next; }

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(info.root, info.subPath.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD subCount = 0, maxSubLen = 0;
        if (RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, &subCount, &maxSubLen, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            std::vector<wchar_t> buf(static_cast<size_t>(maxSubLen) + 2);
            std::vector<std::wstring> names; names.reserve(subCount);
            for (DWORD i = 0; i < subCount; ++i) {
                DWORD len = maxSubLen + 1;
                if (RegEnumKeyExW(hKey, i, buf.data(), &len, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) names.emplace_back(buf.data(), len);
            }
            std::sort(names.begin(), names.end());
            for (const auto& name : names) {
                std::wstring nextPath = info.subPath.empty() ? name : (info.subPath + L"\\" + name);
                InsertRegTreeNode(hItem, name, info.root, nextPath);
            }
        }
        RegCloseKey(hKey);
    }
    SendMessageW(g_reg.hwndTree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_reg.hwndTree, nullptr, FALSE);
}

void EditSelectedValue() {
    int idx = ListView_GetNextItem(g_reg.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_reg.values.size() || !g_reg.currentRoot) return;
    const auto& v = g_reg.values[static_cast<size_t>(idx)];
    std::wstring valName = (v.name == L"(Default)") ? L"" : v.name;

    if (v.type == REG_SZ || v.type == REG_EXPAND_SZ) {
        std::wstring data = v.dataStr;
        if (!PromptRegInput(g_reg.hwnd, L"Edit String Value", v.name.c_str(), data)) return;
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, valName.c_str(), 0, v.type, reinterpret_cast<const BYTE*>(data.c_str()), static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(hKey); LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
        } else MessageBoxW(g_reg.hwnd, L"Access denied. Run ShellBai as Administrator to edit protected HKLM keys.", L"RegBai", MB_ICONWARNING | MB_OK);
    } else if (v.type == REG_QWORD) {
        std::wstring data = L"0";
        if (!PromptRegInput(g_reg.hwnd, L"Edit QWORD (Decimal or 0xHex)", v.name.c_str(), data)) return;
        uint64_t num = wcstoull(data.c_str(), nullptr, 0);
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, valName.c_str(), 0, REG_QWORD, reinterpret_cast<const BYTE*>(&num), sizeof(num));
            RegCloseKey(hKey); LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
        } else MessageBoxW(g_reg.hwnd, L"Access denied. Run ShellBai as Administrator to edit protected HKLM keys.", L"RegBai", MB_ICONWARNING | MB_OK);
    } else if (v.type == REG_DWORD) {
        std::wstring data = L"0";
        if (!PromptRegInput(g_reg.hwnd, L"Edit DWORD (Decimal or 0xHex)", v.name.c_str(), data)) return;
        DWORD num = static_cast<DWORD>(wcstoul(data.c_str(), nullptr, 0));
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, valName.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&num), sizeof(num));
            RegCloseKey(hKey); LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
        } else MessageBoxW(g_reg.hwnd, L"Access denied. Run ShellBai as Administrator to edit protected HKLM keys.", L"RegBai", MB_ICONWARNING | MB_OK);
    }
}

void LayoutRegButtons() {
    g_reg.buttons.clear();
    int x = 6;
    auto add = [&](int id, const wchar_t* tip, int bw) {
        g_reg.buttons.push_back(RegBtn{id, tip, {x, 4, x + bw, REG_TOOLBAR_H}});
        x += bw + 4;
    };
    add(IDM_REG_NEW_KEY,   L"New Subkey", 32);
    add(IDM_REG_DEL_KEY,   L"Delete Selected Key", 32);
    x += 6;
    add(IDM_REG_NEW_SZ,    L"New String Value (REG_SZ)", 32);
    add(IDM_REG_NEW_DWORD, L"New DWORD Value (32-bit)", 32);
    add(IDM_REG_EDIT_VAL,  L"Edit Selected Value", 32);
    add(IDM_REG_DEL_VAL,   L"Delete Selected Value", 32);
    x += 6;
    add(IDM_REG_EXPORT,    L"Export Branch (.reg)", 32);
    add(IDM_REG_REFRESH,   L"Refresh (F5)", 32);
}

void FreeRegBackBuffer() {
    if (g_reg.bufDC) {
        if (g_reg.bufOld) SelectObject(g_reg.bufDC, g_reg.bufOld);
        DeleteDC(g_reg.bufDC);
        g_reg.bufDC = nullptr;
        g_reg.bufOld = nullptr;
    }
    if (g_reg.bufBmp) { DeleteObject(g_reg.bufBmp); g_reg.bufBmp = nullptr; }
    g_reg.bufW = g_reg.bufH = 0;
}

void PaintRegChrome(HWND hwnd, HDC hdc) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!g_reg.bufDC || g_reg.bufW != w || g_reg.bufH != h) {
        FreeRegBackBuffer();
        g_reg.bufDC = CreateCompatibleDC(hdc);
        g_reg.bufBmp = CreateCompatibleBitmap(hdc, w, h);
        g_reg.bufOld = SelectObject(g_reg.bufDC, g_reg.bufBmp);
        g_reg.bufW = w;
        g_reg.bufH = h;
    }
    HDC mem = g_reg.bufDC;

    if (g_reg.hBgBrush) FillRect(mem, &rc, g_reg.hBgBrush);

    SetBkMode(mem, TRANSPARENT);
    SelectObject(mem, g_reg.hSmallFont);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        for (size_t i = 0; i < g_reg.buttons.size(); ++i) {
            const auto& b = g_reg.buttons[i];
            bool hov = (static_cast<int>(i) == g_reg.hoverBtn);
            HBRUSH br = hov ? g_reg.hHoverBrush : g_reg.hEditBrush;
            HPEN pen = hov ? g_reg.hHoverPen : g_reg.hBorderPen;
            if (br && pen) {
                HGDIOBJ ob = SelectObject(mem, br), op = SelectObject(mem, pen);
                RoundRect(mem, b.rc.left, b.rc.top, b.rc.right, b.rc.bottom, 6, 6);
                SelectObject(mem, ob); SelectObject(mem, op);
            }

            float cx = (b.rc.left + b.rc.right) * 0.5f;
            float cy = (b.rc.top + b.rc.bottom) * 0.5f;
            bool isDel = (b.cmdId == IDM_REG_DEL_KEY || b.cmdId == IDM_REG_DEL_VAL);
            Gdiplus::Color col = isDel ? (hov ? Gdiplus::Color(255, 248, 96, 108) : Gdiplus::Color(255, 224, 128, 134))
                                       : (hov ? Gdiplus::Color(255, 0, 198, 248) : Gdiplus::Color(255, 222, 234, 248));
            Gdiplus::Pen gp(col, 1.55f);
            gp.SetStartCap(Gdiplus::LineCapRound); gp.SetEndCap(Gdiplus::LineCapRound); gp.SetLineJoin(Gdiplus::LineJoinRound);

            switch (b.cmdId) {
                case IDM_REG_NEW_KEY: {
                    Gdiplus::Pen fp(hov ? Gdiplus::Color(255, 255, 218, 102) : Gdiplus::Color(255, 236, 192, 72), 1.5f);
                    fp.SetStartCap(Gdiplus::LineCapRound); fp.SetEndCap(Gdiplus::LineCapRound);
                    g.DrawRectangle(&fp, cx - 6.0f, cy - 2.8f, 12.0f, 8.2f);
                    g.DrawLine(&fp, cx - 6.0f, cy - 2.8f, cx - 4.6f, cy - 5.0f);
                    g.DrawLine(&fp, cx - 4.6f, cy - 5.0f, cx - 0.6f, cy - 5.0f);
                    g.DrawLine(&fp, cx - 0.6f, cy - 5.0f, cx + 0.6f, cy - 2.8f);
                    g.DrawLine(&fp, cx - 2.2f, cy + 1.3f, cx + 2.2f, cy + 1.3f);
                    g.DrawLine(&fp, cx, cy - 0.9f, cx, cy + 3.5f);
                    break;
                }
                case IDM_REG_DEL_KEY:
                case IDM_REG_DEL_VAL:
                    g.DrawLine(&gp, cx - 5.2f, cy - 3.6f, cx + 5.2f, cy - 3.6f);
                    g.DrawLine(&gp, cx - 1.8f, cy - 5.4f, cx + 1.8f, cy - 5.4f);
                    g.DrawRectangle(&gp, cx - 3.8f, cy - 3.4f, 7.6f, 8.8f);
                    g.DrawLine(&gp, cx - 1.3f, cy - 1.2f, cx - 1.3f, cy + 3.4f);
                    g.DrawLine(&gp, cx + 1.3f, cy - 1.2f, cx + 1.3f, cy + 3.4f);
                    break;
                case IDM_REG_NEW_SZ:
                    g.DrawLine(&gp, cx - 5.5f, cy - 4.0f, cx + 1.5f, cy - 4.0f);
                    g.DrawLine(&gp, cx - 2.0f, cy - 4.0f, cx - 2.0f, cy + 4.5f);
                    g.DrawLine(&gp, cx + 2.0f, cy + 1.5f, cx + 6.4f, cy + 1.5f);
                    g.DrawLine(&gp, cx + 4.2f, cy - 0.7f, cx + 4.2f, cy + 3.7f);
                    break;
                case IDM_REG_NEW_DWORD:
                    g.DrawEllipse(&gp, cx - 6.0f, cy - 4.0f, 5.2f, 8.0f);
                    g.DrawLine(&gp, cx + 2.0f, cy - 4.0f, cx + 2.0f, cy + 4.0f);
                    g.DrawLine(&gp, cx + 4.0f, cy + 2.0f, cx + 7.2f, cy + 2.0f);
                    g.DrawLine(&gp, cx + 5.6f, cy + 0.4f, cx + 5.6f, cy + 3.6f);
                    break;
                case IDM_REG_EDIT_VAL:
                    g.DrawLine(&gp, cx - 4.8f, cy + 4.8f, cx + 3.8f, cy - 3.8f);
                    g.DrawLine(&gp, cx + 1.4f, cy - 5.2f, cx + 5.2f, cy - 1.4f);
                    g.DrawLine(&gp, cx - 5.2f, cy + 5.2f, cx - 2.0f, cy + 4.8f);
                    break;
                case IDM_REG_EXPORT:
                    g.DrawRectangle(&gp, cx - 5.2f, cy - 1.2f, 10.4f, 6.4f);
                    g.DrawLine(&gp, cx, cy - 5.6f, cx, cy + 1.4f);
                    g.DrawLine(&gp, cx - 2.8f, cy - 1.2f, cx, cy + 1.6f);
                    g.DrawLine(&gp, cx + 2.8f, cy - 1.2f, cx, cy + 1.6f);
                    break;
                case IDM_REG_REFRESH: {
                    g.DrawArc(&gp, cx - 5.0f, cy - 5.0f, 10.0f, 10.0f, 35.0f, 285.0f);
                    Gdiplus::PointF h3[3] = {{cx + 1.5f, cy - 5.4f}, {cx + 4.8f, cy - 2.5f}, {cx + 1.3f, cy - 1.5f}};
                    g.DrawLines(&gp, h3, 3);
                    break;
                }
            }
        }
    }

    RECT stRc{0, h - REG_STATUS_H, w, h};
    if (g_reg.hEditBrush) FillRect(mem, &stRc, g_reg.hEditBrush);
    if (g_reg.hBorderPen) {
        HGDIOBJ op = SelectObject(mem, g_reg.hBorderPen);
        MoveToEx(mem, 0, h - REG_STATUS_H, nullptr); LineTo(mem, w, h - REG_STATUS_H);
        SelectObject(mem, op);
    }

    SetTextColor(mem, COL_MUTED);
    RECT stTxt{10, h - REG_STATUS_H, w - 10, h};
    DrawTextW(mem, g_reg.statusText.c_str(), -1, &stTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

LRESULT CALLBACK RegWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_reg.hwnd = hwnd;
            ApplyDarkModeToWindow(hwnd);
            g_reg.hBgBrush = CreateSolidBrush(COL_BG);
            g_reg.hEditBrush = CreateSolidBrush(COL_SURFACE);
            g_reg.hHoverBrush = CreateSolidBrush(COL_HOVER);
            g_reg.hBorderPen = CreatePen(PS_SOLID, 1, COL_BORDER);
            g_reg.hHoverPen = CreatePen(PS_SOLID, 1, RGB(72, 88, 114));
            HINSTANCE hInst = GetModuleHandleW(nullptr);

            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                g_reg.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
                LOGFONTW lfs = ncm.lfMessageFont; lfs.lfHeight = -12;
                g_reg.hSmallFont = CreateFontIndirectW(&lfs);
            } else {
                g_reg.hFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                g_reg.hSmallFont = g_reg.hFont;
            }

            LayoutRegButtons();
            g_reg.hwndTooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                hwnd, nullptr, hInst, nullptr);
            if (g_reg.hwndTooltip) {
                SetWindowPos(g_reg.hwndTooltip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                for (size_t i = 0; i < g_reg.buttons.size(); ++i) {
                    TOOLINFOW ti{sizeof(ti)}; ti.uFlags = TTF_SUBCLASS; ti.hwnd = hwnd; ti.uId = static_cast<UINT_PTR>(i + 1);
                    ti.rect = g_reg.buttons[i].rc; ti.lpszText = const_cast<wchar_t*>(g_reg.buttons[i].label);
                    SendMessageW(g_reg.hwndTooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
                }
            }

            g_reg.hwndAddr = CreateWindowExW(0, L"EDIT", L"Computer", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_ADDRESS), hInst, nullptr);
            g_reg.hwndTree = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_TREE), hInst, nullptr);
            SetWindowTheme(g_reg.hwndTree, L"DarkMode_Explorer", nullptr);
            ApplyDarkModeToWindow(g_reg.hwndTree);
            TreeView_SetBkColor(g_reg.hwndTree, COL_SURFACE);
            TreeView_SetTextColor(g_reg.hwndTree, COL_TEXT);

            g_reg.hwndList = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_LIST), hInst, nullptr);
            SetWindowTheme(g_reg.hwndList, L"DarkMode_ItemsView", nullptr);
            ApplyDarkModeToWindow(g_reg.hwndList);
            ListView_SetBkColor(g_reg.hwndList, COL_BG);
            ListView_SetTextColor(g_reg.hwndList, COL_TEXT);
            ListView_SetTextBkColor(g_reg.hwndList, COL_BG);
            ListView_SetExtendedListViewStyle(g_reg.hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

            if (HWND hHeader = ListView_GetHeader(g_reg.hwndList)) {
                SetWindowTheme(hHeader, L"DarkMode_ItemsView", nullptr);
                ApplyDarkModeToWindow(hHeader);
            }

            const struct { const wchar_t* name; int w; } cols[] = {{L"Name", 220}, {L"Type", 130}, {L"Data", 380}};
            for (int i = 0; i < 3; ++i) {
                LVCOLUMNW c{}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = const_cast<wchar_t*>(cols[i].name); c.cx = cols[i].w;
                ListView_InsertColumn(g_reg.hwndList, i, &c);
            }

            for (HWND c : {g_reg.hwndAddr, g_reg.hwndTree, g_reg.hwndList}) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_reg.hFont), TRUE);

            InsertRegTreeNode(TVI_ROOT, L"HKEY_CLASSES_ROOT", HKEY_CLASSES_ROOT, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_CURRENT_USER", HKEY_CURRENT_USER, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_LOCAL_MACHINE", HKEY_LOCAL_MACHINE, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_USERS", HKEY_USERS, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_CURRENT_CONFIG", HKEY_CURRENT_CONFIG, L"");
            return 0;
        }

        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hwnd, &ps);
            PaintRegChrome(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            SetTextColor(hdc, COL_TEXT); SetBkColor(hdc, COL_SURFACE);
            return reinterpret_cast<LRESULT>(g_reg.hEditBrush);
        }

        case WM_SIZE: {
            if (wp == SIZE_MINIMIZED) { FreeRegBackBuffer(); TrimProcessWorkingSet(); return 0; }
            int w = LOWORD(lp), h = HIWORD(lp);
            if (w <= 0 || h <= 0) return 0;
            int splitX = std::clamp(280, 150, std::max(150, w - 220));
            int bodyH = std::max(50, h - REG_BODY_Y - REG_STATUS_H);
            MoveWindow(g_reg.hwndAddr, 6, REG_ADDR_Y, std::max(50, w - 12), REG_ADDR_H, TRUE);
            MoveWindow(g_reg.hwndTree, 4, REG_BODY_Y, splitX - 4, bodyH, TRUE);
            MoveWindow(g_reg.hwndList, splitX + 4, REG_BODY_Y, std::max(50, w - splitX - 8), bodyH, TRUE);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int found = -1;
            for (size_t i = 0; i < g_reg.buttons.size(); ++i) if (PtInRect(&g_reg.buttons[i].rc, pt)) { found = static_cast<int>(i); break; }
            if (found != g_reg.hoverBtn) { g_reg.hoverBtn = found; InvalidateRect(hwnd, nullptr, FALSE); }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (g_reg.hoverBtn != -1) { g_reg.hoverBtn = -1; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;

        case WM_LBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto& b : g_reg.buttons) {
                if (PtInRect(&b.rc, pt)) { SendMessageW(hwnd, WM_COMMAND, static_cast<WPARAM>(b.cmdId), 0); return 0; }
            }
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wp)) {
                case IDM_REG_NEW_KEY: {
                    if (!g_reg.currentRoot) return 0;
                    std::wstring name = L"NewKey";
                    if (!PromptRegInput(hwnd, L"New Subkey", L"Subkey name:", name) || name.empty()) return 0;
                    std::wstring target = g_reg.currentSubPath.empty() ? name : (g_reg.currentSubPath + L"\\" + name);
                    HKEY hCreated = nullptr;
                    if (RegCreateKeyExW(g_reg.currentRoot, target.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &hCreated, nullptr) == ERROR_SUCCESS) {
                        RegCloseKey(hCreated);
                        HTREEITEM sel = TreeView_GetSelection(g_reg.hwndTree);
                        if (sel) { ExpandRegSubkeys(sel, RegNodeInfo{g_reg.currentRoot, g_reg.currentSubPath}); TreeView_Expand(g_reg.hwndTree, sel, TVE_EXPAND); }
                    } else MessageBoxW(hwnd, L"Access denied creating subkey.", L"RegBai", MB_ICONWARNING | MB_OK);
                    return 0;
                }
                case IDM_REG_DEL_KEY: {
                    if (!g_reg.currentRoot || g_reg.currentSubPath.empty()) return 0;
                    std::wstring prompt = L"Delete key and all its subkeys?\n" + RootToName(g_reg.currentRoot) + L"\\" + g_reg.currentSubPath;
                    if (MessageBoxW(hwnd, prompt.c_str(), L"Delete Registry Key", MB_ICONWARNING | MB_YESNO) != IDYES) return 0;
                    if (RegDeleteTreeW(g_reg.currentRoot, g_reg.currentSubPath.c_str()) == ERROR_SUCCESS) {
                        HTREEITEM sel = TreeView_GetSelection(g_reg.hwndTree);
                        if (sel) TreeView_DeleteItem(g_reg.hwndTree, sel);
                    } else MessageBoxW(hwnd, L"Access denied deleting key.", L"RegBai", MB_ICONWARNING | MB_OK);
                    return 0;
                }
                case IDM_REG_NEW_SZ: {
                    if (!g_reg.currentRoot) return 0;
                    std::wstring name = L"NewValue";
                    if (!PromptRegInput(hwnd, L"New String Value", L"Value name:", name)) return 0;
                    HKEY hKey = nullptr;
                    if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
                        const wchar_t empty[] = L"";
                        RegSetValueExW(hKey, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(empty), sizeof(empty));
                        RegCloseKey(hKey); LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
                    }
                    return 0;
                }
                case IDM_REG_NEW_DWORD: {
                    if (!g_reg.currentRoot) return 0;
                    std::wstring name = L"NewDword";
                    if (!PromptRegInput(hwnd, L"New DWORD Value", L"Value name:", name)) return 0;
                    HKEY hKey = nullptr;
                    if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
                        DWORD zero = 0;
                        RegSetValueExW(hKey, name.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
                        RegCloseKey(hKey); LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
                    }
                    return 0;
                }
                case IDM_REG_EDIT_VAL: EditSelectedValue(); return 0;
                case IDM_REG_DEL_VAL: {
                    int idx = ListView_GetNextItem(g_reg.hwndList, -1, LVNI_SELECTED);
                    if (idx < 0 || static_cast<size_t>(idx) >= g_reg.values.size() || !g_reg.currentRoot) return 0;
                    std::wstring name = (g_reg.values[static_cast<size_t>(idx)].name == L"(Default)") ? L"" : g_reg.values[static_cast<size_t>(idx)].name;
                    HKEY hKey = nullptr;
                    if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
                        RegDeleteValueW(hKey, name.c_str()); RegCloseKey(hKey); LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
                    }
                    return 0;
                }
                case IDM_REG_EXPORT: {
                    if (!g_reg.currentRoot) return 0;
                    std::wstring full = RootToName(g_reg.currentRoot);
                    if (!g_reg.currentSubPath.empty()) full += L"\\" + g_reg.currentSubPath;
                    std::wstring outFile = L"export.reg";
                    if (!PromptRegInput(hwnd, L"Export Key", L"Output .reg file path:", outFile) || outFile.empty()) return 0;
                    std::wstring cmd = L"reg.exe export \"" + full + L"\" \"" + outFile + L"\" /y";
                    STARTUPINFOW si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
                    PROCESS_INFORMATION pi{};
                    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                        WaitForSingleObject(pi.hProcess, 15000);
                        DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
                        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
                        SetRegStatus((code == 0) ? (L"Exported to: " + outFile) : L"Export failed.");
                    }
                    return 0;
                }
                case IDM_REG_REFRESH: if (g_reg.currentRoot) LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath); return 0;
            }
            break;
        }

        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lp);
            if (hdr->idFrom == ID_REG_TREE) {
                if (hdr->code == TVN_SELCHANGEDW) {
                    auto* info = reinterpret_cast<RegNodeInfo*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemNew.lParam);
                    if (info) LoadValuesForKey(info->root, info->subPath);
                    return 0;
                }
                if (hdr->code == TVN_ITEMEXPANDINGW) {
                    auto* nmtv = reinterpret_cast<NMTREEVIEWW*>(lp);
                    if (nmtv->action == TVE_EXPAND) {
                        auto* info = reinterpret_cast<RegNodeInfo*>(nmtv->itemNew.lParam);
                        HTREEITEM first = TreeView_GetChild(g_reg.hwndTree, nmtv->itemNew.hItem);
                        if (info && first) {
                            TVITEMW tvi{}; tvi.mask = TVIF_PARAM; tvi.hItem = first;
                            TreeView_GetItem(g_reg.hwndTree, &tvi);
                            if (tvi.lParam == 0) ExpandRegSubkeys(nmtv->itemNew.hItem, *info);
                        }
                    }
                    return 0;
                }
                if (hdr->code == TVN_DELETEITEMW) { delete reinterpret_cast<RegNodeInfo*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemOld.lParam); return 0; }
            } else if (hdr->idFrom == ID_REG_LIST) {
                if (hdr->code == LVN_GETDISPINFOW) {
                    auto* disp = reinterpret_cast<NMLVDISPINFOW*>(lp);
                    int row = disp->item.iItem;
                    if (row < 0 || static_cast<size_t>(row) >= g_reg.values.size()) return 0;
                    const auto& v = g_reg.values[static_cast<size_t>(row)];
                    if ((disp->item.mask & LVIF_TEXT) && disp->item.pszText && disp->item.cchTextMax > 0) {
                        size_t maxLen = static_cast<size_t>(disp->item.cchTextMax);
                        switch (disp->item.iSubItem) {
                            case 0: wcsncpy_s(disp->item.pszText, maxLen, v.name.c_str(), _TRUNCATE); break;
                            case 1: wcsncpy_s(disp->item.pszText, maxLen, v.typeStr.c_str(), _TRUNCATE); break;
                            case 2: wcsncpy_s(disp->item.pszText, maxLen, v.dataStr.c_str(), _TRUNCATE); break;
                        }
                    }
                    return 0;
                }
                if (hdr->code == NM_DBLCLK) { EditSelectedValue(); return 0; }
            }
            break;
        }

        case WM_DESTROY: {
            RECT wr{};
            if (!IsIconic(hwnd) && GetWindowRect(hwnd, &wr)) {
                std::wstring ini = GetConfigIniPath();
                WritePrivateProfileStringW(L"RegBai", L"Width", std::to_wstring(wr.right - wr.left).c_str(), ini.c_str());
                WritePrivateProfileStringW(L"RegBai", L"Height", std::to_wstring(wr.bottom - wr.top).c_str(), ini.c_str());
            }
            if (g_reg.hFont) { DeleteObject(g_reg.hFont); g_reg.hFont = nullptr; }
            if (g_reg.hSmallFont && g_reg.hSmallFont != g_reg.hFont) { DeleteObject(g_reg.hSmallFont); g_reg.hSmallFont = nullptr; }
            if (g_reg.hBgBrush) { DeleteObject(g_reg.hBgBrush); g_reg.hBgBrush = nullptr; }
            if (g_reg.hEditBrush) { DeleteObject(g_reg.hEditBrush); g_reg.hEditBrush = nullptr; }
            if (g_reg.hHoverBrush) { DeleteObject(g_reg.hHoverBrush); g_reg.hHoverBrush = nullptr; }
            if (g_reg.hBorderPen) { DeleteObject(g_reg.hBorderPen); g_reg.hBorderPen = nullptr; }
            if (g_reg.hHoverPen) { DeleteObject(g_reg.hHoverPen); g_reg.hHoverPen = nullptr; }
            g_reg.values.clear(); g_reg.values.shrink_to_fit();
            FreeRegBackBuffer();
            if (g_reg.hwndTooltip && IsWindow(g_reg.hwndTooltip)) { DestroyWindow(g_reg.hwndTooltip); g_reg.hwndTooltip = nullptr; }
            g_reg.hwnd = nullptr;
            TrimProcessWorkingSet();
            RequestQuitIfNoWindows();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool IsRegWindowOpen() {
    return g_reg.hwnd != nullptr && IsWindow(g_reg.hwnd);
}

void OpenRegWindow() {
    if (IsRegWindowOpen()) { ForceWindowToForeground(g_reg.hwnd); return; }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = RegWndProc; wc.hInstance = hInst;
        wc.hIcon = LoadAppIcon(false); wc.hIconSm = LoadAppIcon(true);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.lpszClassName = L"RegBaiMainWindow";
        RegisterClassExW(&wc);
        registered = true;
    }

    std::wstring ini = GetConfigIniPath();
    int rw = std::clamp<int>(GetPrivateProfileIntW(L"RegBai", L"Width", 1020, ini.c_str()), 640, 2400);
    int rh = std::clamp<int>(GetPrivateProfileIntW(L"RegBai", L"Height", 640, ini.c_str()), 420, 1600);
    HWND hwnd = CreateWindowExW(0, L"RegBaiMainWindow", L"RegBai - Registry Editor", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, rw, rh, nullptr, nullptr, hInst, nullptr);
    if (hwnd) { ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd); }
}

bool HandleRegAccelerator(const MSG& msg) {
    if (!IsRegWindowOpen()) return false;
    if (GetAncestor(msg.hwnd, GA_ROOT) != g_reg.hwnd) return false;
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_F5) {
        SendMessageW(g_reg.hwnd, WM_COMMAND, IDM_REG_REFRESH, 0);
        return true;
    }
    return false;
}
