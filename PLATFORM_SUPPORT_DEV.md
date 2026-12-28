# Platform Support Development Guide (`PLATFORM_SUPPORT_DEV.md`)

This document tracks what is already implemented for cross-platform support and what remains missing (or requires a technical decision) for full **Windows** and **macOS** support in **SckdIn**.

---

## Current Status Summary

| Subsystem | Linux / Flatpak | Windows | macOS | Strategy Interface |
| :--- | :--- | :--- | :--- | :--- |
| **Core UI (Qt 6 / QML)** | Complete | Ready (needs build test) | Ready (needs build test) | Qt 6 |
| **Audio/Video (`libmpv`)** | Complete | Needs SDK packaging & DLLs | Needs SDK packaging & dylibs | `libmpv` |
| **Tag Editing (`TagLib 2.0.2`)** | Complete | Embedded CMake build | Embedded CMake build | `third_party/taglib` |
| **SQLite (`FollowedChannelsDb`)** | Complete | Ready | Ready | Qt Sql |
| **Chromecast + HTTP Server** | Complete | Ready (check firewall prompt) | Ready (check mDNS permissions) | Qt Network |
| **Power / Sleep Inhibition** | Complete (XDG Portal D-Bus) | Implemented (`SetThreadExecutionState`) | Implemented (`IOPMAssertion`) | `PowerInhibitorBackend` |
| **Resource Monitor — CPU & RAM** | Complete (`/proc/self/*`) | Implemented (`GetProcessTimes`, `GetProcessMemoryInfo`) | Implemented (`getrusage`, `task_info`) | `ResourceSamplerBackend` |
| **Resource Monitor — GPU** | Complete (DRM `gpu_busy_percent`) | Implemented (PDH 3D GPU Engine) | Implemented (IOKit `IOAccelerator`) | `ResourceSamplerBackend` |
| **System Media Controls** | Complete (`MprisService` D-Bus) | **Placeholder (SMTC)** | **Placeholder (Now Playing)** | `MediaSessionBackend` |
| **External Tools (`yt-dlp`, `ffmpeg`)** | Complete | Implemented (`.exe`, WinGet) | Implemented (`yt-dlp_macos`, Homebrew) | `PlatformEnvironmentBackend` |
| **Browser Profile Discovery** | Complete | Implemented (`%APPDATA%` / `%LOCALAPPDATA%`) | Implemented (`~/Library/Application Support`) | `PlatformEnvironmentBackend` |
| **OpenGL Scene Graph (`libmpv`)** | Default OpenGL | Auto-selected (`requiresOpenGlSceneGraph`) | Auto-selected (`requiresOpenGlSceneGraph`) | `PlatformEnvironmentBackend` |
| **Packaging / Installers** | Complete (Flatpak, AppImage) | Scaffolded (Inno Setup, `.rc`, `.ico`, `.ps1`) | Scaffolded (`.app`, `Info.plist.in`, `.dmg` script) | `packaging/` |
| **CI Build Verification** | Local / Flatpak | **Missing** | **Missing** | — |

---

## What Is Missing / Needs Decisions

### 1. System Media Transport Controls (`MediaSessionBackend`)
The abstract interface is in `src/core/platform/mediasessionbackend.h` with stub backends selected in CMake.

- **Windows (`src/core/platform/mediasessionbackend_win.cpp`)**
  - **Missing:** Integration with WinRT `SystemMediaTransportControls` (SMTC) for lock-screen/hardware media keys and track metadata/thumbnails.
  - **Decision needed:** Toolchain approach — **C++/WinRT** (MSVC / Windows SDK) vs MinGW-compatible Win32/COM interop.
  - **Work:** Wire `registerSession()`, `updateMetadata()`, `updatePlaybackStatus()`, and connect SMTC button events (`Play`, `Pause`, `Next`, `Previous`, `Stop`, `Seek`) back to active services.

- **macOS (`src/core/platform/mediasessionbackend_mac.cpp`)**
  - **Missing:** Integration with `MPNowPlayingInfoCenter` and `MPRemoteCommandCenter` (Control Center, Touch Bar, AirPods, media keys).
  - **Decision needed:** Rename backend to Objective-C++ (`.mm`) and link `-framework MediaPlayer` in `CMakeLists.txt`.
  - **Work:** Push title/artist/album/artwork/duration/rate and forward remote commands back to active services.

- **Linux (`MprisService`)**
  - **Optional refactor:** Currently `MprisService` (`src/core/mprisservice.{h,cpp}`) owns D-Bus directly while `mediasessionbackend_linux.cpp` is a shim. Migrating `MprisService` into `MediaSessionBackend` will remove the remaining `#ifdef HAVE_QT_DBUS` blocks from `mprisservice.{h,cpp}`.

