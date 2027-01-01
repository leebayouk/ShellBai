# ShellBai v1.0.4

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.4
- **Desktop Wallpaper & Desktop Icons Host:** Renders your actual Windows wallpaper via GDI+ plus interactive Desktop icons (folders open in `ExplorerBai`, files/shortcuts launch natively, right-click menu & `F5` refresh) so Full Shell mode never shows a black screen.
- **Working Windows Key & Redesigned Windows 10 Start Menu:** Tapping the Windows key now toggles a smooth, custom-painted dark Windows 10 Start Menu with a left icon rail, searchable app list with real icons, and right-side pinned tile grid.
- **Real System Tray (`Shell_TrayWnd` + `TaskbarCreated`):** Minimized tray apps like Discord, Steam, and Spotify now appear in the ShellBai tray with working left/right click menus.
- **Vector Tray Icons & Smart Pinning:** Replaced Network, Volume, and Calendar text with crisp vector icons. Imports Windows pinned taskbar shortcuts once into `ShellBai.ini`, merges running + pinned apps into single icons, and adds right-click **Pin / Unpin**.
- **Complete Restore Stock Fix:** Clicking **Restore Stock** cleanly shuts down the running `ShellBai` taskbar/desktop, reverts `AutoRestartShell=1`, `IniFileMapping=SYS:`, and `HKCU\Winlogon\Shell`, and restarts stock `explorer.exe` without `ShellBai` returning on close.
- **Fixed Missing Icons in `ExplorerBai`:** Calls `FileIconInit(TRUE)` from `shell32.dll` at startup and falls back to per-file icon extraction so file/folder icons always render even when `explorer.exe` is not running.
