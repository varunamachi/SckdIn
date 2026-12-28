# SckdIn

A lightweight, native **Qt 6 / C++17 / QML** desktop media player built on **`libmpv`** (full Linux/Flatpak support, with cross-platform strategy backends for Windows and macOS). SckdIn brings together **YouTube** (followed channels, search, local progress, and optional phone casting), **AudioAddict** internet radio networks (DI.FM, Classical Radio, RadioTunes, ROCKRADIO.COM, JazzRadio, Zen Radio), and a **Local Audio** music library — all sharing a 10-band graphic equalizer, native Chromecast Audio output, system media controls, and a unified 30-day global history.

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

### 2. Install Dependencies by Platform

#### Linux — Fedora / RHEL / Nobara
```bash
sudo dnf install \
    cmake ninja-build gcc-c++ pkgconf-pkg-config \
    qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtbase-sqlite \
    mpv-devel \
    yt-dlp ffmpeg
```

#### Linux — Ubuntu / Debian (22.04+ / 24.04+)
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

#### Linux — Arch Linux / Manjaro / EndeavourOS
```bash
sudo pacman -S --needed \
    cmake ninja gcc pkgconf \
    qt6-base qt6-declarative \
    mpv \
    yt-dlp ffmpeg
```

#### macOS (Apple Silicon & Intel via Homebrew)
1. Install **Xcode Command Line Tools** (provides `clang++`, `IOKit`, `CoreFoundation`):
   ```bash
   xcode-select --install
   ```
2. Install build and runtime dependencies with [Homebrew](https://brew.sh/):
   ```bash
   brew install cmake ninja pkg-config qt@6 mpv yt-dlp ffmpeg
   ```
   *(Homebrew installs to `/opt/homebrew` on Apple Silicon and `/usr/local` on Intel. SckdIn automatically searches both paths for `yt-dlp` and `ffmpeg`.)*

#### Windows 10 / 11 (PowerShell)
1. **Build toolchain & Qt 6**:
   - Install **Visual Studio 2022 Build Tools** (with *"Desktop development with C++"*) **or** Qt's **MinGW** toolchain.
   - Install **Qt 6** (`Core`, `Qml`, `Quick`, `Sql`, `Network`, `Widgets`, `OpenGL`) using the [Qt Online Installer](https://www.qt.io/download-qt-installer) (e.g. `C:\Qt\6.8.x\msvc2022_64`).
2. **CMake, Ninja, `pkg-config`, and runtime tools** via **WinGet**:
   ```powershell
   winget install Kitware.CMake Ninja-build.Ninja
   winget install yt-dlp.yt-dlp Gyan.FFmpeg
   ```
   *(SckdIn automatically checks `%LOCALAPPDATA%\Microsoft\WinGet\Links` for `yt-dlp.exe` and `ffmpeg.exe`.)*
3. **`libmpv` development files** *(required for native YouTube/audio playback)*:
   - **Option A — MSYS2 / MinGW64**:
     ```bash
     pacman -S --needed mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja \
         mingw-w64-x86_64-toolchain mingw-w64-x86_64-pkgconf \
         mingw-w64-x86_64-qt6-base mingw-w64-x86_64-qt6-declarative \
         mingw-w64-x86_64-mpv
     ```
   - **Option B — MSVC + `vcpkg` / official `mpv-dev` archive**:
     - Install via `vcpkg install mpv:x64-windows` **or** download the `mpv-dev-x86_64-*.7z` archive (from the [shinchiro libmpv builds](https://sourceforge.net/projects/mpv-player-windows/files/libmpv/)) and ensure `mpv.pc` is discoverable via `PKG_CONFIG_PATH` (or place `libmpv-2.dll` beside `SckdIn.exe` at runtime).
   - *(Windows automatically links `psapi` and `pdh` for CPU/RAM/GPU monitoring — no extra packages needed.)*

---

### 3. Configure, Compile & Test

#### Linux (Release — Recommended)
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/SckdIn
```

#### Linux (Debug)
```bash
cmake -B build/Desktop_Debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/Desktop_Debug -j"$(nproc)"
```

#### macOS
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$(brew --prefix qt@6)"
cmake --build build -j"$(sysctl -n hw.ncpu)"
./build/SckdIn
```
*(Pass `-DCMAKE_BUILD_TYPE=Debug` for a debug build. SckdIn automatically selects OpenGL for Qt Quick on macOS so `libmpv` renders properly.)*

#### Windows (PowerShell — MSVC example)
```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\msvc2022_64"
cmake --build build
.\build\SckdIn.exe
```
To bundle Qt runtime DLLs/QML modules alongside the executable:
```powershell
C:\Qt\6.8.3\msvc2022_64\bin\windeployqt.exe --qmldir qml .\build\SckdIn.exe
```
*(Also copy `libmpv-2.dll` / `mpv-2.dll` into `.\build\` if it is not on `PATH`.)*

*(If you don't have Ninja installed, omit `-G Ninja` to use Make or Visual Studio generators.)*

#### Running Tests
```bash
ctest --test-dir build/Desktop_Debug --output-on-failure
```
Pass `-DSCKDIN_BUILD_TESTS=OFF` at configure time to skip building unit and QML UI tests.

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

### 5. Packaging (Flatpak, AppImage, Windows & macOS)

Packaging scripts and manifests live under `packaging/`:
- **Flatpak**: `./packaging/flatpak/build-flatpak.sh` (manifest: `packaging/flatpak/in.amachi.SckdIn.yml`)
- **AppImage**: `./packaging/appimage/build-appimage.sh` (see `packaging/appimage/README.md`)
- **Windows (Inno Setup)**: `.\packaging\windows\build-windows.ps1` (see `packaging/windows/README.md`)
- **macOS (`.app` + `.dmg`)**: `./packaging/macos/build-macos.sh` (see `packaging/macos/README.md`)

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
- [PLATFORM_SUPPORT_DEV.md](PLATFORM_SUPPORT_DEV.md) — Windows & macOS cross-platform support status and remaining work