### 2. GPU Usage Sampling (`ResourceSamplerBackend::sampleGpuPercent`)
Implemented across all three platforms:
- **Linux (`resourcesamplerbackend_linux.cpp`):** Reads DRM sysfs `/sys/class/drm/card*/device/gpu_busy_percent`.
- **Windows (`resourcesamplerbackend_win.cpp`):** Uses PDH (`\GPU Engine(pid_<pid>_*_engtype_3D)\Utilization Percentage`, linked with `pdh`). Falls back to `-1` if unavailable.
- **macOS (`resourcesamplerbackend_mac.cpp`):** Queries IOKit `IOAccelerator` `PerformanceStatistics` (`Device Utilization %` / `GPU Activity(%)`). Falls back to `-1` if unavailable.

*(Both Windows and macOS implementations need native-toolchain compile & runtime verification.)*

### 3. External Tool Resolution & Bundling (`yt-dlp`, `ffmpeg`)
Tool naming, auto-download asset names, and extra search directories are now abstracted via `PlatformEnvironmentBackend` (`src/core/platform/platformenvironmentbackend*.{h,cpp}`):
- **Windows:** Resolves `.exe` binaries (including `%LOCALAPPDATA%\Microsoft\WinGet\Links`) and downloads `yt-dlp.exe`. Still decide whether to bundle `ffmpeg.exe` and `yt-dlp.exe` inside the installer.
- **macOS:** Resolves Homebrew paths (`/opt/homebrew/bin`, `/usr/local/bin`) and downloads `yt-dlp_macos`. Still decide whether to bundle `yt-dlp` and `ffmpeg` inside `SckdIn.app`.

### 4. Browser Cookie Import (`playercontroller_ytdlp.cpp`)
Firefox and Chromium profile root directories are now abstracted via `PlatformEnvironmentBackend::firefoxProfileRoots()` and `chromiumProfileRoots()`.
- **Windows:** Uses `%APPDATA%\Mozilla\Firefox\Profiles` and `%LOCALAPPDATA%\...` (Chrome, Chromium, Brave, Edge). Note: Chromium v127+ uses App-Bound Encryption on Windows, which may block direct cookie extraction outside `yt-dlp --cookies-from-browser`.
- **macOS:** Uses `~/Library/Application Support/...` (Firefox, Chrome, Chromium, Brave, Edge). Chromium cookie decryption relies on the macOS Keychain (may trigger a Keychain prompt).

### 5. Networking, Discovery & OS Permissions
- **Windows:**
  - Test SSDP multicast (`DialServer`) and mDNS (`ChromecastService`) through Windows Defender Firewall; add installer firewall rules if needed.
- **macOS:**
  - Add `NSLocalNetworkUsageDescription` and `NSBonjourServices` (`_googlecast._tcp`, `_ssdp._udp`) keys to `Info.plist` for macOS Sequoia+ local network permission prompts.

### 6. `libmpv` Rendering & Packaging
- **Windows:**
  - Verify `MpvVideoItem` OpenGL context sharing with Qt Quick (set `QSGRendererInterface::OpenGL` on startup if Qt defaults to Direct3D 11).
  - Package `mpv-2.dll` (or `libmpv-2.dll`) and its runtime dependencies with `windeployqt`.
- **macOS:**
  - Ensure Qt Quick uses the OpenGL backend instead of Metal for `QQuickFramebufferObject` (`MpvVideoItem`), or plan a Metal/render-layer migration.
  - Bundle `libmpv.dylib` and fix install names (`macdeployqt` + `install_name_tool`).

### 7. Native Compilation & Verification
The new Windows and macOS strategy files in `src/core/platform/` were authored on Linux and have **not yet been compiled on their native toolchains**:

- [ ] Build & test `SckdIn` + `tst_core_models` on **Windows** (MSVC or MinGW).
- [ ] Build & test `SckdIn` + `tst_core_models` on **macOS** (Apple Silicon & Intel, Clang).
- [ ] Verify `PowerInhibitor` keeps system/display awake on Windows and macOS during real playback.
- [ ] Verify `ResourceMonitor` CPU & RAM values are accurate on Windows and macOS.

### 8. Installers, App Icons & CI
- **Windows:** Add `.ico` icon, version resource (`.rc`), and installer (NSIS / Inno Setup / MSIX).
- **macOS:** Add `.icns` icon, `Info.plist`, code signing, notarization, and `.dmg` packaging.
- **CI:** Add GitHub Actions matrix jobs (`ubuntu-latest`, `windows-latest`, `macos-latest`) to catch compile regressions across all three platforms automatically.

---

## Architecture Reference

All OS-specific backends live under `src/core/platform/` and are selected at configure time in `CMakeLists.txt`:

- `platformenvironmentbackend.{h}` + `_{linux,win,mac}.cpp`
- `powerinhibitorbackend.{h}` + `_{linux,win,mac}.cpp`
- `resourcesamplerbackend.{h}` + `_{linux,win,mac}.cpp`
- `mediasessionbackend.{h}` + `_{linux,win,mac}.cpp`
