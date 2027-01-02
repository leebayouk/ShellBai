# ShellBai v2.3.0

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and near-zero idle CPU.

## What's New in v2.3.0
- **Stripped `psapi.dll` + Tighter MSVC Release Codegen:** Switched to `PSAPI_VERSION=2` (`K32GetProcessMemoryInfo` in `kernel32.dll`), removing `psapi.lib`/`psapi.dll` from the import table, and added `/Gw` global data COMDAT elimination plus `/OPT:ICF=5` for a smaller mapped binary footprint.
- **Deeper Fullscreen Game Mode EcoQoS:** Extended `SetShellEcoMode()` to enable `PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION` alongside `EXECUTION_SPEED` throttling, `MEMORY_PRIORITY_LOW`, and `BELOW_NORMAL_PRIORITY_CLASS` whenever a fullscreen game is active, restoring normal priority on exit.
- **Zero Per-Frame GDI Kernel Churn Across All Modules:** Eliminated per-frame `CreateSolidBrush`/`CreatePen` allocations in `PaintVolOsd` (60fps), `PaintTaskbarHoverCard`, `PaintStartMenu`, `PaintVolumeFlyout`, `PaintDarkCalendar`, `PaintCustomizeWindow`, `PaintExplorerChrome`, `PaintThisPcView`, `PaintImageViewer`, and `PaintRegChrome`, and added a cached back-buffer to `ExplorerBai`'s built-in Image Viewer (freed on minimize and close).
- **Tray `NIM_MODIFY` Change Filtering:** `TrayHostWndProc` now skips redundant `RebuildTaskbarSlots()` work when background apps send no-op `NIM_MODIFY` pings whose icon, tooltip, and hidden state did not change.
- **Sleep/Wake & Sign-Out Resilience:** Added `WM_POWERBROADCAST` resume handling (re-syncs audio endpoint, clock, network state, and AppBar geometry after sleep/hibernate) and `WM_ENDSESSION` cleanup (releases low-level hooks and restores priority cleanly on sign-out/shutdown).
