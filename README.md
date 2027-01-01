# ShellBai v1.0.9

A single-executable, single-process native Win32 C++20 Windows 10 shell replacement and utility suite built for minimal RAM and background overhead.

## What's New in v1.0.9
- **Larger, Sharper Taskbar Icons:** Upgraded the taskbar height to 48px with 28x28 app icons, 20x20 tray app icons, and larger anti-aliased GDI+ system icons (Start, Search, ExplorerBai, ClipBai, Network, Volume, Calendar).
- **Working `Win + Print Screen` Full-Screen Screenshots:** Captures your entire screen, copies it to the clipboard (`CF_DIB`), saves a lossless PNG to `Pictures\Screenshots\Screenshot (N).png`, and shows a brief toast confirmation before freeing memory immediately.
- **WinRAR & Built-In ZIP Extract / Compress in `ExplorerBai`:** Right-click any `.zip`, `.rar`, `.7z`, `.tar`, or archive to **Extract Here**, **Extract to `<name>\`**, or **Open with WinRAR**, and right-click any files/folders to **Add to `.zip`** or **Add to `.rar`**. Uses WinRAR automatically when installed (with built-in Windows `tar.exe` fallback for `.zip`) and auto-refreshes the folder when done.
- **Toggleable Image Preview Pane in `ExplorerBai` (`Alt + P`):** Preview selected `.png`, `.jpg`, `.jpeg`, `.bmp`, `.gif`, `.ico`, and `.tif` files directly inside ExplorerBai with dimensions and file size, downscaled in memory so file handles are released immediately.
- **Smooth, Instant Desktop Folder Hover:** Bakes the scaled wallpaper into a cached `HBITMAP` once (releasing the raw image and file lock), repaints only the hovered/selected icon rect instead of the full screen, tracks `WM_MOUSELEAVE`, and renders translucent anti-aliased Fluent glass highlights.
- **UI, Text & Resource Optimizations:** Cached taskbar back-buffer, throttled COM audio/network polling, partial top-bar invalidation in `ExplorerBai`, async launches, and `DT_NOPREFIX` across all windows.
