# ShellBai v1.0.13

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.13
- **Fixed `Fn` Volume Keys (Triple-Layer Support):** Intercepts hardware and OEM-injected `Fn` volume keys via `WH_KEYBOARD_LL`, `SHELLHOOK` (`HSHELL_APPCOMMAND`), and Raw Input HID Consumer Control (`0x0C` / `0x01`, `RIDEV_INPUTSINK`) with cross-source deduplication so `Fn + F1/F2/F3` works reliably on laptops and desktop keyboards.
- **Instant Windows Key & Responsive Taskbar:** Fixed a shortcut-reload bug that was re-scanning all Start Menu icons on every Windows key press, removed forced working-set paging from `CloseAllPopups`, added `WA_INACTIVE` toggle debounce so clicking Start cleanly closes the menu instead of reopening it, and made non-drag taskbar buttons fire immediately on `WM_LBUTTONDOWN`.
- **Organized, Zero-Allocation Windows 10 Start Menu:** Groups standalone apps alphabetically with A-Z headers, adds inline expandable/collapsible **Folders** with chevrons, ranked instant search across all apps, right-click **Run as Administrator** / **Pin to Taskbar** / **Open Folder in ExplorerBai**, cached back-buffer rendering, and a sleek thin draggable scrollbar.
- **Open in PowerShell & Thinner Draggable Scrollbar in `ExplorerBai`:** Added **Open in PowerShell** to the compact right-click menu, fixed `SyncThinScrollbars` with deferred layout sync and `Name` column auto-fitting so the stock 17px scrollbar never peeks through, and tuned the thin scrollbar pill (4px/6px visual, 10px grab target, compact capped thumb height).
- **Persistent Settings Storage (`%LocalAppData%\ShellBai\ShellBai.ini`):** Unified all Hub, Taskbar, Desktop, ExplorerBai, and RegBai settings into `%LocalAppData%\ShellBai\ShellBai.ini` (with automatic migration from any legacy `ShellBai.ini` next to the `.exe`), so your settings stay saved across updates, folder moves, and non-admin sessions.
