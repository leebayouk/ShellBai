# ShellBai v1.0.8

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.8
- **Fixed Floating Minimized Window Mini-Bar (e.g. BrowseBai):** Sets `SPI_SETMINIMIZEDMETRICS` (`ARW_HIDE`) at startup (and restores it on exit) so minimized windows never float above the taskbar when `explorer.exe` is stopped.
- **Responsive Taskbar & Task Manager Switching:** Replaced blocking `SendMessageW(WM_GETICON)` calls with 45ms `SendMessageTimeoutW(SMTO_ABORTIFHUNG)`, switched window minimize/restore to `ShowWindowAsync`, and used `SEE_MASK_ASYNCOK` launches so elevated apps like Task Manager never slow down the taskbar.
- **Zero-Stutter Start Menu (Async Preloading):** Preloads Start Menu apps and folders on a lightweight background thread right at startup so clicking the Windows logo opens instantly.
- **Smooth Anti-Aliased Taskbar Icons:** Upgraded all built-in taskbar icons (Start, Search, ExplorerBai, ClipBai, Network, Volume, Calendar, Show Desktop, and active indicators) to anti-aliased GDI+ with rounded geometry.
- **Native Zero-UWP Display, Wallpaper, Network & Sound Controls:** Uses `rundll32.exe shell32.dll,Control_RunDLL` for Network Connections (`ncpa.cpl`), Internet Properties (`inetcpl.cpl`), Sound (`mmsys.cpl`), and Date/Time (`timedate.cpl`), adds a compact native dark Display Settings dialog (`EnumDisplaySettingsW` / `ChangeDisplaySettingsW`) and native Wallpaper picker (`GetOpenFileNameW`), fixes Desktop **New Folder** (`TPM_RETURNCMD`), and opens Terminal in `%USERPROFILE%`.
- **Built-in Lightweight `Win + Shift + S` Region Snipper:** Press `Win + Shift + S` to drag-select any area of the screen and copy a crisp `CF_DIB` screenshot straight to your clipboard with 0 MB idle RAM.
