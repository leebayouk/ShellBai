# ShellBai v1.0.3

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.3
- **True `explorer.exe` Replacement (No Auto-Respawn):** Enabling Full Shell Replacement now sets `AutoRestartShell=0` + `IniFileMapping` (`USR:`) + `HKCU\Winlogon\Shell`, terminates stock `explorer.exe` immediately on live switch, and routes Hub folder actions through `ExplorerBai` so stock `explorer.exe` does not respawn in Task Manager. Restoring Stock or running `ShellBai.exe --panic` / `Emergency_Restore_Windows.bat` cleanly restores `AutoRestartShell=1`, `IniFileMapping=SYS:`, and restarts `explorer.exe`.
- **100% True Dark Mode Across `ExplorerBai` & `RegBai`:** Enables `uxtheme` `SetPreferredAppMode(ForceDark)` + `AllowDarkModeForWindow` + `FlushMenuThemes`, replaces bright white Win32 menu bars, tab controls, and status bars with custom-painted dark strips, styles ListView column headers (`SysHeader32`) with `DarkMode_ItemsView`, removes white 3D borders, and themes Rename/Input dialogs dark.
- **Performance Optimizations:** Diff-based taskbar refresh (skips slot/tooltip rebuilds and repaints when nothing changed), per-`HWND` window icon caching in `ShellBai`, and `WM_SETREDRAW` batching when expanding large Registry keys in `RegBai`.
