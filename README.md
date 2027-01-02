# ShellBai v2.1.1

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and near-zero idle CPU.

## What's New in v2.1.1
- **Rock-Solid `Alt + Tab` Switching for Games & Apps:**
  - **Legal Foreground Handoff:** Removed `WS_EX_NOACTIVATE` from `ShellBaiAltTabOverlay` so ShellBai legally owns foreground during Alt+Tab (just like stock Windows Task Switcher) and transfers focus to the target window BEFORE hiding the overlay, paired with `SPI_SETFOREGROUNDLOCKTIMEOUT = 0` in memory and a 3-stage hung-safe activation fallback (direct `SetForegroundWindow` -> `AttachThreadInput` -> non-destructive Z-order raise).
  - **Stop Force-Minimizing Borderless Games:** Removed external `ShowWindowAsync(prevFg, SW_MINIMIZE)` during Alt+Tab so borderless fullscreen games never lose their DXGI swapchain or fail to reappear when switching back.
  - **Modal Dialog & Minimized Restore Reliability:** Resolves `GetLastActivePopup(target)` so apps with open dialogs stay responsive, and pairs `ShowWindowAsync` with a hung-safe 120ms `SC_RESTORE` timeout so minimized apps and games un-minimize before receiving focus.
  - **Zero Stuck Overlays or Menu-Bar Traps:** Added atomic `altTabPending` tracking + fast-tap immediate commit, dummy `0xFF` keyup injection to stop `SC_KEYMENU` menu-bar traps, `WS_EX_NOACTIVATE`/0x0 helper window filtering, `prevFg` index-0 pinning (so topmost overlays never hijack Alt+Tab order), clickable switcher tiles, and an 80ms Alt-release watchdog timer (active only while switching).
