# ShellBai v2.0.3

A lightweight, single-executable native Win32 C++20 Windows 10/11 shell replacement and utility suite built for minimal RAM and zero idle background overhead.

## What's New in v2.0.3
- **Stock-Style `Alt + F4` Shut Down Windows Dialog:** Pressing `Alt + F4` on the Desktop or Taskbar opens a native dark power dialog with **Shut down**, **Restart**, **Sign out**, **Sleep**, and **Lock** (defaulting to Shut down with `Enter` / `Esc` / arrow-key support, zero idle RAM). Normal app windows still close with `Alt + F4` as expected.
- **Fixed Taskbar DWM Hover Previews:** Removed `SetWindowRgn` from the hover card (which interfered with DWM thumbnail composition), reordered `ShowTaskbarHoverCardForSlot()` to position and display the card before registering `DwmRegisterThumbnail`, added a `DwmIsCompositionEnabled` guard, and added a cached hover back-buffer freed immediately on hide.
- **Fixed Unresponsive Rapid Taskbar Clicks:** Routed non-tray `WM_LBUTTONDBLCLK` events into slot actions so rapid clicks on Start, App Icons, Volume, Clock, Search, Files, ClipBai, and Show Desktop never drop, paused background slot rebuilds while the mouse button is pressed on the taskbar, and hid hover cards on click.
- **Zero-Alloc Popup Back-Buffers & Solid-Color Wallpaper RAM Savings:** Added cached back-buffers for the Volume Flyout and Calendar (freed immediately when closed for 0 KB idle RAM) and skipped allocating an 8-15 MB full-screen wallpaper bitmap when using a solid-color desktop background.
- **UI Consistency & Safety Polish:** Replaced the last legacy white Start Menu right-click menu with `ShowShellDarkMenu`, wired Calendar today/hover/border colors to the active theme and accent, added a matching slider icon to the Hub **Customize** button, switched `ShowDesktop` to non-blocking `InternalGetWindowText`, and hardened Recycle Bin's temporary `explorer.exe` cleanup so it never closes other open Explorer folders.
- **Automated CTest Suite in CI (`tests/shellbai_tests.cpp`):** Added unit and Win32 runtime smoke tests run automatically via `ctest` in GitHub Actions before packaging release assets.
