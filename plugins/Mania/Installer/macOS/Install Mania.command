#!/bin/bash
# Installs Mania for the current user (no admin password needed) and clears the
# "downloaded from the internet" flag so macOS lets the unsigned test build load.
# Double-click this file. If macOS blocks it: right-click > Open, or run
#   bash "Install Mania.command"
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3_DIR" "$AU_DIR"

install_bundle () {
    local src="$HERE/$1" dst="$2/$1"
    if [ -d "$src" ]; then
        rm -rf "$dst"
        cp -R "$src" "$dst"
        xattr -dr com.apple.quarantine "$dst" 2>/dev/null || true
        echo "  installed $dst"
    fi
}

echo "Installing Mania..."
install_bundle "Mania.vst3" "$VST3_DIR"
install_bundle "Mania.component" "$AU_DIR"
if [ -d "$HERE/Mania.app" ]; then
    rm -rf "/Applications/Mania.app" 2>/dev/null || true
    cp -R "$HERE/Mania.app" "/Applications/Mania.app" 2>/dev/null && \
        xattr -dr com.apple.quarantine "/Applications/Mania.app" 2>/dev/null && \
        echo "  installed /Applications/Mania.app" || echo "  (skipped Mania.app: copy it to Applications by hand)"
fi

# Make Logic / GarageBand / Live re-read Audio Units
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo
echo "Done. In Ableton Live: Settings > Plug-Ins > Rescan."
echo "Mania appears under Plug-Ins > VST3 (or Audio Units) > Manix Entertainment."
