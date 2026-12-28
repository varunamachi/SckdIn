# SckdIn — Windows Packaging (Inno Setup)

## Prerequisites
- Visual Studio 2022 Build Tools (or MinGW) + CMake + Ninja
- Qt 6 (with `windeployqt.exe`)
- `libmpv` development files & runtime DLLs (`libmpv-2.dll` / `mpv-2.dll`)
- **Inno Setup 6**:
  ```powershell
  winget install JRSoftware.InnoSetup
  ```

## Build Installer
From the repository root in PowerShell:

```powershell
.\packaging\windows\build-windows.ps1 `
    -Version "0.0.1" `
    -QtPrefix "C:\Qt\6.8.3\msvc2022_64" `
    -MpvDllDir "C:\deps\mpv\bin"
```

Optional: pass `-ExtraToolsDir "C:\deps\tools"` to bundle `yt-dlp.exe` and `ffmpeg.exe` right beside `SckdIn.exe`, or `-SkipInstaller` to only populate `packaging\windows\stage\`.

The resulting installer is written to:
```text
packaging\windows\Output\SckdIn-Setup-<version>-x64.exe
```

## Notes
- `sckdin.ico` is a multi-size icon (16–256 px) generated from `packaging/flatpak/in.amachi.SckdIn.svg`.
- `sckdin.rc` embeds the icon and `VERSIONINFO` metadata and is attached automatically in `CMakeLists.txt` when building on Windows.
- The installer includes an optional Windows Firewall rule for private-network LAN casting (DIAL / Chromecast / mDNS) and removes it on uninstall.
