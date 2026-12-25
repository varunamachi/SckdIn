# SckdIn: System Architecture Document

This document provides a comprehensive technical overview of the **SckdIn** Qt/QML YouTube Cast Player. It details the system architecture, core components, protocol implementations, communication flows, threading model, and security policies.

---

## 1. High-Level System Architecture

> **Update**: SckdIn no longer depends on **QtWebEngine** / Chromium or **QtMultimedia** (`QMediaPlayer`). All audio and video playback (YouTube via `MpvVideoItem`, AudioAddict audio-only, and **Local Audio** `src/services/localaudio/` audio-only with embedded **TagLib 2.0.2** in `third_party/taglib/` for tags/cover art plus iTunes + MusicBrainz/Cover Art Archive fallback) uses **`libmpv`** (with `yt-dlp` for YouTube). A shared **`EqualizerController`** (`src/core/equalizercontroller.h`/`.cpp`) provides a persisted 10-band graphic equalizer (`eq_presets` SQLite table) applied live across all services from `GlobalPlayerBar`. Native **Chromecast Audio** output (`src/core/chromecastservice.h`/`.cpp`) provides zero-dependency mDNS discovery (`_googlecast._tcp.local`), hand-encoded Cast v2 protobuf over TLS (`8009`), and an embedded LAN HTTP Range server for streaming Local Audio files and AudioAddict streams from `GlobalPlayerBar`. YouTube sign-in uses the system default browser with automatic cookie polling or Netscape `cookies.txt` import (`youtube_cookies.txt` in `AppDataLocation`). SckdIn organizes services via `ServiceGroup` entries in `ServiceRegistry` (`src/core/serviceregistry.h` / `.cpp`): **YouTube** (`youtube`, including `yt-dlp`-backed video search and High Volume pseudo channel), **AudioAddict** (exporting each station as an individually toggleable service), and **Local Audio** (`localaudio`, Artist → Album → Tracks browser with unified artist/album/track/genre search, named playlists `local_audio_playlists`/`local_audio_playlist_items`, persisted `local_audio_play_queue` with shuffle/repeat, artist/album/track `local_audio_favorites`, indexed `local_audio_tracks` with SQLite WAL mode, single-transaction batch updates, deduplicated background FIFO directory scanner with live progress, `primary_artist` normalization, and background **Optimize Database** with SHA-256 duplicate hashing, broken-track pruning, bad-tag `Needs Cleanup` review/fixes, missing art backfill, and WAL checkpoint/VACUUM). Favourites live at the service level inside YouTube, AudioAddict, and Local Audio. Selective JSON export/import dialogs let users pick which sections to export or import (disabling sections absent from the chosen JSON file); Local Audio exports directories, playlists, favourites, and queue rather than track metadata and verifies file existence on disk on import. The app also provides a unified `GlobalPlayerBar` (`qml/GlobalPlayerBar.qml`), dedicated AudioAddict SQLite tables, disk-backed `ThumbnailCache`, an optional Linux **MPRIS2** D-Bus service (`src/core/mprisservice.h` / `.cpp`, `org.mpris.MediaPlayer2.SckdIn`, covering YouTube, AudioAddict, and Local Audio), `LoungeService` automatic `screen_id` regeneration on repeated 401/403 secret errors, updated Flatpak packaging (`packaging/flatpak/`, `libmpv` + `yt-dlp` + Avahi D-Bus hint), and **AppImage** support (`packaging/appimage/`).

`linyt` allows mobile devices (Android and iOS running the official YouTube app) to discover and cast YouTube videos to a desktop or embedded Linux host using two interoperable protocols:
1. **DIAL (Discovery and Launch)**: Local network discovery via SSDP (UDP 1900) and REST API (TCP 8080).
2. **YouTube Lounge (Cobalt/Leanback)**: Cloud-mediated long-polling command channel (`https://www.youtube.com/api/lounge/...`) for remote playback control and "Link with TV Code" pairing.

