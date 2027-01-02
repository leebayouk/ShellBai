# ShellBai v2.3.1

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and near-zero idle CPU.

## What's New in v2.3.1
- **Eliminated 4-5 Second `Alt + Tab` Stalls (PowerShell / Console / WebView2 / Games):**
  - **Dedicated High-Priority Keyboard Hook Thread (`KeyboardHookThread`):** Moved `WH_KEYBOARD_LL` off the main UI thread onto its own lightweight message loop, and removed `SendInput()` and `FindWindowW()` from `LowLevelKeyboardProc`. Hook latency stays under 0.01ms so Windows never hits `LowLevelHooksTimeout` (the 5-second keyboard stall).
  - **100% Non-Blocking Window Activation (`ActivateWindowCleanly`):** Removed `AttachThreadInput`, synchronous `BringWindowToTop`, synchronous `SetWindowPos` (without `SWP_ASYNCWINDOWPOS`), and synchronous `SendMessageTimeoutW(SC_RESTORE)`. Uses asynchronous `ShowWindowAsync` + `SWP_ASYNCWINDOWPOS` + non-blocking UI-thread input-unlock + `PostMessageW(WM_NULL)` wake-up so switching from PowerShell (`conhost.exe`) to `BrowseBai` (WebView2) or games returns in under 1ms.
  - **True MRU (Most Recently Used) Alt+Tab Ordering:** Tracks foreground window history passively on `EVENT_SYSTEM_FOREGROUND` (`mruWindows`), guaranteeing your exact previous window is always at index 1 when pressing `Alt + Tab`.
  - **Zero Synchronous Polling During Focus Switches:** Debounced `WM_SHELLBAI_FG_CHANGED` taskbar rebuilds and removed synchronous per-drive `SHQueryRecycleBinW` calls from foreground-change events, plus fixed stray `WA_INACTIVE` cancellation on the Alt+Tab overlay.
