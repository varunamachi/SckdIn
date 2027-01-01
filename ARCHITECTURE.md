# SckdIn — System Architecture Document

This document describes the modular C++17 / Qt 6 / QML architecture of **SckdIn**, including its core services, media playback pipeline, Chromecast Audio subsystem, SQLite persistence layer, threading model, and packaging structure.

---

## 1. High-Level System Architecture

SckdIn is built on **Qt 6 (Core, Qml, Quick, Sql, Network, Widgets, optional DBus)** with **`libmpv`** as the unified audio/video playback backend and embedded **TagLib 2.0.2** (`third_party/taglib/`) for local audio tag/artwork extraction. It has **no dependency** on QtWebEngine/Chromium or QtMultimedia.

```mermaid
flowchart TD
    subgraph UI["Presentation Layer (Qt Quick / QML)"]
        Main["Main.qml\n(Services Sidebar + StackLayout + Shortcuts)"]
        PlayerBar["GlobalPlayerBar.qml\n(Unified 88px Bar + EQ + Cast + Resume)"]
        YTView["YouTube Views\n(SubscriptionsPane, PlayerView, StandbyView)"]
        AAView["AudioAddictView.qml"]
        LAView["LocalAudioView.qml"]
        HistView["GlobalHistoryView.qml"]
        Settings["SettingsView.qml & DebugView.qml"]
    end

    subgraph CORE["Core Services Layer (src/core/)"]
        Registry["ServiceRegistry\n(ServiceGroup, Enable/Disable & Modular Diagnostics)"]
        EQ["EqualizerController\n(10-Band EQ -> mpv/ffmpeg af)"]
        History["GlobalHistoryService\n(30-Day History & Back Stack)"]
        MPRIS["MprisService\n(Linux D-Bus Media Controls)"]
        Thumb["ThumbnailCache\n(Memory + Disk Image Cache)"]
        Cast["ChromecastService\n(mDNS + Cast v2 TLS/Protobuf)"]
        CastHttp["CastHttpServer\n(Async Range, Proxy & FFmpeg EQ)"]
        Log["SckdDebug Logger\n(Off/Error/Warn/Info/Debug/Trace)"]
        Spec["SpectrumMonitor\n(Linux PulseAudio/PipeWire + FFT)"]
    end

    subgraph SERVICES["Media Service Providers (src/services/)"]
        YT["PlayerController\n(YouTube + MpvVideoItem + DIAL + Lounge)"]
        AA["AudioAddictService\n(6 Radio Networks via libmpv)"]
        LA["LocalAudioService\n(TagLib + Queue/Playlists + Optimizer + libmpv)"]
        POD["PodcastService\n(RSS / Apple Podcasts + Progress + libmpv)"]
        IR["InternetRadioService\n(SomaFM Channels + Favourites + libmpv)"]
    end

    subgraph STORAGE["Persistence & External Tools"]
        DB["FollowedChannelsDb\n(SQLite WAL: Channels, AA, LocalAudio, EQ, History)"]
        MPV["libmpv + yt-dlp + ffmpeg"]
    end

    Main --> YTView & AAView & LAView & HistView & Settings & PlayerBar
    PlayerBar --> YT & AA & LA & EQ & Cast & History
    Cast --> CastHttp
    Cast --> YT & AA & LA
    MPRIS --> YT & AA & LA
    EQ --> YT & AA & LA & Cast
    YT & AA & LA & History & EQ --> DB
    YT & AA & LA --> MPV
    CastHttp --> MPV
```

---

## 2. Core Layer (`src/core/`)

