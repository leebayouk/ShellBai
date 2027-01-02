#include "../src/app_common.hpp"

#include <dwmapi.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failed = 0;

void Check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] Line %d: %s\n", line, expr);
        ++g_failed;
    }
}

#define EXPECT_TRUE(x) Check((x), #x, __LINE__)

std::vector<int> ParseVer(const std::wstring& s) {
    std::vector<int> out;
    int cur = 0;
    bool hasDigit = false;
    for (wchar_t c : s) {
        if (c >= L'0' && c <= L'9') {
            cur = cur * 10 + (c - L'0');
            hasDigit = true;
        } else if (c == L'.') {
            out.push_back(cur);
            cur = 0;
            hasDigit = false;
        }
    }
    if (hasDigit) out.push_back(cur);
    while (out.size() < 3) out.push_back(0);
    return out;
}

bool IsNewerVer(const std::wstring& cand, const std::wstring& cur) {
    auto a = ParseVer(cand);
    auto b = ParseVer(cur);
    for (size_t i = 0; i < 3; ++i) {
        if (a[i] != b[i]) return a[i] > b[i];
    }
    return false;
}

int DaysInMonthRef(int y, int m) {
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return days[std::clamp<int>(m - 1, 0, 11)];
}

int FirstWeekdayRef(int y, int m) {
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) --y;
    return (y + y / 4 - y / 100 + y / 400 + t[std::clamp<int>(m - 1, 0, 11)] + 1) % 7;
}

void TestVersionComparison() {
    EXPECT_TRUE(IsNewerVer(L"2.3.1", L"2.3.0"));
    EXPECT_TRUE(IsNewerVer(L"2.3.0", L"2.2.0"));
    EXPECT_TRUE(IsNewerVer(L"2.2.0", L"2.1.3"));
    EXPECT_TRUE(IsNewerVer(L"2.1.3", L"2.1.2"));
    EXPECT_TRUE(IsNewerVer(L"2.1.2", L"2.1.1"));
    EXPECT_TRUE(IsNewerVer(L"2.1.1", L"2.1.0"));
    EXPECT_TRUE(IsNewerVer(L"2.1.0", L"2.0.3"));
    EXPECT_TRUE(IsNewerVer(L"2.0.3", L"2.0.2"));
    EXPECT_TRUE(IsNewerVer(L"v2.1.0", L"2.0.9"));
    EXPECT_TRUE(IsNewerVer(L"3.0.0", L"2.9.9"));
    EXPECT_TRUE(!IsNewerVer(L"2.0.3", L"2.0.3"));
    EXPECT_TRUE(!IsNewerVer(L"2.0.2", L"2.0.3"));
    EXPECT_TRUE(!IsNewerVer(L"1.0.20", L"2.0.0"));
}

void TestCalendarMath() {
    EXPECT_TRUE(DaysInMonthRef(2024, 2) == 29);
    EXPECT_TRUE(DaysInMonthRef(2000, 2) == 29);
    EXPECT_TRUE(DaysInMonthRef(1900, 2) == 28);
    EXPECT_TRUE(DaysInMonthRef(2027, 2) == 28);
    EXPECT_TRUE(DaysInMonthRef(2027, 1) == 31);
    EXPECT_TRUE(DaysInMonthRef(2027, 4) == 30);
    // Jan 1, 2027 is Friday (5)
    EXPECT_TRUE(FirstWeekdayRef(2027, 1) == 5);
    // Jan 1, 2026 is Thursday (4)
    EXPECT_TRUE(FirstWeekdayRef(2026, 1) == 4);
}

void TestDpiAndIniRoundTrip() {
    int scaled = ScaleDpi(44, nullptr);
    EXPECT_TRUE(scaled >= 44 && scaled <= 220);

    wchar_t tempDir[MAX_PATH]{};
    DWORD len = GetTempPathW(MAX_PATH, tempDir);
    EXPECT_TRUE(len > 0 && len < MAX_PATH);
    fs::path testIni = fs::path(tempDir) / L"shellbai_unit_test.ini";
    DeleteFileW(testIni.c_str());

    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"ThemePreset", L"1", testIni.c_str()) != FALSE);
    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"TaskbarIconSize", L"28", testIni.c_str()) != FALSE);
    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"FontSizePx", L"13", testIni.c_str()) != FALSE);

    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"ThemePreset", 0, testIni.c_str()) == 1);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"TaskbarIconSize", 26, testIni.c_str()) == 28);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"FontSizePx", 12, testIni.c_str()) == 13);

    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"UltraLiteMode", L"1", testIni.c_str()) != FALSE);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"UltraLiteMode", 0, testIni.c_str()) == 1);
    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"TaskbarOnTop", L"1", testIni.c_str()) != FALSE);
    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"Clock12Hour", L"1", testIni.c_str()) != FALSE);
    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"ClockShowSeconds", L"1", testIni.c_str()) != FALSE);
    EXPECT_TRUE(WritePrivateProfileStringW(L"Customize", L"IndicatorStyle", L"2", testIni.c_str()) != FALSE);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"TaskbarOnTop", 0, testIni.c_str()) == 1);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"Clock12Hour", 0, testIni.c_str()) == 1);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"ClockShowSeconds", 0, testIni.c_str()) == 1);
    EXPECT_TRUE(GetPrivateProfileIntW(L"Customize", L"IndicatorStyle", 0, testIni.c_str()) == 2);

    DeleteFileW(testIni.c_str());
}

