# ShellBai v1.0.1

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead, with an integrated GitHub Releases auto-updater.

## All-In-One Single Process (`ShellBai.exe`)
- **Frameless Control Hub (`ShellBai.exe`):** Compact rounded frameless Hub with ON/OFF module & background service toggles (`WSearch`, `SysMain`, `DiagTrack`, `DoSvc`, `MapsBroker`, `Spooler`, `TrustedInstaller` Manual, DWM Low-Overhead), dynamic Live Layout Preview, live Working Set RAM comparison, automatic registry + System Restore Point snapshots, and built-in GitHub auto-updater.
- **Clean Semi-Transparent Taskbar Shell (`ShellBai.exe --shell`):** Per-user (`HKCU`) Windows 10 taskbar-only shell with Win32 Start Menu (`Ctrl+Shift+Space`), Quick Search (`Ctrl+Space`), Volume / Clock-Calendar / Network flyouts, right-click taskbar menu, and **ClipBai** Clipboard History (`Ctrl+Shift+B`).
- **ExplorerBai (`ShellBai.exe --explorer`):** Classic Windows 10 File Explorer inside the same process with virtual ListView (`LVS_OWNERDATA`), multi-tab bar (`Ctrl+T` / `Ctrl+W`), path autocomplete, Shell Cut/Copy/Paste, drag-and-drop copy, Open Terminal Here, and on-demand Folder Size.
- **RegBai (`ShellBai.exe --reg`):** Lightweight Win32 Registry Editor inside the same process with lazy subkey loading, value editing/creation/deletion, `F5` refresh, and `.reg` export.
- **Auto-Updater:** Checks GitHub Releases via WinHTTP, verifies SHA-256 via Windows CNG (`bcrypt`), and self-updates cleanly.

## Safety & Recovery
1. Full Shell Replacement writes only to `HKCU\Software\Microsoft\Windows NT\CurrentVersion\Winlogon\Shell` by default.
2. Enabling Full Shell automatically writes `Emergency_Restore_Windows.bat` to your Desktop.
3. Emergency CLI recovery from Task Manager (`Ctrl+Shift+Esc` -> Run new task): `ShellBai.exe --panic`.
