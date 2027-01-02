# ShellBai v2.0.1

A lightweight, single-executable native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and zero idle background overhead.

## What's New in v2.0.1
- **Zero Compiler & Manifest Warnings:** Fixed the `app.manifest` `PerMonitorV2` XML namespace (`http://schemas.microsoft.com/SMI/...`, resolving `warning 81010003` so high-DPI scaling works properly) and fixed `warning C4456` variable shadowing in `shell_menus.cpp`.
- **High-Contrast Run Dialog (`Win + R`):** Fixed the dark-on-dark **Run as Administrator** checkbox text by using an unthemed checkbox paired with a bright clickable label and a higher-contrast input surface so text is always crisp and readable even in True OLED Stealth mode.
- **Instant, Reliable Start Menu Opening:** Added direct `OpenOrToggleStartMenu()` routing (independent of slot rebuilds), tightened popup slide/fade to a snappy 75ms ease starting at high opacity with immediate `UpdateWindow`, added safe `AttachThreadInput` foreground activation, and restored background Start Menu shortcut preloading so the first press is instant.
- **Cleaner Rounded Taskbar Hover Preview:** Simplified the DWM live hover preview into a compact `184x124` card with a single rounded window border and zero nested double-box chrome.
- **Recycle Bin Foreground & Instant Empty Refresh:** Opening the Recycle Bin now activates an existing Recycle Bin window or tracks and foregrounds the newly opened window (`OpenRecycleBinFolder`), and `IsRecycleBinNonEmpty()` queries NTFS `$Recycle.Bin` directly via `SHQueryRecycleBinW` (checked on foreground change, empty action, and 1s timer) so deleted trash updates the HD Recycle Bin icon immediately.