void TestWin32RuntimeSmoke() {
    // 1. Memory & CPU stat APIs used by Taskbar stats pill & Hub (using kernel32 PSAPI_VERSION=2)
    MEMORYSTATUSEX ms{sizeof(ms)};
    EXPECT_TRUE(GlobalMemoryStatusEx(&ms) != FALSE);
    EXPECT_TRUE(ms.ullTotalPhys > 0);

    PROCESS_MEMORY_COUNTERS pmc{};
    EXPECT_TRUE(GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) != FALSE);
    EXPECT_TRUE(pmc.WorkingSetSize > 0);

    FILETIME idle{}, kern{}, user{};
    EXPECT_TRUE(GetSystemTimes(&idle, &kern, &user) != FALSE);

    // 2. Network route check (replaces wininet.dll)
    MIB_IPFORWARDROW route{};
    DWORD routeRes = GetBestRoute(0x08080808UL, 0, &route);
    EXPECT_TRUE(routeRes == NO_ERROR || routeRes == ERROR_NETWORK_UNREACHABLE || routeRes == ERROR_HOST_UNREACHABLE);

    // 3. Heap optimization, EcoQoS & working-set trim safety check
    OptimizeProcessHeap();
    SetShellEcoMode(true);
    SetShellEcoMode(false);
    TrimProcessWorkingSet();

    // 3b. Shared icon handle reuse check (LR_SHARED fallback returns consistent handle)
    HICON icA = LoadAppIcon(true);
    HICON icB = LoadAppIcon(true);
    EXPECT_TRUE(icA != nullptr && icA == icB);

    // 4. Shared GDI+ & compatible back-buffer lifecycle
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput in;
    EXPECT_TRUE(Gdiplus::GdiplusStartup(&token, &in, nullptr) == Gdiplus::Ok);
    HDC screenDC = GetDC(nullptr);
    EXPECT_TRUE(screenDC != nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP bmp = CreateCompatibleBitmap(screenDC, 184, 124);
    EXPECT_TRUE(memDC != nullptr && bmp != nullptr);
    HGDIOBJ old = SelectObject(memDC, bmp);
    {
        Gdiplus::Graphics g(memDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush br(Gdiplus::Color(255, 16, 20, 28));
        EXPECT_TRUE(g.FillRectangle(&br, 0, 0, 184, 124) == Gdiplus::Ok);
    }
    SelectObject(memDC, old);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
    if (token) Gdiplus::GdiplusShutdown(token);

    // 5. DWM composition API & hidden top-level popup window creation/destruction
    BOOL dwmEnabled = FALSE;
    (void)DwmIsCompositionEnabled(&dwmEnabled);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"ShellBaiTestPopup";
    RegisterClassExW(&wc);
    HWND hTest = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ShellBaiTestPopup", L"",
        WS_POPUP, 0, 0, 184, 124, nullptr, nullptr, wc.hInstance, nullptr);
    EXPECT_TRUE(hTest != nullptr && IsWindow(hTest));
    // 6. Alt-Tab popup activation & GetLastActivePopup smoke check
    EXPECT_TRUE(GetLastActivePopup(hTest) == hTest);
    if (hTest) DestroyWindow(hTest);
    UnregisterClassW(L"ShellBaiTestPopup", wc.hInstance);
}

} // namespace

int main() {
    TestVersionComparison();
    TestCalendarMath();
    TestDpiAndIniRoundTrip();
    TestWin32RuntimeSmoke();

    if (g_failed == 0) {
        std::printf("[PASS] All ShellBai v2.3.1 unit & Win32 smoke tests passed.\n");
        return 0;
    }
    std::fprintf(stderr, "[FAIL] %d assertion(s) failed.\n", g_failed);
    return 1;
}
