# SckdIn — Software Requirements Specification

This document consolidates the functional and non-functional requirements for **SckdIn**, derived from `new_plan.txt` and the implemented desktop application.

---

## 1. Vision & Scope

**SckdIn** (*"Get sucked into content blackhole!"*) is a native Linux Qt 6 / C++17 / QML desktop media player and aggregator that unifies **YouTube**, **AudioAddict** internet radio networks, and **Local Audio** libraries under a single, distraction-free interface with a shared `libmpv` playback engine, a 10-band graphic equalizer, native Chromecast Audio output, and local SQLite persistence.

---

## 2. Core Platform Requirements

| ID | Requirement |
| :--- | :--- |
| **CORE-01** | **Service Group Framework**: Abstract media providers behind a common `ServiceInterface` and `ServiceRegistry` (`ServiceGroup`). Each exported service is individually toggleable via checkbox in **Settings → Services** (disabled rows are grayed out) with immediate UI effect. |
| **CORE-02** | **Single Active Playback**: Only one media source may play at a time. Starting playback on another service automatically pauses AudioAddict/Local Audio and disconnects/stops YouTube video playback. |
| **CORE-03** | **Unified Playback Engine**: All video and audio playback across all services runs on `libmpv` (zero dependency on QtWebEngine/Chromium or QtMultimedia). |
| **CORE-04** | **Global 10-Band Graphic Equalizer**: Provide a shared 10-band equalizer with preamp, draggable sliders, fixed-width dB readouts, and custom presets stored in SQLite (`eq_presets`), applied live across all services and FFmpeg-transcoded Chromecast streams. |
| **CORE-05** | **Global Player Bar**: Display a consistent `88px` floating bottom player bar across all pages with service-specific accent coloring, full controls for the active service, and auto-dismissing popups on focus loss or outside click. |
| **CORE-06** | **Startup Resume State**: On launch, load the single most recently played item from Global History into the player bar in a **paused** state with its saved progress bar and timestamps, ready to resume with one click. |
| **CORE-07** | **Global Play History & Back Navigation**: Persist last-played items across all services for 30 days in SQLite (`global_play_history`), deduplicated by `(service_id, item_key)` and ordered descending by `played_at`. Provide a **Recently Played** view with service filters/search and a global **Back (`←` / `Alt+Left`)** navigation action. |
| **CORE-08** | **Shared Thumbnail Cache**: Provide a disk- and memory-backed thumbnail cache (`ThumbnailCache`) reusable across services, with manual invalidation support. |
| **CORE-09** | **Global Media Controls (MPRIS2)**: Expose `org.mpris.MediaPlayer2.SckdIn` over Linux D-Bus (including Flatpak `--own-name`) for YouTube, AudioAddict, and Local Audio, ignoring media keys when idle. |
| **CORE-10** | **Services Sidebar & Visual Consistency**: Display an icon-only left Services Sidebar with consistent per-service accent colors (including persistent colored icons when unselected, e.g., red YouTube icon) and a subtle hover tooltip delay. |
| **CORE-11** | **Database & Configuration Storage**: Store all service/app configuration in a single SQLite database (`sckdin.db`), keeping only the active DB path in a standard config file. Support loading, moving/saving DB paths, and a clean temporary **Test Mode** DB. |
| **CORE-12** | **Selective JSON Export / Import**: Support exporting and importing all non-derivable DB data via JSON v3. Provide checkboxes to choose sections to export/import, disabling sections absent from a chosen import file and ignoring missing/extra fields safely. |
| **CORE-13** | **Consistent List Scrolling**: Provide fast, uniform mouse-wheel scrolling across all list views without horizontal scrollbar clipping or scroll-event bleed into parent widgets. |
| **CORE-14** | **Optional Modular Debug Section & Multi-Level Logging**: Hide the Debug diagnostics/logs section inside **Settings** by default; allow toggling it on/off from **General Settings** (persisted in `app_config`). Render modular diagnostic sections dynamically from `ServiceRegistry` (Platform & Runtime, registered subsystems, and every registered `ServiceInterface` plugin), with manual refresh and full plain-text report copy. Support configurable log levels (`Off`, `Error`, `Warn`, `Info` default, `Debug`, and Debug-build-only `Trace`). |
| **CORE-15** | **Optional Resource Usage Monitor**: Provide a toggleable (default off, persisted in `app_config`) live CPU, RAM, and GPU usage readout on the global player bar (toggleable from **General Settings** or right-clicking the player bar), implemented in `ResourceMonitor` with Linux support (`/proc`, DRM sysfs) and initial Windows/macOS CPU & RAM implementations. |
| **CORE-16** | **Power & Screen-Lock Inhibition**: Prevent system sleep/suspend whenever any media is playing and prevent screen locking/idle whenever YouTube video is playing locally. Implemented cross-platform via XDG Desktop Portal (`org.freedesktop.portal.Inhibit`, native Linux & Flatpak), `SetThreadExecutionState` (Windows), and `IOPMAssertion` (macOS). |
| **CORE-17** | **Cross-Platform Strategy Layer**: Isolate OS-specific APIs (power inhibition, resource sampling including CPU/RAM/GPU, environment paths/tool resolution/graphics API selection, and system media session controls) behind abstract Strategy interfaces in `src/core/platform/` with CMake-selected platform backend files for Linux, Windows, and macOS (minimizing `#ifdef`s in core classes), keeping placeholders where native SDK/packaging decisions remain (Windows SMTC, macOS Now Playing). |
| **CORE-18** | **Debug vs Release Build Differentiation**: Expose compile-time build mode (`SckdBuildInfo`, `isDebugBuild`, `buildType`) from CMake to QML. Debug builds append `[DEBUG]` to the main window title, display an amber `DEBUG` badge in the resource monitor pill above the player bar (even when resource monitoring is off), and `AboutView` displays a `Debug Build` / `Release Build` pill. |
| **CORE-19** | **Spectrum Visualizer (Linux Only)**: Provide a subtle 16-bar live FFT audio spectrum in `GlobalPlayerBar` powered by a pure C++ radix-2 FFT and `SpectrumBackend` strategy (`parec`/`pw-cat` on Linux; unsupported stubs on Windows/macOS). Automatically pauses when idle or casting, and includes a Linux-only global toggle in **General Settings** (`show_spectrum`) plus a YouTube-only override in **YouTube Settings** (`show_spectrum_youtube`). |

