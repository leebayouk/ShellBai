# ShellBai

A lightweight, native Win32 C++20 Windows 10 shell replacement and utility suite built for low RAM and minimal background resource usage, with built-in automatic backups, ON/OFF module toggles, and one-click recovery.

## Included Modules
- **`ShellBaiHub.exe`** (Admin): Central Control Hub with ON/OFF toggles, DWM Low-Overhead Visuals toggle, Windows Modules Installer (`TrustedInstaller`) Manual-mode toggle, automatic registry + System Restore Point snapshots, One-Click Restore Stock Windows, and automatic Desktop emergency restore script generation.
- **`ShellBai.exe`**: Classic Windows 10 Taskbar shell replacement (`Winlogon\Shell`) with native Win32 Start Menu, Quick Search (`Ctrl+Space`), cloaked UWP ghost-window filtering, display-change re-docking, and Volume / Clock-Calendar / Network flyouts.
- **`ExplorerBai.exe`**: Classic Windows 10 style File Explorer using virtual ListView (`LVS_OWNERDATA`), lazy TreeView, Shell clipboard Cut/Copy/Paste, drag-and-drop file copy, and working-set trimming.
- **`RegBai.exe`** (Admin): Lightweight native Win32 Registry Editor with lazy key loading, value editing, key/value creation and deletion, `F5` refresh, and `.reg` export.

## Safety & Recovery
1. Before applying any shell or system toggle, `ShellBaiHub.exe` exports affected registry keys to `%ProgramData%\ShellBai\Backups\` and creates a Windows System Restore Point.
2. Enabling Full Shell Replacement automatically creates `Emergency_Restore_Windows.bat` on your Desktop.
3. If anything goes wrong during testing, press `Ctrl+Shift+Esc` -> File -> Run new task -> run `%USERPROFILE%\Desktop\Emergency_Restore_Windows.bat` (or click **Restore Stock Windows** inside `ShellBaiHub.exe`).
