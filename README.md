# ShellBai v1.0.6

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.6
- **Start Menu Vector Icon Rail & Text Fix:** Replaced the left-rail text labels (`EXP`, `REG`, `HUB`, etc.) with crisp custom vector icons + hover tooltips, and fixed `ALL APPS & FOLDERS` rendering (`DT_NOPREFIX`).
- **Reliable `Ctrl + Shift + Esc` Task Manager:** Intercepts `Ctrl+Shift+Esc` directly inside the keyboard hook so Task Manager always opens even when stock `explorer.exe` is not running.
- **Fixed Image Copy & Paste (`Ctrl + V`):** `ClipBai` now defers clipboard reads by 90ms and completely skips clipboard locking when an image (`CF_DIB`, `CF_DIBV5`, `CF_BITMAP`, `PNG`) or file drop is present, keeping browser/app image pasting 100% intact.
- **Fixed Tray Icon Clicks (`Shell_NotifyIconGetRect` + `NIF_GUID`):** Added `WM_COPYDATA` `dwData == 3` (`Shell_NotifyIconGetRect`) handling, `NIF_GUID` icon matching, and `WM_MOUSEMOVE` + full click dispatch for modern and legacy tray apps.
- **Fixed Stuck Services (Native SCM + Registry Fallback):** Replaced `sc.exe` calls with native Win32 Service Control Manager APIs (`ChangeServiceConfigW` / `ChangeServiceConfig2W`) plus a direct registry fallback for stubborn services like `DoSvc`.
- **Reversible Memory Compression Toggle:** Added a **Disable Memory Compression** (`Disable-MMAgent -mc` / `Enable-MMAgent -mc`) toggle under Services & System Lightening, fully reverted by **Restore Services** and **Restore All**.