```mermaid
flowchart TD
    subgraph SENDER["Mobile Sender (YouTube App)"]
        PhoneApp["YouTube App (Android / iOS)"]
    end

    subgraph NETWORK["Local Network / Cloud"]
        SSDP_MCAST["SSDP Multicast (239.255.255.250:1900)"]
        LOCAL_HTTP["Local HTTP Server (:8080)"]
        YT_CLOUD["YouTube Lounge Cloud API (/api/lounge)"]
    end

    subgraph LINYT["linyt Cast Receiver"]
        subgraph PROTOCOLS["Protocol Layer"]
            DialEngine["DialServer (dial_server.py)\n- SSDP Listener & Announcer\n- DIAL REST Service\n- player.html Host"]
            LoungeEngine["LoungeService (lounge_service.py)\n- Screen ID & TV Code Manager\n- Lounge Token Acquisition\n- BrowserChannel Long-Poller"]
        end

        subgraph CONTROLLER["Application & Controller Layer"]
            Controller["PlayerController (player_controller.py)\n- QObject State & Properties\n- Signal Dispatcher\n- Activity Logger"]
        end

        subgraph UI["Presentation Layer (Qt6 / QML)"]
            MainQml["Main.qml (StackView Coordinator)"]
            Standby["StandbyView.qml\n- TV Code Display\n- Selectable Log Console"]
            Player["PlayerView.qml\n- WebEngineView\n- Custom OSD Overlay"]
            WebPlayer["web/player.html\n- YouTube IFrame API"]
        end

        subgraph INTERCEPTOR["Security & Header Interceptor"]
            Interceptor["YouTubeHeaderInterceptor\n- Referer & Origin Injection"]
        end
    end

    PhoneApp -->|1. M-SEARCH| SSDP_MCAST
    SSDP_MCAST -->|2. Multicast RX| DialEngine
    DialEngine -->|3. Unicast 200 OK| PhoneApp
    PhoneApp -->|4. GET /dd.xml & POST /apps/YouTube| LOCAL_HTTP
    LOCAL_HTTP --> DialEngine
    DialEngine -->|Pass params| Controller

    PhoneApp <-->|Pairing Code / Cloud Commands| YT_CLOUD
    YT_CLOUD <-->|BrowserChannel /bc/bind| LoungeEngine
    LoungeEngine -->|setPlaylist / play / pause / seek| Controller

    Controller -->|State Bindings| MainQml
    MainQml --> Standby
    MainQml --> Player
    Player -->|Loads /player.html| WebPlayer
    WebPlayer -->|Stream Requests| Interceptor
    Interceptor -->|Injected Headers| YT_CLOUD
```

---

## 2. Layered Architecture

The application is structured into four distinct layers:

