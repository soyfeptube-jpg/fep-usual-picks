#!/usr/bin/env bash
# Builds the Mac downloads from an existing Release build:
#   dist/FUP-Installer-macOS.dmg      (all 8 plugins)
#   dist/FUP-<Name>-macOS.dmg         (one plugin each)
# Each .dmg holds "FUP Installer.app" (with only its plugins inside) + LEEME / README.
# Usage: bash packaging/mac/package.sh [build-dir]       (default: build)
set -euo pipefail
cd "$(dirname "$0")/../.."
BUILD="${1:-build}"
DIST="$PWD/dist"; STAGE="$PWD/build-stage"
NAMES=(Snap Sculpt Statik Coro Swell Chop Pulse Spacio)
APP=$(find "$BUILD" -path "*FupInstaller_artefacts*" -name "FUP Installer.app" -type d -prune | head -1 || true)
[ -d "$APP" ] || { echo "FUP Installer.app not found in $BUILD"; exit 1; }
find_art() { find "$BUILD/Fup$1_artefacts" -maxdepth 4 -name "$2" -prune | head -1 || true; }

make_variant() {   # $1 = output name, rest = plugin names
    local out="$1"; shift
    local dir="$STAGE/$out"
    rm -rf "$dir"; mkdir -p "$dir"
    ditto "$APP" "$dir/FUP Installer.app"
    local pay="$dir/FUP Installer.app/Contents/Resources/Payload"
    mkdir -p "$pay/VST3" "$pay/Components" "$pay/Apps"
    for n in "$@"; do
        ditto "$(find_art "$n" "FUP $n.vst3")"      "$pay/VST3/FUP $n.vst3"
        ditto "$(find_art "$n" "FUP $n.component")" "$pay/Components/FUP $n.component"
        ditto "$(find_art "$n" "FUP $n.app")"       "$pay/Apps/FUP $n.app"
    done
    # contents changed -> re-sign (ad-hoc, or Developer ID if provided)
    if [ -n "${DEVELOPER_ID_APP:-}" ]; then
        codesign --force --deep --options runtime --timestamp --entitlements packaging/mac/entitlements.plist --sign "$DEVELOPER_ID_APP" "$dir/FUP Installer.app"
    else
        codesign --force --deep --sign - "$dir/FUP Installer.app"
    fi
    cp packaging/mac/LEEME.txt "$dir/LEEME - leer primero.txt"
    cp packaging/mac/README.txt "$dir/README - read first.txt"
    mkdir -p "$DIST"
    rm -f "$DIST/$out.dmg"
    hdiutil create -volname "$out" -srcfolder "$dir" -ov -format UDZO "$DIST/$out.dmg" >/dev/null
    if [ -n "${NOTARY_PROFILE:-}" ]; then
        xcrun notarytool submit "$DIST/$out.dmg" --keychain-profile "$NOTARY_PROFILE" --wait
        xcrun stapler staple "$DIST/$out.dmg"
    fi
    echo "  -> dist/$out.dmg"
}

make_variant "FUP-Installer-macOS" "${NAMES[@]}"
for n in "${NAMES[@]}"; do make_variant "FUP-$n-macOS" "$n"; done
echo "Done: $DIST"
