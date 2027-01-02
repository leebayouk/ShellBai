# ShellBai v2.2.0

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and near-zero idle CPU.

## What's New in v2.2.0
- **Expanded Zero-Idle-RAM Customization Studio:**
  - **Top or Bottom Taskbar Position:** Move the taskbar between the bottom and top edge live (`ABE_TOP` / `ABE_BOTTOM`), automatically flipping work-area reservation, desktop host offset, edge separator, active indicator edge, popup anchors, slide-animation direction, toast placement, and fullscreen detection.
  - **12-Hour / 24-Hour Clock & Optional Seconds:** Switch between 24-hour and 12-hour (`AM/PM`) time and optionally show seconds, with automatic clock-slot widening, vertical centering across all custom bar heights (`36-56px`), and adaptive timer pacing.
  - **Active App Indicator Styles:** Cycle between **Bar** (pill), **Dot** (minimal dot), and **Full** (full-width underline).
  - **Show / Hide Desktop Icons:** Toggle desktop icons cleanly from Customize Shell or the Desktop right-click menu.
- **Deep Codebase & UI Bug Fixes:**
  - Fixed clock text vertical clipping on compact (`36px`) and tall (`56px`) custom taskbars.
  - Fixed `ExplorerBai` toolbar **Terminal** / **PowerShell** / **New Folder** behavior while viewing **This PC** (`::THISPC::`).
  - Eliminated remaining hardcoded colors in the Snipping Tool, Calendar navigation buttons, and Alt+Tab overlay so every surface follows the active theme and accent color with cached GDI pens/brushes.
  - Fixed untyped `std::min`/`std::max` `LONG` calls in `SnipOverlayProc` and expanded `ShellBaiTests` CTest coverage.