---

## 3. YouTube Service Requirements

| ID | Requirement |
| :--- | :--- |
| **YT-01** | **Followed Channels (FCs)**: Store followed channels locally in SQLite with drag-and-drop reordering, multi-tag categorization, tag filtering (sorted by channel count), and a collapsible compact icon-only mode (persisted across launches). |
| **YT-02** | **Pseudo Channels**: Provide compact monochromatic pseudo channels separated from real channels: **Latest from Followed**, **High Volume**, **Favourites**, **Watch History** (last 20 videos, removable), and **Search**. |
| **YT-03** | **High Volume & Exclusion Controls**: Allow marking channels as *Exclude from Latest* or *High Volume* via Channel Settings or 3-dot menu; High Volume channels appear in their own pseudo channel (filtered to the last 3 days) with an indicator badge and are excluded from default Latest. |
| **YT-04** | **Channel Discovery & Import**: Support adding channels by search query or URL (with inline tagging), following channels directly from video search results (auto-fetching channel thumbnails), refetching canonical channel names and thumbnails from Channel Settings or the channel 3-dot menu, syncing account subscriptions on demand (one-way merge), and importing channels from Firefox/Chrome history and bookmarks (configurable day window). |
| **YT-05** | **Video Browsing & Search**: Load reliable RSS-backed Latest and High Volume feeds (cached after first load with incremental background updates that load only new videos published since the last load time and refresh the list only when new videos are added; throttled with retries/backoff and partial-failure reporting, excluding YouTube Shorts and members-only content), initially show videos from the configured default window (3 days by default, configurable 1–30 days in Settings) and reveal 2 more days per click via the **More** button, progressively load more channel videos without losing scroll position, filter current channel videos locally, and run `yt-dlp`-backed global YouTube video search in the Search pseudo channel. |
| **YT-06** | **Playback Controls**: Support native `libmpv` + `yt-dlp` playback, quality selection with configurable global max quality, playback speed, closed captions, chapter markers & drawer, configurable jump forward/backward step, single-click play/pause, double-click fullscreen (without toggling play/pause), fullscreen exit on video end, and opening current video in browser (pausing locally). |
| **YT-07** | **Local Video Progress**: Persist local progress for the last 1,000 videos, auto-resume from saved position, support per-video manual progress sync from account and progress erasure via the video 3-dot menu. |
| **YT-08** | **External Browser Auth & `yt-dlp` Management**: Authenticate via system browser with automatic cookie polling or Netscape `cookies.txt` import; support checking and downloading updated `yt-dlp` binaries. |
| **YT-09** | **DIAL / Lounge Cast Receiver**: Maintain background SSDP/DIAL discovery and YouTube Lounge pairing/control (including automatic `screen_id` regeneration on repeated 401/403 secret errors). |

