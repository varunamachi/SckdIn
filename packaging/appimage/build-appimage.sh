#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"
APPDIR="${SCRIPT_DIR}/AppDir"
OUT_APPIMAGE="${SCRIPT_DIR}/SckdIn-x86_64.AppImage"

echo "==> Configuring & building SckdIn (Release)..."
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo "==> Installing into AppDir..."
rm -rf "${APPDIR}"
DESTDIR="${APPDIR}" cmake --install "${BUILD_DIR}"

install -Dm755 "${SCRIPT_DIR}/AppRun" "${APPDIR}/AppRun"
install -Dm644 "${ROOT_DIR}/packaging/flatpak/in.amachi.SckdIn.desktop" "${APPDIR}/in.amachi.SckdIn.desktop"
install -Dm644 "${ROOT_DIR}/packaging/flatpak/in.amachi.SckdIn.svg" "${APPDIR}/in.amachi.SckdIn.svg"

# Bundle yt-dlp if available on the build host (users can also override in AppDataLocation)
if command -v yt-dlp >/dev/null 2>&1; then
    echo "==> Bundling yt-dlp from $(command -v yt-dlp)"
    install -Dm755 "$(command -v yt-dlp)" "${APPDIR}/usr/bin/yt-dlp"
else
    echo "NOTE: yt-dlp not found on PATH; AppImage will rely on system yt-dlp or user copy in ~/.local/share/amachi.in/SckdIn/yt-dlp"
fi

if command -v linuxdeploy >/dev/null 2>&1 && command -v linuxdeploy-plugin-qt >/dev/null 2>&1; then
    echo "==> Running linuxdeploy + Qt plugin..."
    cd "${SCRIPT_DIR}"
    NO_STRIP=true \
    APPIMAGE_EXTRACT_AND_RUN="${APPIMAGE_EXTRACT_AND_RUN:-1}" \
    QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake || true)}" \
    QML_SOURCES_PATHS="${ROOT_DIR}/qml" \
    linuxdeploy \
        --appdir "${APPDIR}" \
        --executable "${APPDIR}/usr/bin/SckdIn" \
        --desktop-file "${APPDIR}/in.amachi.SckdIn.desktop" \
        --icon-file "${APPDIR}/in.amachi.SckdIn.svg" \
        --plugin qt \
        --output appimage
    echo "==> AppImage built successfully in ${SCRIPT_DIR}."
elif command -v appimagetool >/dev/null 2>&1; then
    echo "==> linuxdeploy not found; falling back to appimagetool (Qt/system libs must be present on target host)..."
    ARCH=x86_64 appimagetool "${APPDIR}" "${OUT_APPIMAGE}"
    echo "==> AppImage written to ${OUT_APPIMAGE}"
else
    echo "ERROR: Neither linuxdeploy nor appimagetool found on PATH."
    echo "Install them (e.g. linuxdeploy + linuxdeploy-plugin-qt or appimagetool) and re-run:"
    echo "  ${BASH_SOURCE[0]}"
    exit 1
fi
