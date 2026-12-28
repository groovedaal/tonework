#!/bin/bash
# Builds Tonework and installs the VST3 and AU for your user. Usage: bash install-mac.sh
set -euo pipefail
cd "$(dirname "$0")"

if ! xcode-select -p >/dev/null 2>&1; then
    echo "Apple's command line tools are missing. Run: xcode-select --install"; exit 1
fi
if ! command -v cmake >/dev/null; then
    echo "CMake is missing. Install it with: brew install cmake   (or from https://cmake.org/download/)"; exit 1
fi

cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release
cmake --build build-mac --config Release --target Tonework_VST3 Tonework_AU Tonework_Standalone -j "$(sysctl -n hw.ncpu)"

OUT=build-mac/Tonework_artefacts/Release
VST="$HOME/Library/Audio/Plug-Ins/VST3"; AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST" "$AU"
ditto "$OUT/VST3/Tonework.vst3" "$VST/Tonework.vst3"
ditto "$OUT/AU/Tonework.component" "$AU/Tonework.component"
codesign --force --deep --sign - "$VST/Tonework.vst3" "$AU/Tonework.component"

echo
echo "Done. In Ableton Live: Settings > Plug-ins, turn on the system VST3 folders and press Rescan."
echo "The standalone app is in $OUT/Standalone/Tonework.app"
