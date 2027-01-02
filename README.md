# ShellBai v2.1.0

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and near-zero idle CPU.

## What's New in v2.1.0
- **Event-Driven Taskbar & Adaptive Polling:** Wired `HSHELL_WINDOWCREATED`, `HSHELL_WINDOWDESTROYED`, `HSHELL_WINDOWACTIVATED`, `HSHELL_RUDEAPPACTIVATED`, and `HSHELL_REDRAW` via a 90ms debounced refresh, skipped redundant `EnumWindows` ticks when nothing changed, raised the idle timer to 2 seconds when the CPU/RAM pill is off, and moved the fallback Recycle Bin check to every 10 seconds.
- **Lazy Start Menu Icons & Idle Icon Release:** Boot shortcut scanning is now text-only (zero `SHGetFileInfoW` icon allocations at startup). Icons extract on demand only for visible rows and release automatically after 45 seconds idle while keeping instant search.
- **Ultra-Lite Mode:** New one-click **Ultra-Lite Mode** toggle in both **Customize Shell** and the Taskbar right-click menu disables DWM hover thumbnails (using a minimal single-row title/close pill), skips layered popup slide/fade animations, and disables the stats pill for maximum RAM and CPU savings.
- **Heap Decommit & Handle Leak Fixes:** Added `LR_SHARED` to `LoadAppIcon` / `LoadExplorerIcon` (fixing duplicate `HICON` handles), removed the leaked static popup window class brush (`SearchPopup` and `ClipPopup` now paint with live theme brushes), merged Hub's 3x process snapshots into a single `CreateToolhelp32Snapshot` pass, and added `HeapEnableTerminationOnCorruption` + `HeapOptimizeResources` on idle/Game Mode trims.
- **Cached Theme GDI Objects, Dirty-Rect Repaints & Tooltip Diffing:** Cached theme brushes and pens across Taskbar, Start Menu, Calendar, Alt+Tab, and Toasts; switched Taskbar hover, Hub RAM ticks, and Customize hover to dirty-rect invalidation; diff-checked taskbar tooltips to avoid unnecessary `comctl32` churn; and evicted `ExplorerBai`'s 96x96 thumbnail cache when minimized.
