# ShellBai v1.0.5

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.5
- **Auto-Hide Taskbar for Fullscreen Games:** Automatically hides the taskbar when a fullscreen game or app (such as Counter-Strike 2) is in the foreground and restores it immediately when you Alt+Tab or exit fullscreen.
- **Show Desktop Button:** Added a classic Windows 10 thin "Go to Desktop" strip on the far right edge beside the calendar/clock that toggles minimizing and restoring all open windows.
- **Fixed Discord & Modern Tray App Clicks (`NOTIFYICON_VERSION_4`):** Handles `NIM_SETVERSION` and dispatches full `NOTIFYICON_VERSION_4` (`WM_LBUTTONDOWN` / `WM_LBUTTONUP` / `NIN_SELECT` and `WM_RBUTTONDOWN` / `WM_RBUTTONUP` / `WM_CONTEXTMENU`) plus legacy tray callbacks so Discord, Steam, Spotify, and other tray apps open and show their context menus reliably.
- **Left-Click & Right-Click Support for Network, Volume & Calendar:** Left-click opens the lightweight dark flyout; right-click opens a dedicated dark quick-action menu (`ncpa.cpl`, Network Settings, Volume Mixer `sndvol.exe`, Sound Settings `mmsys.cpl`, Date/Time `timedate.cpl`, Copy Date/Time, etc.).
- **Simpler Classic Windows 10 Start Menu:** Removed the Pinned tiles grid for a cleaner, faster single-column All Apps & Folders Start Menu with a slim left icon rail and instant search.
- **Fixed Quick Access & This PC Icons in `ExplorerBai`:** Uses `SHGetStockIconInfo` (`SIID_DESKTOPPC` and `SIID_STUFFEDFOLDER`) so Quick Access and This PC always display crisp icons in the navigation pane.

- **Separate Per-Section Restore Buttons:** Dedicated **Restore Shell** (Shell & Visual Modules card) and **Restore Services** (Services & System Lightening card) buttons plus **Restore All** so you can reset either side independently without getting services stuck.
