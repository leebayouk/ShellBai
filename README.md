# ShellBai v1.0.14

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.14
- **Full Suite Auto-Refresh on Update:** Updating via the Hub now cleanly stops all running `ShellBai.exe` instances, swaps the binary with retry protection, and relaunches `ShellBai.exe --shell --hub --updated` so your taskbar, desktop, ExplorerBai, and Hub immediately apply every new fix and optimization without a manual restart.
- **Instant Taskbar & Start Menu From Fullscreen Games (`0ms`):** Pressing the Windows key, `Win + E`, or `Alt + Tab` while in a fullscreen game now unhides the taskbar immediately alongside the Start Menu (no 400ms timer wait), backed by an `EVENT_SYSTEM_FOREGROUND` WinEvent hook while relaxing the background timer to 1000ms.
- **Fixed `Win + E` Always Popping `ExplorerBai` to Foreground:** Uses `ForceWindowToForeground` (`AllowSetForegroundWindow` + `AttachThreadInput` + Z-order pulse) so `Win + E` brings `ExplorerBai` straight to the front instead of hiding behind windows or in the taskbar.
- **PowerShell Terminal Button in `ExplorerBai`:** Added a dedicated **PowerShell** button right next to **CMD** in the `ExplorerBai` top toolbar (plus `Ctrl + Shift + P` and right-click **Open in PowerShell**).
- **Upgraded `Fn` Volume Keys (4-Layer + Full HID Parser):** Added kernel-level `RegisterHotKey` (`VK_VOLUME_MUTE`/`DOWN`/`UP`) and official `hid.dll` `HidP_GetUsages` HID Consumer Control decoding (handles both bitfield and array USB keyboards) alongside `WH_KEYBOARD_LL` and `HSHELL_APPCOMMAND`.
- **Icon-Driven Navigation Across ExplorerBai, RegBai, Hub & Calendar:** Replaced text toolbar buttons in `ExplorerBai` (New Folder, CMD, PowerShell, Hidden Files), `RegBai`, the Hub titlebar (Sun/Moon theme, Minimize, Close + bottom tool icons), and the Dark Calendar (`Today`, `<`, `>`) with crisp anti-aliased GDI+ vector icons and hover tooltips.
- **Removed Side Preview Pane & Added Double-Click Built-In Image Viewer:** Double-clicking or pressing `Enter` on any picture in `ExplorerBai` opens an instant, zero-idle-RAM dark image viewer with Prev/Next folder browsing, zoom/pan, rotate, and external-open icons (and frees all memory immediately on close).
- **Fixed Thin Clickable Bottom Horizontal Scrollbar in `ExplorerBai`:** Added matching 10px clickable/draggable thin horizontal scrollbars (`SB_HORZ`) at the bottom of both the Navigation Tree and File List alongside the vertical thin scrollbars, plus a slimmer 20px status bar.