### 2.1 Presentation Layer (`qml/`, `web/`)
- **[Main.qml](file:///data/projects/linyt/qml/Main.qml)**: Top-level `ApplicationWindow`. Acts as the view state coordinator using a `StackView` that cross-fades between `StandbyView` and `PlayerView` based on `playerController.isCasting`. Manages fullscreen toggles (`F11`), spacebar play/pause, and escape-to-stop.
- **[StandbyView.qml](file:///data/projects/linyt/qml/StandbyView.qml)**: Displayed when no media is playing. Shows:
  - Friendly device name and network endpoints (IP, DIAL port).
  - 12-digit "Link with TV Code" formatted with spaced triplets (`XXX XXX XXX XXX`).
  - "Test Video" trigger for playback validation.
  - Interactive activity log console built with a `ScrollView` and `TextArea` (`selectByMouse: true`, `readOnly: true`) and a one-click **"📋 Copy All"** button.
- **[PlayerView.qml](file:///data/projects/linyt/qml/PlayerView.qml)**: Active video player screen.
  - Hosts a `WebEngineView` loading `playerController.playerUrl` (`http://127.0.0.1:<port>/player.html`).
  - Intercepts JavaScript console messages (`YT_TICK`, `YT_EVENT:STATE`, `YT_EVENT:READY`, `YT_EVENT:ERROR`) to synchronize time, duration, and buffering state with Python.
  - Renders an auto-hiding On-Screen Display (OSD) overlay with a progress seek bar, playback controls, and elapsed/total time labels.
- **[web/player.html](file:///data/projects/linyt/web/player.html)**:
  - Self-contained web document hosting the official YouTube IFrame Player API.
  - Embedded via `https://www.youtube-nocookie.com`.
  - Configured with strict referrer policy `<meta name="referrer" content="strict-origin-when-cross-origin">`.

### 2.2 Controller & Coordination Layer (`player_controller.py`)
- **[PlayerController](file:///data/projects/linyt/player_controller.py)**: Central `QObject` subclass registered into the QML engine context as `playerController`.
  - **Properties**: Exposes reactive properties: `deviceName`, `localIp`, `dialPort`, `playerUrl`, `pairingCode`, `isCasting`, `isPlaying`, `currentTime`, `duration`, `videoId`, `statusMessage`, and `fullLogsText`.
  - **Slots & Invocables**: `play()`, `pause()`, `togglePlay()`, `seek(seconds)`, `loadVideo(id, time)`, `stopCast()`, `copyLogsToClipboard()`, `playTestVideo()`.
  - **Signal Coordination**: Receives callbacks from `DialServer` and `LoungeService` and dispatches Qt signals to update QML UI state across threads using safe Qt event posting.
  - **Activity Log Buffer**: Maintains a thread-safe ring buffer of recent activity messages and exposes it both as an array and as newline-delimited text.

### 2.3 Protocol Services Layer (`dial_server.py`, `lounge_service.py`)
- **[DialServer](file:///data/projects/linyt/dial_server.py)**:
  - **SSDP Subsystem**: Listens on multicast `239.255.255.250:1900` across all host network interfaces. Matches M-SEARCH queries for `urn:dial-multiscreen-org:device:dial:1`, `urn:dial-multiscreen-org:service:dial:1`, and `ssdp:all`. Periodically broadcasts `ssdp:alive` announcements and sends `ssdp:byebye` on shutdown.
  - **HTTP Server**: An instance of `ThreadedHTTPServer` serving:
    - `/dd.xml`: UPnP Device Description XML including the required `Application-URL` header.
    - `/apps/YouTube`: DIAL REST endpoint returning application state, device ID, Screen ID, and `<theme>cl</theme>`.
    - `/apps/YouTube/run`: Stop hook.
    - `/player.html`: Local HTTP distribution of the web player.
- **[LoungeService](file:///data/projects/linyt/lounge_service.py)**:
  - Manages the YouTube Lounge / Leanback protocol.
  - Obtains genuine YouTube Screen IDs via `/pairing/generate_screen_id`.
  - Generates 12-digit permanent pairing codes via `/pairing/get_pairing_code`.
  - Fetches permanent Lounge ID tokens via `/pairing/get_lounge_token_batch`.
  - Establishes persistent sessions with YouTube's Google BrowserChannel (`/bc/bind`).
  - Decodes length-prefixed chunk payloads and streams real-time remote commands (`setPlaylist`, `play`, `pause`, `seekTo`, `stop`).

### 2.4 Interception & Network Layer (`main.py`)
- **[YouTubeHeaderInterceptor](file:///data/projects/linyt/main.py)**:
  - Subclasses `QWebEngineUrlRequestInterceptor` attached to `QWebEngineProfile.defaultProfile()`.
  - Dynamically injects `Referer: http://127.0.0.1:<dialPort>/` and `Origin: http://127.0.0.1:<dialPort>` on outgoing HTTP(S) frame requests matching `youtube.com` and `youtube-nocookie.com` (while bypassing `googlevideo.com` media streams so video chunks preserve native CDN CORS headers).
  - Bypasses YouTube IFrame Player Error 153 and embedding domain restrictions.

---

## 3. Communication Protocols & Data Flows

### 3.1 Device Discovery Flow (SSDP & DIAL)

```mermaid
sequenceDiagram
    autonumber
    actor User as Mobile Phone (YouTube App)
    participant SSDP as UDP 1900 (Multicast)
    participant DIAL as DialServer (TCP 8080)
    participant Controller as PlayerController

    User->>SSDP: M-SEARCH * (ST: urn:dial-multiscreen-org:device:dial:1)
    SSDP->>DIAL: Multicast packet received
    DIAL->>User: Unicast 200 OK (ST, USN, LOCATION: http://IP:8080/dd.xml)
    User->>DIAL: GET /dd.xml
    DIAL-->>User: 200 OK (Device Description XML, Application-URL header)
    User->>DIAL: GET /apps/YouTube
    DIAL-->>User: 200 OK (State: running, screenId, theme: cl)
    User->>DIAL: POST /apps/YouTube (pairingCode=..., v=..., t=...)
    DIAL->>Controller: on_dial_cast_request(params)
    DIAL-->>User: 201 Created (Location: /apps/YouTube/run)
```

### 3.2 YouTube Lounge Session & Event Streaming Flow

```mermaid
sequenceDiagram
    autonumber
    participant Lounge as LoungeService
    participant YT as YouTube Cloud API
    participant Controller as PlayerController
    participant Web as PlayerView (WebEngine)

    Note over Lounge,YT: Sequential Startup Initialization
    Lounge->>YT: POST /pairing/generate_screen_id (empty body)
    YT-->>Lounge: 200 OK (Screen ID: vhpa8...)
    Lounge->>YT: POST /pairing/get_pairing_code (access_type=permanent)
    YT-->>Lounge: 200 OK (Pairing Code: 759 450 883 517)
    Lounge->>YT: POST /pairing/get_lounge_token_batch (screen_ids=vhpa8...)
    YT-->>Lounge: 200 OK (loungeToken: AELpD4...)

    Note over Lounge,YT: BrowserChannel Bind & Event Listening
    Lounge->>YT: POST /bc/bind?RID=1&loungeIdToken=AELpD4...
    YT-->>Lounge: 200 OK Chunked: [0,["c", SID]] [1,["S", gsessionid]]
    Lounge->>Lounge: Parse chunks -> Capture SID & gsessionid

    loop Long Poll Loop
        Lounge->>YT: GET /bc/bind?RID=rpc&SID=...&gsessionid=...&AID=...
        Note over YT: Phone sends command (or long-poll timeout)
        YT-->>Lounge: Chunked Event: [seq, ["setPlaylist", {"videoId": "..."}]]
        Lounge->>Controller: on_lounge_video(videoId, startTime)
        Controller->>Web: webView.runJavaScript("loadVideo(...)")
    end
```

---

## 4. Threading & Concurrency Model

Because `linyt` involves multiple long-running network loops and a responsive graphical user interface, execution is distributed across specialized threads:

| Thread Name | Owner | Mechanism | Responsibilities |
| :--- | :--- | :--- | :--- |
| **Main Thread** | Qt Runtime | `QApplication.exec()` | Drives the Qt event loop, QML scene graph rendering, user interaction, and WebEngine Chromium message pump. |
| **DIAL-SSDP-Listener** | `DialServer` | Daemon Python Thread | Binds UDP 1900 multicast socket; processes incoming `M-SEARCH` requests and sends unicast 200 OK replies. |
| **DIAL-Announce** | `DialServer` | Daemon Python Thread | Periodically broadcasts `ssdp:alive` notifications across the local network. |
| **ThreadedHTTPServer** | `DialServer` | `socketserver.ThreadingMixIn` | Spawns a lightweight thread per incoming HTTP connection for `/dd.xml`, `/apps/YouTube`, and `/player.html`. |
| **Lounge-Init** | `LoungeService` | Daemon Python Thread | Performs sequential startup network calls (Screen ID $\rightarrow$ Pairing Code $\rightarrow$ Lounge Token). |
| **Lounge-Channel** | `LoungeService` | Daemon Python Thread | Maintains the persistent Google BrowserChannel HTTP connection (`/bc/bind`), parsing chunked events and dispatching playback commands. |

> [!NOTE]
> All inter-thread communication between network threads and the Qt UI is bridged safely through `PlayerController`'s Qt signals, ensuring thread safety with Qt's event queue.

---

## 5. Security & Browser Policy Enforcement

1. **Origin & Referrer Spoofing**:
   - YouTube strictly prevents playback of certain media when the requesting HTTP Referer or Origin is `null`, `file://`, or an unapproved domain.
   - `linyt` serves `player.html` locally via HTTP and installs `YouTubeHeaderInterceptor` to inject trusted `Referer` and `Origin` headers into all outbound sub-requests.
2. **Chromium Engine Flags**:
   - Configured via `QTWEBENGINE_CHROMIUM_FLAGS`:
     - `--no-sandbox`: Ensures compatibility with containerized, sandboxed, or embedded Linux environments.
     - `--autoplay-policy=no-user-gesture-required`: Permits programmatic video initiation upon cast command without requiring a manual mouse click on the video canvas.
3. **CORS Support**:
   - `DialRequestHandler` supplies standard permissive CORS headers (`Access-Control-Allow-Origin: *`, `Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS`) to support DIAL clients using browser-based or webview-based sender apps.

---

## 6. Directory Structure & File Map

```
/data/projects/linyt/
├── main.py                    # Python entry point, CLI arguments, Interceptor, Qt startup
├── dial_server.py             # Python SSDP discovery listener/announcer & DIAL HTTP REST server
├── lounge_service.py          # Python YouTube Lounge protocol, BrowserChannel parser, and event listener
├── player_controller.py       # Python QObject controller, state properties, slots, and logging
├── src/                       # Native C++/Qt6 backend port (built via CMakeLists.txt)
│   ├── main.cpp               # C++ entry point, CLI parser, device.json persistence, QML engine
│   ├── dialserver.{h,cpp}     # Native QUdpSocket SSDP & QTcpServer DIAL HTTP server
│   ├── followedchannelsdb.{h,cpp} # Local Qt SQLite DB for followed channels, order, and tags
│   ├── loungeservice.{h,cpp}  # Native QNetworkAccessManager BrowserChannel streamer & state reporter
│   └── playercontroller.{h,cpp} # Native QObject bridge, chapter metadata fetcher, & cookie tracker
├── CMakeLists.txt             # CMake build definition for the C++/Qt6 `linyt` executable
├── run.sh                     # Launch script
├── ARCHITECTURE.md            # System architecture specification (this document)
├── TROUBLESHOOTING.md         # Troubleshooting, debugging, and remediation guide
├── README.md                  # Project overview and user instructions
├── requirements.txt           # Python dependencies (PySide6)
├── qml/                       # Qt Quick / QML User Interface files
│   ├── Main.qml               # Root ApplicationWindow and StackView coordinator
│   ├── StandbyView.qml        # Standby screen, TV pairing code display, and selectable logs
│   └── PlayerView.qml         # WebEngineView wrapper and custom OSD controls
└── web/                       # Web player assets
    └── player.html            # HTML5 YouTube IFrame Player API integration
```

---

## 7. Persistent Identity, Sender State & Video Chapter Metadata

- **Persistent Device Identity (`~/.config/linyt/device.json`)**: `main.py` loads or initializes `device_uuid` and `screen_id` (fetching from `/pairing/generate_screen_id` before starting `DialServer`) so SSDP/DIAL and `LoungeService` advertise the exact same stable screen identity from startup and across restarts.
- **Mobile Sender Connection & Last Video Tracking**: `PlayerController` exposes `senderConnected`, `senderName`, and `lastVideoId` properties (updated via Qt `QueuedConnection` trampolines from DIAL POST and Lounge `remoteConnected`/`remoteDisconnected`/`loungeStatus` events) so `StandbyView.qml` displays a live connection banner and auto-populates the `Test Video` input field, while `PlayerView.qml` shows a cast-start toast and dynamic sender badge.
- **Video Chapters & Title Metadata**: On video load, `PlayerController._fetch_video_metadata` queries the YouTube watch page in a daemon thread to extract `ytInitialPlayerResponse` (real video title and description) and `ytInitialData` (`chapterRenderer` / `macroMarkersListItemRenderer` entries, with description timestamp fallback), exposing `chapters` (`[{title, startTime, timeLabel}]`) to `PlayerView.qml` for seeker segment dividers, hover/scrub tooltips, and a clickable chapter drawer.
- **Quality Selection, Captions, Click Playback & Fullscreen**: `PlayerController` exposes `selectedQuality` (default `"auto"`), `currentQuality`, `availableQualities`, `selectedCaption` (default `"off"`), and `availableCaptions` synced with `web/player.html` (`setPlaybackQualityRange` / `setPlaybackQuality`, `captions` module `tracklist` / `track` / `unloadModule`). `PlayerView.qml` provides quality and captions drawers, single-click play/pause on the video canvas, double-click fullscreen, and a dedicated fullscreen toggle button wired to `Main.qml` (`F11` / `F` / `Esc`).
- **Progress, Account Watch History & Subscriptions Tab**:
  - *Lounge State Sync & Disconnect on Close*: `LoungeService.reportState()` posts `onStateChange` (`currentTime`, `duration`, `state`, `videoId`) to `/bc/bind` on play, pause, seek, and every 5 seconds during playback; `LoungeService::stop()` / `LoungeService.stop()` posts `TYPE=terminate` synchronously on shutdown to disconnect the mobile app immediately.
  - *YouTube Account Sign-In & 3-Pane Subscriptions View*: `Main.qml` creates a disk-backed `WebEngineProfilePrototype` (`~/.local/share/linyt/webprofile`) attached to `PlayerController` for `QWebEngineCookieStore` monitoring (`isSignedIn`) and authenticated fetching of subscribed channels (`/feed/channels`), channel upload timestamps (`/feeds/videos.xml`), and channel videos (`/<channel>/videos`). When signed in, `Main.qml` renders a 3-pane layout (`SubscriptionsPane.qml` channels + channel videos on the left, `PlayerView.qml` or `StandbyView.qml` cast info on the right), with scrollbars, refresh controls, duration badges, upload dates, channel sorting by latest upload, and account watched-progress indicators (`percentWatched`).
- **Followed Channels Local SQLite Database (`src/followedchannelsdb.{h,cpp}`)**:
  - Uses Qt's `QSQLITE` driver (`Qt6::Sql`) persisting to `~/.local/share/SckdIn/followed_channels.db` with five tables: `followed_channels` (`id`, `title`, `url`, `avatar`, `subscribers`, `sort_order`, `last_published_secs`, `last_published_label`, `added_at`, `exclude_from_latest`), `channel_tags` (`channel_id`, `tag` with `ON DELETE CASCADE`), `favorite_videos` (`video_id`, `title`, `channel_id`, `channel_title`, `thumbnail`, `duration`, `published`, `added_at`), `video_progress` (`video_id`, `current_time`, `duration`, `percent_watched`, `updated_at`, pruned to the 1000 most recently updated videos), and `app_config` (`key`, `value` storing all app & service settings so `~/.config/SckdIn/device.json` is kept strictly for `db_path`).
  - **One-Way Account Merge**: When signed in, account subscriptions fetched from `/feed/channels` are merged into the local DB via `mergeAccountSubscriptions()` (adds new channels and updates metadata, never removes channels unsubscribed on YouTube, and never syncs local followed channels back to YouTube). Signing out clears cookies while preserving local followed channels.
  - **Pseudo Channels ("Latest from Followed" & "Favourites")**: Pinned at the top of the left sidebar (`__all_followed_latest__` and `__favorite_videos__`). "Latest from Followed" aggregates YouTube Atom RSS feeds (`/feeds/videos.xml?channel_id=...`) across followed channels matching the active tag filter (skipping channels with `exclude_from_latest = 1`) using `QXmlStreamReader` and sorts descending by `publishedSecs`. "Favourites" displays saved videos from `favorite_videos` with add/remove toggles in both the player bar and video list/context menu. Default tag filter is `"All"`.
  - **Reordering, Tagging & Search**: `PlayerController` exposes `followedChannels`, `followedChannelCount`, `allTags`, `selectedTag`, `channelSearchResults`, and slots for reordering (`moveFollowedChannel`, `moveFollowedChannelToFilteredIndex`, `moveFollowedChannelByOffset`), tagging (`addChannelTag`, `removeChannelTag`, `setChannelTags`), excluding from Latest (`setChannelExcludeFromLatest`), filtering (`setSelectedTag`), and searching/adding channels (`searchChannels`, `followChannel`, `followChannelWithTags`, `unfollowChannel`). `qml/SubscriptionsPane.qml` uses drag-handle (`⋮⋮`) reordering with edge auto-scrolling, and `qml/AddChannelDialog.qml` / `qml/TagChannelDialog.qml` ("Edit Channel") provide the dialogs.
  - **Configurable DB Path, JSON Export/Import & Channel Pagination**: The SQLite path is configurable (`db_path` in `~/.config/SckdIn/device.json`) with optional file move via `SettingsDialog.qml` (`changeDatabasePath`). Full backup/restore of followed channels, sort order, tags, exclude flags, and favourite videos is supported via `exportConfigJson()` / `importConfigJson()`. Single-channel video lists extract YouTube's `continuationCommand` token and fetch additional pages from `/youtubei/v1/browse` when clicking **`More`** / **`Load more videos...`**.
  - **Flatpak Packaging (`packaging/flatpak/`)**: Self-contained packaging directory containing `in.amachi.SckdIn.yml`, `in.amachi.SckdIn.desktop`, `in.amachi.SckdIn.metainfo.xml`, `in.amachi.SckdIn.svg`, `build-flatpak.sh`, and `README.md`.
  - **Progress Sync**: Video playback continues to share the disk-backed `WebEngineProfile` cookies and report Lounge playback state (`reportLoungeState`) so watch progress syncs to the signed-in YouTube account.
- **Service Abstraction Framework (`src/core/`)**:
  - `src/core/serviceinterface.h`: Abstract `ServiceInterface` base class defining common metadata (`serviceId`, `displayName`, `description`, `iconUrl`), lifecycle state (`enabled`), status/error reporting, structured `diagnostics()`, `logMessage()`, and mutual-exclusion playback hooks (`pausePlayback()` / `playbackStarted()`).
  - `src/core/serviceregistry.{h,cpp}`: Manages registered `ServiceInterface` instances, persists `enabled_services` in `~/.config/SckdIn/device.json`, enforces single-active-service playback (pausing all other services whenever one emits `playbackStarted()`), aggregates logs across all services into `fullLogsText`, and exposes `serviceRegistry` to QML.
  - `src/core/thumbnailcache.{h,cpp}`: Shared thread-safe in-memory `QQuickAsyncImageProvider` (`image://thumbcache/<encodedUrl>`, 64 MB `QCache<QString, QImage>`) so both YouTube and DI.FM serve already-seen thumbnails from memory and fetch only newly discovered images.
  - Both **YouTube** (`src/services/youtube/playercontroller.{h,cpp}`) and **AudioAddict** (`src/services/audioaddict/audioaddictservice.{h,cpp}`) implement `ServiceInterface`.
  - **Source Tree Separation**: UI and backend logic are organized per service:
    - `src/services/youtube/` & `qml/services/youtube/`
    - `src/services/audioaddict/` & `qml/services/audioaddict/`
- **Services Sidebar (SS) & Multi-Service Shell (`qml/Main.qml`)**:
  - Icon-only left navigation rail (`52px`) switching between enabled services and utility modes:
    - **YouTube** (`youtubeEnabled`, default `true`): `SubscriptionsPane` (normal/compact thumbnail-only FC list with hidden scrollbar and Expand+Add header in compact mode + pencil `✎` edit icon) and cleaned `StandbyView` / `PlayerView`.
    - **AudioAddict (AA)** (`difmEnabled`, default `false`): lazy-loaded native QML player (`qml/services/audioaddict/AudioAddictView.qml`) backed by `src/services/audioaddict/audioaddictservice.{h,cpp}` (`Qt6::Multimedia`). Supports all 6 networks (**Classical Radio**, **DI.fm**, **RadioTunes**, **ROCKRADIO.COM**, **JazzRadio**, **Zen Radio**) via a left Networks sidebar using parameterized `api.audioaddict.com/v1/<shortName>/...` endpoints, per-network in-memory channel/category caches, `<listenUrl>/<quality>/<key>?listen_key=...` streaming, and local-only storage of followed channels (`<network>:<channelId>`) and liked/disliked tracks in SQLite `app_config` (`aa_state_json`). Retains `assets/difm-logo.svg` as the service icon.
    - **Debug** (`qml/DebugView.qml`): YouTube & DI.FM diagnostics cards (masked listen key length, counts, playback state, errors) and unified selectable activity log console (`serviceRegistry.fullLogsText`).
    - **Settings** (`qml/SettingsView.qml`): subsection navigation with **General** (DB Load/Save, Test Mode, JSON Export/Import), **Supported Services** (enable/disable toggles persisted under `enabled_services` in `device.json`), and **YouTube** (account login/auto-session, on-demand subscription sync, and Firefox/Chrome 30-day browser history FC scanner).
  - Application icon (`packaging/flatpak/in.amachi.SckdIn.svg`) is loaded globally via `app.setWindowIcon()` and exposed to QML via `playerController.appIconUrl`.
- **Android DIAL Leanback Receiver (`https://www.youtube.com/tv`)**:
  - `Main.qml` creates a second disk-backed `WebEngineProfilePrototype` (`tvProfileProto`, storage `"linyt-tv"`, `sharedTvProfile`) with a Samsung Tizen Smart TV `httpUserAgent` and passes it to `PlayerView.qml` (`tvWebProfile`).
  - When `DialServer` receives `POST /apps/YouTube` with a video ID (`v`), `PlayerController::onDialCastRequest()` calls `loadVideo(cleanId, startTime)` directly to reuse the single `webView` (`web/player.html`) player (replacing whatever is currently playing with full OSD controls and click-to-play/pause).
  - Only when `pairingCode` is present *without* a video ID does it temporarily launch `https://www.youtube.com/tv` in `tvWebView` (bound to `tvWebProfile`); as soon as Leanback navigates to a video (`v=`), `PlayerView.qml` hands off back to the single `webView` player, and OSD controls / click-to-play/pause remain wired to the active player at all times.

---

## 8. Extensibility & Future Enhancements

- **Custom Player Themes**: The OSD controls in [PlayerView.qml](file:///data/projects/linyt/qml/PlayerView.qml) can be modified or themed without altering backend DIAL/Lounge logic.
- **Hardware Acceleration**: On embedded platforms (e.g. Raspberry Pi), hardware video decoding can be enabled by passing `--enable-features=VaapiVideoDecoder` into `QTWEBENGINE_CHROMIUM_FLAGS`.
