#!/usr/bin/env bash
set -euo pipefail

# Automates FLATPAK_GITHUB_PAGES.md using the GitHub CLI (gh).
# Prompts for confirmation before every risky or mutating operation.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
cd "${REPO_ROOT}"

GPG_NAME="${GPG_NAME:-SckdIn Flatpak Signing}"
GPG_EMAIL="${GPG_EMAIL:-flatpak@amachi.in}"
WORKFLOW_FILE=".github/workflows/flatpak-pages.yml"
TMP_DIR="$(mktemp -d)"

cleanup() {
    rm -rf "${TMP_DIR}"
}
trap cleanup EXIT

confirm() {
    local prompt="$1"
    local reply
    read -r -p "${prompt} [y/N]: " reply
    [[ "${reply}" =~ ^[Yy]$ ]]
}

require_cmd() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "Error: required command '$1' is not installed." >&2
        exit 1
    fi
}

echo "==> Checking prerequisites..."
require_cmd gh
require_cmd gpg
require_cmd base64
require_cmd git

if ! gh auth status >/dev/null 2>&1; then
    echo "Error: gh is not authenticated. Run 'gh auth login' first." >&2
    exit 1
fi

REPO_SLUG="$(gh repo view --json nameWithOwner -q .nameWithOwner)"
OWNER="${REPO_SLUG%%/*}"
REPO_NAME="${REPO_SLUG##*/}"
PAGES_URL="https://${OWNER}.github.io/${REPO_NAME}"

echo "Repository : ${REPO_SLUG}"
echo "Pages URL  : ${PAGES_URL}/"
echo ""

# ------------------------------------------------------------------------------
# Step 1: Enable GitHub Pages (Source: GitHub Actions)
# ------------------------------------------------------------------------------
if confirm "Enable/update GitHub Pages on ${REPO_SLUG} to use GitHub Actions?"; then
    echo "==> Configuring GitHub Pages..."
    if gh api "repos/${REPO_SLUG}/pages" >/dev/null 2>&1; then
        gh api --method PUT "repos/${REPO_SLUG}/pages" \
            -f build_type=workflow >/dev/null
    else
        gh api --method POST "repos/${REPO_SLUG}/pages" \
            -f build_type=workflow >/dev/null
    fi
    echo "GitHub Pages set to GitHub Actions."
else
    echo "Skipping GitHub Pages API configuration."
fi

# ------------------------------------------------------------------------------
# Step 2: Generate or reuse GPG signing key
# ------------------------------------------------------------------------------
EXISTING_KEY_ID="$(gpg --list-secret-keys --with-colons "${GPG_EMAIL}" 2>/dev/null \
    | awk -F: '/^sec:/ {print $5; exit}' || true)"

GPG_KEY_ID=""
if [[ -n "${EXISTING_KEY_ID}" ]]; then
    echo "Found existing GPG secret key for ${GPG_EMAIL}: ${EXISTING_KEY_ID}"
    if confirm "Reuse existing GPG key ${EXISTING_KEY_ID}?"; then
        GPG_KEY_ID="${EXISTING_KEY_ID}"
    fi
fi

if [[ -z "${GPG_KEY_ID}" ]]; then
    if confirm "Generate a new 4096-bit passwordless GPG signing key for '${GPG_NAME} <${GPG_EMAIL}>'?"; then
        echo "==> Generating GPG key..."
        gpg --batch --generate-key <<EOF
Key-Type: RSA
Key-Length: 4096
Subkey-Type: RSA
Subkey-Length: 4096
Name-Real: ${GPG_NAME}
Name-Email: ${GPG_EMAIL}
Expire-Date: 0
%no-protection
%commit
EOF
        GPG_KEY_ID="$(gpg --list-secret-keys --with-colons "${GPG_EMAIL}" \
            | awk -F: '/^sec:/ {print $5; exit}')"
        echo "Generated GPG key ID: ${GPG_KEY_ID}"
    else
        echo "Skipping GPG key generation."
    fi
fi

GPG_PUB_B64=""
if [[ -n "${GPG_KEY_ID}" ]]; then
    GPG_PRIV_FILE="${TMP_DIR}/sckdin-gpg-private.asc"
    GPG_PUB_B64="$(gpg --export "${GPG_KEY_ID}" | base64 -w0)"

    if confirm "Upload FLATPAK_GPG_KEY (private key) and FLATPAK_GPG_KEY_ID as GitHub Actions secrets on ${REPO_SLUG}?"; then
        gpg --armor --export-secret-keys "${GPG_KEY_ID}" > "${GPG_PRIV_FILE}"
        chmod 600 "${GPG_PRIV_FILE}"
        gh secret set FLATPAK_GPG_KEY --repo "${REPO_SLUG}" < "${GPG_PRIV_FILE}"
        gh secret set FLATPAK_GPG_KEY_ID --repo "${REPO_SLUG}" --body "${GPG_KEY_ID}"
        rm -f "${GPG_PRIV_FILE}"
        echo "Uploaded secrets FLATPAK_GPG_KEY and FLATPAK_GPG_KEY_ID."
    else
        echo "Skipping GitHub secret upload."
    fi
fi