| Module | Files | Responsibilities |
| :--- | :--- | :--- |
| **Service Framework** | `serviceinterface.h`, `serviceregistry.{h,cpp}` | Defines `ServiceInterface` with both service lifecycle metadata (`serviceId`, `displayName`, `enabled`) and a unified playback contract (`isPlaybackActive`, `playbackPosition`, `playbackDuration`, `mediaTitle`, `togglePlayback()`, `pausePlayback()`, `stopPlayback()`, `seekTo()`, `nextItem()`, `previousItem()`, `setPlaybackVolume()`, `setAudioFilter()`). `ServiceRegistry` manages `ServiceGroup` entries, tracks `activeService`, enforces mutual playback exclusion, and broadcasts `applyAudioFilter()` to all registered services. |
| **Typed Data Models** | `tracklistmodel.{h,cpp}`, `globalhistorymodel.{h,cpp}` | Strongly typed `QAbstractListModel` + `QSortFilterProxyModel` implementations backed by `QVector<TrackRecord>` / `QVector<HistoryRecord>`. Supports surgical O(1) `dataChanged` updates (progress, play stats, favourites, art) and incremental `beginMoveRows` / `beginInsertRows` / `beginRemoveRows` without resetting ListViews. |
| **Equalizer** | `equalizercontroller.{h,cpp}` | 10-band graphic equalizer + preamp persisted in SQLite (`eq_presets`). Generates `lavfi=[...]` filter strings applied live to all `libmpv` instances and forwarded to `CastHttpServer` for FFmpeg transcoding. |
| **Global History** | `globalhistoryservice.{h,cpp}` | Tracks last-played items across YouTube, AudioAddict, and Local Audio for 30 days (`global_play_history`), deduplicated by `(service_id, item_key)`. Maintains an in-memory session back-stack (`goBack()`, `canGoBack`) and exposes `itemProgress()` for the paused startup resume bar. |
| **Chromecast Client** | `chromecastservice.{h,cpp}` | Zero-dependency mDNS (`_googlecast._tcp.local`) discovery, hand-encoded Cast v2 length-prefixed protobuf over TLS (`8009`), heartbeat/status polling, YouTube `yt-dlp -g` stream resolution, auto-follow on track/channel/video change, and Local Audio progress sync. |
| **Cast HTTP Server** | `casthttpserver.{h,cpp}` | Standalone LAN `QTcpServer` serving `/media/<token>` (asynchronous `bytesWritten`-driven 64 KB chunked Range streaming), `/art/<token>`, `/proxy/<token>` (AudioAddict & YouTube upstream proxy), and server-side FFmpeg MP3 transcoding with `-af` EQ and `-ss` seeking. |
| **MPRIS2 Integration** | `mprisservice.{h,cpp}` | Optional `Qt6::DBus` service (`org.mpris.MediaPlayer2.SckdIn`) exposing Play/Pause/Next/Previous/Seek and metadata for YouTube, AudioAddict, and Local Audio. |
| **Power Inhibitor** | `powerinhibitor.{h,cpp}`, `platform/powerinhibitorbackend*.{h,cpp}` | Strategy-pattern sleep/screen-lock inhibitor with platform backends selected in CMake: XDG Desktop Portal (`org.freedesktop.portal.Inhibit`) on Linux/Flatpak, `SetThreadExecutionState` on Windows, and `IOPMAssertion` (IOKit) on macOS. Prevents suspend while any media plays and also prevents screen lock/idle while YouTube video plays. |
| **Resource Monitor** | `resourcemonitor.{h,cpp}`, `platform/resourcesamplerbackend*.{h,cpp}` | Optional, persisted per-process CPU/RAM/GPU monitor (sampled every 2s only when enabled) displayed on `GlobalPlayerBar`. Uses a `ResourceSamplerBackend` strategy selected in CMake: Linux (`/proc/self/{stat,status}`, DRM `gpu_busy_percent`), Windows (`GetProcessTimes`, `GetProcessMemoryInfo`, PDH 3D GPU Engine), and macOS (`getrusage`, `task_info`, IOKit `IOAccelerator`). |
| **Platform Environment** | `platform/platformenvironmentbackend*.{h,cpp}` | Strategy interface for OS-specific tool naming/download assets (`yt-dlp`, `yt-dlp.exe`, `yt-dlp_macos`), extra tool search dirs (`/opt/homebrew/bin`, WinGet links, `/app/bin`), Firefox/Chromium profile roots, and OpenGL scene-graph selection for `libmpv` (`Windows`/`macOS`). |
| **Media Session Backends** | `platform/mediasessionbackend*.{h,cpp}` | Strategy interface for OS-level media transport controls: Linux MPRIS2 shim (currently owned by `MprisService`), plus Windows SMTC and macOS `MPNowPlayingInfoCenter` placeholders selected via CMake. |
| **Thumbnail Cache** | `thumbnailcache.{h,cpp}` | Shared memory + disk-backed image cache used by AudioAddict and YouTube with manual cache invalidation. |

