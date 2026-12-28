#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"
STAGE_DIR="${SCRIPT_DIR}/stage"
VERSION="${1:-0.0.1}"
ARCH="$(uname -m)"
DMG_PATH="${SCRIPT_DIR}/SckdIn-${VERSION}-macos-${ARCH}.dmg"
ICON_SVG="${REPO_ROOT}/packaging/flatpak/in.amachi.SckdIn.svg"
ICON_ICNS="${SCRIPT_DIR}/SckdIn.icns"

# 1. Generate SckdIn.icns from SVG on macOS (requires iconutil + rsvg-convert/sips/magick)
if [[ ! -f "${ICON_ICNS}" ]]; then
    echo "==> Generating SckdIn.icns..."
    ICONSET_DIR="${SCRIPT_DIR}/SckdIn.iconset"
    rm -rf "${ICONSET_DIR}"
    mkdir -p "${ICONSET_DIR}"

    render_png() {
        local size="$1"
        local out="$2"
        if command -v rsvg-convert >/dev/null 2>&1; then
            rsvg-convert -w "${size}" -h "${size}" "${ICON_SVG}" -o "${out}"
        elif command -v magick >/dev/null 2>&1; then
            magick -background none "${ICON_SVG}" -resize "${size}x${size}" "${out}"
        else
            echo "Error: install librsvg (rsvg-convert) or imagemagick (magick) to generate SckdIn.icns" >&2
            exit 1
        fi
    }

    for sz in 16 32 128 256 512; do
        render_png "${sz}" "${ICONSET_DIR}/icon_${sz}x${sz}.png"
        render_png "$((sz * 2))" "${ICONSET_DIR}/icon_${sz}x${sz}@2x.png"
    done
    iconutil -c icns "${ICONSET_DIR}" -o "${ICON_ICNS}"
    rm -rf "${ICONSET_DIR}"
fi

# 2. Configure & Build Release bundle
QT_PREFIX="${QT_PREFIX_PATH:-$(brew --prefix qt@6)}"
echo "==> Configuring SckdIn v${VERSION} (${ARCH}, Qt: ${QT_PREFIX})..."
cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="${QT_PREFIX}" \
    -DSCKDIN_BUILD_TESTS=OFF

echo "==> Building SckdIn.app..."
cmake --build "${BUILD_DIR}" -j"$(sysctl -n hw.ncpu)"

# 3. Stage app bundle and resources
echo "==> Staging SckdIn.app..."
rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}"
cp -R "${BUILD_DIR}/SckdIn.app" "${STAGE_DIR}/SckdIn.app"
APP_BUNDLE="${STAGE_DIR}/SckdIn.app"

mkdir -p "${APP_BUNDLE}/Contents/Resources"
cp -R "${REPO_ROOT}/qml" "${APP_BUNDLE}/Contents/Resources/qml"
cp -R "${REPO_ROOT}/assets" "${APP_BUNDLE}/Contents/Resources/assets"

# 4. Deploy Qt frameworks & QML modules
echo "==> Running macdeployqt..."
MACDEPLOYQT="${QT_PREFIX}/bin/macdeployqt"
"${MACDEPLOYQT}" "${APP_BUNDLE}" -qmldir="${REPO_ROOT}/qml"

# Optional: bundle yt-dlp / ffmpeg if BUNDLE_TOOLS=1 is set
if [[ "${BUNDLE_TOOLS:-0}" == "1" ]]; then
    for tool in yt-dlp ffmpeg; do
        if command -v "${tool}" >/dev/null 2>&1; then
            echo "==> Bundling ${tool}..."
            cp "$(command -v "${tool}")" "${APP_BUNDLE}/Contents/MacOS/${tool}"
            chmod +x "${APP_BUNDLE}/Contents/MacOS/${tool}"
        fi
    done
fi

# 5. Ad-hoc sign (override SIGN_IDENTITY with a Developer ID Application cert for distribution)
SIGN_IDENTITY="${SIGN_IDENTITY:--}"
echo "==> Signing SckdIn.app (identity: ${SIGN_IDENTITY})..."
if [[ "${SIGN_IDENTITY}" == "-" ]]; then
    codesign --force --deep --sign - "${APP_BUNDLE}"
else
    codesign --force --deep --options runtime --timestamp --sign "${SIGN_IDENTITY}" "${APP_BUNDLE}"
fi

# 6. Create DMG
echo "==> Creating DMG at ${DMG_PATH}..."
rm -f "${DMG_PATH}"
if command -v create-dmg >/dev/null 2>&1; then
    create-dmg \
        --volname "SckdIn" \
        --window-pos 200 120 \
        --window-size 600 400 \
        --icon-size 100 \
        --icon "SckdIn.app" 160 190 \
        --app-drop-link 440 190 \
        "${DMG_PATH}" \
        "${STAGE_DIR}"
else
    ln -s /Applications "${STAGE_DIR}/Applications"
    hdiutil create -volname "SckdIn" \
        -srcfolder "${STAGE_DIR}" \
        -ov -format UDZO \
        "${DMG_PATH}"
fi

echo "==> Done: ${DMG_PATH}"
