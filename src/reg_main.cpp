// RegBai - Lightweight Native Win32 Registry Editor
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

enum RegControlId : int {
    ID_REG_ADDRESS = 1001,
    ID_REG_TREE,
    ID_REG_LIST,
    ID_REG_STATUS,

    IDM_REG_NEW_KEY = 2001,
    IDM_REG_NEW_SZ,
    IDM_REG_NEW_DWORD,
    IDM_REG_EDIT_VAL,
    IDM_REG_DEL_VAL,
    IDM_REG_EXPORT,
    IDM_REG_REFRESH,
    IDM_REG_EXIT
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
    HWND hwndAddr = nullptr;
    HWND hwndTree = nullptr;
    HWND hwndList = nullptr;
    HWND hwndStatus = nullptr;
    HFONT hFont = nullptr;

    HKEY currentRoot = nullptr;
    std::wstring currentSubPath;
    std::vector<RegValueEntry> values;
};

static RegState g_reg;

static HMENU ToMenuId(int id) {
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

static std::wstring RootToName(HKEY root) {
    if (root == HKEY_CLASSES_ROOT) return L"HKEY_CLASSES_ROOT";
    if (root == HKEY_CURRENT_USER) return L"HKEY_CURRENT_USER";
    if (root == HKEY_LOCAL_MACHINE) return L"HKEY_LOCAL_MACHINE";
    if (root == HKEY_USERS) return L"HKEY_USERS";
    if (root == HKEY_CURRENT_CONFIG) return L"HKEY_CURRENT_CONFIG";
    return L"";
}

static std::wstring RegTypeToString(DWORD type) {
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

static std::wstring FormatRegData(DWORD type, const std::vector<BYTE>& data) {
    if (type == REG_SZ || type == REG_EXPAND_SZ) {
        if (data.size() < sizeof(wchar_t)) return L"";
        const wchar_t* s = reinterpret_cast<const wchar_t*>(data.data());
        size_t maxChars = data.size() / sizeof(wchar_t);
        size_t len = wcsnlen(s, maxChars);
        return std::wstring(s, len);
    }
    if (type == REG_DWORD && data.size() >= sizeof(DWORD)) {
        DWORD v = *reinterpret_cast<const DWORD*>(data.data());
        wchar_t buf[64]{};
        swprintf_s(buf, L"0x%08x (%u)", v, v);
        return buf;
    }
    if (type == REG_QWORD && data.size() >= sizeof(uint64_t)) {
        uint64_t v = *reinterpret_cast<const uint64_t*>(data.data());
        wchar_t buf[64]{};
        swprintf_s(buf, L"0x%016llx (%llu)", v, v);
        return buf;
    }
    std::wstring hex;
    size_t count = std::min<size_t>(data.size(), 32);
    wchar_t b[8]{};
    for (size_t i = 0; i < count; ++i) {
        swprintf_s(b, L"%02x ", data[i]);
        hex += b;
    }
    if (data.size() > 32) hex += L"...";
    return hex;
}

static bool PromptRegInput(HWND parent, const wchar_t* title, const wchar_t* label, std::wstring& value) {
    struct DlgData { std::wstring text; bool ok = false; HWND edit = nullptr; } d{value, false, nullptr};
    const wchar_t* cls = L"RegBaiPromptDlg";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* p = reinterpret_cast<DlgData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_CREATE) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
            return 0;
        }
        if (msg == WM_COMMAND) {
            if (LOWORD(wp) == IDOK && p) {
                int len = GetWindowTextLengthW(p->edit);
                p->text.resize(static_cast<size_t>(len));
                if (len > 0) GetWindowTextW(p->edit, p->text.data(), len + 1);
                p->ok = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        }
        if (msg == WM_CLOSE) { DestroyWindow(hwnd); return 0; }
        return DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    RECT pr{}; GetWindowRect(parent, &pr);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, cls, title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        pr.left + 120, pr.top + 120, 400, 145, parent, nullptr, wc.hInstance, &d);
    if (!dlg) return false;

    HWND lbl = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE, 14, 14, 360, 20, dlg, nullptr, wc.hInstance, nullptr);
    d.edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", value.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 14, 38, 356, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND okBtn = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 204, 74, 80, 26, dlg, ToMenuId(IDOK), wc.hInstance, nullptr);
    HWND cBtn = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE, 290, 74, 80, 26, dlg, ToMenuId(IDCANCEL), wc.hInstance, nullptr);
    for (HWND c : {lbl, d.edit, okBtn, cBtn}) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_reg.hFont), TRUE);

    EnableWindow(parent, FALSE);
    SetFocus(d.edit);
    SendMessageW(d.edit, EM_SETSEL, 0, -1);

    MSG msg{};
    while (IsWindow(dlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) { SendMessageW(dlg, WM_COMMAND, IDOK, 0); continue; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0); continue; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    if (d.ok) { value = d.text; return true; }
    return false;
}

