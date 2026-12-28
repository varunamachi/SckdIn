# SckdIn — macOS Packaging (`.app` + `.dmg`)

## Prerequisites
- Xcode Command Line Tools (`xcode-select --install`)
- Homebrew packages:
  ```bash
  brew install cmake ninja pkg-config qt@6 mpv librsvg yt-dlp ffmpeg
  ```
- Optional (nicer drag-to-Applications DMG layout):
  ```bash
  brew install create-dmg
  ```

## Build DMG
From the repository root:

```bash
./packaging/macos/build-macos.sh 0.0.1
```

Optional environment variables:
- `QT_PREFIX_PATH` — override Qt 6 prefix (defaults to `$(brew --prefix qt@6)`).
- `BUNDLE_TOOLS=1` — copy `yt-dlp` and `ffmpeg` into `SckdIn.app/Contents/MacOS/`.
- `SIGN_IDENTITY="Developer ID Application: ..."` — sign with your Apple Developer ID certificate and hardened runtime (defaults to ad-hoc `-`).

The resulting disk image is written to:
```text
packaging/macos/SckdIn-<version>-macos-<arch>.dmg
```

## Notes
- `Info.plist.in` declares `in.amachi.SckdIn`, `NSLocalNetworkUsageDescription`, and `NSBonjourServices` (`_googlecast._tcp`, `_ssdp._udp`) for macOS Sequoia+ LAN discovery prompts.
- `build-macos.sh` automatically generates `SckdIn.icns` from `packaging/flatpak/in.amachi.SckdIn.svg` via `iconutil` on first run.
- For public distribution without Gatekeeper warnings, sign with a Developer ID certificate and notarize via `xcrun notarytool submit` + `xcrun stapler staple`.
