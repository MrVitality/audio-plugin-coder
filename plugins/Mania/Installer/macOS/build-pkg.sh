#!/bin/bash
# Builds the Mania macOS installer: "Install Mania.pkg" inside Mania-<version>-macOS.dmg.
#
#   build-pkg.sh <Mania_artefacts/Release> <version> <docs folder from make-docs.py> <out folder>
#
# The bundles must already be signed (ad-hoc for test builds). Installs system-wide:
#   /Library/Audio/Plug-Ins/VST3/Mania.vst3
#   /Library/Audio/Plug-Ins/Components/Mania.component
#   /Applications/Mania.app
# Each is a separate choice in the installer ("Customize").
set -euo pipefail

ART="$1"; VER="$2"; DOCS="$3"; OUT="$4"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
mkdir -p "$WORK/pkgs" "$OUT"

component () {   # id, bundle path inside ART, install folder, scripts folder or ""
    local id="$1" bundle="$2" dest="$3" scripts="$4"
    local root="$WORK/root-$id" plist="$WORK/$id.plist"
    mkdir -p "$root$dest"
    ditto "$ART/$bundle" "$root$dest/$(basename "$bundle")"
    pkgbuild --analyze --root "$root" "$plist"
    # Always install where we say (never "relocate" onto another copy the user moved), and allow
    # installing an older test build over a newer one.
    # pkgbuild leaves some keys out for plug-in bundles, so delete-then-add rather than Set.
    local i=0 key
    while /usr/libexec/PlistBuddy -c "Print :$i" "$plist" >/dev/null 2>&1; do
        for key in BundleIsRelocatable BundleIsVersionChecked; do
            /usr/libexec/PlistBuddy -c "Delete :$i:$key" "$plist" >/dev/null 2>&1 || true
            /usr/libexec/PlistBuddy -c "Add :$i:$key bool false" "$plist"
        done
        i=$((i + 1))
    done
    plutil -p "$plist"
    local args=(--root "$root" --component-plist "$plist" --install-location /
                --identifier "com.manixentertainment.mania.$id" --version "$VER")
    if [ -n "$scripts" ]; then
        chmod +x "$scripts"/*
        args+=(--scripts "$scripts")
    fi
    pkgbuild "${args[@]}" "$WORK/pkgs/mania-$id.pkg"
}

component vst3 "VST3/Mania.vst3"           /Library/Audio/Plug-Ins/VST3        "$HERE/scripts-vst3"
component au   "AU/Mania.component"        /Library/Audio/Plug-Ins/Components  "$HERE/scripts-au"
component app  "Standalone/Mania.app"      /Applications                       ""

sed "s/@VERSION@/$VER/g" "$HERE/distribution.xml" > "$WORK/distribution.xml"
mkdir -p "$WORK/resources"
for f in "$HERE"/resources/*; do sed "s/@VERSION@/$VER/g" "$f" > "$WORK/resources/$(basename "$f")"; done

STAGE="$WORK/dmg"
mkdir -p "$STAGE"
productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
             --package-path "$WORK/pkgs" "$STAGE/Install Mania.pkg"
cp "$HERE/Read Me.txt" "$DOCS/Mania User Manual.html" "$DOCS/Third-party notices.txt" "$STAGE/"

DMG="$OUT/Mania-$VER-macOS.dmg"
rm -f "$DMG"
hdiutil create -volname "Mania $VER" -srcfolder "$STAGE" -fs HFS+ -format UDZO -ov "$DMG"
cp "$STAGE/Install Mania.pkg" "$OUT/"
echo "Built $DMG"
