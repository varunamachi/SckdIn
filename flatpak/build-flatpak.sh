#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MANIFEST="${SCRIPT_DIR}/in.amachi.SckdIn.yml"
BUILD_DIR="${SCRIPT_DIR}/build-dir"
REPO_DIR="${SCRIPT_DIR}/repo"
BUNDLE_PATH="${SCRIPT_DIR}/SckdIn.flatpak"
STATE_DIR="${SCRIPT_DIR}/.flatpak-builder"

if ! command -v flatpak-builder >/dev/null 2>&1; then
    echo "Error: flatpak-builder is not installed."
    echo "Install it with your distro package manager (e.g. 'sudo dnf install flatpak-builder' or 'sudo apt install flatpak-builder')."
    exit 1
fi

echo "==> Building Flatpak from ${MANIFEST}..."
flatpak-builder \
    --disable-rofiles-fuse \
    --force-clean \
    --state-dir="${STATE_DIR}" \
    --repo="${REPO_DIR}" \
    "${BUILD_DIR}" \
    "${MANIFEST}"

if [[ "${1:-}" == "--install" ]]; then
    echo "==> Installing in.amachi.SckdIn for current user..."
    flatpak --user remote-add --no-gpg-verify --if-not-exists sckdin-local "${REPO_DIR}"
    flatpak --user install -y --reinstall sckdin-local in.amachi.SckdIn
    echo "==> Done! Run with: flatpak run in.amachi.SckdIn"
elif [[ "${1:-}" == "--bundle" ]]; then
    echo "==> Creating single-file bundle ${BUNDLE_PATH}..."
    flatpak build-bundle "${REPO_DIR}" "${BUNDLE_PATH}" in.amachi.SckdIn
    echo "==> Done! Install with: flatpak install --user ${BUNDLE_PATH}"
else
    echo "==> Build complete! Repository created at ${REPO_DIR}"
    echo "    To install locally:  $0 --install"
    echo "    To export a bundle:  $0 --bundle"
fi
