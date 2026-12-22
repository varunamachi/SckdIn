# AppImage Build

Build a portable Linux AppImage for **SckdIn** (no QtWebEngine required; uses `libmpv` + `yt-dlp`).

## Prerequisites
- CMake (3.16+), C++17 compiler, Qt 6 dev packages (`Core`, `Qml`, `Quick`, `Multimedia`, `Sql`, `Network`, `Widgets`, optional `DBus`)
- `mpv-devel` / `libmpv-dev` (for native YouTube playback)
- `yt-dlp` (optional at build time — bundled into `/usr/bin/yt-dlp` inside the AppImage if found on `PATH`)
- [`linuxdeploy`](https://github.com/linuxdeploy/linuxdeploy) + [`linuxdeploy-plugin-qt`](https://github.com/linuxdeploy/linuxdeploy-plugin-qt) (or `appimagetool`)

## Build
```bash
chmod +x packaging/appimage/build-appimage.sh packaging/appimage/AppRun
./packaging/appimage/build-appimage.sh
```

## Updating `yt-dlp`
Because an AppImage is read-only, place a newer `yt-dlp` executable at:
`~/.local/share/amachi.in/SckdIn/yt-dlp` (or `QStandardPaths::AppDataLocation/yt-dlp`).
SckdIn automatically prefers that file over the bundled or system `yt-dlp`.
