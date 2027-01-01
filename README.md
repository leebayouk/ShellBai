# ShellBai v1.0.0

A lightweight, native Win32 C++20 Windows 10 shell replacement and utility suite built for low RAM and minimal background resource usage, with a frameless Control Hub, live layout preview, real RAM comparison, reversible service toggles, and multi-layer failsafe recovery.

## Included Modules
- **`ShellBaiHub.exe`** (Admin, Frameless Compact UI): Control Hub with ON/OFF shell & service toggles (`WSearch`, `SysMain`, `DiagTrack`, `DoSvc`, `MapsBroker`, `Spooler`, `TrustedInstaller` Manual, DWM Low-Overhead), dynamic Live Layout Preview, real-time Working Set RAM comparison, automatic registry + System Restore Point snapshots, One-Click Restore Stock Windows, Desktop emergency script, and `--panic` CLI recovery.
- **`ShellBai.exe`**: Clean semi-transparent Windows 10 taskbar-only shell (`HKCU` per-user `Winlogon\Shell` by default) with Win32 Start Menu, Quick Search (`Ctrl+Space`), Volume / Clock-Calendar / Network flyouts, right-click taskbar menu, and **ClipBai** Clipboard History (`Ctrl+Shift+B`).
- **`ExplorerBai.exe`**: Classic Windows 10 File Explorer with virtual ListView (`LVS_OWNERDATA`), lightweight multi-tab bar (`Ctrl+T` / `Ctrl+W`), path autocomplete, Shell Cut/Copy/Paste, drag-and-drop copy, Open Terminal Here, on-demand Folder Size, and working-set trimming.
- **`RegBai.exe`** (Admin): Lightweight native Win32 Registry Editor with lazy key loading, value editing, key/value creation and deletion, `F5` refresh, and `.reg` export.

## Safety & Recovery
1. Full Shell Replacement defaults to **Current User (`HKCU`)** so other accounts remain untouched.
2. Before modifying any toggle or service, `ShellBaiHub.exe` records original Windows service startup types and exports registry snapshots to `%ProgramData%\ShellBai\Backups\`.
3. If anything goes wrong during testing, press `Ctrl+Shift+Esc` -> File -> Run new task -> run either:
   - `%USERPROFILE%\Desktop\Emergency_Restore_Windows.bat`, or
   - `ShellBaiHub.exe --panic`
