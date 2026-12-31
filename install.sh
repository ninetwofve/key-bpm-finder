#!/usr/bin/env bash
# Installs "Key BPM Finder.vst3" (found in ~/Downloads, or pass its path) for FL Studio on macOS.
set -euo pipefail
DEST="$HOME/Library/Audio/Plug-Ins/VST3"
SRC="${1:-}"
if [[ -z "$SRC" ]]; then
  SRC="$(find "$HOME/Downloads" -maxdepth 4 -name 'Key BPM Finder.vst3' -type d -print0 2>/dev/null | xargs -0 ls -dt 2>/dev/null | head -1 || true)"
fi
[[ -n "$SRC" && -d "$SRC" ]] || { echo "Could not find 'Key BPM Finder.vst3'. Unzip the GitHub download (twice) first."; exit 1; }
mkdir -p "$DEST"
rm -rf "$DEST/Key BPM Finder.vst3"
cp -R "$SRC" "$DEST/"
xattr -dr com.apple.quarantine "$DEST/Key BPM Finder.vst3" 2>/dev/null || true
codesign --force --deep -s - "$DEST/Key BPM Finder.vst3" 2>/dev/null || true
echo "Installed to $DEST. In FL Studio: Options > Manage plugins > Find installed plugins."