static void LoadValuesForKey(HKEY root, const std::wstring& subPath) {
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
                DWORD nameLen = maxNameLen + 1;
                DWORD dataLen = maxDataLen + 2;
                DWORD type = 0;
                if (RegEnumValueW(hKey, i, nameBuf.data(), &nameLen, nullptr, &type, dataBuf.data(), &dataLen) == ERROR_SUCCESS) {
                    std::vector<BYTE> slice(dataBuf.begin(), dataBuf.begin() + dataLen);
                    RegValueEntry e;
                    e.name = nameLen > 0 ? std::wstring(nameBuf.data(), nameLen) : L"(Default)";
                    e.type = type;
                    e.typeStr = RegTypeToString(type);
                    e.dataStr = FormatRegData(type, slice);
                    g_reg.values.push_back(std::move(e));
                }
            }
        }
        RegCloseKey(hKey);
    }

    ListView_SetItemCountEx(g_reg.hwndList, static_cast<int>(g_reg.values.size()), LVSICF_NOSCROLL);
    InvalidateRect(g_reg.hwndList, nullptr, FALSE);
    std::wstring status = fullPath + L" (" + std::to_wstring(g_reg.values.size()) + L" values)";
    SendMessageW(g_reg.hwndStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(status.c_str()));
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

static HTREEITEM InsertRegTreeNode(HTREEITEM parent, const std::wstring& label, HKEY root, const std::wstring& subPath) {
    auto* info = new RegNodeInfo{root, subPath};
    TVINSERTSTRUCTW tvis{};
    tvis.hParent = parent;
    tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_PARAM;
    tvis.item.pszText = const_cast<wchar_t*>(label.c_str());
    tvis.item.lParam = reinterpret_cast<LPARAM>(info);

    HTREEITEM item = TreeView_InsertItem(g_reg.hwndTree, &tvis);
    if (item) {
        TVINSERTSTRUCTW dummy{};
        dummy.hParent = item;
        dummy.hInsertAfter = TVI_LAST;
        dummy.item.mask = TVIF_TEXT | TVIF_PARAM;
        dummy.item.pszText = const_cast<wchar_t*>(L"");
        dummy.item.lParam = 0;
        TreeView_InsertItem(g_reg.hwndTree, &dummy);
    }
    return item;
}

static void ExpandRegSubkeys(HTREEITEM hItem, const RegNodeInfo& info) {
    HTREEITEM child = TreeView_GetChild(g_reg.hwndTree, hItem);
    while (child) {
        HTREEITEM next = TreeView_GetNextSibling(g_reg.hwndTree, child);
        TreeView_DeleteItem(g_reg.hwndTree, child);
        child = next;
    }

    HKEY hKey = nullptr;
    if (RegOpenKeyExW(info.root, info.subPath.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) return;

    DWORD subCount = 0, maxSubLen = 0;
    if (RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, &subCount, &maxSubLen, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
        std::vector<wchar_t> buf(static_cast<size_t>(maxSubLen) + 2);
        std::vector<std::wstring> names;
        names.reserve(subCount);
        for (DWORD i = 0; i < subCount; ++i) {
            DWORD len = maxSubLen + 1;
            if (RegEnumKeyExW(hKey, i, buf.data(), &len, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
                names.emplace_back(buf.data(), len);
            }
        }
        std::sort(names.begin(), names.end());
        for (const auto& name : names) {
            std::wstring nextPath = info.subPath.empty() ? name : (info.subPath + L"\\" + name);
            InsertRegTreeNode(hItem, name, info.root, nextPath);
        }
    }
    RegCloseKey(hKey);
}

static void EditSelectedValue() {
    int idx = ListView_GetNextItem(g_reg.hwndList, -1, LVNI_SELECTED);
    if (idx < 0 || static_cast<size_t>(idx) >= g_reg.values.size() || !g_reg.currentRoot) return;
    const auto& v = g_reg.values[static_cast<size_t>(idx)];
    std::wstring valName = (v.name == L"(Default)") ? L"" : v.name;

    if (v.type == REG_SZ || v.type == REG_EXPAND_SZ) {
        std::wstring data = v.dataStr;
        if (!PromptRegInput(g_reg.hwnd, L"Edit String Value", v.name.c_str(), data)) return;
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, valName.c_str(), 0, v.type, reinterpret_cast<const BYTE*>(data.c_str()),
                           static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(hKey);
            LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
        }
    } else if (v.type == REG_DWORD) {
        std::wstring data = L"0";
        if (!PromptRegInput(g_reg.hwnd, L"Edit DWORD (Decimal or 0xHex)", v.name.c_str(), data)) return;
        DWORD num = static_cast<DWORD>(wcstoul(data.c_str(), nullptr, 0));
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(g_reg.currentRoot, g_reg.currentSubPath.c_str(), 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, valName.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&num), sizeof(num));
            RegCloseKey(hKey);
            LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
        }
    }
}