---

## 3. Media Services Layer (`src/services/`)

### 3.1 YouTube (`src/services/youtube/`)
- **`PlayerController`** (split into 3 focused translation units + shared helper header):
  - `playercontroller.cpp`: Playback coordination, DIAL/Lounge event handling, DB path/Test Mode management, selective JSON export/import orchestration, favourites/watch history, and chapter parsing.
  - `playercontroller_ytdlp.cpp`: `yt-dlp` binary resolution, version checks, GitHub release auto-download, external browser cookie polling/import, and Firefox/Chrome history + bookmark scanning.
  - `playercontroller_channels.cpp`: Followed channels CRUD, tagging, drag reordering, RSS-backed Latest & High Volume fetching (rate-limited with generation guards and retry), channel/video search, and channel thumbnail fetching.
  - `playercontroller_helpers.h`: Shared pure formatting/JSON extraction helpers and pseudo-channel IDs.
- **`MpvVideoItem`** (`mpvvideoitem.{h,cpp}`): `QQuickFramebufferObject` OpenGL renderer hosting `libmpv` + `yt-dlp` hooks (`pause=yes` on init, format/quality probing, captions, chapters, speed).
- **`DialServer`** (`dialserver.{h,cpp}`): Native `QUdpSocket` SSDP multicast (`239.255.255.250:1900`) and `QTcpServer` DIAL REST server.
- **`LoungeService`** (`loungeservice.{h,cpp}`): YouTube Leanback BrowserChannel client with automatic `screen_id` regeneration on repeated 401/403 secret errors.

### 3.2 AudioAddict (`src/services/audioaddict/`)
- **`AudioAddictService`** (`audioaddictservice.{h,cpp}`): Native REST API client and `libmpv` audio player supporting all 6 AudioAddict networks (`DI.FM`, `Classical Radio`, `RadioTunes`, `ROCKRADIO.COM`, `JazzRadio`, `Zen Radio`), listen-key auth, followed/liked pseudo categories, track progress polling, and disk-cached channel thumbnails.

### 3.3 Local Audio (`src/services/localaudio/`)
- **`LocalAudioService`** (split into 3 focused translation units):
  - `localaudioservice.cpp`: Lifecycle, persisted UI selection, background FIFO directory scanning (`QThread`), rate-limited online album art fetching (iTunes + MusicBrainz / Cover Art Archive), artist/album/track filtering & sorting, progress persistence, and `libmpv` playback (`pause=yes` on init).
  - `localaudioservice_metadata.cpp`: Embedded **TagLib 2.0.2** tag & cover art extraction, path metadata guessing, `primary_artist` normalization, SHA-256 hashing, bad-tag `Needs Cleanup` detection, and background **Optimize Database** workflow.
  - `localaudioservice_queue.cpp`: Named playlists (including non-deletable `"Favourites"`), persistent play queue, non-repeating cycle Shuffle, Repeat (`off`/`all`/`one`), and artist/album/track favourites.

---

## 4. Persistence Layer (`FollowedChannelsDb`)

