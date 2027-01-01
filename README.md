# ShellBai v1.0.12

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.12
- **Full `ExplorerBai` Keyboard Shortcuts:** Added `Ctrl+A` (Select All), reliable `Ctrl+C`/`Ctrl+X`/`Ctrl+V` anywhere in the file view, `Shift+Delete` (permanent delete), `Ctrl+Shift+C` (Copy Path), `Ctrl+Shift+N` (New Folder), `Ctrl+H` (Toggle Hidden), `Ctrl+Tab`/`Ctrl+Shift+Tab` (Switch Tabs), `Alt+D`/`F4` (Address Bar), `F3`/`Ctrl+F` (Search), `F2` (Rename), `F5`/`Ctrl+R` (Refresh), `Alt+Enter` (Properties), and `Ctrl+A` inside Address & Search bars.
- **Sleek Thin Dark Scrollbars in `ExplorerBai`:** Replaced the chunky 17px Win32 scrollbars on both the File List and Navigation Tree with custom 4px-to-6px anti-aliased dark scrollbars supporting click-track, smooth thumb drag, and full mouse-wheel sync.
- **Working `Fn` Volume Media Keys:** Handles `VK_VOLUME_MUTE`, `VK_VOLUME_DOWN`, `VK_VOLUME_UP`, and `WM_APPCOMMAND` natively when `explorer.exe` is stopped (so `Fn + F1/F2/F3` adjusts system volume with an on-screen toast readout).
- **Fixed Desktop Icon Drag-and-Drop:** Fixed the `ReleaseCapture()` / `WM_CAPTURECHANGED` race condition in `DesktopHostProc` so Desktop icons snap cleanly into any target area and persist across restarts.
- **Built-In Lightweight `Alt + Tab` Switcher (Fixes Fullscreen Game Switching):** Intercepts `Alt + Tab` / `Alt + Shift + Tab` in Full Shell mode with a compact dark icon switcher, cleanly minimizes fullscreen games (such as Geometry Dash) when switching to a browser, restores minimized windows, and brings the target app to the foreground reliably.
- **Tighter Taskbar & Tray Spacing:** Reduced taskbar app icon slots to 38px (1px gap) and tray app icon slots to 20px with snug Network, Volume, and Clock alignment.