# ------------------------------------------------------------------------------
# Step 3: Create pages/ files and .github/workflows/flatpak-pages.yml
# ------------------------------------------------------------------------------
if confirm "Create/overwrite pages/sckdin.flatpakrepo, pages/index.html, pages/.nojekyll, and ${WORKFLOW_FILE}?"; then
    mkdir -p pages .github/workflows

    cat > pages/sckdin.flatpakrepo <<EOF
[Flatpak Repo]
Title=SckdIn
Url=${PAGES_URL}/repo/
Homepage=https://github.com/${REPO_SLUG}
Comment=Desktop media player for YouTube, Local Audio, and AudioAddict
Description=Official Flatpak repository for SckdIn
Icon=https://raw.githubusercontent.com/${REPO_SLUG}/main/packaging/flatpak/in.amachi.SckdIn.svg
GPGKey=${GPG_PUB_B64:-<INSERT_BASE64_PUBLIC_GPG_KEY>}
EOF

    cat > pages/index.html <<EOF
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <title>SckdIn — Flatpak Repository</title>
  <style>
    body { font-family: system-ui, sans-serif; max-width: 720px; margin: 4rem auto; padding: 0 1.5rem; background: #0f172a; color: #f1f5f9; }
    code, pre { background: #1e293b; padding: 0.75rem 1rem; border-radius: 8px; display: block; overflow-x: auto; }
    a { color: #38bdf8; }
  </style>
</head>
<body>
  <h1>SckdIn</h1>
  <p>Official Flatpak repository for <a href="https://github.com/${REPO_SLUG}">SckdIn</a>.</p>
  <h2>Install</h2>
  <pre>flatpak remote-add --if-not-exists --user sckdin ${PAGES_URL}/sckdin.flatpakrepo
flatpak install --user sckdin in.amachi.SckdIn</pre>
  <h2>Update</h2>
  <pre>flatpak update --user in.amachi.SckdIn</pre>
</body>
</html>
EOF

    touch pages/.nojekyll

    cat > "${WORKFLOW_FILE}" <<'EOF'
name: Build Flatpak and Deploy GitHub Pages

on:
  push:
    tags:
      - "v*"
  workflow_dispatch:

permissions:
  contents: read
  pages: write
  id-token: write

concurrency:
  group: pages
  cancel-in-progress: false

jobs:
  build-and-publish:
    runs-on: ubuntu-latest
    container:
      image: ghcr.io/flathub-infra/flatpak-github-actions:kde-6.8
      options: --privileged

    steps:
      - name: Checkout repository
        uses: actions/checkout@v4

      - name: Import GPG key
        env:
          GPG_KEY: ${{ secrets.FLATPAK_GPG_KEY }}
        run: |
          echo "$GPG_KEY" | gpg --batch --import

      - name: Build Flatpak and export to OSTree repo
        env:
          GPG_KEY_ID: ${{ secrets.FLATPAK_GPG_KEY_ID }}
        run: |
          mkdir -p _site/repo
          flatpak-builder \
            --force-clean \
            --disable-rofiles-fuse \
            --repo=_site/repo \
            --gpg-sign="$GPG_KEY_ID" \
            build-dir \
            packaging/flatpak/in.amachi.SckdIn.yml
          flatpak build-update-repo \
            --gpg-sign="$GPG_KEY_ID" \
            --generate-static-deltas \
            _site/repo

      - name: Copy Pages site files
        run: |
          cp -r pages/. _site/
          touch _site/.nojekyll

      - name: Upload Pages artifact
        uses: actions/upload-pages-artifact@v3
        with:
          path: _site

  deploy:
    needs: build-and-publish
    runs-on: ubuntu-latest
    environment:
      name: github-pages
      url: ${{ steps.deployment.outputs.page_url }}
    steps:
      - name: Deploy to GitHub Pages
        id: deployment
        uses: actions/deploy-pages@v4
EOF

    echo "Created pages/ and ${WORKFLOW_FILE}."
else
    echo "Skipping file generation."
fi

# ------------------------------------------------------------------------------
# Step 4: Commit, push, and optionally trigger workflow
# ------------------------------------------------------------------------------
if [[ -d pages && -f "${WORKFLOW_FILE}" ]]; then
    if confirm "Stage, commit, and push pages/ and ${WORKFLOW_FILE} to remote origin?"; then
        git add pages "${WORKFLOW_FILE}"
        if git diff --cached --quiet; then
            echo "No changes to commit."
        else
            git commit -m "Add GitHub Pages Flatpak repository workflow"
            git push
        fi

        if confirm "Trigger the 'flatpak-pages.yml' GitHub Actions workflow now?"; then
            gh workflow run flatpak-pages.yml --repo "${REPO_SLUG}"
            echo "Workflow dispatched! Monitor with: gh run watch"
        fi
    else
        echo "Skipping git commit/push."
    fi
fi

echo ""
echo "==> Setup complete!"
echo "Once the workflow finishes, users can install SckdIn with:"
echo "  flatpak remote-add --if-not-exists --user sckdin ${PAGES_URL}/sckdin.flatpakrepo"
echo "  flatpak install --user sckdin in.amachi.SckdIn"
