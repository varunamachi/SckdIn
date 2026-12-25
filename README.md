# SckdIn

A lightweight, native **Qt 6 / C++17 / QML** desktop media player for Linux built on **`libmpv`**. SckdIn brings together **YouTube** (followed channels, search, local progress, and optional phone casting), **AudioAddict** internet radio networks (DI.FM, Classical Radio, RadioTunes, ROCKRADIO.COM, JazzRadio, Zen Radio), and a **Local Audio** music library — all sharing a 10-band graphic equalizer, native Chromecast Audio output, MPRIS2 media controls, and a unified 30-day global history.

---

## Features

- **YouTube**: Follow channels locally in SQLite with tags, drag reordering, compact sidebar mode, *Latest* & *High Volume* pseudo channels, `yt-dlp`-powered video search, local watch progress & history, chapter navigation, quality/speed/caption controls, and optional DIAL / TV-code cast receiver.
- **AudioAddict**: Native API client for all 6 AudioAddict radio networks (each toggleable as an individual service) with listen-key authentication, categories, Followed & Liked Tracks pseudo categories, disk-cached artwork, and live track progress.
- **Local Audio**: Multi-directory background scanner with embedded **TagLib 2.0.2**, Artist → Album → Tracks browsing, unified search, playlists (including *Favourites*), persistent play queue with non-repeating Shuffle & Repeat, track progress memory, *Most Played* view, MusicBrainz / Cover Art Archive album art fetching, and a background DB optimizer (SHA-256 duplicate detection & bad-tag cleanup).
- **Shared Playback & Casting**: Unified `libmpv` engine, 10-band graphic equalizer with saved SQLite presets, native zero-dependency **Chromecast Audio** casting (with live FFmpeg EQ transcoding), global **Recently Played** history + **Back (`Alt+Left`)**, paused startup resume bar, Linux **MPRIS2** D-Bus media keys, and selective JSON export/import.

---

## Building from Source

### 1. Dependencies

#### Build-Time Dependencies
- **CMake** `>= 3.16` (and **Ninja** or **Make**)
- **C++17 compiler** (`g++` or `clang++`)
- **pkg-config**
- **Qt 6** development packages:
  - `Core`, `Qml`, `Quick`, `Sql` (with SQLite driver), `Network`, `Widgets`, `OpenGL`
  - `DBus` *(optional, recommended for Linux MPRIS2 global media controls)*
- **`libmpv`** development headers (`mpv-devel` / `libmpv-dev`)
- **TagLib 2.0.2** is **embedded** in `third_party/taglib/` and built statically automatically — no system TagLib package is required.

#### Runtime Dependencies
- **`yt-dlp`** *(required for YouTube playback, search, and YouTube audio casting)*
- **`ffmpeg`** *(optional, required for applying the 10-band equalizer during Chromecast Audio casting)*

---

### 2. Install Dependencies by Distribution

#### Fedora / RHEL / Nobara
```bash
sudo dnf install \
    cmake ninja-build gcc-c++ pkgconf-pkg-config \
    qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtbase-sqlite \
    mpv-devel \
    yt-dlp ffmpeg
```

#### Ubuntu / Debian (22.04+ / 24.04+)
```bash
sudo apt update
sudo apt install \
    cmake ninja-build g++ pkg-config \
    qt6-base-dev qt6-declarative-dev libqt6sql6-sqlite \
    qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
    qml6-module-qtquick-window qml6-module-qtquick-dialogs \
    libmpv-dev \
    yt-dlp ffmpeg
```

#### Arch Linux / Manjaro / EndeavourOS
```bash
sudo pacman -S --needed \
    cmake ninja gcc pkgconf \
    qt6-base qt6-declarative \
    mpv \
    yt-dlp ffmpeg
```

---

### 3. Configure & Compile

#### Release Build (Recommended)
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

#### Debug Build
```bash
cmake -B build/Desktop_Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/Desktop_Debug -j"$(nproc)"
```

*(If you don't have Ninja installed, omit `-G Ninja` to use standard GNU Make.)*

#### Run
```bash
./build/SckdIn
```

---

### 4. Command-Line Flags & Firewall Ports

Run `./build/SckdIn --help` for the full list. Common options:

| Flag | Description |
| :--- | :--- |
| `--name "Living Room"` | Friendly name advertised to DIAL/YouTube cast senders (default: `SckdIn`). |
| `--port 8080` | Local DIAL HTTP server port. |
| `--db /path/to/sckdin.db` | Override the SQLite database path for this session. |
| `--fullscreen` | Launch directly in fullscreen mode. |

If using a firewall (`firewalld` / `ufw`), allow:
- **UDP `1900`** and **TCP `8080`** (or custom `--port`) for YouTube DIAL discovery.
- **UDP `5353`** (mDNS) and ephemeral LAN TCP ports for **Chromecast Audio** discovery and local HTTP media streaming.

---

### 5. Packaging (Flatpak & AppImage)

Packaging scripts and manifests live under `packaging/`:
- **Flatpak**: `./packaging/flatpak/build-flatpak.sh` (manifest: `packaging/flatpak/in.amachi.SckdIn.yml`)
- **AppImage**: `./packaging/appimage/build-appimage.sh` (see `packaging/appimage/README.md`)

---

## Keyboard Shortcuts

- `F11` — Toggle fullscreen
- `Space` — Play / Pause
- `Alt+Left` — Back in Global History
- `Escape` — Stop active YouTube playback / exit fullscreen

---

## Documentation

- [REQUIREMENTS.md](REQUIREMENTS.md) — Consolidated functional & non-functional requirements
- [ARCHITECTURE.md](ARCHITECTURE.md) — System architecture, module map, data flows, and threading model
