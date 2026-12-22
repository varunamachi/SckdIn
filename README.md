# SckdIn

A lightweight Qt 6 / QML desktop media player and YouTube cast receiver for Linux. It lets you cast videos straight from the official YouTube app on your phone, keep track of channels you follow locally, and optionally tune into AudioAddict (DI.FM) radio streams.

Right now this is heavily vibe coded, I intend to make it much more robust once I have an idea of features I need from the App

## What It Does

- **Cast from your phone** — Shows up as a cast target on your local Wi-Fi (via DIAL) or pairs with a 12-digit TV code if multicast is blocked.
- **Follow channels locally** — Maintain your own list of YouTube channels in a local SQLite database, tag and reorder them, browse recent uploads, and save favourites.
- **Optional radio service** — Includes an AudioAddict / DI.FM service that can be toggled on or off in Settings.
- **Clean TV-friendly UI** — Fullscreen playback with auto-hiding controls and a few handy keyboard shortcuts.

## Building & Running

You'll need **CMake (3.16+)**, a C++17 compiler, **Qt 6** (Core, Qml, Quick, Multimedia, Sql, Network, Widgets, optional DBus), **`libmpv`** (`mpv-devel` / `libmpv-dev`), and **`yt-dlp`**.

```bash
cmake -B build
cmake --build build
./build/SckdIn
```

A few useful flags:
- `--name "Living Room"` — Change the name shown in the YouTube app (default: `SckdIn`).
- `--port 8080` — Set the local DIAL server port.
- `--fullscreen` — Start straight in fullscreen mode.

Run `./build/SckdIn --help` to see all options. If you're using a firewall, allow UDP `1900` and TCP `8080` (or your custom port) for automatic discovery.

For Flatpak and AppImage packaging, see the `packaging/` directory.

## How to Use

### Casting from YouTube (Android / iOS)
1. Make sure your phone and computer are on the **same Wi-Fi network**.
2. Open the YouTube app, play a video, and tap the **Cast** icon.
3. Pick **SckdIn** (or whatever name you passed with `--name`).

### Linking with a TV Code
If your router blocks device discovery on Wi-Fi:
1. Open the 12-digit code shown on SckdIn's standby screen.
2. In the YouTube app, go to **Settings → Watch on TV → Enter TV code**.
3. Enter the code to pair your phone.

### Everyday Controls & Features
- **Followed channels**: Add channels from the subscriptions pane, organize them with tags, and browse their latest uploads without relying on an algorithmic feed.
- **Services**: Open **Settings** to enable or disable optional services like AudioAddict / DI.FM.
- **Shortcuts**: `F11` toggles fullscreen, `Space` plays/pauses, and `Escape` stops the active cast.

---

For deeper technical details, check out [ARCHITECTURE.md](ARCHITECTURE.md).
