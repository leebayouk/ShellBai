# ShellBai v1.0.19

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.19
- **Fixed Missing / Generic Taskbar App Icons:** Upgraded `ExtractIconForWindow()` to prioritize valid window-supplied icons (`WM_GETICON` / `GCLP_HICON`) before falling back to executable resources, added direct 48x48 PE icon extraction (`PrivateExtractIconsW`), added UWP `ApplicationFrameHost.exe` child `CoreWindow` process resolution, and stopped permanently caching `IDI_APPLICATION` fallback icons so apps that set their icon after startup automatically refresh to their real icon.
- **Fixed Duplicate System Tray Icons:** Deduplicates tray icons strictly by process PID and executable name (`ownerExeLower`) in both `TrayHostWndProc` and `RebuildTaskbarSlots()`, preventing apps that register multiple tray entries or helper processes (such as IDM) from showing duplicate icons.
