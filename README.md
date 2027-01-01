# ShellBai v1.0.18

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.18
- **Fixed Duplicate System Tray Icons:** Tracks each tray icon's owning process (`ownerPid`) and deduplicates tray entries by GUID, `(hWnd, uID)`, and `(ownerPid, tooltip)` so apps like IDM never appear twice in the system tray.
- **Rich Taskbar App Right-Click Menu:** Right-clicking any pinned or running taskbar app now offers **Switch to Window / Open**, **Open New Window**, **Run as Administrator**, **Open File Location** (`ExplorerBai`), **Pin / Unpin**, **Properties**, **Minimize / Restore**, **Close Window**, and **End Task** with stable target tracking across background refreshes.
- **HD Recycle Bin & Desktop Icons + Accurate Empty State:** Extracts `SHIL_JUMBO` (256px) / `SHIL_EXTRALARGE` (48px) icons and renders all Desktop icons through a bicubic GDI+ cache (`deskCrispIconCache`), queries every fixed/removable drive via `SHQueryRecycleBinW` so the Recycle Bin accurately shows HD Empty vs. HD Full, and updates automatically when deleting or emptying trash.
- **Multi-Select Desktop Drag-and-Drop:** Selecting multiple or all Desktop icons (`Ctrl + A`, `Ctrl + Click`, or marquee box) and dragging now moves the entire group together while preserving relative layout, showing translucent multi-icon ghosts, relocating any displaced icons cleanly, and saving all positions to `ShellBai.ini`.
- **Instant Zero-Lag `Alt + Tab`:** Eliminated multi-second stalls by using zero-blocking icon lookup (`GetFastIconForWindow`), a cached Alt+Tab back-buffer + 32px icon cache, `ShowWindowAsync` restoration, and `IsHungAppWindow` guards around `AttachThreadInput`.
