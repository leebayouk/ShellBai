# ShellBai v2.1.2

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and near-zero idle CPU.

## What's New in v2.1.2
- **Fixed Taskbar Not Hiding in Fullscreen YouTube & Browser Videos:** Removed the `!IsZoomed(hwnd)` check in `IsWindowFullscreenOnPrimary()` that prevented maximized Chromium/WebView2/BrowseBai/Edge/Firefox windows from hiding the taskbar when entering HTML5 video or `F11` fullscreen. Now uses `DWMWA_EXTENDED_FRAME_BOUNDS` coverage of `rcMonitor` plus a client-area check when work area has no margin, and runs fullscreen evaluation inside `TIMER_SHELL_DEBOUNCE_ID` so entering and exiting YouTube fullscreen hides and restores the taskbar smoothly.
- **Timer Cleanup Fix:** Moved `KillTimer(hwnd, TIMER_ALTTAB_WATCHDOG_ID)` out of `TIMER_SHELL_DEBOUNCE_ID` and into `WM_DESTROY` where it belongs.
- **Stock-Style "This PC" Storage View in `ExplorerBai`:** Clicking **This PC** in the sidebar now displays your user folders and a live **Devices and drives** grid with drive icons, rounded storage usage bars (cyan normally, red at 90%+ full), and exact `X GB free of Y GB` readouts (`GetDiskFreeSpaceExW`). Supports double-click to open, middle-click for new tab, right-click for Drive/This PC context menus, `F5` live refresh, and zero idle RAM when closed or viewing normal folders.
