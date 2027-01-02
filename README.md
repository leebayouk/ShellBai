# ShellBai v2.0.0

A lightweight, single-executable native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and zero idle background overhead.

## What's New in v2.0.0
- **Modular Shell Architecture (`src/shell/`):** Split the monolithic shell module into focused compilation units (`shell_internal.hpp`, `shell_core.cpp`, `shell_menus.cpp`, `shell_taskbar.cpp`, `shell_customize.cpp`) for faster parallel builds and clean maintainability.
- **Live Customization Studio (Zero Idle RAM):** Open **Customize Shell** from the Hub (**Customize**) or by right-clicking the Taskbar or Desktop. Destroyed completely on close and saved in `%LocalAppData%\ShellBai\ShellBai.ini`:
  - **5 Built-In Themes + Custom Colors:** Switch live between **Slate**, **True OLED Stealth**, **Midnight**, **Graphite**, and **Nord**, pick from 6 accent swatches or any custom accent/background color via `ChooseColorW`, and adjust Taskbar opacity (`65%` to `100%`).
  - **Taskbar, Tray & Font Size Controls:** Live steppers for **Taskbar Icon Size** (`18-34px`), **Icon Gap** (`0-12px`), **Tray Size** (`14-22px`), **Tray Gap** (`0-12px`), **Bar Height** (`36-56px`), **Font Size** (`10-16px`, applies across Taskbar, Desktop, Start Menu, and popups), **Centered Icons**, and **CPU/RAM Pill**.
  - **Desktop Grid Controls:** Live steppers for **Icon Size** (`20-64px`, synced with `Ctrl + Mouse Wheel`), **Gap X** (`4-40px`), and **Gap Y** (`4-40px`) with accent-tinted selection pills and marquee box.
- **ExplorerBai v2:** Stock-style **This PC** and sidebar right-click menus (`Manage`, `Device Manager`, `Disk Management`, `Map/Disconnect Network Drive`, `System Properties`), live folder auto-refresh (`ReadDirectoryChangesW`), async directory scanning, clickable breadcrumbs, and Thumbnail view toggle.
- **Shell, Taskbar & Media v2:** DWM live multi-window hover previews (`DwmRegisterThumbnail`), 60fps QPC-eased popup animations, strict fullscreen Game Mode polling pause, Media Playback OSD + transport controls, tray `NIF_INFO` toast notifications, and `PerMonitorV2` DPI scaling.
- **Deep Low-RAM & Game-Mode Optimizations:**
  - Stripped `wininet.dll` completely (replaced with lightweight `iphlpapi` `GetBestRoute`), saving ~3-5 MB of resident DLL working set.
  - Delay-loaded `winhttp.dll`, `bcrypt.dll`, and `comdlg32.dll` (`/DELAYLOAD`) so updater and color/file picker DLLs never map into RAM until needed.
  - Lazy Start Menu shortcut preloading (zero Start Menu `HICON` allocations at boot until first opened) and tighter icon cache caps.
  - Automatic back-buffer teardown for hidden popups (`StartMenu`, `AltTab`, `VolOsd`) and minimized windows (`Hub`, `ExplorerBai`, `RegBai`).
  - Fullscreen Game Mode releases the 8-15 MB desktop wallpaper cache, enables Windows EcoQoS (`ProcessPowerThrottling`) + `MEMORY_PRIORITY_LOW`, and trims working set once.