`FollowedChannelsDb` (`src/services/youtube/followedchannelsdb.h`) is split across 3 implementation units:
- `followedchannelsdb.cpp`: Connection management, SQLite WAL + schema migrations, YouTube channels/tags/favourites/progress/history, AudioAddict (`aa_*`), and EQ presets (`eq_presets`).
- `followedchannelsdb_localaudio.cpp`: `local_audio_tracks` (with preserved `play_count`, `last_played_at`, `last_position_secs` across rescans), `local_audio_playlists`, `local_audio_playlist_items`, `local_audio_play_queue`, `local_audio_favorites`, and `global_play_history`.
- `followedchannelsdb_json.cpp`: Selective JSON v3 `exportToJson()` and `importFromJson()` (verifying Local Audio track existence on disk during import).

---

## 5. Chromecast Audio + Live EQ Data Flow

```mermaid
sequenceDiagram
    autonumber
    participant UI as GlobalPlayerBar (QML)
    participant Cast as ChromecastService
    participant HTTP as CastHttpServer
    participant FF as FFmpeg (optional EQ)
    participant CC as Chromecast Audio (:8009)

    UI->>Cast: connectAndCastCurrent(host, 8009)
    Cast->>CC: TLS + Cast v2 CONNECT / LAUNCH (CC1AD845)
    Cast->>HTTP: setLocalMedia / setProxyUpstream(token, src)
    Cast->>CC: LOAD (contentId=http://IP:port/media|proxy/token?ss=pos)
    CC->>HTTP: GET /media/<token>?ss=pos (or /proxy/<token>)
    alt Equalizer Enabled & ffmpeg available
        HTTP->>FF: ffmpeg -ss pos -i src -af <eq> -c:a libmp3lame -f mp3 pipe:1
        FF-->>HTTP: MP3 stream chunks
        HTTP-->>CC: 200 OK (audio/mpeg, Accept-Ranges: none)
    else Equalizer Flat / Bypass
        HTTP-->>CC: 200/206 Async Chunked Range / Upstream Proxy
    end
    loop Every 1s while connected
        Cast->>CC: GET_STATUS
        CC-->>Cast: MEDIA_STATUS (playerState, currentTime, duration)
        Cast->>UI: playbackStateChanged() (+ sync LocalAudio progress)
    end
```

---

## 6. Threading & Concurrency Model

| Context | Mechanism | Responsibilities |
| :--- | :--- | :--- |
| **Qt Main Thread** | `QApplication::exec()` | QML rendering, `QNetworkAccessManager` async I/O, `CastHttpServer` async chunked socket pumping (`bytesWritten`), Cast v2 TLS framing, SQLite writes. |
| **libmpv Internal Threads** | `mpv_set_wakeup_callback` → `Qt::QueuedConnection` | Audio/video decoding and rendering; property/EOF events are marshalled safely onto the Qt main thread. |
| **Local Audio Scan Thread** | `QThread::create` (FIFO queue) | Recursive directory walk, TagLib tag/art extraction, SHA-256 hashing; emits throttled progress and delivers results back via `QMetaObject::invokeMethod`. |
| **DB Optimize Thread** | `QThread::create` | Filesystem existence checks, SHA-256 duplicate grouping, `primary_artist` & bad-tag analysis; DB writes happen back on the main thread inside transactions. |
| **Subprocesses** | `QProcess` (with `finished` + `errorOccurred`) | `yt-dlp` (stream resolution, search, cookie extraction, version check) and `ffmpeg` (live EQ transcoding for Chromecast). |

---

## 7. Directory Structure & File Map

