# ShellBai v1.0.7

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.7
- **Fixed Browser Hiding Taskbar Bug:** Explicitly reserves the desktop work area (`SPI_SETWORKAREA`) when `ShellBai` runs without `explorer.exe` and uses `DWMWA_EXTENDED_FRAME_BOUNDS` + maximized-window filtering so maximized browsers and normal apps never hide the taskbar, while fullscreen games (CS2, etc.) still auto-hide it cleanly.
- **Fixed Stuck Keyboard Keys & `Ctrl + V` (Text & Images):** Fixed `LowLevelKeyboardProc` so `LWin`/`RWin` `WM_KEYUP` always passes through to Windows instead of leaving the Win key logically held down (which previously broke Enter, Numpad Enter, Arrow keys, and `Ctrl+V` across apps). Also made `ClipBai` fully non-intrusive when pasting text or images.
- **Start Menu Arrow Key Navigation & Smooth Anti-Aliased Icons:** Added full `Up` / `Down` / `PageUp` / `PageDown` / `Enter` keyboard navigation with a cyan active highlight, and redrew all Start Menu left-rail icons using anti-aliased GDI+ (`SmoothingModeAntiAlias` + rounded caps).
- **Stock-Style Desktop Right-Click Menu:** Added **New Folder**, **Display settings**, and **Personalize** alongside **Refresh**, **Open Terminal**, and **ShellBai Control Hub**.