---

## 4. AudioAddict Service Group Requirements

| ID | Requirement |
| :--- | :--- |
| **AA-01** | **Multi-Network Service Group**: Support all 6 AudioAddict networks (`DI.FM`, `Classical Radio`, `RadioTunes`, `ROCKRADIO.COM`, `JazzRadio`, `Zen Radio`), each exported as an individually toggleable high-level service with its own icon and accent color. |
| **AA-02** | **Native API & Listen Key Auth**: Authenticate via AudioAddict listen key (stored in DB, removable in Settings). When no key is configured, prompt for it instead of showing channels. |
| **AA-03** | **Categories, Pseudo Categories & Reordering**: Display category sidebar with **Followed** and **Liked Tracks** pseudo categories (persisted per station across sessions; liked tracks expose a 3-dot menu with *Search on YouTube* and *Remove from Liked Tracks*), drag-reorderable channels, and one-way remote-to-local followed channel sync. |
| **AA-04** | **Playback & Track Feedback**: Stream via `libmpv` with quality selector in the player bar, live track progress bar, star/favourite toggling (like/dislike), and next-track skipping. |
| **AA-05** | **Persistent Caching & Dedicated Tables**: Store followed channels, liked/disliked tracks, station/channel order, and selected categories in dedicated SQLite tables (`aa_*`), and cache all channel thumbnails on disk and in memory with cache invalidation in Settings. |

---

## 5. Local Audio Service Requirements

