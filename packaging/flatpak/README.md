# SckdIn Flatpak Packaging

All Flatpak packaging artifacts live in this directory:

| File | Purpose |
|---|---|
| `in.amachi.SckdIn.yml` | `flatpak-builder` manifest (KDE/Qt 6.8 Platform + `libmpv` + `yt-dlp`) |
| `in.amachi.SckdIn.desktop` | Desktop launcher entry |
| `in.amachi.SckdIn.metainfo.xml` | AppStream metadata |
| `in.amachi.SckdIn.svg` | Scalable application icon |
| `build-flatpak.sh` | Helper script to build, install, or export a `.flatpak` bundle |

## Prerequisites

```bash
flatpak remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install flathub \
  org.kde.Platform//6.8 \
  org.kde.Sdk//6.8
```

## Build & Install

```bash
# Build repositor
./packaging/flatpak/build-flatpak.sh

# Build and install for current user
./packaging/flatpak/build-flatpak.sh --install

# Build single-file distributable bundle (packaging/flatpak/SckdIn.flatpak)
./packaging/flatpak/build-flatpak.sh --bundle
```

## Run

```bash
flatpak run in.amachi.SckdIn
```

> Note: SSDP/DIAL multicast discovery on the local Wi-Fi uses `--share=network`, which is enabled in `in.amachi.SckdIn.yml`.
