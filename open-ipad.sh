#!/bin/bash
# Creates the Xcode project for iPad and opens it. Usage: bash open-ipad.sh YOUR_TEAM com.yourname.tonework
set -euo pipefail
cd "$(dirname "$0")"

if ! xcodebuild -version >/dev/null 2>&1; then
    echo "The full Xcode is required (App Store). If you already have it: sudo xcode-select -s /Applications/Xcode.app"; exit 1
fi
command -v cmake >/dev/null || { echo "CMake is missing. Install it with: brew install cmake"; exit 1; }

TEAM="${1:-}"; ID="${2:-com.groovedaal.tonework}"
ARGS=(-DCMAKE_SYSTEM_NAME=iOS "-DTW_BUNDLE_ID=$ID" "-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic")
[ -n "$TEAM" ] && ARGS+=("-DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM=$TEAM")
cmake -S . -B build-ipad -G Xcode "${ARGS[@]}"
open build-ipad/Tonework.xcodeproj
echo "In Xcode: choose the Tonework_Standalone scheme and your iPad as the destination, then press Run."