| ID | Requirement |
| :--- | :--- |
| **LA-01** | **Multi-Directory Background Scanning**: Configure and persist multiple music directories in Settings; scan recursively for supported audio formats (MP3, FLAC, OGG, OPUS, M4A, AAC, WAV, WMA, APE, WV, MKA, AIFF) on a background FIFO queue with live progress UI and single-transaction batch DB upserts. |
| **LA-02** | **Metadata & Artwork Pipeline**: Parse tags via embedded **TagLib 2.0.2** (`third_party/taglib/`), guess missing tags from folder/file paths, extract embedded/folder art, and fetch missing album art online (iTunes + MusicBrainz / Cover Art Archive fallback) with a rate-limited bulk fetcher in Settings. |
| **LA-03** | **Library Browsing & Filtering**: Provide Artist → Album → Tracks hierarchy (with `"All"` pseudo entries), unified search across artist/album/track/genre, inline artist/album filters with clear buttons, album art thumbnails, truncated-text tooltips, sorting by Name or Track Count (default: track count descending), and persisted UI selection state. |
| **LA-04** | **Playlists & Play Queue**: Support named playlists (including non-deletable `"Favourites"` synced with starred tracks), adding/removing tracks/albums/artists, persistent play queue, *Add to Queue*, *Play Next*, *Add & Play*, *Replace Queue & Play*, non-repeating cycle **Shuffle**, and **Repeat** (`Off` / `All` / `One`) controls on the player bar. |
| **LA-05** | **Favourites**: Support favouriting artists, albums (via 3-dot menus), and tracks (star button + Favourites playlist), with a dedicated Favourites view linking directly to Library filters and the Favourites playlist. |
| **LA-06** | **Track Progress & Most Played**: Remember per-track playback position (including while Chromecast audio-casting), render subtle progress bars on track rows immediately on launch, resume saved progress only when a track is explicitly clicked (ignoring it during play queue progression and resetting a completed track's progress to 0 when it is played again), offer *Reset Progress* per track and *Reset All Progress* in Settings, count plays per track, and provide a **Most Played** view sorted by play count. |
| **LA-07** | **Database Optimization & Cleanup**: Provide a background **Optimize Database** workflow that checkpoints WAL + vacuums, prunes missing/0-byte tracks, computes SHA-256 hashes for exact duplicate detection/removal, normalizes `primary_artist` (preserving `&` bands and `AC/DC`), flags bad tags in a **Needs Cleanup** view with one-click folder-path fix suggestions, and removes legacy config keys. |
| **LA-08** | **Broad/Narrow Genres & Tag Editing**: Group narrow genres into editable **Broad Genre** buckets (persisted in `local_audio_genre_map`, with custom broad genres persisted in `app_config` and untagged tracks grouped under **Unknown**), provide a 3-column **Genres** view (Broad Genre → Narrow Genre → Tracks) with a button to add Broad Genres, a **Genre Mapping Editor** in Local Audio Settings, full track metadata editing (with an editable Genre combobox), and quick **Assign Genre** — writing both embedded file tags via **TagLib** and SQLite. |
| **LA-09** | **Artist & Album Renaming**: Allow editing Artist Name, Album Name, and changing an album's Artist from Library and Favourites context menus via AutoComplete dialogs (allowing either a new name or selecting an existing artist/album from the library), updating both embedded file tags via **TagLib** and SQLite for all matching tracks. |
| **LA-10** | **Double-Click to Enqueue / Play**: Double-clicking an Artist or Album adds its tracks to the play queue and starts playing; double-clicking a Broad Genre, Narrow Genre, or Playlist appends its tracks to the play queue. All show a transient toast notification. Both Broad and Narrow genre menus include **Add to Queue & Play** and **Rename/Merge Genre...** with AutoComplete suggestions. |
| **LA-11** | **Remove Album Art**: Provide a **Remove Album Art** action in album context menus (Library and Favourites) to clear incorrect artwork from SQLite, in-memory tracks, the active player bar, and the app's own `album_art` cache directory (without deleting user-owned folder art files). |

---

## 6. Native Chromecast Audio Casting Requirements

| ID | Requirement |
| :--- | :--- |
| **CC-01** | **Zero-Dependency Discovery & Control**: Discover Chromecast / Chromecast Audio devices via native mDNS (`_googlecast._tcp.local`) or manual IP, and communicate via Cast v2 protobuf over TLS (`8009`). |
| **CC-02** | **Unified Audio Casting**: Cast Local Audio files, proxied AudioAddict streams, and proxied YouTube audio-only streams (`yt-dlp -g`) via an embedded asynchronous LAN HTTP server (`CastHttpServer`). |
| **CC-03** | **Player Bar Integration & Auto-Follow**: Control play/pause, seek, progress display, and volume from `GlobalPlayerBar`. Switching tracks/channels/videos while connected automatically casts the new item while keeping local playback paused. |
| **CC-04** | **Live Equalizer Transcoding**: When EQ is enabled and `ffmpeg` is available, pipe cast audio through `ffmpeg -af <filter> -c:a libmp3lame` with server-side `-ss` seeking and live cache-busted reload on EQ changes. |
| **CC-05** | **YouTube Video Hiding & Handoff**: Hide YouTube video while casting audio (displaying an audio-casting screen with Stop Casting), and seamlessly resume local playback with video at the current cast position when casting stops. |

---

## 7. Podcasts & Internet Radio Service Groups

| ID | Requirement |
| :--- | :--- |
| **PC-01** | **Podcast Service Plugins**: Export **RSS / OPML Feeds** (`podcasts:rss`) and **Apple Podcasts** (`podcasts:itunes`) as individually toggleable plugins in the `podcasts` `ServiceGroup`. |
| **PC-02** | **Subscriptions, Discovery & Playback**: Subscribe via RSS URL or Apple Podcasts search API, persist feeds/episodes/progress in SQLite (`podcast_feeds`, `podcast_episodes`), play via `libmpv` with auto-resume, global EQ, mutual exclusion, and automatic Debug Page diagnostics. |
| **IR-01** | **SomaFM Service Plugin**: Export **SomaFM** (`radio:somafm`) as the single internet radio plugin in the `radio` `ServiceGroup`. |
| **IR-02** | **Stations, Favourites & Playback**: Load SomaFM channels into a filterable list view, persist favourites in SQLite (`radio_favorites`), play via `libmpv` with live ICY metadata, global EQ, mutual exclusion, and automatic Debug Page diagnostics. |

---

## 8. Non-Functional Requirements

- **Responsiveness**: Disk scanning, SHA-256 hashing, database optimization, HTTP file streaming, and network fetches must never block the Qt UI thread.
- **SQLite Reliability**: Use WAL mode (`PRAGMA journal_mode = WAL`, `synchronous = NORMAL`), indexed lookups, and single-transaction batch writes.
- **Automated Testing & UI Automation**: Provide headless `QtQuickTest` QML view tests, an in-app **Self-Test** (`Settings → Debug & Diagnostics`), and an opt-in loopback JSON-lines automation RPC server (`--enable-automation`, `--automation-port`) with a Python E2E client and smoke test under `tests/e2e/`.
- **Portability & Packaging**: Build cleanly with C++17 (`-Wall -Wextra`) on Linux (Fedora, Debian/Ubuntu, Arch) and support both **Flatpak** (`in.amachi.SckdIn`, reading `$HOME/.config/SckdIn/device.json` and pinning the default font to the current system font `Noto Sans` with read-only host fontconfig/fonts access) and **AppImage** distribution under `packaging/`.
