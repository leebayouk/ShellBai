# ShellBai v1.0.11

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.11
- **Drag-and-Drop Taskbar Reordering:** Drag any pinned or running app icon horizontally across the taskbar to rearrange its position. Pinned icon order saves automatically to `ShellBai.ini` (`[PinnedApps]`).
- **Start Button Right-Click Menu (Win+X Style):** Right-clicking the Windows logo on the taskbar now opens quick links for **Command Prompt**, **Command Prompt (Admin)**, **Windows PowerShell**, **Windows PowerShell (Admin)**, **Task Manager**, **ExplorerBai**, **RegBai**, **ShellBai Control Hub**, **Lock**, **Restart**, and **Shut down**.
- **Crisp High-Resolution Taskbar Icons:** Extracts 48x48 `SHIL_EXTRALARGE` icons and pre-scales them into cached 26x26 32-bit ARGB GDI+ bitmaps with `InterpolationModeHighQualityBicubic` (fixing blurry/jagged `DrawIconEx` scaling).
- **Smaller, Sleeker System Tray:** Tightened minimized tray app icons to native 16x16 in 24px slots and scaled down the Network, Volume, and Calendar icons to match stock Windows 10 proportions.
- **Drag-and-Drop Arrangeable Desktop Icons:** Drag Desktop folders and files to any grid slot (top, bottom, or across columns) with live translucent drag feedback, automatic slot swapping, saved positions in `ShellBai.ini` (`[DesktopPositions]`), and **View -> Auto-arrange (Reset Positions)**.
