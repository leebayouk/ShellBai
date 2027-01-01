# ShellBai v1.0.20

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.20
- **Stock-Windows Pinned & Running App Merging (`GamesBai Launcher`, PySide6, Electron, `.lnk`):** Resolves shortcut targets (`IShellLinkW`), reads window & shortcut `AppUserModelID` (`PKEY_AppUserModel_ID`), merges pinned shortcuts with their running windows into a single taskbar icon with the real HD icon, groups multi-window apps cleanly, and stops generic `.exe` icons from overriding real app icons.
- **Zero-Stall `Alt + Tab` Switching:** Removed cross-thread `AttachThreadInput` blocking in favor of kernel-asynchronous `SwitchToThisWindow(target, TRUE)`, switched `HandleAltTabStep` to non-blocking `InternalGetWindowText`, and unified Taskbar + Alt+Tab onto one shared 32px icon bitmap cache (halving icon RAM).
- **Volume Mixer Anchored Directly Beside Sound Icon:** Anchored the compact `268px` Volume Flyout + Per-App Mixer right above the Sound icon (leaving the Clock unobstructed), and routed right-click **Volume Mixer** to the built-in flyout.
- **Instant, Accurate Recycle Bin Auto-Update:** Uses live `IShellFolder` enumeration of `FOLDERID_RecycleBinFolder` plus `SHChangeNotifyRegister` on the Desktop host so emptying or deleting all files updates the HD Recycle Bin icon immediately.
- **Compact, Smooth Dark Right-Click Menus:** Replaced bulky stock Win32 menus across the Taskbar, App Icons, Start Button, Tray, and Desktop with a sleek, unified custom dark menu featuring quick-action icon strips, vector glyphs, rounded hover pills, and 0 KB idle RAM (and tightened `ExplorerBai`'s menu to match).
