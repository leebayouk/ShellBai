# ShellBai v1.0.16

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.16
- **Per-App Audio Mixer Inside Volume Flyout:** Clicking the Volume tray icon now enumerates active audio apps (browsers, Discord, games, media players) via Core Audio `IAudioSessionManager2` / `ISimpleAudioVolume` with individual app icons, mute buttons, smooth cyan sliders, and mouse-wheel control. All COM session pointers are released immediately when the flyout closes (0 KB idle overhead).
- **Built-In Dark Run Dialog (`Win + R`):** Press `Win + R` (or right-click the Start button -> **Run**) to open a native dark Run dialog with persistent command history (`[RunHistory]` in `%LocalAppData%\ShellBai\ShellBai.ini`), `Browse...`, **Run as Administrator** (`Ctrl + Shift + Enter`), environment variable expansion, and direct `ExplorerBai` / `.cpl` routing. Destroyed cleanly on close.
- **Smooth 60fps Click-Through Fn Volume OSD:** Pressing `Fn` volume keys (`Mute`, `Vol Down`, `Vol Up`) displays a sleek dark floating volume pill (`248x52`, bottom-center) with a smoothly eased 60fps cyan bar, dynamic speaker/mute icon, percentage readout, and smooth fade-in/fade-out without stealing focus from games.
- **Zero-Allocation Taskbar & Suite-Wide Back-Buffers:** Added `windowExeCache` (eliminating per-second `OpenProcess` calls), `RefreshTaskbarVolumeOnly()` (zero `EnumWindows`/tooltip thrashing on volume ticks), and cached back-buffers across `Hub`, `RegBai`, `ExplorerBai`, `Taskbar`, `StartMenu`, and `VolOsd`.
