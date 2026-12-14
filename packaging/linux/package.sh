#!/usr/bin/env bash
# Builds dist/FUP-Installer-Linux.tar.gz and dist/FUP-<Name>-Linux.tar.gz from a Release build.
set -euo pipefail
cd "$(dirname "$0")/../.."
BUILD="${1:-build}"; DIST="$PWD/dist"; STAGE="$PWD/build-stage"
NAMES=(Snap Sculpt Statik Coro Swell Chop Pulse Spacio)
APP=$(find "$BUILD" -path "*FupInstaller_artefacts*" -type f -name "FUP Installer" | head -1 || true)
[ -x "$APP" ] || { echo "FUP Installer binary not found"; exit 1; }
mkdir -p "$DIST"
make_variant() {
    local out="$1"; shift
    local dir="$STAGE/$out"
    rm -rf "$dir"; mkdir -p "$dir/Payload/VST3" "$dir/Payload/Apps"
    cp "$APP" "$dir/FUP Installer"
    for n in "$@"; do
        cp -R "$(find "$BUILD/Fup${n}_artefacts" -type d -name "FUP $n.vst3" | head -1)" "$dir/Payload/VST3/"
        cp "$(find "$BUILD/Fup${n}_artefacts" -type f -path "*Standalone*" -name "FUP $n" | head -1)" "$dir/Payload/Apps/"
    done
    cp packaging/linux/install.sh "$dir/install.sh"; chmod +x "$dir/install.sh" "$dir/FUP Installer"
    # drop debug symbols (much smaller downloads, same code)
    find "$dir" -type f \( -name "*.so" -o -path "*/Apps/*" -o -name "FUP Installer" \) -exec strip --strip-unneeded {} \;
    tar -C "$STAGE" -czf "$DIST/$out.tar.gz" "$out"
    echo "  -> dist/$out.tar.gz"
}
make_variant "FUP-Installer-Linux" "${NAMES[@]}"
for n in "${NAMES[@]}"; do make_variant "FUP-$n-Linux" "$n"; done
