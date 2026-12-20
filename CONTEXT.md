# linyt — Conversation & Project Context Dump

Generated: 2026-12-19

## 1. Project Overview
- **Repository**: `/data/projects/linyt`
- **Stack**: C++17 / Qt6 (`Core`, `Qml`, `Quick`, `WebEngineCore`, `WebEngineQuick`, `Network`, `Widgets`), built with CMake (`CMakeLists.txt`).
- **Note**: The legacy Python `py/` directory was removed by the user; the project is now C++/Qt6 only.
- **Docs**:
  - `ARCHITECTURE.md` — System architecture (updated per `AGENTS.md` on architecture changes).
  - `TROUBLESHOOTING.md` — Analyzed issues and remediations (updated per `AGENTS.md`).

## 2. Key Files Map
| File | Role |
|---|---|
| `CMakeLists.txt` | C++/Qt6 build definition for `linyt` |
| `src/main.cpp` | Entry point, CLI parser, `device.json` persistence, QML engine |
| `src/dialserver.{h,cpp}` | SSDP multicast (`239.255.255.250:1900`) & DIAL HTTP server (`/dd.xml`, `/apps/YouTube`) |
| `src/loungeservice.{h,cpp}` | YouTube Lounge BrowserChannel long-poller & state reporter |
| `src/playercontroller.{h,cpp}` | QObject bridge, chapter metadata fetcher, cookie tracker, `tvCastMode` / `tvCastUrl` |
| `qml/Main.qml` | Root window, `WebEngineProfilePrototype` (`profileProto`, `tvProfileProto`), 3-pane layout |
| `qml/PlayerView.qml` | `webView` (`web/player.html`), `tvWebView` (`https://www.youtube.com/tv`), custom OSD |
| `qml/StandbyView.qml` | Standby/cast info view, test video input, activity logs |
| `qml/SubscriptionsPane.qml` | Logged-in channel list & channel videos list |
| `web/player.html` | YouTube IFrame Player API integration for direct playback |

## 3. Session Milestones (Chronological Summary)
1. Debugged and fixed initial playback issues (duplicate controls, State 5/CUED autoplay, `YouTubeHeaderInterceptor` scoping, Qt thread-safe queued signals).
2. Added `CMakeLists.txt` for Qt Creator.
3. Added sender connection indicator, last video ID population, video chapters in seeker, quality selector, click-to-play/pause, fullscreen toggle, pointer cursor on seeker.
4. Added watch progress sync back to YouTube account, persistent account cookies via disk-backed `WebEngineProfilePrototype` (Qt 6.9+ pattern), caption language/disable support, and mobile disconnect on close (`TYPE=terminate`).
5. Ported backend from Python to C++/Qt6; user removed `py/`.
6. Added logged-in 3-pane main view: Subscriptions channels & videos (with duration, upload date, relative recent dates, scrollbars, refresh, watched status, sorted by latest upload date) on the left, player / cast info on the right. Removed "connect to TV with PIN" section.
7. Diagnosed Android DIAL casting failure: YouTube's Lounge servers enforce `enforce_screen_id_secret_validation`, causing legacy `LOUNGE_SCREEN` `bc/bind` and `/pairing/register_pairing_code` to fail with `HTTP 403: Invalid or missing screen id secret.`.
8. Implemented `https://www.youtube.com/tv` (Leanback) WebEngine receiver mode for Android DIAL `pairingCode` launches.

## 4. Most Recent Changes (Leanback TV Cast Mode)
- **`src/playercontroller.h` / `src/playercontroller.cpp`**:
  - Added `tvCastMode` (`bool`), `tvCastUrl` (`QString`), and `launchTvCastRequested(const QString &url)`.
  - `PlayerController::onDialCastRequest()` builds `https://www.youtube.com/tv?...` (`pairingCode`, `dialLaunch`, `theme`, optional `v`/`t`/`list`) when `pairingCode` is present and emits `launchTvCastRequested(m_tvCastUrl)`.
  - `loadVideo()` and `stopCast()` reset `tvCastMode` and `tvCastUrl`.
- **`qml/Main.qml`**:
  - Added `tvProfileProto` (`WebEngineProfilePrototype`, `storageName: "linyt-tv"`, disk cache, persistent cookies) and sets Samsung Tizen Smart TV `httpUserAgent` on the created `WebEngineProfile` instance inside `Component.onCompleted` (since `WebEngineProfilePrototype` does not expose `httpUserAgent` directly).
  - Passed `tvWebProfile: window.sharedTvProfile` to `PlayerView`.
- **`qml/PlayerView.qml`**:
  - Added `tvWebView` bound to `root.tvWebProfile` (visible when `playerController.tvCastMode`), wired `onLaunchTvCastRequested` and `onStopRequested` (`about:blank` reset), hid `webView` and `bottomBar` in `tvCastMode`, and added a fullscreen button in `topBar`.
  - Direct playback (Subscriptions & Test Video) continues to use `webView` (`web/player.html`).
- **`ARCHITECTURE.md` & `TROUBLESHOOTING.md`**:
  - Updated with the `tvProfileProto` / `tvWebView` Leanback receiver flow and Issue 15 (`HTTP 403: Invalid or missing screen id secret.`).

## 5. Verification Status
- **Build**: `cmake --build build -j4` succeeded (exit code `0`).
- **Headless DIAL test**: `./build/linyt --port 18086` (`HOME=/tmp/linyt_test_home QT_QPA_PLATFORM=offscreen QTWEBENGINE_CHROMIUM_FLAGS="--no-sandbox --disable-gpu"`):
  - `GET /dd.xml` → `200`
  - `GET /apps/YouTube` → `200`
  - `POST /apps/YouTube` (`pairingCode=test-123&dialLaunch=watch&theme=cl`) → `201`
  - Zero QML or `WebEngineProfile` errors.
- **Pending (manual on desktop)**: Live network casting from the Android YouTube app to `https://www.youtube.com/tv`.

## 6. Common Commands
```bash
# Build
cmake --build build -j4

# Run
./build/linyt --name "linyt" --port 8080
```