static HMENU BuildRegMenu() {
    HMENU bar = CreateMenu();
    HMENU fileM = CreatePopupMenu();
    AppendMenuW(fileM, MF_STRING, IDM_REG_EXPORT, L"&Export Current Key (.reg)");
    AppendMenuW(fileM, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(fileM, MF_STRING, IDM_REG_EXIT, L"E&xit");

    HMENU editM = CreatePopupMenu();
    AppendMenuW(editM, MF_STRING, IDM_REG_NEW_KEY, L"New &Key");
    AppendMenuW(editM, MF_STRING, IDM_REG_NEW_SZ, L"New &String Value (REG_SZ)");
    AppendMenuW(editM, MF_STRING, IDM_REG_NEW_DWORD, L"New &DWORD Value");
    AppendMenuW(editM, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(editM, MF_STRING, IDM_REG_EDIT_VAL, L"&Modify Selected Value");
    AppendMenuW(editM, MF_STRING, IDM_REG_DEL_VAL, L"&Delete Selected Value");
    AppendMenuW(editM, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(editM, MF_STRING, IDM_REG_REFRESH, L"&Refresh\tF5");

    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(fileM), L"&File");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(editM), L"&Edit");
    return bar;
}

static LRESULT CALLBACK RegWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_reg.hwnd = hwnd;
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            NONCLIENTMETRICSW ncm{}; ncm.cbSize = sizeof(ncm);
            g_reg.hFont = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)
                ? CreateFontIndirectW(&ncm.lfMessageFont)
                : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

            g_reg.hwndAddr = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"Computer", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_READONLY, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_ADDRESS), hInst, nullptr);
            g_reg.hwndTree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_TREE), hInst, nullptr);
            SetWindowTheme(g_reg.hwndTree, L"Explorer", nullptr);

            g_reg.hwndList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_LIST), hInst, nullptr);
            SetWindowTheme(g_reg.hwndList, L"Explorer", nullptr);
            ListView_SetExtendedListViewStyle(g_reg.hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

            const struct { const wchar_t* name; int w; } cols[] = {{L"Name", 220}, {L"Type", 130}, {L"Data", 380}};
            for (int i = 0; i < 3; ++i) {
                LVCOLUMNW c{}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = const_cast<wchar_t*>(cols[i].name); c.cx = cols[i].w;
                ListView_InsertColumn(g_reg.hwndList, i, &c);
            }

            g_reg.hwndStatus = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, hwnd, ToMenuId(ID_REG_STATUS), hInst, nullptr);
            for (HWND c : {g_reg.hwndAddr, g_reg.hwndTree, g_reg.hwndList, g_reg.hwndStatus}) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g_reg.hFont), TRUE);

            InsertRegTreeNode(TVI_ROOT, L"HKEY_CLASSES_ROOT", HKEY_CLASSES_ROOT, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_CURRENT_USER", HKEY_CURRENT_USER, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_LOCAL_MACHINE", HKEY_LOCAL_MACHINE, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_USERS", HKEY_USERS, L"");
            InsertRegTreeNode(TVI_ROOT, L"HKEY_CURRENT_CONFIG", HKEY_CURRENT_CONFIG, L"");
            return 0;
        }

        case WM_SIZE: {
            int w = LOWORD(lp), h = HIWORD(lp);
            if (w <= 0 || h <= 0) return 0;
            int addrH = 26, statusH = 24, splitX = std::clamp(280, 140, std::max(140, w - 200));
            int bodyH = std::max(50, h - addrH - statusH - 8);
            MoveWindow(g_reg.hwndAddr, 4, 4, std::max(50, w - 8), addrH, TRUE);
            MoveWindow(g_reg.hwndTree, 0, addrH + 8, splitX, bodyH, TRUE);
            MoveWindow(g_reg.hwndList, splitX + 4, addrH + 8, std::max(50, w - splitX - 4), bodyH, TRUE);
            MoveWindow(g_reg.hwndStatus, 0, h - statusH, w, statusH, TRUE);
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
                    }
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
                        RegCloseKey(hKey);
                        LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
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
                        RegCloseKey(hKey);
                        LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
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
                        RegDeleteValueW(hKey, name.c_str());
                        RegCloseKey(hKey);
                        LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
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
                        DWORD code = 1;
                        GetExitCodeProcess(pi.hProcess, &code);
                        CloseHandle(pi.hThread);
                        CloseHandle(pi.hProcess);
                        std::wstring msg = (code == 0) ? (L"Exported to: " + outFile) : L"Export failed.";
                        SendMessageW(g_reg.hwndStatus, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
                    }
                    return 0;
                }
                case IDM_REG_REFRESH:
                    if (g_reg.currentRoot) LoadValuesForKey(g_reg.currentRoot, g_reg.currentSubPath);
                    return 0;
                case IDM_REG_EXIT: PostMessageW(hwnd, WM_CLOSE, 0, 0); return 0;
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
                if (hdr->code == TVN_DELETEITEMW) {
                    delete reinterpret_cast<RegNodeInfo*>(reinterpret_cast<NMTREEVIEWW*>(lp)->itemOld.lParam);
                    return 0;
                }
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

        case WM_DESTROY:
            if (g_reg.hFont) DeleteObject(g_reg.hFont);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    const wchar_t* cls = L"RegBaiMainWindow";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = RegWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, cls, L"RegBai - Registry Editor", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1020, 640, nullptr, BuildRegMenu(), hInst, nullptr);
    if (!hwnd) return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_F5) {
            SendMessageW(hwnd, WM_COMMAND, IDM_REG_REFRESH, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
