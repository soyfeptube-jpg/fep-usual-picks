#!/usr/bin/env bash
# Linux: copies the VST3 plugins to ~/.vst3 (or open "FUP Installer" for the window version).
set -e
cd "$(dirname "$0")"
mkdir -p "$HOME/.vst3"
cp -R Payload/VST3/*.vst3 "$HOME/.vst3/"
echo "Listo / Done: plugins in ~/.vst3 . Rescan plugins in your DAW (Reaper, Bitwig, Ardour)."