```text
sckdin/
├── CMakeLists.txt
├── README.md
├── REQUIREMENTS.md
├── ARCHITECTURE.md
├── packaging/
│   ├── flatpak/                     # Flatpak manifest, desktop, metainfo, SVG icon, build script
│   └── appimage/                    # AppRun, build-appimage.sh, README.md
├── third_party/
│   └── taglib/                      # Embedded TagLib 2.0.2 (static build)
├── assets/                          # Service SVG logos
├── src/
│   ├── main.cpp                     # Entry point, CLI flags, service wiring, QML context setup
│   ├── core/
│   │   ├── apppaths.h               # Flatpak-aware device.json path & system font constant
│   │   ├── serviceinterface.h
│   │   ├── serviceregistry.{h,cpp}
│   │   ├── tracklistmodel.{h,cpp}
│   │   ├── globalhistorymodel.{h,cpp}
│   │   ├── equalizercontroller.{h,cpp}
│   │   ├── globalhistoryservice.{h,cpp}
│   │   ├── chromecastservice.{h,cpp}
│   │   ├── casthttpserver.{h,cpp}
│   │   ├── mprisservice.{h,cpp}
│   │   ├── powerinhibitor.{h,cpp}
│   │   ├── resourcemonitor.{h,cpp}
│   │   └── thumbnailcache.{h,cpp}
├── tests/                           # QtTest C++ unit tests + QtQuickTest headless QML UI tests
│   ├── CMakeLists.txt
│   ├── mockmediaservice.h           # ServiceInterface mock for registry & playback tests
│   ├── tst_core_models.cpp
│   ├── tst_service_framework.cpp
│   ├── tst_database.cpp
│   ├── tst_cast_http_server.cpp
│   ├── tst_qml_ui.cpp
│   └── qml/tst_GlobalHistoryView.qml
│   └── services/
│       ├── youtube/
│       │   ├── playercontroller.h
│       │   ├── playercontroller_helpers.h
│       │   ├── playercontroller.cpp
│       │   ├── playercontroller_ytdlp.cpp
│       │   ├── playercontroller_channels.cpp
│       │   ├── followedchannelsdb.h
│       │   ├── followedchannelsdb.cpp
│       │   ├── followedchannelsdb_json.cpp
│       │   ├── followedchannelsdb_localaudio.cpp
│       │   ├── mpvvideoitem.{h,cpp}
│       │   ├── dialserver.{h,cpp}
│       │   └── loungeservice.{h,cpp}
│       ├── audioaddict/
│       │   └── audioaddictservice.{h,cpp}
│       └── localaudio/
│           ├── localaudioservice.h
│           ├── localaudioservice.cpp
│           ├── localaudioservice_metadata.cpp
│           └── localaudioservice_queue.cpp
└── qml/
    ├── Main.qml                     # Root window, Services Sidebar, Global Back, StackLayout
    ├── GlobalPlayerBar.qml          # Unified 88px player bar (Resume, LocalAudio, AA, YouTube, EQ, Cast)
    ├── GlobalHistoryView.qml        # 30-day deduplicated Recently Played view
    ├── SettingsView.qml             # General, Services, YouTube, AudioAddict, Local Audio settings
    ├── DebugView.qml                # Diagnostics & live logs
    └── services/
        ├── youtube/                 # SubscriptionsPane, PlayerView, StandbyView, dialogs
        ├── audioaddict/             # AudioAddictView
        └── localaudio/              # LocalAudioView
```

---

## Automated Testing & Local Automation RPC

- **Headless QML Tests (`tests/qml/` & `tst_qml_ui`)**: Uses `QtQuickTest` with `QT_QPA_PLATFORM=offscreen` to verify views (`GlobalHistoryView`, `LocalAudioView`, `GlobalPlayerBar`, `DebugView`, `StandbyView`, `PodcastsView`, `InternetRadioView`, `SettingsView`) without launching the full desktop window.
- **In-App Self-Test (`ServiceRegistry::runSelfTest()`)**: Runs runtime checks (app data writability, registered plugins, diagnostics, build/logging mode, `HAVE_LIBMPV`, optional external tools) from **Settings → Debug & Diagnostics**.
- **Automation RPC Server (`src/core/automationserver.{h,cpp}`)**: Zero-dependency loopback-only (`127.0.0.1`) JSON-lines TCP server activated strictly when launched with `--enable-automation` (optional `--automation-port <port>`, default `9876`). Supports `ping`, `listObjects`, `exists`, `getProperty`, `setProperty`, `click`, `inputText`, `invokeMethod`, `screenshot`, and `quit` targeting QML items by `objectName`. Driven by the Python client and smoke test under `tests/e2e/` (`sckdin_driver.py`, `test_smoke.py`).
