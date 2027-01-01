# ShellBai v1.0.10

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.10
- **Compact Icon Context Menu in `ExplorerBai`:** Replaced the tall plain-text menu with a compact dark menu featuring a 1-row quick-action icon strip (**Cut**, **Copy**, **Paste**, **Rename**, **Delete** with tooltips) and slim icon rows for **Open**, **WinRAR/ZIP Extract & Compress**, **New Folder**, **Terminal**, **Folder Size**, **Copy Path**, and **Properties**.
- **Balanced Taskbar & Tray Icon Sizing:** Tuned taskbar height to `44px`, app icons to `26x26`, tray icons to `18x18`, and scaled vector icons to sit cleanly between the small (`v1.0.8`) and large (`v1.0.9`) sizes.
- **Unpin Built-In Taskbar Buttons:** Right-click the **Search**, **File Explorer**, or **Clipboard** icon to unpin it from the taskbar (keyboard shortcuts remain active), and re-enable any button anytime via **Right-Click Taskbar -> Taskbar Icons**.
- **Permanent Minimized Mini-Bar Fix (`BrowseBai`, etc.):** Registers `SetTaskmanWindow` + `RegisterShellHookWindow` + `ARW_HIDE | ARW_BOTTOMLEFT` and guards iconic windows off-screen so minimized frameless apps never appear as floating titlebars above the taskbar.
- **100% Dark Theme Calendar Popup:** Replaced the bright white Win32 `MONTHCAL_CLASSW` with a custom double-buffered dark calendar featuring `<`/`>` navigation, **Today** jump, and mouse-wheel month scrolling.
- **One-Click Network Connections:** Clicking the Network tray icon directly opens **Network Connections (`ncpa.cpl`)** with no extra popup window.
- **Adjustable Desktop Icon Sizes:** Right-click Desktop -> **View (Icon Size)** -> **Small / Medium / Large**, or use `Ctrl + Mouse Wheel` on the Desktop (with crisp 48px `SHIL_EXTRALARGE` icons in Large mode).
- **Fixed Restore Shell Black Screen:** Waits for `ShellBai`'s `Shell_TrayWnd` host to exit completely before spawning stock `C:\Windows\explorer.exe` at normal Medium Integrity (`SaferComputeTokenFromLevel`), and never tears down the taskbar if UAC is cancelled.
- **Deep Windows Process Optimizations:** Added reversible **Combine Service Hosts** (`SvcHostSplitThresholdInKB`), **Trim Text Input Host** (`TabletInputService` + typing predictions), **Trim Extra Diag Services** (`DPS`, `WerSvc`, `TrkWks`, `PcaSvc`), and a live `svchost.exe` total RAM meter in the Hub.
